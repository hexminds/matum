"""tests/limits/test.py — migrated from tests/limits/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '7\n4999\n4999\n4999',
  'Name': 'limits/test_many_symbols',
  'File': 'tests/limits/test_many_symbols.mtm',
  'Type': 'run'},
 {'ExpectOutput': 'lit4999\n4999.5',
  'Name': 'limits/test_many_literals',
  'File': 'tests/limits/test_many_literals.mtm',
  'Type': 'run'},
 {'ExpectOutput': '5',
  'Name': 'limits/test_many_statements',
  'File': 'tests/limits/test_many_statements.mtm',
  'Type': 'run'},
 {'ExpectOutput': '599\n899',
  'Name': 'limits/test_big_frame_locals',
  'File': 'tests/limits/test_big_frame_locals.mtm',
  'Type': 'run'},
 {'ExpectOutput': '1200\n555\n2400\n4280\n632\n2141',
  'Name': 'limits/test_struct_many_fields',
  'File': 'tests/limits/test_struct_many_fields.mtm',
  'Type': 'run'},
 {'ExpectOutput': '6000\n6000\n4276\n1819',
  'Name': 'limits/test_field_pool_growth',
  'File': 'tests/limits/test_field_pool_growth.mtm',
  'Type': 'run'},
 {'ExpectOutput': '10\n279',
  'Name': 'limits/test_many_fn_sigs',
  'File': 'tests/limits/test_many_fn_sigs.mtm',
  'SkipCompiler': 'self-hosted',
  'Type': 'run'},
 {'ExpectOutput': '42\n42\n42',
  'Name': 'limits/test_nested_types',
  'File': 'tests/limits/test_nested_types.mtm',
  'Type': 'run'},
 {'Name': 'limits/test_runaway',
  'Type': 'run',
  'ExpectOutput': '[TIMEOUT after 2s]',
  'ExpectExit': -1,
  'TimeoutSec': 2,
  'File': 'tests/limits/test_runaway.mtm'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='Limits'))
