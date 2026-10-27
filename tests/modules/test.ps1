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
        Name     = "modules/test_private_access"
        File     = "tests/modules/test_private_access.mtm"
        Type     = "compile_error"
        ExpectErrors = "private"
    }
    @{
        Name     = "modules/test_circular_import"
        File     = "tests/modules/test_circular_import.mtm"
        Type     = "compile_error"
        ExpectErrors = "circular import"
    }
    @{
        Name     = "modules/test_export_conflict"
        File     = "tests/modules/test_export_conflict.mtm"
        Type     = "compile_error"
        ExpectErrors = "ambiguous"
    }
    @{
        Name     = "modules/test_duplicate_module_name"
        File     = "tests/modules/test_duplicate_module_name.mtm"
        Type     = "compile_error"
        ExpectErrors = "duplicate module name"
    }
    @{
        Name     = "modules/test_module_statement_order"
        File     = "tests/modules/test_module_statement_order.mtm"
        Type     = "compile_error"
        ExpectErrors = "module declaration must appear once"
    }
    @{
        Name     = "modules/test_invalid_module_name"
        File     = "tests/modules/test_invalid_module_name.mtm"
        Type     = "compile_error"
        ExpectErrors = "invalid module name"
    }
    @{
        Name     = "modules/test_numeric_module_name"
        File     = "tests/modules/test_numeric_module_name.mtm"
        Type     = "run"
        ExpectOutput = ""
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Modules"
return $result
