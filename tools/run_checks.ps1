<#
.SYNOPSIS
  Quiet one-command verification runner for Ashen Spire (Cold UBT build + C++ Automation Tests).
.EXAMPLE
  .\tools\run_checks.ps1
  .\tools\run_checks.ps1 -SkipBuild
  .\tools\run_checks.ps1 -TestFilter "AshenCombat"
.NOTES
  With the default filter the exact test NAMES that pass must equal tools/expected_tests.txt (a missing, renamed,
  skipped or extra test fails). With a custom -TestFilter only -ExpectedCount (if given) is enforced.
  Machine paths come from tools/AshenEnv.ps1 (needs $env:UE5_ROOT).
#>
param(
    [switch]$SkipBuild,
    [switch]$SkipTests,
    [string]$TestFilter = "AshenCombat+AshenWorld",
    [int]$ExpectedCount = 0
)

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "AshenEnv.ps1")
$RepoRoot = $AshenRepoRoot
$Project = Join-Path $RepoRoot "AshenSpire.uproject"
$BuildBat = Get-AshenBuildBat
$EditorCmd = Get-AshenEditorCmd
$LogDir = Join-Path $RepoRoot "Saved\Logs\Checks"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

$ExpectedNames = @()
$ExpectedFile = Join-Path $PSScriptRoot "expected_tests.txt"
$filterLine = Get-Content $ExpectedFile | Where-Object { $_ -match "^#\s*filter:" } | Select-Object -First 1
$listFilter = if ($filterLine) { ($filterLine -replace "^#\s*filter:\s*", "").Trim() } else { "" }
if ($TestFilter -eq $listFilter) {
    $ExpectedNames = @(Get-Content $ExpectedFile | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith("#") })
    if ($ExpectedNames.Count -eq 0) { Write-Host "[TESTS] FAIL — $ExpectedFile lists no tests" -ForegroundColor Red; exit 1 }
    $ExpectedCount = $ExpectedNames.Count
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
    $nameProblems = @()
    if ($ExpectedNames.Count -gt 0) {
        # UE prints: Test Completed. Result={Success} Name={...} Path={AshenCombat.X.Y}
        $passedNames = @($results | Where-Object { $_.Line -match "Result=\{Success\}" } | ForEach-Object {
            if ($_.Line -match "Path=\{([^}]+)\}") { $Matches[1] } else { "<unparsed: $($_.Line.Trim())>" } })
        $nameProblems += @($ExpectedNames | Where-Object { $passedNames -notcontains $_ } | ForEach-Object { "missing/not passed: $_" })
        $nameProblems += @($passedNames | Where-Object { $ExpectedNames -notcontains $_ } | ForEach-Object { "not in expected_tests.txt: $_" })
    }
    if ($failed -gt 0 -or $passed -eq 0 -or $countMismatch -or $nameProblems.Count -gt 0 -or $testErrors.Count -gt 0) {
        Write-Host "[TESTS] FAIL (Passed=$passed, Expected=$ExpectedCount, Failed=$failed, NameMismatches=$($nameProblems.Count), LogErrors/Warnings=$($testErrors.Count)) — log: $testLog" -ForegroundColor Red
        $nameProblems | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
        $results | ForEach-Object { Write-Host "  $($_.Line.Trim())" }
        if ($testErrors.Count -gt 0) {
            Write-Host "  --- Automation Errors/Warnings ---" -ForegroundColor Red
            $testErrors | Select-Object -First 20 | ForEach-Object { Write-Host "  $($_.Line.Trim())" }
        }
        exit 1
    }
    $nameNote = if ($ExpectedNames.Count -gt 0) { ", names match tools/expected_tests.txt" } else { "" }
    Write-Host "[TESTS] PASS ($passed/$ExpectedCount logic tests succeeded$nameNote, 0 automation warnings/errors)" -ForegroundColor Green
    $results | ForEach-Object { Write-Host "  $($_.Line.Trim())" }
}

exit $exitCode
