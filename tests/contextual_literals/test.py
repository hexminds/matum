"""tests/contextual_literals/test.py — ADR-0079 / CM-21 S1 tests."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "contextual_literals/test_contextual_ok",
        "File": "tests/contextual_literals/test_contextual_ok.mtm",
        "Type": "run",
        "ExpectOutput": "",
        "ExpectExit": 42,
    },
    {
        "Name": "contextual_literals/test_boundaries_ok",
        "File": "tests/contextual_literals/test_boundaries_ok.mtm",
        "Type": "run",
        "ExpectOutput": "",
        "ExpectExit": 0,
    },
    {
        "Name": "contextual_literals/err_u8_overflow",
        "File": "tests/contextual_literals/err_u8_overflow.mtm",
        "Type": "compile_error",
        "ExpectErrors": "integer literal out of range for 'u8'",
    },
    {
        "Name": "contextual_literals/err_u8_negative",
        "File": "tests/contextual_literals/err_u8_negative.mtm",
        "Type": "compile_error",
        "ExpectErrors": "integer literal out of range for 'u8'",
    },
    {
        "Name": "contextual_literals/err_i8_overflow",
        "File": "tests/contextual_literals/err_i8_overflow.mtm",
        "Type": "compile_error",
        "ExpectErrors": "integer literal out of range for 'i8'",
    },
    {
        "Name": "contextual_literals/err_i8_underflow",
        "File": "tests/contextual_literals/err_i8_underflow.mtm",
        "Type": "compile_error",
        "ExpectErrors": "integer literal out of range for 'i8'",
    },
    {
        "Name": "contextual_literals/err_overload_ambiguous",
        "File": "tests/contextual_literals/err_overload_ambiguous.mtm",
        "Type": "compile_error",
        "ExpectErrors": "ambiguous call to overloaded function 'foo' for integer literal",
    },
    {
        "Name": "contextual_literals/test_overload_cast_ok",
        "File": "tests/contextual_literals/test_overload_cast_ok.mtm",
        "Type": "run",
        "ExpectOutput": "",
        "ExpectExit": 7,
    },
    {
        "Name": "contextual_literals/test_overload_unique_fit",
        "File": "tests/contextual_literals/test_overload_unique_fit.mtm",
        "Type": "run",
        "ExpectOutput": "",
        "ExpectExit": 2,
    },
]


if __name__ == "__main__":
    res = tr.invoke_test_cases(TEST_CASES, category="contextual_literals")
    tr.emit_suite_result(res)
