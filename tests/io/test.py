"""tests/io/test.py — migrated from tests/io/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': 'ABC\n123\ndone',
  'Name': 'io/test_stdio',
  'File': 'tests/io/test_stdio.mtm',
  'Type': 'run'},
 {'ExpectOutput': '42\n-7\n10000000000\nhi\n\nend',
  'Name': 'io/test_println',
  'File': 'tests/io/test_println.mtm',
  'Type': 'run'},
 {'Input': '你好, matum\n',
  'ExpectOutput': '13\n你好, matum',
  'Name': 'io/test_input',
  'File': 'tests/io/test_input.mtm',
  'Type': 'run_input'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='I/O'))
