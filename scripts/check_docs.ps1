<#
.SYNOPSIS
  Fails when code under src/ changed but nothing under docs/ did.

.DESCRIPTION
  Modes:
    (default)  looks at the working tree (staged, unstaged and untracked files)
    -Staged    looks only at staged files (used by the git pre-commit hook)
    -Hook      Claude Code "Stop" hook mode: reads the hook json from stdin and,
               on failure, prints the message to stderr and exits with code 2 so
               the agent is sent back to update the docs.

  Escape hatch for changes that really need no documentation (refactors, ...):
    set the environment variable PPG_SKIP_DOCS_CHECK=1  (or use git commit --no-verify)

  Limits: it checks that docs/ was touched, not that the docs are correct.
#>
[CmdletBinding()]
param(
    [switch]$Staged,
    [switch]$Hook,
    [string]$Root
)

$ErrorActionPreference = "Stop"

if (-not $Root) {
    # $PSScriptRoot is not reliable inside a param() default in Windows PowerShell 5.1
    $Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
}

if ($env:PPG_SKIP_DOCS_CHECK -eq "1") { exit 0 }

if ($Hook) {
    # Avoid loops: if the agent is already continuing because of this hook, let it stop.
    $raw = [Console]::In.ReadToEnd()
    try {
        if ($raw -and (($raw | ConvertFrom-Json).stop_hook_active)) { exit 0 }
    } catch { }
}

Push-Location $Root
try {
    if ($Staged) {
        $files = @(git diff --cached --name-only)
    }
    else {
        $files = @(git status --porcelain -uall | ForEach-Object {
            $path = $_.Substring(3)
            if ($path -match " -> ") { $path = ($path -split " -> ")[-1] }
            $path.Trim('"')
        })
    }
}
finally { Pop-Location }

$files = $files | ForEach-Object { $_ -replace "\\", "/" }
$codeChanged = @($files | Where-Object { $_ -match "^src/" })
$docsChanged = @($files | Where-Object { $_ -match "^docs/" })

if ($codeChanged.Count -gt 0 -and $docsChanged.Count -eq 0) {
    $message = @(
        "Documentation check failed: files under src/ changed but nothing under docs/ did.",
        "Add a '> **TODO (docs):** ...' note in docs/user_manual.md and/or docs/developer_guide.md",
        "saying what changed (see docs/last_documented_commit.md), or update the docs directly.",
        "If this change truly needs no documentation, set PPG_SKIP_DOCS_CHECK=1 and say why.",
        "Changed code files: " + ($codeChanged -join ", ")
    ) -join "`n"

    if ($Hook) {
        [Console]::Error.WriteLine($message)
        exit 2
    }
    Write-Host $message -ForegroundColor Red
    exit 1
}

Write-Host "Documentation check passed." -ForegroundColor Green
exit 0
