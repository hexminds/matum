# setup_env.ps1 - Initialize VS x64 build tools environment for matumc
# Usage: . .\setup_env.ps1   (dot-source to keep env in current session)
# or run from any new terminal before building.

$ErrorActionPreference = "Stop"

# Try to find vcvars64.bat — check VS 2022+ (version 17/18) first
$vsPaths = @(
    "${env:ProgramFiles}\Microsoft Visual Studio\18\Enterprise\VC\Auxiliary\Build\vcvars64.bat",
    "${env:ProgramFiles}\Microsoft Visual Studio\18\Professional\VC\Auxiliary\Build\vcvars64.bat",
    "${env:ProgramFiles}\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat",
    "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat",
    "${env:ProgramFiles}\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat",
    "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
    "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
    "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
    "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2017\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
)

$vcvars = $null
foreach ($p in $vsPaths) {
    if (Test-Path $p) {
        $vcvars = $p
        break
    }
}

if (-not $vcvars) {
    Write-Host "ERROR: Cannot find vcvars64.bat." -ForegroundColor Red
    Write-Host "Install Visual Studio 2022+ with 'Desktop development with C++' workload." -ForegroundColor Yellow
    Write-Host "Checked paths:" -ForegroundColor Yellow
    foreach ($p in $vsPaths) {
        Write-Host "  $p"
    }
    exit 1
}

Write-Host "Found: $vcvars" -ForegroundColor Green

# Run vcvars64.bat in cmd.exe and import all environment changes into PowerShell
Write-Host "Initializing VS x64 build tools environment..." -ForegroundColor Cyan

$envDump = & cmd /c "`"$vcvars`" >nul 2>&1 && set"

$envDump | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)') {
        $name  = $matches[1]
        $value = $matches[2]
        # Skip internal cmd variables
        if ($name -ne 'CommonProgramFiles(x86)' -and
            $name -ne 'ProgramFiles(x86)' -and
            $name -ne 'PROCESSOR_ARCHITEW6432') {
            Set-Item -Force "env:$name" -Value $value
        }
    }
}

# Verify key tools are visible
Write-Host ""
Write-Host "Verifying tools..." -ForegroundColor Cyan

$ml64 = Get-Command ml64.exe -ErrorAction SilentlyContinue
if ($ml64) {
    Write-Host "  ml64   : $($ml64.Source)" -ForegroundColor Green
} else {
    Write-Host "  ml64   : NOT FOUND" -ForegroundColor Red
}

$link = Get-Command link.exe -ErrorAction SilentlyContinue
if ($link) {
    Write-Host "  link   : $($link.Source)" -ForegroundColor Green
} else {
    Write-Host "  link   : NOT FOUND" -ForegroundColor Red
}

$cl = Get-Command cl.exe -ErrorAction SilentlyContinue
if ($cl) {
    Write-Host "  cl     : $($cl.Source)" -ForegroundColor Green
} else {
    Write-Host "  cl     : NOT FOUND" -ForegroundColor Red
}

# Make the repository's system library modules (e.g. import "jsonc";)
# resolvable from any working directory.
$libDir = Join-Path $PSScriptRoot "src\lib"
if (Test-Path $libDir) {
    if ($env:MATUM_LIB_PATH) {
        $env:MATUM_LIB_PATH = "$libDir;$env:MATUM_LIB_PATH"
    } else {
        $env:MATUM_LIB_PATH = $libDir
    }
    Write-Host "  libpath: $libDir (MATUM_LIB_PATH)" -ForegroundColor Green
}

Write-Host ""
Write-Host "Environment ready. You can now run: .\build.ps1" -ForegroundColor Green
