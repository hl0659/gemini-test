<#
.SYNOPSIS
  Self-test for tools/CheckVerify.ps1 (used by tools/run_checks.ps1): proves every fail-closed check can fail
  (AGENTS honesty rule 4). Needs no UE installation.
#>
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "CheckVerify.ps1")

$expected = @("AshenCombat.Alpha", "AshenWorld.Beta")
$cleanLog = @(
    "LogAutomationController: Display: Test Completed. Result={Success} Name={Alpha} Path={AshenCombat.Alpha}",
    "LogAutomationController: Display: Test Completed. Result={Success} Name={Beta} Path={AshenWorld.Beta}"
)

$problems = @()

# 1. Exact match passes
$r = Test-AshenAutomationLog -LogLines $cleanLog -ExpectedNames $expected
if (-not $r.Passed) { $problems += "clean log should pass, got fail" }

# 2. Missing expected test fails closed
$missingLog = @($cleanLog[0])
$r = Test-AshenAutomationLog -LogLines $missingLog -ExpectedNames $expected
if ($r.Passed -or ($r.NameProblems -notcontains "missing/not passed: AshenWorld.Beta")) {
    $problems += "missing test did not fail with missing/not passed"
}

# 3. Extra unlisted test fails closed
$extraLog = $cleanLog + @("LogAutomationController: Display: Test Completed. Result={Success} Name={Gamma} Path={AshenCombat.Gamma}")
$r = Test-AshenAutomationLog -LogLines $extraLog -ExpectedNames $expected
if ($r.Passed -or ($r.NameProblems -notcontains "not in expected manifest: AshenCombat.Gamma")) {
    $problems += "extra test did not fail with not in expected manifest"
}

# 4. Result={Fail} fails closed
$failLog = @(
    $cleanLog[0],
    "LogAutomationController: Display: Test Completed. Result={Fail} Name={Beta} Path={AshenWorld.Beta}"
)
$r = Test-AshenAutomationLog -LogLines $failLog -ExpectedNames $expected
if ($r.Passed -or $r.FailedCount -ne 1) {
    $problems += "Result={Fail} did not fail"
}

# 5. Zero results fails closed
$r = Test-AshenAutomationLog -LogLines @("LogInit: Display: Engine initialized") -ExpectedNames $expected
if ($r.Passed -or $r.PassedCount -ne 0) {
    $problems += "zero results did not fail"
}

# 6. Unparseable Path={} fails closed
$badPathLog = @(
    $cleanLog[0],
    "LogAutomationController: Display: Test Completed. Result={Success} Name={Beta}"
)
$r = Test-AshenAutomationLog -LogLines $badPathLog -ExpectedNames $expected
if ($r.Passed -or ($r.NameProblems.Count -eq 0)) {
    $problems += "unparseable Path did not fail"
}

# 7. AutomationController Warning fails closed (even when AllowKnownRenderStartupWarnings is set for non-allowlisted warnings)
$warnLog = $cleanLog + @("LogAutomationController: Warning: Something sketchy happened")
$r = Test-AshenAutomationLog -LogLines $warnLog -ExpectedNames $expected
if ($r.Passed -or $r.LogErrors.Count -ne 1) {
    $problems += "AutomationController Warning did not fail"
}
$rRender = Test-AshenAutomationLog -LogLines $warnLog -ExpectedNames $expected -AllowKnownRenderStartupWarnings
if ($rRender.Passed -or $rRender.LogErrors.Count -ne 1) {
    $problems += "Non-allowlisted AutomationController Warning did not fail under AllowKnownRenderStartupWarnings"
}

# 7b. Allowlisted PIE startup warning MUST fail in -Logic (no flag) and pass ONLY when -AllowKnownRenderStartupWarnings is set
$allowedWarnLog = $cleanLog + @("LogAutomationController: Warning: LogCrowdFollowing: Unable to find RecastNavMesh instance while trying to create UCrowdManager instance [log]")
$rLogic = Test-AshenAutomationLog -LogLines $allowedWarnLog -ExpectedNames $expected
if ($rLogic.Passed -or $rLogic.LogErrors.Count -ne 1) {
    $problems += "Allowlisted render warning did not fail in strict -Logic mode"
}
$rRenderAllowed = Test-AshenAutomationLog -LogLines $allowedWarnLog -ExpectedNames $expected -AllowKnownRenderStartupWarnings
if (-not $rRenderAllowed.Passed -or $rRenderAllowed.AllowlistedWarnings.Count -ne 1) {
    $problems += "Allowlisted render warning did not pass when -AllowKnownRenderStartupWarnings was set"
}

# 8. Real manifest files parse cleanly
foreach ($mf in @("expected_tests.txt", "expected_render_tests.txt")) {
    $p = Join-Path $PSScriptRoot $mf
    try {
        $m = Read-AshenTestManifest -ManifestPath $p
        if (-not $m.Filter -or $m.Names.Count -eq 0) { $problems += "manifest $mf empty" }
    } catch {
        $problems += "manifest $mf failed to parse: $_"
    }
}

# 9. Polite Unreal jobs (tools/AshenEnv.ps1): the UBT config writer and the priority wrapper can fail
# Capture-size check: right size passes; wrong size and an empty folder fail closed.
$sizeChecks = 0
$capDir = Join-Path ([System.IO.Path]::GetTempPath()) ("ashen_caps_" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force -Path $capDir | Out-Null
function New-FakePng([string]$Path, [int]$W, [int]$H) {
    $wh = [System.BitConverter]::GetBytes([int]$W)[3..0] + [System.BitConverter]::GetBytes([int]$H)[3..0]  # big-endian
    $b = [byte[]](@(0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 13) + [System.Text.Encoding]::ASCII.GetBytes("IHDR") + $wh)
    [System.IO.File]::WriteAllBytes($Path, $b)
}
try {
    $since = (Get-Date).AddSeconds(-5)
    $r = Test-AshenCaptureSizes -Root $capDir -Since $since; $sizeChecks++
    if ($r.Passed) { $problems += "capture-size check passed an empty folder" }
    New-FakePng (Join-Path $capDir "a.png") 1280 722
    $r = Test-AshenCaptureSizes -Root $capDir -Since $since; $sizeChecks++
    if (-not $r.Passed -or $r.Histogram -ne "1280x722=1") { $problems += "capture-size check failed a 1280x722 capture ($($r.Histogram))" }
    New-FakePng (Join-Path $capDir "b.png") 1280 690
    $r = Test-AshenCaptureSizes -Root $capDir -Since $since; $sizeChecks++
    if ($r.Passed) { $problems += "capture-size check passed a 1280x690 capture" }
} finally { Remove-Item -LiteralPath $capDir -Recurse -Force }

. (Join-Path $PSScriptRoot "AshenEnv.ps1")
$politeChecks = 0
$realRoot = $AshenRepoRoot
$AshenRepoRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("ashen_polite_" + [guid]::NewGuid().ToString("N"))
$cfg = Join-Path $AshenRepoRoot "Saved\UnrealBuildTool\BuildConfiguration.xml"
try {
    $env:ASHEN_UE_PRIORITY = ""
    $null = Install-AshenUbtConfig; $politeChecks++
    $txt = if (Test-Path -LiteralPath $cfg) { Get-Content -LiteralPath $cfg -Raw } else { "" }
    if ($txt -notmatch "<MaxParallelActions>24</MaxParallelActions>" -or $txt -notmatch "<ProcessPriority>BelowNormal</ProcessPriority>") {
        $problems += "Install-AshenUbtConfig did not write MaxParallelActions=24 + ProcessPriority=BelowNormal"
    }
    $stamp = (Get-Item -LiteralPath $cfg).LastWriteTimeUtc
    Start-Sleep -Milliseconds 50
    $null = Install-AshenUbtConfig; $politeChecks++
    if ((Get-Item -LiteralPath $cfg).LastWriteTimeUtc -ne $stamp) { $problems += "Install-AshenUbtConfig rewrote an up-to-date file (not idempotent)" }
    Set-Content -LiteralPath $cfg -Value "<?xml version=`"1.0`" encoding=`"utf-8`" ?>`n<Configuration xmlns=`"https://www.unrealengine.com/BuildConfiguration`">`n</Configuration>"
    $null = Install-AshenUbtConfig; $politeChecks++
    if ((Get-Content -LiteralPath $cfg -Raw) -notmatch "<ProcessPriority>") { $problems += "Install-AshenUbtConfig did not replace UBT's empty default file" }
    $hand = "<Configuration><BuildConfiguration><MaxParallelActions>8</MaxParallelActions></BuildConfiguration></Configuration>"
    Set-Content -LiteralPath $cfg -Value $hand
    $null = Install-AshenUbtConfig 3>$null; $politeChecks++
    if ((Get-Content -LiteralPath $cfg -Raw).Trim() -ne $hand) { $problems += "Install-AshenUbtConfig overwrote a hand-edited file" }
    $env:ASHEN_UE_PRIORITY = "Bogus"
    $threw = $false; try { $null = Get-AshenUEPriority } catch { $threw = $true }; $politeChecks++
    if (-not $threw) { $problems += "Get-AshenUEPriority accepted ASHEN_UE_PRIORITY=Bogus" }
    $env:ASHEN_UE_PRIORITY = ""
    if ($env:OS -eq "Windows_NT") {  # Linux CI cannot raise a lowered nice value back, so this case is Windows-only
        $before = [System.Diagnostics.Process]::GetCurrentProcess().PriorityClass
        $child = Invoke-AshenPolite { & powershell.exe -NoProfile -Command "[System.Diagnostics.Process]::GetCurrentProcess().PriorityClass.ToString()" }
        $politeChecks++
        if ("$child".Trim() -ne "BelowNormal") { $problems += "child of Invoke-AshenPolite ran at '$child', expected BelowNormal" }
        if ([System.Diagnostics.Process]::GetCurrentProcess().PriorityClass -ne $before) { $problems += "Invoke-AshenPolite did not restore the caller's priority" }
    }
} finally {
    $env:ASHEN_UE_PRIORITY = ""
    if (Test-Path -LiteralPath $AshenRepoRoot) { Remove-Item -LiteralPath $AshenRepoRoot -Recurse -Force }
    $AshenRepoRoot = $realRoot
}

if ($problems.Count -gt 0) {
    Write-Host "[RUN_CHECKS_SELFTEST] FAIL ($($problems.Count) problem(s)):" -ForegroundColor Red
    $problems | ForEach-Object { Write-Host "  - $_" -ForegroundColor Red }
    exit 1
}

Write-Host "[RUN_CHECKS_SELFTEST] OK - clean log passes, 6/6 planted failures caught (missing, extra, fail, zero, unparseable, warning), 2/2 manifests valid, $politeChecks polite-job helper checks, $sizeChecks capture-size checks" -ForegroundColor Green
exit 0
