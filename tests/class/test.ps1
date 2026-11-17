# tests/class/test.ps1 — Class and single-inheritance tests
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
        Name     = "class/test_class_basic"
        File     = "tests/class/test_class_basic.mtm"
        Type     = "run"
        ExpectOutput = "10`n13`n16`n16"
    }
    @{
        Name     = "class/test_class_inherit"
        File     = "tests/class/test_class_inherit.mtm"
        Type     = "run"
        ExpectOutput = "4`n7`n3`n3`n7"
    }
    @{
        Name     = "class/test_class_multilevel"
        File     = "tests/class/test_class_multilevel.mtm"
        Type     = "run"
        ExpectOutput = "1`n2`n6"
    }
    @{
        Name     = "class/test_class_self_dispatch"
        File     = "tests/class/test_class_self_dispatch.mtm"
        Type     = "run"
        ExpectOutput = "10`n15"
    }
    @{
        Name     = "class/test_class_override"
        File     = "tests/class/test_class_override.mtm"
        Type     = "run"
        ExpectOutput = "2`n1`n101`n101"
    }
    @{
        Name     = "class/test_class_string_field"
        File     = "tests/class/test_class_string_field.mtm"
        Type     = "run"
        ExpectOutput = "hello`nworld`n7"
    }
    @{
        Name     = "class/test_class_struct_field"
        File     = "tests/class/test_class_struct_field.mtm"
        Type     = "run"
        ExpectOutput = "11`n22`n100`n9"
    }
    @{
        Name     = "class/test_class_struct_by_value"
        File     = "tests/class/test_class_struct_by_value.mtm"
        Type     = "run"
        ExpectOutput = "6`n7`n67`n11`n12`n16`n27"
    }
    @{
        Name     = "class/test_class_new"
        File     = "tests/class/test_class_new.mtm"
        Type     = "run"
        ExpectOutput = "7`n4`n6"
    }
    @{
        Name     = "class/test_class_new_default"
        File     = "tests/class/test_class_new_default.mtm"
        Type     = "run"
        ExpectOutput = "0`n0`n30`n0`n42`n7`n0`n4"
    }
    @{
        Name     = "class/test_class_new_inherit"
        File     = "tests/class/test_class_new_inherit.mtm"
        Type     = "run"
        ExpectOutput = "21`n42`n5"
    }
    @{
        Name     = "class/test_class_err_new_unknown"
        File     = "tests/class/test_class_err_new_unknown.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_class_err_new_unknown.mtm:2: error: new on unknown class"
    }
    @{
        Name     = "class/test_class_err_new_args"
        File     = "tests/class/test_class_err_new_args.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_class_err_new_args.mtm:6: error: class has no init method to accept constructor arguments"
    }
    @{
        Name     = "class/test_class_err_delete_nonptr"
        File     = "tests/class/test_class_err_delete_nonptr.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_class_err_delete_nonptr.mtm:3: error: delete requires a pointer"
    }
    @{
        Name     = "class/test_class_err_struct_inherit"
        File     = "tests/class/test_class_err_struct_inherit.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_class_err_struct_inherit.mtm:5: error: only class supports inheritance"
    }
    @{
        Name     = "class/test_class_err_method_in_struct"
        File     = "tests/class/test_class_err_method_in_struct.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_class_err_method_in_struct.mtm:4: error: methods are only allowed in class"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Classes"
return $result
