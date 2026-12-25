# tests/memory/test.ps1 — Memory kernel tests (docs/memory.md)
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
        Name     = "memory/test_alloc"
        File     = "tests/memory/test_alloc.mtm"
        Type     = "run"
        ExpectOutput = "1`n42`n1`n7`n1`n0`n1`n0`n0`n1`n0`n65`n0`n0`n2`n3"
    }
    @{
        Name     = "memory/test_bytebuffer"
        File     = "tests/memory/test_bytebuffer.mtm"
        Type     = "run"
        ExpectOutput = "1`n1`n5`n8`n1`n10`n16`n10`n104`n111`n-1`n0`n10`n16`n1`n10`n72`n104`n1"
    }
    @{
        Name     = "memory/test_strbuf"
        File     = "tests/memory/test_strbuf.mtm"
        Type     = "run"
        ExpectOutput = "0`n0`n1`n4`n1`n8`n0`n8`n3`n0`n3`n3`n3`n0`n8`n65`n1`n8"
    }
    @{
        Name     = "memory/test_vec"
        File     = "tests/memory/test_vec.mtm"
        Type     = "run"
        ExpectOutput = "1`n1`n1`n1`n1`n1`n1`n1`n1`n1`n1`n10`n16`n0`n27`n0`n1`n99`n0`n1`n7`n1"
    }
    @{
        Name     = "memory/test_views"
        File     = "tests/memory/test_views.mtm"
        Type     = "run"
        ExpectOutput = "65`n68`n65`n68`n65`n65`n68`n0`n3`n1`n0`n0"
    }
    @{
        Name     = "memory/test_utf8_result"
        File     = "tests/memory/test_utf8_result.mtm"
        Type     = "run"
        ExpectOutput = "3"
    }
    @{
        Name     = "memory/test_result_prelude"
        File     = "tests/memory/test_result_prelude.mtm"
        Type     = "run"
        ExpectOutput = "3"
    }
    @{
        Name     = "memory/test_utf8_primitives"
        File     = "tests/memory/test_utf8_primitives.mtm"
        Type     = "run"
        ExpectOutput = "1`n1`n1`n0`n0`n1`n1`n0`n1`n1`n2`n2`n3`n3`n4`n4`n0`n0`n1`n65`n2`n195`n169`n3`n228`n189`n160`n4`n240`n159`n152`n128`n-1`n-1`n-1`n-1`n-1`n0`n65`n1`n20320`n4`n128512`n8`n0`n8`n0`n0`n0`n0`n0`n0`n0`n8`n9`n0`n0`n660001`n203210004`n1285130008`n655340008`n655340001`n655340002`n655340003`n655340002`n655340002`n660003`n655340003`n655340002`n655340001`n655340001`n655340001`n8`n3`n1"
    }
    @{
        Name     = "memory/test_utf8_views"
        File     = "tests/memory/test_utf8_views.mtm"
        Type     = "run"
        ExpectOutput = "1`n1`n0`n0`n1`n0`n0`n0`n1`n0`n3`n0`n1`n1`n1`n0`n0`n0`n1`n1`n1`n0`n0`n0`n1`n1`n1`n0`n0`n1`n1`n0`n1`n3`n7`n5`n-1`n-1`n7`n-1`n-1`n1`n4`n0`n-1`n-1`n-1`n1`n0`n8`n-1`n-1`n-1"
    }
    @{
        Name     = "memory/test_str_slice_checked"
        File     = "tests/memory/test_str_slice_checked.mtm"
        Type     = "run"
        ExpectOutput = "2`n66`n67`n1`n3`n228`n160`n4`n128`n1`n0`n11`n1`n4`n4`n4`n5`n5`n5`n1`n0`n7`n4"
    }
    @{
        Name     = "memory/test_cstr"
        File     = "tests/memory/test_cstr.mtm"
        Type     = "run"
        ExpectOutput = "2`n2`n1`n2`n72`n105`n2`n0`n0`n0`n0`n1`n0`n3`n3`n228`n160`n2`n3`n2`n128`n3`n1`n0`n1`n1`n1`n4`n4`n2`n72`n105`n3`n228`n189`n160`n4`n65`n239`n191`n189`n3`n189`n9`n9`n5`n5`n1`n1`n0`n2`n1`n72`n105`n0`n3`n228`n189`n160`n0`n0`n0`n4`n99`n5`n88`n1`n1`n3`n1`n3`n3"
    }
    @{
        Name     = "memory/test_cstring"
        File     = "tests/memory/test_cstring.mtm"
        Type     = "run"
        ExpectOutput = "2`n65`n66`n0`n2`n1`n2`n0`n0`n3`n228`n189`n160`n0`n3`n4`n1"
    }
    @{
        Name     = "memory/test_deref_match_arm"
        File     = "tests/memory/test_deref_match_arm.mtm"
        Type     = "run"
        ExpectOutput = "65`n66`n131`n228`n0`n-42`n67"
    }
    @{
        Name     = "memory/test_core_option"
        File     = "tests/memory/test_core_option.mtm"
        Type     = "run"
        ExpectOutput = "42`n-1`n5000000000`n-99`n3065`n-7`n430`n-123"
    }
    @{
        Name     = "memory/test_core_slice"
        File     = "tests/memory/test_core_slice.mtm"
        Type     = "run"
        ExpectOutput = "2`n2`n2`n-9`n42`n3`n3`n900`n34`n-5`n342"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Memory Kernel"
return $result
