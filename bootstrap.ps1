# bootstrap.ps1 - matum native self-hosting
#
# stage0: CMake -> build/matumc.exe
# stage1: matumc.exe compiles matumc.mtm -> stage1.exe
#         stage1.exe stage1.mtm -> stage1.asm
# stage2: ml64 + link -> stage2.exe
#         stage2.exe stage2.mtm -> stage2.asm
#         stage1.asm == stage2.asm  (fixed point)
#
# Usage:
#   .\bootstrap.ps1
#   .\bootstrap.ps1 -NoClean
#   .\bootstrap.ps1 -Debug

param(
    [switch]$NoClean,
    [switch]$Debug,
    [string]$OutDir = "bootstrap"
)

$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot
$BootDir = Join-Path $Root $OutDir
$BuildDir = Join-Path $Root "build"

function Fail($Message) {
    Write-Host ""
    Write-Host "[FAIL] $Message" -ForegroundColor Red
    exit 1
}

Push-Location $Root
$OldTmp = $env:TMP
$OldTemp = $env:TEMP

try {
    Write-Host ""
    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host " matum native bootstrap: C -> native -> native" -ForegroundColor Cyan
    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host ""

    # ------------------------------------------------------------
    # stage0: build matumc.exe with CMake
    # ------------------------------------------------------------
    Write-Host "[stage0] build matumc.exe with CMake" -ForegroundColor Yellow
    if (-not $NoClean) {
        & (Join-Path $Root "build.ps1") -Clean
    }
    $BuildArgs = @{}
    if (-not $Debug) { $BuildArgs.Release = $true }

    & (Join-Path $Root "build.ps1") @BuildArgs
    if ($LASTEXITCODE -ne 0) {
        Fail "stage0 build failed"
    }

    $MatumcExe = Join-Path $BuildDir "matumc.exe"
    if (-not (Test-Path $MatumcExe)) {
        Fail "build/matumc.exe not found"
    }

    $MatumSource = Join-Path $Root "matumc.mtm"
    if (-not (Test-Path $MatumSource)) { Fail "matumc.mtm not found" }

    if (-not (Test-Path $BootDir)) {
        New-Item -ItemType Directory -Force -Path $BootDir | Out-Null
    }

    $Stage1Exe = Join-Path $BootDir "stage1.exe"
    $Stage1Asm = Join-Path $BootDir "stage1.asm"
    $Stage1Obj = Join-Path $BootDir "stage1.obj"
    $Stage2Exe = Join-Path $BootDir "stage2.exe"
    $Stage2Asm = Join-Path $BootDir "stage2.asm"
    $Stage1Input = Join-Path $BootDir "stage1.mtm"
    $Stage2Input = Join-Path $BootDir "stage2.mtm"

    Remove-Item $Stage1Exe, $Stage1Asm, $Stage1Obj, $Stage2Exe, $Stage2Asm, $Stage1Input, $Stage2Input -Force -ErrorAction SilentlyContinue

    # ------------------------------------------------------------
    # stage1: matumc.exe compiles matumc.mtm -> stage1.exe
    # ------------------------------------------------------------
    Write-Host ""
    Write-Host "[stage1] matumc.exe compiles matumc.mtm -> stage1.exe" -ForegroundColor Yellow
    & $MatumcExe $MatumSource -o $Stage1Exe
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $Stage1Exe)) {
        Fail "stage1 build failed"
    }

    Write-Host "[stage1] stage1.exe compiles matumc.mtm -> stage1.asm" -ForegroundColor Yellow
    Copy-Item -LiteralPath $MatumSource -Destination $Stage1Input
    & $Stage1Exe $Stage1Input
    $Rc = $LASTEXITCODE
    if ($Rc -ne 0 -or -not (Test-Path $Stage1Asm)) {
        Fail "stage1 execution failed (exit $Rc)"
    }

    # ------------------------------------------------------------
    # stage2: ml64 + link -> stage2.exe
    # ------------------------------------------------------------
    $Ml64 = Get-Command ml64.exe -ErrorAction SilentlyContinue
    $Link = Get-Command link.exe -ErrorAction SilentlyContinue
    if (-not $Ml64) { Fail "ml64.exe not found in PATH (build.ps1 should initialize MSVC)" }
    if (-not $Link) { Fail "link.exe not found in PATH (build.ps1 should initialize MSVC)" }

    $env:TMP = $BootDir
    $env:TEMP = $BootDir

    Write-Host ""
    Write-Host "[stage2] ml64 assembles stage1.asm" -ForegroundColor Yellow
    Push-Location $BootDir
    & $Ml64.Source /nologo /c "stage1.asm"
    $MlRc = $LASTEXITCODE
    Pop-Location
    if ($MlRc -ne 0 -or -not (Test-Path $Stage1Obj)) {
        Fail "ml64 failed (exit $MlRc)"
    }

    Write-Host "[stage2] link -> stage2.exe" -ForegroundColor Yellow
    Push-Location $BootDir
    & $Link.Source /nologo /subsystem:console /out:stage2.exe stage1.obj `
        libcmt.lib libvcruntime.lib oldnames.lib kernel32.lib
    $LinkRc = $LASTEXITCODE
    Pop-Location
    if ($LinkRc -ne 0 -or -not (Test-Path $Stage2Exe)) {
        Fail "link failed (exit $LinkRc)"
    }

    Write-Host "[stage2] stage2.exe compiles matumc.mtm -> stage2.asm" -ForegroundColor Yellow
    Copy-Item -LiteralPath $MatumSource -Destination $Stage2Input
    & $Stage2Exe $Stage2Input
    $Rc = $LASTEXITCODE
    if ($Rc -ne 0 -or -not (Test-Path $Stage2Asm)) {
        Fail "stage2 execution failed (exit $Rc)"
    }

    # ------------------------------------------------------------
    # Fixed point check
    # ------------------------------------------------------------
    Write-Host ""
    $Hash1 = (Get-FileHash -Algorithm SHA256 -Path $Stage1Asm).Hash
    $Hash2 = (Get-FileHash -Algorithm SHA256 -Path $Stage2Asm).Hash

    Write-Host "stage1.asm SHA256: $Hash1" -ForegroundColor Gray
    Write-Host "stage2.asm SHA256: $Hash2" -ForegroundColor Gray

    if ($Hash1 -ne $Hash2) {
        Write-Host ""
        Write-Host "stage1.asm != stage2.asm" -ForegroundColor Red
        Compare-Object (Get-Content $Stage1Asm) (Get-Content $Stage2Asm) |
            Select-Object -First 30 |
            Format-Table -AutoSize |
            Out-String |
            Write-Host
        Fail "bootstrap fixed point not reached"
    }

    Write-Host ""
    Write-Host "============================================================" -ForegroundColor Green
    Write-Host " native bootstrap OK" -ForegroundColor Green
    Write-Host "============================================================" -ForegroundColor Green
    Write-Host "  stage1.asm == stage2.asm" -ForegroundColor Green
    Write-Host "  stage1: $Stage1Exe" -ForegroundColor Gray
    Write-Host "  stage2: $Stage2Exe" -ForegroundColor Gray
    Write-Host ""
}
finally {
    $env:TMP = $OldTmp
    $env:TEMP = $OldTemp
    Pop-Location
}

exit 0
