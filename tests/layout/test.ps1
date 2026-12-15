# tests/layout/test.ps1 — TC-0046: #[layout(auto/C/packed)] & size_of(T)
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
        Name         = "layout/layout_modes"
        File         = "tests/layout/layout_modes.mtm"
        Type         = "run"
        ExpectOutput = "24`n16`n10`n2`n33`n14"
    }
    @{
        Name         = "layout/err_invalid_layout"
        File         = "tests/layout/err_invalid_layout.mtm"
        Type         = "compile_error"
        ExpectErrors = "unknown layout"
    }
    @{
        Name         = "layout/err_layout_on_func"
        File         = "tests/layout/err_layout_on_func.mtm"
        Type         = "compile_error"
        ExpectErrors = "must precede a struct or class"
    }
    @{
        Name         = "layout/static_assert_ok"
        File         = "tests/layout/static_assert_ok.mtm"
        Type         = "run"
        ExpectOutput = "9"
    }
    @{
        Name         = "layout/err_static_assert"
        File         = "tests/layout/err_static_assert.mtm"
        Type         = "compile_error"
        ExpectErrors = "static assertion failed"
    }
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Struct Layout & size_of"
