<#
.SYNOPSIS
  Builds and captures our single canonical reusable /Game/Maps/L_DungeonGym
  (Side-by-Side Method 1 OpenVDB 3D SVT Volume vs Method 2 4K Optical-Flow Layered Fire).
#>
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "AshenEnv.ps1")
$UECmd = Get-AshenEditorCmd
$Proj  = $AshenProject
$Py    = Join-Path $AshenRepoRoot "tools\ue5_build_dungeon_gym.py"
$Log   = Join-Path $AshenRepoRoot "Saved\Logs\DungeonGym.log"
$QaDir = Join-Path $AshenRepoRoot "Saved\QA\DungeonGym"
if (Test-Path $Log) { Remove-Item $Log -Force }

Write-Host "[DNG_GYM] Running UE 5.9 DX12 Lumen Build & Capture (/Game/Maps/L_DungeonGym)..."
Invoke-AshenPolite { & $UECmd $Proj -ExecutePythonScript="$Py" -abslog="$Log" -RenderOffScreen -NoTextureStreaming -NoSplash -Unattended -NoSound -stdout | Out-Null }

$saveErrors = Select-String -Path $Log -Pattern "LogSavePackage: Error|failed to save|Error moving file"
if ($saveErrors) {
    Write-Host "[DNG_GYM] FAIL — Save errors detected:" -ForegroundColor Red
    $saveErrors | Select-Object -First 10 | ForEach-Object { Write-Host "  $($_.Line)" }
    exit 1
}

$matErrors = Select-String -Path $Log -Pattern "Failed to compile Material|Default Material will be used|missing usage flag|Error \[SM6\]"
if ($matErrors) {
    Write-Host "[DNG_GYM] FAIL — Material/Shader errors detected:" -ForegroundColor Red
    $matErrors | Select-Object -First 20 | ForEach-Object { Write-Host "  $($_.Line)" }
    exit 1
}

$pass = Select-String -Path $Log -Pattern "DUNGEON_GYM_CAPTURE_PASS"
if (-not $pass) {
    Write-Host "[DNG_GYM] FAIL — Did not reach DUNGEON_GYM_CAPTURE_PASS:" -ForegroundColor Red
    Select-String -Path $Log -Pattern "LogPython:.*(Error|Traceback|Exception|GYM_|WARN)" | Select-Object -Last 30 | ForEach-Object { Write-Host "  $($_.Line)" }
    exit 1
}

Write-Host "[DNG_GYM] PASS — 0 SM6 errors, 0 save errors, 6 full-res DX12 Lumen captures saved in $QaDir" -ForegroundColor Green
Get-ChildItem (Join-Path $QaDir "*.png") | Select-Object Name, Length, LastWriteTime
