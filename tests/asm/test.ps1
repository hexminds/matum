# tests/asm/test.ps1 - inline assembly (asm { ... })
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
        Name     = "asm/test_inline_asm"
        File     = "tests/asm/inline_asm.mtm"
        Type     = "run"
        ExpectOutput = "1234`n1235"
    }
    @{
        Name     = "asm/test_inline_asm_unterminated"
        File     = "tests/asm/inline_asm_unterminated.mtm"
        Type     = "compile_error"
        ExpectErrors = "inline_asm_unterminated.mtm:3:5: error: unterminated asm block"
    }
    @{
        Name     = "asm/test_inline_asm_no_brace"
        File     = "tests/asm/inline_asm_no_brace.mtm"
        Type     = "compile_error"
        ExpectErrors = "inline_asm_no_brace.mtm:2:5: error: expected '{' after asm"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Inline Assembly"
return $result
