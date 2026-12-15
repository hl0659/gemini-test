<#
.SYNOPSIS
  Local nightly Windows check: repo invariants -> LFS guard self-test -> UE build + Automation (run_checks.ps1)
  -> optional cook smoke (RunUAT BuildCookRun). Windows PowerShell 5.1 compatible. Needs UE5_ROOT (tools/AshenEnv.ps1).
.DESCRIPTION
  Steps, in order (every step runs even if an earlier one failed; the run fails if ANY step fails):
    1. python tools/check_repo.py
    2. python tools/test_check_lfs_diff.py
    3. tools/run_checks.ps1 -All   (-Logic when -SkipRender)         [builds the editor target once]
    4. -Cook only: RunUAT.bat BuildCookRun ... -cook -skipbuild -map=<Maps>
  A step passes only when its exit code is 0 AND its log holds the success marker (cook: no error lines and every
  requested map was re-cooked during this run). Output: Saved/QA/Nightly/<yyyyMMdd-HHmmss>/{summary.md,summary.json,
  *.log, logs/}; only the newest -Keep (7) timestamped folders are kept.
  Exit codes: 0 all steps passed, 1 a step failed, 2 environment/preflight problem (nothing was run).
  Automated results are not visual sign-off: only Hayden approves visual work (AGENTS.md).
.PARAMETER SkipRender   Run the -Logic suite only (no real-PIE render tests).
.PARAMETER Cook         Add the cook smoke step.
.PARAMETER Maps         Maps to cook (names; comma or + separated). Default: L_CombatTestRoom, L_DungeonGym, L_MiniDungeon.
.PARAMETER DryRun       Validate env/paths and print the exact commands; launches nothing and writes nothing.
.PARAMETER InstallScheduledTask  Register the daily Windows task AshenSpire-NightlyCheck (current user, only when
                        logged on, so render tests have a desktop) and exit. Never touches the scheduler otherwise.
.PARAMETER TaskTime     Daily start time for -InstallScheduledTask, 24h HH:mm (default 03:00).
.EXAMPLE
  .\tools\nightly_cook_check.ps1 -DryRun -Cook
  .\tools\nightly_cook_check.ps1 -SkipRender
  .\tools\nightly_cook_check.ps1 -Cook -Maps L_CombatTestRoom,L_MiniDungeon
  .\tools\nightly_cook_check.ps1 -InstallScheduledTask -Cook -TaskTime 03:00
#>
[CmdletBinding()]
param(
    [switch]$SkipRender,
    [switch]$Cook,
    [string[]]$Maps = @("L_CombatTestRoom", "L_DungeonGym", "L_MiniDungeon"),
    [switch]$DryRun,
    [switch]$InstallScheduledTask,
    [string]$TaskTime = "03:00",
    [ValidateRange(1, 365)][int]$Keep = 7,
    [ValidateRange(5, 720)][int]$StepTimeoutMinutes = 90,
    [ValidateRange(5, 720)][int]$CookTimeoutMinutes = 120
)

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "AshenEnv.ps1")

$TaskName = "AshenSpire-NightlyCheck"
# Lines that mean a cook/UAT run went wrong even if the process still exited 0.
$CookErrorPattern = '(?i)(\bError:|\bERROR:|Fatal error|Unhandled exception|BUILD FAILED|Cook failed|Failed to cook|ExitCode=[1-9]|Assertion failed|Failure - [0-9]+ error|(?<![0-9])[1-9][0-9]* error\(s\))'

function ConvertTo-AshenMapList {
    param([string[]]$Raw)
    $names = @()
    foreach ($item in $Raw) {
        foreach ($n in ($item -split '[,+;\s]+')) {
            if ($n -ne "") { $names += $n }
        }
    }
    $names = @($names | Select-Object -Unique)
    if ($names.Count -eq 0) { throw "-Maps is empty." }
    foreach ($n in $names) {
        if ($n -notmatch '^[A-Za-z0-9_]+$') { throw "Invalid map name '$n' (letters, digits, underscore only)." }
    }
    return $names
}

# Map name -> @{ Name; Package (the /Game package path); Rel (path under Content\) }. Exactly one .umap with that name must exist.
function Resolve-AshenMap {
    param([string]$Name)
    $content = Join-Path $AshenRepoRoot "Content"
    $hits = @(Get-ChildItem -LiteralPath $content -Recurse -File -Filter "$Name.umap" -ErrorAction SilentlyContinue)
    if ($hits.Count -eq 0) { throw "Map '$Name' not found under Content\ ($Name.umap)." }
    if ($hits.Count -gt 1) { throw "Map name '$Name' is ambiguous: $($hits.FullName -join '; ')" }
    $rel = $hits[0].FullName.Substring($content.Length).TrimStart('\', '/')
    $pkg = "/Game/" + ($rel -replace '\.umap$', '' -replace '\\', '/')
    return @{ Name = $Name; Package = $pkg; Rel = $rel }
}

function Join-AshenArgs {
    param([string[]]$ArgList)
    ($ArgList | ForEach-Object { if ($_ -eq "" -or $_ -match '[\s"]') { '"' + ($_ -replace '"', '\"') + '"' } else { $_ } }) -join ' '
}

function Get-AshenPython {
    $py = Get-Command python -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($py) { return @{ Exe = $py.Source; Pre = @() } }
    $launcher = Get-Command py -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($launcher) { return @{ Exe = $launcher.Source; Pre = @("-3") } }
    return $null
}

# Steps = ordered list of @{ Name; Exe; Args; Log; Markers (all must appear in the log); TimeoutMin; Kind }.
function New-AshenNightlyPlan {
    param([bool]$SkipRenderFlag, [bool]$CookFlag, [string[]]$MapNames)
    $steps = @()
    $py = Get-AshenPython
    $pyExe = if ($py) { $py.Exe } else { "python" }
    $pyPre = if ($py) { $py.Pre } else { @() }
    $steps += @{ Name = "check_repo"; Exe = $pyExe; Args = $pyPre + @("tools/check_repo.py"); Log = "01_check_repo.log"
                 Markers = @('\[CHECK_REPO\] OK'); TimeoutMin = 10; Kind = "python" }
    $steps += @{ Name = "test_check_lfs_diff"; Exe = $pyExe; Args = $pyPre + @("tools/test_check_lfs_diff.py"); Log = "02_test_check_lfs_diff.log"
                 Markers = @('\[CHECK_LFS_DIFF_SELFTEST\] OK'); TimeoutMin = 10; Kind = "python" }
    $hostExe = (Get-Process -Id $PID).Path
    $mode = if ($SkipRenderFlag) { "-Logic" } else { "-All" }
    $markers = @('\[BUILD\] PASS', '\[TESTS\] PASS')
    if (-not $SkipRenderFlag) { $markers += '\[TESTS\]\[RENDER\] PASS' }
    $steps += @{ Name = "run_checks $mode"; Exe = $hostExe
                 Args = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", (Join-Path $AshenRepoRoot "tools\run_checks.ps1"), $mode)
                 Log = "03_run_checks.log"; Markers = $markers; TimeoutMin = $StepTimeoutMinutes; Kind = "checks" }
    if ($CookFlag) {
        $pkgs = @()
        foreach ($m in $MapNames) { $pkgs += (Resolve-AshenMap -Name $m).Package }
        $uatArgs = @("BuildCookRun", "-project=$AshenProject", "-noP4", "-platform=Win64", "-clientconfig=Development",
                     "-cook", "-skipbuild", "-unattended", "-utf8output", ("-map=" + ($pkgs -join "+")))
        # An unset UE5_ROOT is reported by preflight; keep the plan printable for -DryRun anyway.
        $uatBat = try { Get-AshenRunUATBat } catch { "<UE5_ROOT>\Engine\Build\BatchFiles\RunUAT.bat" }
        $steps += @{ Name = "cook smoke"; Exe = $uatBat; Args = $uatArgs; Log = "04_cook.log"
                     Markers = @(); TimeoutMin = $CookTimeoutMinutes; Kind = "cook" }
    }
    return $steps
}

# Fail-closed verdict for a cook run. Pure function (log lines + facts in, verdict out) so it can be self-tested.
function Test-AshenCookResult {
    param([string[]]$LogLines, [int]$ExitCode, [string[]]$MissingOrStaleMaps)
    $problems = @()
    if ($ExitCode -ne 0) { $problems += "RunUAT exit code $ExitCode (expected 0)" }
    $errs = @($LogLines | Where-Object { $_ -match $CookErrorPattern })
    if ($errs.Count -gt 0) { $problems += "$($errs.Count) error line(s) in cook log, first: $($errs[0].Trim())" }
    if (@($LogLines).Count -eq 0) { $problems += "cook log is empty (UAT produced no output)" }
    foreach ($m in $MissingOrStaleMaps) { $problems += "cooked map not (re)produced during this run: $m" }
    return @{ Passed = ($problems.Count -eq 0); Problems = $problems; ErrorLines = $errs }
}

function Get-AshenCookedMapFiles {
    param([object[]]$ResolvedMaps)
    $root = Join-Path $AshenRepoRoot "Saved\Cooked"
    $found = @{}
    foreach ($m in $ResolvedMaps) {
        $found[$m.Name] = @()
        if (Test-Path -LiteralPath $root) {
            $suffix = "\Content\" + $m.Rel
            $found[$m.Name] = @(Get-ChildItem -LiteralPath $root -Recurse -File -Filter "$($m.Name).umap" -ErrorAction SilentlyContinue |
                Where-Object { $_.FullName.EndsWith($suffix, [System.StringComparison]::OrdinalIgnoreCase) })
        }
    }
    return $found
}

function Invoke-AshenNightlyStep {
    param($Step, [string]$OutDir)
    $log = Join-Path $OutDir $Step.Log
    $outTmp = "$log.stdout"; $errTmp = "$log.stderr"
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $timedOut = $false
    $exit = -1
    try {
        # BelowNormal is inherited by RunUAT -> cook and by the run_checks child (tools/AshenEnv.ps1 Invoke-AshenPolite).
        $proc = Invoke-AshenPolite { Start-Process -FilePath $Step.Exe -ArgumentList (Join-AshenArgs $Step.Args) -WorkingDirectory $AshenRepoRoot `
            -PassThru -NoNewWindow -RedirectStandardOutput $outTmp -RedirectStandardError $errTmp }
        $null = $proc.Handle  # Windows PowerShell 5.1: required so ExitCode is populated
        if (-not $proc.WaitForExit($Step.TimeoutMin * 60 * 1000)) {
            $timedOut = $true
            & taskkill.exe /PID $proc.Id /T /F | Out-Null
            $null = $proc.WaitForExit(30000)
        } else {
            $proc.WaitForExit()  # flush redirected streams
        }
        $proc.Refresh()
        if (-not $timedOut) { $exit = $proc.ExitCode }
    } catch {
        Set-Content -LiteralPath $errTmp -Value "LAUNCH ERROR: $($_.Exception.Message)" -Encoding UTF8
        $exit = -2
    }
    $sw.Stop()
    $lines = @()
    foreach ($f in @($outTmp, $errTmp)) {
        if (Test-Path -LiteralPath $f) { $lines += @(Get-Content -LiteralPath $f); Remove-Item -LiteralPath $f -Force }
    }
    Set-Content -LiteralPath $log -Value $lines -Encoding UTF8
    return @{ Step = $Step; ExitCode = $exit; TimedOut = $timedOut; Seconds = [int]$sw.Elapsed.TotalSeconds; Log = $log; Lines = $lines }
}

function Get-AshenStepVerdict {
    param($Result, [object[]]$ResolvedMaps, [datetime]$RunStart)
    $problems = @()
    if ($Result.TimedOut) { $problems += "timed out after $($Result.Step.TimeoutMin) min (process tree killed)" }
    if ($Result.Step.Kind -eq "cook") {
        $stale = @()
        $files = Get-AshenCookedMapFiles -ResolvedMaps $ResolvedMaps
        foreach ($m in $ResolvedMaps) {
            $fresh = @($files[$m.Name] | Where-Object { $_.LastWriteTime -ge $RunStart.AddSeconds(-2) })
            if ($fresh.Count -eq 0) { $stale += $m.Name }
        }
        $v = Test-AshenCookResult -LogLines $Result.Lines -ExitCode $Result.ExitCode -MissingOrStaleMaps $stale
        $problems += $v.Problems
    } else {
        if ($Result.ExitCode -ne 0 -and -not $Result.TimedOut) { $problems += "exit code $($Result.ExitCode) (expected 0)" }
        foreach ($mk in $Result.Step.Markers) {
            if (-not ($Result.Lines | Where-Object { $_ -match $mk })) { $problems += "success marker missing from log: $mk" }
        }
    }
    return $problems
}

function Get-AshenPreflightProblems {
    param([bool]$NeedCook, [string[]]$MapNames, [bool]$CheckEditorClosed)
    $p = @()
    if (-not (Test-Path -LiteralPath $AshenProject)) { $p += "AshenSpire.uproject not found at repo root: $AshenProject" }
    foreach ($f in @("tools\check_repo.py", "tools\test_check_lfs_diff.py", "tools\run_checks.ps1", "tools\check_lfs_diff.py")) {
        if (-not (Test-Path -LiteralPath (Join-Path $AshenRepoRoot $f))) { $p += "missing repo file: $f" }
    }
    if (-not (Get-AshenPython)) { $p += "python not found on PATH (needed for check_repo.py / test_check_lfs_diff.py)" }
    try {
        $null = Get-AshenUE5Root
        $editor = Get-AshenEditorCmd
        if (-not (Test-Path -LiteralPath $editor)) { $p += "UnrealEditor-Cmd.exe not found: $editor" }
        if (-not (Test-Path -LiteralPath (Get-AshenBuildBat))) { $p += "Build.bat not found: $(Get-AshenBuildBat)" }
        if ($NeedCook -and -not (Test-Path -LiteralPath (Get-AshenRunUATBat))) { $p += "RunUAT.bat not found: $(Get-AshenRunUATBat)" }
    } catch {
        $p += $_.Exception.Message
    }
    if ($NeedCook) {
        foreach ($m in $MapNames) {
            try { $null = Resolve-AshenMap -Name $m } catch { $p += $_.Exception.Message }
        }
    }
    if ($CheckEditorClosed) {
        $ue = Get-Process -Name "UnrealEditor*" -ErrorAction SilentlyContinue
        if ($ue) { $p += "UnrealEditor is running (PID $($ue.Id -join ',')); run_checks.ps1 refuses to build while it is open. Close it." }
    }
    return $p
}

function Get-AshenGitSummary {
    try {
        $branch = (& git -C $AshenRepoRoot rev-parse --abbrev-ref HEAD) | Select-Object -First 1
        $sha = (& git -C $AshenRepoRoot rev-parse --short HEAD) | Select-Object -First 1
        $dirty = @(& git -C $AshenRepoRoot status --porcelain --untracked-files=no).Count
        return "$branch @ $sha ($dirty modified tracked file(s))"
    } catch { return "git info unavailable" }
}

function Remove-AshenOldNightlyRuns {
    param([string]$Root, [int]$KeepCount, [switch]$WhatIfOnly)
    if (-not (Test-Path -LiteralPath $Root)) { return @() }
    $old = @(Get-ChildItem -LiteralPath $Root -Directory | Where-Object { $_.Name -match '^\d{8}-\d{6}$' } |
        Sort-Object Name -Descending | Select-Object -Skip $KeepCount)
    foreach ($d in $old) {
        if (-not $WhatIfOnly) { Remove-Item -LiteralPath $d.FullName -Recurse -Force }
    }
    return @($old | ForEach-Object { $_.Name })
}

function Install-AshenNightlyTask {
    param([string]$Time, [bool]$CookFlag, [bool]$SkipRenderFlag, [string[]]$MapNames, [bool]$Preview)
    $at = [datetime]::MinValue
    if (-not [datetime]::TryParseExact($Time, [string[]]@("H:mm", "HH:mm"), [System.Globalization.CultureInfo]::InvariantCulture, [System.Globalization.DateTimeStyles]::None, [ref]$at)) {
        throw "-TaskTime '$Time' is not a 24h HH:mm time."
    }
    $hostExe = (Get-Process -Id $PID).Path
    $argList = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $PSCommandPath)
    if ($SkipRenderFlag) { $argList += "-SkipRender" }
    if ($CookFlag) { $argList += @("-Cook", "-Maps", ($MapNames -join ",")) }
    # Task Scheduler gives an interactive task a fresh console: powershell.exe there is a visible window for the whole
    # run, and -WindowStyle Hidden still flashes one. conhost --headless hosts it with no window (window_watch measured
    # 0 vs 2); the task's Last Run Result is then conhost's 0, so read the nightly report, not the scheduler status.
    $launcher = Join-Path $env:SystemRoot "System32\conhost.exe"
    $argString = Join-AshenArgs (@("--headless", $hostExe) + $argList)
    $user = [System.Security.Principal.WindowsIdentity]::GetCurrent().Name
    Write-Host "[NIGHTLY] task '$TaskName': daily $($at.ToString('HH:mm')) as $user (only when logged on)"
    Write-Host "[NIGHTLY]   action: $launcher $argString"
    if ($Preview) { Write-Host "[NIGHTLY][DRY-RUN] not registering anything."; return }
    $action = New-ScheduledTaskAction -Execute $launcher -Argument $argString -WorkingDirectory $AshenRepoRoot
    $trigger = New-ScheduledTaskTrigger -Daily -At $at
    $settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -MultipleInstances IgnoreNew -ExecutionTimeLimit (New-TimeSpan -Hours 6)
    $principal = New-ScheduledTaskPrincipal -UserId $user -LogonType Interactive -RunLevel Limited
    $null = Register-ScheduledTask -TaskName $TaskName -Action $action -Trigger $trigger -Settings $settings -Principal $principal `
        -Description "Ashen Spire nightly repo checks + build/test (+ cook smoke). Output: Saved\QA\Nightly\" -Force
    $info = Get-ScheduledTaskInfo -TaskName $TaskName
    Write-Host "[NIGHTLY] registered '$TaskName'; next run: $($info.NextRunTime). UE5_ROOT must be a user-level env var (setx)."
    Write-Host "[NIGHTLY] remove with: Unregister-ScheduledTask -TaskName $TaskName -Confirm:`$false"
}

function Invoke-AshenNightlyMain {
    $mapNames = ConvertTo-AshenMapList -Raw $Maps
    $preview = [bool]$DryRun
    $problems = @(Get-AshenPreflightProblems -NeedCook ([bool]$Cook) -MapNames $mapNames -CheckEditorClosed (-not $InstallScheduledTask -and -not $DryRun))
    if ($problems.Count -gt 0) {
        foreach ($x in $problems) { Write-Host "[NIGHTLY] ENV PROBLEM: $x" -ForegroundColor Red }
    }

    if ($InstallScheduledTask) {
        $fatal = @($problems | Where-Object { $_ -notmatch '^UnrealEditor is running' })
        if ($fatal.Count -gt 0) { Write-Host "[NIGHTLY] CANNOT INSTALL - fix the problems above first." -ForegroundColor Red; return 2 }
        Install-AshenNightlyTask -Time $TaskTime -CookFlag ([bool]$Cook) -SkipRenderFlag ([bool]$SkipRender) -MapNames $mapNames -Preview $preview
        return 0
    }

    $plan = @()
    try { $plan = New-AshenNightlyPlan -SkipRenderFlag ([bool]$SkipRender) -CookFlag ([bool]$Cook) -MapNames $mapNames }
    catch {
        if ($problems -notcontains $_.Exception.Message) {
            Write-Host "[NIGHTLY] ENV PROBLEM: $($_.Exception.Message)" -ForegroundColor Red
            $problems += $_.Exception.Message
        }
    }

    $root = Join-Path $AshenRepoRoot "Saved\QA\Nightly"
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $outDir = Join-Path $root $stamp

    if ($preview) {
        Write-Host "[NIGHTLY][DRY-RUN] repo: $AshenRepoRoot"
        Write-Host "[NIGHTLY][DRY-RUN] output would go to: $outDir"
        $i = 0
        foreach ($s in $plan) { $i++; Write-Host "[NIGHTLY][DRY-RUN] step ${i}: $($s.Exe) $(Join-AshenArgs $s.Args)   (timeout $($s.TimeoutMin) min, log $($s.Log))" }
        $would = Remove-AshenOldNightlyRuns -Root $root -KeepCount ($Keep - 1) -WhatIfOnly
        Write-Host "[NIGHTLY][DRY-RUN] would prune $($would.Count) old run folder(s), keeping the newest $Keep."
        if ($problems.Count -gt 0) { Write-Host "[NIGHTLY][DRY-RUN] FAIL - $($problems.Count) environment problem(s) above." -ForegroundColor Red; return 2 }
        Write-Host "[NIGHTLY][DRY-RUN] OK - environment valid, nothing was launched." -ForegroundColor Green
        return 0
    }

    if ($problems.Count -gt 0) { Write-Host "[NIGHTLY] ABORT - nothing was run." -ForegroundColor Red; return 2 }

    New-Item -ItemType Directory -Force -Path $outDir | Out-Null
    $runStart = Get-Date
    $resolved = @()
    if ($Cook) {
        foreach ($m in $mapNames) { $resolved += (Resolve-AshenMap -Name $m) }
        # Delete stale cooked copies of the requested maps so an old output can never be graded.
        $old = Get-AshenCookedMapFiles -ResolvedMaps $resolved
        foreach ($k in $old.Keys) { foreach ($f in $old[$k]) { Remove-Item -LiteralPath $f.FullName -Force } }
    }
    $results = @()
    $n = 0
    foreach ($s in $plan) {
        $n++
        Write-Host "[NIGHTLY] step $n/$($plan.Count): $($s.Name) ..."
        $r = Invoke-AshenNightlyStep -Step $s -OutDir $outDir
        $why = @(Get-AshenStepVerdict -Result $r -ResolvedMaps $resolved -RunStart $runStart)
        $r.Problems = $why
        $r.Status = if ($why.Count -eq 0) { "PASS" } else { "FAIL" }
        $color = if ($r.Status -eq "PASS") { "Green" } else { "Red" }
        Write-Host "[NIGHTLY]   $($s.Name): $($r.Status) ($($r.Seconds)s, exit $($r.ExitCode))" -ForegroundColor $color
        foreach ($w in $why) { Write-Host "[NIGHTLY]     - $w" -ForegroundColor Red }
        $results += $r
    }

    # Collect the logs run_checks.ps1 wrote during this run.
    $logsOut = Join-Path $outDir "logs"
    New-Item -ItemType Directory -Force -Path $logsOut | Out-Null
    foreach ($dir in @("Saved\Logs\Checks", "Saved\QA\PIEVerify")) {
        $src = Join-Path $AshenRepoRoot $dir
        if (Test-Path -LiteralPath $src) {
            Get-ChildItem -LiteralPath $src -File | Where-Object { $_.LastWriteTime -ge $runStart.AddSeconds(-2) -and $_.Extension -in ".log", ".json" } |
                ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $logsOut -Force }
        }
    }

    $failed = @($results | Where-Object { $_.Status -ne "PASS" })
    $overall = if ($failed.Count -eq 0) { "PASS" } else { "FAIL" }
    $notRun = @()
    if ($SkipRender) { $notRun += "render (PIE) tests - -SkipRender" }
    if (-not $Cook) { $notRun += "cook smoke - -Cook not passed" }
    $md = @()
    $md += "# Nightly check $stamp - $overall"
    $md += ""
    $md += "- Repo: $(Get-AshenGitSummary)"
    $md += "- Host: $($env:COMPUTERNAME), PowerShell $($PSVersionTable.PSVersion), started $($runStart.ToString('s')), total $([int]((Get-Date) - $runStart).TotalSeconds)s"
    $md += "- Options: SkipRender=$([bool]$SkipRender) Cook=$([bool]$Cook) Maps=$($mapNames -join ',')"
    $md += ""
    $md += "| Step | Result | Exit | Seconds | Log |"
    $md += "|---|---|---|---|---|"
    foreach ($r in $results) { $md += "| $($r.Step.Name) | $($r.Status) | $($r.ExitCode) | $($r.Seconds) | $($r.Step.Log) |" }
    foreach ($r in $failed) {
        $md += ""
        $md += "## FAILED: $($r.Step.Name)"
        foreach ($w in $r.Problems) { $md += "- $w" }
        $tail = @($r.Lines | Select-Object -Last 15)
        if ($tail.Count -gt 0) { $md += '```'; $md += $tail; $md += '```' }
    }
    $md += ""
    $md += "Not checked: $(if ($notRun.Count -gt 0) { $notRun -join '; ' } else { 'nothing skipped by options' }); visual quality (only Hayden approves visuals)."
    Set-Content -LiteralPath (Join-Path $outDir "summary.md") -Value $md -Encoding UTF8
    $json = [ordered]@{
        timestamp = $stamp; overall = $overall; repo = (Get-AshenGitSummary)
        options = [ordered]@{ skipRender = [bool]$SkipRender; cook = [bool]$Cook; maps = $mapNames }
        steps = @($results | ForEach-Object { [ordered]@{ name = $_.Step.Name; status = $_.Status; exitCode = $_.ExitCode; seconds = $_.Seconds; log = $_.Step.Log; problems = @($_.Problems) } })
        notRun = $notRun
    }
    Set-Content -LiteralPath (Join-Path $outDir "summary.json") -Value ($json | ConvertTo-Json -Depth 6) -Encoding UTF8

    $pruned = Remove-AshenOldNightlyRuns -Root $root -KeepCount $Keep
    Write-Host "[NIGHTLY] $overall - summary: $(Join-Path $outDir 'summary.md') (pruned $($pruned.Count) old run folder(s), kept newest $Keep)" -ForegroundColor $(if ($overall -eq "PASS") { "Green" } else { "Red" })
    if ($failed.Count -gt 0) { return 1 }
    return 0
}

# Dot-sourcing (`. .\tools\nightly_cook_check.ps1`) only defines the functions, for tools/test_nightly_cook_check.ps1.
if ($MyInvocation.InvocationName -ne '.') {
    $code = 2
    try { $code = Invoke-AshenNightlyMain }
    catch { Write-Host "[NIGHTLY] ERROR: $($_.Exception.Message)" -ForegroundColor Red; $code = 2 }
    exit $code
}
