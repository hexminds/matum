# test.ps1 — Matum test suite orchestrator
# Recursively discovers and runs all test.ps1 under tests/
# Usage:
#   .\test.ps1                      # run all tests
#   .\test.ps1 -Category basics     # run tests/basics/test.ps1 only
#   .\test.ps1 -NoReport            # skip HTML report generation
param(
    [string]$Category = "",
    [switch]$NoReport
)

$ErrorActionPreference = "Continue"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$RootDir = $PSScriptRoot
$TestsDir = Join-Path $RootDir "tests"

# Display banner
$BannerFile = Join-Path $TestsDir "scripts\banner.txt"
if (Test-Path $BannerFile) {
    Write-Host ([System.IO.File]::ReadAllText($BannerFile, [System.Text.Encoding]::UTF8)) -ForegroundColor Magenta
    Write-Host ""
}

# Auto-detect compiler
$Matumc = Join-Path $RootDir "build\matumc.exe"
if (-not (Test-Path $Matumc)) {
    $Matumc = Join-Path $RootDir "matumc.exe"
}
if (-not (Test-Path $Matumc)) {
    $Matumc = Join-Path $RootDir "build\Debug\matumc.exe"
}
if (-not (Test-Path $Matumc)) {
    Write-Host "matumc.exe not found. Build first: .\build.ps1" -ForegroundColor Red
    exit 1
}

Write-Host "Compiler: $Matumc" -ForegroundColor Gray
Write-Host ""

$allResults = @()

if ($Category) {
    $target = Join-Path $TestsDir $Category "test.ps1"
    if (-not (Test-Path $target)) {
        Write-Host "Category '$Category' not found at: $target" -ForegroundColor Red
        exit 1
    }
    $scripts = @(Get-Item $target)
} else {
    # Recursively find all test.ps1 under tests/ (exclude scripts/)
    $scripts = @(Get-ChildItem -Path $TestsDir -Filter "test.ps1" -Recurse |
        Where-Object { $_.DirectoryName -notlike "*\scripts*" -and $_.DirectoryName -notlike "*\test_reports*" } |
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

Write-Host ""
if ($totalFailed -gt 0) {
    Write-Host "FAILURE: $totalFailed test(s) failed." -ForegroundColor Red
    exit 1
}
Write-Host "SUCCESS: All $totalPassed tests passed." -ForegroundColor Green
exit 0
