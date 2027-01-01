#!/usr/bin/env python3
"""tests/bootstrap/test.py - Bootstrapping tests (self-hosting compiler)."""

from __future__ import annotations

import os
from pathlib import Path
import shutil
import sys

SCRIPTS_DIR = Path(__file__).resolve().parent.parent / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "bootstrap/bootstrap_test",
        "File": "tests/bootstrap/bootstrap_test.mtm",
        "Type": "run",
        "ExpectOutput": "10 / 10\nALL TESTS PASSED",
    },
    {
        "Name": "bootstrap/stage1_int_literals",
        "File": "tests/bootstrap/stage1_int_literals.mtm",
        "Type": "run",
        "ExpectOutput": "42\n255\n255\n15\n511\n10\n3\n1000000\n31\n63\n170\n2147483647\n69\n99",
    },
    {
        "Name": "bootstrap/stage1_err_hex_empty",
        "File": "tests/bootstrap/stage1_err_hex_empty.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_hex_empty.mtm:3:18: error: invalid hexadecimal literal",
    },
    {
        "Name": "bootstrap/stage1_err_hex_alpha",
        "File": "tests/bootstrap/stage1_err_hex_alpha.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_hex_alpha.mtm:3:18: error: invalid hexadecimal literal",
    },
    {
        "Name": "bootstrap/stage1_err_bin_digit",
        "File": "tests/bootstrap/stage1_err_bin_digit.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_bin_digit.mtm:3:18: error: invalid binary literal",
    },
    {
        "Name": "bootstrap/stage1_err_oct_digit",
        "File": "tests/bootstrap/stage1_err_oct_digit.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_oct_digit.mtm:3:18: error: invalid octal literal",
    },
    {
        "Name": "bootstrap/stage1_err_sep_double",
        "File": "tests/bootstrap/stage1_err_sep_double.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_sep_double.mtm:3:18: error: invalid integer literal",
    },
    {
        "Name": "bootstrap/stage1_err_hex_lead_sep",
        "File": "tests/bootstrap/stage1_err_hex_lead_sep.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_hex_lead_sep.mtm:3:18: error: invalid hexadecimal literal",
    },
    {
        "Name": "bootstrap/stage1_err_hex_trail_sep",
        "File": "tests/bootstrap/stage1_err_hex_trail_sep.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_hex_trail_sep.mtm:3:18: error: invalid hexadecimal literal",
    },
    {
        "Name": "bootstrap/stage1_err_neg_prefixed",
        "File": "tests/bootstrap/stage1_err_neg_prefixed.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_neg_prefixed.mtm:3: error: '-' cannot prefix a hexadecimal, octal or binary literal",
    },
]

def main() -> int:
    compiler = tr.resolve_compiler()
    root = tr.REPO_ROOT
    res = tr.invoke_test_cases(TEST_CASES, compiler, root, "Bootstrap")
    return tr.emit_suite_result(res)


if __name__ == "__main__":
    raise SystemExit(main())
