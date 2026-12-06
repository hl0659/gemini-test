<#
.SYNOPSIS
  Quiet one-command verification runner for Ashen Spire (Cold UBT build + C++ Automation Tests).
.EXAMPLE
  .\tools\run_checks.ps1
  .\tools\run_checks.ps1 -SkipBuild
  .\tools\run_checks.ps1 -TestFilter "AshenCombat"
#>
param(
    [switch]$SkipBuild,
    [switch]$SkipTests,
    [string]$TestFilter = "AshenCombat+AshenWorld",
    [int]$ExpectedCount = 0
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
$Project = Join-Path $RepoRoot "AshenSpire.uproject"
$BuildBat = "D:\UE5\UE_5.9\Engine\Build\BatchFiles\Build.bat"
$EditorCmd = "D:\UE5\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$LogDir = Join-Path $RepoRoot "Saved\Logs\Checks"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

if ($ExpectedCount -le 0 -and $TestFilter -eq "AshenCombat+AshenWorld") {
    $ExpectedCount = 22  # +1: AshenCombat.AI.HonestTimingAndPoise (Milestone A1)
}

$exitCode = 0

if (-not $SkipBuild) {
    $ueRunning = Get-Process -Name "UnrealEditor*" -ErrorAction SilentlyContinue
    if ($ueRunning) {
        Write-Host "[BUILD] SKIPPED/BLOCKED — UnrealEditor is open (PID $($ueRunning.Id -join ',')). Close Editor or use Live Coding." -ForegroundColor Yellow
        $exitCode = 2
    } else {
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
}

if (-not $SkipTests -and $exitCode -eq 0) {
    $testLog = Join-Path $LogDir "automation_tests.log"
    if (Test-Path $testLog) { Remove-Item $testLog -Force }
    Write-Host "[TESTS] Running UE 5.9 Automation: $TestFilter (Note: -NullRHI logic suite only; does NOT test Mutable rendering or visuals)..."
    & $EditorCmd $Project "-ExecCmds=Automation RunTests $TestFilter; Quit" -unattended -nop4 -nosplash -NullRHI -stdout -FullStdOutLogOutput *> $testLog
    $results = Select-String -Path $testLog -Pattern "Test Completed\. Result=\{"
    $passed = ($results | Where-Object { $_.Line -match "Result=\{Success\}" }).Count
    $failed = ($results | Where-Object { $_.Line -notmatch "Result=\{Success\}" }).Count
    $testErrors = Select-String -Path $testLog -Pattern "LogAutomationController:\s*(Error|Warning):|LogAshenCombat:\s*Error:"
    $countMismatch = ($ExpectedCount -gt 0 -and $passed -ne $ExpectedCount)
    if ($failed -gt 0 -or $passed -eq 0 -or $countMismatch -or $testErrors.Count -gt 0) {
        Write-Host "[TESTS] FAIL (Passed=$passed, Expected=$ExpectedCount, Failed=$failed, LogErrors/Warnings=$($testErrors.Count)) — log: $testLog" -ForegroundColor Red
        $results | ForEach-Object { Write-Host "  $($_.Line.Trim())" }
        if ($testErrors.Count -gt 0) {
            Write-Host "  --- Automation Errors/Warnings ---" -ForegroundColor Red
            $testErrors | Select-Object -First 20 | ForEach-Object { Write-Host "  $($_.Line.Trim())" }
        }
        exit 1
    }
    Write-Host "[TESTS] PASS ($passed/$ExpectedCount logic tests succeeded, 0 automation warnings/errors)" -ForegroundColor Green
    $results | ForEach-Object { Write-Host "  $($_.Line.Trim())" }
}

exit $exitCode
