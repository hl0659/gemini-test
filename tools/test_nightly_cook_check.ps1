<#
.SYNOPSIS
  Self-test for tools/nightly_cook_check.ps1 (Windows; needs no UE install and never touches the Task Scheduler).
  Proves: the script parses and uses no PowerShell-7-only syntax, -DryRun validates env and prints the exact commands
  without launching anything, bad env/maps/time fail non-zero, and the verdict/prune helpers can fail.
  Run: powershell -File tools\test_nightly_cook_check.ps1
#>
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$nightly = Join-Path $here "nightly_cook_check.ps1"
$hostExe = (Get-Process -Id $PID).Path
$problems = @()
$count = 0
function Assert-That { param([bool]$Cond, [string]$Msg) $script:count++; if (-not $Cond) { $script:problems += $Msg } }

# --- 1. static: parses, ASCII only, no PS7-only operators ------------------------------------------------------------
$tokens = $null; $errs = $null
$null = [System.Management.Automation.Language.Parser]::ParseFile($nightly, [ref]$tokens, [ref]$errs)
Assert-That ($errs.Count -eq 0) "nightly_cook_check.ps1 has $($errs.Count) parse error(s): $($errs | Select-Object -First 1)"
$bad = @($tokens | Where-Object { $_.Kind.ToString() -in @("AndAnd", "OrOr", "QuestionQuestion", "QuestionQuestionEquals", "QuestionDot", "QuestionLBracket") })
Assert-That ($bad.Count -eq 0) "PowerShell-7-only operator(s) used: $(($bad | ForEach-Object { $_.Text }) -join ' ')"
$bytes = [System.IO.File]::ReadAllBytes($nightly)
$hasBom = ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)
Assert-That ($hasBom -or -not ($bytes | Where-Object { $_ -gt 127 })) "non-ASCII bytes without a BOM: Windows PowerShell 5.1 would misread the file"

# --- 2. helpers via dot-sourcing (main is guarded, nothing runs) -----------------------------------------------------
. $nightly
$m =ConvertTo-AshenMapList -Raw @("A_1+B,C", "B", " D ")
Assert-That (($m -join ",") -eq "A_1,B,C,D") "ConvertTo-AshenMapList splits/dedupes: got '$($m -join ',')'"
$threw = $false; try { $null = ConvertTo-AshenMapList -Raw @("Bad/Name") } catch { $threw = $true }
Assert-That $threw "invalid map name must throw"
$threw = $false; try { $null = ConvertTo-AshenMapList -Raw @("", " ") } catch { $threw = $true }
Assert-That $threw "empty -Maps must throw"
Assert-That ((Join-AshenArgs @("a", "b c", "")) -eq 'a "b c" ""') "Join-AshenArgs quoting: $(Join-AshenArgs @('a','b c',''))"

$goodLog = @("LogCook: Display: Cooked 3 packages", "AutomationTool exiting with ExitCode=0 (Success)", "BUILD SUCCESSFUL")
Assert-That ((Test-AshenCookResult -LogLines $goodLog -ExitCode 0 -MissingOrStaleMaps @()).Passed) "clean cook should pass"
Assert-That (-not (Test-AshenCookResult -LogLines $goodLog -ExitCode 1 -MissingOrStaleMaps @()).Passed) "non-zero RunUAT exit must fail"
Assert-That (-not (Test-AshenCookResult -LogLines ($goodLog + "LogCook: Error: Failed to save a package") -ExitCode 0 -MissingOrStaleMaps @()).Passed) "'Error:' line must fail"
Assert-That (-not (Test-AshenCookResult -LogLines ($goodLog + "Cook failed.") -ExitCode 0 -MissingOrStaleMaps @()).Passed) "'Cook failed' must fail"
Assert-That (-not (Test-AshenCookResult -LogLines ($goodLog + "Failure - 2 error(s), 0 warning(s)") -ExitCode 0 -MissingOrStaleMaps @()).Passed) "error summary must fail"
Assert-That ((Test-AshenCookResult -LogLines ($goodLog + "Success - 0 error(s), 4 warning(s)") -ExitCode 0 -MissingOrStaleMaps @()).Passed) "'0 error(s)' must not be a false positive"
Assert-That (-not (Test-AshenCookResult -LogLines $goodLog -ExitCode 0 -MissingOrStaleMaps @("L_X")).Passed) "missing/stale cooked map must fail"
Assert-That (-not (Test-AshenCookResult -LogLines @() -ExitCode 0 -MissingOrStaleMaps @()).Passed) "empty cook log must fail"

$pyStep = @{ Name = "x"; Markers = @('\[CHECK_REPO\] OK'); Kind = "python"; TimeoutMin = 1 }
$v = @(Get-AshenStepVerdict -Result @{ Step = $pyStep; ExitCode = 0; TimedOut = $false; Lines = @("nothing useful") } -ResolvedMaps @() -RunStart (Get-Date))
Assert-That ($v.Count -eq 1 -and $v[0] -match "marker missing") "exit 0 without success marker must fail: $v"
$v = @(Get-AshenStepVerdict -Result @{ Step = $pyStep; ExitCode = 0; TimedOut = $false; Lines = @("[CHECK_REPO] OK - fine") } -ResolvedMaps @() -RunStart (Get-Date))
Assert-That ($v.Count -eq 0) "exit 0 + marker should pass: $v"
$v = @(Get-AshenStepVerdict -Result @{ Step = $pyStep; ExitCode = 1; TimedOut = $false; Lines = @("[CHECK_REPO] OK - fine") } -ResolvedMaps @() -RunStart (Get-Date))
Assert-That ($v.Count -eq 1) "non-zero exit must fail even with the marker present: $v"

# Real process runner: exit code and timeout are honoured.
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("ashen_nightly_selftest_" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $tmp | Out-Null
try {
    $s1 = @{ Name = "exit3"; Exe = $hostExe; Args = @("-NoProfile", "-Command", "Write-Output HELLO_MARKER; exit 3"); Log = "t1.log"; Markers = @(); TimeoutMin = 1; Kind = "python" }
    $r1 = Invoke-AshenNightlyStep -Step $s1 -OutDir $tmp
    Assert-That ($r1.ExitCode -eq 3) "step exit code should be 3, got $($r1.ExitCode)"
    Assert-That (($r1.Lines -join "`n") -match "HELLO_MARKER") "step stdout should be captured in the log"
    $s2 = @{ Name = "sleep"; Exe = $hostExe; Args = @("-NoProfile", "-Command", "Start-Sleep -Seconds 60"); Log = "t2.log"; Markers = @(); TimeoutMin = 0.05; Kind = "python" }
    $r2 = Invoke-AshenNightlyStep -Step $s2 -OutDir $tmp
    Assert-That ($r2.TimedOut -and $r2.ExitCode -ne 0) "a hung step must be killed and reported as timed out"
    $s3 = @{ Name = "nolaunch"; Exe = (Join-Path $tmp "does_not_exist.exe"); Args = @(); Log = "t3.log"; Markers = @(); TimeoutMin = 1; Kind = "python" }
    $r3 = Invoke-AshenNightlyStep -Step $s3 -OutDir $tmp
    Assert-That ($r3.ExitCode -ne 0) "an unlaunchable step must fail, got exit $($r3.ExitCode)"

    # Pruning keeps the newest N timestamped folders and nothing else gets deleted.
    $pruneDir = Join-Path $tmp "PruneRuns"   # NOT $nightly: that variable holds the script path used by Invoke-Nightly
    New-Item -ItemType Directory -Path $pruneDir | Out-Null
    1..10 | ForEach-Object { New-Item -ItemType Directory -Path (Join-Path $pruneDir ("202612{0:D2}-030000" -f $_)) | Out-Null }
    New-Item -ItemType Directory -Path (Join-Path $pruneDir "keep_me_not_a_timestamp") | Out-Null
    $dry = Remove-AshenOldNightlyRuns -Root $pruneDir -KeepCount 7 -WhatIfOnly
    Assert-That ($dry.Count -eq 3 -and @(Get-ChildItem $pruneDir -Directory).Count -eq 11) "WhatIfOnly must report 3 and delete nothing"
    $gone = Remove-AshenOldNightlyRuns -Root $pruneDir -KeepCount 7
    $left = @(Get-ChildItem $pruneDir -Directory | ForEach-Object { $_.Name })
    Assert-That ($gone.Count -eq 3 -and ($gone -contains "20261201-030000") -and ($left -notcontains "20261203-030000")) "oldest 3 should be pruned, got $($gone -join ',')"
    Assert-That (($left -contains "20261210-030000") -and ($left -contains "keep_me_not_a_timestamp") -and $left.Count -eq 8) "newest 7 + non-timestamp folder must remain: $($left -join ',')"

    # --- 3. end-to-end -DryRun against a fake UE install -------------------------------------------------------------
    $fakeUE = Join-Path $tmp "FakeUE"
    $sentinel = Join-Path $tmp "uat_was_launched.txt"
    foreach ($d in @("Engine\Build\BatchFiles", "Engine\Binaries\Win64")) { New-Item -ItemType Directory -Path (Join-Path $fakeUE $d) -Force | Out-Null }
    Set-Content -LiteralPath (Join-Path $fakeUE "Engine\Build\BatchFiles\RunUAT.bat") -Value "@echo launched> `"$sentinel`"" -Encoding ASCII
    Set-Content -LiteralPath (Join-Path $fakeUE "Engine\Build\BatchFiles\Build.bat") -Value "@echo launched> `"$sentinel`"" -Encoding ASCII
    Set-Content -LiteralPath (Join-Path $fakeUE "Engine\Binaries\Win64\UnrealEditor-Cmd.exe") -Value "fake" -Encoding ASCII
    $nightlyRoot = Join-Path (Resolve-Path (Join-Path $here "..")).Path "Saved\QA\Nightly"
    $nightlyBefore = if (Test-Path $nightlyRoot) { @(Get-ChildItem $nightlyRoot).Count } else { -1 }
    $savedUE = $env:UE5_ROOT
    $savedReview = $env:ASHEN_REVIEW_DIR

    function Invoke-Nightly { param([string[]]$ScriptArgs)
        $o = & $hostExe -NoProfile -ExecutionPolicy Bypass -File $nightly @ScriptArgs | Out-String
        return @{ Code = $LASTEXITCODE; Out = $o }
    }
    try {
        $env:UE5_ROOT = $fakeUE
        $env:ASHEN_REVIEW_DIR = Join-Path $tmp "Review\Current"   # cook output/DDC paths derive from it (never created by -DryRun)
        $r = Invoke-Nightly @("-DryRun", "-Cook")
        Assert-That ($r.Code -eq 0) "dry-run with a valid env should exit 0, got $($r.Code):`n$($r.Out)"
        foreach ($needle in @("tools/check_repo.py", "tools/test_check_lfs_diff.py", "run_checks.ps1", " -All", "BuildCookRun", "-platform=Win64",
                              "-clientconfig=Development", "-cook", "-skipbuild", "-unattended", "-utf8output",
                              "-map=/Game/Maps/L_CombatTestRoom+/Game/Maps/L_DungeonGym+/Game/Maps/L_MiniDungeon", "AshenSpire.uproject")) {
            Assert-That ($r.Out.Contains($needle)) "dry-run output should contain '$needle'"
        }
        $r = Invoke-Nightly @("-DryRun", "-SkipRender")
        Assert-That ($r.Code -eq 0 -and $r.Out.Contains(" -Logic") -and -not $r.Out.Contains(" -All") -and -not $r.Out.Contains("BuildCookRun")) "-SkipRender dry-run: -Logic only, no cook (exit $($r.Code))"
        $r = Invoke-Nightly @("-DryRun", "-Cook", "-Maps", "L_MiniDungeon,L_DungeonGym")
        Assert-That ($r.Code -eq 0 -and $r.Out.Contains("-map=/Game/Maps/L_MiniDungeon+/Game/Maps/L_DungeonGym")) "-Maps should be honoured (exit $($r.Code))"
        $r = Invoke-Nightly @("-DryRun", "-Cook", "-Maps", "L_DoesNotExist")
        Assert-That ($r.Code -ne 0 -and $r.Out.Contains("not found")) "unknown map must fail the dry-run (exit $($r.Code))"
        $r = Invoke-Nightly @("-DryRun", "-Cook", "-Maps", "Bad/Name")
        Assert-That ($r.Code -ne 0) "invalid map name must fail (exit $($r.Code))"
        $r = Invoke-Nightly @("-DryRun", "-InstallScheduledTask", "-TaskTime", "25:99")
        Assert-That ($r.Code -ne 0) "invalid -TaskTime must fail (exit $($r.Code))"
        $taskBefore = $null -ne (Get-ScheduledTask -TaskName "AshenSpire-NightlyCheck" -ErrorAction SilentlyContinue)
        $r = Invoke-Nightly @("-DryRun", "-InstallScheduledTask", "-TaskTime", "03:00", "-Cook")
        $taskAfter = $null -ne (Get-ScheduledTask -TaskName "AshenSpire-NightlyCheck" -ErrorAction SilentlyContinue)
        Assert-That ($r.Code -eq 0 -and $r.Out.Contains("not registering anything") -and $r.Out.Contains("AshenSpire-NightlyCheck")) "dry-run install should preview only (exit $($r.Code))"
        Assert-That ($r.Out -match 'action: \S*conhost\.exe --headless ') "the scheduled task must start hidden via conhost --headless"
        Assert-That ($taskBefore -eq $taskAfter) "-DryRun must not change the scheduler (before=$taskBefore after=$taskAfter)"

        Remove-Item Env:\ASHEN_REVIEW_DIR
        $r = Invoke-Nightly @("-DryRun", "-Cook")
        Assert-That ($r.Code -ne 0 -and $r.Out.Contains("ASHEN_REVIEW_DIR is not set")) "-Cook without ASHEN_REVIEW_DIR must fail (exit $($r.Code))"
        Assert-That (-not (Test-Path (Join-Path $tmp "Review"))) "dry-run must not create the review/cache folders"
        Remove-Item Env:\UE5_ROOT
        $r = Invoke-Nightly @("-DryRun")
        Assert-That ($r.Code -ne 0 -and $r.Out.Contains("UE5_ROOT is not set")) "missing UE5_ROOT must fail (exit $($r.Code))"
        $env:UE5_ROOT = Join-Path $tmp "no_such_ue"
        $r = Invoke-Nightly @("-DryRun")
        Assert-That ($r.Code -ne 0) "bogus UE5_ROOT must fail (exit $($r.Code))"
    } finally {
        if ($null -eq $savedUE) { Remove-Item Env:\UE5_ROOT -ErrorAction SilentlyContinue } else { $env:UE5_ROOT = $savedUE }
        if ($null -eq $savedReview) { Remove-Item Env:\ASHEN_REVIEW_DIR -ErrorAction SilentlyContinue } else { $env:ASHEN_REVIEW_DIR = $savedReview }
    }
    Assert-That (-not (Test-Path $sentinel)) "dry-run must never launch RunUAT/Build"
    $nightlyAfter = if (Test-Path $nightlyRoot) { @(Get-ChildItem $nightlyRoot).Count } else { -1 }
    Assert-That ($nightlyBefore -eq $nightlyAfter) "dry-run must not write to Saved\QA\Nightly (before=$nightlyBefore after=$nightlyAfter)"
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}

if ($count -lt 35) { $problems += "only $count assertions ran - expected >= 35" }
if ($problems.Count -gt 0) {
    Write-Host "[NIGHTLY_SELFTEST] FAIL - $($problems.Count) problem(s)" -ForegroundColor Red
    $problems | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
    exit 1
}
Write-Host "[NIGHTLY_SELFTEST] OK - $count assertions" -ForegroundColor Green
exit 0
