"""tests/range/test.py — ADR-0069 / TC-0287: Range(T) and RangeInclusive(T) (NP-14)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {"Name": "range/basic_range", "File": "tests/range/basic_range.mtm", "Type": "run", "ExpectOutput": "8\n10\n0\n3\n7", "ExpectExit": 0},
    {"Name": "range/range_inclusive", "File": "tests/range/range_inclusive.mtm", "Type": "run", "ExpectOutput": "8\n15\n0\n255", "ExpectExit": 0},
    {"Name": "range/range_types", "File": "tests/range/range_types.mtm", "Type": "run", "ExpectOutput": "2\n10\n2\n8\n16\n1", "ExpectExit": 0},
    {"Name": "range/err_mismatch_types", "File": "tests/range/err_mismatch_types.mtm", "Type": "compile_error", "ExpectErrors": "range endpoints must have matching types"},
    {"Name": "range/err_non_int", "File": "tests/range/err_non_int.mtm", "Type": "compile_error", "ExpectErrors": "range endpoints must be integer types"},
    {"Name": "range/err_bool_endpoint", "File": "tests/range/err_bool_endpoint.mtm", "Type": "compile_error", "ExpectErrors": "range endpoints must be integer types"},
    {"Name": "range/err_chained_range", "File": "tests/range/err_chained_range.mtm", "Type": "compile_error", "ExpectErrors": "chained range expressions are not allowed"},
]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Range")
    tr.emit_suite_result(res)
