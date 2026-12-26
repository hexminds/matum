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
    [ValidateSet("msvc", "tatum")]
    [string]$Toolchain = "tatum",
    [ValidateSet("l1", "l2", "all")]
    [string]$Mode = "l1",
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

function Ensure-VsDevShell {
    if ($env:LIB -and (Get-Command link.exe -ErrorAction SilentlyContinue)) { return }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path -LiteralPath $vswhere)) { return }
    $vsRoot = (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
    if (-not $vsRoot) { $vsRoot = (& $vswhere -latest -products * -property installationPath | Select-Object -First 1) }
    if ($vsRoot) {
        $devshell = Join-Path $vsRoot "Common7\Tools\Launch-VsDevShell.ps1"
        if (Test-Path -LiteralPath $devshell) {
            & $devshell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
        }
    }
}

Push-Location $Root
$OldTmp = $env:TMP
$OldTemp = $env:TEMP
$OldToolchain = $env:MATUM_TOOLCHAIN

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
        # 清理不完整不阻断自举：后续产物会覆盖写，残留只是占空间。
        # 但不能静默——要把"这次没清干净"说清楚。
        if ($LASTEXITCODE -ne 0) {
            Write-Host "[warn] clean incomplete; continuing (artifacts will be regenerated)" -ForegroundColor Yellow
        }
    }
    $BuildArgs = @{}
    if (-not $Debug) { $BuildArgs.Release = $true }

    # stage0 只需要编译器产物，不应触发全量测试（BUG-007：旧实现未带 -SkipTest，
    # 在配了删除护栏的机器上会因测试清理临时目录被拦而中断自举）。
    & (Join-Path $Root "build.ps1") @BuildArgs -SkipTest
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

    if ($Mode -eq "l2" -or $Mode -eq "all") {
        $ManifestPath = Join-Path $Root "compiler\matum.toml"
        if (-not (Test-Path $ManifestPath)) { Fail "compiler/matum.toml not found" }
        if (-not $env:LIB) {
            Ensure-VsDevShell
        }
        $L2S1 = Join-Path $BootDir "l2_stage1.exe"
        $L2S2 = Join-Path $BootDir "l2_stage2.exe"
        $L2S3 = Join-Path $BootDir "l2_stage3.exe"
        foreach ($p in @($L2S1, $L2S2, $L2S3)) {
            if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force }
        }

        Write-Host ""
        Write-Host "[L2 stage1] matumc.exe --manifest compiler/matum.toml -> l2_stage1.exe (toolchain=$Toolchain)" -ForegroundColor Yellow
        $env:MATUM_TOOLCHAIN = $Toolchain
        & $MatumcExe --manifest $ManifestPath -o $L2S1
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path $L2S1)) { Fail "L2 stage1 build failed" }

        Write-Host "[L2 stage2] l2_stage1.exe --manifest compiler/matum.toml -> l2_stage2.exe" -ForegroundColor Yellow
        & $L2S1 --manifest $ManifestPath -o $L2S2
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path $L2S2)) { Fail "L2 stage2 build failed" }

        Write-Host "[L2 stage3] l2_stage2.exe --manifest compiler/matum.toml -> l2_stage3.exe" -ForegroundColor Yellow
        & $L2S2 --manifest $ManifestPath -o $L2S3
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path $L2S3)) { Fail "L2 stage3 build failed" }

        $l2Asms = @(Get-ChildItem -LiteralPath $BootDir -Filter "l2_stage2.exe_*.asm" | Sort-Object { [int]($_.BaseName -replace '^.*_(\d+)$','$1') })
        if ($l2Asms.Count -eq 0) { Fail "No L2 module asm outputs found" }
        for ($mi = 0; $mi -lt $l2Asms.Count; $mi++) {
            $h2 = (Get-FileHash "${L2S2}_$mi.asm" -Algorithm SHA256).Hash
            $h3 = (Get-FileHash "${L2S3}_$mi.asm" -Algorithm SHA256).Hash
            Write-Host "  module $mi SHA256: $h2"
            if ($h2 -ne $h3) {
                Fail "L2 fixed-point mismatch on module $mi ($h2 != $h3)"
            }
        }

        Write-Host ""
        Write-Host "============================================================" -ForegroundColor Green
        Write-Host " native L2 bootstrap OK ($($l2Asms.Count) modules)" -ForegroundColor Green
        Write-Host "============================================================" -ForegroundColor Green
        Write-Host "  l2_stage2.asm[0..$($l2Asms.Count - 1)] == l2_stage3.asm[0..$($l2Asms.Count - 1)]"
        Write-Host "  stage1: $L2S1"
        Write-Host "  stage2: $L2S2"
        Write-Host "  stage3: $L2S3"
        Write-Host ""
        if ($Mode -eq "l2") { exit 0 }
    }

    $Stage1Exe = Join-Path $BootDir "stage1.exe"
    $Stage1Asm = Join-Path $BootDir "stage1.asm"
    $Stage1Obj = Join-Path $BootDir "stage1.obj"
    $Stage2Exe = Join-Path $BootDir "stage2.exe"
    $Stage2Asm = Join-Path $BootDir "stage2.asm"
    $Stage1Input = Join-Path $BootDir "stage1.mtm"
    $Stage2Input = Join-Path $BootDir "stage2.mtm"

    # 显式逐条删除（-LiteralPath）：逗号列表直接作位置参数在部分宿主包装层下
    # 会丢参并报 "Remove-Item: missing path operand"（BUG-005）。
    foreach ($p in @($Stage1Exe, $Stage1Asm, $Stage1Obj, $Stage2Exe, $Stage2Asm, $Stage1Input, $Stage2Input)) {
        if (Test-Path -LiteralPath $p) {
            Remove-Item -LiteralPath $p -Force
        }
    }

    # ------------------------------------------------------------
    # stage1: matumc.exe compiles matumc.mtm -> stage1.exe
    # ------------------------------------------------------------
    Write-Host ""
    Write-Host "[stage1] matumc.exe compiles matumc.mtm -> stage1.exe (toolchain=$Toolchain)" -ForegroundColor Yellow
    $env:MATUM_TOOLCHAIN = $Toolchain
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
    # stage2: assemble + link -> stage2.exe
    # ------------------------------------------------------------
    $env:TMP = $BootDir
    $env:TEMP = $BootDir

    if ($Toolchain -eq "tatum") {
        $TatumExe = $env:MATUM_TATUM
        if (-not $TatumExe) {
            $cmd = Get-Command tatum.exe -ErrorAction SilentlyContinue
            if ($cmd) { $TatumExe = $cmd.Source }
        }
        if (-not $TatumExe) {
            $parentDir = Split-Path -Parent $Root
            foreach ($cand in @(
                (Join-Path $parentDir "tatum\build\release\bin\tatum.exe"),
                (Join-Path $parentDir "tatum\build\bin\tatum.exe"),
                (Join-Path $parentDir "tatum\build-release\bin\tatum.exe"),
                (Join-Path $parentDir "tatum\build-release\bin\Release\tatum.exe"),
                (Join-Path $parentDir "tatum\build\bin\Release\tatum.exe"),
                (Join-Path $parentDir "tatum\build\debug\bin\tatum.exe")
            )) {
                if (Test-Path -LiteralPath $cand) { $TatumExe = $cand; break }
            }
        }
        $TatumLinkExe = $env:MATUM_TATUM_LINK
        if (-not $TatumLinkExe -and $TatumExe) {
            $sib = Join-Path (Split-Path -Parent $TatumExe) "tatum-link.exe"
            if (Test-Path -LiteralPath $sib) { $TatumLinkExe = $sib }
        }
        if (-not $TatumLinkExe) {
            $cmd = Get-Command tatum-link.exe -ErrorAction SilentlyContinue
            if ($cmd) { $TatumLinkExe = $cmd.Source }
        }
        if (-not $TatumExe -or -not (Test-Path -LiteralPath $TatumExe)) { Fail "tatum.exe not found (set MATUM_TATUM or add to PATH)" }
        if (-not $TatumLinkExe -or -not (Test-Path -LiteralPath $TatumLinkExe)) { Fail "tatum-link.exe not found (set MATUM_TATUM_LINK or add to PATH)" }
        if (-not $env:LIB) {
            Ensure-VsDevShell
        }

        Write-Host ""
        Write-Host "[stage2] tatum assembles stage1.asm" -ForegroundColor Yellow
        Push-Location $BootDir
        & $TatumExe --syntax=masm -f win64 -o "stage1.obj" "stage1.asm"
        $AsmRc = $LASTEXITCODE
        Pop-Location
        if ($AsmRc -ne 0 -or -not (Test-Path $Stage1Obj)) {
            Fail "tatum failed (exit $AsmRc)"
        }

        $libArgs = @()
        if ($env:LIB) {
            foreach ($d in ($env:LIB -split ';')) {
                if ($d) { $libArgs += "-L"; $libArgs += $d }
            }
        }
        Write-Host "[stage2] tatum-link -> stage2.exe" -ForegroundColor Yellow
        Push-Location $BootDir
        & $TatumLinkExe --image-base 0x400000 -e matum_start --subsystem console -o "stage2.exe" "stage1.obj" @libArgs -l kernel32
        $LinkRc = $LASTEXITCODE
        Pop-Location
        if ($LinkRc -ne 0 -or -not (Test-Path $Stage2Exe)) {
            Fail "tatum-link failed (exit $LinkRc)"
        }
    } else {
        $Ml64 = Get-Command ml64.exe -ErrorAction SilentlyContinue
        $Link = Get-Command link.exe -ErrorAction SilentlyContinue
        if (-not $Ml64) { Fail "ml64.exe not found in PATH (build.ps1 should initialize MSVC)" }
        if (-not $Link) { Fail "link.exe not found in PATH (build.ps1 should initialize MSVC)" }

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
    $env:MATUM_TOOLCHAIN = $OldToolchain
    Pop-Location
}

exit 0
