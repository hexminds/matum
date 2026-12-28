"""tests/asm/test.py — migrated from tests/asm/test.ps1 (TC-0181)."""
import os
import sys
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '1234\n1235',
  'Name': 'asm/test_inline_asm',
  'File': 'tests/asm/inline_asm.mtm',
  'Type': 'run'},
 {'ExpectOutput': '100\n25\n30',
  'Name': 'asm/test_inline_asm_features',
  'File': 'tests/asm/inline_asm_features.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'inline_asm_unterminated.mtm:3:5: error: unterminated asm block',
  'Name': 'asm/test_inline_asm_unterminated',
  'File': 'tests/asm/inline_asm_unterminated.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "inline_asm_no_brace.mtm:2:5: error: expected '{' after asm",
  'Name': 'asm/test_inline_asm_no_brace',
  'File': 'tests/asm/inline_asm_no_brace.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "inline_asm_ptr.mtm:7: error: inline asm: 'ptr' is not part of the inline asm "
                  'syntax',
  'Name': 'asm/test_inline_asm_ptr',
  'File': 'tests/asm/inline_asm_ptr.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'inline_asm_semicolon_comment.mtm:6: error: inline asm: invalid mnemonic',
  'Name': 'asm/test_inline_asm_semicolon_comment',
  'File': 'tests/asm/inline_asm_semicolon_comment.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "inline_asm_directive.mtm:6: error: inline asm: directive 'db' is not allowed in "
                  'inline asm',
  'Name': 'asm/test_inline_asm_directive',
  'File': 'tests/asm/inline_asm_directive.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'inline_asm_ambiguous.mtm:7: error: inline asm: operand size is ambiguous',
  'Name': 'asm/test_inline_asm_ambiguous',
  'File': 'tests/asm/inline_asm_ambiguous.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'inline_asm_block_comment.mtm:7: error: inline asm: unterminated block comment',
  'Name': 'asm/test_inline_asm_block_comment',
  'File': 'tests/asm/inline_asm_block_comment.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'inline_asm_symbol_index.mtm:8: error: inline asm: a symbol cannot be combined '
                  'with registers',
  'Name': 'asm/test_inline_asm_symbol_index',
  'File': 'tests/asm/inline_asm_symbol_index.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "inline_asm_seg_x64.mtm:7: error: inline asm: segment override 'es:' is only "
                  'supported on the 8086-rom target',
  'Name': 'asm/test_inline_asm_seg_x64',
  'File': 'tests/asm/inline_asm_seg_x64.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'inline_asm_far_x64.mtm:4: error: inline asm: far pointer operands are only '
                  'supported on the 8086-rom target',
  'Name': 'asm/test_inline_asm_far_x64',
  'File': 'tests/asm/inline_asm_far_x64.mtm',
  'Type': 'compile_error'}]

def _check_direct_rel_imm(res: dict) -> None:
    """TC-0204：Tatum 目标下 `[rel sym], imm` 直接渲染，不得再用 r11 包裹
    （tatum TC-472 / BUG-075 已修复 Mach-O PC32 addend 回写，规避已移除）。"""
    comp = tr.resolve_compiler()
    src = ROOT / "tests" / "asm" / "inline_asm.mtm"
    tmp = tr.new_test_work_dir(ROOT, "asm_shape")
    asm_file = tmp / f"shape_{uuid.uuid4().hex}.s"
    rc, out, _, _ = tr.run_cmd([comp, "-S", "-c", str(asm_file), str(src)], timeout=60)
    text = ""
    if asm_file.is_file():
        text = asm_file.read_text(encoding="utf-8", errors="replace")
    tr.remove_path_safe(asm_file)
    body = tr.asm_func_body(text, "main").lower()
    is_l2 = os.path.basename(comp).lower().startswith("l2_stage")
    if tr.get_host_caps()["asm_syntax"] == "masm":
        # C11 全局符号带 matum_g_ 前缀；L2 转换器直接输出原符号名（TC-0206 / BUG-086）。
        expects = ["add dword ptr [value], 1"] if is_l2 else ["add dword ptr [matum_g_value], 1"]
    else:
        # C11 显式渲染 `[rel sym]`；L2 转换器保留 Tatum 默认 RIP 相对的 `[sym]`。
        expects = ["add dword [value], 1"] if is_l2 else ["add dword [rel value], 1"]
    found = any(needle in body for needle in expects)
    has_r11 = ("push r11" in body) or ("lea r11" in body)
    ok = (rc == 0) and found and (not has_r11)
    detail = f"rc={rc}, expect_any={expects}, found={found}, r11_wrapper={has_r11}"
    tr.add_custom_result(
        res,
        "asm/inline_asm_direct_rel_imm",
        "run",
        f"{expects[0]} (no r11 wrapper)",
        detail,
        ok,
        command=" ".join([comp, "-S", "-c", "<asm>", str(src)]),
        output="" if ok else (body[:2000] if body else out),
    )


if __name__ == "__main__":
    result = tr.invoke_test_cases(TEST_CASES, category='Inline Assembly')
    _check_direct_rel_imm(result)
    tr.emit_suite_result(result)
