<#
.SYNOPSIS
    Invoke Claude Code CLI (`claude -p`) as a peer engineer from Antigravity.
.DESCRIPTION
    Resolves repo root dynamically (no hardcoded paths), enforces UTF-8 piping
    under Windows PowerShell 5.1, and supports consult (read-only), review (read-only),
    and build (acceptEdits + scoped check/git Bash allowlist / optional worktree) modes,
    plus --resume for multi-turn dialogue.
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

# Ensure UTF-8 piping in Windows PowerShell 5.1 so non-ASCII chars (em-dash, arrows, etc.) aren't mangled.
$utf8NoBom = [System.Text.UTF8Encoding]::new($false)
$OutputEncoding = $utf8NoBom
[Console]::OutputEncoding = $utf8NoBom

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

$claudeCmd = Get-Command 'claude' -ErrorAction SilentlyContinue
if (-not $claudeCmd -and $env:APPDATA) {
    $npmBin = Join-Path $env:APPDATA 'npm'
    if (Test-Path -LiteralPath $npmBin) {
        $env:PATH = "$npmBin;$env:PATH"
        $claudeCmd = Get-Command 'claude' -ErrorAction SilentlyContinue
    }
}
if (-not $claudeCmd) {
    [Console]::Error.WriteLine("ERROR: claude CLI not found on PATH (checked `$env:APPDATA\npm too). Install Claude Code or check PATH.")
    exit 1
}

if ($PromptFile) {
    if (-not (Test-Path -LiteralPath $PromptFile)) {
        [Console]::Error.WriteLine("ERROR: PromptFile not found: $PromptFile")
        exit 1
    }
    $promptText = Get-Content -LiteralPath $PromptFile -Raw -Encoding UTF8
} elseif ($Prompt) {
    $promptText = $Prompt
} else {
    [Console]::Error.WriteLine("ERROR: Provide either -Prompt or -PromptFile.")
    exit 1
}

if ([string]::IsNullOrWhiteSpace($promptText)) {
    [Console]::Error.WriteLine("ERROR: Prompt is empty.")
    exit 1
}

$cliArgs = @('-p')

switch ($Mode) {
    'consult' { $cliArgs += @('--permission-mode', 'plan') }
    'review'  { $cliArgs += @('--permission-mode', 'plan') }
    'build'   {
        $cliArgs += @('--permission-mode', 'acceptEdits')
        $cliArgs += @(
            '--allowedTools',
            'Read,Edit,Write,Glob,Grep,Bash(git status*),Bash(git diff*),Bash(git log*),Bash(git add*),Bash(git commit*),Bash(python tools/*),Bash(python3 tools/*),Bash(powershell* -File tools/run_checks.ps1*)'
        )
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

$joined = ($output -join "`n").Trim()

if ($exitCode -ne 0) {
    if (-not [string]::IsNullOrWhiteSpace($joined)) {
        Write-Output $joined
    }
    [Console]::Error.WriteLine("ERROR: claude exited with code $exitCode.")
    exit $exitCode
}

if ([string]::IsNullOrWhiteSpace($joined)) {
    [Console]::Error.WriteLine("ERROR: claude returned empty output.")
    exit 1
}

Write-Output $joined
exit 0
