# build.ps1 - Build matumc using CMake
# Usage:
#   .\build.ps1              # Debug build
#   .\build.ps1 -Release     # Release build
#   .\build.ps1 -Clean       # Clean only, no build

param(
    [switch]$Clean,
    [switch]$Release,
    [switch]$Verbose
)

$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$Root = $PSScriptRoot
$BuildDir = Join-Path $Root "build"
$Config = if ($Release) { "Release" } else { "Debug" }

function Find-CMake {
    $cmake = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmake) { return $cmake.Source }

    $paths = @(
        "${env:ProgramFiles}\CMake\bin\cmake.exe",
        "${env:ProgramFiles(x86)}\CMake\bin\cmake.exe",
        "C:\msys64\mingw64\bin\cmake.exe"
    )
    foreach ($p in $paths) {
        if (Test-Path $p) { return $p }
    }

    Write-Error "cmake not found. Install CMake or add it to PATH."
    exit 1
}

$CMake = Find-CMake

# ============================================================
# Clean
# ============================================================
if ($Clean) {
    Write-Host "Cleaning..." -ForegroundColor Yellow

    # build/ directory
    if (Test-Path $BuildDir) {
        Remove-Item -Recurse -Force $BuildDir
    }

    # Build artifact extensions (recursively clean from root)
    $ArtifactExts = @("*.obj", "*.exe", "*.pdb", "*.ilk", "*.asm", "*.s")
    Get-ChildItem -Path $Root -Recurse -Include $ArtifactExts -ErrorAction SilentlyContinue |
        Where-Object { $_.DirectoryName -notlike "*$BuildDir*" } |
        Remove-Item -Force -ErrorAction SilentlyContinue

    # Misc generated files at root
    Remove-Item (Join-Path $Root "out.c") -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $Root "out2.c") -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $Root "test_out*.txt") -ErrorAction SilentlyContinue

    # Temp / bootstrap directories (dot-prefixed)
    Get-ChildItem -Path $Root -Directory -Filter ".*" -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -ne ".git" } |
        Remove-Item -Recurse -Force -ErrorAction SilentlyContinue

    # Old named directories
    Remove-Item (Join-Path $Root "build_cmake") -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $Root "out") -Recurse -Force -ErrorAction SilentlyContinue

    Write-Host "Clean done." -ForegroundColor Green
    exit 0
}

# ============================================================
# Configure
# ============================================================
if (-not (Test-Path $BuildDir)) {
    New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
}

Write-Host ""
Write-Host "============================================" -ForegroundColor Cyan
Write-Host " matumc build ($Config) via CMake" -ForegroundColor Cyan
Write-Host "============================================" -ForegroundColor Cyan
Write-Host ""

$Generator = ""
if ($IsWindows -or $env:OS -eq "Windows_NT") {
    $msvc = Get-Command cl -ErrorAction SilentlyContinue
    if ($msvc) {
        Write-Host "Using MSVC toolchain" -ForegroundColor Gray
    } else {
        $mingw = Get-Command gcc -ErrorAction SilentlyContinue
        if ($mingw) {
            Write-Host "Using MinGW toolchain" -ForegroundColor Gray
            $Generator = "-G", "MinGW Makefiles"
        }
    }
}

Write-Host "[configure] cmake -B build" -ForegroundColor Yellow
$ConfigArgs = @("-B", $BuildDir, "-DCMAKE_BUILD_TYPE=$Config")
if ($Generator) { $ConfigArgs = $Generator + $ConfigArgs }
& $CMake @ConfigArgs
if ($LASTEXITCODE -ne 0) {
    Write-Error "CMake configure failed"
    exit 1
}

# ============================================================
# Build
# ============================================================
Write-Host ""
Write-Host "[build] cmake --build build --config $Config" -ForegroundColor Yellow
$BuildArgs = @("--build", $BuildDir, "--config", $Config)
if ($Verbose) { $BuildArgs += "--verbose" }
& $CMake @BuildArgs
if ($LASTEXITCODE -ne 0) {
    Write-Error "CMake build failed"
    exit 1
}

# ============================================================
# Verify output
# ============================================================
$ExePath = Join-Path $BuildDir "matumc.exe"
if (-not (Test-Path $ExePath)) {
    $ExePath = Join-Path $BuildDir "$Config\matumc.exe"
}
if (-not (Test-Path $ExePath)) {
    $ExePath = Join-Path $BuildDir "matumc"
}

if (Test-Path $ExePath) {
    Write-Host ""
    Write-Host "Build succeeded: $ExePath" -ForegroundColor Green
} else {
    Write-Error "Build succeeded but matumc executable not found in $BuildDir"
    exit 1
}

exit 0
