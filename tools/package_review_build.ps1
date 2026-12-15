<#
.SYNOPSIS
  The one BuildCookRun wrapper. Packages AshenSpire Win64 Development (game target, no editor) for a Review Build,
  or (-CookOnly) runs the cook smoke used by tools/nightly_cook_check.ps1. Windows PowerShell 5.1, ASCII only.
.DESCRIPTION
  Full package: RunUAT BuildCookRun -build -cook -stage -pak -archive into a temp folder next to the review folder.
  Only when the run passes (exit 0, no error lines, every map re-cooked, AshenSpire.exe archived) is it swapped in:
  old Previous deleted -> Current renamed to Previous -> new build moved to Current. A failed run never touches
  Current or Previous. Then the desktop shortcut "Ashen Spire Review" (<exe> <HubMap> -ReviewHub) is created once (idempotent).
  UBT holds one machine-wide mutex; before each attempt the script waits (bounded) for other UnrealBuildTool
  processes to finish, printing what it waits on, and retries a ConflictingInstance failure. It never kills them.
  Large cook output (loose cooked files, staging, a file-system DDC via -ddc=AshenPackage) goes to the sibling folder
  Cache (e.g. <review root>\Cache), not the system drive or the shared Zen store (Config: bUseZenStore=False).
  Log + summary.json (phase timings, archive size, system-drive GB used): Saved\Logs\Package\<yyyyMMdd-HHmmss>\.
  Exit codes: 0 pass, 1 build/cook/verify failed, 2 environment/preflight problem (nothing was run).
.PARAMETER Maps        Map names (comma or + separated). Default: every station map in Config/Review/review_manifest.json
  plus the hub map (HubMap in Config/DefaultGame.ini). A full package always adds the hub map. Before a full package the
  manifest must pass tools/review_manifest.py.
.PARAMETER CookOnly    -cook -skipbuild only (needs built editor binaries); no stage/pak/archive/swap/shortcut.
  Folders: $env:ASHEN_REVIEW_DIR (required; e.g. setx ASHEN_REVIEW_DIR <drive>:\AshenReview\Current) is the fixed build
  folder; its siblings are Previous (last good build) and Cache. $env:ASHEN_PACKAGE_DDC overrides Cache\DDC.
.PARAMETER NoShortcut  Do not create/update the desktop shortcut.
.PARAMETER DryRun      Validate env and print the exact command; launch and write nothing.
.EXAMPLE
  .\tools\package_review_build.ps1
  .\tools\package_review_build.ps1 -Maps L_MiniDungeon -DryRun
  .\tools\package_review_build.ps1 -CookOnly -Maps L_CombatTestRoom,L_DungeonGym
#>
[CmdletBinding()]
param(
    [string[]]$Maps = @(),
    [switch]$CookOnly,
    [switch]$NoShortcut,
    [switch]$DryRun,
    [ValidateRange(1, 600)][int]$MutexWaitMinutes = 90,
    [ValidateRange(1, 5)][int]$MaxAttempts = 3
)

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "AshenEnv.ps1")
. (Join-Path $PSScriptRoot "AshenPackaging.ps1")

$ShortcutName = "Ashen Spire Review.lnk"
$ExeName = "AshenSpire.exe"
$ConflictPattern = '(?i)ConflictingInstance|conflicting instance of UnrealBuildTool'
$PhasePattern = '\*{5,}\s*(BUILD|COOK|STAGE|PACKAGE|ARCHIVE) COMMAND (STARTED|COMPLETED)'

# Other UnrealBuildTool processes (any worktree). Read-only: they are reported and waited on, never killed.
function Get-AshenUbtProcesses {
    @(Get-CimInstance Win32_Process -ErrorAction SilentlyContinue | Where-Object {
        $_.ProcessId -ne $PID -and ($_.Name -ieq "UnrealBuildTool.exe" -or ($_.Name -ieq "dotnet.exe" -and $_.CommandLine -match 'UnrealBuildTool'))
    })
}

function Wait-AshenUbtIdle {
    param([int]$Minutes)
    $deadline = (Get-Date).AddMinutes($Minutes)
    $lastPrint = [datetime]::MinValue
    while ($true) {
        $busy = Get-AshenUbtProcesses
        if ($busy.Count -eq 0) { return $true }
        if ((Get-Date) -ge $deadline) {
            Write-Host "[PACKAGE] gave up after $Minutes min waiting for UnrealBuildTool (UBT mutex) to be free." -ForegroundColor Red
            return $false
        }
        if (((Get-Date) - $lastPrint).TotalSeconds -ge 60) {
            Write-Host "[PACKAGE] waiting for the machine-wide UBT mutex; $($busy.Count) UnrealBuildTool process(es) running:"
            foreach ($p in $busy) {
                $cl = "$($p.CommandLine)"; if ($cl.Length -gt 220) { $cl = $cl.Substring(0, 220) + "..." }
                Write-Host "[PACKAGE]   PID $($p.ProcessId): $cl"
            }
            $lastPrint = Get-Date
        }
        Start-Sleep -Seconds 15
    }
}

# Runs RunUAT, writing every output line with a wall-clock stamp so phase timings can be read back from the log.
function Invoke-AshenUat {
    param([string[]]$UatArgs, [string]$LogPath)
    $uat = Get-AshenRunUATBat
    $writer = New-Object System.IO.StreamWriter($LogPath, $true, (New-Object System.Text.UTF8Encoding($false)))
    $old = $ErrorActionPreference
    try {
        $ErrorActionPreference = "Continue"   # native stderr must not become a terminating error in PS 5.1
        # Always hidden (CreateNoWindow) and BelowNormal: docs/devlog/fix-hidden-windows.md.
        Invoke-AshenPolite -FilePath $uat -ArgumentList $UatArgs | ForEach-Object {
            $line = "[{0:yyyy-MM-dd HH:mm:ss}] {1}" -f (Get-Date), "$_"
            $writer.WriteLine($line)
            if ("$_" -match $PhasePattern -or "$_" -match 'ExitCode=|BUILD SUCCESSFUL|BUILD FAILED') { Write-Host "[UAT] $_" }
        }
        $code = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $old
        $writer.Close()
    }
    return $code
}

# Phase durations (seconds) from the stamped log: STARTED -> COMPLETED for each UAT command.
function Get-AshenPhaseTimings {
    param([string[]]$Lines)
    $start = @{}; $out = [ordered]@{}
    foreach ($l in $Lines) {
        if ($l -match ('^\[(\d{4}-\d\d-\d\d [0-9:]{8})\].*' + $PhasePattern)) {
            $t = [datetime]::ParseExact($Matches[1], "yyyy-MM-dd HH:mm:ss", [System.Globalization.CultureInfo]::InvariantCulture)
            $phase = $Matches[2].ToLower()
            if ($Matches[3] -eq "STARTED") { $start[$phase] = $t }
            elseif ($start.ContainsKey($phase)) { $out[$phase] = [int]($t - $start[$phase]).TotalSeconds }
        }
    }
    return $out
}

function Set-AshenReviewShortcut {
    param([string]$ExePath, [string]$Arguments, [bool]$Preview)
    $desktop = [Environment]::GetFolderPath("Desktop")
    $lnk = Join-Path $desktop $ShortcutName
    $shell = New-Object -ComObject WScript.Shell
    if (Test-Path -LiteralPath $lnk) {
        $existing = $shell.CreateShortcut($lnk)
        if ($existing.TargetPath -ieq $ExePath -and $existing.Arguments -ceq $Arguments) {
            Write-Host "[PACKAGE] shortcut unchanged: $lnk -> $ExePath $Arguments"; return
        }
    }
    if ($Preview) { Write-Host "[PACKAGE][DRY-RUN] would create shortcut $lnk -> $ExePath $Arguments"; return }
    $s = $shell.CreateShortcut($lnk)
    $s.TargetPath = $ExePath
    $s.Arguments = $Arguments
    $s.WorkingDirectory = Split-Path -Parent $ExePath
    $s.Description = "Ashen Spire Review Build (packaged Development)"
    $s.Save()
    Write-Host "[PACKAGE] shortcut written: $lnk -> $ExePath $Arguments"
}

function Get-AshenProcessesUnder {
    param([string]$Dir)
    @(Get-CimInstance Win32_Process -ErrorAction SilentlyContinue | Where-Object {
        $_.ExecutablePath -and $_.ExecutablePath.StartsWith($Dir.TrimEnd('\') + '\', [System.StringComparison]::OrdinalIgnoreCase) })
}

# Swap the verified new build in. Order keeps a good build in Current or Previous at every step.
function Publish-AshenReviewBuild {
    param([string]$NewRoot, $Paths)
    if (Test-Path -LiteralPath $Paths.Previous) { Remove-Item -LiteralPath $Paths.Previous -Recurse -Force }
    $movedCurrent = $false
    if (Test-Path -LiteralPath $Paths.Current) { Move-Item -LiteralPath $Paths.Current -Destination $Paths.Previous; $movedCurrent = $true }
    try {
        Move-Item -LiteralPath $NewRoot -Destination $Paths.Current
    } catch {
        if ($movedCurrent -and -not (Test-Path -LiteralPath $Paths.Current)) { Move-Item -LiteralPath $Paths.Previous -Destination $Paths.Current }
        throw "could not move the new build into $($Paths.Current): $($_.Exception.Message) (previous build restored)"
    }
}

function Invoke-AshenPackageMain {
    $problems = @()
    $hubMap = $null
    try { $hubMap = Get-AshenReviewHubMap } catch { $problems += $_.Exception.Message }
    if (@($Maps).Count -gt 0) { $mapNames = ConvertTo-AshenMapList -Raw $Maps }
    else {
        $mapNames = @()
        try { $mapNames = Get-AshenReviewManifestMaps } catch { $problems += $_.Exception.Message }
    }
    if (-not $CookOnly -and $hubMap) {
        $hubName = ($hubMap -split '/')[-1]
        if ($mapNames -notcontains $hubName) { $mapNames = @($mapNames) + $hubName }
        $py = Get-Command python -ErrorAction SilentlyContinue
        if (-not $py) { $problems += "python not found on PATH (needed for tools/review_manifest.py)" }
        else {
            $oldPref = $ErrorActionPreference; $ErrorActionPreference = "Continue"
            $out = & $py.Source (Join-Path $AshenRepoRoot "tools\review_manifest.py") 2>&1
            $ErrorActionPreference = $oldPref
            if ($LASTEXITCODE -ne 0) { $problems += "review manifest invalid: $(($out | Out-String).Trim())" }
            else { Write-Host "$out" }
        }
    }
    if (@($mapNames).Count -eq 0) { foreach ($x in $problems) { Write-Host "[PACKAGE] ENV PROBLEM: $x" -ForegroundColor Red }; return 2 }
    $resolved = @()
    foreach ($m in $mapNames) { try { $resolved += (Resolve-AshenMap -Name $m) } catch { $problems += $_.Exception.Message } }
    try {
        $uat = Get-AshenRunUATBat
        if (-not (Test-Path -LiteralPath $uat)) { $problems += "RunUAT.bat not found: $uat" }
    } catch { $problems += $_.Exception.Message }
    if (-not (Test-Path -LiteralPath $AshenProject)) { $problems += "AshenSpire.uproject not found: $AshenProject" }
    $paths = $null
    try { $paths = Get-AshenReviewPaths } catch { $problems += $_.Exception.Message }
    if (-not $paths) { foreach ($x in $problems) { Write-Host "[PACKAGE] ENV PROBLEM: $x" -ForegroundColor Red }; return 2 }
    if (-not $CookOnly -and -not $DryRun) {
        $locked = Get-AshenProcessesUnder -Dir $paths.Current
        if ($locked.Count -gt 0) { $problems += "the current review build is running (PID $($locked.ProcessId -join ',')); close it first" }
    }
    $editorHere = @(Get-CimInstance Win32_Process -ErrorAction SilentlyContinue | Where-Object {
        $_.Name -like "UnrealEditor*" -and $_.CommandLine -and $_.CommandLine.IndexOf($AshenProject, [System.StringComparison]::OrdinalIgnoreCase) -ge 0 })
    if ($editorHere.Count -gt 0 -and -not $DryRun) { $problems += "an editor has this checkout open (PID $($editorHere.ProcessId -join ',')); close it" }

    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $incoming = Join-Path $paths.Parent ".incoming-$stamp"
    $pkgs = @($resolved | ForEach-Object { $_.Package })
    $uatArgs = New-AshenBuildCookRunArgs -MapPackages $pkgs -CookOnly ([bool]$CookOnly) -ArchiveDir $incoming -Paths $paths
    $logDir = Join-Path $AshenRepoRoot "Saved\Logs\Package\$stamp"
    $mode = if ($CookOnly) { "cook-only" } else { "package" }

    if ($DryRun) {
        $uatShown = try { Get-AshenRunUATBat } catch { "<UE5_ROOT>\Engine\Build\BatchFiles\RunUAT.bat" }
        Write-Host "[PACKAGE][DRY-RUN] mode: $mode; maps: $($mapNames -join ',')"
        Write-Host "[PACKAGE][DRY-RUN] would run: $uatShown $(Join-AshenArgs $uatArgs)"
        if (-not $CookOnly) {
            Write-Host "[PACKAGE][DRY-RUN] on success: $incoming\Windows -> $($paths.Current) (old Current -> $($paths.Previous))"
            if (-not $NoShortcut) { Set-AshenReviewShortcut -ExePath (Join-Path $paths.Current $ExeName) -Arguments "$hubMap -ReviewHub" -Preview $true }
        }
        if ($problems.Count -gt 0) { foreach ($x in $problems) { Write-Host "[PACKAGE] ENV PROBLEM: $x" -ForegroundColor Red }; return 2 }
        Write-Host "[PACKAGE][DRY-RUN] OK - nothing was launched."
        return 0
    }
    if ($problems.Count -gt 0) { foreach ($x in $problems) { Write-Host "[PACKAGE] ENV PROBLEM: $x" -ForegroundColor Red }; return 2 }

    New-Item -ItemType Directory -Force -Path $logDir | Out-Null
    foreach ($d in @($paths.Cooked, $paths.Staged, $paths.DDC)) { New-Item -ItemType Directory -Force -Path $d | Out-Null }
    $env:ASHEN_PACKAGE_DDC = $paths.DDC   # this process and its children only (UAT -> cook), never user-global
    $sysDrive = Get-PSDrive -Name ($env:SystemDrive.TrimEnd(':')) -PSProvider FileSystem
    $sysFreeBefore = $sysDrive.Free
    if (-not $CookOnly) {
        New-Item -ItemType Directory -Force -Path $paths.Parent | Out-Null
        Get-ChildItem -LiteralPath $paths.Parent -Directory -Filter ".incoming-*" | ForEach-Object { Remove-Item -LiteralPath $_.FullName -Recurse -Force }
    }
    # Stale cooked maps must never be graded as this run's output.
    $old = Get-AshenCookedMapFiles -ResolvedMaps $resolved -Root $paths.Cooked
    foreach ($k in $old.Keys) { foreach ($f in $old[$k]) { Remove-Item -LiteralPath $f.FullName -Force } }

    $log = Join-Path $logDir "uat.log"
    $runStart = Get-Date
    $code = -1
    for ($attempt = 1; $attempt -le $MaxAttempts; $attempt++) {
        if (-not (Wait-AshenUbtIdle -Minutes $MutexWaitMinutes)) { $code = -3; break }
        Write-Host "[PACKAGE] attempt $attempt/${MaxAttempts}: RunUAT $(Join-AshenArgs $uatArgs)"
        Add-Content -LiteralPath $log -Value "===== attempt $attempt $(Get-Date -Format s) =====" -Encoding UTF8
        $attemptStart = (Get-Content -LiteralPath $log).Count
        $code = Invoke-AshenUat -UatArgs $uatArgs -LogPath $log
        $tail = @(Get-Content -LiteralPath $log | Select-Object -Skip $attemptStart)
        if ($code -ne 0 -and ($tail | Where-Object { $_ -match $ConflictPattern })) {
            Write-Host "[PACKAGE] attempt $attempt hit the UBT mutex (ConflictingInstance); waiting and retrying." -ForegroundColor Yellow
            continue
        }
        break
    }
    $lines = @(Get-Content -LiteralPath $log)
    $attemptLines = $lines
    $lastMark = -1
    for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -match '^===== attempt ') { $lastMark = $i } }
    if ($lastMark -ge 0) { $attemptLines = @($lines | Select-Object -Skip ($lastMark + 1)) }

    $stale = @()
    $files = Get-AshenCookedMapFiles -ResolvedMaps $resolved -Root $paths.Cooked
    foreach ($m in $resolved) {
        if (@($files[$m.Name] | Where-Object { $_.LastWriteTime -ge $runStart.AddSeconds(-2) }).Count -eq 0) { $stale += $m.Name }
    }
    $v = Test-AshenCookResult -LogLines $attemptLines -ExitCode $code -MissingOrStaleMaps $stale
    $problemsOut = @($v.Problems)
    $newRoot = Join-Path $incoming "Windows"
    if (-not $CookOnly -and $problemsOut.Count -eq 0 -and -not (Test-Path -LiteralPath (Join-Path $newRoot $ExeName))) {
        $problemsOut += "archive has no $ExeName under $newRoot"
    }
    $timings = Get-AshenPhaseTimings -Lines $attemptLines
    $sizeMB = $null
    if ($problemsOut.Count -eq 0 -and -not $CookOnly) {
        try {
            Publish-AshenReviewBuild -NewRoot $newRoot -Paths $paths
            Remove-Item -LiteralPath $incoming -Recurse -Force -ErrorAction SilentlyContinue
            $bytes = (Get-ChildItem -LiteralPath $paths.Current -Recurse -File | Measure-Object -Property Length -Sum).Sum
            $sizeMB = [math]::Round($bytes / 1MB, 1)
            if (-not $NoShortcut) { Set-AshenReviewShortcut -ExePath (Join-Path $paths.Current $ExeName) -Arguments "$hubMap -ReviewHub" -Preview $false }
        } catch { $problemsOut += $_.Exception.Message }
    } elseif (-not $CookOnly -and (Test-Path -LiteralPath $incoming)) {
        Remove-Item -LiteralPath $incoming -Recurse -Force -ErrorAction SilentlyContinue   # failed run: Current/Previous untouched
    }

    $sysUsedGB = [math]::Round(($sysFreeBefore - (Get-PSDrive -Name ($env:SystemDrive.TrimEnd(':')) -PSProvider FileSystem).Free) / 1GB, 2)
    $overall = if ($problemsOut.Count -eq 0) { "PASS" } else { "FAIL" }
    $summary = [ordered]@{
        timestamp = $stamp; mode = $mode; overall = $overall; exitCode = $code; maps = $mapNames
        totalSeconds = [int]((Get-Date) - $runStart).TotalSeconds; phaseSeconds = $timings
        reviewDir = $(if ($CookOnly) { $null } else { $paths.Current }); archiveMB = $sizeMB
        cacheDir = $paths.Cache; systemDriveUsedGB = $sysUsedGB
        problems = $problemsOut; errorLines = @($v.ErrorLines | Select-Object -First 50); log = $log
    }
    Set-Content -LiteralPath (Join-Path $logDir "summary.json") -Value ($summary | ConvertTo-Json -Depth 5) -Encoding UTF8
    foreach ($k in $timings.Keys) { Write-Host "[PACKAGE] phase ${k}: $($timings[$k]) s" }
    Write-Host "[PACKAGE] system drive ($($env:SystemDrive)) space used by this run: $sysUsedGB GB (cache: $($paths.Cache))"
    if ($sizeMB) { Write-Host "[PACKAGE] archive size: $sizeMB MB in $($paths.Current)" }
    if ($overall -eq "PASS") {
        Write-Host "[PACKAGE] PASS ($mode, $($summary.totalSeconds) s) - log: $log" -ForegroundColor Green
        return 0
    }
    Write-Host "[PACKAGE] FAIL ($mode) - log: $log" -ForegroundColor Red
    foreach ($p in $problemsOut) { Write-Host "[PACKAGE]   - $p" -ForegroundColor Red }
    foreach ($e in @($v.ErrorLines | Select-Object -First 20)) { Write-Host "  $e" }
    return 1
}

if ($MyInvocation.InvocationName -ne '.') {
    $exitCode = 2
    try { $exitCode = Invoke-AshenPackageMain }
    catch { Write-Host "[PACKAGE] ERROR: $($_.Exception.Message)" -ForegroundColor Red; $exitCode = 2 }
    exit $exitCode
}
