# tests/strings/test.ps1 -- String and Unicode tests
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
        Name     = "strings/test_string"
        File     = "tests/strings/test_string.mtm"
        Type     = "run"
        ExpectOutput = "3`n98`n1`n0`nabc`nbc"
    }
    @{
        Name     = "strings/test_unicode"
        File     = "tests/strings/test_unicode.mtm"
        Type     = "run"
        ExpectOutput = @"
Hello, 世界! 🚀
42
中文：你好，matum！
你好, 🚀
greeting = 你好，世界
name = matum 🚀
"@
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Strings"
return $result
