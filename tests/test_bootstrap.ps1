# test_bootstrap.ps1 - matum bootstrapping test
# Compiles and runs the bootstrap test program.
# Usage: .\tests\test_bootstrap.ps1

$ErrorActionPreference = "Stop"
$RootDir = Split-Path -Parent $PSScriptRoot

Write-Host ""
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host " matum bootstrapping test" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

Push-Location $RootDir

# Find matumc
$Matumc = Join-Path $RootDir "build\matumc.exe"
if (-not (Test-Path $Matumc)) {
    $Matumc = Join-Path $RootDir "matumc.exe"
}
if (-not (Test-Path $Matumc)) {
    Write-Host "[1/3] Building matumc..." -ForegroundColor Yellow
    & (Join-Path $RootDir "build.ps1")
    $Matumc = Join-Path $RootDir "build\matumc.exe"
}
if (-not (Test-Path $Matumc)) {
    Write-Error "ERROR: matumc.exe not found"
    Pop-Location
    exit 1
}
Write-Host "      matumc.exe ready: $Matumc" -ForegroundColor Gray

# Compile
Write-Host "[2/3] Compiling bootstrap_test.mtm..." -ForegroundColor Yellow
& $Matumc tests\bootstrap_test.mtm -o tests\bootstrap_test.exe 2>&1
if ($LASTEXITCODE -ne 0) {
    Write-Error "ERROR: matumc failed to compile bootstrap_test.mtm"
    Pop-Location
    exit 1
}
Write-Host "      tests\bootstrap_test.exe built." -ForegroundColor Gray

# Run
Write-Host "[3/3] Running tests..." -ForegroundColor Yellow
Write-Host ""
& tests\bootstrap_test.exe
$ExitCode = $LASTEXITCODE

Pop-Location

if ($ExitCode -ne 0) {
    Write-Host ""
    Write-Host "============================================================" -ForegroundColor Red
    Write-Host " SOME TESTS FAILED" -ForegroundColor Red
    Write-Host "============================================================" -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "============================================================" -ForegroundColor Green
Write-Host " ALL TESTS PASSED" -ForegroundColor Green
Write-Host "============================================================" -ForegroundColor Green
exit 0
