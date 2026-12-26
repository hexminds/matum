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

# ---- Ensure VS build tools (cl, ml64, link, SDK) via Launch-VsDevShell.ps1 ----
# 与 tools/build.py（及 tatum）保持一致：通过 vswhere.exe + Launch-VsDevShell.ps1
# 原生加载 MSVC 与 Windows SDK，不再依赖 cmd /c vcvars64.bat 或手动扫 Windows Kits。
function Ensure-BuildTools {
    $libDir = Join-Path $Root "src\lib"
    if (Test-Path -LiteralPath $libDir) {
        $parts = @($env:MATUM_LIB_PATH -split ';' | Where-Object { $_ })
        if ($parts -notcontains $libDir) {
            $env:MATUM_LIB_PATH = (@($libDir) + $parts) -join ';'
        }
    }

    if ((Get-Command cl.exe -ErrorAction SilentlyContinue) -and
        (Get-Command link.exe -ErrorAction SilentlyContinue) -and
        $env:LIB) {
        return
    }

    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path -LiteralPath $vswhere)) {
        Write-Host "ERROR: vswhere.exe not found at $vswhere." -ForegroundColor Red
        Write-Host "Install Visual Studio 2022+ with 'Desktop development with C++' workload, or run `python tools/doctor.py`." -ForegroundColor Yellow
        exit 1
    }

    $vsRoot = (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
    if (-not $vsRoot) {
        $vsRoot = (& $vswhere -latest -products * -property installationPath | Select-Object -First 1)
    }
    $devshell = if ($vsRoot) { Join-Path $vsRoot "Common7\Tools\Launch-VsDevShell.ps1" } else { $null }
    if (-not $devshell -or -not (Test-Path -LiteralPath $devshell)) {
        Write-Host "ERROR: Launch-VsDevShell.ps1 not found under Visual Studio installation." -ForegroundColor Red
        exit 1
    }

    Write-Host "Loading MSVC environment via Launch-VsDevShell.ps1 ..." -ForegroundColor Yellow
    & $devshell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null

    if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue) -or -not $env:LIB) {
        Write-Error "MSVC toolchain still unavailable after Launch-VsDevShell.ps1 (run `python tools/doctor.py`)."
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
        "docs\site"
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

    Write-Host "Clean done. Kept: .git/ .ai/ .githooks/ docs/*.md src/ tests/" -ForegroundColor Green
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
