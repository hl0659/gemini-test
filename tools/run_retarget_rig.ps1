<#
.SYNOPSIS
  Run tools/ue5_retarget_rig.py for any JSON RetargetManifest, staging only the required
  external Fab Vault folders into Content/ and cleaning them up unconditionally on exit.

.EXAMPLE
  .\tools\run_retarget_rig.ps1 -Manifest "Config/Animation/RetargetManifests/<name>.json"
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Manifest,
    [string]$ProjectOverride = ""
)

$ErrorActionPreference = "Stop"
. "$PSScriptRoot\AshenEnv.ps1"

$editorCmd = Get-AshenEditorCmd
$projectPath = if ($ProjectOverride) { $ProjectOverride } else { $AshenProject }
$projectRoot = Split-Path -Parent $projectPath

$manifestFull = if ([System.IO.Path]::IsPathRooted($Manifest)) { $Manifest } else { Join-Path $AshenRepoRoot $Manifest }
if (-not (Test-Path $manifestFull)) { throw "Manifest not found: $manifestFull" }
$mObj = Get-Content -Raw -Path $manifestFull | ConvertFrom-Json

# Collect unique vault_content_subdir entries referenced by source_profile(s) in the manifest
$profilesDir = Join-Path $AshenRepoRoot "Config\Animation\RigProfiles"
$vaultSubdirs = New-Object System.Collections.Generic.HashSet[string]
foreach ($clip in $mObj.clips) {
    $pf = Join-Path $profilesDir "$($clip.source_profile).json"
    if (-not (Test-Path $pf)) { throw "Source profile not found: $pf" }
    $pObj = Get-Content -Raw -Path $pf | ConvertFrom-Json
    if ($pObj.vault_content_subdir) {
        [void]$vaultSubdirs.Add([string]$pObj.vault_content_subdir)
    }
}

$stagedTopDirs = New-Object System.Collections.Generic.List[string]
if ($vaultSubdirs.Count -gt 0) {
    if (-not $env:ASHEN_FAB_VAULT) {
        throw "ASHEN_FAB_VAULT is not set. Set it to your AshenFabVault UE 5.9 folder (setx ASHEN_FAB_VAULT <path>)."
    }
}

$scriptPath = Join-Path $AshenRepoRoot "tools\ue5_retarget_rig.py"
$logDir = Join-Path $AshenRepoRoot "Saved\QA\Retarget"
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$logPath = Join-Path $logDir "$($mObj.manifest_name)_retarget.log"

$env:ASHEN_REPO_ROOT = $AshenRepoRoot
$env:ASHEN_RETARGET_MANIFEST = $manifestFull

# Check every staging target before copying anything. Staging only ever creates fresh top-level
# Content folders, so cleanup can delete them whole; a pre-existing folder would leave copies behind
# (and Copy-Item into an existing folder nests, e.g. Wolf\Wolf).
$stagePlan = New-Object System.Collections.Generic.List[object]
$plannedTopDirs = New-Object System.Collections.Generic.HashSet[string]
foreach ($sub in $vaultSubdirs) {
    $relParts = $sub.Trim("/\").Split(@("/", "\"))
    $topDir = Join-Path $projectRoot (Join-Path "Content" $relParts[0])
    $src = Join-Path $env:ASHEN_FAB_VAULT (Join-Path "Content" ($sub -replace "/", "\"))
    $dst = Join-Path $projectRoot (Join-Path "Content" ($sub -replace "/", "\"))
    if (-not (Test-Path $src)) { throw "Missing Fab Vault folder: $src" }
    if ((Test-Path $topDir) -and -not $plannedTopDirs.Contains($topDir)) {
        throw "Staging folder already exists: $topDir. Remove it (or close the editor holding it) before running; refusing to stage into it."
    }
    if (Test-Path $dst) { throw "Staging destination already exists: $dst" }
    [void]$plannedTopDirs.Add($topDir)
    $stagePlan.Add([pscustomobject]@{ Src = $src; Dst = $dst; TopDir = $topDir })
}

try {
    foreach ($step in $stagePlan) {
        if (-not $stagedTopDirs.Contains($step.TopDir)) { $stagedTopDirs.Add($step.TopDir) }
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $step.Dst) | Out-Null
        Copy-Item -Recurse $step.Src $step.Dst
    }

    Invoke-AshenPolite { & $editorCmd $projectPath "-ExecutePythonScript=$scriptPath" -Unattended -NoSplash -NoSound -NullRHI -stdout -FullStdOutLogOutput 2>&1 | Out-File -FilePath $logPath -Encoding utf8 }
    $ec = $LASTEXITCODE
    Select-String -Path $logPath -Pattern "LogPython:.*(\[RETARGET_RIG\]|RETARGET_RIG_ALL_OK|Error:|Exception:|Traceback|RuntimeError)" | ForEach-Object { $_.Line }
    if ($ec -ne 0) {
        throw "UnrealEditor-Cmd exited with code $ec (see $logPath)"
    }
    if (-not (Select-String -Path $logPath -Pattern "RETARGET_RIG_ALL_OK" -Quiet)) {
        throw "Missing RETARGET_RIG_ALL_OK marker in $logPath"
    }
    Write-Host "RUN_RETARGET_RIG_OK manifest=$($mObj.manifest_name)"
} finally {
    foreach ($d in $stagedTopDirs) {
        if (Test-Path $d) {
            Remove-Item -Recurse -Force $d
        }
    }
}
