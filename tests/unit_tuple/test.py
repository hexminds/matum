"""tests/unit_tuple/test.py — ADR-0066 unit type () and tuple (A, B, ...) tests."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "unit_tuple/test_unit_basic",
        "File": "tests/unit_tuple/test_unit_basic.mtm",
        "Type": "run",
        "ExpectOutput": "0\n1\n42",
    },
    {
        "Name": "unit_tuple/test_unit_return",
        "File": "tests/unit_tuple/test_unit_return.mtm",
        "Type": "run",
        "ExpectOutput": "1\n2\n3\n4",
    },
    {
        "Name": "unit_tuple/test_unit_result_option",
        "File": "tests/unit_tuple/test_unit_result_option.mtm",
        "Type": "run",
        "ExpectOutput": "10\n-1\n20\n30",
    },
    {
        "Name": "unit_tuple/err_void_var",
        "File": "tests/unit_tuple/err_void_var.mtm",
        "Type": "compile_error",
        "ExpectErrors": "void cannot be used as a variable type",
    },
]


if __name__ == "__main__":
    res = tr.invoke_test_cases(TEST_CASES, category="UnitTuple")
    tr.emit_suite_result(res)
