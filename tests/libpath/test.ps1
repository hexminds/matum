# tests/libpath/test.ps1 — library search path tests (MATUM_LIB_PATH / -L / --config)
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
        Name     = "libpath/cli_lib_path"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "run"
        CompilerArgs = @("-L", "tests/libpath/lib")
        ExpectOutput = "21`nmathx"
    }
    @{
        Name     = "libpath/env_lib_path"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "run"
        Env      = @{ MATUM_LIB_PATH = "tests/libpath/lib" }
        ExpectOutput = "21`nmathx"
    }
    @{
        Name     = "libpath/config_lib_path"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "run"
        CompilerArgs = @("--config", "tests/libpath/matum.json")
        ExpectOutput = "21`nmathx"
    }
    @{
        Name     = "libpath/config_lib_path_string"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "run"
        CompilerArgs = @("--config", "tests/libpath/matum_string.json")
        ExpectOutput = "21`nmathx"
    }
    @{
        Name     = "libpath/missing_library"
        File     = "tests/libpath/test_missing_lib.mtm"
        Type     = "compile_error"
        ExpectErrors = "test_missing_lib.mtm:2: error: cannot resolve import 'no_such_library'"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Library Search Path"
return $result
