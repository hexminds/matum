# tests/defer/test.ps1 — TC-0045: deterministic defer cleanup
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
        Name         = "defer/lifo_and_return"
        File         = "tests/defer/lifo_and_return.mtm"
        Type         = "run"
        ExpectOutput = "10`n21`n42`n321"
    }
    @{
        Name         = "defer/loop_break_continue"
        File         = "tests/defer/loop_break_continue.mtm"
        Type         = "run"
        ExpectOutput = "24`n0"
    }
    @{
        Name         = "defer/err_return_in_defer"
        File         = "tests/defer/err_return_in_defer.mtm"
        Type         = "compile_error"
        ExpectErrors = "return is not allowed inside defer"
    }
    @{
        Name         = "defer/err_break_escape"
        File         = "tests/defer/err_break_escape.mtm"
        Type         = "compile_error"
        ExpectErrors = "cannot escape defer"
    }
    @{
        Name         = "defer/stack_align"
        File         = "tests/defer/stack_align.mtm"
        Type         = "run"
        ExpectOutput = "11`n8`n22`n8`n5000000000`n8`n8`n1`n8`n21`n42`n8"
    }
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Defer Cleanup"
