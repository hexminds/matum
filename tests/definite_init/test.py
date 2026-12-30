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
    {
        "Name": "definite_init/ok_m4a_maybe_uninit_layout",
        "File": "tests/definite_init/ok_m4a_maybe_uninit_layout.mtm",
        "Type": "run",
        "ExpectOutput": "8\n8\n8\n10\n20",
    },
    {
        "Name": "definite_init/ok_m4a_unsafe_addr_outparam",
        "File": "tests/definite_init/ok_m4a_unsafe_addr_outparam.mtm",
        "Type": "run",
        "ExpectOutput": "42\n16",
    },
    {
        "Name": "definite_init/ok_m4a_struct_all_fields",
        "File": "tests/definite_init/ok_m4a_struct_all_fields.mtm",
        "Type": "run",
        "ExpectOutput": "42",
    },
    {
        "Name": "definite_init/err_m4a_safe_addr_uninit_scalar",
        "File": "tests/definite_init/err_m4a_safe_addr_uninit_scalar.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot take address of uninitialized local variable 'x' outside unsafe block",
    },
    {
        "Name": "definite_init/err_m4a_safe_addr_uninit_struct",
        "File": "tests/definite_init/err_m4a_safe_addr_uninit_struct.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot take address of uninitialized local variable 's' outside unsafe block",
    },
    {
        "Name": "definite_init/err_m4a_struct_partial_read",
        "File": "tests/definite_init/err_m4a_struct_partial_read.mtm",
        "Type": "compile_error",
        "ExpectErrors": "use of uninitialized local variable 'p'",
    },
    {
        "Name": "definite_init/err_m4a_struct_uninit_field_read",
        "File": "tests/definite_init/err_m4a_struct_uninit_field_read.mtm",
        "Type": "compile_error",
        "ExpectErrors": "use of uninitialized local variable 'p'",
    },
]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category="Definite Initialization (ADR-0058)"))
