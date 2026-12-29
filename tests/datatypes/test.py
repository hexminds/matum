"""tests/datatypes/test.py — migrated from tests/datatypes/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '1\n0\n2\n1\n1\n1',
  'Name': 'datatypes/test_bool',
  'File': 'tests/datatypes/integer/test_bool.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n255\n65\n127\n42\n155',
  'Name': 'datatypes/test_byte',
  'File': 'tests/datatypes/integer/test_byte.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n127\n100\n1\n42\n50\n30\n70',
  'Name': 'datatypes/test_i8',
  'File': 'tests/datatypes/integer/test_i8.mtm',
  'Type': 'run'},
 {'ExpectOutput': '-1\n0\n-128\n-64\n-300\n-200\n200\n128\n60000\n-5000000001',
  'Name': 'datatypes/test_narrow_signed',
  'File': 'tests/datatypes/integer/test_narrow_signed.mtm',
  'Type': 'run'},
 {'ExpectOutput': '44\n45\n255\n-1\n-705032704\n4294967295\n-5\n65531\n-1\n255',
  'Name': 'datatypes/test_integer_cast',
  'File': 'tests/datatypes/integer/test_integer_cast.mtm',
  'Type': 'run'},
 {'ExpectOutput': '-1\n1\n-2147483648\n4294967295\n-1\n-2\n255\n-1\n4294967295\n-2\n'
                  '-7\n-5\n65531\n5\n4294967295\n44\n-1\n4294967295\n-56',
  'Name': 'datatypes/test_cast_widths',
  'File': 'tests/datatypes/integer/test_cast_widths.mtm',
  'Type': 'run'},
 {'ExpectOutput': '1\n'
                  '2000000000\n'
                  '1000000000\n'
                  '1\n'
                  '1\n'
                  '-4\n'
                  '3705032704\n'
                  '4294967295\n'
                  '3999999992\n'
                  '1\n'
                  '-10000\n'
                  '300',
  'Name': 'datatypes/test_unsigned_ops',
  'File': 'tests/datatypes/integer/test_unsigned_ops.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n32767\n1000\n100\n1000\n2000\n800\n1000',
  'Name': 'datatypes/test_i16',
  'File': 'tests/datatypes/integer/test_i16.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n2147483647\n-1\n-100000\n42\n300000\n10000\n2',
  'Name': 'datatypes/test_i32',
  'File': 'tests/datatypes/integer/test_i32.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n100000\n-1\n-50000\n42\n300000\n10000',
  'Name': 'datatypes/test_i64',
  'File': 'tests/datatypes/integer/test_i64.mtm',
  'Type': 'run'},
 {'ExpectOutput': '4294967296\n'
                  '4294967297\n'
                  '4294967295\n'
                  '12884901888\n'
                  '613566756\n'
                  '4\n'
                  '8589934592\n'
                  '1073741824\n'
                  '-4294967296\n'
                  '-4294967291\n'
                  '-1431655765\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '4294967301\n'
                  '1\n'
                  '1073741824\n'
                  '1\n'
                  '4611686018427387904\n'
                  '808\n'
                  '1\n'
                  '-1',
  'Name': 'datatypes/test_i64_wide',
  'File': 'tests/datatypes/integer/test_i64_wide.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n255\n127\n128\n42\n150\n100',
  'Name': 'datatypes/test_u8',
  'File': 'tests/datatypes/integer/test_u8.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n65535\n1000\n32768\n42\n800\n1000',
  'Name': 'datatypes/test_u16',
  'File': 'tests/datatypes/integer/test_u16.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n50000\n100000\n2147483647\n42\n300000\n10000',
  'Name': 'datatypes/test_u32',
  'File': 'tests/datatypes/integer/test_u32.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n2147483647\n3000000000\n4294967295\n705032704\n4294967295\n3000000000',
  'Name': 'datatypes/test_u32_print',
  'File': 'tests/datatypes/integer/test_u32_print.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n200000\n42\n100000\n300000\n10000',
  'Name': 'datatypes/test_u64',
  'File': 'tests/datatypes/integer/test_u64.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n1024\n65536\n42\n300\n0\n-512\n42\n700',
  'Name': 'datatypes/test_usize_isize',
  'File': 'tests/datatypes/integer/test_usize_isize.mtm',
  'Type': 'run'},
 {'ExpectOutput': '255\n65535\n123456\n654321\n1234\n-123456\n123456789\n1\n1\n1\n1\n1\n1\n1',
  'Name': 'datatypes/test_type_aliases',
  'File': 'tests/datatypes/integer/test_type_aliases.mtm',
  'Type': 'run'},
 {'ExpectOutput': '42\n100000\n255\n50000\n1\n65\n1024\n512\n99\n100',
  'Name': 'datatypes/test_global_typed',
  'File': 'tests/datatypes/integer/test_global_typed.mtm',
  'Type': 'run'},
 {'ExpectOutput': '30\n10\n3000\n300\n150\n30\n60000\n0\n1\n200\n30\n-42\n-10',
  'Name': 'datatypes/test_type_functions',
  'File': 'tests/datatypes/integer/test_type_functions.mtm',
  'Type': 'run'},
 {'ExpectOutput': '42\n-100\n0\n65\n66\n0\n30\n30',
  'Name': 'datatypes/test_legacy',
  'File': 'tests/datatypes/integer/test_legacy.mtm',
  'Type': 'run'},
 {'ExpectOutput': '10\n20\n30\nlocal11\n32\nglobal',
  'Name': 'datatypes/test_struct',
  'File': 'tests/datatypes/test_struct.mtm',
  'Type': 'run'},
 {'ExpectOutput': '3\n4\n12\nmade41\n3\n3\n12\n4\n7\n71\n42\n4\n32',
  'Name': 'datatypes/test_struct_by_value',
  'File': 'tests/datatypes/test_struct_by_value.mtm',
  'Type': 'run'},
 {'ExpectOutput': '5\n10000000000\n3\n10000000018',
  'Name': 'datatypes/test_struct_by_value_spill',
  'File': 'tests/datatypes/test_struct_by_value_spill.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'test_struct_by_value_err.mtm:16: error: struct type mismatch in argument 1: '
                  "expected 'Alpha', got 'Beta'",
  'Name': 'datatypes/test_struct_by_value_err',
  'File': 'tests/datatypes/test_struct_by_value_err.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '10\n15\n65535\n20\n1\n65535',
  'Name': 'datatypes/test_enum_to_number',
  'File': 'tests/datatypes/test_enum_to_number.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n3\n42\n100\n30\n25',
  'Name': 'datatypes/test_f32',
  'File': 'tests/datatypes/float/test_f32.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n7\n42\n100\n30\n25',
  'Name': 'datatypes/test_f64',
  'File': 'tests/datatypes/float/test_f64.mtm',
  'Type': 'run'},
 {'ExpectOutput': '1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1',
  'Name': 'datatypes/test_float_conversion',
  'File': 'tests/datatypes/float/test_float_conversion.mtm',
  'Type': 'run'},
 {'ExpectOutput': '3.14\n-1.25\n3\n0\n0.333333\n0.0001\n10\n2.5\n3.14',
  'Name': 'datatypes/test_float_print',
  'File': 'tests/datatypes/float/test_float_print.mtm',
  'Type': 'run'},
 {'ExpectOutput': 'nan\ninf\n-inf\n1e+16\n1.234568e+19\n1234567890123456',
  'Name': 'datatypes/test_float_print_special',
  'File': 'tests/datatypes/float/test_float_print_special.mtm',
  'Type': 'run'},
 {'ExpectOutput': '3\n-2\n-56\n7\n255\n9007199254740992\n4464',
  'Name': 'datatypes/test_float_int_cast',
  'File': 'tests/datatypes/float/test_float_int_cast.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'test_float_cast_err.mtm:4: error: cast requires a pointer or integer source and '
                  'target type',
  'Name': 'datatypes/test_float_cast_err',
  'File': 'tests/datatypes/float/test_float_cast_err.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '2\n-3\n-56\n7\n5\n-6\n9\n4\n3',
  'Name': 'datatypes/test_float_int_assign',
  'File': 'tests/datatypes/float/test_float_int_assign.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n1\n0\n0\n0\n0\n0\n1\n0\n1\n1\n0\n1\n1\n1\n0',
  'Name': 'datatypes/test_float_nan_compare',
  'File': 'tests/datatypes/float/test_float_nan_compare.mtm',
  'Type': 'run'},
 {'ExpectOutput': '10\n30\n20',
  'Name': 'datatypes/test_scope_enum',
  'File': 'tests/datatypes/test_scope_enum.mtm',
  'Type': 'run'},
 {'ExpectOutput': '0\n1\n2',
  'Name': 'datatypes/test_payload_enum',
  'File': 'tests/datatypes/test_payload_enum.mtm',
  'Type': 'run'},
 {'ExpectOutput': '42\n107\n99\n151\n100\n99\n99\n177\n132\n198\n246\n100\n30\n20',
  'Name': 'datatypes/test_payload_enum_by_value',
  'File': 'tests/datatypes/test_payload_enum_by_value.mtm',
  'Type': 'run'},
 {'ExpectOutput': '129\n316',
  'Name': 'datatypes/test_payload_enum_by_value_spill',
  'File': 'tests/datatypes/test_payload_enum_by_value_spill.mtm',
  'Type': 'run'},
 {'ExpectOutput': '42\n107\n109\n10000000000\n7000000006\n-5\n1234\n58',
  'Name': 'datatypes/test_payload_enum_by_value_direct',
  'File': 'tests/datatypes/test_payload_enum_by_value_direct.mtm',
  'Type': 'run'},
 {'ExpectOutput': '10000000001\n-10000000000\n-4\n243\n240\n7\n33\n101\n44\n8453',
  'Name': 'datatypes/test_payload_enum_by_value_agg',
  'File': 'tests/datatypes/test_payload_enum_by_value_agg.mtm',
  'Type': 'run'},
 {'ExpectOutput': '16\n'
                  '16\n'
                  '16\n'
                  '1\n'
                  '1\n'
                  '0\n'
                  '-1\n'
                  '1\n'
                  '-1\n'
                  '4294967297\n'
                  '4294967295\n'
                  '1\n'
                  '1\n'
                  '-1\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '0\n'
                  '42',
  'Name': 'datatypes/test_i128_s2',
  'File': 'tests/datatypes/integer/test_i128_s2.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'error: cast between i128/u128 and floating point is not supported',
  'Name': 'datatypes/test_i128_s2_unsupported',
  'File': 'tests/datatypes/integer/test_i128_s2_unsupported.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '6\n'
                  '3\n'
                  '333333\n'
                  '1\n'
                  '-333333\n'
                  '-1\n'
                  '-333333\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '1\n'
                  '9223372036854775807\n'
                  '1\n'
                  '-1\n'
                  '-64\n'
                  '-1\n'
                  '-1\n'
                  '255\n'
                  '170\n'
                  '85\n'
                  '1450\n'
                  '1\n'
                  '2\n'
                  '1024\n'
                  '1\n'
                  '1\n'
                  '-1\n'
                  '-1\n'
                  '-21\n'
                  '1',
  'Name': 'datatypes/test_i128_s3_arith',
  'File': 'tests/datatypes/integer/test_i128_s3_arith.mtm',
  'Type': 'run'},
 {'ExpectOutput': '1\n1\n5\n-6\n1\n1\n1\n-5\n1\n-5\n1\n1',
  'Name': 'datatypes/test_i128_s3_mem',
  'File': 'tests/datatypes/integer/test_i128_s3_mem.mtm',
  'Type': 'run'},
 {'ExpectOutput': '1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n3\n12\n9\n1\n1\n1\n1\n1\n1\n1',
  'Name': 'datatypes/test_i128_s3_abi',
  'File': 'tests/datatypes/integer/test_i128_s3_abi.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'test_i128_s2_overflow.mtm:3: error: integer literal out of range for u128',
  'Name': 'datatypes/test_i128_s2_overflow',
  'File': 'tests/datatypes/integer/test_i128_s2_overflow.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '-2147483648\n-2147483647',
  'Name': 'datatypes/test_print_int_min',
  'File': 'tests/datatypes/integer/test_print_int_min.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'cast target must be a pointer, function, or integer type',
  'Name': 'datatypes/err_cast_to_f64',
  'File': 'tests/datatypes/integer/err_cast_to_f64.mtm',
  'Type': 'compile_error'}]

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='Data Types'))
