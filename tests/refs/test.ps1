# tests/refs/test.ps1 — Reference types and const qualifier tests (ADR-0033)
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
        Name     = "refs/test_ref_basics"
        File     = "tests/refs/test_ref_basics.mtm"
        Type     = "run"
        ExpectOutput = "7`n99`n99`n99`n12`n5`n88`n88"
    }
    @{
        Name     = "refs/test_ref_borrow"
        File     = "tests/refs/test_ref_borrow.mtm"
        Type     = "run"
        ExpectOutput = "7`n99`n100`n20"
    }
    @{
        Name     = "refs/err_ref_write"
        File     = "tests/refs/err_ref_write.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot write through read-only reference"
    }
    @{
        Name     = "refs/err_pimmut_write"
        File     = "tests/refs/err_pimmut_write.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot write through read-only pointer"
    }
    @{
        Name     = "refs/err_const_reassign"
        File     = "tests/refs/err_const_reassign.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot assign to const variable"
    }
    @{
        Name     = "refs/err_const_const"
        File     = "tests/refs/err_const_const.mtm"
        Type     = "compile_error"
        ExpectErrors = "duplicate const qualifier"
    }
    @{
        Name     = "refs/err_immut_standalone"
        File     = "tests/refs/err_immut_standalone.mtm"
        Type     = "compile_error"
        ExpectErrors = "immut is only allowed inside pointer(...)"
    }
    @{
        Name     = "refs/err_pimmut_immut"
        File     = "tests/refs/err_pimmut_immut.mtm"
        Type     = "compile_error"
        ExpectErrors = "duplicate immut qualifier"
    }
    @{
        Name     = "refs/err_mut_ref_immut"
        File     = "tests/refs/err_mut_ref_immut.mtm"
        Type     = "compile_error"
        ExpectErrors = "immut is only allowed inside pointer(...)"
    }
    @{
        Name     = "refs/err_borrow_nonlvalue"
        File     = "tests/refs/err_borrow_nonlvalue.mtm"
        Type     = "compile_error"
        ExpectErrors = "borrow() requires a variable or array element"
    }
    @{
        Name     = "refs/err_borrow_mut_const"
        File     = "tests/refs/err_borrow_mut_const.mtm"
        Type     = "compile_error"
        ExpectErrors = "borrow_mut() requires a non-const binding"
    }
    @{
        Name     = "refs/err_deref_ptr_unsafe"
        File     = "tests/refs/err_deref_ptr_unsafe.mtm"
        Type     = "compile_error"
        ExpectErrors = "'dereference' requires an unsafe block or function"
    }
    @{
        Name     = "refs/err_deref_pimmut_unsafe"
        File     = "tests/refs/err_deref_pimmut_unsafe.mtm"
        Type     = "compile_error"
        ExpectErrors = "'dereference' requires an unsafe block or function"
    }
    @{
        Name     = "refs/err_const_ref_rebind"
        File     = "tests/refs/err_const_ref_rebind.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot assign to const variable"
    }
    @{
        Name     = "refs/err_const_mref_rebind"
        File     = "tests/refs/err_const_mref_rebind.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot assign to const variable"
    }
    @{
        Name     = "refs/test_escape_param_and_global"
        File     = "tests/refs/test_escape_param_and_global.mtm"
        Type     = "run"
        ExpectOutput = "7`n42"
    }
    @{
        Name     = "refs/test_escape_local_no_return"
        File     = "tests/refs/test_escape_local_no_return.mtm"
        Type     = "run"
        ExpectOutput = "99"
    }
    @{
        Name     = "refs/err_escape_return_local"
        File     = "tests/refs/err_escape_return_local.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot return a reference to a local variable"
    }
    @{
        Name     = "refs/err_escape_return_local_mut"
        File     = "tests/refs/err_escape_return_local_mut.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot return a reference to a local variable"
    }
    @{
        Name     = "refs/err_escape_return_branch"
        File     = "tests/refs/err_escape_return_branch.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot return a reference to a local variable"
    }
    @{
        Name     = "refs/err_escape_return_via_binding"
        File     = "tests/refs/err_escape_return_via_binding.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot return a reference to a local variable"
    }
    @{
        Name     = "refs/err_escape_return_via_field"
        File     = "tests/refs/err_escape_return_via_field.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot return a reference to a local variable"
    }
    @{
        Name     = "refs/err_escape_return_local_array"
        File     = "tests/refs/err_escape_return_local_array.mtm"
        Type     = "compile_error"
        ExpectErrors = "cannot return a reference to a local variable"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Refs"
return $result
