"""tests/libpath/test.py — library search path tests (MATUM_LIB_PATH / -L / --config)."""
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

LONG_LIB_PATH = "l" * 2048
LONG_CONFIG_PATH = "c" * 2048
PATH_SEP = os.pathsep

TEST_CASES = [
    {
        "Name": "libpath/cli_lib_path",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "run",
        "CompilerArgs": ["-L", "tests/libpath/lib"],
        "ExpectOutput": "21\nmathx",
    },
    {
        "Name": "libpath/env_lib_path",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "run",
        "Env": {"MATUM_LIB_PATH": "tests/libpath/lib"},
        "ExpectOutput": "21\nmathx",
    },
    {
        "Name": "libpath/config_lib_path",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "run",
        "CompilerArgs": ["--config", "tests/libpath/matum.json"],
        "ExpectOutput": "21\nmathx",
    },
    {
        "Name": "libpath/config_lib_path_string",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "run",
        "CompilerArgs": ["--config", "tests/libpath/matum_string.json"],
        "ExpectOutput": "21\nmathx",
    },
    {
        "Name": "libpath/missing_library",
        "File": "tests/libpath/test_missing_lib.mtm",
        "Type": "compile_error",
        "ExpectErrors": "test_missing_lib.mtm:2: error: cannot resolve import 'no_such_library'",
    },
    {
        "Name": "libpath/tc0148_cli_lib_path_too_long",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "compile_error",
        "SkipCompiler": "self-hosted",
        "CompilerArgs": ["--lib-path", LONG_LIB_PATH],
        "ExpectErrors": "--lib-path: error: library path is too long (2048 bytes, limit 2047 bytes)",
    },
    {
        "Name": "libpath/tc0148_env_lib_path_list_too_long",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "compile_error",
        "SkipCompiler": "self-hosted",
        "Env": {"MATUM_LIB_PATH": "l" * 4096},
        "ExpectErrors": "MATUM_LIB_PATH: error: library path list is too long (4096 bytes, limit 4095 bytes)",
    },
    {
        "Name": "libpath/tc0148_env_lib_path_item_too_long",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "compile_error",
        "SkipCompiler": "self-hosted",
        "Env": {"MATUM_LIB_PATH": f"lib{PATH_SEP}{LONG_LIB_PATH}"},
        "ExpectErrors": "MATUM_LIB_PATH: error: library path is too long (2048 bytes, limit 2047 bytes)",
    },
    {
        "Name": "libpath/tc0148_config_lib_path_value_too_long",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "compile_error",
        "SkipCompiler": "self-hosted",
        "CompilerArgs": ["--config", "tests/libpath/tc0148_lib_path_too_long.json"],
        "ExpectErrors": "tests/libpath/tc0148_lib_path_too_long.json: error: library path is too long (2048 bytes, limit 2047 bytes)",
    },
    {
        "Name": "libpath/tc0148_config_lib_paths_join_too_long",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "compile_error",
        "SkipCompiler": "self-hosted",
        "CompilerArgs": ["--config", "tests/libpath/tc0148_lib_paths_join_too_long.json"],
        "ExpectErrors": "tests/libpath/tc0148_lib_paths_join_too_long.json: error: library path is too long (2054 bytes, limit 2047 bytes)",
    },
    {
        "Name": "libpath/tc0148_config_path_too_long",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "compile_error",
        "SkipCompiler": "self-hosted",
        "CompilerArgs": ["--config", LONG_CONFIG_PATH],
        "ExpectErrors": f"{LONG_CONFIG_PATH}: error: config path is too long (2048 bytes, limit 2047 bytes)",
    },
    {
        "Name": "libpath/tc0148_env_runtime_too_long",
        "File": "tests/libpath/test_import_by_name.mtm",
        "Type": "compile_error",
        "SkipCompiler": "self-hosted",
        "Env": {"MATUM_RUNTIME": "r" * 2048},
        "ExpectErrors": "MATUM_RUNTIME: error: runtime path is too long (2048 bytes, limit 2047 bytes)",
    },
]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category="Library Search Path"))
