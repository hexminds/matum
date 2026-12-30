"""tests/borrow_xor/test.py — ADR-0060 M3b-1 (Polonius CFG/loan + base XOR) test suite."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "borrow_xor/ok_ex1_sequential_release",
        "File": "tests/borrow_xor/ok_ex1_sequential_release.mtm",
        "Type": "run",
        "ExpectOutput": "7\n42",
    },
    {
        "Name": "borrow_xor/ok_ex2_lookup_then_mutate",
        "File": "tests/borrow_xor/ok_ex2_lookup_then_mutate.mtm",
        "Type": "run",
        "ExpectOutput": "10\n25",
    },
    {
        "Name": "borrow_xor/ok_ex3_cond_return_else_mutate",
        "File": "tests/borrow_xor/ok_ex3_cond_return_else_mutate.mtm",
        "Type": "run",
        "ExpectOutput": "10\n20",
    },
    {
        "Name": "borrow_xor/ok_multi_shared_and_read",
        "File": "tests/borrow_xor/ok_multi_shared_and_read.mtm",
        "Type": "run",
        "ExpectOutput": "21",
    },
    {
        "Name": "borrow_xor/ok_rebind_releases_old",
        "File": "tests/borrow_xor/ok_rebind_releases_old.mtm",
        "Type": "run",
        "ExpectOutput": "1\n20\n2",
    },
    {
        "Name": "borrow_xor/ok_unsafe_raw_ptr",
        "File": "tests/borrow_xor/ok_unsafe_raw_ptr.mtm",
        "Type": "run",
        "ExpectOutput": "99",
    },
    {
        "Name": "borrow_xor/err_mut_while_shared",
        "File": "tests/borrow_xor/err_mut_while_shared.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot mutably borrow 'x' while it is already borrowed",
    },
    {
        "Name": "borrow_xor/err_mut_while_mut",
        "File": "tests/borrow_xor/err_mut_while_mut.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot mutably borrow 'x' while it is already borrowed",
    },
    {
        "Name": "borrow_xor/err_shared_while_mut",
        "File": "tests/borrow_xor/err_shared_while_mut.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot immutably borrow 'x' while it is mutably borrowed",
    },
    {
        "Name": "borrow_xor/err_read_while_mut",
        "File": "tests/borrow_xor/err_read_while_mut.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot access 'x' while it is mutably borrowed",
    },
    {
        "Name": "borrow_xor/err_assign_while_shared",
        "File": "tests/borrow_xor/err_assign_while_shared.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot assign to 'x' while it is borrowed",
    },
    {
        "Name": "borrow_xor/err_assign_while_mut",
        "File": "tests/borrow_xor/err_assign_while_mut.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot assign to 'x' while it is borrowed",
    },
    {
        "Name": "borrow_xor/err_subset_assign_while_shared",
        "File": "tests/borrow_xor/err_subset_assign_while_shared.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot assign to 'x' while it is borrowed",
    },
    {
        "Name": "borrow_xor/err_subset_mut_while_mut",
        "File": "tests/borrow_xor/err_subset_mut_while_mut.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot mutably borrow 'x' while it is already borrowed",
    },
    {
        "Name": "borrow_xor/err_ex3_use_after_else_mutate",
        "File": "tests/borrow_xor/err_ex3_use_after_else_mutate.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot assign to 'x' while it is borrowed",
    },
    # M3b-2: disjoint fields, linear freeze, call aliasing, R1
    {
        "Name": "borrow_xor/ok_disjoint_fields",
        "File": "tests/borrow_xor/ok_disjoint_fields.mtm",
        "Type": "run",
        "ExpectOutput": "10\n20",
    },
    {
        "Name": "borrow_xor/ok_r1_id_ref_non_conflict",
        "File": "tests/borrow_xor/ok_r1_id_ref_non_conflict.mtm",
        "Type": "run",
        "ExpectOutput": "7\n20",
    },
    {
        "Name": "borrow_xor/err_overlap_struct_and_field",
        "File": "tests/borrow_xor/err_overlap_struct_and_field.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot mutably borrow 's' while it is already borrowed",
    },
    {
        "Name": "borrow_xor/err_overlap_array_index",
        "File": "tests/borrow_xor/err_overlap_array_index.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot mutably borrow 'a' while it is already borrowed",
    },
    {
        "Name": "borrow_xor/err_consume_linear_while_borrowed",
        "File": "tests/borrow_xor/err_consume_linear_while_borrowed.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot consume linear variable 'h' while it is borrowed",
    },
    {
        "Name": "borrow_xor/err_call_arg_alias_mut_shared",
        "File": "tests/borrow_xor/err_call_arg_alias_mut_shared.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot immutably borrow 'x' while it is mutably borrowed",
    },
    {
        "Name": "borrow_xor/err_call_arg_alias_mut_mut",
        "File": "tests/borrow_xor/err_call_arg_alias_mut_mut.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot mutably borrow 's' while it is already borrowed",
    },
    {
        "Name": "borrow_xor/err_r1_no_ref_param",
        "File": "tests/borrow_xor/err_r1_no_ref_param.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot return reference without an input reference parameter",
    },
    {
        "Name": "borrow_xor/err_r1_call_uaf_mutate",
        "File": "tests/borrow_xor/err_r1_call_uaf_mutate.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot assign to 'x' while it is borrowed",
    },
    # M3c: Slice/Str built-in non-escaping views (B1/R1) & RawSlice/RawStr
    {
        "Name": "borrow_xor/ok_m3c_raw_views_in_struct",
        "File": "tests/borrow_xor/ok_m3c_raw_views_in_struct.mtm",
        "Type": "run",
        "ExpectOutput": "11\n3\n5\n7",
    },
    {
        "Name": "borrow_xor/ok_m3c_view_local_and_param",
        "File": "tests/borrow_xor/ok_m3c_view_local_and_param.mtm",
        "Type": "run",
        "ExpectOutput": "4\n9\n6",
    },
    {
        "Name": "borrow_xor/err_m3c_b1_struct_slice",
        "File": "tests/borrow_xor/err_m3c_b1_struct_slice.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be stored in struct field 's'",
    },
    {
        "Name": "borrow_xor/err_m3c_b1_struct_slice_generic",
        "File": "tests/borrow_xor/err_m3c_b1_struct_slice_generic.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be stored in struct field 's'",
    },
    {
        "Name": "borrow_xor/err_m3c_b1_struct_str",
        "File": "tests/borrow_xor/err_m3c_b1_struct_str.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be stored in struct field 's'",
    },
    {
        "Name": "borrow_xor/err_m3c_b1_global_slice",
        "File": "tests/borrow_xor/err_m3c_b1_global_slice.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be used in global variable 'g_sl'",
    },
    {
        "Name": "borrow_xor/err_m3c_b1_global_str",
        "File": "tests/borrow_xor/err_m3c_b1_global_str.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be used in global variable 'g_s'",
    },
    {
        "Name": "borrow_xor/err_m3c_r1_safe_return_str",
        "File": "tests/borrow_xor/err_m3c_r1_safe_return_str.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot return reference without an input reference parameter",
    },
    {
        "Name": "borrow_xor/err_m3c_r1_safe_return_slice",
        "File": "tests/borrow_xor/err_m3c_r1_safe_return_slice.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot return reference without an input reference parameter",
    },
]

if __name__ == "__main__":
    res = tr.invoke_test_cases(TEST_CASES, category="Borrow XOR Exclusivity (ADR-0060 M3b-1)")
    tr.emit_suite_result(res)
