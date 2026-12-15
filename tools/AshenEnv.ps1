<#
.SYNOPSIS
  The one place PowerShell runners get machine paths from. Dot-source it:  . "$PSScriptRoot\AshenEnv.ps1"
  Machine paths come only from environment variables (set once per PC, e.g. `setx UE5_ROOT <UE 5.9 folder>`):
    UE5_ROOT     - UE 5.9 install folder (the one that contains Engine\)        [required by UE runners]
    BLENDER_EXE  - full path to blender.exe                                     [required by Blender runners]
  Python tools use tools/ashen_paths.py, which reads the same variables.
#>
$AshenRepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$AshenProject  = Join-Path $AshenRepoRoot "AshenSpire.uproject"

function Get-AshenUE5Root {
    if (-not $env:UE5_ROOT) { throw "UE5_ROOT is not set. Set it to your UE 5.9 install folder (the one containing Engine\), e.g. setx UE5_ROOT <path>, then reopen the shell." }
    if (-not (Test-Path (Join-Path $env:UE5_ROOT "Engine"))) { throw "UE5_ROOT='$($env:UE5_ROOT)' has no Engine\ folder." }
    return $env:UE5_ROOT
}
function Get-AshenEditorCmd { Join-Path (Get-AshenUE5Root) "Engine\Binaries\Win64\UnrealEditor-Cmd.exe" }
function Get-AshenBuildBat  { Join-Path (Get-AshenUE5Root) "Engine\Build\BatchFiles\Build.bat" }
function Get-AshenRunUATBat { Join-Path (Get-AshenUE5Root) "Engine\Build\BatchFiles\RunUAT.bat" }
# --- Polite Unreal jobs: Hayden uses the PC while agents build (docs/devlog/chore-polite-unreal-jobs.md) ---
# Every UBT / editor / cook / test launch goes through Invoke-AshenPolite. It lowers THIS PowerShell process to
# BelowNormal while the block runs, so every child (Build.bat -> UBT, RunUAT -> cook, UnrealEditor-Cmd) inherits it
# at creation (Windows: children of BelowNormal/Idle parents default to the parent's class). No post-launch race.
# Override with $env:ASHEN_UE_PRIORITY = Normal | BelowNormal | Idle (e.g. to time the old default).
function Get-AshenUEPriority {
    $p = if ($env:ASHEN_UE_PRIORITY) { $env:ASHEN_UE_PRIORITY } else { "BelowNormal" }
    if ($p -notin @("Normal", "BelowNormal", "Idle")) { throw "ASHEN_UE_PRIORITY='$p' is not Normal, BelowNormal or Idle." }
    return [System.Diagnostics.ProcessPriorityClass]$p
}
function Invoke-AshenPolite {
    param([Parameter(Mandatory = $true)][scriptblock]$Command)
    $__ashenSelf = [System.Diagnostics.Process]::GetCurrentProcess()
    $__ashenOldPrio = $__ashenSelf.PriorityClass
    $__ashenSelf.PriorityClass = Get-AshenUEPriority
    try { & $Command } finally { $__ashenSelf.PriorityClass = $__ashenOldPrio }
}

# Offscreen PIE (-RenderOffscreen) writes its window size back to the saved per-project settings and loses the window
# frame each session, so captures shrink run after run (954x502 -> 622x362 seen). Call this before every editor launch
# that captures PIE: it resets the saved PIE window to 1280x722 (the windowed client size) and returns the matching
# -ini: command-line override for the same keys. Python launchers call it through tools/ashen_paths.py.
$AshenPieWindow = @{ NewWindowWidth = "1280"; NewWindowHeight = "722"; NewWindowPosition = "(X=0,Y=0)"; CenterNewWindow = "False" }
function Reset-AshenPieWindowSize {
    $section = "[/Script/UnrealEd.LevelEditorPlaySettings]"
    $ini = Join-Path $AshenRepoRoot "Saved\Config\WindowsEditor\EditorPerProjectUserSettings.ini"
    $lines = if (Test-Path -LiteralPath $ini) { @(Get-Content -LiteralPath $ini) } else { @() }
    $out = New-Object System.Collections.Generic.List[string]
    $inSection = $false; $found = $false
    foreach ($l in $lines) {
        if ($l -match '^\s*\[') {
            if ($inSection) { foreach ($k in $AshenPieWindow.Keys) { $out.Add("$k=$($AshenPieWindow[$k])") } }
            $inSection = ($l.Trim() -eq $section); if ($inSection) { $found = $true }
            $out.Add($l); continue
        }
        if ($inSection -and $l -match '^\s*(NewWindowWidth|NewWindowHeight|NewWindowPosition|CenterNewWindow)\s*=') { continue }
        $out.Add($l)
    }
    if ($inSection) { foreach ($k in $AshenPieWindow.Keys) { $out.Add("$k=$($AshenPieWindow[$k])") } }
    if (-not $found) { $out.Add($section); foreach ($k in $AshenPieWindow.Keys) { $out.Add("$k=$($AshenPieWindow[$k])") } }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $ini) | Out-Null
    Set-Content -LiteralPath $ini -Value $out -Encoding UTF8
    $pairs = @("NewWindowWidth", "NewWindowHeight", "CenterNewWindow") | ForEach-Object { "$section`:$_=$($AshenPieWindow[$_])" }
    return "-ini:EditorPerProjectUserSettings:" + ($pairs -join ",")
}

# UBT reads a project-scope <project>\Saved\UnrealBuildTool\BuildConfiguration.xml (UBT 5.9 XmlConfig.cs). Saved\ is
# not in git and UBT creates an empty default there, so this writes ours idempotently before each build.
# 24 actions = one per physical core (8P+16E on the i9-13900K), the cap that stops UBT climbing to 32 (bAllCores);
# BelowNormal because UBA defaults compile actions to Normal on hybrid (P+E core) CPUs.
$AshenUbtConfigMarker = "<!-- Written by tools/AshenEnv.ps1 (Install-AshenUbtConfig). Edit it there, not here. -->"
function Get-AshenUbtConfigXml {
    $prio = Get-AshenUEPriority
    return @"
<?xml version="1.0" encoding="utf-8" ?>
$AshenUbtConfigMarker
<Configuration xmlns="https://www.unrealengine.com/BuildConfiguration">
  <BuildConfiguration>
    <MaxParallelActions>24</MaxParallelActions>
  </BuildConfiguration>
  <ParallelExecutor>
    <ProcessPriority>$prio</ProcessPriority>
  </ParallelExecutor>
</Configuration>
"@
}
function Install-AshenUbtConfig {
    $path = Join-Path $AshenRepoRoot "Saved\UnrealBuildTool\BuildConfiguration.xml"
    $want = Get-AshenUbtConfigXml
    if (Test-Path -LiteralPath $path) {
        $have = Get-Content -LiteralPath $path -Raw
        if ($have -eq $want) { return $path }
        $isUbtDefault = ($have -replace '\s', '') -match '^<\?xml[^>]*\?><Configurationxmlns="[^"]*"></Configuration>$'
        if (-not $isUbtDefault -and -not $have.Contains($AshenUbtConfigMarker)) {
            Write-Warning "Leaving hand-edited $path alone (UBT politeness settings not applied)."
            return $path
        }
    }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $path) | Out-Null
    [System.IO.File]::WriteAllText($path, $want, (New-Object System.Text.UTF8Encoding($false)))
    return $path
}

# Other UnrealBuildTool processes (any worktree). Read-only: they are reported and waited on, never killed.
# Same names/signature as the copies in build/review-package tools/package_review_build.ps1, so that branch can
# drop its local copies once both are on main (devlog chore-polite-unreal-jobs).
function Get-AshenUbtProcesses {
    @(Get-CimInstance Win32_Process -ErrorAction SilentlyContinue | Where-Object {
        $_.ProcessId -ne $PID -and ($_.Name -ieq "UnrealBuildTool.exe" -or ($_.Name -ieq "dotnet.exe" -and $_.CommandLine -match 'UnrealBuildTool'))
    })
}
function Wait-AshenUbtIdle {
    param([int]$Minutes, [string]$Prefix = "[UBT]")
    $deadline = (Get-Date).AddMinutes($Minutes)
    $lastPrint = [datetime]::MinValue
    while ($true) {
        $busy = Get-AshenUbtProcesses
        if ($busy.Count -eq 0) { return $true }
        if ((Get-Date) -ge $deadline) {
            Write-Host "$Prefix gave up after $Minutes min waiting for UnrealBuildTool (UBT mutex) to be free." -ForegroundColor Red
            return $false
        }
        if (((Get-Date) - $lastPrint).TotalSeconds -ge 60) {
            Write-Host "$Prefix waiting for the machine-wide UBT mutex; $($busy.Count) UnrealBuildTool process(es) running:"
            foreach ($p in $busy) {
                $cl = "$($p.CommandLine)"; if ($cl.Length -gt 220) { $cl = $cl.Substring(0, 220) + "..." }
                Write-Host "$Prefix   PID $($p.ProcessId): $cl"
            }
            $lastPrint = Get-Date
        }
        Start-Sleep -Seconds 10
    }
}

function Get-AshenBlenderExe {
    if (-not $env:BLENDER_EXE) { throw "BLENDER_EXE is not set. Set it to the full path of blender.exe (setx BLENDER_EXE <path>)." }
    if (-not (Test-Path $env:BLENDER_EXE)) { throw "BLENDER_EXE='$($env:BLENDER_EXE)' does not exist." }
    return $env:BLENDER_EXE
}
