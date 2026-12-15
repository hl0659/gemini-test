<#
.SYNOPSIS
  Run any tools/ue5_*.py script headless in UnrealEditor-Cmd (-NullRHI) and fail closed.
  Arguments reach the script as the env var ASHEN_SCRIPT_ARGS (a JSON list); the script parses it.
  Passes only if the editor exits 0, the log has no Python error/traceback, and the script printed -Marker.
  Refuses to start while an editor has this checkout's .uproject open.
  -WithRHI drops -NullRHI (still unattended, no window) for scripts that compile materials: MaterialEditingLibrary
  recompile_material raises "this editor has no renderer" under -NullRHI (e.g. tools/ue5_onboard_creature.py).

.EXAMPLE
  .\tools\run_ue_python.ps1 -Script tools/ue5_dump_assets.py -Marker ASSET_DUMP_OK `
      -ScriptArgs @("--out", "Saved/QA/AssetDump/a.json", "--folders", "/Game/Data/AI")
#>
param(
    [Parameter(Mandatory = $true)][string]$Script,
    [Parameter(Mandatory = $true)][string]$Marker,
    [string[]]$ScriptArgs = @(),
    [string]$LogName = "",
    [switch]$WithRHI
)

$ErrorActionPreference = "Stop"
. "$PSScriptRoot\AshenEnv.ps1"

$editorCmd = Get-AshenEditorCmd
$scriptFull = if ([System.IO.Path]::IsPathRooted($Script)) { $Script } else { Join-Path $AshenRepoRoot $Script }
if (-not (Test-Path $scriptFull)) { throw "Script not found: $scriptFull" }

# One editor per checkout: a live editor on the same project can hold or write the assets we read.
$projNorm = [System.IO.Path]::GetFullPath($AshenProject).ToLowerInvariant()
$open = Get-CimInstance Win32_Process -Filter "Name LIKE 'UnrealEditor%'" | Where-Object {
    $_.CommandLine -and $_.CommandLine.ToLowerInvariant().Replace('/', '\').Contains($projNorm)
}
if ($open) { throw "An Unreal Editor already has $AshenProject open (PID $($open.ProcessId -join ',')). Close it first." }

$logDir = Join-Path $AshenRepoRoot "Saved\QA\UePython"
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
if (-not $LogName) { $LogName = [System.IO.Path]::GetFileNameWithoutExtension($scriptFull) }
$logPath = Join-Path $logDir "$LogName.log"
if (Test-Path $logPath) { Remove-Item -Force $logPath }

$env:ASHEN_REPO_ROOT = $AshenRepoRoot
$env:ASHEN_SCRIPT_ARGS = ConvertTo-Json -Compress -InputObject @($ScriptArgs)
try {
    $ueArgs = @($AshenProject, "-ExecutePythonScript=$scriptFull", "-Unattended", "-NoSplash", "-NoSound", "-stdout", "-FullStdOutLogOutput")
    if (-not $WithRHI) { $ueArgs += "-NullRHI" }
    & $editorCmd @ueArgs 2>&1 |
        Out-File -FilePath $logPath -Encoding utf8
    $ec = $LASTEXITCODE
} finally {
    Remove-Item Env:\ASHEN_SCRIPT_ARGS -ErrorAction SilentlyContinue
}

Select-String -Path $logPath -Pattern "LogPython:.*(\[[A-Z_]+\]|$Marker|Error:|Exception|Traceback)" | ForEach-Object { $_.Line }
if ($ec -ne 0) { throw "UnrealEditor-Cmd exited with code $ec (see $logPath)" }
$pyErr = Select-String -Path $logPath -Pattern "LogPython: Error|Traceback \(most recent call last\)"
if ($pyErr) { throw "Python error in $logPath" }
if (-not (Select-String -Path $logPath -Pattern "LogPython: $Marker" -Quiet)) { throw "Missing $Marker marker in $logPath" }
Write-Host "RUN_UE_PYTHON_OK script=$Script marker=$Marker"
