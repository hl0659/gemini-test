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
    [string]$TestFilter = "AshenCombat+AshenWorld"
)

$ErrorActionPreference = "Stop"
$Project = "e:\AshenSpire\AshenSpire.uproject"
$BuildBat = "D:\UE5\UE_5.8\Engine\Build\BatchFiles\Build.bat"
$EditorCmd = "D:\UE5\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$LogDir = "e:\AshenSpire\Saved\Logs\Checks"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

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
    Write-Host "[TESTS] Running UE 5.8 Automation: $TestFilter..."
    & $EditorCmd $Project "-ExecCmds=Automation RunTests $TestFilter; Quit" -unattended -nop4 -nosplash -NullRHI -stdout -FullStdOutLogOutput *> $testLog
    $results = Select-String -Path $testLog -Pattern "Test Completed\. Result=\{"
    $passed = ($results | Where-Object { $_.Line -match "Result=\{Success\}" }).Count
    $failed = ($results | Where-Object { $_.Line -notmatch "Result=\{Success\}" }).Count
    if ($failed -gt 0 -or $passed -eq 0) {
        Write-Host "[TESTS] FAIL (Passed=$passed, Failed=$failed) — log: $testLog" -ForegroundColor Red
        $results | ForEach-Object { Write-Host "  $($_.Line.Trim())" }
        exit 1
    }
    Write-Host "[TESTS] PASS ($passed/$passed succeeded)" -ForegroundColor Green
    $results | ForEach-Object { Write-Host "  $($_.Line.Trim())" }
}

exit $exitCode
