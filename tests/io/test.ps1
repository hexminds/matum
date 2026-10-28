# tests/io/test.ps1 -- I/O tests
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
        Name     = "io/test_stdio"
        File     = "tests/io/test_stdio.mtm"
        Type     = "run"
        ExpectOutput = "ABC`n123`ndone"
    }
    @{
        Name     = "io/test_println"
        File     = "tests/io/test_println.mtm"
        Type     = "run"
        ExpectOutput = "42`n-7`n10000000000`nhi`n`nend"
    }
    @{
        Name     = "io/test_input"
        File     = "tests/io/test_input.mtm"
        Type     = "run_input"
        ExpectOutput = "13`n你好, matum"
        Input    = "你好, matum`n"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "I/O"
return $result
