"""tests/cstr/test.py — ADR-0079 / CM-21 S2 tests."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "cstr/test_cstr_layout_ok",
        "File": "tests/cstr/test_cstr_layout_ok.mtm",
        "Type": "run",
        "ExpectOutput": "",
        "ExpectExit": 0,
    },
    {
        "Name": "cstr/test_cstr_abi_ok",
        "File": "tests/cstr/test_cstr_abi_ok.mtm",
        "Type": "run",
        "ExpectOutput": "",
        "ExpectExit": 42,
    },
    {
        "Name": "cstr/err_cstr_embedded_nul_esc",
        "File": "tests/cstr/err_cstr_embedded_nul_esc.mtm",
        "Type": "compile_error",
        "ExpectErrors": "c-string literal cannot contain embedded NUL byte",
    },
    {
        "Name": "cstr/err_cstr_embedded_nul_unicode",
        "File": "tests/cstr/err_cstr_embedded_nul_unicode.mtm",
        "Type": "compile_error",
        "ExpectErrors": "c-string literal cannot contain embedded NUL byte",
    },
    {
        "Name": "cstr/err_cstr_to_str",
        "File": "tests/cstr/err_cstr_to_str.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot implicitly convert 'cstr' to string type",
    },
    {
        "Name": "cstr/err_str_to_cstr",
        "File": "tests/cstr/err_str_to_cstr.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot implicitly convert string type to 'cstr'",
    },
    {
        "Name": "cstr/err_cstr_from_ptr_safe",
        "File": "tests/cstr/err_cstr_from_ptr_safe.mtm",
        "Type": "compile_error",
        "ExpectErrors": "'cstr::from_ptr' requires an unsafe block or function",
    },
]


if __name__ == "__main__":
    res = tr.invoke_test_cases(TEST_CASES, category="cstr")
    tr.emit_suite_result(res)
