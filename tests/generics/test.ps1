# tests/generics/test.ps1 — TC-0099: 单态化泛型（type 关键字 / 参数化类型与函数）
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
        Name         = "generics/test_generic_alias"
        File         = "tests/generics/test_generic_alias.mtm"
        Type         = "run"
        ExpectOutput = "1"
    }
    @{
        Name         = "generics/test_generic_id"
        File         = "tests/generics/test_generic_id.mtm"
        Type         = "run"
        ExpectOutput = "42`n7"
    }
    @{
        Name         = "generics/test_generic_box"
        File         = "tests/generics/test_generic_box.mtm"
        Type         = "run"
        ExpectOutput = "99"
    }
    @{
        Name         = "generics/err_type_arg_count"
        File         = "tests/generics/err_type_arg_count.mtm"
        Type         = "compile_error"
        ExpectErrors = "type argument"
    }
    @{
        Name         = "generics/err_unknown_type"
        File         = "tests/generics/err_unknown_type.mtm"
        Type         = "compile_error"
        ExpectErrors = "unknown type"
    }
    @{
        Name         = "generics/err_turbofish"
        File         = "tests/generics/err_turbofish.mtm"
        Type         = "compile_error"
        ExpectErrors = "turbofish syntax"
    }
    @{
        Name         = "generics/err_infer_type_arg"
        File         = "tests/generics/err_infer_type_arg.mtm"
        Type         = "compile_error"
        ExpectErrors = "cannot infer type arguments for generic function"
    }
    @{
        Name         = "generics/test_generic_symbol_a"
        File         = "tests/generics/test_generic_symbol_a.mtm"
        Type         = "asm_expect"
        ExpectAsm    = @("id__Tcaa7f4a5")
        ExpectAsmMin = 2
    }
    @{
        Name         = "generics/test_generic_symbol_b"
        File         = "tests/generics/test_generic_symbol_b.mtm"
        Type         = "asm_expect"
        ExpectAsm    = @("id__Tcaa7f4a5")
        ExpectAsmMin = 2
    }
    @{
        Name         = "generics/test_payload_enum_option"
        File         = "tests/generics/test_payload_enum_option.mtm"
        Type         = "run"
        ExpectOutput = "0`n1"
    }
    @{
        Name         = "generics/test_payload_enum_either"
        File         = "tests/generics/test_payload_enum_either.mtm"
        Type         = "run"
        ExpectOutput = "0`n1"
    }
    @{
        Name         = "generics/err_payload_arg_count"
        File         = "tests/generics/err_payload_arg_count.mtm"
        Type         = "compile_error"
        ExpectErrors = "expects 1 payload argument"
    }
    @{
        Name         = "generics/err_payload_type_mismatch"
        File         = "tests/generics/err_payload_type_mismatch.mtm"
        Type         = "compile_error"
        ExpectErrors = "payload type mismatch"
    }
    @{
        Name         = "generics/err_payload_infer_none"
        File         = "tests/generics/err_payload_infer_none.mtm"
        Type         = "compile_error"
        ExpectErrors = "cannot infer type arguments for enum variant"
    }
    @{
        Name         = "generics/err_payload_tagless_args"
        File         = "tests/generics/err_payload_tagless_args.mtm"
        Type         = "compile_error"
        ExpectErrors = "takes no payload arguments"
    }
    @{
        Name         = "generics/err_payload_illegal_type"
        File         = "tests/generics/err_payload_illegal_type.mtm"
        Type         = "compile_error"
        ExpectErrors = "payload type cannot be 'void'"
    }
    @{
        Name         = "generics/test_match_result"
        File         = "tests/generics/test_match_result.mtm"
        Type         = "run"
        ExpectOutput = "42`n8`n42`n18`n1"
    }
    @{
        Name         = "generics/test_match_multi_payload"
        File         = "tests/generics/test_match_multi_payload.mtm"
        Type         = "run"
        ExpectOutput = "0`n14`n30`n99`n5"
    }
    @{
        Name         = "generics/test_match_tagless"
        File         = "tests/generics/test_match_tagless.mtm"
        Type         = "run"
        ExpectOutput = "20`n0`n9"
    }
    @{
        Name         = "generics/test_match_generic"
        File         = "tests/generics/test_match_generic.mtm"
        Type         = "run"
        ExpectOutput = "42`n18`n5`n13`n3`n40"
    }
    @{
        Name         = "generics/err_match_nonexhaustive"
        File         = "tests/generics/err_match_nonexhaustive.mtm"
        Type         = "compile_error"
        ExpectErrors = "non-exhaustive match: missing variant 'Choice::C'"
    }
    @{
        Name         = "generics/err_match_unknown_variant"
        File         = "tests/generics/err_match_unknown_variant.mtm"
        Type         = "compile_error"
        ExpectErrors = "enum 'Choice' has no variant 'Z'"
    }
    @{
        Name         = "generics/err_match_duplicate_arm"
        File         = "tests/generics/err_match_duplicate_arm.mtm"
        Type         = "compile_error"
        ExpectErrors = "duplicate match arm for variant 'Choice::A'"
    }
    @{
        Name         = "generics/err_match_bind_count"
        File         = "tests/generics/err_match_bind_count.mtm"
        Type         = "compile_error"
        ExpectErrors = "enum variant 'Choice::A' expects 2 binding(s), got 1"
    }
    @{
        Name         = "generics/err_match_non_enum"
        File         = "tests/generics/err_match_non_enum.mtm"
        Type         = "compile_error"
        ExpectErrors = "match requires an enum variable"
    }
    @{
        Name         = "generics/err_match_wildcard_last"
        File         = "tests/generics/err_match_wildcard_last.mtm"
        Type         = "compile_error"
        ExpectErrors = "wildcard arm must be last in match"
    }
    @{
        Name         = "generics/err_match_dup_binding"
        File         = "tests/generics/err_match_dup_binding.mtm"
        Type         = "compile_error"
        ExpectErrors = "duplicate binding 'x' in match arm"
    }
    @{
        Name         = "generics/test_match_aggregate_payload"
        File         = "tests/generics/test_match_aggregate_payload.mtm"
        Type         = "run"
        ExpectOutput = "42`n7"
    }
    @{
        Name         = "generics/err_match_arm_type"
        File         = "tests/generics/err_match_arm_type.mtm"
        Type         = "compile_error"
        ExpectErrors = "match arm type mismatch: expected 'bool', got 'i32'"
    }
    @{
        Name         = "generics/err_match_empty"
        File         = "tests/generics/err_match_empty.mtm"
        Type         = "compile_error"
        ExpectErrors = "match requires at least one arm"
    }
    @{
        Name         = "generics/test_qmark_basic"
        File         = "tests/generics/test_qmark_basic.mtm"
        Type         = "run"
        ExpectOutput = "42`n-7`n20`n-5"
    }
    @{
        Name         = "generics/test_qmark_defer"
        File         = "tests/generics/test_qmark_defer.mtm"
        Type         = "run"
        ExpectOutput = "2`n1`n-9`n3`n2`n1`n10"
    }
    @{
        Name         = "generics/test_qmark_generic"
        File         = "tests/generics/test_qmark_generic.mtm"
        Type         = "run"
        ExpectOutput = "42`n-10`n-88"
    }
    @{
        Name         = "generics/err_qmark_non_result"
        File         = "tests/generics/err_qmark_non_result.mtm"
        Type         = "compile_error"
        ExpectErrors = "'?' operator requires a Result type"
    }
    @{
        Name         = "generics/err_qmark_non_result_fn"
        File         = "tests/generics/err_qmark_non_result_fn.mtm"
        Type         = "compile_error"
        ExpectErrors = "'?' can only be used in a function returning a Result"
    }
    @{
        Name         = "generics/err_qmark_err_type_mismatch"
        File         = "tests/generics/err_qmark_err_type_mismatch.mtm"
        Type         = "compile_error"
        ExpectErrors = "'?' cannot propagate error 'i64' into function returning 'i32'"
    }
    @{
        Name         = "generics/test_qmark_aggregate_box"
        File         = "tests/generics/test_qmark_aggregate_box.mtm"
        Type         = "run"
        ExpectOutput = "10"
    }
    @{
        Name         = "generics/test_aggregate_payload_struct"
        File         = "tests/generics/test_aggregate_payload_struct.mtm"
        Type         = "run"
        ExpectOutput = "34`n567`n3"
    }
    @{
        Name         = "generics/test_aggregate_payload_str"
        File         = "tests/generics/test_aggregate_payload_str.mtm"
        Type         = "run"
        ExpectOutput = "4`n1`n7`n5"
    }
    @{
        Name         = "generics/test_aggregate_payload_nested_enum"
        File         = "tests/generics/test_aggregate_payload_nested_enum.mtm"
        Type         = "run"
        ExpectOutput = "10`n10`n12"
    }
    @{
        Name         = "generics/test_match_aggregate_result"
        File         = "tests/generics/test_match_aggregate_result.mtm"
        Type         = "run"
        ExpectOutput = "405`n45`n78`n3"
    }
    @{
        Name         = "generics/test_qmark_aggregate_payload"
        File         = "tests/generics/test_qmark_aggregate_payload.mtm"
        Type         = "run"
        ExpectOutput = "1121`n2`n1`n60`n6`n8"
    }
    @{
        Name         = "generics/err_match_aggregate_result_mismatch"
        File         = "tests/generics/err_match_aggregate_result_mismatch.mtm"
        Type         = "compile_error"
        ExpectErrors = "match arm type mismatch: expected 'Box', got 'Other'"
    }
    @{
        Name         = "generics/err_qmark_aggregate_err_mismatch"
        File         = "tests/generics/err_qmark_aggregate_err_mismatch.mtm"
        Type         = "compile_error"
        ExpectErrors = "'?' cannot propagate error"
    }
    @{
        Name         = "generics/err_payload_aggregate_struct_mismatch"
        File         = "tests/generics/err_payload_aggregate_struct_mismatch.mtm"
        Type         = "compile_error"
        ExpectErrors = "payload type mismatch"
    }
    @{
        Name         = "generics/err_match_aggregate_bind_count"
        File         = "tests/generics/err_match_aggregate_bind_count.mtm"
        Type         = "compile_error"
        ExpectErrors = "enum variant 'E::B' expects 2 binding(s), got 1"
    }
    @{
        Name         = "generics/err_qmark_in_defer"
        File         = "tests/generics/err_qmark_in_defer.mtm"
        Type         = "compile_error"
        ExpectErrors = "'?' is not allowed inside a defer block"
    }
    @{
        Name         = "generics/test_imported_struct_type_arg"
        File         = "tests/generics/test_imported_struct_type_arg.mtm"
        Type         = "run"
        ExpectOutput = "7`n345`n4`n9`n345`n345`n1"
    }
    @{
        Name         = "generics/err_unknown_result_arg"
        File         = "tests/generics/err_unknown_result_arg.mtm"
        Type         = "compile_error"
        ExpectErrors = "unknown type"
    }
    @{
        Name         = "generics/err_slice_arg_count"
        File         = "tests/generics/err_slice_arg_count.mtm"
        Type         = "compile_error"
        ExpectErrors = "type argument"
    }
    @{
        Name         = "generics/err_slice_nominal_mismatch"
        File         = "tests/generics/err_slice_nominal_mismatch.mtm"
        Type         = "compile_error"
        ExpectErrors = "struct type mismatch in argument 1"
    }
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Monomorphized Generics"
