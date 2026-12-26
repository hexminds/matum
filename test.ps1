# test.ps1 — Matum test suite orchestrator
# Recursively discovers and runs all test.ps1 under tests/
# Usage:
#   .\test.ps1                      # run all tests
#   .\test.ps1 -Category basics     # run tests/basics/test.ps1 only
#   .\test.ps1 -NoReport            # skip HTML report generation
#   .\test.ps1 -Compiler path.exe   # test with a specific compiler binary (e.g. L2 bootstrap)
#   .\test.ps1 -SkipRom8086         # skip 8086-rom suite (for x64-only compiler checks)
param(
    [string]$Category = "",
    [switch]$NoReport,
    [string]$Compiler = "",
    [switch]$SkipRom8086,
    [switch]$Fast,
    [int]$Jobs = 0
)

$ErrorActionPreference = "Continue"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$RootDir = $PSScriptRoot
$TestsDir = Join-Path $RootDir "tests"

# 全量多套件测试默认委托 tools/test.py 并发执行（每个套件独立进程隔离）；
# 指定单个 -Category 或显式 -Jobs 1 时走本进程直跑。
$PyRunner = Join-Path (Join-Path $RootDir "tools") "test.py"
if (-not $Category -and $Jobs -ne 1 -and (Test-Path -LiteralPath $PyRunner)) {
    $pyExe = $null
    $pyPrefix = @()
    foreach ($cand in @("python", "python3")) {
        $c = Get-Command $cand -ErrorAction SilentlyContinue
        if ($c) {
            $null = & $c.Source -c "import sys" 2>$null
            if ($LASTEXITCODE -eq 0) { $pyExe = $c.Source; break }
        }
    }
    if (-not $pyExe) {
        $c = Get-Command py -ErrorAction SilentlyContinue
        if ($c) {
            $null = & $c.Source -3 -c "import sys" 2>$null
            if ($LASTEXITCODE -eq 0) { $pyExe = $c.Source; $pyPrefix = @("-3") }
        }
    }
    if ($pyExe) {
        $pyArgs = @($PyRunner)
        if ($Compiler) { $pyArgs += @("--compiler", $Compiler) }
        if ($Fast) { $pyArgs += "--fast" }
        if ($SkipRom8086) { $pyArgs += "--skip-rom8086" }
        if (-not $NoReport) { $pyArgs += "--report" }
        if ($Jobs -gt 1) { $pyArgs += @("-j", "$Jobs") }
        & $pyExe @pyPrefix @pyArgs
        exit $LASTEXITCODE
    }
}

# 透传 -NoReport 给 test_runner.ps1，跳过每条用例用于 HTML 报告的二次 IR/AST/SSA dump
$prevNoReportEnv = $env:MATUM_TEST_NO_REPORT
if ($NoReport) { $env:MATUM_TEST_NO_REPORT = "1" } else { $env:MATUM_TEST_NO_REPORT = "" }

# Display banner
$BannerFile = Join-Path $TestsDir "scripts\banner.txt"
if (Test-Path $BannerFile) {
    Write-Host ([System.IO.File]::ReadAllText($BannerFile, [System.Text.Encoding]::UTF8)) -ForegroundColor Magenta
    Write-Host ""
}

# Auto-detect compiler (or use explicit -Compiler)
if ($Compiler) {
    if ([System.IO.Path]::IsPathRooted($Compiler)) {
        $Matumc = $Compiler
    } else {
        $Matumc = Join-Path $RootDir $Compiler
    }
    if (-not (Test-Path $Matumc)) {
        Write-Host "Specified compiler not found: $Matumc" -ForegroundColor Red
        exit 1
    }
} else {
    # 兼容传统 build/matumc.exe 与 tools/build.py 产出的 build/debug|release/matumc.exe；
    # 若同时存在多个构建产物，优先选用最近修改的那一份，避免静默测到旧编译器。
    $candRel = @(
        "build\matumc.exe",
        "build\debug\matumc.exe",
        "build\release\matumc.exe",
        "build\Debug\matumc.exe",
        "build\Release\matumc.exe",
        "matumc.exe"
    )
    $existing = @()
    foreach ($rel in $candRel) {
        $p = Join-Path $RootDir $rel
        if (Test-Path -LiteralPath $p) { $existing += (Get-Item -LiteralPath $p) }
    }
    if ($existing.Count -eq 0) {
        Write-Host "matumc.exe not found. Build first: .\build.ps1 or python tools/build.py" -ForegroundColor Red
        exit 1
    }
    $Matumc = ($existing | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1).FullName
}

Write-Host "Compiler: $Matumc" -ForegroundColor Gray
Write-Host ""

# bootstrap/stage1.exe 是 .\bootstrap.ps1 的再生产物（bootstrap/ 整个目录被
# .gitignore 忽略）。它不存在时 tests/bootstrap 的 stage1 段（10 个用例）会被
# 条件跳过，全量总数静默少 10 个——这件事极易被当成"新改动弄坏了什么"。
# 数字本身不是回归信号，必须在结果附近说清楚。这里刻意不写死总数：
# 用例数会变，写死就会像 119 那样过期。
$Stage1Exe = Join-Path $RootDir "bootstrap\stage1.exe"
$Stage1Missing = -not (Test-Path $Stage1Exe)
if ($Stage1Missing) {
    Write-Host "[warn] bootstrap\stage1.exe 不存在：bootstrap 套件将少跑 10 个用例（总数比完整基线少 10）。" -ForegroundColor Yellow
    Write-Host "       这不是回归，是条件跳过。要补全基线先跑：.\bootstrap.ps1 -NoClean" -ForegroundColor Yellow
    Write-Host ""
}

$allResults = @()

$FastSkipSuites = @("rom8086", "x64_os", "limits", "compiler_pkg")

if ($Category) {
    # 兼容 PowerShell 5.1：Join-Path 只接受 2 个路径参数
    $target = Join-Path (Join-Path $TestsDir $Category) "test.ps1"
    if (-not (Test-Path $target)) {
        Write-Host "Category '$Category' not found at: $target" -ForegroundColor Red
        exit 1
    }
    $scripts = @(Get-Item $target)
} else {
    if ($Fast) {
        Write-Host "[fast] 快速回归模式：跳过慢套件 ($($FastSkipSuites -join ', '))。收口前请跑完整 .\verify.ps1。" -ForegroundColor Yellow
        Write-Host ""
    }
    # Recursively find all test.ps1 under tests/ (exclude scripts/)
    $scripts = @(Get-ChildItem -Path $TestsDir -Filter "test.ps1" -Recurse |
        Where-Object {
            $leaf = Split-Path -Leaf $_.DirectoryName
            $_.DirectoryName -notlike "*\scripts*" -and
            $_.DirectoryName -notlike "*\test_reports*" -and
            (-not $SkipRom8086 -or $leaf -ne "rom8086") -and
            (-not $Fast -or ($FastSkipSuites -notcontains $leaf))
        } |
        Sort-Object FullName)
}

if ($scripts.Count -eq 0) {
    Write-Host "No test scripts found under $TestsDir" -ForegroundColor Yellow
    exit 0
}

# Run each category test script
foreach ($s in $scripts) {
    $catDir = Split-Path -Parent $s.FullName
    $cat = Split-Path -Leaf $catDir

    # Read meta.json
    $metaFile = Join-Path $catDir "meta.json"
    $meta = $null
    if (Test-Path $metaFile) {
        try { $meta = [System.IO.File]::ReadAllText($metaFile, [System.Text.Encoding]::UTF8) | ConvertFrom-Json } catch { }
    }

    $loc = if ($meta -and $meta.'zh-Hans-CN') { $meta.'zh-Hans-CN' } else { $meta }
    $label = if ($loc -and $loc.name) { "$cat - $($loc.name)" } else { $cat }
    if ($loc -and $loc.description) {
        Write-Host "> $label" -ForegroundColor Cyan
        Write-Host "  $($loc.description)" -ForegroundColor DarkGray
    } else {
        Write-Host "> $label" -ForegroundColor Cyan
    }

    $r = & $s.FullName -Compiler $Matumc -RootDir $RootDir
    if ($r -is [hashtable]) {
        $r.Category = $cat
        if ($meta) { $r.Meta = $meta }
        $allResults += $r
    }
}

# Summary
Write-Host ""
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  MATUM TEST SUITE - RESULTS" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan

$totalPassed = 0
$totalFailed = 0
$allDetails = @()

foreach ($cat in $allResults) {
    $p = $cat.Passed
    $f = $cat.Failed
    $totalPassed += $p
    $totalFailed += $f
    $mark = if ($f -eq 0) { "PASS" } else { "WARN" }
    $color = if ($f -eq 0) { "Green" } else { "Yellow" }
    $locMeta = if ($cat.Meta -and $cat.Meta.'zh-Hans-CN') { $cat.Meta.'zh-Hans-CN' } else { $cat.Meta }
    $catLabel = if ($locMeta -and $locMeta.name) { "$($cat.Category) ($($locMeta.name))" } else { $cat.Category }
    Write-Host "  $mark " -NoNewline -ForegroundColor $color
    Write-Host "${catLabel}: " -NoNewline
    Write-Host "$p/$($p+$f)" -NoNewline -ForegroundColor Green
    if ($f -gt 0) {
        Write-Host " ($f failed)" -NoNewline -ForegroundColor Red
    }
    Write-Host ""

    foreach ($r in $cat.Results) {
        $r.Category = $cat.Category
        $allDetails += $r
    }
}

$grandTotal = $totalPassed + $totalFailed
Write-Host ""
Write-Host "  Total: $grandTotal  |  " -NoNewline
Write-Host "Passed: $totalPassed" -ForegroundColor Green -NoNewline
Write-Host "  |  " -NoNewline
if ($totalFailed -gt 0) {
    Write-Host "Failed: $totalFailed" -ForegroundColor Red
} else {
    Write-Host "Failed: $totalFailed" -ForegroundColor Gray
}
Write-Host ""

if ($Stage1Missing) {
    # 入口那次告警会被上百行用例输出滚出屏幕，汇总处再提一次。
    Write-Host "  [warn] bootstrap\stage1.exe 不存在，本次未含 stage1 段的 10 个用例（总数比完整基线少 10）。" -ForegroundColor Yellow
    Write-Host "         补全基线：.\bootstrap.ps1 -NoClean 然后重跑。" -ForegroundColor Yellow
    Write-Host ""
}

if (-not $NoReport) {
    $ReportDir = Join-Path $TestsDir "test_reports"
    New-Item -ItemType Directory -Force -Path $ReportDir | Out-Null
    $jsonPath = Join-Path $ReportDir "results.json"
    $htmlPath = Join-Path $ReportDir "report.html"

    $catMetas = @()
    foreach ($cat in $allResults) {
        if ($cat.Meta) {
            $locMeta = if ($cat.Meta.'zh-Hans-CN') { $cat.Meta.'zh-Hans-CN' } else { $cat.Meta }
            $enMeta  = if ($cat.Meta.en) { $cat.Meta.en } else { $null }
            $catMetas += @{
                id             = $cat.Category
                name           = if ($locMeta.name) { $locMeta.name } else { $cat.Category }
                name_en        = if ($enMeta -and $enMeta.name) { $enMeta.name } else { $cat.Category }
                description    = if ($locMeta.description) { $locMeta.description } else { "" }
                description_en = if ($enMeta -and $enMeta.description) { $enMeta.description } else { "" }
                order          = if ($cat.Meta.order) { [int]$cat.Meta.order } else { 99 }
            }
        }
    }

    $jsonObj = @{
        date       = (Get-Date -Format "yyyy-MM-dd HH:mm:ss")
        total      = $grandTotal
        passed     = $totalPassed
        failed     = $totalFailed
        categories = $catMetas
        results    = $allDetails
    }
    $jsonObj | ConvertTo-Json -Depth 5 | Out-File -Encoding UTF8 $jsonPath
    Write-Host "Results JSON: $jsonPath" -ForegroundColor Gray

    node "$TestsDir\scripts\gen_html.js"
    Write-Host "Report HTML: $htmlPath" -ForegroundColor Gray
}

$env:MATUM_TEST_NO_REPORT = $prevNoReportEnv

Write-Host ""
if ($totalFailed -gt 0) {
    Write-Host "FAILURE: $totalFailed test(s) failed." -ForegroundColor Red
    exit 1
}
Write-Host "SUCCESS: All $totalPassed tests passed." -ForegroundColor Green
exit 0
