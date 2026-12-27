"""tests/layout/test.py — migrated from tests/layout/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '24\n16\n10\n2\n33\n14',
  'Name': 'layout/layout_modes',
  'File': 'tests/layout/layout_modes.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'unknown layout',
  'Name': 'layout/err_invalid_layout',
  'File': 'tests/layout/err_invalid_layout.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'must precede a struct or class',
  'Name': 'layout/err_layout_on_func',
  'File': 'tests/layout/err_layout_on_func.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '9',
  'Name': 'layout/static_assert_ok',
  'File': 'tests/layout/static_assert_ok.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'static assertion failed',
  'Name': 'layout/err_static_assert',
  'File': 'tests/layout/err_static_assert.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '7\n16\n16\n16\n12\n19',
  'Name': 'layout/packed_align',
  'File': 'tests/layout/packed_align.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'align attribute requires N to be a power of two between 1 and 16',
  'Name': 'layout/err_align_bad_n',
  'File': 'tests/layout/err_align_bad_n.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'align attribute requires N to be a power of two between 1 and 16',
  'Name': 'layout/err_align_zero',
  'File': 'tests/layout/err_align_zero.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'align attribute requires N to be a power of two between 1 and 16',
  'Name': 'layout/err_align_large',
  'File': 'tests/layout/err_align_large.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'align attribute requires N to be a power of two between 1 and 16',
  'Name': 'layout/err_align_nonint',
  'File': 'tests/layout/err_align_nonint.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'align attribute must precede a struct or class',
  'Name': 'layout/err_align_on_func',
  'File': 'tests/layout/err_align_on_func.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'layout attribute must precede a struct or class',
  'Name': 'layout/err_packed_on_func',
  'File': 'tests/layout/err_packed_on_func.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'align attribute must precede a struct or class',
  'Name': 'layout/err_align_on_enum',
  'File': 'tests/layout/err_align_on_enum.mtm',
  'Type': 'compile_error'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='Struct Layout & size_of'))
