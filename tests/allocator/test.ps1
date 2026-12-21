# tests/allocator/test.ps1 — TC-0116: trait 声明 / A: Trait 约束 / 静态单态化分派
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
        Name         = "allocator/test_trait_static_dispatch"
        File         = "tests/allocator/test_trait_static_dispatch.mtm"
        Type         = "run"
        ExpectOutput = "11`n22"
    }
    @{
        Name         = "allocator/test_trait_pointer_return"
        File         = "tests/allocator/test_trait_pointer_return.mtm"
        Type         = "run"
        ExpectOutput = "1`n0"
    }
    @{
        Name         = "allocator/err_missing_impl"
        File         = "tests/allocator/err_missing_impl.mtm"
        Type         = "compile_error"
        ExpectErrors = "does not implement trait 'Allocator'"
    }
    @{
        Name         = "allocator/err_sig_mismatch"
        File         = "tests/allocator/err_sig_mismatch.mtm"
        Type         = "compile_error"
        ExpectErrors = "does not implement trait 'Allocator'"
    }
    @{
        Name         = "allocator/err_trait_method_body"
        File         = "tests/allocator/err_trait_method_body.mtm"
        Type         = "compile_error"
        ExpectErrors = "trait method cannot have a body"
    }
    @{
        Name         = "allocator/err_trait_as_type"
        File         = "tests/allocator/err_trait_as_type.mtm"
        Type = "compile_error"
        ExpectErrors = "cannot be used as a type"
    }
)

return Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Allocator trait v1 slice 1"
