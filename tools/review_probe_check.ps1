<#
.SYNOPSIS
  Per-station launch check for a Review Build: opens every station hidden, offscreen, one at a time, and fails on
  anything that is not a clean, behaving station. Windows PowerShell 5.1, ASCII only.
.DESCRIPTION
  For each station N: <exe> <HubMap> -ReviewHub -ReviewAutoStation=N -ReviewAutoHide [-ReviewProbe] (tools/AshenEnv.ps1
  Start-AshenPackagedGame: -RenderOffscreen, no window). The station passes only if the log has
    - "[ReviewHub] READY station N ... (0 problem(s))",
    - no "Error:" line and no "Recreating dtNavMesh" warning (the baked tiles were dropped on load),
    - for a station with a "probe" block in the manifest: "REVIEW_PROBE station=<id> pass=1" and ReviewProbe_<id>.json.
  READY alone is not a pass (Review Build #2: READY + 0 errors while every goblin stood still).
  Outputs (wiped first): <OutDir>\<nn>_<id>\game.log, ReviewProbe_<id>.json, frames\ (with -FramesStations).
  Exit codes: 0 all stations pass, 1 a station failed, 2 environment problem (nothing was run).
.PARAMETER ExePath        Packaged AshenSpire.exe. Default: $env:ASHEN_REVIEW_DIR\AshenSpire.exe. UnrealEditor.exe = uncooked
  dev run (-game on this checkout; not evidence for a Review Build).
.PARAMETER Stations       1-based station numbers. Default: every station in the manifest.
.PARAMETER Manifest       Manifest file passed to the game as -ReviewManifest= (default: the build's own).
.PARAMETER FramesStations Station numbers that also save a PNG every 1/30 s of game time (30 fps; the run sims on a fixed 1/30 s step, in step with the -RecordAudio WAV) (-ReviewFrames=).
.PARAMETER FramesView     1p (gameplay camera) or inspect (fixed high external camera over the player; under a ceiling, high inside the room).
.PARAMETER FramesSec      Capture runs only: probe length in seconds when frames are saved (-ReviewFramesSec=; 0 = the station's own).
.PARAMETER RecordAudio    Capture runs only: sound on (offline -DeterministicAudio device, silent on the speakers) and the
  master submix recorded to <station dir>\audio.wav during the probe (-ReviewAudio=). A missing or silent WAV fails the station.
.PARAMETER Demo           Scripted player input during the probe (-ReviewDemo=move|taps|fireball|heavy|advance|strafe; advance walks at the pack, strafe side-steps slowly facing it).
.EXAMPLE
  .\tools\review_probe_check.ps1 -ExePath Saved\PackageTest\Current\AshenSpire.exe -OutDir Saved\QA\ReviewProbe
#>
[CmdletBinding()]
param(
    [string]$ExePath = "",
    [string[]]$Stations = @(),      # "1,2" or 1 2 (powershell -File passes a list as one string)
    [string]$Manifest = "",
    [string]$OutDir = "",
    [string[]]$FramesStations = @(),
    [ValidateSet("1p", "inspect")][string]$FramesView = "1p",
    [ValidateRange(0, 60)][int]$FramesSec = 0,
    [switch]$RecordAudio,
    [ValidateSet("", "move", "taps", "fireball", "heavy", "advance", "strafe")][string]$Demo = "",
    [ValidateRange(20, 600)][int]$TimeoutSec = 90
)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "AshenEnv.ps1")
. (Join-Path $PSScriptRoot "AshenPackaging.ps1")

if (-not $ExePath) { $ExePath = Join-Path (Get-AshenReviewDir) "AshenSpire.exe" }
$ExePath = [IO.Path]::GetFullPath($ExePath)
if (-not $OutDir) { $OutDir = Join-Path $AshenRepoRoot "Saved\QA\ReviewProbe" }
$OutDir = [IO.Path]::GetFullPath($OutDir)
$manifestPath = if ($Manifest) { [IO.Path]::GetFullPath($Manifest) } else { Join-Path $AshenRepoRoot "Config\Review\review_manifest.json" }
$problems = @()
if (-not (Test-Path -LiteralPath $ExePath)) { $problems += "packaged game not found: $ExePath" }
if (-not (Test-Path -LiteralPath $manifestPath)) { $problems += "manifest not found: $manifestPath" }
$hubMap = try { Get-AshenReviewHubMap } catch { $problems += $_.Exception.Message; "" }
if ($problems.Count -gt 0) { foreach ($p in $problems) { Write-Host "[REVIEW_PROBE_CHECK] ENV PROBLEM: $p" -ForegroundColor Red }; exit 2 }
$data = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
$all = @($data.stations)
$Stations = @($Stations | ForEach-Object { $_ -split "[,\s]+" } | Where-Object { $_ } | ForEach-Object { [int]$_ })
$FramesStations = @($FramesStations | ForEach-Object { $_ -split "[,\s]+" } | Where-Object { $_ } | ForEach-Object { [int]$_ })
if ($Stations.Count -eq 0) { $Stations = 1..$all.Count }

if (Test-Path -LiteralPath $OutDir) { Remove-Item -LiteralPath $OutDir -Recurse -Force }   # never grade stale output
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$results = @()
foreach ($n in $Stations) {
    if ($n -lt 1 -or $n -gt $all.Count) { $results += [pscustomobject]@{ Station = $n; Id = "?"; Pass = $false; Why = "no station $n in the manifest" }; continue }
    $st = $all[$n - 1]
    $hasProbe = $null -ne $st.PSObject.Properties["probe"]
    $dir = Join-Path $OutDir ("{0:D2}_{1}" -f [int]$n, $st.id)
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $log = Join-Path $dir "game.log"
    # -ReviewProbe on every station: probe stations sample their enemies; the others still log REVIEW_PROBE_NAV.
    $gameArgs = @("-ReviewHub", "-ReviewAutoStation=$n", "-ReviewAutoHide", "-ReviewProbe")
    if ($Manifest) { $gameArgs += "-ReviewManifest=$manifestPath" }
    if ($FramesStations -contains $n) { $gameArgs += "-ReviewFrames=$(Join-Path $dir 'frames')"; $gameArgs += "-ReviewFramesView=$FramesView"; if ($FramesSec -gt 0) { $gameArgs += "-ReviewFramesSec=$FramesSec" } }
    $wav = Join-Path $dir "audio.wav"
    if ($RecordAudio) { $gameArgs += "-ReviewAudio=$wav" }
    if ($Demo) { $gameArgs += "-ReviewDemo=$Demo" }
    Write-Host "[REVIEW_PROBE_CHECK] station $n '$($st.id)' ($($st.map)) probe=$hasProbe"
    # UnrealEditor.exe (uncooked dev check) needs the project and -game before the map.
    $prefix = if ((Split-Path -Leaf $ExePath) -ieq "UnrealEditor.exe") { @($AshenProject, "-game") } else { @() }
    $proc = Start-AshenPackagedGame -ExePath $ExePath -LogPath $log -Map $hubMap -ExtraArgs $gameArgs -PrefixArgs $prefix -OfflineSound:$RecordAudio
    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    $doneRe = if ($hasProbe) { "REVIEW_PROBE station=$([regex]::Escape($st.id)) pass=" } else { '\[ReviewHub\] READY station' }
    $settle = $null
    while ((Get-Date) -lt $deadline -and -not $proc.HasExited) {
        Start-Sleep -Seconds 2
        if ((Test-Path -LiteralPath $log) -and (Select-String -LiteralPath $log -Pattern $doneRe -Quiet)) {
            if (-not $settle) { $settle = (Get-Date).AddSeconds(3) }   # let the JSON and trailing lines land
            elseif ((Get-Date) -ge $settle) { break }
        }
    }
    $exited = $proc.HasExited
    if (-not $exited) { Stop-AshenPackagedGame $proc }
    Start-Sleep -Seconds 1
    $lines = if (Test-Path -LiteralPath $log) { @(Get-Content -LiteralPath $log) } else { @() }
    $why = @()
    if ($lines.Count -eq 0) { $why += "no log" }
    if ($exited) { $why += "game exited early (code $($proc.ExitCode))" }
    $ready = @($lines | Where-Object { $_ -match "\[ReviewHub\] READY station $n " })
    if ($ready.Count -eq 0) { $why += "no READY for station $n" }
    elseif ($ready[-1] -notmatch '\(0 problem\(s\)\)') { $why += "READY with problems: $($ready[-1])" }
    $navRecreate = @($lines | Where-Object { $_ -match 'Recreating dtNavMesh' })
    if ($navRecreate.Count -gt 0) { $why += "navmesh dropped on load: $($navRecreate[0] -replace '^.*?LogNavigation: ', '')" }
    $errors = @($lines | Where-Object { $_ -match 'Error:' })
    if ($errors.Count -gt 0) { $why += "$($errors.Count) Error: line(s), first: $($errors[0])" }
    $probeLine = ""
    if ($hasProbe) {
        $pl = @($lines | Where-Object { $_ -match "REVIEW_PROBE station=$([regex]::Escape($st.id)) " })
        if ($pl.Count -eq 0) { $why += "no REVIEW_PROBE line (probe never finished)" }
        else {
            $probeLine = ($pl[-1] -replace '^.*?(REVIEW_PROBE )', '$1')
            if ($probeLine -notmatch ' pass=1 ') { $why += "probe pass=0" }
        }
        $json = Join-Path (Split-Path -Parent $log) "ReviewProbe_$($st.id).json"
        if (-not (Test-Path -LiteralPath $json)) { $why += "no ReviewProbe_$($st.id).json" }
    }
    if ($RecordAudio) {
        Start-Sleep -Seconds 2   # the submix writes its WAV asynchronously after StopRecordingOutput
        if (-not (Test-Path -LiteralPath $wav)) { $why += "no audio.wav recorded" }
        elseif ((Get-Item -LiteralPath $wav).Length -lt 48000) { $why += "audio.wav under 48 kB (silent or empty recording)" }
    }
    $results += [pscustomobject]@{ Station = $n; Id = $st.id; Pass = ($why.Count -eq 0); Why = ($why -join "; "); Probe = $probeLine }
    if ($probeLine) { Write-Host "  $probeLine" }
}

$failed = @($results | Where-Object { -not $_.Pass })
foreach ($r in $results) {
    $tag = if ($r.Pass) { "PASS" } else { "FAIL" }
    $color = if ($r.Pass) { "Green" } else { "Red" }
    Write-Host ("[REVIEW_PROBE_CHECK] {0} station {1} '{2}'{3}" -f $tag, $r.Station, $r.Id, $(if ($r.Why) { " - $($r.Why)" } else { "" })) -ForegroundColor $color
}
$results | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $OutDir "summary.json") -Encoding UTF8
if ($failed.Count -gt 0) { Write-Host "[REVIEW_PROBE_CHECK] FAIL - $($failed.Count) of $($results.Count) station(s)" -ForegroundColor Red; exit 1 }
Write-Host "[REVIEW_PROBE_CHECK] PASS - $($results.Count) station(s)" -ForegroundColor Green
exit 0
