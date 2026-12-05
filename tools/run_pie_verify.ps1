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
$RepoRoot = Split-Path -Parent $PSScriptRoot
$UECmd = "D:\UE5\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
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

if (-not (Test-Path $Json)) {
    Write-Host "[PIE_VERIFY] FAIL — Telemetry JSON missing: $Json" -ForegroundColor Red
    exit 1
}

$t = Get-Content $Json -Raw | ConvertFrom-Json
$failures = @()
if ($t.pass -ne $true) { $failures += "telemetry pass != true" }
if ($t.mutable_active -ne $true) { $failures += "mutable_active != true" }
if ([double]$t.avg_fps -lt $MinAvgFps) { $failures += "avg_fps ($($t.avg_fps)) < $MinAvgFps" }
if ([double]$t.player_moved_cm -le 25.0) { $failures += "player_moved_cm ($($t.player_moved_cm)) <= 25" }
if (([int]$t.crates_damaged + [int]$t.crates_shattered) -lt 1) { $failures += "no crates damaged/shattered" }
if ([int]$t.lit_torches -lt 2) { $failures += "lit_torches ($($t.lit_torches)) < 2" }

if ($failures.Count -gt 0) {
    Write-Host "[PIE_VERIFY] FAIL — Telemetry threshold failure(s):" -ForegroundColor Red
    $failures | ForEach-Object { Write-Host "  - $_" -ForegroundColor Red }
    Get-Content $Json
    exit 1
}

Write-Host "[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=$($t.avg_fps), Moved=$($t.player_moved_cm)cm, Mutable=$($t.mutable_active))" -ForegroundColor Green
Get-Content $Json
