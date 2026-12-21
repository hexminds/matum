# tests/functions/test.ps1 — Function, overload, forward declaration tests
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
        Name     = "functions/test_functions"
        File     = "tests/functions/test_functions.mtm"
        Type     = "run"
        ExpectOutput = "10`n720`n55"
    }
    @{
        Name     = "functions/test_overloads"
        File     = "tests/functions/test_overloads.mtm"
        Type     = "run"
        ExpectOutput = "42`n3`nstring overload"
    }
    @{
        Name     = "functions/test_overload_structs"
        File     = "tests/functions/test_overload_structs.mtm"
        Type     = "run"
        ExpectOutput = "102`n70`n506"
    }
    @{
        Name     = "functions/test_overload_ambiguous"
        File     = "tests/functions/test_overload_ambiguous.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_overload_ambiguous.mtm:10: error: ambiguous overloaded function call"
    }
    @{
        Name     = "functions/test_overload_unsigned"
        File     = "tests/functions/test_overload_unsigned.mtm"
        Type     = "run"
        ExpectOutput = "2`n2`n1`n1"
    },
    @{
        Name     = "functions/naked_x64"
        File     = "tests/functions/naked_x64.mtm"
        Type     = "run"
        ExpectOutput = "42"
    },
    @{
        Name     = "functions/err_naked_non_asm"
        File     = "tests/functions/err_naked_non_asm.mtm"
        Type     = "compile_error"
    },
    @{
        Name     = "functions/err_interrupt_non_void"
        File     = "tests/functions/err_interrupt_non_void.mtm"
        Type     = "compile_error"
    },
    @{
        Name         = "functions/test_function_pointers"
        File         = "tests/functions/test_function_pointers.mtm"
        Type         = "run"
        ExpectOutput = "13`n25`n15`n9`n1"
    },
    @{
        Name         = "functions/test_fp_struct_field"
        File         = "tests/functions/test_fp_struct_field.mtm"
        Type         = "run"
        ExpectOutput = "42`n14"
    },
    @{
        Name         = "functions/test_fp_return_pointer"
        File         = "tests/functions/test_fp_return_pointer.mtm"
        Type         = "run"
        ExpectOutput = "65`n66"
    },
    @{
        Name         = "functions/err_fp_nested_return"
        File         = "tests/functions/err_fp_nested_return.mtm"
        Type         = "compile_error"
        ExpectErrors = "nested function types are not supported"
    },
    @{
        Name         = "functions/test_fp_overload_pointer_return"
        File         = "tests/functions/test_fp_overload_pointer_return.mtm"
        Type         = "run"
        ExpectOutput = "1"
    },
    @{
        Name         = "functions/err_fp_overload_pointer_return"
        File         = "tests/functions/err_fp_overload_pointer_return.mtm"
        Type         = "compile_error"
        ExpectErrors = "cannot take address of overloaded function 'pick'"
    },
    @{
        Name         = "functions/test_fp_pointer_param"
        File         = "tests/functions/test_fp_pointer_param.mtm"
        Type         = "run"
        ExpectOutput = "77"
    },
    @{
        Name         = "functions/err_fp_pointer_param_count"
        File         = "tests/functions/err_fp_pointer_param_count.mtm"
        Type         = "compile_error"
        ExpectErrors = "cannot take address of overloaded function 'pick'"
    },
    @{
        Name         = "functions/test_fp_overload_cast"
        File         = "tests/functions/test_fp_overload_cast.mtm"
        Type         = "run"
        ExpectOutput = "42`nok"
    },
    @{
        Name         = "functions/err_fp_sig_mismatch"
        File         = "tests/functions/err_fp_sig_mismatch.mtm"
        Type         = "compile_error"
        ExpectErrors = "function pointer call expects 1 argument(s), got 2"
    },
    @{
        Name         = "functions/err_fp_overload_uncast"
        File         = "tests/functions/err_fp_overload_uncast.mtm"
        Type         = "compile_error"
        ExpectErrors = "cannot take address of overloaded function 'pick': cast to a specific function type first"
    },
    @{
        Name         = "functions/err_fp_8086"
        File         = "tests/functions/err_fp_8086.mtm"
        Type         = "compile_error"
        CompilerArgs = @("--target=8086-rom")
        ExpectErrors = "function pointer is not supported on target 8086-rom"
    },
    @{
        Name         = "functions/err_fp_arg_null_type"
        File         = "tests/functions/err_fp_arg_null_type.mtm"
        Type         = "compile_error"
        ExpectErrors = "expected 'pointer(u8)', got 'pointer(void)'"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Functions"
return $result
