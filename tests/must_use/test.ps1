# tests/must_use/test.ps1 — TC-0048: #[must_use] & let _ = expr;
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
        Name         = "must_use/must_use_ok"
        File         = "tests/must_use/must_use_ok.mtm"
        Type         = "run"
        ExpectOutput = "42`n7`n10`n1`n99"
    }
    @{
        Name         = "must_use/err_discard_func"
        File         = "tests/must_use/err_discard_func.mtm"
        Type         = "compile_error"
        ExpectErrors = "unused return value of must_use"
    }
    @{
        Name         = "must_use/err_discard_struct"
        File         = "tests/must_use/err_discard_struct.mtm"
        Type         = "compile_error"
        ExpectErrors = "unused return value of must_use"
    }
    @{
        Name         = "must_use/err_must_use_void"
        File         = "tests/must_use/err_must_use_void.mtm"
        Type         = "compile_error"
        ExpectErrors = "must_use attribute cannot be applied to void function"
    }
    @{
        Name         = "must_use/err_must_use_target"
        File         = "tests/must_use/err_must_use_target.mtm"
        Type         = "compile_error"
        ExpectErrors = "must_use attribute must precede"
    }
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "#[must_use] & Explicit Discard"
