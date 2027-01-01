"""tests/utf8_types/test.py — ADR-0065 S1 (NP-10 / T3b) zero-heap str & rune."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "utf8_types/test_str_basic",
        "File": "tests/utf8_types/test_str_basic.mtm",
        "Type": "run",
        "ExpectOutput": "5\n6",
    },
    {
        "Name": "utf8_types/test_str_embedded_nul",
        "File": "tests/utf8_types/test_str_embedded_nul.mtm",
        "Type": "run",
        "ExpectOutput": "4\n5\n0\n1\n4\n4\n4\n4",
    },
    {
        "Name": "utf8_types/test_rune_basic",
        "File": "tests/utf8_types/test_rune_basic.mtm",
        "Type": "run",
        "ExpectOutput": "1\n0\n1\n65",
    },
    {
        "Name": "utf8_types/err_str_to_string",
        "File": "tests/utf8_types/err_str_to_string.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot implicitly convert 'str' to 'String'",
    },
    {
        "Name": "utf8_types/err_string_to_str",
        "File": "tests/utf8_types/err_string_to_str.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot implicitly convert 'String' to 'str'",
    },
    {
        "Name": "utf8_types/err_rune_to_int",
        "File": "tests/utf8_types/err_rune_to_int.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot implicitly convert 'rune' to integer type",
    },
    {
        "Name": "utf8_types/err_int_to_rune",
        "File": "tests/utf8_types/err_int_to_rune.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot implicitly convert integer type to 'rune'",
    },
    {
        "Name": "utf8_types/err_str_index",
        "File": "tests/utf8_types/err_str_index.mtm",
        "Type": "compile_error",
        "ExpectErrors": "str does not support direct indexing; use byte/utf8 helpers",
    },
    {
        "Name": "utf8_types/err_str_mutate",
        "File": "tests/utf8_types/err_str_mutate.mtm",
        "Type": "compile_error",
        "ExpectErrors": "str is immutable and cannot be mutated",
    },
    {
        "Name": "utf8_types/err_str_in_struct",
        "File": "tests/utf8_types/err_str_in_struct.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be stored in struct field 'text'",
    },
    {
        "Name": "utf8_types/err_str_global",
        "File": "tests/utf8_types/err_str_global.mtm",
        "Type": "compile_error",
        "ExpectErrors": "reference type cannot be used in global variable 'g_text'",
    },
    {
        "Name": "utf8_types/test_rune_literals",
        "File": "tests/utf8_types/test_rune_literals.mtm",
        "Type": "run",
        "ExpectOutput": "97\n10\n39\n92\n20013\n1\n128512\n1\n3",
    },
    {
        "Name": "utf8_types/test_string_as_str",
        "File": "tests/utf8_types/test_string_as_str.mtm",
        "Type": "run",
        "ExpectOutput": "5\n5",
    },
    {
        "Name": "utf8_types/test_str_ptr_arg",
        "File": "tests/utf8_types/test_str_ptr_arg.mtm",
        "Type": "run",
        "ExpectOutput": "146",
    },
    {
        "Name": "utf8_types/err_rune_empty",
        "File": "tests/utf8_types/err_rune_empty.mtm",
        "Type": "compile_error",
        "ExpectErrors": "invalid unicode scalar value in rune literal",
    },
    {
        "Name": "utf8_types/err_rune_multi",
        "File": "tests/utf8_types/err_rune_multi.mtm",
        "Type": "compile_error",
        "ExpectErrors": "invalid unicode scalar value in rune literal",
    },
    {
        "Name": "utf8_types/err_rune_surrogate",
        "File": "tests/utf8_types/err_rune_surrogate.mtm",
        "Type": "compile_error",
        "ExpectErrors": "invalid unicode scalar value in rune literal",
    },
    {
        "Name": "utf8_types/err_rune_overflow",
        "File": "tests/utf8_types/err_rune_overflow.mtm",
        "Type": "compile_error",
        "ExpectErrors": "invalid unicode scalar value in rune literal",
    },
    {
        "Name": "utf8_types/err_rune_unterminated",
        "File": "tests/utf8_types/err_rune_unterminated.mtm",
        "Type": "compile_error",
        "ExpectErrors": "invalid unicode scalar value in rune literal",
    },
]


if __name__ == "__main__":
    res = tr.invoke_test_cases(TEST_CASES, category="Utf8Types")
    comp = os.environ.get("MATUM_COMPILER") or str(ROOT / "build" / "debug" / "matumc.exe")
    fs_src = ROOT / "tests" / "utf8_types" / "test_str_freestanding.mtm"
    fs_ok = False
    fs_err = ""
    import re
    import shutil
    with tempfile.TemporaryDirectory(prefix="matum_utf8_fs_", dir=str(ROOT / "build")) as td:
        tmp_src = Path(td) / fs_src.name
        shutil.copy2(fs_src, tmp_src)
        out_asm = Path(td) / (fs_src.stem + ".asm")
        c = subprocess.run(
            [comp, "--target=x64-freestanding", str(tmp_src), "-S", "-c", str(out_asm)],
            capture_output=True,
            text=True,
            timeout=30,
        )
        if c.returncode != 0:
            fs_err = f"freestanding compile rc={c.returncode}: {(c.stderr or c.stdout).strip()[:200]}"
        elif not out_asm.exists():
            fs_err = f"missing asm output: {out_asm}"
        else:
            asm = out_asm.read_text(encoding="utf-8", errors="replace")
            bad = [sym for sym in ("malloc", "realloc", "free") if re.search(rf"\b{sym}\b", asm)]
            if bad:
                fs_err = f"unexpected heap symbols in freestanding asm: {', '.join(bad)}"
            else:
                fs_ok = True
    res["Total"] = res.get("Total", 0) + 1
    if fs_ok:
        res["Passed"] = res.get("Passed", 0) + 1
        res.setdefault("Results", []).append(
            {"Name": "utf8_types/test_str_freestanding_no_heap", "Status": "PASS"}
        )
    else:
        res["Failed"] = res.get("Failed", 0) + 1
        res.setdefault("Results", []).append(
            {
                "Name": "utf8_types/test_str_freestanding_no_heap",
                "Status": "FAIL",
                "Detail": fs_err,
            }
        )
    tr.emit_suite_result(res)
