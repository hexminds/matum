# tests/ir_ssa/test.ps1 — C1 Block-Argument SSA IR 观察器（TC-0102 第一切片 + TC-0103 第二切片）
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
        Name      = "ir_ssa/test_ssa_probe"
        File      = "tests/ir_ssa/test_ssa_probe.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "block", "br", "jump", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_real_if"
        File      = "tests/ir_ssa/test_ssa_real_if.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "block0", "br", "jump", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_scalar_float"
        File      = "tests/ir_ssa/test_ssa_scalar_float.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "-> f64", "block0", "br", "ret", "cast", "f+")
    }
    @{
        Name      = "ir_ssa/test_ssa_ptr"
        File      = "tests/ir_ssa/test_ssa_ptr.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "lea", "load_ind", "ptr_add", "br", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_call"
        File      = "tests/ir_ssa/test_ssa_call.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "call", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_loop"
        File      = "tests/ir_ssa/test_ssa_loop.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "block", "br", "jump", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_shortcircuit"
        File      = "tests/ir_ssa/test_ssa_shortcircuit.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "br", "jump", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_array"
        File      = "tests/ir_ssa/test_ssa_array.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "store_arr", "load_arr", "elem_addr", "load_ind", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_struct_field"
        File      = "tests/ir_ssa/test_ssa_struct_field.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "add_imm", "store_ind", "load_ind", "lea", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_struct_copy"
        File      = "tests/ir_ssa/test_ssa_struct_copy.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "struct_copy", "add_imm", "store_ind", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_agg_flow"
        File      = "tests/ir_ssa/test_ssa_agg_flow.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "store_arr", "load_arr", "add_imm", "block", "br", "jump", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_string"
        File      = "tests/ir_ssa/test_ssa_string.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "hello", "str_len", "str_slice", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_new_delete"
        File      = "tests/ir_ssa/test_ssa_new_delete.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "new", "delete", "load_ind", "store_ind", "ret")
    }
    @{
        Name      = "ir_ssa/test_ssa_atomic_volatile"
        File      = "tests/ir_ssa/test_ssa_atomic_volatile.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("@main", "load_ind.atomic", "store_ind.atomic", "load_ind.volatile", "store_ind.volatile", "atomic_fetch_add", "atomic_exchange", "atomic_compare_exchange", "fence", "ret")
    }
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Block-Argument SSA IR"
