# build.ps1 - 使用 Visual Studio 2026 MSVC 编译 matumc
# 用法: .\build.ps1
param(
    [switch]$Clean,          # 清理后再编译
    [switch]$Release,        # Release 模式 (默认 Debug)
    [string]$OutName = "matumc.exe"
)

$ErrorActionPreference = "Stop"

# 设置终端编码为 UTF-8
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
chcp 65001 > $null

# ============================================================
# 路径配置
# ============================================================
$VsRoot = "C:\Program Files\Microsoft Visual Studio\18\Enterprise"
$MsvcVer = "14.51.36231"
$SdkVer  = "10.0.26100.0"

$Msvc    = "$VsRoot\VC\Tools\MSVC\$MsvcVer"
$Sdk     = "${env:ProgramFiles(x86)}\Windows Kits\10"

$ClExe   = "$Msvc\bin\Hostx64\x64\cl.exe"

# 验证 cl.exe 存在
if (-not (Test-Path $ClExe)) {
    Write-Error "cl.exe 未找到: $ClExe"
    exit 1
}

# ============================================================
# 设置环境变量
# ============================================================
$env:INCLUDE = @(
    "$Msvc\include",
    "$Sdk\Include\$SdkVer\ucrt",
    "$Sdk\Include\$SdkVer\um",
    "$Sdk\Include\$SdkVer\shared"
) -join ";"

$env:LIB = @(
    "$Msvc\lib\x64",
    "$Sdk\Lib\$SdkVer\ucrt\x64",
    "$Sdk\Lib\$SdkVer\um\x64"
) -join ";"

$env:PATH = "$Msvc\bin\Hostx64\x64;$env:PATH"

# ============================================================
# 源文件列表
# ============================================================
$SrcDir = Join-Path $PSScriptRoot "src"
$BuildTemp = Join-Path $PSScriptRoot ".build_tmp"
$SrcFiles = @(
    "main.c",
    "tokens.c",
    "lexer.c",
    "ast.c",
    "parser.c",
    "codegen.c",
    "utils.c",
    "win_masm.c"
) | ForEach-Object { Join-Path $SrcDir $_ }

# ============================================================
# 编译选项
# ============================================================
$CommonFlags = @(
    "/nologo",
    "/W4",
    "/utf-8",
    "/std:c11",
    "/D_CRT_SECURE_NO_WARNINGS",
    "/Fe:$OutName"
)

if ($Release) {
    $Flags = $CommonFlags + @("/O2", "/DNDEBUG")
} else {
    $Flags = $CommonFlags + @("/Zi")
}

$LinkFlags = @("/link", "/subsystem:console")

# ============================================================
# 清理
# ============================================================
if ($Clean) {
    Write-Host "Cleaning..." -ForegroundColor Yellow
    Remove-Item $OutName -ErrorAction SilentlyContinue
    Remove-Item "$SrcDir\*.obj" -ErrorAction SilentlyContinue
    Remove-Item "$SrcDir\*.pdb" -ErrorAction SilentlyContinue
    Remove-Item "$SrcDir\*.ilk" -ErrorAction SilentlyContinue
    Remove-Item $BuildTemp -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $PSScriptRoot ".bootstrap") -Recurse -Force -ErrorAction SilentlyContinue
}

# ============================================================
# 编译
# ============================================================
# 用项目内目录作为 cl.exe 的临时目录，避免全局 TEMP 不可写导致 cl 失败
$PreviousTmp = $env:TMP
$PreviousTemp = $env:TEMP
$PreviousVslang = $env:VSLANG
New-Item -ItemType Directory -Force -Path $BuildTemp | Out-Null
$env:TMP = $BuildTemp
$env:TEMP = $BuildTemp
$env:VSLANG = "1033"
$BuildType = if ($Release) { "Release" } else { "Debug" }
Write-Host "============================================" -ForegroundColor Cyan
Write-Host " matumc build ($BuildType) - MSVC $MsvcVer" -ForegroundColor Cyan
Write-Host "============================================" -ForegroundColor Cyan
Write-Host ""

Write-Host "Compiler: $ClExe" -ForegroundColor Gray

$ClArgs = $Flags + $SrcFiles + $LinkFlags
Write-Host "cl $($ClArgs -join ' ')" -ForegroundColor Gray
Write-Host ""

# 直接调用 cl.exe，用 $LASTEXITCODE 取退出码
# （Start-Process -PassThru 在某些环境下拿不到 ExitCode，会误报失败）
& $ClExe @ClArgs
$ExitCode = $LASTEXITCODE

if ($ExitCode -ne 0) {
    $env:TMP = $PreviousTmp
    $env:TEMP = $PreviousTemp
    $env:VSLANG = $PreviousVslang
    Remove-Item $BuildTemp -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host ""
    Write-Error "Build failed (exit code $ExitCode)"
    exit $ExitCode
}

$env:TMP = $PreviousTmp
$env:TEMP = $PreviousTemp
$env:VSLANG = $PreviousVslang
Remove-Item $BuildTemp -Recurse -Force -ErrorAction SilentlyContinue
Write-Host ""
Write-Host "编译成功: $(Join-Path $PSScriptRoot $OutName)" -ForegroundColor Green
exit 0
