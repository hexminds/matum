"""tests/strings/test.py — migrated from tests/strings/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '3\n98\n1\n0\nabc\nbc',
  'Name': 'strings/test_string',
  'File': 'tests/strings/test_string.mtm',
  'Type': 'run'},
 {'ExpectOutput': 'Hello, 世界! 🚀\n42\n中文：你好，matum！\n你好, 🚀\ngreeting = 你好，世界\nname = matum 🚀',
  'Name': 'strings/test_unicode',
  'File': 'tests/strings/test_unicode.mtm',
  'Type': 'run'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='Strings'))
