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
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Memory Kernel"
return $result
