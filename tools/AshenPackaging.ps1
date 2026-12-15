<#
.SYNOPSIS
  Shared helpers for the one BuildCookRun wrapper (tools/package_review_build.ps1) and its caller
  tools/nightly_cook_check.ps1. Dot-source after AshenEnv.ps1. Defines functions only; runs nothing.
  Windows PowerShell 5.1 compatible, ASCII only.
#>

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

# Review folders, all derived from the one variable ASHEN_REVIEW_DIR (tools/AshenEnv.ps1): Current = the fixed build
# folder; Previous and Cache are its siblings. Cache holds everything large a cook writes (loose cooked output, staging,
# file-system DDC unless ASHEN_PACKAGE_DDC is set) so it stays off the system drive and the shared Zen store.
# Cooked ends in the platform folder on purpose: UAT staging uses -CookOutputDir as-is only when its last folder is the
# cook platform (CopyBuildToStagingDirectory.Automation.cs), else it appends \Windows while the cooker does not.
function Get-AshenReviewPaths {
    $cur = Get-AshenReviewDir
    $parent = Split-Path -Parent $cur
    $cache = Join-Path $parent "Cache"
    $ddc = if ($env:ASHEN_PACKAGE_DDC) { $env:ASHEN_PACKAGE_DDC } else { Join-Path $cache "DDC" }
    return @{ Current = $cur; Previous = (Join-Path $parent "Previous"); Parent = $parent; Cache = $cache
              Cooked = (Join-Path $cache "Cooked\Windows"); Staged = (Join-Path $cache "Staged"); DDC = $ddc }
}

# The only place BuildCookRun arguments are built. -CookOnly: cook smoke on prebuilt editor binaries (no stage/pak).
# -ddc=AshenPackage is the project DDC graph in Config/DefaultEngine.ini (path from $env:ASHEN_PACKAGE_DDC).
function New-AshenBuildCookRunArgs {
    param([string[]]$MapPackages, [bool]$CookOnly, [string]$ArchiveDir, $Paths = (Get-AshenReviewPaths))
    $a = @("BuildCookRun", "-project=$AshenProject", "-noP4", "-platform=Win64", "-clientconfig=Development",
           "-CookOutputDir=$($Paths.Cooked)", "-ddc=AshenPackage")
    if ($CookOnly) {
        $a += @("-cook", "-skipbuild")
    } else {
        if (-not $ArchiveDir) { throw "New-AshenBuildCookRunArgs: -ArchiveDir is required for a full package." }
        $a += @("-build", "-cook", "-stage", "-stagingdirectory=$($Paths.Staged)", "-pak", "-archive", "-archivedirectory=$ArchiveDir")
    }
    $a += @("-unattended", "-utf8output", ("-map=" + ($MapPackages -join "+")))
    return $a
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
    param([object[]]$ResolvedMaps, [string]$Root = (Get-AshenReviewPaths).Cooked)
    $root = $Root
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
