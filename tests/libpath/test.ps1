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

# TC-0148 / BUG-048：路径缓冲上限对齐下游 2048（列表 4096）
$longLibPath    = "l" * 2048
$longConfigPath = "c" * 2048
$pathListSep    = [System.IO.Path]::PathSeparator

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
    # TC-0148 / BUG-048：库路径、配置路径与运行时路径超 2047 字节（列表超 4095）必须诊断，不得静默截断（C11 驱动层）。
    @{
        Name     = "libpath/tc0148_cli_lib_path_too_long"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        CompilerArgs = @("--lib-path", $longLibPath)
        ExpectErrors = "--lib-path: error: library path is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name     = "libpath/tc0148_env_lib_path_list_too_long"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        Env      = @{ MATUM_LIB_PATH = ("l" * 4096) }
        ExpectErrors = "MATUM_LIB_PATH: error: library path list is too long (4096 bytes, limit 4095 bytes)"
    }
    @{
        Name     = "libpath/tc0148_env_lib_path_item_too_long"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        Env      = @{ MATUM_LIB_PATH = "lib$pathListSep$longLibPath" }
        ExpectErrors = "MATUM_LIB_PATH: error: library path is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name     = "libpath/tc0148_config_lib_path_value_too_long"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        CompilerArgs = @("--config", "tests/libpath/tc0148_lib_path_too_long.json")
        ExpectErrors = "tests/libpath/tc0148_lib_path_too_long.json: error: library path is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name     = "libpath/tc0148_config_lib_paths_join_too_long"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        CompilerArgs = @("--config", "tests/libpath/tc0148_lib_paths_join_too_long.json")
        ExpectErrors = "tests/libpath/tc0148_lib_paths_join_too_long.json: error: library path is too long (2054 bytes, limit 2047 bytes)"
    }
    @{
        Name     = "libpath/tc0148_config_path_too_long"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        CompilerArgs = @("--config", $longConfigPath)
        ExpectErrors = "${longConfigPath}: error: config path is too long (2048 bytes, limit 2047 bytes)"
    }
    @{
        Name     = "libpath/tc0148_env_runtime_too_long"
        File     = "tests/libpath/test_import_by_name.mtm"
        Type     = "compile_error"
        SkipCompiler = "l2_stage3"
        Env      = @{ MATUM_RUNTIME = ("r" * 2048) }
        ExpectErrors = "MATUM_RUNTIME: error: runtime path is too long (2048 bytes, limit 2047 bytes)"
    }
)

$result = Invoke-TestCases -TestCases $TestCases -Compiler $Compiler -RootDir $RootDir -Category "Library Search Path"
return $result
