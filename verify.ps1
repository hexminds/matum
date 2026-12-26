# verify.ps1 - Matum 统一验证入口（docs/process/ai-workflow.md §7）
#
# 用法：
#   .\verify.ps1               # 文档门禁 + 版本锁 + 构建 + 全量测试
#   .\verify.ps1 -DocsOnly     # 仅文档改动：门禁 + 版本锁（检测到代码改动则中止）
#   .\verify.ps1 -NoTests      # 文档门禁 + 构建（不跑测试）
#   .\verify.ps1 -Staged       # 由 pre-commit 调用：只看暂存区改动
#   .\verify.ps1 -Bootstrap    # 额外执行 L2 自举固定点 + l2_stage3 全量 x64 复验
#
# 任一步失败即退出非零。禁止用 --no-verify 绕过。

param(
    [switch]$DocsOnly,
    [switch]$NoTests,
    [switch]$Staged,
    [switch]$Bootstrap,
    [switch]$Fast,
    [switch]$Report,
    [int]$Jobs = 0
)

$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot

function Write-Step([string]$Text) {
    Write-Host ""
    Write-Host "=== $Text ===" -ForegroundColor Cyan
}

function Find-Python {
    # 跳过 Windows Store 的 python3.exe 空壳别名，返回 @{ Exe; Prefix } 避免单元素数组解包
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        foreach ($candidate in @("python", "python3")) {
            $cmd = Get-Command $candidate -ErrorAction SilentlyContinue
            if ($cmd) {
                $null = & $cmd.Source -c "import sys" 2>$null
                if ($LASTEXITCODE -eq 0) { return @{ Exe = $cmd.Source; Prefix = @() } }
            }
        }
        $py = Get-Command py -ErrorAction SilentlyContinue
        if ($py) {
            $null = & $py.Source -3 -c "import sys" 2>$null
            if ($LASTEXITCODE -eq 0) { return @{ Exe = $py.Source; Prefix = @("-3") } }
        }
        return $null
    } finally {
        $ErrorActionPreference = $prevEap
    }
}

$PythonCmd = Find-Python
if (-not $PythonCmd) {
    Write-Host "未找到 Python。文档门禁需要 Python 3.8+（见 docs/04-tech-selection.md §3）。" -ForegroundColor Red
    exit 1
}

function Invoke-Python([string[]]$PyArgs) {
    $exe = $PythonCmd.Exe
    $prefix = @($PythonCmd.Prefix)
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        & $exe @prefix @PyArgs
    } finally {
        $ErrorActionPreference = $prevEap
    }
}

# ---- 改动范围判定 ----
# PS 5.1 下 $ErrorActionPreference="Stop" 会把 git 的 CRLF warning（stderr）当成
# terminating error 中止脚本，因此原生 git 调用显式切回 Continue。
Push-Location $Root
$prevEap = $ErrorActionPreference
$ErrorActionPreference = "Continue"
try {
    if ($Staged) {
        $changed = @(git diff --cached --name-only 2>$null)
    } else {
        $changed = @(git diff --name-only HEAD 2>$null) + @(git ls-files --others --exclude-standard 2>$null)
    }
} finally {
    $ErrorActionPreference = $prevEap
    Pop-Location
}
$changed = @($changed | Where-Object { $_ -and $_.Trim() } | ForEach-Object { $_.Trim() } | Sort-Object -Unique)

$codePattern = '\.(c|h|mtm|ps1|py|js|mjs|json|yml|yaml|cmake)$|^CMakeLists\.txt$'
$codeChanged = @($changed | Where-Object { $_ -match $codePattern })

if ($changed.Count -gt 0) {
    Write-Host "改动文件 $($changed.Count) 个；其中代码/配置/脚本 $($codeChanged.Count) 个。" -ForegroundColor Gray
} else {
    Write-Host "未检测到改动（按全量验证处理）。" -ForegroundColor Gray
}

if ($DocsOnly -and $codeChanged.Count -gt 0) {
    Write-Host "-DocsOnly 与代码改动冲突，拒绝跳过构建与测试：" -ForegroundColor Red
    $codeChanged | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
    exit 1
}

$failed = @()

# ---- 1. 文档一致性 ----
Write-Step "文档一致性 check_docs"
Invoke-Python @("tools/check_docs.py")
if ($LASTEXITCODE -ne 0) { $failed += "check_docs" }

# ---- 2. 文档版本锁 ----
Write-Step "文档版本锁 doc_version"
Invoke-Python @("tools/doc_version.py", "--check")
if ($LASTEXITCODE -ne 0) { $failed += "doc_version" }

# ---- 3. 文档站点产物（如已生成） ----
if (Test-Path "docs/site") {
    Write-Step "文档站点一致性"
    Invoke-Python @("tools/gen_docs_site.py", "--check")
    if ($LASTEXITCODE -ne 0) { $failed += "docs_site" }
}

if ($DocsOnly) {
    Write-Host ""
    if ($failed.Count -eq 0) {
        Write-Host "[SKIP] 纯文档改动：已跳过构建与测试（-DocsOnly）。" -ForegroundColor Yellow
        Write-Host "VERIFY OK（docs-only）" -ForegroundColor Green
        exit 0
    }
    Write-Host "VERIFY FAILED：$($failed -join ', ')" -ForegroundColor Red
    exit 1
}

if ($failed.Count -gt 0) {
    Write-Host ""
    Write-Host "文档门禁已失败，停止后续构建与测试。请先修复：$($failed -join ', ')" -ForegroundColor Red
    exit 1
}

# ---- 4. 构建（+ 测试） ----
if ($NoTests) {
    Write-Step "构建（跳过测试）"
    & "$Root\build.ps1" -SkipTest
    if ($LASTEXITCODE -ne 0) { $failed += "build" }
} else {
    $stepLabel = if ($Fast) { "构建 + 快速测试（-Fast）" } else { "构建 + 全量测试" }
    Write-Step $stepLabel
    & "$Root\build.ps1" -SkipTest
    if ($LASTEXITCODE -ne 0) {
        $failed += "build"
    } else {
        $testArgs = @{}
        if (-not $Report) { $testArgs.NoReport = $true }
        if ($Fast) { $testArgs.Fast = $true }
        if ($Jobs -gt 0) { $testArgs.Jobs = $Jobs }
        & "$Root\test.ps1" @testArgs
        if ($LASTEXITCODE -ne 0) { $failed += "test" }
    }
}

if ($Bootstrap -and $failed.Count -eq 0 -and -not $NoTests) {
    Write-Step "L2 自举固定点"
    & "$Root\bootstrap.ps1" -NoClean -Toolchain tatum -Mode l2
    if ($LASTEXITCODE -ne 0) { $failed += "bootstrap-l2" }

    if ($failed.Count -eq 0) {
        Write-Step "L2 自举编译器全量 x64 复验"
        & "$Root\test.ps1" -Compiler "$Root\bootstrap\l2_stage3.exe" -SkipRom8086 -NoReport
        if ($LASTEXITCODE -ne 0) { $failed += "test-l2" }
    }
}

Write-Host ""
if ($failed.Count -gt 0) {
    Write-Host "VERIFY FAILED：$($failed -join ', ')" -ForegroundColor Red
    exit 1
}
Write-Host "VERIFY OK" -ForegroundColor Green
exit 0
