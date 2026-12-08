<#
.SYNOPSIS
  Launch the Ashen Spire GEM-X Webcam Motion Studio (voice-controlled rapid-take 1P/3P preview).
  Say "Action" (or press Space) -> 3-2-1 countdown -> move -> say "Cut" (or press Space) ->
  GPU GEM-X solves + Blender retargets onto John and loops 1P (Split-Rig clipped) + 3P right away!
#>
param(
    [int]$Camera = 0,
    [double]$Countdown = 3.0,
    [double]$MaxSeconds = 12.0,
    [string]$Arms1POffset = "0.0,-0.16,0.12",
    [switch]$NoVoice,
    [string]$Video = ""
)

$ErrorActionPreference = "Stop"
. "$PSScriptRoot\AshenEnv.ps1"

# Verify Blender and local AI venv exist before launch
$null = Get-AshenBlenderExe
$venvPy = Join-Path $AshenRepoRoot "tools\local_ai\.venv\Scripts\python.exe"
if (-not (Test-Path $venvPy)) {
    throw "Missing local AI venv Python at $venvPy"
}

$studioPy = Join-Path $AshenRepoRoot "tools\motion\webcam_studio.py"
$cliArgs = @(
    $studioPy,
    "--camera", $Camera,
    "--countdown", $Countdown,
    "--max-seconds", $MaxSeconds,
    "--arms1p-offset", $Arms1POffset
)
if ($NoVoice) { $cliArgs += "--no-voice" }
if ($Video)   { $cliArgs += @("--video", $Video, "--no-gui") }

& $venvPy @cliArgs
exit $LASTEXITCODE
