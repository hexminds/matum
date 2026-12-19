# tests/ir_ssa/test.ps1 — TC-0102: Block-Argument SSA IR 观察器（C1 第一切片）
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
        Name      = "ir_ssa/test_ssa_probe"
        File      = "tests/ir_ssa/test_ssa_probe.mtm"
        Type      = "ssa_expect"
        ExpectSsa = @("block", "br", "jump", "%arg", "ret")
    }
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Block-Argument SSA IR"
