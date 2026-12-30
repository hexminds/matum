"""tests/ir_ssa/test.py — migrated from tests/ir_ssa/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectSsa': ['@main', 'block', 'br', 'jump', 'ret'],
  'Name': 'ir_ssa/test_ssa_probe',
  'File': 'tests/ir_ssa/test_ssa_probe.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'block0', 'br', 'jump', 'ret'],
  'Name': 'ir_ssa/test_ssa_real_if',
  'File': 'tests/ir_ssa/test_ssa_real_if.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', '-> f64', 'block0', 'br', 'ret', 'cast', 'f+'],
  'Name': 'ir_ssa/test_ssa_scalar_float',
  'File': 'tests/ir_ssa/test_ssa_scalar_float.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'lea', 'load_ind', 'ptr_add', 'br', 'ret'],
  'Name': 'ir_ssa/test_ssa_ptr',
  'File': 'tests/ir_ssa/test_ssa_ptr.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'call', 'ret'],
  'Name': 'ir_ssa/test_ssa_call',
  'File': 'tests/ir_ssa/test_ssa_call.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'block', 'br', 'jump', 'ret'],
  'Name': 'ir_ssa/test_ssa_loop',
  'File': 'tests/ir_ssa/test_ssa_loop.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'br', 'jump', 'ret'],
  'Name': 'ir_ssa/test_ssa_shortcircuit',
  'File': 'tests/ir_ssa/test_ssa_shortcircuit.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'store_arr', 'load_arr', 'elem_addr', 'load_ind', 'ret'],
  'Name': 'ir_ssa/test_ssa_array',
  'File': 'tests/ir_ssa/test_ssa_array.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'add_imm', 'store_ind', 'load_ind', 'lea', 'ret'],
  'Name': 'ir_ssa/test_ssa_struct_field',
  'File': 'tests/ir_ssa/test_ssa_struct_field.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'struct_copy', 'add_imm', 'store_ind', 'ret'],
  'Name': 'ir_ssa/test_ssa_struct_copy',
  'File': 'tests/ir_ssa/test_ssa_struct_copy.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'store_arr', 'load_arr', 'add_imm', 'block', 'br', 'jump', 'ret'],
  'Name': 'ir_ssa/test_ssa_agg_flow',
  'File': 'tests/ir_ssa/test_ssa_agg_flow.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'hello', 'str_len', 'str_slice', 'ret'],
  'Name': 'ir_ssa/test_ssa_string',
  'File': 'tests/ir_ssa/test_ssa_string.mtm',
  'Type': 'ssa_expect'},
 {'ExpectErrors': 'test_ssa_new_delete.mtm:8: error: new/delete are removed; use explicit '
                  'Allocator (alloc_raw/free_raw or Arena)',
  'Name': 'ir_ssa/test_ssa_new_delete',
  'File': 'tests/ir_ssa/test_ssa_new_delete.mtm',
  'Type': 'compile_error'},
 {'ExpectSsa': ['@main',
                'load_ind.atomic',
                'store_ind.atomic',
                'load_ind.volatile',
                'store_ind.volatile',
                'atomic_fetch_add',
                'atomic_exchange',
                'atomic_compare_exchange',
                'fence',
                'ret'],
  'Name': 'ir_ssa/test_ssa_atomic_volatile',
  'File': 'tests/ir_ssa/test_ssa_atomic_volatile.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@pick', 'block', 'br', 'jump', 'ret', '@main'],
  'Name': 'ir_ssa/test_ssa_branch_local',
  'File': 'tests/ir_ssa/test_ssa_branch_local.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['=== IR (SSA OPT) ===',
                '@fold_and_dce',
                'ret 42',
                'load_ind.volatile',
                'load_ind.atomic',
                'call @side_effect',
                '@guard_div_zero',
                '/ 1, 0'],
  'ForbidSsa': ['ret 999', 'dead1', 'dead2'],
  'SsaFlag': '--ssa-opt',
  'Name': 'ir_ssa/test_ssa_constfold_dce',
  'File': 'tests/ir_ssa/test_ssa_constfold_dce.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['=== IR (SSA OPT) ===',
                '@call_inlined_const',
                'ret 42',
                '@call_leaf_volatile',
                'load_ind.volatile',
                '@call_multi_block',
                'call @multi_block',
                'call @self_rec'],
  'ForbidSsa': ['call @add_one', 'call @leaf_volatile_read'],
  'SsaFlag': '--ssa-opt',
  'Name': 'ir_ssa/test_ssa_inline',
  'File': 'tests/ir_ssa/test_ssa_inline.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['=== SSA REGALLOC (abstract) ===',
                '@test_live_and_call',
                '-> r0',
                '(crosses_call)',
                '@test_float_reg',
                '-> fr0',
                '@test_spill_pressure',
                '-> spill0'],
  'ForbidSsa': ['rax', 'rbx', 'xmm0'],
  'SsaFlag': '--ssa-regalloc',
  'Name': 'ir_ssa/test_ssa_regalloc',
  'File': 'tests/ir_ssa/test_ssa_regalloc.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['=== SSA REGALLOC (x64 ',
                '@test_leaf_caller_saved',
                '(caller-saved)',
                '@test_gp_crosses_call',
                'save: r12',
                'r12 (callee-saved) [crosses_call]',
                '@test_fp_crosses_call',
                '@test_spill_frame',
                '[rbp - 8] (spill)'],
  'SsaFlag': '--ssa-x64-regalloc',
  'Name': 'ir_ssa/test_ssa_x64_regalloc',
  'File': 'tests/ir_ssa/test_ssa_x64_regalloc.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['=== SSA STATS (x64 ',
                '@folded_branch',
                'blocks=',
                'instrs=',
                'spill_frame=',
                'TOTAL funcs='],
  'SsaFlag': '--ssa-stats',
  'Name': 'ir_ssa/test_ssa_stats',
  'File': 'tests/ir_ssa/test_ssa_stats.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['=== IR (SSA LOWERED) ===',
                'meta globals=',
                'strings=',
                'func @branch_and_call from_input=1',
                'jz L',
                'jmp L',
                'call @branch_and_call args=1',
                'func @main from_input=1'],
  'SsaFlag': '--ssa-lower',
  'Name': 'ir_ssa/test_ssa_lower',
  'File': 'tests/ir_ssa/test_ssa_lower.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'load g_base', 'call @pick', 'ret'],
  'Name': 'ir_ssa/test_ssa_global_and_overload',
  'File': 'tests/ir_ssa/test_ssa_global_and_overload.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['=== IR (SSA OPT) ===',
                'func @accum_twice(dst: mut ref(i32) [noalias], src: ref(i32)) -> i32',
                'load_ind.noalias dst',
                'store_ind.noalias dst',
                'func @copy_raw(dst: pointer(i32), src: pointer(i32)) -> i32',
                'func @publish_flag(data: pointer(i32), ready: pointer(i32)) -> i32',
                'store_ind.volatile data',
                'fence',
                'store_ind.atomic ready',
                'load_ind.volatile data'],
  'SsaFlag': '--ssa-opt',
  'Name': 'ir_ssa/test_ssa_noalias',
  'File': 'tests/ir_ssa/test_ssa_noalias.mtm',
  'Type': 'ssa_expect'}]

if __name__ == "__main__":
    import os
    import subprocess
    import tempfile

    comp = tr.resolve_compiler()
    if "l2_stage" in Path(comp).name.lower():
        print("[skip] ir_ssa 套件断言 C11 前端 --ssa 转储（自举前端不实现 --ssa，见 05-high-level-design.md §3）")
        tr.emit_suite_result({"Passed": 0, "Failed": 0, "Total": 0, "Results": []})
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category='Block-Argument SSA IR')
    # TC-0249 / NP-11 S4b & TC-0250 / NP-11 S4c & TC-0253 / NP-11 S4d:
    # end-to-end compile, link, and execute via --ssa-codegen
    for e2e_name, e2e_rel, expected_rc, expected_out in [
        ("ir_ssa/test_ssa_codegen_e2e", "tests/ir_ssa/test_ssa_codegen.mtm", 42, None),
        ("ir_ssa/test_ssa_global_and_overload_e2e",
         "tests/ir_ssa/test_ssa_global_and_overload.mtm", 42, None),
        ("ir_ssa/test_ssa_codegen_hello", "tests/basics/HelloWorld.mtm", 0, "Hello, World!\n"),
        ("ir_ssa/test_ssa_codegen_arrays", "tests/arrays/test_arrays.mtm", 0,
         "10\n50\n150\n65\n66\n67\n"),
        ("ir_ssa/test_ssa_codegen_overloads", "tests/functions/test_overloads.mtm", 0,
         "42\n3\nstring overload"),
        ("ir_ssa/test_ssa_codegen_fp_return_pointer",
         "tests/functions/test_fp_return_pointer.mtm", 0, "65\n66\n"),
        ("ir_ssa/test_ssa_codegen_pointer", "tests/arrays/test_pointer.mtm", 0,
         "7\n42\n43\n20\n10\n20\n30\n2\n10\n10\n1\n9\n"),
        ("ir_ssa/test_ssa_codegen_string", "tests/strings/test_string.mtm", 0,
         "3\n98\n1\n0\nabc\nbc\n"),
        ("ir_ssa/test_ssa_codegen_defer_lifo", "tests/defer/lifo_and_return.mtm", 0,
         "10\n21\n42\n321\n"),
        ("ir_ssa/test_ssa_codegen_class_struct_by_value",
         "tests/class/test_class_struct_by_value.mtm", 0, "6\n7\n67\n11\n12\n16\n27\n"),
        ("ir_ssa/test_ssa_codegen_i64", "tests/datatypes/integer/test_i64.mtm", 0,
         "0\n100000\n-1\n-50000\n42\n300000\n10000\n"),
        ("ir_ssa/test_ssa_codegen_u32_print", "tests/datatypes/integer/test_u32_print.mtm", 0,
         "0\n2147483647\n3000000000\n4294967295\n705032704\n4294967295\n3000000000\n"),
        ("ir_ssa/test_ssa_codegen_float_int_assign",
         "tests/datatypes/float/test_float_int_assign.mtm", 0, "2\n-3\n-56\n7\n5\n-6\n9\n4\n3\n"),
        ("ir_ssa/test_ssa_codegen_float_conversion",
         "tests/datatypes/float/test_float_conversion.mtm", 0, "1\n" * 15),
        ("ir_ssa/test_ssa_codegen_alloc_layer_vec",
         "tests/allocator/test_alloc_layer_vec.mtm", 0, "7\n9\n16\n12\n16\n1\n20\n"),
        ("ir_ssa/test_ssa_codegen_panic_default",
         "tests/panic/panic_default.mtm", 101, "before\n"),
        ("ir_ssa/test_ssa_codegen_inline_asm",
         "tests/asm/inline_asm.mtm", 0, "1234\n1235\n"),
        ("ir_ssa/test_ssa_codegen_sys_time",
         "tests/std_sys/sys_time.mtm", 0, "1\n1\n0\n1\n1\n0\n5\n5\n"),
    ]:
        e2e_src = ROOT / e2e_rel
        e2e_ok = False
        e2e_err = ""
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
            stem = Path(e2e_rel).stem
            exe = Path(tmpdir) / (f"{stem}.exe" if os.name == "nt" else stem)
            c = subprocess.run([comp, "--ssa-codegen", "-o", str(exe), str(e2e_src)],
                               capture_output=True, text=True)
            if c.returncode != 0:
                e2e_err = f"compile rc={c.returncode}: {(c.stderr or c.stdout).strip()[:200]}"
            else:
                r = subprocess.run([str(exe)], capture_output=True, text=True)
                if r.returncode != expected_rc:
                    e2e_err = f"run rc={r.returncode} (expected {expected_rc})"
                elif expected_out is not None and r.stdout != expected_out:
                    e2e_err = f"stdout {r.stdout!r} != {expected_out!r}"
                else:
                    e2e_ok = True
        res["Total"] = res.get("Total", 0) + 1
        if e2e_ok:
            res["Passed"] = res.get("Passed", 0) + 1
            res.setdefault("Results", []).append({"Name": e2e_name, "Status": "PASS"})
        else:
            res["Failed"] = res.get("Failed", 0) + 1
            res.setdefault("Results", []).append({"Name": e2e_name, "Status": "FAIL", "Detail": e2e_err})
    tr.emit_suite_result(res)
