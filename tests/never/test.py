"""tests/never/test.py — ADR-0067 / TC-0285: never bottom type (NP-14)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {"Name": "never/basic_never_fn", "File": "tests/never/basic_never_fn.mtm", "Type": "run", "ExpectOutput": "sz=0\nval=42", "ExpectExit": 0},
    {"Name": "never/match_with_panic_ok", "File": "tests/never/match_with_panic_ok.mtm", "Type": "run", "ExpectOutput": "77", "ExpectExit": 0},
    {"Name": "never/match_with_panic_err", "File": "tests/never/match_with_panic_err.mtm", "Type": "run", "ExpectOutput": "panic: boom", "ExpectExit": 101},
    {"Name": "never/never_in_result", "File": "tests/never/never_in_result.mtm", "Type": "run", "ExpectOutput": "42", "ExpectExit": 0},
    {"Name": "never/err_explicit_return", "File": "tests/never/err_explicit_return.mtm", "Type": "compile_error", "ExpectErrors": "function returning 'never' must not return"},
    {"Name": "never/err_fallthrough", "File": "tests/never/err_fallthrough.mtm", "Type": "compile_error", "ExpectErrors": "function returning 'never' may return"},
    {"Name": "never/err_coerce_int", "File": "tests/never/err_coerce_int.mtm", "Type": "compile_error", "ExpectErrors": "function returning 'never' must not return"},
    {"Name": "never/err_struct_field", "File": "tests/never/err_struct_field.mtm", "Type": "compile_error", "ExpectErrors": "struct field cannot have type 'never'"},
    {"Name": "never/err_panic_handler_void", "File": "tests/never/err_panic_handler_void.mtm", "Type": "compile_error", "ExpectErrors": "must take exactly one String parameter and return never"},
]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Never")
    tr.emit_suite_result(res)
