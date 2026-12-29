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
 {'ExpectSsa': ['@main', 'new', 'delete', 'load_ind', 'store_ind', 'ret'],
  'Name': 'ir_ssa/test_ssa_new_delete',
  'File': 'tests/ir_ssa/test_ssa_new_delete.mtm',
  'Type': 'ssa_expect'},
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
  'Type': 'ssa_expect'}]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    if "l2_stage" in Path(comp).name.lower():
        print("[skip] ir_ssa 套件断言 C11 前端 --ssa 转储（自举前端不实现 --ssa，见 05-high-level-design.md §3）")
        tr.emit_suite_result({"Passed": 0, "Failed": 0, "Total": 0, "Results": []})
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, compiler=comp, category='Block-Argument SSA IR'))
