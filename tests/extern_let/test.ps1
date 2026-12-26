param(
    [string]$Compiler = "",
    [string]$RootDir = ""
)

$ErrorActionPreference = "Continue"

if (-not $RootDir) { $RootDir = Split-Path -Parent (Split-Path -Parent $PSScriptRoot) }
if (-not $Compiler) {
    $c = Join-Path $RootDir "build\matumc.exe"
    if (Test-Path $c) { $Compiler = $c }
    else { $Compiler = Join-Path $RootDir "matumc.exe" }
}

# 正例需要 tatum（--syntax=masm -f win64，含 BUG-064 COFF64 长符号名修复）汇编 -S 产出的 MASM
# 与外部数据定义 .asm，再由 MSVC link 链成最小 PE。
if (-not (Get-Command link.exe -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path -LiteralPath $vswhere) {
        $vsRoot = (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
        if ($vsRoot) {
            $devshell = Join-Path $vsRoot "Common7\Tools\Launch-VsDevShell.ps1"
            if (Test-Path -LiteralPath $devshell) {
                & $devshell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
            }
        }
    }
}

$Python = $null
foreach ($name in @("python", "python3", "py")) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { $Python = $cmd.Source; break }
}
if (-not $Python) {
    Write-Host "[skip] extern_let 套件需要 Python 3，当前 PATH 里找不到。" -ForegroundColor Yellow
    return @{ Passed = 0; Failed = 0; Total = 0; Results = @() }
}

$env:MATUM_COMPILER = $Compiler
$env:PYTHONIOENCODING = "utf-8"

$script = Join-Path $PSScriptRoot "test.py"
$lines = @(& $Python $script 2>&1)
$exit = $LASTEXITCODE
$text = @($lines | ForEach-Object { if ($_ -is [string]) { $_ } else { $_.ToString() } })
foreach ($l in $text) {
    if ($l.StartsWith("MATUM_TEST_JSON:")) { continue }
    Write-Host $l
}

$jsonLine = $text | Where-Object { $_.StartsWith("MATUM_TEST_JSON:") } | Select-Object -Last 1
if (-not $jsonLine) {
    Write-Host "  [fail] test.py 没有输出结果（exit=$exit）" -ForegroundColor Red
    return @{ Passed = 0; Failed = 1; Total = 1; Results = @(
        @{ Name = "extern_let/harness"; Type = "extern_let"; Expected = "MATUM_TEST_JSON";
           Actual = "无结果行"; Status = "FAIL"; Duration = 0; Source = "tests/extern_let/test.py";
           CompileCommand = "python test.py"; RunCommand = ""; Input = "";
           CompileOutput = ""; Tokens = ""; Ast = ""; Ir = "" }) }
}

$payload = $jsonLine.Substring("MATUM_TEST_JSON:".Length).Trim() | ConvertFrom-Json
$results = @()
foreach ($item in @($payload.Results)) {
    $row = @{}
    foreach ($prop in $item.PSObject.Properties) { $row[$prop.Name] = $prop.Value }
    $results += $row
}

return @{
    Passed  = [int]$payload.Passed
    Failed  = [int]$payload.Failed
    Total   = [int]$payload.Total
    Results = $results
    WorkDir = ""
}
