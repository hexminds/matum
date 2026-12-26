# tests/stack_phase/test.ps1 — BUG-069 / TC-0171: cross-call live values must not shift the Win64 stack phase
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
        Name         = "stack_phase/stack_phase"
        File         = "tests/stack_phase/stack_phase.mtm"
        Type         = "run"
        ExpectOutput = "2`n8`n8`n16`n8`n8`n8`n1`n8`n1`n8`n1`n8`n42`n8`n1`n8`n6`n8`n1`n2`n8"
    }
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Stack Phase"
