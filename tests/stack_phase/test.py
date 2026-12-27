"""tests/stack_phase/test.py — migrated from tests/stack_phase/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '2\n8\n8\n16\n8\n8\n8\n1\n8\n1\n8\n1\n8\n42\n8\n1\n8\n6\n8\n1\n2\n8',
  'Name': 'stack_phase/stack_phase',
  'File': 'tests/stack_phase/stack_phase.mtm',
  'Type': 'run'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='Stack Phase'))
