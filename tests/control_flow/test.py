"""tests/control_flow/test.py — migrated from tests/control_flow/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '1\n1\n1\n10\n1\n1',
  'Name': 'control_flow/test_control_flow',
  'File': 'tests/control_flow/test_control_flow.mtm',
  'Type': 'run'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='Control Flow'))
