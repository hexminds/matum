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
    import os
    import subprocess
    import tempfile

    res = tr.invoke_test_cases(TEST_CASES, category='Limits')
    comp = os.environ.get("MATUM_COMPILER") or tr.resolve_compiler()
    ext_ok = False
    ext_err = ""
    with tempfile.TemporaryDirectory(prefix="matum_limits_ext_", dir=str(ROOT / "build")) as td:
        tmp_src = Path(td) / "many_externs.mtm"
        out_asm = Path(td) / "many_externs.asm"
        lines = []
        for i in range(300):
            lines.append(f"extern function ext_fn_{i}(): i32;")
        for i in range(300):
            lines.append(f"extern let ext_var_{i}: i32;")
        lines.append("function main(): i32 {")
        lines.append("    let sum: i32 = 0;")
        lines.append("    unsafe {")
        for i in range(300):
            lines.append(f"        sum = sum + ext_fn_{i}();")
        for i in range(300):
            lines.append(f"        sum = sum + ext_var_{i};")
        lines.append("    }")
        lines.append("    return sum;")
        lines.append("}")
        tmp_src.write_text("\n".join(lines) + "\n", encoding="utf-8")
        c = subprocess.run(
            [comp, "-S", "-c", str(out_asm), str(tmp_src)],
            capture_output=True,
            text=True,
            timeout=60,
        )
        if c.returncode != 0:
            ext_err = f"compile rc={c.returncode}: {(c.stderr or c.stdout).strip()[:240]}"
        elif not out_asm.exists():
            ext_err = f"missing asm output: {out_asm}"
        else:
            asm = out_asm.read_text(encoding="utf-8", errors="replace")
            missing = [s for s in ("ext_fn_0", "ext_fn_299", "ext_var_0", "ext_var_299") if s not in asm]
            if missing:
                ext_err = f"missing symbols in asm (possible silent drop): {', '.join(missing)}"
            else:
                ext_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if ext_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append(
            {"Name": "limits/test_many_externs", "Status": "PASS"}
        )
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append(
            {"Name": "limits/test_many_externs", "Status": "FAIL", "Detail": ext_err}
        )
    tr.emit_suite_result(res)
