<#
.SYNOPSIS
  Shared automation manifest parser and log verifier for tools/run_checks.ps1 and tools/test_run_checks.ps1.
#>

function Read-AshenTestManifest {
    param(
        [Parameter(Mandatory = $true)]
        [string]$ManifestPath
    )
    if (-not (Test-Path -LiteralPath $ManifestPath)) {
        throw "Expected test manifest not found: $ManifestPath"
    }
    $lines = Get-Content -LiteralPath $ManifestPath
    $filterLine = $lines | Where-Object { $_ -match "^#\s*filter:" } | Select-Object -First 1
    $filter = if ($filterLine) { ($filterLine -replace "^#\s*filter:\s*", "").Trim() } else { "" }
    if ([string]::IsNullOrWhiteSpace($filter)) {
        throw "Manifest $ManifestPath is missing a '# filter: ...' header line."
    }
    $names = @($lines | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith("#") })
    if ($names.Count -eq 0) {
        throw "Manifest $ManifestPath lists no test names."
    }
    return [PSCustomObject]@{
        Filter = $filter
        Names  = $names
    }
}

# Pre-existing UE 5.9 PIE startup warnings on L_DungeonGym (no NavMeshBoundsVolume; APlayerController CDO mismatch
# with DefaultInput.ini bEnableMotionControls=False). Reviewed under AGENTS honesty rule 5 — ONLY applied in -Render
# mode, never in -Logic, and every other Warning/Error still fails closed.
$script:AllowedRenderStartupWarnings = @(
    "LogCrowdFollowing: Unable to find RecastNavMesh instance while trying to create UCrowdManager instance",
    "LogPlayerController: Player bEnableMotionControls has been set to true, but motion controls are disabled in the input settings!",
    # [RULE-5 REVIEW] Co-op PIE (AshenPIE.CoopListenServerClientSmoke): the ASC replicates ability specs whose SourceObject is a
    # runtime-created UAshenSkillDataAsset subobject that is not net-addressable. Known, deferred to Milestone B
    # (docs/COOP_NET_CONTRACT.md section 2). Scoped to this one asset class; any other SupportsObject warning still fails.
    "LogNetPackageMap: FNetGUIDCache::SupportsObject: AshenSkillDataAsset "
)

function Test-AshenAutomationLog {
    param(
        [Parameter(Mandatory = $true)]
        [AllowEmptyString()]
        [AllowEmptyCollection()]
        [string[]]$LogLines,
        [string[]]$ExpectedNames = @(),
        [int]$ExpectedCount = 0,
        [switch]$AllowKnownRenderStartupWarnings
    )
    $results = @($LogLines | Where-Object { $_ -match "Test Completed\. Result=\{" })
    $passedLines = @($results | Where-Object { $_ -match "Result=\{Success\}" })
    $failedLines = @($results | Where-Object { $_ -notmatch "Result=\{Success\}" })
    $passed = $passedLines.Count
    $failed = $failedLines.Count

    $rawErrors = @($LogLines | Where-Object { $_ -match "LogAutomationController:\s*(Error|Warning):|LogAshenCombat:\s*Error:" })
    $testErrors = @()
    $allowlistedWarnings = @()
    foreach ($line in $rawErrors) {
        $isAllowed = $false
        if ($AllowKnownRenderStartupWarnings -and $line -match "LogAutomationController:\s*Warning:") {
            foreach ($pat in $script:AllowedRenderStartupWarnings) {
                if ($line.Contains($pat)) {
                    $isAllowed = $true
                    break
                }
            }
        }
        if ($isAllowed) {
            $allowlistedWarnings += $line
        } else {
            $testErrors += $line
        }
    }

    $effectiveExpectedCount = if ($ExpectedNames.Count -gt 0) { $ExpectedNames.Count } else { $ExpectedCount }
    $countMismatch = ($effectiveExpectedCount -gt 0 -and $passed -ne $effectiveExpectedCount)

    $nameProblems = @()
    if ($ExpectedNames.Count -gt 0) {
        $passedNames = @($passedLines | ForEach-Object {
            if ($_ -match "Path=\{([^}]+)\}") { $Matches[1] } else { "<unparsed: $($_.Trim())>" }
        })
        $nameProblems += @($ExpectedNames | Where-Object { $passedNames -notcontains $_ } | ForEach-Object { "missing/not passed: $_" })
        $nameProblems += @($passedNames | Where-Object { $ExpectedNames -notcontains $_ } | ForEach-Object { "not in expected manifest: $_" })
    }

    $ok = ($failed -eq 0) -and ($passed -gt 0) -and (-not $countMismatch) -and ($nameProblems.Count -eq 0) -and ($testErrors.Count -eq 0)
    return [PSCustomObject]@{
        Passed              = $ok
        PassedCount         = $passed
        FailedCount         = $failed
        ExpectedCount       = $effectiveExpectedCount
        CountMismatch       = $countMismatch
        NameProblems        = $nameProblems
        LogErrors           = $testErrors
        AllowlistedWarnings = $allowlistedWarnings
        ResultLines         = $results
    }
}

function Test-AshenPieTelemetry {
    param(
        [Parameter(Mandatory = $true)]
        [string]$JsonPath,
        [double]$MinAvgFps = 45.0
    )
    if (-not (Test-Path -LiteralPath $JsonPath)) {
        return [PSCustomObject]@{
            Passed    = $false
            Failures  = @("PIE telemetry JSON missing: $JsonPath")
            Telemetry = $null
        }
    }
    $t = Get-Content -LiteralPath $JsonPath -Raw | ConvertFrom-Json
    $failures = @()
    if ($t.pass -ne $true) { $failures += "telemetry pass != true" }
    if ($t.mutable_active -ne $true) { $failures += "mutable_active != true" }
    if ([double]$t.avg_fps -lt $MinAvgFps) { $failures += "avg_fps ($($t.avg_fps)) < $MinAvgFps" }
    if ([double]$t.player_moved_cm -le 25.0) { $failures += "player_moved_cm ($($t.player_moved_cm)) <= 25" }
    if (([int]$t.crates_damaged + [int]$t.crates_shattered) -lt 1) { $failures += "no crates damaged/shattered" }
    if ([int]$t.lit_torches -lt 2) { $failures += "lit_torches ($($t.lit_torches)) < 2" }
    return [PSCustomObject]@{
        Passed    = ($failures.Count -eq 0)
        Failures  = $failures
        Telemetry = $t
    }
}

# Every PIE capture written since $Since under $Root must be exactly Width x Height (the 1280x722 reference size).
# Reads the PNG IHDR header. Fails closed on zero captures, a non-PNG file, or any other size.
function Test-AshenCaptureSizes {
    param(
        [Parameter(Mandatory = $true)][string]$Root,
        [Parameter(Mandatory = $true)][datetime]$Since,
        [int]$Width = 1280,
        [int]$Height = 722
    )
    $hist = @{}; $failures = @()
    $files = @(Get-ChildItem -LiteralPath $Root -Filter *.png -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $Since })
    foreach ($f in $files) {
        $b = New-Object byte[] 24
        $fs = [System.IO.File]::OpenRead($f.FullName)
        try { $n = $fs.Read($b, 0, 24) } finally { $fs.Dispose() }
        if ($n -lt 24 -or [System.Text.Encoding]::ASCII.GetString($b, 12, 4) -ne "IHDR") { $failures += "not a PNG: $($f.FullName)"; continue }
        $w = ([int]$b[16] -shl 24) -bor ([int]$b[17] -shl 16) -bor ([int]$b[18] -shl 8) -bor [int]$b[19]
        $h = ([int]$b[20] -shl 24) -bor ([int]$b[21] -shl 16) -bor ([int]$b[22] -shl 8) -bor [int]$b[23]
        $hist["${w}x${h}"] = 1 + [int]$hist["${w}x${h}"]
        if ($w -ne $Width -or $h -ne $Height) { $failures += "${w}x${h}: $($f.FullName)" }
    }
    if ($files.Count -eq 0) { $failures += "no PNG captures written under $Root since $Since" }
    return [PSCustomObject]@{
        Passed    = ($failures.Count -eq 0)
        Count     = $files.Count
        Histogram = (($hist.Keys | Sort-Object | ForEach-Object { "$_=$($hist[$_])" }) -join ", ")
        Failures  = $failures
    }
}
