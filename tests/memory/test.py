"""tests/memory/test.py — migrated from tests/memory/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '1\n42\n1\n7\n1\n0\n1\n0\n0\n1\n0\n65\n0\n0\n2\n3',
  'Name': 'memory/test_alloc',
  'File': 'tests/memory/test_alloc.mtm',
  'Type': 'run'},
 {'ExpectOutput': '1\n1\n5\n8\n1\n10\n16\n10\n104\n111\n-1\n0\n10\n16\n1\n10\n72\n104\n1',
  'Name': 'memory/test_bytebuffer',
  'File': 'tests/memory/test_bytebuffer.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n0\n1\n4\n1\n8\n0\n8\n3\n0\n3\n3\n3\n0\n8\n65\n1\n8',
  'Name': 'memory/test_strbuf',
  'File': 'tests/memory/test_strbuf.mtm',
  'Type': 'run'},
 {'ExpectOutput': '1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n10\n16\n0\n27\n0\n1\n99\n0\n1\n7\n1',
  'Name': 'memory/test_vec',
  'File': 'tests/memory/test_vec.mtm',
  'Type': 'run'},
 {'ExpectOutput': '65\n68\n65\n68\n65\n65\n68\n0\n3\n1\n0\n0',
  'Name': 'memory/test_views',
  'File': 'tests/memory/test_views.mtm',
  'Type': 'run'},
 {'ExpectOutput': '3',
  'Name': 'memory/test_utf8_result',
  'File': 'tests/memory/test_utf8_result.mtm',
  'Type': 'run'},
 {'ExpectOutput': '3',
  'Name': 'memory/test_result_prelude',
  'File': 'tests/memory/test_result_prelude.mtm',
  'Type': 'run'},
 {'ExpectOutput': '1\n'
                  '1\n'
                  '1\n'
                  '0\n'
                  '0\n'
                  '1\n'
                  '1\n'
                  '0\n'
                  '1\n'
                  '1\n'
                  '2\n'
                  '2\n'
                  '3\n'
                  '3\n'
                  '4\n'
                  '4\n'
                  '0\n'
                  '0\n'
                  '1\n'
                  '65\n'
                  '2\n'
                  '195\n'
                  '169\n'
                  '3\n'
                  '228\n'
                  '189\n'
                  '160\n'
                  '4\n'
                  '240\n'
                  '159\n'
                  '152\n'
                  '128\n'
                  '-1\n'
                  '-1\n'
                  '-1\n'
                  '-1\n'
                  '-1\n'
                  '0\n'
                  '65\n'
                  '1\n'
                  '20320\n'
                  '4\n'
                  '128512\n'
                  '8\n'
                  '0\n'
                  '8\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '8\n'
                  '9\n'
                  '0\n'
                  '0\n'
                  '660001\n'
                  '203210004\n'
                  '1285130008\n'
                  '655340008\n'
                  '655340001\n'
                  '655340002\n'
                  '655340003\n'
                  '655340002\n'
                  '655340002\n'
                  '660003\n'
                  '655340003\n'
                  '655340002\n'
                  '655340001\n'
                  '655340001\n'
                  '655340001\n'
                  '8\n'
                  '3\n'
                  '1',
  'Name': 'memory/test_utf8_primitives',
  'File': 'tests/memory/test_utf8_primitives.mtm',
  'Type': 'run'},
 {'ExpectOutput': '1\n'
                  '1\n'
                  '0\n'
                  '0\n'
                  '1\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '1\n'
                  '0\n'
                  '3\n'
                  '0\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '0\n'
                  '0\n'
                  '1\n'
                  '1\n'
                  '0\n'
                  '1\n'
                  '3\n'
                  '7\n'
                  '5\n'
                  '-1\n'
                  '-1\n'
                  '7\n'
                  '-1\n'
                  '-1\n'
                  '1\n'
                  '4\n'
                  '0\n'
                  '-1\n'
                  '-1\n'
                  '-1\n'
                  '1\n'
                  '0\n'
                  '8\n'
                  '-1\n'
                  '-1\n'
                  '-1',
  'Name': 'memory/test_utf8_views',
  'File': 'tests/memory/test_utf8_views.mtm',
  'Type': 'run'},
 {'ExpectOutput': '2\n66\n67\n1\n3\n228\n160\n4\n128\n1\n0\n11\n1\n4\n4\n4\n5\n5\n5\n1\n0\n7\n4',
  'Name': 'memory/test_str_slice_checked',
  'File': 'tests/memory/test_str_slice_checked.mtm',
  'Type': 'run'},
 {'ExpectOutput': '2\n'
                  '2\n'
                  '1\n'
                  '2\n'
                  '72\n'
                  '105\n'
                  '2\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '1\n'
                  '0\n'
                  '3\n'
                  '3\n'
                  '228\n'
                  '160\n'
                  '2\n'
                  '3\n'
                  '2\n'
                  '128\n'
                  '3\n'
                  '1\n'
                  '0\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '4\n'
                  '4\n'
                  '2\n'
                  '72\n'
                  '105\n'
                  '3\n'
                  '228\n'
                  '189\n'
                  '160\n'
                  '4\n'
                  '65\n'
                  '239\n'
                  '191\n'
                  '189\n'
                  '3\n'
                  '189\n'
                  '9\n'
                  '9\n'
                  '5\n'
                  '5\n'
                  '1\n'
                  '1\n'
                  '0\n'
                  '2\n'
                  '1\n'
                  '72\n'
                  '105\n'
                  '0\n'
                  '3\n'
                  '228\n'
                  '189\n'
                  '160\n'
                  '0\n'
                  '0\n'
                  '0\n'
                  '4\n'
                  '99\n'
                  '5\n'
                  '88\n'
                  '1\n'
                  '1\n'
                  '3\n'
                  '1\n'
                  '3\n'
                  '3',
  'Name': 'memory/test_cstr',
  'File': 'tests/memory/test_cstr.mtm',
  'Type': 'run'},
 {'ExpectOutput': '2\n65\n66\n0\n2\n1\n2\n0\n0\n3\n228\n189\n160\n0\n3\n4\n1',
  'Name': 'memory/test_cstring',
  'File': 'tests/memory/test_cstring.mtm',
  'Type': 'run'},
 {'ExpectOutput': '65\n66\n131\n228\n0\n-42\n67',
  'Name': 'memory/test_deref_match_arm',
  'File': 'tests/memory/test_deref_match_arm.mtm',
  'Type': 'run'},
 {'ExpectOutput': '42\n-1\n5000000000\n-99\n3065\n-7\n430\n-123',
  'Name': 'memory/test_core_option',
  'File': 'tests/memory/test_core_option.mtm',
  'Type': 'run'},
 {'ExpectOutput': '2\n2\n2\n-9\n42\n3\n3\n900\n34\n-5\n342',
  'Name': 'memory/test_core_slice',
  'File': 'tests/memory/test_core_slice.mtm',
  'Type': 'run'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='Memory Kernel'))
