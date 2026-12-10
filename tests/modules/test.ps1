# tests/modules/test.ps1 — Module system tests (import, export, namespace)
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
        Name     = "modules/test_modules"
        File     = "tests/modules/test_modules.mtm"
        Type     = "run"
        ExpectOutput = "43`n8`n10`n2"
    }
    @{
        Name     = "modules/test_struct_by_value_module"
        File     = "tests/modules/test_struct_by_value_module.mtm"
        Type     = "run"
        ExpectOutput = "3`n7`n11`n3`n9"
    }
    @{
        Name     = "modules/test_private_access"
        File     = "tests/modules/test_private_access.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_private_access.mtm:5: error: symbol 'private_offset' is private"
    }
    @{
        Name     = "modules/test_circular_import"
        File     = "tests/modules/test_circular_import.mtm"
        Type     = "compile_error"
        ExpectErrors = "cycle_b.mtm:3: error: circular import"
    }
    @{
        Name     = "modules/test_export_conflict"
        File     = "tests/modules/test_export_conflict.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_export_conflict.mtm:6: error: ambiguous symbol 'shared_value'"
    }
    @{
        Name     = "modules/test_duplicate_module_name"
        File     = "tests/modules/test_duplicate_module_name.mtm"
        Type     = "compile_error"
        ExpectErrors = "duplicate_a.mtm:1: error: duplicate module name 'repeated'"
    }
    @{
        Name     = "modules/test_module_statement_order"
        File     = "tests/modules/test_module_statement_order.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_module_statement_order.mtm:3: error: module declaration must appear once"
    }
    @{
        Name     = "modules/test_invalid_module_name"
        File     = "tests/modules/test_invalid_module_name.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_invalid_module_name.mtm:2: error: invalid module name 'invalid..name'"
    }
    @{
        Name     = "modules/test_numeric_module_name"
        File     = "tests/modules/test_numeric_module_name.mtm"
        Type     = "run"
        ExpectOutput = ""
    }
    @{
        Name     = "modules/test_namespace_alias"
        File     = "tests/modules/test_namespace_alias.mtm"
        Type     = "run"
        ExpectOutput = "1`n2`n10`n20`n11`n99"
    }
    @{
        Name     = "modules/test_namespace_types"
        File     = "tests/modules/test_namespace_types.mtm"
        Type     = "run"
        ExpectOutput = "7`n30`n20`n30`n10`n40"
    }
    @{
        Name     = "modules/test_namespace_private"
        File     = "tests/modules/test_namespace_private.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_namespace_private.mtm:7: error: symbol 'a.hidden' is private"
    }
    @{
        Name     = "modules/test_namespace_alias_conflict"
        File     = "tests/modules/test_namespace_alias_conflict.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_namespace_alias_conflict.mtm:5: error: ambiguous import alias 'x'"
    }
    # TC-0022 / BUG-013：未声明标识符必须在语义阶段报错，不得把 mtm_g_xxx 发给汇编器
    @{
        Name     = "modules/undefined_ident"
        File     = "tests/modules/undefined_ident.mtm"
        Type     = "compile_error"
        ExpectErrors = "undefined_ident.mtm:8: error: undefined symbol 'nosuchname'"
    }
    @{
        Name     = "modules/undefined_ident_in_expr"
        File     = "tests/modules/undefined_ident_expr.mtm"
        Type     = "compile_error"
        ExpectErrors = "undefined_ident_expr.mtm:7: error: undefined symbol 'nosuch'"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Modules"
return $result
