<#
.SYNOPSIS
    Invoke OpenCode CLI (`opencode run`) with a free-tier "work goblin" model from Antigravity or Claude Code.
.DESCRIPTION
    Resolves repo root dynamically and discovers `opencode` on PATH or `$env:APPDATA\npm` (no hardcoded paths).
    Enforces UTF-8 no-BOM piping under Windows PowerShell 5.1 and ALWAYS pipes input on stdin so `opencode run`
    never hangs waiting on stdin EOF in non-TTY shells.
    Use for low-blast-radius grunt work: codebase scouting, log/JSON triage, boilerplate, and scratch Sculta/Forma drafts.
    Do NOT use for UE 5.9 C++ architecture, cross-reviews, or editing test manifests/thresholds.
.EXAMPLE
    .\tools\goblin_opencode.ps1 -Mode scout -Prompt "List every caller of GetEffectiveAttackSpeedMultiplier as file:line"
.EXAMPLE
    .\tools\goblin_opencode.ps1 -Mode draft -Model opencode/deepseek-v4.1-flash-free -PromptFile task.txt
.EXAMPLE
    .\tools\goblin_opencode.ps1 -Mode scout -Model opencode/big-pickle -Prompt "Reply PONG"
#>
[CmdletBinding()]
param(
    [ValidateSet('scout', 'draft')]
    [string]$Mode = 'scout',

    [string]$Prompt,

    [string]$PromptFile,

    [string]$Model = 'opencode/deepseek-v4.1-flash-free',

    [string]$SessionId,

    [string]$Worktree,

    [switch]$Json
)

$ErrorActionPreference = 'Stop'

# Ensure UTF-8 piping in Windows PowerShell 5.1 so non-ASCII chars aren't mangled.
$utf8NoBom = [System.Text.UTF8Encoding]::new($false)
$OutputEncoding = $utf8NoBom
[Console]::OutputEncoding = $utf8NoBom

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

# Include user global npm bin dynamically if not already on PATH (no hardcoded user path).
if ($env:APPDATA) {
    $npmBin = Join-Path $env:APPDATA 'npm'
    if ((Test-Path -LiteralPath $npmBin) -and ($env:PATH -notlike "*$npmBin*")) {
        $env:PATH = "$npmBin;$env:PATH"
    }
}

$opencodeCmd = Get-Command 'opencode' -ErrorAction SilentlyContinue
if (-not $opencodeCmd) {
    [Console]::Error.WriteLine("ERROR: opencode CLI not found on PATH or APPDATA\npm. Install via: npm install -g @opencode/cli")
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

# Prepend concise role guardrail matching AGENTS.md
if ($Mode -eq 'scout') {
    $guardrail = "[GOBLIN SCOUT MODE — READ-ONLY] Do NOT create, edit, or delete any files, and do NOT run mutating git/build commands. Cite exact file:line evidence for every finding.`n`n"
} else {
    $guardrail = "[GOBLIN DRAFT MODE] Follow AGENTS.md strictly. Stay strictly within the requested paths/scratch directory; never edit test manifests/thresholds or run git push.`n`n"
}
$fullPrompt = $guardrail + $promptText

$cliArgs = @('run', '--archived', '--auto', '-m', $Model)

if ($SessionId) {
    $cliArgs += @('-s', $SessionId)
}
if ($Worktree) {
    $cliArgs += @('-w', $Worktree)
}
if ($Json) {
    $cliArgs += @('--format', 'json')
}

Push-Location -LiteralPath $repoRoot
try {
    # Always pipe prompt via stdin so opencode run receives EOF cleanly in non-TTY shells.
    $output = $fullPrompt | & $opencodeCmd.Source @cliArgs
    $exitCode = $LASTEXITCODE
} finally {
    Pop-Location
}

$joined = ($output -join "`n").Trim()

if ($exitCode -ne 0) {
    if (-not [string]::IsNullOrWhiteSpace($joined)) {
        Write-Output $joined
    }
    [Console]::Error.WriteLine("ERROR: opencode exited with code $exitCode (model=$Model).")
    exit $exitCode
}

if ([string]::IsNullOrWhiteSpace($joined)) {
    [Console]::Error.WriteLine("ERROR: opencode returned empty output (model=$Model).")
    exit 1
}

Write-Output $joined
exit 0
