<#
.SYNOPSIS
  Runs real DX12 (-RenderOffScreen) Live-PIE scripted verification & telemetry JSON
  on /Game/Maps/L_DungeonGym (AshenPIE.LiveDungeonGymSmoke).
  Verifies real BeginPlay, character movement, sword combat vs Chaos destructible crates,
  live torch flicker, and real GPU frame pacing before human PIE handoff.
#>
$ErrorActionPreference = "Stop"
$UECmd = "D:\UE5\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$Proj  = "e:\AshenSpire\AshenSpire.uproject"
$Log   = "e:\AshenSpire\Saved\Logs\PIEVerify.log"
$Json  = "e:\AshenSpire\Saved\QA\PIEVerify\pie_telemetry.json"
if (Test-Path $Log)  { Remove-Item $Log -Force }
if (Test-Path $Json) { Remove-Item $Json -Force }

Write-Host "[PIE_VERIFY] Running real DX12 Live-PIE smoke & telemetry check (AshenPIE.LiveDungeonGymSmoke)..."
& $UECmd $Proj -ExecCmds="Automation RunTests AshenPIE.LiveDungeonGymSmoke; Quit" -abslog="$Log" -Windowed -ResX=960 -ResY=540 -NoTextureStreaming -NoSplash -Unattended -NoSound -stdout | Out-Null

$succeeded = Select-String -Path $Log -Pattern "Test Completed\. Result=\{Success\} Name=\{LiveDungeonGymSmoke\}"
if (-not $succeeded) {
    Write-Host "[PIE_VERIFY] FAIL — Live PIE smoke test did not succeed:" -ForegroundColor Red
    Select-String -Path $Log -Pattern "LogAutomationController:.*(Error|Fail|Warning|Result=)|PIE_VERIFY|Error:" | Select-Object -Last 30 | ForEach-Object { Write-Host "  $($_.Line)" }
    exit 1
}

if (-not (Test-Path $Json)) {
    Write-Host "[PIE_VERIFY] FAIL — Telemetry JSON missing: $Json" -ForegroundColor Red
    exit 1
}

Write-Host "[PIE_VERIFY] PASS — Real DX12 Live-PIE verification succeeded!" -ForegroundColor Green
Get-Content $Json
