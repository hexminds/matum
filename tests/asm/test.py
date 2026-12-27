"""tests/asm/test.py — migrated from tests/asm/test.ps1 (TC-0181)."""
import sys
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

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='Inline Assembly'))
