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

# 规模取 5000：旧实现的上限是 256（结构体/浮点字面量）与 1024（字面量池），
# 300/1100 只够验证"刚越过上限"，5000 才能说明表是按需增长而非换了个新天花板。
# 两个用例由 tests/limits/gen_scale.py 生成，改规模必须同步改这里的 ExpectOutput。
$TestCases = @(
    @{
        Name     = "limits/test_many_symbols"
        File     = "tests/limits/test_many_symbols.mtm"
        Type     = "run"
        ExpectOutput = "7`n4999`n4999`n4999"
    }
    @{
        Name     = "limits/test_many_literals"
        File     = "tests/limits/test_many_literals.mtm"
        Type     = "run"
        ExpectOutput = "lit4999`n4999.5"
    }
    # 大栈帧回归（BUG-011）：单函数 6000 条语句，TC-0010 修复时栈帧约 48 KB。
    # TC-0012 引入槽位复用后帧降到 16 B——这条用例现在的意义是「长函数不再膨胀」，
    # 大帧本身的覆盖交给下面的 test_big_frame_locals。
    @{
        Name     = "limits/test_many_statements"
        File     = "tests/limits/test_many_statements.mtm"
        Type     = "run"
        ExpectOutput = "5"
    }
    # 大栈帧覆盖（BUG-011 / TC-0012）：600 个局部变量撑出约 4.8 KB 帧。
    # 局部变量不参与槽位复用，所以这条用例在帧不再随语句数增长之后，
    # 仍然走 emit_stack_alloc 的逐页探测分支。
    @{
        Name     = "limits/test_big_frame_locals"
        File     = "tests/limits/test_big_frame_locals.mtm"
        Type     = "run"
        ExpectOutput = "599`n899"
    }
    # 超时保护回归：被测程序死循环时必须被杀死并标记 [TIMEOUT]，
    # 而不是让整套测试挂住。TimeoutSec 只给 2 秒，避免拖慢全量测试。
    # BUG-065 / TC-0163：L2 单结构体字段注册曾硬截断在 128（fidxs: i32[128]），
    # 共享 sr.fld_* 池与 sr.names 池曾硬截断在 16384 / 262144 字节；FR-27 要求按需扩容。
    @{
        Name     = "limits/test_struct_many_fields"
        File     = "tests/limits/test_struct_many_fields.mtm"
        Type     = "run"
        ExpectOutput = "1200`n555`n2400`n4280`n632`n2141"
    }
    @{
        Name     = "limits/test_field_pool_growth"
        File     = "tests/limits/test_field_pool_growth.mtm"
        Type     = "run"
        ExpectOutput = "6000`n6000`n4276`n1819"
    }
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
