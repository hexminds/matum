"""tests/borrow_b1_g2/test.py — ADR-0060 M3a (B1 + G1/G2) test suite."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "borrow_b1_g2/ok_const_unsafe_shadow",
        "File": "tests/borrow_b1_g2/ok_const_unsafe_shadow.mtm",
        "Type": "run",
        "ExpectOutput": "42",
    },
    {
        "Name": "borrow_b1_g2/err_b1_struct_ref",
        "File": "tests/borrow_b1_g2/err_b1_struct_ref.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be stored in struct field 'r'",
    },
    {
        "Name": "borrow_b1_g2/err_b1_struct_mref",
        "File": "tests/borrow_b1_g2/err_b1_struct_mref.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be stored in struct field 'mr'",
    },
    {
        "Name": "borrow_b1_g2/err_b1_global_ref",
        "File": "tests/borrow_b1_g2/err_b1_global_ref.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be used in global variable 'g_r'",
    },
    {
        "Name": "borrow_b1_g2/err_g2_read",
        "File": "tests/borrow_b1_g2/err_g2_read.mtm",
        "Type": "compile_error",
        "ExpectErrors": "access to mutable global 'g_val' requires unsafe block",
    },
    {
        "Name": "borrow_b1_g2/err_g2_write",
        "File": "tests/borrow_b1_g2/err_g2_write.mtm",
        "Type": "compile_error",
        "ExpectErrors": "access to mutable global 'g_val' requires unsafe block",
    },
    {
        "Name": "borrow_b1_g2/err_g2_address",
        "File": "tests/borrow_b1_g2/err_g2_address.mtm",
        "Type": "compile_error",
        "ExpectErrors": "access to mutable global 'g_val' requires unsafe block",
    },
    {
        "Name": "borrow_b1_g2/err_g2_borrow",
        "File": "tests/borrow_b1_g2/err_g2_borrow.mtm",
        "Type": "compile_error",
        "ExpectErrors": "access to mutable global 'g_val' requires unsafe block",
    },
    {
        "Name": "borrow_b1_g2/err_g2_borrow_mut",
        "File": "tests/borrow_b1_g2/err_g2_borrow_mut.mtm",
        "Type": "compile_error",
        "ExpectErrors": "access to mutable global 'g_val' requires unsafe block",
    },
    # 改前写法对照负例（锁住 M3a 迁移中遇到的 5 类真实模式）
    {
        "Name": "borrow_b1_g2/err_old_return_via_field",
        "File": "tests/borrow_b1_g2/err_old_return_via_field.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be stored in struct field 'r'",
    },
    {
        "Name": "borrow_b1_g2/err_old_global_struct_field",
        "File": "tests/borrow_b1_g2/err_old_global_struct_field.mtm",
        "Type": "compile_error",
        "ExpectErrors": "access to mutable global 'g_p' requires unsafe block",
    },
    {
        "Name": "borrow_b1_g2/err_old_global_array_index",
        "File": "tests/borrow_b1_g2/err_old_global_array_index.mtm",
        "Type": "compile_error",
        "ExpectErrors": "access to mutable global 'g_arr' requires unsafe block",
    },
    {
        "Name": "borrow_b1_g2/err_old_nonconst_global_literal",
        "File": "tests/borrow_b1_g2/err_old_nonconst_global_literal.mtm",
        "Type": "compile_error",
        "ExpectErrors": "access to mutable global 'g_hex' requires unsafe block",
    },
    {
        "Name": "borrow_b1_g2/err_old_helper_in_unsafe",
        "File": "tests/borrow_b1_g2/err_old_helper_in_unsafe.mtm",
        "Type": "compile_error",
        "ExpectErrors": "access to mutable global 'g_acc' requires unsafe block",
    },
]

if __name__ == "__main__":
    res = tr.invoke_test_cases(TEST_CASES, category="Borrow B1 and Global Isolation G1/G2 (ADR-0060 M3a)")
    tr.emit_suite_result(res)
