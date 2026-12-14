# build.ps1 - Build matumc using CMake
# Usage:
#   .\build.ps1                # Debug build, run tests
#   .\build.ps1 -Release       # Release build, run tests
#   .\build.ps1 -Clean         # Clean only, no build
#   .\build.ps1 -SkipTest      # Debug build, skip tests
#   .\build.ps1 -Test basics   # Build, then run basics category only

param(
    [switch]$Clean,
    [switch]$Release,
    [switch]$Verbose,
    [switch]$SkipTest,
    [string]$Test
)

$ErrorActionPreference = "Stop"
# [Console]::OutputEncoding = [System.Text.Encoding]::UTF8

#Write-Output "开始构建"
$Root = $PSScriptRoot
$BuildDir = Join-Path $Root "build"
$Config = if ($Release) { "Release" } else { "Debug" }

# ---- Ensure VS build tools (ml64, link) are available ----
# 注意：这个检查只在真正要构建时才需要；-Clean 不依赖工具链，
# 否则在没有 VS 的机器上连清理都做不了（BUG-001 修复时一并理顺）。
function Ensure-BuildTools {
    $setupEnv = Join-Path $Root "setup_env.ps1"
    $ml64 = Get-Command ml64.exe -ErrorAction SilentlyContinue
    if ($ml64) { return }

    if (Test-Path -LiteralPath $setupEnv) {
        Write-Host "VS tools not found; running setup_env.ps1 ..." -ForegroundColor Yellow
        & $setupEnv
        $ml64 = Get-Command ml64.exe -ErrorAction SilentlyContinue
        if (-not $ml64) {
            Write-Error "ml64.exe still not found after running setup_env.ps1."
            exit 1
        }
    } else {
        Write-Host "ml64.exe not found and setup_env.ps1 is missing." -ForegroundColor Red
        Write-Host "Run 'setup_env.ps1' manually first, or install Visual Studio 2022+."
        exit 1
    }
}

# ---- Ensure CMake is available (NOT the cargo/cmake wrapper) ---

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

# ============================================================
# Clean（不依赖工具链，先于一切检查执行）
# ============================================================
if ($Clean) {
    Write-Host "Cleaning (whitelist)..." -ForegroundColor Yellow

    # 只删除由本仓库工具生成、可再生的路径（BUG-001）。
    # 严禁按扩展名通配或按 ".xxx" 目录名匹配：那会删掉 .ai/（审计记录）、
    # .githooks/（提交门禁）以及用户自己的文件。
    $CleanTargets = @(
        "build",
        "tests\test_reports",
        "tests\_test_tmp",
        "documents\site"
    )

    $removed = 0
    $failed = @()
    foreach ($rel in $CleanTargets) {
        $target = Join-Path $Root $rel
        if (-not (Test-Path -LiteralPath $target)) { continue }
        Write-Host "  remove: $rel" -ForegroundColor DarkGray
        # 逐项容错：某项被宿主策略拦下时，不应让其余项也不清（BUG-008）。
        try {
            Remove-Item -LiteralPath $target -Recurse -Force -ErrorAction Stop
            $removed++
        } catch {
            $failed += $rel
            Write-Host "  FAILED: $rel" -ForegroundColor Yellow
            Write-Host "          $($_.Exception.Message)" -ForegroundColor DarkYellow
        }
    }

    if ($removed -eq 0 -and $failed.Count -eq 0) {
        Write-Host "  nothing to remove." -ForegroundColor DarkGray
    }

    # 根目录零散残留不自动清理：它们没有固定路径，删错了无法区分。
    # 需要时请手工处理（列表见 .gitignore）。
    if ($failed.Count -gt 0) {
        Write-Host ""
        Write-Host "Clean INCOMPLETE: $($failed -join ', ')" -ForegroundColor Red
        Write-Host "  多为宿主的批量删除护栏所致（如 tests/_test_tmp 条目数超阈值）。" -ForegroundColor Yellow
        Write-Host "  这些路径都在白名单内、可再生；可手工删除后重试。" -ForegroundColor Yellow
        exit 1
    }

    Write-Host "Clean done. Kept: .git/ .ai/ .githooks/ documents/*.md src/ tests/" -ForegroundColor Green
    exit 0
}

# ============================================================
# 工具链检查与 CMake 定位（仅构建路径需要）
# ============================================================
Ensure-BuildTools
$CMake = Find-CMake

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
        # 优先用 Ninja（BUG-006）：默认的 "Visual Studio ..." 生成器会调用 MSBuild，
        # 而 MSBuild 在环境变量里同时存在 HTTP_PROXY 与 http_proxy 这类
        # "仅大小写不同"的重复键时会抛 MSB6001（Dictionary 拒绝重复键），
        # 表现为 "The C compiler identification is unknown"。Ninja 直接调用 cl，不经过 .NET。
        $ninja = Get-Command ninja -ErrorAction SilentlyContinue
        if ($ninja) {
            Write-Host "Generator: Ninja ($($ninja.Source))" -ForegroundColor Gray
            $Generator = @("-G", "Ninja")
        } else {
            Write-Host "Generator: default VS generator (ninja not found; MSBuild may fail on duplicate-case env vars)" -ForegroundColor Yellow
        }
    } else {
        $mingw = Get-Command gcc -ErrorAction SilentlyContinue
        if ($mingw) {
            Write-Host "Using MinGW toolchain" -ForegroundColor Gray
            $Generator = @("-G", "MinGW Makefiles")
        }
    }
}

# 检测 CMakeCache.txt 是否钉死了已搬迁的源码路径（BUG-003）或已升级失效的编译器路径（BUG-015）。
$cacheFile = Join-Path $BuildDir "CMakeCache.txt"
if (Test-Path -LiteralPath $cacheFile) {
    $staleReason = $null
    $cacheLines = Get-Content -LiteralPath $cacheFile -ErrorAction SilentlyContinue
    foreach ($line in $cacheLines) {
        if ($line -match '^CMAKE_HOME_DIRECTORY:INTERNAL=(.+)$') {
            $cachedRoot = $Matches[1].Trim().Replace('\', '/').TrimEnd('/')
            $curRoot = $Root.Replace('\', '/').TrimEnd('/')
            if ($cachedRoot -and ($cachedRoot -ine $curRoot)) {
                $staleReason = "source dir moved ($cachedRoot -> $curRoot)"
                break
            }
        } elseif ($line -match '^CMAKE_C_COMPILER:FILEPATH=(.+)$') {
            $cachedCompiler = $Matches[1].Trim()
            if ($cachedCompiler -and -not (Test-Path -LiteralPath $cachedCompiler)) {
                $staleReason = "cached compiler missing ($cachedCompiler)"
                break
            }
        }
    }
    if ($staleReason) {
        Write-Host "[warn] stale CMakeCache.txt: $staleReason; resetting CMake cache..." -ForegroundColor Yellow
        $cacheFilesDir = Join-Path $BuildDir "CMakeFiles"
        Remove-Item -LiteralPath $cacheFile -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $cacheFilesDir) {
            Remove-Item -LiteralPath $cacheFilesDir -Recurse -Force -ErrorAction SilentlyContinue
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

# ============================================================
# Run tests
# ============================================================
if (-not $SkipTest) {
    $TestScript = Join-Path $Root "test.ps1"
    if (Test-Path $TestScript) {
        Write-Host ""
        Write-Host "Running tests..." -ForegroundColor Cyan
        if ($Test) {
            & $TestScript -Category $Test
        } else {
            & $TestScript
        }

        # 测试的退出码必须冒泡出去。漏掉这一段时，test.ps1 打印
        # "FAILURE: 1 test(s) failed." 并 exit 1，而本脚本继续走到末尾的
        # exit 0，verify.ps1 只看本脚本的退出码 → 报 VERIFY OK（假绿）。
        # 2026-11-15 实测过，见 .ai/task-cards/TC-0008-verify-exit-code.md。
        if ($LASTEXITCODE -ne 0) {
            Write-Host ""
            Write-Host "TEST FAILED (test.ps1 exit $LASTEXITCODE)" -ForegroundColor Red
            exit $LASTEXITCODE
        }
    }
}

exit 0
