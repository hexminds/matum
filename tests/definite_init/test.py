"""tests/definite_init/test.py — ADR-0058 definite initialization test suite."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "definite_init/branch_init",
        "File": "tests/definite_init/branch_init.mtm",
        "Type": "run",
        "ExpectOutput": "10\n20\n7\n30\n41\n42\n7",
    },
    {
        "Name": "definite_init/err_scalar_uninit",
        "File": "tests/definite_init/err_scalar_uninit.mtm",
        "Type": "compile_error",
        "ExpectErrors": "use of uninitialized local variable 'x'",
    },
    {
        "Name": "definite_init/err_branch_partial",
        "File": "tests/definite_init/err_branch_partial.mtm",
        "Type": "compile_error",
        "ExpectErrors": "use of uninitialized local variable 'x'",
    },
    {
        "Name": "definite_init/err_while_uninit",
        "File": "tests/definite_init/err_while_uninit.mtm",
        "Type": "compile_error",
        "ExpectErrors": "use of uninitialized local variable 'x'",
    },
    {
        "Name": "definite_init/err_borrow_uninit",
        "File": "tests/definite_init/err_borrow_uninit.mtm",
        "Type": "compile_error",
        "ExpectErrors": "use of uninitialized local variable 'x'",
    },
    {
        "Name": "definite_init/err_agg_whole_read",
        "File": "tests/definite_init/err_agg_whole_read.mtm",
        "Type": "compile_error",
        "ExpectErrors": "use of uninitialized local variable 'p'",
    },
]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category="Definite Initialization (ADR-0058)"))
