# tests/control_flow/test.ps1 — Control flow tests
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
        Name     = "control_flow/test_control_flow"
        File     = "tests/control_flow/test_control_flow.mtm"
        Type     = "run"
        ExpectOutput = "1`n1`n1`n10`n1`n1"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Control Flow"
return $result
