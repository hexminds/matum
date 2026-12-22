# tests/arrays/test.ps1 — Array, buffer, memory, pointer tests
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
        Name     = "arrays/test_arrays"
        File     = "tests/arrays/test_arrays.mtm"
        Type     = "run"
        ExpectOutput = "10`n50`n150`n65`n66`n67"
    }
    @{
        Name     = "arrays/test_bytebuffer"
        File     = "tests/arrays/test_bytebuffer.mtm"
        Type     = "run"
        ExpectOutput = "1`n65`n1`n255`n0`n-1`n1`n1`n1`n0`n67"
    }
    @{
        Name     = "arrays/test_memory"
        File     = "tests/arrays/test_memory.mtm"
        Type     = "run"
        ExpectOutput = "1`n1`n0`n1`n255`n255`n1`n1`n1`n2`n3`n4`n1`n0"
    }
    @{
        Name     = "arrays/test_pointer"
        File     = "tests/arrays/test_pointer.mtm"
        Type     = "run"
        ExpectOutput = "7`n42`n43`n20`n10`n20`n30`n2`n10`n10`n1`n9"
    }
    @{
        Name     = "arrays/test_global_ptr"
        File     = "tests/arrays/test_global_ptr.mtm"
        Type     = "run"
        ExpectOutput = "17`n34`n51`n221`n238`n255`n16`n32"
    }
    @{
        Name     = "arrays/test_ptr_arith_arrays"
        File     = "tests/arrays/test_ptr_arith_arrays.mtm"
        Type     = "run"
        ExpectOutput = "1`n2`n3`n4`n11`n22`n33`n44`n4`n44`n3`n300"
    }
    @{
        Name     = "arrays/test_ptr_arith_order"
        File     = "tests/arrays/test_ptr_arith_order.mtm"
        Type     = "run"
        ExpectOutput = "3`n3`n30`n30`n9`n9`n2`n300`n300`n2`n3"
    }
    @{
        Name     = "arrays/test_global_ptr_array"
        File     = "tests/arrays/test_global_ptr_array.mtm"
        Type     = "run"
        ExpectOutput = "9"
    }
    @{
        Name     = "arrays/test_global_struct_array"
        File     = "tests/arrays/test_global_struct_array.mtm"
        Type     = "run"
        ExpectOutput = "11`n13"
    }
    @{
        Name     = "arrays/test_local_struct_array"
        File     = "tests/arrays/test_local_struct_array.mtm"
        Type     = "run"
        ExpectOutput = "7`n103"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Arrays"
return $result
