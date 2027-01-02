"""tests/ir_ssa/test.py — migrated from tests/ir_ssa/test.ps1 (TC-0181)."""
import re
import shutil
import struct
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
 {'ExpectSsa': ['@main', 'ptr_add', 'ptr_sub', 'ptr_diff', 'lea add_ten', 'ret'],
  'Name': 'ir_ssa/test_ssa_ptr_sub_diff_fnptr',
  'File': 'tests/ir_ssa/test_ssa_ptr_sub_diff_fnptr.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'lea', 'add_imm', 'store_ind', 'load_ind', 'struct_copy', 'ret'],
  'Name': 'ir_ssa/test_ssa_tuple_range',
  'File': 'tests/ir_ssa/test_ssa_tuple_range.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'store_arr', 'load_arr', 'ret'],
  'Name': 'ir_ssa/test_ssa_arr_unchecked',
  'File': 'tests/ir_ssa/test_ssa_arr_unchecked.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'panic_default', 'trap'],
  'Name': 'ir_ssa/test_ssa_panic',
  'File': 'tests/ir_ssa/test_ssa_panic.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@main', 'lea', 'zero_mem', 'add_imm', 'store_ind', 'struct_copy', 'ret'],
  'Name': 'ir_ssa/test_ssa_enum_construct',
  'File': 'tests/ir_ssa/test_ssa_enum_construct.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@make_ok', '__sret', 'lea', 'zero_mem', 'add_imm', 'store_ind', 'struct_copy', 'ret'],
  'Name': 'ir_ssa/test_ssa_sret_return',
  'File': 'tests/ir_ssa/test_ssa_sret_return.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@inc_ok', '__sret', 'br', 'struct_copy', 'load_ind', 'store_ind', 'ret'],
  'Name': 'ir_ssa/test_ssa_question',
  'File': 'tests/ir_ssa/test_ssa_question.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['@eval_res', 'load_ind', 'add_imm', 'br', 'jump block1(%t', 'match_res', 'ret'],
  'Name': 'ir_ssa/test_ssa_match',
  'File': 'tests/ir_ssa/test_ssa_match.mtm',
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
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['func @sum_arr ',
                'bounds_checks_before=2 bounds_checks_after=0 bounds_checks_removed=2',
                'func @sum_pair ',
                'bounds_checks_before=2 bounds_checks_after=1 bounds_checks_removed=1',
                'func @const_prop_read ',
                'bounds_checks_before=1 bounds_checks_after=0 bounds_checks_removed=1',
                'func @read_at ',
                'bounds_checks_before=1 bounds_checks_after=1 bounds_checks_removed=0',
                'func @accum_twice ',
                'noalias_values=1 bounds_checks_before=0 bounds_checks_after=0 bounds_checks_removed=0'],
  'SsaFlag': '--ssa-stats',
  'Name': 'ir_ssa/test_ssa_bounds_elim_stats',
  'File': 'tests/ir_ssa/test_ssa_bounds_elim.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['func @slice_roundtrip',
                'bounds_check ',
                'ptr_add ',
                'store_ind ',
                'load_ind '],
  'ForbidSsa': ['incomplete'],
  'SsaFlag': '--ssa',
  'Name': 'ir_ssa/test_ssa_slice_bounds_ssa',
  'File': 'tests/ir_ssa/test_ssa_slice_bounds.mtm',
  'Type': 'ssa_expect'},
 {'ExpectSsa': ['func @slice_roundtrip ',
                'bounds_checks_before=2 bounds_checks_after=2 bounds_checks_removed=0'],
  'SsaFlag': '--ssa-stats',
  'Name': 'ir_ssa/test_ssa_slice_bounds_stats',
  'File': 'tests/ir_ssa/test_ssa_slice_bounds.mtm',
  'Type': 'ssa_expect'}]

if __name__ == "__main__":
    import os
    import subprocess
    import tempfile

    comp = tr.resolve_compiler()
    if tr.is_self_hosted_compiler(comp):
        print("[skip] ir_ssa 套件断言 C11 前端 --ssa 转储（自举前端不实现 --ssa，见 05-high-level-design.md §3）")
        tr.emit_suite_result({"Passed": 0, "Failed": 0, "Total": 0, "Results": []})
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category='Block-Argument SSA IR')
    # TC-0249 / NP-11 S4b & TC-0250 / NP-11 S4c & TC-0253 / NP-11 S4d:
    # end-to-end compile, link, and execute via --ssa-codegen
    for e2e_name, e2e_rel, expected_rc, expected_out in [
        ("ir_ssa/test_ssa_codegen_e2e", "tests/ir_ssa/test_ssa_codegen.mtm", 42, None),
        ("ir_ssa/test_ssa_ptr_sub_diff_fnptr_e2e",
         "tests/ir_ssa/test_ssa_ptr_sub_diff_fnptr.mtm", 42, None),
        ("ir_ssa/test_ssa_tuple_range_e2e",
         "tests/ir_ssa/test_ssa_tuple_range.mtm", 42, None),
        ("ir_ssa/test_ssa_arr_unchecked_e2e",
         "tests/ir_ssa/test_ssa_arr_unchecked.mtm", 42, None),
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
        ("ir_ssa/test_ssa_bounds_elim_e2e",
         "tests/ir_ssa/test_ssa_bounds_elim.mtm", 97, None),
        ("ir_ssa/test_ssa_bounds_panic_e2e",
         "tests/ir_ssa/test_ssa_bounds_panic.mtm", 101, None),
        ("ir_ssa/test_ssa_slice_bounds_e2e",
         "tests/ir_ssa/test_ssa_slice_bounds.mtm", 77, None),
        ("ir_ssa/test_ssa_slice_bounds_panic_e2e",
         "tests/ir_ssa/test_ssa_slice_bounds_panic.mtm", 101, None),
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

    # CM-08 / TC-0294: --ssa-regalloc-codegen end-to-end & callee-saved register check
    ra_name = "ir_ssa/test_ssa_regalloc_codegen"
    ra_src = ROOT / "tests/ir_ssa/test_ssa_regalloc_codegen.mtm"
    ra_expected_out = "26\n55\n89\n12\n"
    ra_ok = False
    ra_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / ra_src.name
        tmp_src.write_bytes(ra_src.read_bytes())
        exe = Path(tmpdir) / ("ra_test.exe" if os.name == "nt" else "ra_test")
        asm_path = Path(tmpdir) / f"{ra_src.stem}.asm"
        c_asm = subprocess.run([comp, "--ssa-regalloc-codegen", "-S", "-c", str(asm_path), str(tmp_src)],
                               capture_output=True, text=True)
        c_exe = subprocess.run([comp, "--ssa-regalloc-codegen", "-o", str(exe), str(tmp_src)],
                               capture_output=True, text=True)
        if c_asm.returncode != 0:
            ra_err = f"asm rc={c_asm.returncode}: {(c_asm.stderr or c_asm.stdout).strip()[:200]}"
        elif c_exe.returncode != 0:
            ra_err = f"compile rc={c_exe.returncode}: {(c_exe.stderr or c_exe.stdout).strip()[:200]}"
        else:
            asm_text = asm_path.read_text(encoding="utf-8", errors="replace")
            has_callee = any(r in asm_text for r in ("push r12", "push r13", "push r14", "push r15", "push rbx"))
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            if not has_callee:
                ra_err = "expected callee-saved push in --ssa-regalloc-codegen asm"
            elif r.returncode != 0:
                ra_err = f"run rc={r.returncode} (expected 0)"
            elif r.stdout != ra_expected_out:
                ra_err = f"stdout {r.stdout!r} != {ra_expected_out!r}"
            else:
                ra_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if ra_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": ra_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": ra_name, "Status": "FAIL", "Detail": ra_err})
    # CM-08 / TC-0295: --ssa-regalloc-codegen floating-point XMM verification
    raf_name = "ir_ssa/test_ssa_regalloc_float"
    raf_src = ROOT / "tests/ir_ssa/test_ssa_regalloc_float.mtm"
    raf_expected_out = "16\n111111\n36\n17\n"
    raf_ok = False
    raf_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / raf_src.name
        tmp_src.write_bytes(raf_src.read_bytes())
        exe = Path(tmpdir) / ("raf_test.exe" if os.name == "nt" else "raf_test")
        asm_path = Path(tmpdir) / f"{raf_src.stem}.asm"
        c_asm = subprocess.run([comp, "--ssa-regalloc-codegen", "-S", "-c", str(asm_path), str(tmp_src)],
                               capture_output=True, text=True)
        c_exe = subprocess.run([comp, "--ssa-regalloc-codegen", "-o", str(exe), str(tmp_src)],
                               capture_output=True, text=True)
        if c_asm.returncode != 0:
            raf_err = f"asm rc={c_asm.returncode}: {(c_asm.stderr or c_asm.stdout).strip()[:200]}"
        elif c_exe.returncode != 0:
            raf_err = f"compile rc={c_exe.returncode}: {(c_exe.stderr or c_exe.stdout).strip()[:200]}"
        else:
            asm_text = asm_path.read_text(encoding="utf-8", errors="replace")
            has_xmm = "addsd" in asm_text and "subsd" in asm_text and "mulsd" in asm_text
            if os.name == "nt":
                has_xmm = has_xmm and ("xmm6" in asm_text)
            # CM-08b / TC-0296: regression guard against parallel copy snapshot bloat (baseline 568 -> 302 cap).
            fn_instrs = 0
            in_fn = False
            for line in asm_text.splitlines():
                s = line.strip()
                if (
                    s.startswith("matum_fn_flt_neg_and_cmp PROC")
                    or s == "matum_fn_flt_neg_and_cmp:"
                    or s == "flt_neg_and_cmp:"
                ):
                    in_fn = True
                    continue
                if in_fn and (
                    s.endswith("ENDP")
                    or s.startswith("matum_fn_")
                    or (s.endswith(":") and not s.startswith(".") and not s.startswith("_L") and not s.startswith("L"))
                ):
                    break
                if in_fn and s and not s.startswith(";") and not s.startswith("#") and not s.endswith(":"):
                    fn_instrs += 1
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            if not has_xmm:
                raf_err = "expected float XMM ops (and xmm6 on Win64) in --ssa-regalloc-codegen asm"
            elif fn_instrs <= 0 or fn_instrs > 302:
                raf_err = f"flt_neg_and_cmp instr count {fn_instrs} exceeds regression budget 302"
            elif r.returncode != 0:
                raf_err = f"run rc={r.returncode} (expected 0)"
            elif r.stdout != raf_expected_out:
                raf_err = f"stdout {r.stdout!r} != {raf_expected_out!r}"
            else:
                raf_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if raf_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": raf_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": raf_name, "Status": "FAIL", "Detail": raf_err})
    # CM-08b / TC-0296: parallel copy cycle-breaking verification (GP & float swaps)
    pc_name = "ir_ssa/test_ssa_regalloc_parcopy"
    pc_src = ROOT / "tests/ir_ssa/test_ssa_regalloc_parcopy.mtm"
    pc_expected_out = "72\n27\n93\n39\n"
    pc_ok = False
    pc_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / pc_src.name
        tmp_src.write_bytes(pc_src.read_bytes())
        exe = Path(tmpdir) / ("pc_test.exe" if os.name == "nt" else "pc_test")
        c_exe = subprocess.run([comp, "--ssa-regalloc-codegen", "-o", str(exe), str(tmp_src)],
                               capture_output=True, text=True)
        if c_exe.returncode != 0:
            pc_err = f"compile rc={c_exe.returncode}: {(c_exe.stderr or c_exe.stdout).strip()[:200]}"
        else:
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            if r.returncode != 0:
                pc_err = f"run rc={r.returncode} (expected 0)"
            elif r.stdout != pc_expected_out:
                pc_err = f"stdout {r.stdout!r} != {pc_expected_out!r}"
            else:
                pc_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if pc_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": pc_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": pc_name, "Status": "FAIL", "Detail": pc_err})
    # CM-09 S1 / TC-0298: -O0 / -O1 optimization level switch, determinism, and effect
    o1_name = "ir_ssa/test_opt_o1"
    o1_src = ROOT / "tests/ir_ssa/test_opt_o1.mtm"
    o1_expected_out = "42\n55\n77\n11\n"
    o1_ok = False
    o1_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / o1_src.name
        tmp_src.write_bytes(o1_src.read_bytes())
        asm_o0 = Path(tmpdir) / "o0.asm"
        asm_def = Path(tmpdir) / "def.asm"
        asm_o1a = Path(tmpdir) / "o1a.asm"
        asm_o1b = Path(tmpdir) / "o1b.asm"
        exe_o0 = Path(tmpdir) / ("o0.exe" if os.name == "nt" else "o0")
        exe_o1 = Path(tmpdir) / ("o1.exe" if os.name == "nt" else "o1")
        c0_asm = subprocess.run([comp, "-O0", "-S", "-c", str(asm_o0), str(tmp_src)],
                                capture_output=True, text=True)
        cdef_asm = subprocess.run([comp, "-S", "-c", str(asm_def), str(tmp_src)],
                                  capture_output=True, text=True)
        c1_asm_a = subprocess.run([comp, "-O1", "-S", "-c", str(asm_o1a), str(tmp_src)],
                                  capture_output=True, text=True)
        c1_asm_b = subprocess.run([comp, "-O1", "-S", "-c", str(asm_o1b), str(tmp_src)],
                                  capture_output=True, text=True)
        c0_exe = subprocess.run([comp, "-O0", "-o", str(exe_o0), str(tmp_src)],
                                capture_output=True, text=True)
        c1_exe = subprocess.run([comp, "-O1", "-o", str(exe_o1), str(tmp_src)],
                                capture_output=True, text=True)
        if any(p.returncode != 0 for p in (c0_asm, cdef_asm, c1_asm_a, c1_asm_b, c0_exe, c1_exe)):
            bad = next(p for p in (c0_asm, cdef_asm, c1_asm_a, c1_asm_b, c0_exe, c1_exe) if p.returncode != 0)
            o1_err = f"compile rc={bad.returncode}: {(bad.stderr or bad.stdout).strip()[:200]}"
        else:
            t0 = asm_o0.read_text(encoding="utf-8", errors="replace")
            tdef = asm_def.read_bytes()
            t1a = asm_o1a.read_bytes()
            t1b = asm_o1b.read_bytes()
            t1 = t1a.decode("utf-8", errors="replace")
            def _fn_instr_count(asm_text: str, fn_name: str) -> int:
                bare = fn_name[len("matum_fn_"):] if fn_name.startswith("matum_fn_") else fn_name
                cnt = 0
                in_fn = False
                for line in asm_text.splitlines():
                    s = line.strip()
                    if s.startswith(f"{fn_name} PROC") or s == f"{fn_name}:" or s == f"{bare}:":
                        in_fn = True
                        continue
                    if in_fn and (
                        s.endswith("ENDP")
                        or s.startswith("matum_fn_")
                        or (s.endswith(":") and not s.startswith(".") and not s.startswith("_L") and not s.startswith("L"))
                    ):
                        break
                    if in_fn and s and not s.startswith(";") and not s.startswith("#") and not s.endswith(":"):
                        cnt += 1
                return cnt
            n0 = _fn_instr_count(t0, "matum_fn_folded_leaf")
            n1 = _fn_instr_count(t1, "matum_fn_folded_leaf")
            r0 = subprocess.run([str(exe_o0)], capture_output=True, text=True)
            r1 = subprocess.run([str(exe_o1)], capture_output=True, text=True)
            if t1a != t1b:
                o1_err = "-O1 assembly output is not deterministic across identical runs"
            elif tdef != t1a:
                o1_err = "default assembly output does not match explicit -O1"
            elif r0.returncode != 0 or r1.returncode != 0:
                o1_err = f"run rc O0={r0.returncode}, O1={r1.returncode}"
            elif r0.stdout != o1_expected_out or r1.stdout != o1_expected_out:
                o1_err = f"stdout O0={r0.stdout!r}, O1={r1.stdout!r}, expected={o1_expected_out!r}"
            elif n1 <= 0 or n1 >= n0:
                o1_err = f"expected -O1 folded_leaf instrs ({n1}) < -O0 ({n0})"
            else:
                o1_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if o1_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1_name, "Status": "FAIL", "Detail": o1_err})
    # CM-09 S1 / TC-0298: unknown -O* must fail with explicit diagnostic
    oinv_name = "ir_ssa/test_opt_invalid"
    oinv_ok = False
    oinv_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / o1_src.name
        tmp_src.write_bytes(o1_src.read_bytes())
        p_inv = subprocess.run([comp, "-O9", "-S", str(tmp_src)], capture_output=True, text=True)
        out_inv = (p_inv.stderr or "") + (p_inv.stdout or "")
        if p_inv.returncode == 0:
            oinv_err = "expected non-zero exit code for -O9"
        elif "unknown optimization level" not in out_inv:
            oinv_err = f"expected 'unknown optimization level' in output, got: {out_inv.strip()[:200]}"
        else:
            oinv_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if oinv_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": oinv_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": oinv_name, "Status": "FAIL", "Detail": oinv_err})
    # CM-09 S2 / TC-0299: tagless enum SSA binding & lower_binop stale ssa_last guard
    o1e_name = "ir_ssa/test_opt_o1_enum"
    o1e_src = ROOT / "tests/datatypes/test_enum2.mtm"
    o1e_ok = False
    o1e_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / o1e_src.name
        tmp_src.write_bytes(o1e_src.read_bytes())
        exe = Path(tmpdir) / ("enum2_o1.exe" if os.name == "nt" else "enum2_o1")
        c_exe = subprocess.run([comp, "-O1", "-o", str(exe), str(tmp_src)],
                               capture_output=True, text=True)
        if c_exe.returncode != 0:
            o1e_err = f"compile rc={c_exe.returncode}: {(c_exe.stderr or c_exe.stdout).strip()[:200]}"
        else:
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            exp_rc = 1113 if os.name == "nt" else (1113 & 0xFF)
            if r.returncode != exp_rc:
                o1e_err = f"run rc={r.returncode} (expected {exp_rc})"
            else:
                o1e_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if o1e_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1e_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1e_name, "Status": "FAIL", "Detail": o1e_err})
    # CM-09 S3 / TC-0300: --manifest -O1 must take effect and preserve cross-module calls
    o1m_name = "ir_ssa/test_opt_o1_manifest"
    o1m_manifest = ROOT / "tests/multimod/pkg_ok/matum.toml"
    o1m_ok = False
    o1m_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        d0 = Path(tmpdir) / "o0"
        d1 = Path(tmpdir) / "o1"
        d0.mkdir(parents=True, exist_ok=True)
        d1.mkdir(parents=True, exist_ok=True)
        exe0 = d0 / ("pkg.exe" if os.name == "nt" else "pkg")
        exe1 = d1 / ("pkg.exe" if os.name == "nt" else "pkg")
        c0 = subprocess.run([comp, "-O0", "--manifest", str(o1m_manifest),
                             "-c", str(d0 / "out.asm"), "-o", str(exe0)],
                            capture_output=True, text=True)
        c1 = subprocess.run([comp, "-O1", "--manifest", str(o1m_manifest),
                             "-c", str(d1 / "out.asm"), "-o", str(exe1)],
                            capture_output=True, text=True)
        if c0.returncode != 0 or c1.returncode != 0:
            o1m_err = f"compile rc0={c0.returncode} rc1={c1.returncode}: {(c1.stderr or c0.stderr).strip()[:200]}"
        else:
            r1 = subprocess.run([str(exe1)], capture_output=True, text=True)
            p0 = d0 / "app.asm" if (d0 / "app.asm").is_file() else d0 / "app.s"
            p1 = d1 / "app.asm" if (d1 / "app.asm").is_file() else d1 / "app.s"
            a0 = p0.read_text(encoding="utf-8") if p0.is_file() else ""
            a1 = p1.read_text(encoding="utf-8") if p1.is_file() else ""
            if r1.returncode != 0 or r1.stdout.strip() != "42":
                o1m_err = f"run rc={r1.returncode} out={r1.stdout!r} (expected '42')"
            elif not a0 or not a1 or a0 == a1:
                o1m_err = f"expected -O1 app.asm to differ from -O0 (len0={len(a0)}, len1={len(a1)})"
            else:
                o1m_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if o1m_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1m_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1m_name, "Status": "FAIL", "Detail": o1m_err})
    # BUG-127 / TC-0301: nested && / || in lower_logical must terminate cx->ssa_cur
    o1nl_name = "ir_ssa/test_opt_o1_nested_logical"
    o1nl_ok = False
    o1nl_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / "nested_logical.mtm"
        tmp_src.write_text(
            "function is_alpha(c: i32): i32 {\n"
            "    if ((c >= 65 && c <= 90) || (c >= 97 && c <= 122) || c == 95) { return 1; }\n"
            "    return 0;\n"
            "}\n"
            "function main(): i32 {\n"
            "    return is_alpha(65) * 1000 + is_alpha(97) * 100 + is_alpha(95) * 10 + is_alpha(48);\n"
            "}\n",
            encoding="utf-8",
        )
        exe = Path(tmpdir) / ("nested_logical_o1.exe" if os.name == "nt" else "nested_logical_o1")
        c_exe = subprocess.run([comp, "-O1", "-o", str(exe), str(tmp_src)],
                               capture_output=True, text=True)
        if c_exe.returncode != 0:
            o1nl_err = f"compile rc={c_exe.returncode}: {(c_exe.stderr or c_exe.stdout).strip()[:200]}"
        else:
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            exp_rc = 1110 if os.name == "nt" else (1110 & 0xFF)
            if r.returncode != exp_rc:
                o1nl_err = f"run rc={r.returncode} (expected {exp_rc})"
            else:
                o1nl_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if o1nl_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1nl_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1nl_name, "Status": "FAIL", "Detail": o1nl_err})
    # BUG-149 / TC-0303: while condition with && / || must terminate cx->ssa_cur
    o1wl_name = "ir_ssa/test_opt_o1_while_logical"
    o1wl_ok = False
    o1wl_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / "while_logical.mtm"
        tmp_src.write_text(
            "function count_span(n: i32, limit: i32): i32 {\n"
            "    let i: i32 = 0;\n"
            "    while (i < n && i < limit) {\n"
            "        i = i + 1;\n"
            "    }\n"
            "    return i;\n"
            "}\n"
            "function pick_op(k: i32): i32 {\n"
            "    let n: i32 = 0;\n"
            "    while (k == 1 || k == 2 || k == 3) {\n"
            "        n = n + k;\n"
            "        k = k + 1;\n"
            "    }\n"
            "    return n;\n"
            "}\n"
            "function main(): i32 {\n"
            "    return count_span(10, 4) * 100 + pick_op(1) * 10 + pick_op(9);\n"
            "}\n",
            encoding="utf-8",
        )
        exe = Path(tmpdir) / ("while_logical_o1.exe" if os.name == "nt" else "while_logical_o1")
        c_exe = subprocess.run([comp, "-O1", "-o", str(exe), str(tmp_src)],
                               capture_output=True, text=True)
        if c_exe.returncode != 0:
            o1wl_err = f"compile rc={c_exe.returncode}: {(c_exe.stderr or c_exe.stdout).strip()[:200]}"
        else:
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            exp_rc = 460 if os.name == "nt" else (460 & 0xFF)
            if r.returncode != exp_rc:
                o1wl_err = f"run rc={r.returncode} (expected {exp_rc})"
            else:
                o1wl_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if o1wl_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1wl_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1wl_name, "Status": "FAIL", "Detail": o1wl_err})
    # BUG-150 / TC-0306: x64_ssa must sign/zero-extend narrow integer params, returns and ALU results
    o1iw_name = "ir_ssa/test_opt_o1_i32_param_sign"
    o1iw_ok = False
    o1iw_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / "i32_param_sign.mtm"
        tmp_src.write_text(
            "function remap_idx(idx: i32, base: i32): i32 {\n"
            "    if (idx < 0) { return idx; }\n"
            "    return base + idx;\n"
            "}\n"
            "function main(): i32 {\n"
            "    let raw: i64 = 4294967295;\n"
            "    let neg: i32 = cast(i32, raw);\n"
            "    let r1: i32 = remap_idx(neg, 100);\n"
            "    let r2: i32 = remap_idx(5, 100);\n"
            "    if (r1 == -1 && r2 == 105) { return 42; }\n"
            "    return 1;\n"
            "}\n",
            encoding="utf-8",
        )
        asm_path = Path(tmpdir) / "i32_param_sign.asm"
        c_asm = subprocess.run([comp, "-O1", "-S", "-c", str(asm_path), str(tmp_src)],
                               capture_output=True, text=True)
        exe = Path(tmpdir) / ("i32_param_sign_o1.exe" if os.name == "nt" else "i32_param_sign_o1")
        c_exe = subprocess.run([comp, "-O1", "-o", str(exe), str(tmp_src)],
                               capture_output=True, text=True)
        if c_asm.returncode != 0 or c_exe.returncode != 0:
            o1iw_err = f"compile rc={c_asm.returncode}/{c_exe.returncode}: {(c_exe.stderr or c_asm.stderr).strip()[:200]}"
        else:
            asm_txt = asm_path.read_text(encoding="utf-8", errors="replace")
            m = re.search(r"matum_fn_remap_idx\b[\s\S]*?ENDP", asm_txt) or re.search(
                r"(?m)^remap_idx:\n(?:(?!^(?:section\b|[A-Za-z_][A-Za-z0-9_]*:)).*\n?)*", asm_txt
            )
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            if not m or "movsxd rax, eax" not in m.group(0):
                o1iw_err = "missing movsxd rax, eax normalization in remap_idx under -O1"
            elif r.returncode != 42:
                o1iw_err = f"run rc={r.returncode} (expected 42)"
            else:
                o1iw_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if o1iw_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1iw_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1iw_name, "Status": "FAIL", "Detail": o1iw_err})
    # BUG-156 / TC-0333: SSA IR_STRUCT_COPY size must not be hardcoded to 0 under -O1
    o1opt_name = "ir_ssa/test_opt_o1_core_option"
    o1opt_ok = False
    o1opt_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        exe = Path(tmpdir) / ("core_option_o1.exe" if os.name == "nt" else "core_option_o1")
        src = ROOT / "tests" / "memory" / "test_core_option.mtm"
        c_exe = subprocess.run([comp, "-O1", "-o", str(exe), str(src)],
                               capture_output=True, text=True)
        expected_out = "42\n-1\n5000000000\n-99\n3065\n-7\n430\n-123\n"
        if c_exe.returncode != 0:
            o1opt_err = f"compile rc={c_exe.returncode}: {(c_exe.stderr or c_exe.stdout).strip()[:200]}"
        else:
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            if r.returncode != 0:
                o1opt_err = f"run rc={r.returncode} (expected 0)"
            elif r.stdout != expected_out:
                o1opt_err = f"stdout {r.stdout!r} != {expected_out!r}"
            else:
                o1opt_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if o1opt_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1opt_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1opt_name, "Status": "FAIL", "Detail": o1opt_err})
    # BUG-157 / TC-0333: match binding of tagless enum must load tag, not bind slot address
    o1me_name = "ir_ssa/test_opt_o1_match_unit_enum"
    o1me_ok = False
    o1me_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / "match_unit_enum.mtm"
        tmp_src.write_text(
            "import \"core\";\n"
            "enum ErrCode { OK = 0, BAD = 6 }\n"
            "function unwrap_err(r: Result(i64, ErrCode)): i64 {\n"
            "    return match r {\n"
            "        Ok(v) => v,\n"
            "        Err(e) => 100 + cast(i64, to_number(e))\n"
            "    };\n"
            "}\n"
            "function main(): i32 {\n"
            "    let a: Result(i64, ErrCode) = Result::Err(ErrCode::BAD);\n"
            "    let b: Result(i64, ErrCode) = Result::Ok(42);\n"
            "    let sum: i64 = unwrap_err(a) + unwrap_err(b);\n"
            "    if (sum == 148) { return 42; }\n"
            "    return 1;\n"
            "}\n",
            encoding="utf-8",
        )
        exe = Path(tmpdir) / ("match_unit_enum_o1.exe" if os.name == "nt" else "match_unit_enum_o1")
        c_exe = subprocess.run([comp, "-O1", "-o", str(exe), str(tmp_src)],
                               capture_output=True, text=True)
        if c_exe.returncode != 0:
            o1me_err = f"compile rc={c_exe.returncode}: {(c_exe.stderr or c_exe.stdout).strip()[:200]}"
        else:
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            if r.returncode != 42:
                o1me_err = f"run rc={r.returncode} (expected 42)"
            else:
                o1me_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if o1me_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1me_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": o1me_name, "Status": "FAIL", "Detail": o1me_err})
    # CM-09b / TC-0335: backend peephole, strength reduction, and offset-indexed copy
    cm09b_name = "ir_ssa/test_cm09b_backend_opt"
    cm09b_ok = False
    cm09b_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / "cm09b_opt.mtm"
        tmp_src.write_text(
            "type Big = struct { a: i64; b: i64; c: i64; d: i64; };\n"
            "function mul_pow2(x: i64): i64 { return x * 8; }\n"
            "function sdiv_pow2(x: i64): i64 { return x / 4; }\n"
            "function udiv_pow2(x: u64): u64 { return x / 16; }\n"
            "function umod_pow2(x: u64): u64 { return x % 16; }\n"
            "function shl_const(x: i64): i64 { return x << 3; }\n"
            "function is_zero(x: i64): i64 { if (x == 0) { return 1; } return 0; }\n"
            "function copy_big(x: Big): i64 { let y: Big = x; return y.a + y.d; }\n"
            "function main(): i32 {\n"
            "    if (mul_pow2(-5) != -40) { return 1; }\n"
            "    if (mul_pow2(7) != 56) { return 2; }\n"
            "    if (sdiv_pow2(-7) != -1) { return 3; }\n"
            "    if (sdiv_pow2(-8) != -2) { return 4; }\n"
            "    if (sdiv_pow2(7) != 1) { return 5; }\n"
            "    if (udiv_pow2(cast(u64, 53)) != cast(u64, 3)) { return 6; }\n"
            "    if (umod_pow2(cast(u64, 53)) != cast(u64, 5)) { return 7; }\n"
            "    if (shl_const(6) != 48) { return 8; }\n"
            "    if (is_zero(0) != 1 || is_zero(5) != 0) { return 9; }\n"
            "    let b: Big;\n"
            "    b.a = 10; b.b = 20; b.c = 30; b.d = 32;\n"
            "    if (copy_big(b) != 42) { return 10; }\n"
            "    return 42;\n"
            "}\n",
            encoding="utf-8",
        )
        asm_path = Path(tmpdir) / "cm09b_opt.asm"
        exe = Path(tmpdir) / ("cm09b_opt.exe" if os.name == "nt" else "cm09b_opt")
        c_asm = subprocess.run([comp, "-O1", "-S", "-c", str(asm_path), str(tmp_src)],
                               capture_output=True, text=True)
        c_exe = subprocess.run([comp, "-O1", "-o", str(exe), str(tmp_src)],
                               capture_output=True, text=True)
        if c_asm.returncode != 0 or c_exe.returncode != 0:
            cm09b_err = f"compile rc={c_asm.returncode}/{c_exe.returncode}: {(c_exe.stderr or c_asm.stderr).strip()[:200]}"
        else:
            asm_txt = asm_path.read_text(encoding="utf-8", errors="replace")
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            def _fn_block(name: str):
                return re.search(rf"matum_fn_{name}\b[\s\S]*?ENDP", asm_txt) or re.search(
                    rf"(?m)^{name}:\n(?:(?!^(?:section\b|[A-Za-z_][A-Za-z0-9_]*:)).*\n?)*", asm_txt
                )
            m_mul = _fn_block("mul_pow2")
            m_sdiv = _fn_block("sdiv_pow2")
            m_udiv = _fn_block("udiv_pow2")
            m_umod = _fn_block("umod_pow2")
            m_shl = _fn_block("shl_const")
            m_zero = _fn_block("is_zero")
            m_copy = _fn_block("copy_big")
            if r.returncode != 42:
                cm09b_err = f"run rc={r.returncode} (expected 42)"
            elif not m_mul or "shl rax, 3" not in m_mul.group(0) or "imul" in m_mul.group(0):
                cm09b_err = "mul_pow2 did not strength-reduce to shl rax, 3"
            elif not m_sdiv or "sar rax, 2" not in m_sdiv.group(0) or "idiv" in m_sdiv.group(0):
                cm09b_err = "sdiv_pow2 did not strength-reduce to bias+sar rax, 2"
            elif not m_udiv or "shr rax, 4" not in m_udiv.group(0) or "\n    div " in m_udiv.group(0):
                cm09b_err = "udiv_pow2 did not strength-reduce to shr rax, 4"
            elif not m_umod or "and rax, 15" not in m_umod.group(0) or "\n    div " in m_umod.group(0):
                cm09b_err = "umod_pow2 did not strength-reduce to and rax, 15"
            elif not m_shl or "shl rax, 3" not in m_shl.group(0) or "push rcx" in m_shl.group(0):
                cm09b_err = "shl_const did not emit direct shl rax, 3"
            elif not m_zero or "cmp rax, 0" in m_zero.group(0) or "test rax, rax" not in m_zero.group(0):
                cm09b_err = "is_zero did not fold cmp rax, 0 to test rax, rax"
            elif not m_copy or "add rax, 8" in m_copy.group(0) or "add r11, 8" in m_copy.group(0):
                cm09b_err = "copy_big still emits per-chunk add rax/r11, 8"
            else:
                cm09b_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if cm09b_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": cm09b_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": cm09b_name, "Status": "FAIL", "Detail": cm09b_err})
    # CM-10 S1 / TC-0336 (ADR-0071): -g emits %line markers in Tatum dialect and forwards -g to tatum
    cm10_name = "ir_ssa/test_cm10_s1_debug_info"
    cm10_ok = False
    cm10_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / "cm10_dbg.mtm"
        tmp_src.write_text(
            "function main(): i32 {\n"
            "    let x: i32 = 40;\n"
            "    let y: i32 = 2;\n"
            "    return x + y;\n"
            "}\n",
            encoding="utf-8",
        )
        asm_g = Path(tmpdir) / "cm10_dbg_g.asm"
        asm_no_g = Path(tmpdir) / "cm10_dbg_nog.asm"
        obj_g = Path(tmpdir) / "cm10_dbg.obj"
        exe_g = Path(tmpdir) / ("cm10_dbg.exe" if os.name == "nt" else "cm10_dbg")
        fs_flags = ["--target=x64-freestanding", "--no-runtime"]
        if os.name == "nt":
            fs_flags.append("--object-format=win64")
        c_g = subprocess.run(
            [comp, "-O0", "-g", *fs_flags, "-S", "-c", str(asm_g), str(tmp_src)],
            capture_output=True,
            text=True,
        )
        c_nog = subprocess.run(
            [comp, "-O0", *fs_flags, "-S", "-c", str(asm_no_g), str(tmp_src)],
            capture_output=True,
            text=True,
        )
        c_obj = subprocess.run(
            [comp, "-O0", "-g", *fs_flags, "-o", str(obj_g), str(tmp_src)],
            capture_output=True,
            text=True,
        )
        c_exe = subprocess.run(
            [comp, "-O0", "-g", "-o", str(exe_g), str(tmp_src)],
            capture_output=True,
            text=True,
        )
        if c_g.returncode != 0 or c_nog.returncode != 0 or c_obj.returncode != 0 or c_exe.returncode != 0:
            cm10_err = (
                f"rc g={c_g.returncode} nog={c_nog.returncode} "
                f"obj={c_obj.returncode} exe={c_exe.returncode}: "
                f"{(c_obj.stderr or c_exe.stderr or c_g.stderr).strip()[:200]}"
            )
        else:
            txt_g = asm_g.read_text(encoding="utf-8", errors="replace")
            txt_nog = asm_no_g.read_text(encoding="utf-8", errors="replace")
            lines_found = re.findall(r'^%line (\d+) "([^"]+)"$', txt_g, re.MULTILINE)
            line_nums = [int(n) for n, _ in lines_found]
            r = subprocess.run([str(exe_g)], capture_output=True, text=True)
            if "%line " in txt_nog:
                cm10_err = "default non-g output unexpectedly contains %line marker"
            elif line_nums != [2, 3, 4]:
                cm10_err = f"expected %line [2, 3, 4], got {line_nums}"
            elif any("\\" in p for _, p in lines_found):
                cm10_err = f"expected normalized '/' paths in %line, got {lines_found}"
            elif r.returncode != 42:
                cm10_err = f"hosted -O0 -g run rc={r.returncode} (expected 42)"
            else:
                cm10_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if cm10_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": cm10_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": cm10_name, "Status": "FAIL", "Detail": cm10_err})
    # CM-10 S2 / TC-0337 (ADR-0071): -O1 -g propagates SsaInstr.line into x64_ssa %line markers
    cm10s2_name = "ir_ssa/test_cm10_s2_o1_debug_info"
    cm10s2_ok = False
    cm10s2_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / "cm10_o1_dbg.mtm"
        tmp_src.write_text(
            "function calc(a: i32, b: i32): i32 {\n"
            "    let c: i32 = a * 2;\n"
            "    let d: i32 = b + 10;\n"
            "    return c + d;\n"
            "}\n"
            "function main(): i32 {\n"
            "    return calc(11, 10);\n"
            "}\n",
            encoding="utf-8",
        )
        asm_g = Path(tmpdir) / "cm10_o1_g.asm"
        asm_no_g = Path(tmpdir) / "cm10_o1_nog.asm"
        obj_g = Path(tmpdir) / "cm10_o1_dbg.obj"
        exe_g = Path(tmpdir) / ("cm10_o1_dbg.exe" if os.name == "nt" else "cm10_o1_dbg")
        fs_flags = ["--target=x64-freestanding", "--no-runtime"]
        if os.name == "nt":
            fs_flags.append("--object-format=win64")
        c_g = subprocess.run(
            [comp, "-O1", "-g", *fs_flags, "-S", "-c", str(asm_g), str(tmp_src)],
            capture_output=True,
            text=True,
        )
        c_nog = subprocess.run(
            [comp, "-O1", *fs_flags, "-S", "-c", str(asm_no_g), str(tmp_src)],
            capture_output=True,
            text=True,
        )
        c_obj = subprocess.run(
            [comp, "-O1", "-g", *fs_flags, "-o", str(obj_g), str(tmp_src)],
            capture_output=True,
            text=True,
        )
        c_exe = subprocess.run(
            [comp, "-O1", "-g", "-o", str(exe_g), str(tmp_src)],
            capture_output=True,
            text=True,
        )
        if c_g.returncode != 0 or c_nog.returncode != 0 or c_obj.returncode != 0 or c_exe.returncode != 0:
            cm10s2_err = (
                f"rc g={c_g.returncode} nog={c_nog.returncode} "
                f"obj={c_obj.returncode} exe={c_exe.returncode}: "
                f"{(c_obj.stderr or c_exe.stderr or c_g.stderr).strip()[:200]}"
            )
        else:
            txt_g = asm_g.read_text(encoding="utf-8", errors="replace")
            txt_nog = asm_no_g.read_text(encoding="utf-8", errors="replace")
            lines_found = re.findall(r'^%line (\d+) "([^"]+)"$', txt_g, re.MULTILINE)
            line_nums = sorted({int(n) for n, _ in lines_found})
            r = subprocess.run([str(exe_g)], capture_output=True, text=True)
            if "%line " in txt_nog:
                cm10s2_err = "default -O1 non-g output unexpectedly contains %line marker"
            elif not ({2, 3, 4}.issubset(set(line_nums))):
                cm10s2_err = f"expected %line to cover lines {{2, 3, 4}}, got {line_nums}"
            elif any("\\" in p for _, p in lines_found):
                cm10s2_err = f"expected normalized '/' paths in %line, got {lines_found}"
            elif r.returncode != 42:
                cm10s2_err = f"hosted -O1 -g run rc={r.returncode} (expected 42)"
            else:
                cm10s2_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if cm10s2_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": cm10s2_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": cm10s2_name, "Status": "FAIL", "Detail": cm10s2_err})
    # CM-10 S3 / TC-0363 (BUG-173): Linux-host -g must reach tatum-link so the hosted
    # ELF carries .debug_line/.symtab; default non-g output stays byte-identical (I-05).
    if sys.platform.startswith("linux"):
        def elf64_section_names(data: bytes) -> set:
            shoff = struct.unpack_from("<Q", data, 0x28)[0]
            shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x3A)
            stroff, strsize = struct.unpack_from("<QQ", data, shoff + shstrndx * shentsize + 0x18)
            shstr = data[stroff:stroff + strsize]
            names = set()
            for i in range(shnum):
                name_off = struct.unpack_from("<I", data, shoff + i * shentsize)[0]
                end = shstr.find(b"\0", name_off)
                names.add(shstr[name_off:end].decode("utf-8", "replace"))
            return names

        cm10s3_name = "ir_ssa/test_cm10_s3_linux_debug_sections"
        cm10s3_ok = False
        cm10s3_err = ""
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
            tmp_src = Path(tmpdir) / "cm10_s3_dbg.mtm"
            tmp_src.write_text(
                "function main(): i32 {\n"
                "    let x: i32 = 40;\n"
                "    let y: i32 = 2;\n"
                "    return x + y;\n"
                "}\n",
                encoding="utf-8",
            )
            exe_g = Path(tmpdir) / "cm10_s3_g"
            exe_nog = Path(tmpdir) / "cm10_s3_nog"
            c_g = subprocess.run([comp, "-O0", "-g", "-o", str(exe_g), str(tmp_src)],
                                 capture_output=True, text=True)
            c_nog = subprocess.run([comp, "-O0", "-o", str(exe_nog), str(tmp_src)],
                                   capture_output=True, text=True)
            if c_g.returncode != 0 or c_nog.returncode != 0:
                cm10s3_err = (
                    f"rc g={c_g.returncode} nog={c_nog.returncode}: "
                    f"{(c_g.stderr or c_nog.stderr).strip()[:200]}"
                )
            else:
                names_g = elf64_section_names(exe_g.read_bytes())
                names_nog = elf64_section_names(exe_nog.read_bytes())
                r_g = subprocess.run([str(exe_g)], capture_output=True, text=True)
                r_nog = subprocess.run([str(exe_nog)], capture_output=True, text=True)
                if r_g.returncode != 42 or r_nog.returncode != 42:
                    cm10s3_err = f"run rc g={r_g.returncode} nog={r_nog.returncode} (expected 42)"
                elif not {".debug_line", ".symtab"}.issubset(names_g):
                    cm10s3_err = f"hosted -g ELF lacks .debug_line/.symtab: {sorted(names_g)}"
                elif {".debug_line", ".symtab"} & names_nog:
                    cm10s3_err = f"default non-g ELF has debug sections: {sorted(names_nog)}"
                else:
                    cm10s3_ok = True
                    readelf = shutil.which("readelf")
                    if readelf:
                        dl = subprocess.run([readelf, "--debug-dump=decodedline", str(exe_g)],
                                            capture_output=True, text=True)
                        cu_lines = [ln for ln in dl.stdout.splitlines() if ln.startswith("CU: ")]
                        if (dl.returncode != 0 or not cu_lines
                                or not any(tmp_src.name in ln for ln in cu_lines)
                                or any("/tmp/matum_" in ln for ln in cu_lines)):
                            cm10s3_ok = False
                            cm10s3_err = f".debug_line file name is not {tmp_src.name}: {cu_lines[:2]}"
        res["Total"] = res.get("Total", 0) + 1
        if cm10s3_ok:
            res["Passed"] = res.get("Passed", 0) + 1
            res.setdefault("Results", []).append({"Name": cm10s3_name, "Status": "PASS"})
        else:
            res["Failed"] = res.get("Failed", 0) + 1
            res.setdefault("Results", []).append({"Name": cm10s3_name, "Status": "FAIL", "Detail": cm10s3_err})
    # CM-10 Windows PE residual (tatum ADR 0315 / TC-538): Windows-host -g must reach
    # tatum-link so the hosted PE carries .debug$S/.debug$T alongside -l kernel32.
    if sys.platform == "win32":
        def pe_section_names(data: bytes) -> set:
            pe_off = struct.unpack_from("<I", data, 0x3C)[0]
            num_sec = struct.unpack_from("<H", data, pe_off + 6)[0]
            opt_sz = struct.unpack_from("<H", data, pe_off + 20)[0]
            sec_off = pe_off + 24 + opt_sz
            names = set()
            for i in range(num_sec):
                raw = data[sec_off + i * 40:sec_off + i * 40 + 8]
                names.add(raw.split(b"\0", 1)[0].decode("ascii", "replace"))
            return names

        cm10win_name = "ir_ssa/test_cm10_windows_pe_debug_sections"
        cm10win_ok = False
        cm10win_err = ""
        with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
            tmp_src = Path(tmpdir) / "cm10_win_dbg.mtm"
            tmp_src.write_text(
                "function main(): i32 {\n"
                "    let x: i32 = 40;\n"
                "    let y: i32 = 2;\n"
                "    return x + y;\n"
                "}\n",
                encoding="utf-8",
            )
            exe_g = Path(tmpdir) / "cm10_win_g.exe"
            exe_nog = Path(tmpdir) / "cm10_win_nog.exe"
            c_g = subprocess.run([comp, "-O0", "-g", "-o", str(exe_g), str(tmp_src)],
                                 capture_output=True, text=True)
            c_nog = subprocess.run([comp, "-O0", "-o", str(exe_nog), str(tmp_src)],
                                   capture_output=True, text=True)
            if c_g.returncode != 0 or c_nog.returncode != 0:
                cm10win_err = (
                    f"rc g={c_g.returncode} nog={c_nog.returncode}: "
                    f"{(c_g.stderr or c_nog.stderr).strip()[:200]}"
                )
            else:
                names_g = pe_section_names(exe_g.read_bytes())
                names_nog = pe_section_names(exe_nog.read_bytes())
                r_g = subprocess.run([str(exe_g)], capture_output=True, text=True)
                r_nog = subprocess.run([str(exe_nog)], capture_output=True, text=True)
                if r_g.returncode != 42 or r_nog.returncode != 42:
                    cm10win_err = f"run rc g={r_g.returncode} nog={r_nog.returncode} (expected 42)"
                elif not {".debug$S", ".debug$T"}.issubset(names_g):
                    cm10win_err = f"hosted -g PE lacks .debug$S/.debug$T: {sorted(names_g)}"
                elif {".debug$S", ".debug$T"} & names_nog:
                    cm10win_err = f"default non-g PE has debug sections: {sorted(names_nog)}"
                else:
                    cm10win_ok = True
        res["Total"] = res.get("Total", 0) + 1
        if cm10win_ok:
            res["Passed"] = res.get("Passed", 0) + 1
            res.setdefault("Results", []).append({"Name": cm10win_name, "Status": "PASS"})
        else:
            res["Failed"] = res.get("Failed", 0) + 1
            res.setdefault("Results", []).append({"Name": cm10win_name, "Status": "FAIL", "Detail": cm10win_err})

    # TC-0378: callers invoking #[export_name], plain extern, and explicit-ABI
    # callees must stay on the SSA path (f->incomplete == 0) with metadata intact.
    tc0378_name = "ir_ssa/test_tc0378_ssa_call_metadata"
    tc0378_ok = False
    tc0378_err = ""
    with tempfile.TemporaryDirectory(dir=str(ROOT / "build")) as tmpdir:
        tmp_src = Path(tmpdir) / "tc0378_call_meta.mtm"
        abi_name = "win64" if sys.platform == "win32" else "sysv64"
        tmp_src.write_text(
            "#[export_name(\"tc0378_ext_add\")]\n"
            "function impl_add(a: i32, b: i32): i32 {\n"
            "    return a + b;\n"
            "}\n"
            "extern function tc0378_ext_add(a: i32, b: i32): i32;\n"
            f"extern \"{abi_name}\" function impl_add_abi(a: i32, b: i32): i32 {{\n"
            "    return a + b;\n"
            "}\n"
            "function caller_ext(): i32 {\n"
            "    let k: i32 = 10 + 11;\n"
            "    unsafe {\n"
            "        return tc0378_ext_add(k, 21);\n"
            "    }\n"
            "}\n"
            "function caller_abi(): i32 {\n"
            "    let k: i32 = 1 + 2;\n"
            "    return impl_add_abi(k, 39);\n"
            "}\n"
            "function main(): i32 {\n"
            "    let a: i32 = caller_ext();\n"
            "    let b: i32 = caller_abi();\n"
            "    return a + b;\n"
            "}\n",
            encoding="utf-8",
        )
        asm_out = tmp_src.with_suffix(".asm")
        exe_out = Path(tmpdir) / ("tc0378.exe" if sys.platform == "win32" else "tc0378")
        c_asm = subprocess.run([comp, "-O1", "--ssa-codegen", "-S", str(tmp_src)],
                               capture_output=True, text=True)
        c_stats = subprocess.run([comp, "-O1", "--ssa-stats", str(tmp_src)],
                                 capture_output=True, text=True)
        c_exe = subprocess.run([comp, "-O1", "-o", str(exe_out), str(tmp_src)],
                               capture_output=True, text=True)
        if c_asm.returncode != 0 or c_stats.returncode != 0 or c_exe.returncode != 0:
            tc0378_err = (
                f"rc asm={c_asm.returncode} stats={c_stats.returncode} exe={c_exe.returncode}: "
                f"{(c_asm.stderr or c_stats.stderr or c_exe.stderr).strip()[:240]}"
            )
        else:
            asm_txt = asm_out.read_text(encoding="utf-8", errors="replace")
            r_exe = subprocess.run([str(exe_out)], capture_output=True, text=True)
            if r_exe.returncode != 84:
                tc0378_err = f"run rc={r_exe.returncode} (expected 84)"
            elif "call tc0378_ext_add" not in asm_txt:
                tc0378_err = "missing unmangled 'call tc0378_ext_add' in --ssa-codegen asm"
            elif "func @caller_ext " not in c_stats.stdout:
                tc0378_err = f"caller_ext was skipped by SSA optimizer (incomplete?): {c_stats.stdout.strip()[:240]}"
            elif "func @caller_abi " not in c_stats.stdout:
                tc0378_err = f"caller_abi was skipped by SSA optimizer (incomplete?): {c_stats.stdout.strip()[:240]}"
            else:
                tc0378_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if tc0378_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0378_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0378_name, "Status": "FAIL", "Detail": tc0378_err})

    # TC-0379: caller passing string literal to pointer(u8) stays complete in SSA IR.
    tc0379_name = "ir_ssa/test_tc0379_ssa_str_to_ptr_call_arg"
    tc0379_ok = False
    tc0379_err = ""
    tc0379_base = Path(__file__).resolve().parent.parent.parent / "build"
    tc0379_base.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="matum_tc0379_", dir=str(tc0379_base)) as tmpdir:
        tmp_src = Path(tmpdir) / "tc0379.mtm"
        tmp_src.write_text(
            "unsafe function first_byte(p: pointer(byte)): i32 {\n"
            "    return cast(i32, dereference(p));\n"
            "}\n"
            "function caller_str_ptr(): i32 {\n"
            "    let k: i32 = 1 + 2;\n"
            "    unsafe {\n"
            '        return first_byte("A") + (k - 3);\n'
            "    }\n"
            "}\n"
            "function main(): i32 {\n"
            "    return caller_str_ptr();\n"
            "}\n",
            encoding="utf-8",
        )
        exe_out = Path(tmpdir) / ("tc0379.exe" if sys.platform == "win32" else "tc0379")
        c_stats = subprocess.run([comp, "-O1", "--ssa-stats", str(tmp_src)],
                                 capture_output=True, text=True)
        c_lower = subprocess.run([comp, "-O1", "--ssa-lower", str(tmp_src)],
                                 capture_output=True, text=True)
        c_exe = subprocess.run([comp, "-O1", "--ssa-codegen", "-o", str(exe_out), str(tmp_src)],
                               capture_output=True, text=True)
        if c_stats.returncode != 0 or c_lower.returncode != 0 or c_exe.returncode != 0:
            tc0379_err = (
                f"rc stats={c_stats.returncode} lower={c_lower.returncode} exe={c_exe.returncode}: "
                f"{(c_stats.stderr or c_lower.stderr or c_exe.stderr).strip()[:240]}"
            )
        else:
            r_exe = subprocess.run([str(exe_out)], capture_output=True, text=True)
            if r_exe.returncode != 65:
                tc0379_err = f"run rc={r_exe.returncode} (expected 65)"
            elif "func @caller_str_ptr " not in c_stats.stdout:
                tc0379_err = f"caller_str_ptr was skipped by SSA optimizer (incomplete?): {c_stats.stdout.strip()[:240]}"
            elif "func @caller_str_ptr" not in c_lower.stdout:
                tc0379_err = f"caller_str_ptr missing from --ssa-lower: {c_lower.stdout.strip()[:240]}"
            else:
                tc0379_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if tc0379_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0379_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0379_name, "Status": "FAIL", "Detail": tc0379_err})

    # TC-0380: caller passing aggregate lvalue decaying to pointer(T) stays complete in SSA IR.
    tc0380_name = "ir_ssa/test_tc0380_ssa_decay_agg_ptr_call_arg"
    tc0380_ok = False
    tc0380_err = ""
    tc0380_base = Path(__file__).resolve().parent.parent.parent / "build"
    tc0380_base.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="matum_tc0380_", dir=str(tc0380_base)) as tmpdir:
        tmp_src = Path(tmpdir) / "tc0380.mtm"
        tmp_src.write_text(
            "struct Pair { a: i32; b: i32; }\n"
            "unsafe function sum_pair(p: pointer(Pair)): i32 {\n"
            "    return p.a + p.b;\n"
            "}\n"
            "function caller_agg_ptr(): i32 {\n"
            "    let p: Pair;\n"
            "    p.a = 19;\n"
            "    p.b = 23;\n"
            "    let k: i32 = 1 + 2;\n"
            "    unsafe {\n"
            "        return sum_pair(p) + (k - 3);\n"
            "    }\n"
            "}\n"
            "function main(): i32 {\n"
            "    return caller_agg_ptr();\n"
            "}\n",
            encoding="utf-8",
        )
        exe_out = Path(tmpdir) / ("tc0380.exe" if sys.platform == "win32" else "tc0380")
        c_stats = subprocess.run([comp, "-O1", "--ssa-stats", str(tmp_src)],
                                 capture_output=True, text=True)
        c_lower = subprocess.run([comp, "-O1", "--ssa-lower", str(tmp_src)],
                                 capture_output=True, text=True)
        c_exe = subprocess.run([comp, "-O1", "--ssa-codegen", "-o", str(exe_out), str(tmp_src)],
                               capture_output=True, text=True)
        if c_stats.returncode != 0 or c_lower.returncode != 0 or c_exe.returncode != 0:
            tc0380_err = (
                f"rc stats={c_stats.returncode} lower={c_lower.returncode} exe={c_exe.returncode}: "
                f"{(c_stats.stderr or c_lower.stderr or c_exe.stderr).strip()[:240]}"
            )
        else:
            r_exe = subprocess.run([str(exe_out)], capture_output=True, text=True)
            if r_exe.returncode != 42:
                tc0380_err = f"run rc={r_exe.returncode} (expected 42)"
            elif "func @caller_agg_ptr " not in c_stats.stdout:
                tc0380_err = f"caller_agg_ptr was skipped by SSA optimizer (incomplete?): {c_stats.stdout.strip()[:240]}"
            elif "func @caller_agg_ptr" not in c_lower.stdout:
                tc0380_err = f"caller_agg_ptr missing from --ssa-lower: {c_lower.stdout.strip()[:240]}"
            else:
                tc0380_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if tc0380_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0380_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0380_name, "Status": "FAIL", "Detail": tc0380_err})

    # TC-0381: size_of/align_of/offset_of/comptime emit SSA immediates without marking caller incomplete.
    tc0381_name = "ir_ssa/test_tc0381_ssa_const_queries"
    tc0381_ok = False
    tc0381_err = ""
    tc0381_base = Path(__file__).resolve().parent.parent.parent / "build"
    tc0381_base.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="matum_tc0381_", dir=str(tc0381_base)) as tmpdir:
        tmp_src = Path(tmpdir) / "tc0381.mtm"
        tmp_src.write_text(
            "struct S381 { a: i32; b: i64; }\n"
            "function use_queries(n: i32): i32 {\n"
            "    let sz: usize = size_of(S381);\n"
            "    let al: usize = align_of(S381);\n"
            "    let off: usize = offset_of(S381, b);\n"
            "    let ct: i64 = comptime { return 5 + 5; };\n"
            "    return n + cast(i32, sz + al + off) + cast(i32, ct);\n"
            "}\n"
            "function main(): i32 {\n"
            "    return use_queries(1);\n"
            "}\n",
            encoding="utf-8",
        )
        exe_out = Path(tmpdir) / ("tc0381.exe" if sys.platform == "win32" else "tc0381")
        c_stats = subprocess.run([comp, "-O1", "--ssa-stats", str(tmp_src)],
                                 capture_output=True, text=True)
        c_exe = subprocess.run([comp, "-O1", "--ssa-codegen", "-o", str(exe_out), str(tmp_src)],
                               capture_output=True, text=True)
        if c_stats.returncode != 0 or c_exe.returncode != 0:
            tc0381_err = (
                f"rc stats={c_stats.returncode} exe={c_exe.returncode}: "
                f"{(c_stats.stderr or c_exe.stderr).strip()[:240]}"
            )
        else:
            r_exe = subprocess.run([str(exe_out)], capture_output=True, text=True)
            # n=1, sizeof(S381)=16, alignof(S381)=8, offsetof(S381,b)=8, comptime=10 => 43
            if r_exe.returncode != 43:
                tc0381_err = f"run rc={r_exe.returncode} (expected 43)"
            elif "func @use_queries " not in c_stats.stdout:
                tc0381_err = f"use_queries was skipped by SSA optimizer (incomplete?): {c_stats.stdout.strip()[:240]}"
            else:
                tc0381_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if tc0381_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0381_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0381_name, "Status": "FAIL", "Detail": tc0381_err})

    # TC-0382: callers of sret (struct-returning) functions stay complete in SSA IR.
    tc0382_name = "ir_ssa/test_tc0382_ssa_sret_call"
    tc0382_ok = False
    tc0382_err = ""
    tc0382_base = Path(__file__).resolve().parent.parent.parent / "build"
    tc0382_base.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="matum_tc0382_", dir=str(tc0382_base)) as tmpdir:
        tmp_src = Path(tmpdir) / "tc0382.mtm"
        tmp_src.write_text(
            "enum Res382 { Ok(i32), Err(i32) }\n"
            "function make_res(x: i32): Res382 {\n"
            "    return Res382::Ok(x);\n"
            "}\n"
            "function caller_sret(flag: i32): i32 {\n"
            "    let k: i32 = 1 + 2;\n"
            "    let r: Res382 = make_res(42);\n"
            "    let v: i32 = match r { Ok(a) => a, Err(e) => e };\n"
            "    if (flag > 0) {\n"
            "        return v + (k - 3);\n"
            "    }\n"
            "    return 0;\n"
            "}\n"
            "function main(): i32 {\n"
            "    return caller_sret(1);\n"
            "}\n",
            encoding="utf-8",
        )
        exe_out = Path(tmpdir) / ("tc0382.exe" if sys.platform == "win32" else "tc0382")
        c_stats = subprocess.run([comp, "-O1", "--ssa-stats", str(tmp_src)],
                                 capture_output=True, text=True)
        c_lower = subprocess.run([comp, "-O1", "--ssa-lower", str(tmp_src)],
                                 capture_output=True, text=True)
        c_exe = subprocess.run([comp, "-O1", "--ssa-codegen", "-o", str(exe_out), str(tmp_src)],
                               capture_output=True, text=True)
        if c_stats.returncode != 0 or c_lower.returncode != 0 or c_exe.returncode != 0:
            tc0382_err = (
                f"rc stats={c_stats.returncode} lower={c_lower.returncode} exe={c_exe.returncode}: "
                f"{(c_stats.stderr or c_lower.stderr or c_exe.stderr).strip()[:240]}"
            )
        else:
            r_exe = subprocess.run([str(exe_out)], capture_output=True, text=True)
            if r_exe.returncode != 42:
                tc0382_err = f"run rc={r_exe.returncode} (expected 42)"
            elif "func @caller_sret " not in c_stats.stdout:
                tc0382_err = f"caller_sret was skipped by SSA optimizer (incomplete?): {c_stats.stdout.strip()[:240]}"
            elif "func @caller_sret" not in c_lower.stdout:
                tc0382_err = f"caller_sret missing from --ssa-lower: {c_lower.stdout.strip()[:240]}"
            else:
                tc0382_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if tc0382_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0382_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0382_name, "Status": "FAIL", "Detail": tc0382_err})

    # TC-0383: local arrays emit SSA IR_LOAD(is_array=1) so ptr_add and array-param
    # calls stay complete in SSA IR (x64_ssa delegates is_array operands to x64_ir).
    tc0383_name = "ir_ssa/test_tc0383_ssa_local_array_param"
    tc0383_ok = False
    tc0383_err = ""
    tc0383_base = Path(__file__).resolve().parent.parent.parent / "build"
    tc0383_base.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="matum_tc0383_", dir=str(tc0383_base)) as tmpdir:
        tmp_src = Path(tmpdir) / "tc0383.mtm"
        tmp_src.write_text(
            "function sum_arr(a: i32[], n: i32): i32 {\n"
            "    let s: i32 = 0;\n"
            "    let i: i32 = 0;\n"
            "    while (i < n) {\n"
            "        s = s + a[i];\n"
            "        i = i + 1;\n"
            "    }\n"
            "    return s;\n"
            "}\n"
            "function caller_arr(): i32 {\n"
            "    let buf: i32[4];\n"
            "    buf[0] = 10;\n"
            "    buf[1] = 20;\n"
            "    buf[2] = 7;\n"
            "    buf[3] = 5;\n"
            "    let p: pointer(i32) = buf + 1;\n"
            "    let second: i32 = 0;\n"
            "    unsafe {\n"
            "        second = dereference(p);\n"
            "    }\n"
            "    return sum_arr(buf, 4) + (second - 20);\n"
            "}\n"
            "function main(): i32 {\n"
            "    return caller_arr();\n"
            "}\n",
            encoding="utf-8",
        )
        exe_out = Path(tmpdir) / ("tc0383.exe" if sys.platform == "win32" else "tc0383")
        c_stats = subprocess.run([comp, "-O1", "--ssa-stats", str(tmp_src)],
                                 capture_output=True, text=True)
        c_lower = subprocess.run([comp, "-O1", "--ssa-lower", str(tmp_src)],
                                 capture_output=True, text=True)
        c_exe = subprocess.run([comp, "-O1", "--ssa-codegen", "-o", str(exe_out), str(tmp_src)],
                               capture_output=True, text=True)
        if c_stats.returncode != 0 or c_lower.returncode != 0 or c_exe.returncode != 0:
            tc0383_err = (
                f"rc stats={c_stats.returncode} lower={c_lower.returncode} exe={c_exe.returncode}: "
                f"{(c_stats.stderr or c_lower.stderr or c_exe.stderr).strip()[:240]}"
            )
        else:
            r_exe = subprocess.run([str(exe_out)], capture_output=True, text=True)
            if r_exe.returncode != 42:
                tc0383_err = f"run rc={r_exe.returncode} (expected 42)"
            elif "func @caller_arr " not in c_stats.stdout:
                tc0383_err = f"caller_arr was skipped by SSA optimizer (incomplete?): {c_stats.stdout.strip()[:240]}"
            elif "func @caller_arr" not in c_lower.stdout:
                tc0383_err = f"caller_arr missing from --ssa-lower: {c_lower.stdout.strip()[:240]}"
            else:
                tc0383_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if tc0383_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0383_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0383_name, "Status": "FAIL", "Detail": tc0383_err})

    # TC-0384: functions taking array parameters (T[]) stay complete in SSA IR
    # (x64_ssa_func_supported delegates fn->params[i].is_array to x64_ir).
    tc0384_name = "ir_ssa/test_tc0384_ssa_array_param_entry"
    tc0384_ok = False
    tc0384_err = ""
    tc0384_base = Path(__file__).resolve().parent.parent.parent / "build"
    tc0384_base.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="matum_tc0384_", dir=str(tc0384_base)) as tmpdir:
        tmp_src = Path(tmpdir) / "tc0384.mtm"
        tmp_src.write_text(
            "function sum_arr384(a: i32[], n: i32): i32 {\n"
            "    let s: i32 = 0;\n"
            "    let i: i32 = 0;\n"
            "    while (i < n) {\n"
            "        s = s + a[i];\n"
            "        i = i + 1;\n"
            "    }\n"
            "    return s;\n"
            "}\n"
            "function main(): i32 {\n"
            "    let buf: i32[3];\n"
            "    buf[0] = 10;\n"
            "    buf[1] = 20;\n"
            "    buf[2] = 12;\n"
            "    return sum_arr384(buf, 3);\n"
            "}\n",
            encoding="utf-8",
        )
        exe_out = Path(tmpdir) / ("tc0384.exe" if sys.platform == "win32" else "tc0384")
        c_stats = subprocess.run([comp, "-O1", "--ssa-stats", str(tmp_src)],
                                 capture_output=True, text=True)
        c_lower = subprocess.run([comp, "-O1", "--ssa-lower", str(tmp_src)],
                                 capture_output=True, text=True)
        c_exe = subprocess.run([comp, "-O1", "--ssa-codegen", "-o", str(exe_out), str(tmp_src)],
                               capture_output=True, text=True)
        if c_stats.returncode != 0 or c_lower.returncode != 0 or c_exe.returncode != 0:
            tc0384_err = (
                f"rc stats={c_stats.returncode} lower={c_lower.returncode} exe={c_exe.returncode}: "
                f"{(c_stats.stderr or c_lower.stderr or c_exe.stderr).strip()[:240]}"
            )
        else:
            r_exe = subprocess.run([str(exe_out)], capture_output=True, text=True)
            if r_exe.returncode != 42:
                tc0384_err = f"run rc={r_exe.returncode} (expected 42)"
            elif "func @sum_arr384 " not in c_stats.stdout:
                tc0384_err = f"sum_arr384 was skipped by SSA optimizer (incomplete?): {c_stats.stdout.strip()[:240]}"
            elif "func @sum_arr384" not in c_lower.stdout:
                tc0384_err = f"sum_arr384 missing from --ssa-lower: {c_lower.stdout.strip()[:240]}"
            else:
                tc0384_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if tc0384_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0384_name, "Status": "PASS"})
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append({"Name": tc0384_name, "Status": "FAIL", "Detail": tc0384_err})

    # TC-0385 (Batch A): c"...", str.len, packed bitfields R/W, and dyn Trait 16B copies
    # stay complete in SSA IR (--ssa-stats + --ssa-lower) and execute identically under -O1 --ssa-codegen.
    tc0385_base = Path(__file__).resolve().parent.parent.parent / "build"
    tc0385_base.mkdir(parents=True, exist_ok=True)
    tc0385_cases = [
        (
            "ir_ssa/test_tc0385_ssa_cstr",
            "use_cstr385",
            "function use_cstr385(): i32 {\n"
            "    let s: cstr = c\"/a\";\n"
            "    let p: pointer(u8) = cast(pointer(u8), s);\n"
            "    unsafe {\n"
            "        if (dereference(p) == 47) { return 42; }\n"
            "    }\n"
            "    return 1;\n"
            "}\n"
            "function main(): i32 {\n"
            "    return use_cstr385();\n"
            "}\n",
            42,
            "func @use_cstr385 ",
        ),
        (
            "ir_ssa/test_tc0385_ssa_str_len",
            "use_str_len385",
            "function use_str_len385(s: str): i32 {\n"
            "    return to_i32(s.len);\n"
            "}\n"
            "function main(): i32 {\n"
            "    let s: str = \"hello\";\n"
            "    return use_str_len385(s);\n"
            "}\n",
            5,
            None,
        ),
        (
            "ir_ssa/test_tc0385_ssa_bitfield_rw",
            "use_bf385",
            "#[packed]\n"
            "struct Flags385 {\n"
            "    a: u8 : 3;\n"
            "    b: u8 : 5;\n"
            "}\n"
            "function use_bf385(x: u8, y: u8): i32 {\n"
            "    let f: Flags385;\n"
            "    f.a = x;\n"
            "    f.b = y;\n"
            "    return to_i32(f.a) + to_i32(f.b);\n"
            "}\n"
            "function main(): i32 {\n"
            "    return use_bf385(5, 17);\n"
            "}\n",
            22,
            None,
        ),
        (
            "ir_ssa/test_tc0385_ssa_dyn_copy",
            "use_dyn385",
            "trait Sink385 {\n"
            "    function emit(x: i32): i32;\n"
            "}\n"
            "struct NullSink385 {\n"
            "    acc: i32;\n"
            "}\n"
            "function emit(s: pointer(NullSink385), x: i32): i32 {\n"
            "    s.acc = s.acc + x;\n"
            "    return s.acc;\n"
            "}\n"
            "function use_dyn385(): i32 {\n"
            "    let ns: NullSink385;\n"
            "    ns.acc = 1;\n"
            "    let d: dynamic(Sink385) = as_dynamic(Sink385, address(ns));\n"
            "    let arr: dynamic(Sink385)[2];\n"
            "    arr[0] = d;\n"
            "    return arr[0].emit(41);\n"
            "}\n"
            "function main(): i32 {\n"
            "    return use_dyn385();\n"
            "}\n",
            42,
            None,
        ),
    ]
    for tc_name, fn_name, src_text, exp_rc, stats_needle in tc0385_cases:
        tc_ok = False
        tc_err = ""
        with tempfile.TemporaryDirectory(prefix="matum_tc0385_", dir=str(tc0385_base)) as tmpdir:
            tmp_src = Path(tmpdir) / "tc0385.mtm"
            tmp_src.write_text(src_text, encoding="utf-8")
            exe_out = Path(tmpdir) / ("tc0385.exe" if sys.platform == "win32" else "tc0385")
            c_stats = subprocess.run([comp, "-O1", "--ssa-stats", str(tmp_src)],
                                     capture_output=True, text=True)
            c_lower = subprocess.run([comp, "-O1", "--ssa-lower", str(tmp_src)],
                                     capture_output=True, text=True)
            c_exe = subprocess.run([comp, "-O1", "--ssa-codegen", "-o", str(exe_out), str(tmp_src)],
                                   capture_output=True, text=True)
            if c_stats.returncode != 0 or c_lower.returncode != 0 or c_exe.returncode != 0:
                tc_err = (
                    f"rc stats={c_stats.returncode} lower={c_lower.returncode} exe={c_exe.returncode}: "
                    f"{(c_stats.stderr or c_lower.stderr or c_exe.stderr).strip()[:240]}"
                )
            else:
                r_exe = subprocess.run([str(exe_out)], capture_output=True, text=True)
                if r_exe.returncode != exp_rc:
                    tc_err = f"run rc={r_exe.returncode} (expected {exp_rc})"
                elif stats_needle and stats_needle not in c_stats.stdout:
                    tc_err = f"{fn_name} was skipped by SSA optimizer (incomplete?): {c_stats.stdout.strip()[:240]}"
                elif f"func @{fn_name}" not in c_lower.stdout:
                    tc_err = f"{fn_name} missing from --ssa-lower: {c_lower.stdout.strip()[:240]}"
                elif tc_name.endswith("bitfield_rw") and "instrs=40->38" not in c_stats.stdout:
                    tc_err = f"bitfield_rw unexpected SSA stats: {c_stats.stdout.strip()[:240]}"
                else:
                    tc_ok = True
        res["Total"] = res.get("Total", 0) + 1
        if tc_ok:
            res["Passed"] = res.get("Passed", 0) + 1
            res.setdefault("Results", []).append({"Name": tc_name, "Status": "PASS"})
        else:
            res["Failed"] = res.get("Failed", 0) + 1
            res.setdefault("Results", []).append({"Name": tc_name, "Status": "FAIL", "Detail": tc_err})

    tr.emit_suite_result(res)
