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
#
# --- Hidden launches: nothing we start may open a window (docs/devlog/fix-hidden-windows.md) ---
# Programs called with & inherit this PowerShell's console. Agents run us with a hidden console, so those stay
# hidden. Start-Process must pass -NoNewWindow or -WindowStyle Hidden (tools/check_repo.py rule hidden-launch).
# Invoke-AshenPolite -FilePath goes further: it starts the program with CreateNoWindow, so no console window
# appears even when this PowerShell has no console of its own (started detached or from a GUI app). Its output is
# written to the pipeline line by line (stderr after stdout) and $LASTEXITCODE is set, like & would.
#   Invoke-AshenPolite { & $exe @args *> $log }                        # scriptblock: priority only, & inherits
#   Invoke-AshenPolite -FilePath $exe -ArgumentList $args | Out-File $log; $LASTEXITCODE  # always hidden
function ConvertTo-AshenCommandLine {
    param([string[]]$ArgList)
    # Windows argv quoting (CommandLineToArgvW rules): quote args with spaces/tabs/quotes or empty ones, double the
    # backslashes that precede a quote, escape embedded quotes.
    (@($ArgList) | ForEach-Object {
        if ($_ -ne "" -and $_ -notmatch '[\s"]') { $_ }
        else { '"' + (($_ -replace '(\\*)"', '$1$1\"') -replace '(\\+)$', '$1$1') + '"' }
    }) -join ' '
}
function Invoke-AshenPolite {
    [CmdletBinding(DefaultParameterSetName = "Block")]
    param(
        [Parameter(Mandatory = $true, Position = 0, ParameterSetName = "Block")][scriptblock]$Command,
        [Parameter(Mandatory = $true, ParameterSetName = "Exe")][string]$FilePath,
        [Parameter(ParameterSetName = "Exe")][string[]]$ArgumentList = @(),
        [Parameter(ParameterSetName = "Exe")][string]$WorkingDirectory = $AshenRepoRoot
    )
    $__ashenSelf = [System.Diagnostics.Process]::GetCurrentProcess()
    $__ashenOldPrio = $__ashenSelf.PriorityClass
    $__ashenSelf.PriorityClass = Get-AshenUEPriority
    try {
        if ($PSCmdlet.ParameterSetName -eq "Block") { & $Command; return }
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        if ($FilePath -match '\.(bat|cmd)$') {
            # Batch files (RunUAT.bat, Build.bat) run in an explicit hidden cmd.exe; /s keeps the quoting literal.
            $psi.FileName = $env:ComSpec
            $psi.Arguments = '/d /s /c "' + (ConvertTo-AshenCommandLine (@($FilePath) + $ArgumentList)) + '"'
        } else {
            $psi.FileName = $FilePath
            $psi.Arguments = ConvertTo-AshenCommandLine $ArgumentList
        }
        $psi.WorkingDirectory = $WorkingDirectory
        $psi.UseShellExecute = $false
        $psi.CreateNoWindow = $true
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $proc = [System.Diagnostics.Process]::Start($psi)
        $errTask = $proc.StandardError.ReadToEndAsync()   # drained in the background so neither pipe can fill up
        while ($null -ne ($line = $proc.StandardOutput.ReadLine())) { $line }
        $proc.WaitForExit()
        $errText = $errTask.Result
        if ($errText) { $errText -split "`r?`n" | Where-Object { $_ -ne "" } }
        $global:LASTEXITCODE = $proc.ExitCode
    } finally { $__ashenSelf.PriorityClass = $__ashenOldPrio }
}

# Packaged game (Review Build) with no window anywhere: -RenderOffscreen renders without creating the game window,
# -Unattended suppresses dialogs, -NoSound keeps it quiet, -abslog writes the log without the -log console window.
# Returns the process (BelowNormal); the caller waits on it or stops it. Example (30 s run, then stop):
#   $p = Start-AshenPackagedGame -ExePath "$env:ASHEN_REVIEW_DIR\AshenSpire.exe" -LogPath "$AshenRepoRoot\Saved\Logs\game.log"
#   if (-not $p.WaitForExit(30000)) { Stop-AshenPackagedGame $p }
# The root AshenSpire.exe is a bootstrap that starts Binaries\Win64\AshenSpire.exe; Stop-Process on it leaves the
# game running, so always stop with Stop-AshenPackagedGame (whole process tree).
function Start-AshenPackagedGame {
    param(
        [Parameter(Mandatory = $true)][string]$ExePath,
        [Parameter(Mandatory = $true)][string]$LogPath,
        [string[]]$ExtraArgs = @(),
        [int]$ResX = 1280, [int]$ResY = 722,
        [string]$Map = "",            # map URL; must be the first token on the command line
        [string[]]$PrefixArgs = @(),    # tokens before everything else (e.g. the .uproject for UnrealEditor.exe -game)
        [switch]$OfflineSound           # sound on, rendered by the offline (non-realtime) device: nothing reaches the speakers
    )
    if (-not (Test-Path -LiteralPath $ExePath)) { throw "Packaged game not found: $ExePath" }
    $soundArg = if ($OfflineSound) { "-DeterministicAudio" } else { "-NoSound" }
    $gameArgs = @("-RenderOffscreen", "-Unattended", $soundArg, "-NoSplash", "-ResX=$ResX", "-ResY=$ResY",
                  "-abslog=$LogPath") + $ExtraArgs
    if ($Map) { $gameArgs = @($Map) + $gameArgs }
    $gameArgs = @($PrefixArgs) + $gameArgs
    $p = Invoke-AshenPolite { Start-Process -FilePath $ExePath -ArgumentList (ConvertTo-AshenCommandLine $gameArgs) `
            -WorkingDirectory (Split-Path -Parent $ExePath) -PassThru -WindowStyle Hidden }
    return $p
}
function Stop-AshenPackagedGame {
    param([Parameter(Mandatory = $true)][System.Diagnostics.Process]$Process)
    & taskkill.exe /PID $Process.Id /T /F 2>&1 | Out-Null   # /T: the bootstrap and the real game binary under it
    $global:LASTEXITCODE = 0
}

# Headless Blender with no window: -b (background, no UI) via the always-hidden launch. Output lines go to the
# pipeline; check $LASTEXITCODE. Example:
#   Invoke-AshenBlender -ArgumentList "--factory-startup", "--python", $script, "--", "--out", $out | Out-File $log
function Invoke-AshenBlender {
    param([string[]]$ArgumentList = @())
    Invoke-AshenPolite -FilePath (Get-AshenBlenderExe) -ArgumentList (@("-b") + $ArgumentList)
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
