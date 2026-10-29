# tests/jsonc/test.ps1 — JSONC parser tests (src/lib/jsonc.mtm)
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
        Name     = "jsonc/test_basic"
        File     = "tests/jsonc/test_basic.mtm"
        Type     = "run"
        Env      = @{ MATUM_LIB_PATH = "src/lib" }
        ExpectOutput = "0`n5`n5`n3`nmatum31`n3`n1`n3.140`n4`n2`ncompilerjsonc2`n1`n0`nname3`n-1`n-1"
    }
    @{
        Name     = "jsonc/test_comments"
        File     = "tests/jsonc/test_comments.mtm"
        Type     = "run"
        Env      = @{ MATUM_LIB_PATH = "src/lib" }
        ExpectOutput = "0`n3`n12`n0`n0`n2`n28`nexpected value1`n16`n5`nunterminated comment1`n11`n0`n1"
    }
    @{
        Name     = "jsonc/test_errors"
        File     = "tests/jsonc/test_errors.mtm"
        Type     = "run"
        Env      = @{ MATUM_LIB_PATH = "src/lib" }
        ExpectOutput = "empty1`nempty input1`n1`nblank8`nexpected value1`n4`nunterminated3`nunterminated string1`n5`nescape4`ninvalid escape1`n4`nhexshort4`ninvalid escape1`n7`ncontrol2`nsyntax error1`n3`ncomment5`nunterminated comment1`n8`ncolon7`nexpected colon1`n6`nkey6`nexpected object key1`n2`ntrailing9`ntrailing content1`n6`ngap8`nexpected value1`n4`nliteral2`nsyntax error1`n1`nleadingzero2`nsyntax error1`n2`ndot2`nsyntax error1`n3`nminus2`nsyntax error1`n2`nexp2`nsyntax error1`n3`ncomma6`nexpected object key1`n2"
    }
    @{
        Name     = "jsonc/test_numbers"
        File     = "tests/jsonc/test_numbers.mtm"
        Type     = "run"
        Env      = @{ MATUM_LIB_PATH = "src/lib" }
        ExpectOutput = "01`n1`n0`n-121`n1`n-12`n3.140`n0`n0`n-0.250`n0`n0`n1e30`n0`n0`n2E-20`n0`n0`n21474836471`n1`n2147483647`n21474836481`n0`n0`n-21474836471`n1`n-2147483647"
    }
    @{
        Name     = "jsonc/test_print"
        File     = "tests/jsonc/test_print.mtm"
        Type     = "run"
        Env      = @{ MATUM_LIB_PATH = "src/lib" }
        ExpectOutput = "0`n{`"a`":[1,{`"b`":null}],`"c`":`"x\ty`",`"d`":false,`"e`":{},`"f`":[]}null"
    }
    @{
        Name     = "jsonc/test_depth"
        File     = "tests/jsonc/test_depth.mtm"
        Type     = "run"
        Env      = @{ MATUM_LIB_PATH = "src/lib" }
        ExpectOutput = "0`n4`n10`nnesting too deep"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "JSONC Parser"
return $result
