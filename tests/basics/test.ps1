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
        Name     = "basics/test_bitwise"
        File     = "tests/basics/test_bitwise.mtm"
        Type     = "run"
        ExpectOutput = "=== Bitwise AND ===0`n170`n=== Bitwise OR ===255`n60`n=== Bitwise XOR ===240`n255`n=== Bitwise NOT ===-1`n-16`n=== Left Shift ===1`n2`n4`n16`n12`n=== Right Shift ===16`n8`n4`n1`n=== Combined ===15`n19"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Basics"
return $result
