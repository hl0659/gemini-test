<#
.SYNOPSIS
  The one place PowerShell runners get machine paths from. Dot-source it:  . "$PSScriptRoot\AshenEnv.ps1"
  Machine paths come only from environment variables (set once per PC, e.g. `setx UE5_ROOT <UE 5.9 folder>`):
    UE5_ROOT     - UE 5.9 install folder (the one that contains Engine\)        [required by UE runners]
    BLENDER_EXE  - full path to blender.exe                                     [required by Blender runners]
    ASHEN_REVIEW_DIR - fixed packaged Review Build folder (e.g. <drive>\AshenReview\Current); its parent also holds
                   Previous and Cache (cook output, staging, DDC)                [required by package_review_build.ps1]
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
function Get-AshenReviewDir {
    if (-not $env:ASHEN_REVIEW_DIR) { throw "ASHEN_REVIEW_DIR is not set. Set it once to the packaged Review Build folder, e.g. setx ASHEN_REVIEW_DIR <drive>:\AshenReview\Current (on this PC E:), then reopen the shell." }
    return [System.IO.Path]::GetFullPath($env:ASHEN_REVIEW_DIR)
}
