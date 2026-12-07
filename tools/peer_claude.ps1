<#
.SYNOPSIS
    Invoke Claude Code CLI (`claude -p`) as a peer engineer from Antigravity.
.DESCRIPTION
    Resolves repo root dynamically (no hardcoded paths) and pipes prompts via stdin
    to avoid PowerShell quoting issues. Supports consult (read-only), review (read-only),
    and build (acceptEdits / optional worktree) modes, plus --resume for multi-turn dialogue.
.EXAMPLE
    .\tools\peer_claude.ps1 -Mode consult -Prompt "Pressure-test our approach for X"
.EXAMPLE
    .\tools\peer_claude.ps1 -Mode review -PromptFile review_prompt.txt -Json
.EXAMPLE
    .\tools\peer_claude.ps1 -Mode review -SessionId "<uuid>" -Prompt "Addressed finding #1 in commit abc123..."
#>
[CmdletBinding()]
param(
    [ValidateSet('consult', 'review', 'build')]
    [string]$Mode = 'consult',

    [string]$Prompt,

    [string]$PromptFile,

    [string]$SessionId,

    [string]$Model,

    [ValidateSet('low', 'medium', 'high', 'xhigh', 'max')]
    [string]$Effort,

    [string]$Worktree,

    [switch]$Json
)

$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

$claudeCmd = Get-Command 'claude' -ErrorAction SilentlyContinue
if (-not $claudeCmd) {
    Write-Error "claude CLI not found on PATH. Install Claude Code or check PATH."
    exit 1
}

if ($PromptFile) {
    if (-not (Test-Path -LiteralPath $PromptFile)) {
        Write-Error "PromptFile not found: $PromptFile"
        exit 1
    }
    $promptText = Get-Content -LiteralPath $PromptFile -Raw -Encoding UTF8
} elseif ($Prompt) {
    $promptText = $Prompt
} else {
    Write-Error "Provide either -Prompt or -PromptFile."
    exit 1
}

if ([string]::IsNullOrWhiteSpace($promptText)) {
    Write-Error "Prompt is empty."
    exit 1
}

$cliArgs = @('-p')

switch ($Mode) {
    'consult' { $cliArgs += @('--permission-mode', 'plan') }
    'review'  { $cliArgs += @('--permission-mode', 'plan') }
    'build'   {
        $cliArgs += @('--permission-mode', 'acceptEdits')
        if ($Worktree) {
            $cliArgs += @('--worktree', $Worktree)
        }
    }
}

if ($SessionId) {
    $cliArgs += @('--resume', $SessionId)
}
if ($Model) {
    $cliArgs += @('--model', $Model)
}
if ($Effort) {
    $cliArgs += @('--effort', $Effort)
}
if ($Json) {
    $cliArgs += @('--output-format', 'json')
} else {
    $cliArgs += @('--output-format', 'text')
}

Push-Location -LiteralPath $repoRoot
try {
    $output = $promptText | & $claudeCmd.Source @cliArgs
    $exitCode = $LASTEXITCODE
} finally {
    Pop-Location
}

if ($exitCode -ne 0) {
    Write-Error "claude exited with code $exitCode."
    if ($output) { $output | Write-Output }
    exit $exitCode
}

$joined = ($output -join "`n").Trim()
if ([string]::IsNullOrWhiteSpace($joined)) {
    Write-Error "claude returned empty output."
    exit 1
}

Write-Output $joined
exit 0
