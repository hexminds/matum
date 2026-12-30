"""tests/union/test.py — ADR-0068 / TC-0286: native untagged union type (NP-14)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {"Name": "union/basic_union", "File": "tests/union/basic_union.mtm", "Type": "run", "ExpectOutput": "sz=4\nal=4\noff_i=0\noff_f=0\nval=42", "ExpectExit": 0},
    {"Name": "union/union_layout", "File": "tests/union/union_layout.mtm", "Type": "run", "ExpectOutput": "reg=8\n8\npack=4\n1\nal16=16\n16\nlo=7", "ExpectExit": 0},
    {"Name": "union/union_generic", "File": "tests/union/union_generic.mtm", "Type": "run", "ExpectOutput": "sz=8\nv=99", "ExpectExit": 0},
    {"Name": "union/err_safe_read", "File": "tests/union/err_safe_read.mtm", "Type": "compile_error", "ExpectErrors": "reading union field 'a' requires an unsafe block or function"},
    {"Name": "union/err_empty_union", "File": "tests/union/err_empty_union.mtm", "Type": "compile_error", "ExpectErrors": "union 'Empty' must have at least one field"},
    {"Name": "union/err_string_field", "File": "tests/union/err_string_field.mtm", "Type": "compile_error", "ExpectErrors": "union field 's' cannot have type 'String'"},
    {"Name": "union/err_linear_field", "File": "tests/union/err_linear_field.mtm", "Type": "compile_error", "ExpectErrors": "union field 'h' cannot have linear type"},
    {"Name": "union/err_never_field", "File": "tests/union/err_never_field.mtm", "Type": "compile_error", "ExpectErrors": "union field 'n' cannot have type 'never'"},
    {"Name": "union/err_ref_field", "File": "tests/union/err_ref_field.mtm", "Type": "compile_error", "ExpectErrors": "union field 'r' cannot have reference type"},
    {"Name": "union/err_generic_string", "File": "tests/union/err_generic_string.mtm", "Type": "compile_error", "ExpectErrors": "union field 'val' cannot have type 'String'"},
]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Union")
    tr.emit_suite_result(res)
