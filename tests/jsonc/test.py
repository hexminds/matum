"""tests/jsonc/test.py — migrated from tests/jsonc/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'Env': {'MATUM_LIB_PATH': 'src/lib'},
  'ExpectOutput': '0\n5\n5\n3\nmatum31\n3\n1\n3.140\n4\n2\ncompilerjsonc2\n1\n0\nname3\n-1\n-1',
  'Name': 'jsonc/test_basic',
  'File': 'tests/jsonc/test_basic.mtm',
  'Type': 'run'},
 {'Env': {'MATUM_LIB_PATH': 'src/lib'},
  'ExpectOutput': '0\n3\n12\n0\n0\n2\n28\nexpected value1\n16\n5\nunterminated comment1\n11\n0\n1',
  'Name': 'jsonc/test_comments',
  'File': 'tests/jsonc/test_comments.mtm',
  'Type': 'run'},
 {'Env': {'MATUM_LIB_PATH': 'src/lib'},
  'ExpectOutput': 'empty1\n'
                  'empty input1\n'
                  '1\n'
                  'blank8\n'
                  'expected value1\n'
                  '4\n'
                  'unterminated3\n'
                  'unterminated string1\n'
                  '5\n'
                  'escape4\n'
                  'invalid escape1\n'
                  '4\n'
                  'hexshort4\n'
                  'invalid escape1\n'
                  '7\n'
                  'control2\n'
                  'syntax error1\n'
                  '3\n'
                  'comment5\n'
                  'unterminated comment1\n'
                  '8\n'
                  'colon7\n'
                  'expected colon1\n'
                  '6\n'
                  'key6\n'
                  'expected object key1\n'
                  '2\n'
                  'trailing9\n'
                  'trailing content1\n'
                  '6\n'
                  'gap8\n'
                  'expected value1\n'
                  '4\n'
                  'literal2\n'
                  'syntax error1\n'
                  '1\n'
                  'leadingzero2\n'
                  'syntax error1\n'
                  '2\n'
                  'dot2\n'
                  'syntax error1\n'
                  '3\n'
                  'minus2\n'
                  'syntax error1\n'
                  '2\n'
                  'exp2\n'
                  'syntax error1\n'
                  '3\n'
                  'comma6\n'
                  'expected object key1\n'
                  '2',
  'Name': 'jsonc/test_errors',
  'File': 'tests/jsonc/test_errors.mtm',
  'Type': 'run'},
 {'Env': {'MATUM_LIB_PATH': 'src/lib'},
  'ExpectOutput': '01\n'
                  '1\n'
                  '0\n'
                  '-121\n'
                  '1\n'
                  '-12\n'
                  '3.140\n'
                  '0\n'
                  '0\n'
                  '-0.250\n'
                  '0\n'
                  '0\n'
                  '1e30\n'
                  '0\n'
                  '0\n'
                  '2E-20\n'
                  '0\n'
                  '0\n'
                  '21474836471\n'
                  '1\n'
                  '2147483647\n'
                  '21474836481\n'
                  '0\n'
                  '0\n'
                  '-21474836471\n'
                  '1\n'
                  '-2147483647',
  'Name': 'jsonc/test_numbers',
  'File': 'tests/jsonc/test_numbers.mtm',
  'Type': 'run'},
 {'Env': {'MATUM_LIB_PATH': 'src/lib'},
  'ExpectOutput': '0\n{"a":[1,{"b":null}],"c":"x\\ty","d":false,"e":{},"f":[]}null',
  'Name': 'jsonc/test_print',
  'File': 'tests/jsonc/test_print.mtm',
  'Type': 'run'},
 {'Env': {'MATUM_LIB_PATH': 'src/lib'},
  'ExpectOutput': '0\n4\n10\nnesting too deep',
  'Name': 'jsonc/test_depth',
  'File': 'tests/jsonc/test_depth.mtm',
  'Type': 'run'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='JSONC Parser'))
