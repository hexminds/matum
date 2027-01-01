"""tests/dynamic_trait/test.py — ADR-0077 / CM-15 S1 + S2 tests."""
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
    {
        "Name": "dynamic_trait/test_heterogeneous_array",
        "File": "tests/dynamic_trait/test_heterogeneous_array.mtm",
        "Type": "run",
        "ExpectOutput": "",
        "ExpectExit": 4,
    },
    {
        "Name": "dynamic_trait/test_supertrait_dispatch",
        "File": "tests/dynamic_trait/test_supertrait_dispatch.mtm",
        "Type": "run",
        "ExpectOutput": "",
        "ExpectExit": 17,
    },
    {
        "Name": "dynamic_trait/test_value_receiver_thunk",
        "File": "tests/dynamic_trait/test_value_receiver_thunk.mtm",
        "Type": "run",
        "ExpectOutput": "",
        "ExpectExit": 42,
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


def check_freestanding_no_heap():
    compiler = tr.resolve_compiler()
    src = ROOT / "tests" / "dynamic_trait" / "test_freestanding_no_heap.mtm"
    work = ROOT / "tests" / "_test_tmp"
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=str(work)) as d:
        asm_out = Path(d) / "out.asm"
        r = subprocess.run(
            [str(compiler), "--target=x64-freestanding", "--no-runtime", "-S", "-c", str(asm_out), str(src)],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=30,
        )
        asm_text = asm_out.read_text(encoding="utf-8", errors="replace") if asm_out.exists() else ""
    combined = (r.stdout or "") + (r.stderr or "")
    has_vtbl = "__vtbl_Sink__" in asm_text
    has_heap = any(sym in asm_text for sym in ("malloc", "realloc", "free"))
    ok = r.returncode == 0 and has_vtbl and not has_heap
    detail = ""
    if not ok:
        detail = f" (exit={r.returncode}, has_vtbl={has_vtbl}, has_heap={has_heap})"
    print(f"  [{'PASS' if ok else 'FAIL'}] dynamic_trait/test_freestanding_no_heap{detail}")
    return {
        "Name": "dynamic_trait/test_freestanding_no_heap",
        "Passed": ok,
        "Status": "PASS" if ok else "FAIL",
        "Output": (combined + "\n" + detail).strip(),
    }


if __name__ == "__main__":
    res = tr.invoke_test_cases(TEST_CASES, category="dynamic_trait")
    for extra in (check_rom8086_reject(), check_freestanding_no_heap()):
        res["Results"].append(extra)
        if extra["Passed"]:
            res["Passed"] += 1
        else:
            res["Failed"] += 1
        res["Total"] += 1
    tr.emit_suite_result(res)
