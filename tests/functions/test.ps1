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
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Functions"
return $result
