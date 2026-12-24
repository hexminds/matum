# tests/allocator/test.ps1 — TC-0116 / TC-0122 / TC-0125: trait 声明 / A: Trait 约束 / 静态单态化分派 / 完整签名族 / alloc 层容器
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
        Name         = "allocator/test_trait_static_dispatch"
        File         = "tests/allocator/test_trait_static_dispatch.mtm"
        Type         = "run"
        ExpectOutput = "11`n22"
    }
    @{
        Name         = "allocator/test_trait_pointer_return"
        File         = "tests/allocator/test_trait_pointer_return.mtm"
        Type         = "run"
        ExpectOutput = "1`n0"
    }
    @{
        Name         = "allocator/err_missing_impl"
        File         = "tests/allocator/err_missing_impl.mtm"
        Type         = "compile_error"
        ExpectErrors = "does not implement trait 'Allocator'"
    }
    @{
        Name         = "allocator/err_sig_mismatch"
        File         = "tests/allocator/err_sig_mismatch.mtm"
        Type         = "compile_error"
        ExpectErrors = "does not implement trait 'Allocator'"
    }
    @{
        Name         = "allocator/err_trait_method_body"
        File         = "tests/allocator/err_trait_method_body.mtm"
        Type         = "compile_error"
        ExpectErrors = "trait method cannot have a body"
    }
    @{
        Name         = "allocator/err_trait_as_type"
        File         = "tests/allocator/err_trait_as_type.mtm"
        Type = "compile_error"
        ExpectErrors = "cannot be used as a type"
    }
    @{
        Name         = "allocator/test_trait_full_allocator_arena"
        File         = "tests/allocator/test_trait_full_allocator_arena.mtm"
        Type         = "run"
        ExpectOutput = "7`n9`n16`n1`n16`n2`n25"
    }
    @{
        Name         = "allocator/test_trait_two_allocators"
        File         = "tests/allocator/test_trait_two_allocators.mtm"
        Type         = "run"
        ExpectOutput = "25`n1026"
    }
    @{
        Name         = "allocator/test_trait_two_type_params"
        File         = "tests/allocator/test_trait_two_type_params.mtm"
        Type         = "run"
        ExpectOutput = "2029"
    }
    @{
        Name         = "allocator/err_duplicate_trait"
        File         = "tests/allocator/err_duplicate_trait.mtm"
        Type         = "compile_error"
        ExpectErrors = "duplicate trait 'Allocator'"
    }
    @{
        Name         = "allocator/err_missing_free_raw"
        File         = "tests/allocator/err_missing_free_raw.mtm"
        Type         = "compile_error"
        ExpectErrors = "does not implement trait 'Allocator': missing 'free_raw' with matching signature"
    }
    @{
        Name         = "allocator/err_free_raw_sized_mismatch"
        File         = "tests/allocator/err_free_raw_sized_mismatch.mtm"
        Type         = "compile_error"
        ExpectErrors = "does not implement trait 'Allocator': missing 'free_raw' with matching signature"
    }
    @{
        Name         = "allocator/test_alloc_layer_vec"
        File         = "tests/allocator/test_alloc_layer_vec.mtm"
        Type         = "run"
        ExpectOutput = "7`n9`n16`n12`n16`n1`n20"
    }
    @{
        Name         = "allocator/err_missing_allocator_arg"
        File         = "tests/allocator/err_missing_allocator_arg.mtm"
        Type         = "compile_error"
        ExpectErrors = "cannot infer type arguments for generic function"
    }
    @{
        Name         = "allocator/test_core_result"
        File         = "tests/allocator/test_core_result.mtm"
        Type         = "run"
        ExpectOutput = "41"
    }
    @{
        Name         = "allocator/test_core_result_pointer"
        File         = "tests/allocator/test_core_result_pointer.mtm"
        Type         = "run"
        ExpectOutput = "41"
    }
    @{
        Name         = "allocator/test_core_result_pointer_value"
        File         = "tests/allocator/test_core_result_pointer_value.mtm"
        Type         = "run"
        ExpectOutput = "41"
    }
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Allocator trait v1 slice 1+2+3"
