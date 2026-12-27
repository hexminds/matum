"""tests/defer/test.py — migrated from tests/defer/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '10\n21\n42\n321',
  'Name': 'defer/lifo_and_return',
  'File': 'tests/defer/lifo_and_return.mtm',
  'Type': 'run'},
 {'ExpectOutput': '24\n0',
  'Name': 'defer/loop_break_continue',
  'File': 'tests/defer/loop_break_continue.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'return is not allowed inside defer',
  'Name': 'defer/err_return_in_defer',
  'File': 'tests/defer/err_return_in_defer.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'cannot escape defer',
  'Name': 'defer/err_break_escape',
  'File': 'tests/defer/err_break_escape.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '11\n8\n22\n8\n5000000000\n8\n8\n1\n8\n21\n42\n8',
  'Name': 'defer/stack_align',
  'File': 'tests/defer/stack_align.mtm',
  'Type': 'run'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='Defer Cleanup'))
