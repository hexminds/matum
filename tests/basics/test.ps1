# tests/basics/test.ps1 — Basic language feature tests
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
        Name     = "basics/HelloWorld"
        File     = "tests/basics/HelloWorld.mtm"
        Type     = "run"
        ExpectOutput = "Hello, World!"
    }
    @{
        Name     = "basics/test_arithmetic"
        File     = "tests/basics/test_arithmetic.mtm"
        Type     = "run"
        ExpectOutput = "3`n7`n20`n3`n2`n14`n40"
    }
    @{
        Name     = "basics/test_literals"
        File     = "tests/basics/test_literals.mtm"
        Type     = "run"
        ExpectOutput = "255`n10`n17`n255`n4294967295`n42`n3`n9223372036854775807`n65536`n1"
    }
    @{
        Name     = "basics/test_octal_separators"
        File     = "tests/basics/test_octal_separators.mtm"
        Type     = "run"
        ExpectOutput = "15`n511`n1000000`n65535`n170`n63`n46`n9223372036854775807`n1000.1`n1.0001`n7"
    }
    @{
        Name     = "basics/test_literal_contexts"
        File     = "tests/basics/test_literal_contexts.mtm"
        Type     = "run"
        ExpectOutput = "10`n15`n65535`n16`n64`n255`n1000`n255`n4294967296`n15"
    }
    @{
        Name     = "basics/test_invalid_separator"
        File     = "tests/basics/test_invalid_separator.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_invalid_separator.mtm:3:18: error: invalid integer literal '1__0'"
    }
    @{
        Name     = "basics/test_invalid_octal"
        File     = "tests/basics/test_invalid_octal.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_invalid_octal.mtm:3:11: error: invalid octal literal '0o8'"
    }
    @{
        Name     = "basics/test_negative_prefixed_literal"
        File     = "tests/basics/test_negative_prefixed_literal.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_negative_prefixed_literal.mtm:3: error: '-' cannot prefix a hexadecimal, octal or binary literal '0xFF'"
    }
    @{
        Name     = "basics/test_invalid_literal"
        File     = "tests/basics/test_invalid_literal.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_invalid_literal.mtm:3:11: error: invalid binary literal '0b102'"
    }
    @{
        Name     = "basics/test_bitwise"
        File     = "tests/basics/test_bitwise.mtm"
        Type     = "run"
        ExpectOutput = "=== Bitwise AND ===0`n170`n=== Bitwise OR ===255`n60`n=== Bitwise XOR ===240`n255`n=== Bitwise NOT ===-1`n-16`n=== Left Shift ===1`n2`n4`n16`n12`n=== Right Shift ===16`n8`n4`n1`n=== Combined ===15`n19"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Basics"

# ------------------------------------------------------------
# TC-0024: :: 词法快照断言（默认 runner 只记录 tokens 不做断言，这里显式校验）
# 源文件故意在 parse 阶段失败（TC-0024 只改词法，parser 由 TC-0025 承接），
# --tokens 输出仍在 parse 前打印，可直接断言 token 序列。
# ------------------------------------------------------------
$scopeSrc = "tests/basics/test_scope_token.mtm"
$scopeDump = Get-CompilerDumpText -Compiler $Compiler `
    -File (Join-Path $RootDir $scopeSrc) -TempDir $result.WorkDir
$scopeTokens = $scopeDump.Tokens
$scopeLines = @($scopeTokens -split "`n" | Where-Object { $_ -match "SCOPE\s+'::'" })
$colonAtType = @($scopeTokens -split "`n" | Where-Object { $_ -match ":\s+':'\s*$" -and $_ -match "line 4:" })
$tripleSplit = @($scopeTokens -split "`n" | Where-Object { $_ -match "line 6:" -and $_ -match "SCOPE\s+'::'" })
$scopePassed = ($scopeLines.Count -eq 2) -and ($colonAtType.Count -eq 1) -and ($tripleSplit.Count -eq 1)
if ($scopePassed) {
    Write-Host "  basics/scope_token_lex ... PASS" -ForegroundColor Green
} else {
    Write-Host "  basics/scope_token_lex ... FAIL (SCOPE=$($scopeLines.Count), want 2)" -ForegroundColor Red
}
$result.Passed += [int]$scopePassed
$result.Failed += [int](-not $scopePassed)
$result.Total += 1
$scopeResults = @(@{
    Name = "basics/scope_token_lex"; Type = "token_dump"
    Expected = "SCOPE '::' x1 at line 5; ':' kept at type annotation"
    Actual = if ($scopePassed) { "SCOPE x1, colon kept" } else { "SCOPE x$($scopeLines.Count); dump: $($scopeTokens -replace "`n",' | ')" }
    Status = if ($scopePassed) { "PASS" } else { "FAIL" }
    Duration = 0
    Source = [IO.File]::ReadAllText((Join-Path $RootDir $scopeSrc), [Text.Encoding]::UTF8)
    CompileCommand = "$Compiler --tokens -S -c <dump.asm> $scopeSrc"
    RunCommand = ""; Input = ""; CompileOutput = ""; Tokens = $scopeTokens; Ast = ""; Ir = ""
})
$result.Results = @($result.Results) + $scopeResults
return $result
