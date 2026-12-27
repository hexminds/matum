"""tests/sys_exec/test.py — migrated from tests/sys_exec/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '0\n7\n-1\n1\n1\n8\n109\n115',
  'Name': 'sys_exec/exec_and_io',
  'File': 'tests/sys_exec/exec_and_io.mtm',
  'Type': 'run'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='System Primitives (CLI / File / Exec)'))
