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
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Monomorphized Generics"
