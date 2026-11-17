# tests/rom8086/test.ps1 - 编排壳（真正的用例在 test.py）
#
# 按 2026-11-18 的测试脚本语言约束：新用例一律用 Python 写，跨平台可跑。
# 这里只负责把根 test.ps1 的调用约定（-Compiler/-RootDir -> hashtable）
# 桥接到 Python 进程，不含任何用例逻辑。
#
# 判定通道需要 NASM（`nasm -f bin`）与 Bochs（端口 0xE9 作证据通道）；
# 缺任一个时 test.py 会显式 skip 并打印原因，不会伪装成通过。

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

$Python = $null
foreach ($name in @("python", "python3", "py")) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { $Python = $cmd.Source; break }
}
if (-not $Python) {
    Write-Host "[skip] rom8086 套件需要 Python 3（用例在 test.py 里），当前 PATH 里找不到。" -ForegroundColor Yellow
    Write-Host "       跳过不等于通过。" -ForegroundColor Yellow
    return @{ Passed = 0; Failed = 0; Total = 0; Results = @() }
}

$env:MATUM_COMPILER = $Compiler
$env:PYTHONIOENCODING = "utf-8"

$script = Join-Path $PSScriptRoot "test.py"
$lines = @(& $Python $script 2>&1)
$exit = $LASTEXITCODE
# 2>&1 合并后 stderr 的行是 ErrorRecord 而不是 string；以前直接丢掉了，
# 于是 python 侧一旦抛异常，这里只能看到「没有输出结果」。统一转成文本。
$text = @($lines | ForEach-Object { if ($_ -is [string]) { $_ } else { $_.ToString() } })
foreach ($l in $text) {
    if ($l.StartsWith("MATUM_TEST_JSON:")) { continue }
    Write-Host $l
}

$jsonLine = $text | Where-Object { $_.StartsWith("MATUM_TEST_JSON:") } | Select-Object -Last 1
if (-not $jsonLine) {
    Write-Host "  [fail] test.py 没有输出结果（exit=$exit）" -ForegroundColor Red
    return @{ Passed = 0; Failed = 1; Total = 1; Results = @(
        @{ Name = "rom8086/harness"; Type = "rom"; Expected = "MATUM_TEST_JSON";
           Actual = "无结果行"; Status = "FAIL"; Duration = 0; Source = "tests/rom8086/test.py";
           CompileCommand = "python test.py"; RunCommand = ""; Input = "";
           CompileOutput = ""; Tokens = ""; Ast = ""; Ir = "" }) }
}

$payload = $jsonLine.Substring("MATUM_TEST_JSON:".Length).Trim() | ConvertFrom-Json

# ConvertFrom-Json 出的是 PSCustomObject，根 test.ps1 会往每条结果里写
# Category 字段（其它套件的结果是 hashtable）。这里统一转成 hashtable，
# 否则会报「在此对象上找不到属性 Category」。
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
