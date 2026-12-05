<#
.SYNOPSIS
  Builds /Game/Maps/L_KitGym (Kit v1 PBR + 3 Forma Modular Blocks + Neutral & Torchlight Bays)
  under real UE 5.8 DX12 Lumen (-RenderOffScreen -NoTextureStreaming) and enforces 0 SM6 errors.
#>
$ErrorActionPreference = "Stop"
$UECmd = "D:\UE5\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj  = "e:\AshenSpire\AshenSpire.uproject"
$Py    = "e:\AshenSpire\tools\ue5_build_kit_gym.py"
$Log   = "e:\AshenSpire\Saved\Logs\KitGym.log"
if (Test-Path $Log) { Remove-Item $Log -Force }

Write-Host "[KIT_GYM] Running UE 5.8 DX12 Lumen Kit v1 Importer & Dual-Lighting Capture..."
& $UECmd $Proj -ExecutePythonScript="$Py" -abslog="$Log" -RenderOffScreen -NoTextureStreaming -NoSplash -Unattended -NoSound -stdout | Out-Null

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

Write-Host "[KIT_GYM] PASS — 0 SM6 errors, 4 full-res 1280x720 captures saved in e:\AshenSpire\Saved\QA\KitGym\" -ForegroundColor Green
Get-ChildItem e:\AshenSpire\Saved\QA\KitGym\*.png | Select-Object Name, Length, LastWriteTime
