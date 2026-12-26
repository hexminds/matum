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

# ============================================================
# 补齐 Windows SDK（BUG-002）
# ============================================================
# vcvars64.bat 依赖 reg.exe 从注册表定位 Windows SDK。当 reg.exe 不可用
# （被安全策略禁止、或在受限容器里）时，它只会导入 MSVC 部分，导致
#   INCLUDE 缺 ucrt/um/shared  -> CMake 报 "No CMAKE_C_COMPILER could be found"
#   PATH    缺 bin\<ver>\x64   -> 找不到 rc.exe，资源编译失败
# 这里改为直接扫描文件系统，不依赖注册表，也不依赖 reg.exe。

function Get-SdkVersionDirs([string]$Root) {
    $inc = Join-Path $Root "Include"
    if (-not (Test-Path -LiteralPath $inc)) { return @() }
    Get-ChildItem -LiteralPath $inc -Directory -ErrorAction SilentlyContinue |
        Where-Object {
            $_.Name -match '^10\.' -and
            (Test-Path -LiteralPath (Join-Path $_.FullName 'ucrt')) -and
            (Test-Path -LiteralPath (Join-Path $_.FullName 'um')) -and
            (Test-Path -LiteralPath (Join-Path $_.FullName 'shared'))
        } |
        Sort-Object -Property { try { [version]$_.Name } catch { [version]'0.0' } } -Descending
}

function Add-EnvPathList([string]$Name, [string[]]$Paths) {
    $cur = [Environment]::GetEnvironmentVariable($Name, 'Process')
    $parts = @()
    if ($cur) { $parts = @($cur -split ';' | Where-Object { $_ }) }
    foreach ($p in $Paths) {
        if ($p -and (Test-Path -LiteralPath $p) -and ($parts -notcontains $p)) { $parts += $p }
    }
    Set-Item -Force "env:$Name" -Value ($parts -join ';')
}

$sdkRoot = $null
$sdkVer = $null
foreach ($candidate in @("${env:ProgramFiles(x86)}\Windows Kits\10", "${env:ProgramFiles}\Windows Kits\10")) {
    if (-not $candidate) { continue }
    $dirs = @(Get-SdkVersionDirs $candidate)
    if ($dirs.Count -gt 0) {
        $sdkRoot = $candidate
        $sdkVer = $dirs[0].Name
        break
    }
}

if ($sdkRoot) {
    $sdkInc = Join-Path $sdkRoot "Include\$sdkVer"
    $sdkLib = Join-Path $sdkRoot "Lib\$sdkVer"
    $sdkBin = Join-Path $sdkRoot "bin\$sdkVer\x64"

    Add-EnvPathList 'INCLUDE' @(
        (Join-Path $sdkInc 'ucrt'),
        (Join-Path $sdkInc 'shared'),
        (Join-Path $sdkInc 'um'),
        (Join-Path $sdkInc 'winrt')
    )
    Add-EnvPathList 'LIB' @(
        (Join-Path $sdkLib 'ucrt\x64'),
        (Join-Path $sdkLib 'um\x64')
    )
    Add-EnvPathList 'PATH' @($sdkBin)

    Write-Host ""
    Write-Host "Windows SDK: $sdkVer  ($sdkRoot)" -ForegroundColor Cyan
} else {
    Write-Host ""
    Write-Host "WARNING: Windows SDK 10 not found under:" -ForegroundColor Yellow
    Write-Host "  ${env:ProgramFiles(x86)}\Windows Kits\10" -ForegroundColor Yellow
    Write-Host "  ${env:ProgramFiles}\Windows Kits\10" -ForegroundColor Yellow
    Write-Host "  INCLUDE/LIB 可能缺少 ucrt/um，CMake 配置会失败；请安装 'Windows 10/11 SDK' 组件。" -ForegroundColor Yellow
}

# ============================================================
# 校验：缺件就明确报错，不要静默继续（BUG-002 的教训）
# ============================================================
$missing = @()
if ($sdkRoot) {
    if (-not (Test-Path -LiteralPath (Join-Path $sdkRoot "Include\$sdkVer\ucrt\stdio.h"))) { $missing += "ucrt\stdio.h" }
    if (-not (Test-Path -LiteralPath (Join-Path $sdkRoot "Lib\$sdkVer\um\x64\kernel32.lib"))) { $missing += "um\x64\kernel32.lib" }
} else {
    $missing += "Windows SDK 10"
}

$rcCmd = Get-Command rc.exe -ErrorAction SilentlyContinue
$clCmd = Get-Command cl.exe -ErrorAction SilentlyContinue
if (-not $rcCmd) { $missing += "rc.exe（资源编译器，在 SDK 的 bin\<ver>\x64 下）" }
if (-not $clCmd) { $missing += "cl.exe" }

if ($missing.Count -gt 0) {
    Write-Host ""
    Write-Host "ERROR: 环境不完整，构建会失败。缺少：" -ForegroundColor Red
    foreach ($m in $missing) { Write-Host "  - $m" -ForegroundColor Red }
    Write-Host "请安装 Visual Studio 的 '使用 C++ 的桌面开发' 工作负载与 Windows SDK 后重开终端。" -ForegroundColor Yellow
    # 注意：本脚本常以 `. .\setup_env.ps1` 方式被 dot-source，这里用 return 而不是 exit，
    # 避免把调用方会话一起关掉。
    return
}

# Verify key tools are visible
Write-Host ""
Write-Host "Verifying tools..." -ForegroundColor Cyan

# 自动探测兄弟仓或 PATH 中的 tatum / tatum-link，避免测试套件因未手动配 PATH 而跳过或报错
function Find-TatumDir([string]$RepoRoot) {
    $parent = Split-Path -Parent $RepoRoot
    $cands = @(
        (Join-Path $parent "tatum\build\release\bin"),
        (Join-Path $parent "tatum\build\debug\bin"),
        (Join-Path $parent "tatum\build\bin"),
        (Join-Path $parent "tatum\build-release\bin\Release"),
        (Join-Path $parent "tatum\build\bin\Release")
    )
    foreach ($d in $cands) {
        if (Test-Path -LiteralPath (Join-Path $d "tatum.exe")) {
            return $d
        }
    }
    return $null
}

$tatumCmd = Get-Command tatum.exe -ErrorAction SilentlyContinue
if (-not $tatumCmd) {
    $tatumDir = Find-TatumDir $PSScriptRoot
    if ($tatumDir) {
        Add-EnvPathList 'PATH' @($tatumDir)
        $tatumCmd = Get-Command tatum.exe -ErrorAction SilentlyContinue
    }
}
if ($tatumCmd) {
    if (-not $env:MATUM_TATUM) { $env:MATUM_TATUM = $tatumCmd.Source }
    $tlink = Join-Path (Split-Path -Parent $tatumCmd.Source) "tatum-link.exe"
    if (-not $env:MATUM_TATUM_LINK -and (Test-Path -LiteralPath $tlink)) {
        $env:MATUM_TATUM_LINK = $tlink
    }
    Write-Host "  tatum  : $($tatumCmd.Source)" -ForegroundColor Green
} else {
    Write-Host "  tatum  : NOT FOUND (set MATUM_TATUM or build ..\tatum)" -ForegroundColor Yellow
}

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

if ($rcCmd) {
    Write-Host "  rc     : $($rcCmd.Source)" -ForegroundColor Green
} else {
    Write-Host "  rc     : NOT FOUND" -ForegroundColor Red
}
Write-Host "  sdk    : $sdkVer" -ForegroundColor Green

# Make the repository's system library modules (e.g. import "jsonc";)
# resolvable from any working directory (deduplicated).
$libDir = Join-Path $PSScriptRoot "src\lib"
if (Test-Path $libDir) {
    Add-EnvPathList 'MATUM_LIB_PATH' @($libDir)
    Write-Host "  libpath: $libDir (MATUM_LIB_PATH)" -ForegroundColor Green
}

Write-Host ""
Write-Host "Environment ready. You can now run: .\build.ps1" -ForegroundColor Green
