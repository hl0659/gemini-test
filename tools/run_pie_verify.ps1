<#
.SYNOPSIS
  Runs real DX12 (-RenderOffScreen) Live-PIE scripted verification & telemetry JSON
  on /Game/Maps/L_DungeonGym (AshenPIE.LiveDungeonGymSmoke).
  Verifies real BeginPlay, character movement, sword combat vs Chaos destructible crates,
  live torch flicker, and real GPU frame pacing before human PIE handoff.
#>
param(
    [double]$MinAvgFps = 45.0
)

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "AshenEnv.ps1")
. (Join-Path $PSScriptRoot "CheckVerify.ps1")
$RepoRoot = $AshenRepoRoot
$UECmd = Get-AshenEditorCmd
$Proj  = Join-Path $RepoRoot "AshenSpire.uproject"
$Log   = Join-Path $RepoRoot "Saved\Logs\PIEVerify.log"
$QaDir = Join-Path $RepoRoot "Saved\QA\PIEVerify"
$Json  = Join-Path $QaDir "pie_telemetry.json"

if (Test-Path $Log) { Remove-Item $Log -Force }
if (Test-Path $QaDir) {
    Get-ChildItem -Path $QaDir -Include *.png, *.json -Recurse -File -ErrorAction SilentlyContinue | Remove-Item -Force
}

Write-Host "[PIE_VERIFY] Running real DX12 Live-PIE smoke & telemetry check (AshenPIE.LiveDungeonGymSmoke)..."
& $UECmd $Proj -ExecCmds="Automation RunTests AshenPIE.LiveDungeonGymSmoke; Quit" -abslog="$Log" -Windowed -ResX=960 -ResY=540 -NoTextureStreaming -NoSplash -Unattended -NoSound -stdout | Out-Null

$succeeded = Select-String -Path $Log -Pattern "Test Completed\. Result=\{Success\} Name=\{LiveDungeonGymSmoke\}"
if (-not $succeeded) {
    Write-Host "[PIE_VERIFY] FAIL — Live PIE smoke test did not succeed:" -ForegroundColor Red
    Select-String -Path $Log -Pattern "LogAutomationController:.*(Error|Fail|Warning|Result=)|LogAshenCombat:\s*Error:|PIE_VERIFY|Error:" | Select-Object -Last 30 | ForEach-Object { Write-Host "  $($_.Line)" }
    exit 1
}

$tele = Test-AshenPieTelemetry -JsonPath $Json -MinAvgFps $MinAvgFps
if (-not $tele.Passed) {
    Write-Host "[PIE_VERIFY] FAIL — Telemetry threshold failure(s):" -ForegroundColor Red
    $tele.Failures | ForEach-Object { Write-Host "  - $_" -ForegroundColor Red }
    if (Test-Path $Json) { Get-Content $Json }
    exit 1
}
$t = $tele.Telemetry

Write-Host "[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=$($t.avg_fps), Moved=$($t.player_moved_cm)cm, Mutable=$($t.mutable_active))" -ForegroundColor Green
Get-Content $Json
