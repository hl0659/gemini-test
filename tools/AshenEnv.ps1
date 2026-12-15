<#
.SYNOPSIS
  The one place PowerShell runners get machine paths from. Dot-source it:  . "$PSScriptRoot\AshenEnv.ps1"
  Machine paths come only from environment variables (set once per PC, e.g. `setx UE5_ROOT <UE 5.9 folder>`):
    UE5_ROOT     - UE 5.9 install folder (the one that contains Engine\)        [required by UE runners]
    BLENDER_EXE  - full path to blender.exe                                     [required by Blender runners]
    ASHEN_REVIEW_DIR - fixed packaged Review Build folder (e.g. <drive>\AshenReview\Current); its parent also holds
                   Previous and Cache (cook output, staging, DDC)                [required by package_review_build.ps1]
  Python tools use tools/ashen_paths.py, which reads the same variables.
#>
$AshenRepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$AshenProject  = Join-Path $AshenRepoRoot "AshenSpire.uproject"

function Get-AshenUE5Root {
    if (-not $env:UE5_ROOT) { throw "UE5_ROOT is not set. Set it to your UE 5.9 install folder (the one containing Engine\), e.g. setx UE5_ROOT <path>, then reopen the shell." }
    if (-not (Test-Path (Join-Path $env:UE5_ROOT "Engine"))) { throw "UE5_ROOT='$($env:UE5_ROOT)' has no Engine\ folder." }
    return $env:UE5_ROOT
}
function Get-AshenEditorCmd { Join-Path (Get-AshenUE5Root) "Engine\Binaries\Win64\UnrealEditor-Cmd.exe" }
function Get-AshenBuildBat  { Join-Path (Get-AshenUE5Root) "Engine\Build\BatchFiles\Build.bat" }
function Get-AshenRunUATBat { Join-Path (Get-AshenUE5Root) "Engine\Build\BatchFiles\RunUAT.bat" }
function Get-AshenBlenderExe {
    if (-not $env:BLENDER_EXE) { throw "BLENDER_EXE is not set. Set it to the full path of blender.exe (setx BLENDER_EXE <path>)." }
    if (-not (Test-Path $env:BLENDER_EXE)) { throw "BLENDER_EXE='$($env:BLENDER_EXE)' does not exist." }
    return $env:BLENDER_EXE
}
function Get-AshenReviewDir {
    if (-not $env:ASHEN_REVIEW_DIR) { throw "ASHEN_REVIEW_DIR is not set. Set it once to the packaged Review Build folder, e.g. setx ASHEN_REVIEW_DIR <drive>:\AshenReview\Current (on this PC E:), then reopen the shell." }
    return [System.IO.Path]::GetFullPath($env:ASHEN_REVIEW_DIR)
}
