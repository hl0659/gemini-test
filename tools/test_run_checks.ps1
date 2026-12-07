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

if ($problems.Count -gt 0) {
    Write-Host "[RUN_CHECKS_SELFTEST] FAIL ($($problems.Count) problem(s)):" -ForegroundColor Red
    $problems | ForEach-Object { Write-Host "  - $_" -ForegroundColor Red }
    exit 1
}

Write-Host "[RUN_CHECKS_SELFTEST] OK - clean log passes, 6/6 planted failures caught (missing, extra, fail, zero, unparseable, warning), 2/2 manifests valid" -ForegroundColor Green
exit 0
