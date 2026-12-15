<#
.SYNOPSIS
  Builds /Game/Maps/L_KitGym (Kit v1 PBR + 3 Forma Modular Blocks + Neutral & Torchlight Bays)
  under real UE 5.9 DX12 Lumen (-RenderOffScreen -NoTextureStreaming) and enforces 0 SM6 errors.
#>
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "AshenEnv.ps1")
$UECmd = Get-AshenEditorCmd
$Proj  = $AshenProject
$Py    = Join-Path $AshenRepoRoot "tools\ue5_build_kit_gym.py"
$Log   = Join-Path $AshenRepoRoot "Saved\Logs\KitGym.log"
$QaDir = Join-Path $AshenRepoRoot "Saved\QA\KitGym"
if (Test-Path $Log) { Remove-Item $Log -Force }

Write-Host "[KIT_GYM] Running UE 5.9 DX12 Lumen Kit v1 Importer & Dual-Lighting Capture..."
Invoke-AshenPolite { & $UECmd $Proj -ExecutePythonScript="$Py" -abslog="$Log" -RenderOffScreen -NoTextureStreaming -NoSplash -Unattended -NoSound -stdout | Out-Null }

$saveErrors = Select-String -Path $Log -Pattern "LogSavePackage: Error|failed to save|Error moving file"
if ($saveErrors) {
    Write-Host "[KIT_GYM] FAIL — Assets/map could NOT be saved to disk (Unreal Editor is holding file locks — close the Editor first!):" -ForegroundColor Red
    $saveErrors | Select-Object -First 10 | ForEach-Object { Write-Host "  $($_.Line)" }
    exit 1
}

$matErrors = Select-String -Path $Log -Pattern "Failed to compile Material|Default Material will be used|missing usage flag|Error \[SM6\]"
if ($matErrors) {
    Write-Host "[KIT_GYM] FAIL — Material/Shader errors detected:" -ForegroundColor Red
    $matErrors | Select-Object -First 20 | ForEach-Object { Write-Host "  $($_.Line)" }
    exit 1
}

$pass = Select-String -Path $Log -Pattern "KIT_GYM_CAPTURE_PASS"
if (-not $pass) {
    Write-Host "[KIT_GYM] FAIL — Did not reach KIT_GYM_CAPTURE_PASS:" -ForegroundColor Red
    Select-String -Path $Log -Pattern "LogPython:.*(Error|Traceback|Exception|KIT_|WARN)" | Select-Object -Last 30 | ForEach-Object { Write-Host "  $($_.Line)" }
    exit 1
}

Write-Host "[KIT_GYM] PASS — 0 SM6 errors, 4 full-res 1280x720 captures saved in $QaDir" -ForegroundColor Green
Get-ChildItem (Join-Path $QaDir "*.png") | Select-Object Name, Length, LastWriteTime
