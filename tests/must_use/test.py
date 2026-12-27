"""tests/must_use/test.py — migrated from tests/must_use/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '42\n7\n10\n1\n99',
  'Name': 'must_use/must_use_ok',
  'File': 'tests/must_use/must_use_ok.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'unused return value of must_use',
  'Name': 'must_use/err_discard_func',
  'File': 'tests/must_use/err_discard_func.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'unused return value of must_use',
  'Name': 'must_use/err_discard_struct',
  'File': 'tests/must_use/err_discard_struct.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'must_use attribute cannot be applied to void function',
  'Name': 'must_use/err_must_use_void',
  'File': 'tests/must_use/err_must_use_void.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'must_use attribute must precede',
  'Name': 'must_use/err_must_use_target',
  'File': 'tests/must_use/err_must_use_target.mtm',
  'Type': 'compile_error'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='#[must_use] & Explicit Discard'))
