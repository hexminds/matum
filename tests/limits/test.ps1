# tests/limits/test.ps1 - symbol table scale limits
# Verifies that global variables, functions, structs, enum constants and
# string/float literal pools have no fixed upper bound and are never
# silently truncated (the old implementation dropped entries past
# 256/1024 and reused the first literal).
param(
    [string]$Compiler = "",
    [string]$RootDir = ""
)

. "$PSScriptRoot\..\scripts\test_runner.ps1"

if (-not $RootDir) { $RootDir = Split-Path -Parent (Split-Path -Parent $PSScriptRoot) }
if (-not $Compiler) {
    $c = Join-Path $RootDir "build\matumc.exe"
    if (Test-Path $c) { $Compiler = $c }
    else { $Compiler = Join-Path $RootDir "matumc.exe" }
}

$TestCases = @(
    @{
        Name     = "limits/test_many_symbols"
        File     = "tests/limits/test_many_symbols.mtm"
        Type     = "run"
        ExpectOutput = "7`n299`n299`n299"
    }
    @{
        Name     = "limits/test_many_literals"
        File     = "tests/limits/test_many_literals.mtm"
        Type     = "run"
        ExpectOutput = "lit1099`n299.5"
    }
    # 栈帧规模回归（BUG-011）：单函数 6000 条语句使栈帧约 48 KB。Windows 的栈
    # 按需提交，序言若只用一条 sub rsp 跳过 guard page，写帧底部就会 AV。
    @{
        Name     = "limits/test_many_statements"
        File     = "tests/limits/test_many_statements.mtm"
        Type     = "run"
        ExpectOutput = "5"
    }
    # 超时保护回归：被测程序死循环时必须被杀死并标记 [TIMEOUT]，
    # 而不是让整套测试挂住。TimeoutSec 只给 2 秒，避免拖慢全量测试。
    @{
        Name     = "limits/test_runaway"
        File     = "tests/limits/test_runaway.mtm"
        Type     = "run"
        TimeoutSec = 2
        ExpectExit = -1
        ExpectOutput = "[TIMEOUT after 2s]"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Limits"
return $result
