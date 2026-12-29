"""tests/linear/test.py — ADR-0059 linear resources test suite."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "linear/linear_basic",
        "File": "tests/linear/linear_basic.mtm",
        "Type": "run",
        "ExpectOutput": "76",
    },
    {
        "Name": "linear/err_struct_contagion",
        "File": "tests/linear/err_struct_contagion.mtm",
        "Type": "compile_error",
        "ExpectErrors": "struct 'Wrapper' contains linear field 'h' and must be declared linear",
    },
    {
        "Name": "linear/err_enum_contagion",
        "File": "tests/linear/err_enum_contagion.mtm",
        "Type": "compile_error",
        "ExpectErrors": "enum 'Holder' contains linear payload in variant 'Some' and must be declared linear",
    },
    {
        "Name": "linear/err_global_linear",
        "File": "tests/linear/err_global_linear.mtm",
        "Type": "compile_error",
        "ExpectErrors": "global variable 'g_h' cannot have linear type",
    },
    {
        "Name": "linear/err_leak_scope_exit",
        "File": "tests/linear/err_leak_scope_exit.mtm",
        "Type": "compile_error",
        "ExpectErrors": "linear variable 'h' is not consumed before scope exit",
    },
    {
        "Name": "linear/err_use_after_move",
        "File": "tests/linear/err_use_after_move.mtm",
        "Type": "compile_error",
        "ExpectErrors": "use of consumed linear variable 'h'",
    },
    {
        "Name": "linear/err_overwrite_unconsumed",
        "File": "tests/linear/err_overwrite_unconsumed.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot overwrite unconsumed linear variable 'h'",
    },
    {
        "Name": "linear/err_branch_inconsistent",
        "File": "tests/linear/err_branch_inconsistent.mtm",
        "Type": "compile_error",
        "ExpectErrors": "linear variable 'h' has inconsistent consumption state across branches",
    },
    {
        "Name": "linear/err_loop_consume_outer",
        "File": "tests/linear/err_loop_consume_outer.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot consume outer linear variable 'h' inside loop",
    },
    {
        "Name": "linear/err_double_defer_consume",
        "File": "tests/linear/err_double_defer_consume.mtm",
        "Type": "compile_error",
        "ExpectErrors": "linear variable 'h' is already consumed by defer",
    },
    {
        "Name": "linear/err_into_raw_outside_unsafe",
        "File": "tests/linear/err_into_raw_outside_unsafe.mtm",
        "Type": "compile_error",
        "ExpectErrors": "'linear_into_raw' requires an unsafe block or function",
    },
]

if __name__ == "__main__":
    res = tr.invoke_test_cases(TEST_CASES, category="Linear Resources (ADR-0059)")
    tr.emit_suite_result(res)
