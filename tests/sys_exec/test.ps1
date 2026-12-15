# tests/sys_exec/test.ps1 — TC-0049: Phase 1 OS Primitives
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
        Name         = "sys_exec/exec_and_io"
        File         = "tests/sys_exec/exec_and_io.mtm"
        Type         = "run"
        ExpectOutput = "0`n7`n-1`n1`n1`n8`n109`n115"
    }
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "System Primitives (CLI / File / Exec)"
