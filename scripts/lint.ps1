<#
.SYNOPSIS
  Checks C++ code style (clang-format) and C++ Core Guidelines rules (clang-tidy).

.DESCRIPTION
  Checks the .cpp and .h files under src/ and tests/. CUDA (.cu) files are skipped:
  clang-tidy does not handle them well, so they rely on compiler warnings.

  Modes:
    (default)  all files
    -Changed   only files changed in the working tree (used by the Claude Code Stop hook)
    -Staged    only staged files (used by the git pre-commit hook; format check only)
    -Fix       apply clang-format and clang-tidy fixes in place
    -Hook      Claude Code "Stop" hook mode: reads the hook json from stdin and, on failure,
               prints the problems to stderr and exits with code 2.

  clang-tidy needs the compile database of a configured build (cmake --preset release).

  Escape hatch (use rarely, and say why): PPG_SKIP_LINT=1
#>
[CmdletBinding()]
param(
    [switch]$Changed,
    [switch]$Staged,
    [switch]$Fix,
    [switch]$Hook,
    [string]$Preset = "release",
    [string]$Root
)

# Native tools write to stderr even on success; with "Stop", Windows PowerShell 5.1 would
# turn that into a terminating error. Exit codes are checked by hand instead.
$ErrorActionPreference = "Continue"

if ($env:PPG_SKIP_LINT -eq "1") { exit 0 }

if (-not $Root) {
    $Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
}

if ($Hook) {
    $raw = [Console]::In.ReadToEnd()
    try {
        if ($raw -and (($raw | ConvertFrom-Json).stop_hook_active)) { exit 0 }
    } catch { }
    $Changed = $true
}

function Find-LlvmTool([string]$name) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $path = "C:\Program Files\LLVM\bin\$name.exe"
    if (Test-Path $path) { return $path }
    return $null
}

function Stop-Lint([string]$message) {
    if ($Hook) { [Console]::Error.WriteLine($message); exit 2 }
    Write-Host $message -ForegroundColor Red
    exit 1
}

$clangFormat = Find-LlvmTool "clang-format"
$clangTidy = Find-LlvmTool "clang-tidy"
if (-not $clangFormat -or -not $clangTidy) {
    Stop-Lint "clang-format / clang-tidy not found. Install LLVM:  winget install LLVM.LLVM  (or run scripts\setup.ps1)"
}

# --- which files ---------------------------------------------------------
Push-Location $Root
try {
    if ($Staged) {
        $names = @(git diff --cached --name-only --diff-filter=ACMR)
    }
    elseif ($Changed) {
        $names = @(git status --porcelain -uall | ForEach-Object {
            $p = $_.Substring(3)
            if ($p -match " -> ") { $p = ($p -split " -> ")[-1] }
            $p.Trim('"')
        })
    }
    else {
        $names = @(Get-ChildItem -Recurse -File -Path src, tests | ForEach-Object {
            $_.FullName.Substring($Root.Length + 1)
        })
    }
}
finally { Pop-Location }

$files = @($names | ForEach-Object { $_ -replace "\\", "/" } |
    Where-Object { $_ -match "^(src|tests)/.*\.(cpp|h|hpp)$" } |
    Where-Object { Test-Path (Join-Path $Root $_) })

if ($files.Count -eq 0) {
    Write-Host "Lint: no C++ files to check." -ForegroundColor Green
    exit 0
}

$problems = New-Object System.Collections.Generic.List[string]
Push-Location $Root
try {
    # --- clang-tidy first (not in -Staged mode: it is slow) ---------------
    # In -Fix mode its fixes are applied before clang-format tidies up the layout.
    if (-not $Staged) {
        $buildDir = Join-Path $Root "build/$Preset"
        if (-not (Test-Path (Join-Path $buildDir "compile_commands.json"))) {
            Stop-Lint "No compile database in build/$Preset. Run:  cmake --preset $Preset"
        }
        $tidyFiles = @($files | Where-Object { $_ -match "\.cpp$" })
        foreach ($f in $tidyFiles) {
            $tidyArgs = @("-p", $buildDir, "--quiet", $f)
            if ($Fix) { $tidyArgs += "--fix" }
            $out = & $clangTidy @tidyArgs 2>&1 | Out-String
            if (-not $Fix -and ($LASTEXITCODE -ne 0 -or $out -match "(warning|error):")) {
                $problems.Add("clang-tidy: $f`n$out")
            }
        }
    }

    # --- clang-format -----------------------------------------------------
    if ($Fix) {
        & $clangFormat -i --style=file @files 2>&1 | Out-Null
    }
    else {
        foreach ($f in $files) {
            $out = & $clangFormat --dry-run --Werror --style=file $f 2>&1 | Out-String
            if ($LASTEXITCODE -ne 0) {
                $problems.Add("clang-format: $f is not formatted (run scripts\lint.ps1 -Fix)`n$out")
            }
        }
    }
}
finally { Pop-Location }

if ($problems.Count -gt 0) {
    Stop-Lint ("Lint failed:`n" + ($problems -join "`n"))
}

Write-Host "Lint passed ($($files.Count) files)." -ForegroundColor Green
exit 0
