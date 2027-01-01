"""tests/dynamic_trait/test.py — ADR-0077 / CM-15 S1 tests."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "dynamic_trait/test_sizeof_dynamic",
        "File": "tests/dynamic_trait/test_sizeof_dynamic.mtm",
        "Type": "run",
        "ExpectOutput": "16\n8",
    },
    {
        "Name": "dynamic_trait/err_bare_trait",
        "File": "tests/dynamic_trait/err_bare_trait.mtm",
        "Type": "compile_error",
        "ExpectErrors": "cannot be used as a type",
    },
    {
        "Name": "dynamic_trait/err_empty_marker_trait",
        "File": "tests/dynamic_trait/err_empty_marker_trait.mtm",
        "Type": "compile_error",
        "ExpectErrors": "trait 'Marker' is not object-safe: empty marker trait",
    },
    {
        "Name": "dynamic_trait/err_generic_method_trait",
        "File": "tests/dynamic_trait/err_generic_method_trait.mtm",
        "Type": "compile_error",
        "ExpectErrors": "trait 'GenTrait' is not object-safe: generic method 'foo'",
    },
    {
        "Name": "dynamic_trait/err_missing_impl",
        "File": "tests/dynamic_trait/err_missing_impl.mtm",
        "Type": "compile_error",
        "ExpectErrors": "does not implement trait",
    },
    {
        "Name": "dynamic_trait/err_unknown_trait",
        "File": "tests/dynamic_trait/err_unknown_trait.mtm",
        "Type": "compile_error",
        "ExpectErrors": "unknown trait 'NoSuchTrait'",
    },
]


def check_rom8086_reject():
    compiler = tr.resolve_compiler()
    src = ROOT / "tests" / "dynamic_trait" / "err_rom8086_dynamic.mtm"
    work = ROOT / "tests" / "_test_tmp"
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=str(work)) as d:
        out = Path(d) / "out.bin"
        r = subprocess.run(
            [str(compiler), "--target=8086-rom", str(src), "-o", str(out)],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=30,
        )
    combined = (r.stdout or "") + (r.stderr or "")
    expected = "dynamic trait objects are not supported on 8086-rom"
    ok = r.returncode != 0 and expected in combined
    print(f"  [{'PASS' if ok else 'FAIL'}] dynamic_trait/err_rom8086_dynamic" + ("" if ok else f" (exit={r.returncode})"))
    return {
        "Name": "dynamic_trait/err_rom8086_dynamic",
        "Passed": ok,
        "Status": "PASS" if ok else "FAIL",
        "Output": combined.strip(),
    }


if __name__ == "__main__":
    res = tr.invoke_test_cases(TEST_CASES, category="dynamic_trait")
    rom = check_rom8086_reject()
    res["Results"].append(rom)
    if rom["Passed"]:
        res["Passed"] += 1
    else:
        res["Failed"] += 1
    res["Total"] += 1
    tr.emit_suite_result(res)
