<#
.SYNOPSIS
  Quiet verification runner for Ashen Spire (UBT build + C++ Automation Tests with Logic/Render split).
.EXAMPLE
  .\tools\run_checks.ps1                   # default: -Logic (fast -NullRHI suite, strict expected_tests.txt)
  .\tools\run_checks.ps1 -Logic -SkipBuild # fast non-PIE logic tests only
  .\tools\run_checks.ps1 -Render -SkipBuild # real DX12 PIE tests (strict expected_render_tests.txt + PIE telemetry)
  .\tools\run_checks.ps1 -All              # build once, then run BOTH -Logic and -Render
  .\tools\run_checks.ps1 -TestFilter "AshenCombat.AI" # dev filter (names NOT enforced)
.NOTES
  In -Logic / -Render / -All modes, exact passing test NAMES must match tools/expected_tests.txt and/or
  tools/expected_render_tests.txt (missing, renamed, skipped, or extra tests fail closed).
  Machine paths come from tools/AshenEnv.ps1 (needs $env:UE5_ROOT).
#>
param(
    [switch]$Logic,
    [switch]$Render,
    [switch]$All,
    [switch]$SkipBuild,
    [switch]$SkipTests,
    [string]$TestFilter = "",
    [int]$ExpectedCount = 0,
    [int]$RenderTimeoutSeconds = 300,
    [double]$MinAvgFps = 45.0
)

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "AshenEnv.ps1")
. (Join-Path $PSScriptRoot "CheckVerify.ps1")

$RepoRoot  = $AshenRepoRoot
$Project   = Join-Path $RepoRoot "AshenSpire.uproject"
$BuildBat  = Get-AshenBuildBat
$EditorCmd = Get-AshenEditorCmd
$LogDir    = Join-Path $RepoRoot "Saved\Logs\Checks"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

# Validate mode selection
$hasCustomFilter = -not [string]::IsNullOrWhiteSpace($TestFilter)
if ($hasCustomFilter -and ($Logic -or $Render -or $All)) {
    Write-Host "[CHECKS] FAIL — -TestFilter cannot be combined with -Logic, -Render, or -All." -ForegroundColor Red
    exit 1
}

$runLogic  = $false
$runRender = $false
if ($All) {
    $runLogic  = $true
    $runRender = $true
} elseif ($Logic -or $Render) {
    $runLogic  = [bool]$Logic
    $runRender = [bool]$Render
} elseif (-not $hasCustomFilter) {
    # Default preserves existing behavior: fast -NullRHI logic suite
    $runLogic = $true
}

$exitCode = 0

if (-not $SkipBuild) {
    $ueRunning = Get-Process -Name "UnrealEditor*" -ErrorAction SilentlyContinue
    if ($ueRunning) {
        Write-Host "[BUILD] SKIPPED/BLOCKED — UnrealEditor is open (PID $($ueRunning.Id -join ',')). Close Editor or use Live Coding." -ForegroundColor Yellow
        exit 2
    }
    $buildLog = Join-Path $LogDir "ubt_build.log"
    Write-Host "[BUILD] Running UBT AshenSpireEditor Win64 Development..."
    & $BuildBat AshenSpireEditor Win64 Development "-Project=$Project" -WaitMutex -FromMsBuild *> $buildLog
    if ($LASTEXITCODE -ne 0) {
        Write-Host "[BUILD] FAIL (exit $LASTEXITCODE) — error lines:" -ForegroundColor Red
        Select-String -Path $buildLog -Pattern "error C|error LNK|Error:|FAILED" | Select-Object -First 30 | ForEach-Object { Write-Host $_.Line }
        exit $LASTEXITCODE
    }
    $summary = Select-String -Path $buildLog -Pattern "Result: Succeeded|Total execution time" | Select-Object -Last 2
    Write-Host "[BUILD] PASS" -ForegroundColor Green
    $summary | ForEach-Object { Write-Host "  $($_.Line.Trim())" }
}

if ($SkipTests) {
    exit 0
}

function Invoke-AshenLogicSuite {
    param(
        [string]$Filter,
        [string[]]$ExpectedNames,
        [int]$Count,
        [string]$ManifestLabel
    )
    $testLog = Join-Path $LogDir "automation_tests.log"
    if (Test-Path $testLog) { Remove-Item $testLog -Force }
    if ($ExpectedNames.Count -eq 0) {
        Write-Host "[TESTS] WARNING: custom -TestFilter '$Filter' — names NOT enforced (not citable as Checked)." -ForegroundColor Yellow
    }
    Write-Host "[TESTS][LOGIC] Running UE 5.9 Automation (-NullRHI): $Filter..."
    & $EditorCmd $Project "-ExecCmds=Automation RunTests $Filter; Quit" -unattended -nop4 -nosplash -NullRHI -stdout -FullStdOutLogOutput *> $testLog
    $lines = if (Test-Path $testLog) { Get-Content -LiteralPath $testLog } else { @() }
    $verdict = Test-AshenAutomationLog -LogLines $lines -ExpectedNames $ExpectedNames -ExpectedCount $Count
    if (-not $verdict.Passed) {
        Write-Host "[TESTS][LOGIC] FAIL (Passed=$($verdict.PassedCount), Expected=$($verdict.ExpectedCount), Failed=$($verdict.FailedCount), NameMismatches=$($verdict.NameProblems.Count), LogErrors/Warnings=$($verdict.LogErrors.Count)) — log: $testLog" -ForegroundColor Red
        $verdict.NameProblems | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
        $verdict.ResultLines | ForEach-Object { Write-Host "  $($_.Trim())" }
        if ($verdict.LogErrors.Count -gt 0) {
            Write-Host "  --- Automation Errors/Warnings ---" -ForegroundColor Red
            $verdict.LogErrors | Select-Object -First 20 | ForEach-Object { Write-Host "  $($_.Trim())" }
        }
        return $false
    }
    $nameNote = if ($ExpectedNames.Count -gt 0) { ", names match $ManifestLabel" } else { "" }
    Write-Host "[TESTS] PASS ($($verdict.PassedCount)/$($verdict.ExpectedCount) logic tests succeeded$nameNote, 0 automation warnings/errors)" -ForegroundColor Green
    $verdict.ResultLines | ForEach-Object { Write-Host "  $($_.Trim())" }
    return $true
}

function Invoke-AshenRenderSuite {
    param(
        [string]$Filter,
        [string[]]$ExpectedNames,
        [string]$ManifestLabel
    )
    $renderLog = Join-Path $LogDir "automation_render_tests.log"
    if (Test-Path $renderLog) { Remove-Item $renderLog -Force }
    $qaVerifyDir = Join-Path $RepoRoot "Saved\QA\PIEVerify"
    if (Test-Path $qaVerifyDir) {
        Get-ChildItem -Path $qaVerifyDir -Include *.png, *.json -Recurse -File -ErrorAction SilentlyContinue | Remove-Item -Force
    }
    Write-Host "[TESTS][RENDER] Running UE 5.9 Automation (real DX12 PIE, timeout=${RenderTimeoutSeconds}s): $Filter..."
    $procArgs = @(
        "`"$Project`"",
        "`"-ExecCmds=Automation RunTests $Filter; Quit`"",
        "`"-abslog=$renderLog`"",
        "-Windowed", "-ResX=960", "-ResY=540",
        "-NoTextureStreaming", "-NoSplash", "-Unattended", "-NoSound"
    )
    $proc = Start-Process -FilePath $EditorCmd -ArgumentList $procArgs -PassThru -NoNewWindow
    $finished = $proc.WaitForExit($RenderTimeoutSeconds * 1000)
    if (-not $finished) {
        try { $proc.Kill() } catch {}
        Write-Host "[TESTS][RENDER] FAIL — timed out after ${RenderTimeoutSeconds}s (process killed). Log: $renderLog" -ForegroundColor Red
        return $false
    }

    $lines = if (Test-Path $renderLog) { Get-Content -LiteralPath $renderLog } else { @() }
    $verdict = Test-AshenAutomationLog -LogLines $lines -ExpectedNames $ExpectedNames -AllowKnownRenderStartupWarnings
    if ($verdict.AllowlistedWarnings.Count -gt 0) {
        Write-Host "[TESTS][RENDER] Note: $($verdict.AllowlistedWarnings.Count) known UE PIE startup warning(s) allowlisted in CheckVerify.ps1." -ForegroundColor Yellow
    }
    if (-not $verdict.Passed) {
        Write-Host "[TESTS][RENDER] FAIL (Passed=$($verdict.PassedCount), Expected=$($verdict.ExpectedCount), Failed=$($verdict.FailedCount), NameMismatches=$($verdict.NameProblems.Count), LogErrors/Warnings=$($verdict.LogErrors.Count)) — log: $renderLog" -ForegroundColor Red
        $verdict.NameProblems | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
        $verdict.ResultLines | ForEach-Object { Write-Host "  $($_.Trim())" }
        if ($verdict.LogErrors.Count -gt 0) {
            Write-Host "  --- Automation Errors/Warnings ---" -ForegroundColor Red
            $verdict.LogErrors | Select-Object -First 20 | ForEach-Object { Write-Host "  $($_.Trim())" }
        }
        return $false
    }

    # If LiveDungeonGymSmoke ran, enforce the same PIE telemetry thresholds as tools/run_pie_verify.ps1.
    if ($ExpectedNames -contains "AshenPIE.LiveDungeonGymSmoke") {
        $jsonPath = Join-Path $qaVerifyDir "pie_telemetry.json"
        if (-not (Test-Path $jsonPath)) {
            Write-Host "[TESTS][RENDER] FAIL — PIE telemetry JSON missing: $jsonPath" -ForegroundColor Red
            return $false
        }
        $t = Get-Content -LiteralPath $jsonPath -Raw | ConvertFrom-Json
        $tFail = @()
        if ($t.pass -ne $true) { $tFail += "telemetry pass != true" }
        if ($t.mutable_active -ne $true) { $tFail += "mutable_active != true" }
        if ([double]$t.avg_fps -lt $MinAvgFps) { $tFail += "avg_fps ($($t.avg_fps)) < $MinAvgFps" }
        if ([double]$t.player_moved_cm -le 25.0) { $tFail += "player_moved_cm ($($t.player_moved_cm)) <= 25" }
        if (([int]$t.crates_damaged + [int]$t.crates_shattered) -lt 1) { $tFail += "no crates damaged/shattered" }
        if ([int]$t.lit_torches -lt 2) { $tFail += "lit_torches ($($t.lit_torches)) < 2" }
        if ($tFail.Count -gt 0) {
            Write-Host "[TESTS][RENDER] FAIL — PIE telemetry threshold failure(s):" -ForegroundColor Red
            $tFail | ForEach-Object { Write-Host "  - $_" -ForegroundColor Red }
            return $false
        }
        Write-Host "[TESTS][RENDER] PIE telemetry OK (FPS=$($t.avg_fps), Moved=$($t.player_moved_cm)cm, Mutable=$($t.mutable_active))" -ForegroundColor Green
    }

    Write-Host "[TESTS][RENDER] PASS ($($verdict.PassedCount)/$($verdict.ExpectedCount) render tests succeeded, names match $ManifestLabel, 0 automation warnings/errors)" -ForegroundColor Green
    $verdict.ResultLines | ForEach-Object { Write-Host "  $($_.Trim())" }
    return $true
}

if ($hasCustomFilter) {
    $expectedFile = Join-Path $PSScriptRoot "expected_tests.txt"
    $manifest = Read-AshenTestManifest -ManifestPath $expectedFile
    $names = if ($TestFilter -eq $manifest.Filter) { $manifest.Names } else { @() }
    $ok = Invoke-AshenLogicSuite -Filter $TestFilter -ExpectedNames $names -Count $ExpectedCount -ManifestLabel "tools/expected_tests.txt"
    if (-not $ok) { $exitCode = 1 }
} else {
    $logicOk = $true
    $renderOk = $true
    if ($runLogic) {
        $logicManifest = Read-AshenTestManifest -ManifestPath (Join-Path $PSScriptRoot "expected_tests.txt")
        $logicOk = Invoke-AshenLogicSuite -Filter $logicManifest.Filter -ExpectedNames $logicManifest.Names -Count $logicManifest.Names.Count -ManifestLabel "tools/expected_tests.txt"
    }
    if ($runRender) {
        $renderManifest = Read-AshenTestManifest -ManifestPath (Join-Path $PSScriptRoot "expected_render_tests.txt")
        $renderOk = Invoke-AshenRenderSuite -Filter $renderManifest.Filter -ExpectedNames $renderManifest.Names -ManifestLabel "tools/expected_render_tests.txt"
    }
    if (-not $logicOk -or -not $renderOk) {
        $exitCode = 1
    }
}

exit $exitCode
