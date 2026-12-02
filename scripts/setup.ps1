<#
.SYNOPSIS
  One-command environment setup for ParticlesPlayground2 (Windows).

.DESCRIPTION
  1. Checks NVIDIA driver, CUDA toolkit (nvcc) and MSVC build tools.
  2. Installs CMake and Ninja through winget if missing.
  3. Clones and bootstraps vcpkg into .vcpkg/ (project-local).
  4. Configures the project (vcpkg installs everything in vcpkg.json).
  5. Builds and runs the GPU smoke test.

  Safe to re-run: every step is skipped when already done.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File scripts\setup.ps1
  powershell -ExecutionPolicy Bypass -File scripts\setup.ps1 -Preset debug
#>
[CmdletBinding()]
param(
    [ValidateSet("debug", "release")]
    [string]$Preset = "release",
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

function Write-Step([string]$msg) { Write-Host "==> $msg" -ForegroundColor Cyan }
function Write-Ok([string]$msg)   { Write-Host "    $msg" -ForegroundColor Green }
function Stop-Setup([string]$msg) { Write-Host "ERROR: $msg" -ForegroundColor Red; exit 1 }

function Update-SessionPath {
    $env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" +
                [Environment]::GetEnvironmentVariable("Path", "User")
}

function Install-WingetTool([string]$command, [string]$wingetId) {
    if (Get-Command $command -ErrorAction SilentlyContinue) {
        Write-Ok "$command already installed"
        return
    }
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
        Stop-Setup "$command is missing and winget is not available. Install $command manually."
    }
    Write-Step "Installing $command ($wingetId)"
    winget install --id $wingetId -e --source winget --accept-package-agreements --accept-source-agreements
    Update-SessionPath
    if (-not (Get-Command $command -ErrorAction SilentlyContinue)) {
        Stop-Setup "$command was installed but is not on PATH yet. Open a new terminal and re-run this script."
    }
}

# --- 1. GPU, CUDA, MSVC -------------------------------------------------
Write-Step "Checking GPU driver"
if (-not (Get-Command nvidia-smi -ErrorAction SilentlyContinue)) {
    Stop-Setup "nvidia-smi not found. Install the NVIDIA driver: https://www.nvidia.com/drivers"
}
Write-Ok (nvidia-smi --query-gpu=name,driver_version,compute_cap --format=csv,noheader)

Write-Step "Checking CUDA toolkit"
if (-not (Get-Command nvcc -ErrorAction SilentlyContinue)) {
    Stop-Setup "nvcc not found. Install the CUDA Toolkit: https://developer.nvidia.com/cuda-downloads"
}
Write-Ok ((nvcc --version | Select-String "release").Line.Trim())

Write-Step "Checking MSVC build tools"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    Stop-Setup "Visual Studio Build Tools not found. Install 'Desktop development with C++': https://visualstudio.microsoft.com/downloads/"
}
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) {
    Stop-Setup "MSVC C++ tools missing. In the VS Installer, add the 'Desktop development with C++' workload."
}
$vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"

# Load the MSVC environment (cl.exe, link.exe, ...) into this session.
if (-not (Get-Command cl -ErrorAction SilentlyContinue)) {
    cmd /c "`"$vcvars`" >nul && set" | ForEach-Object {
        if ($_ -match "^([^=]+)=(.*)$") { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
}
Write-Ok "MSVC loaded from $vsPath"

# --- 2. CMake, Ninja ----------------------------------------------------
Write-Step "Checking CMake and Ninja"
Install-WingetTool "cmake" "Kitware.CMake"
Install-WingetTool "ninja" "Ninja-build.Ninja"

# --- Code quality tools (clang-tidy, clang-format) -----------------------
Write-Step "Checking clang-tidy and clang-format (LLVM)"
$llvmBin = "C:\Program Files\LLVM\bin"
if (-not ((Get-Command clang-tidy -ErrorAction SilentlyContinue) -or (Test-Path "$llvmBin\clang-tidy.exe"))) {
    Write-Step "Installing LLVM (LLVM.LLVM)"
    winget install --id LLVM.LLVM -e --source winget --accept-package-agreements --accept-source-agreements
    if (-not (Test-Path "$llvmBin\clang-tidy.exe")) {
        Stop-Setup "LLVM was installed but clang-tidy was not found in $llvmBin"
    }
}
Write-Ok "clang-tidy and clang-format available (scripts\lint.ps1 finds them by itself)"

# --- 3. vcpkg -----------------------------------------------------------
Write-Step "Checking vcpkg"
Install-WingetTool "git" "Git.Git"
$vcpkgDir = Join-Path $root ".vcpkg"
if (-not (Test-Path (Join-Path $vcpkgDir "vcpkg.exe"))) {
    if (-not (Test-Path (Join-Path $vcpkgDir ".git"))) {
        Write-Step "Cloning vcpkg into .vcpkg (full clone, needed for version pinning)"
        git clone https://github.com/microsoft/vcpkg.git $vcpkgDir
        if ($LASTEXITCODE -ne 0) { Stop-Setup "vcpkg clone failed" }
    }
    Write-Step "Bootstrapping vcpkg"
    & (Join-Path $vcpkgDir "bootstrap-vcpkg.bat") -disableMetrics
    if ($LASTEXITCODE -ne 0) { Stop-Setup "vcpkg bootstrap failed" }
}
$env:VCPKG_ROOT = $vcpkgDir
$env:VCPKG_DISABLE_METRICS = "1"
Write-Ok "vcpkg ready at $vcpkgDir"

# --- Git hooks (docs check on commit) -----------------------------------
if (Test-Path (Join-Path $root ".git")) {
    git -C $root config core.hooksPath .githooks
    Write-Ok "git pre-commit docs check enabled (.githooks)"
}

# --- 4. Configure (installs vcpkg.json dependencies) ---------------------
Push-Location $root
try {
    Write-Step "Configuring (preset: $Preset)"
    cmake --preset $Preset
    if ($LASTEXITCODE -ne 0) { Stop-Setup "CMake configure failed" }

    if (-not $SkipBuild) {
        Write-Step "Building"
        cmake --build --preset $Preset
        if ($LASTEXITCODE -ne 0) { Stop-Setup "Build failed" }

        Write-Step "Running GPU smoke test"
        & (Join-Path $root "build\$Preset\gpu_check.exe")
        if ($LASTEXITCODE -ne 0) { Stop-Setup "GPU smoke test failed" }

        Write-Step "Running tests"
        ctest --preset $Preset
        if ($LASTEXITCODE -ne 0) { Stop-Setup "Tests failed" }

        Write-Step "Running lint (clang-format + clang-tidy)"
        & (Join-Path $PSScriptRoot "lint.ps1") -Preset $Preset
        if ($LASTEXITCODE -ne 0) { Stop-Setup "Lint failed" }
    }
}
finally { Pop-Location }

Write-Host ""
Write-Host "Setup complete." -ForegroundColor Green
Write-Host "To build later, open a terminal that has the MSVC environment (e.g. 'x64 Native Tools Command Prompt')"
Write-Host "or simply re-run this script, then:  cmake --build --preset $Preset"
