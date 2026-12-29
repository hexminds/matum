"""tests/errdefer/test.py — ADR-0058 errdefer test suite."""
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "errdefer/errdefer_lifo",
        "File": "tests/errdefer/errdefer_lifo.mtm",
        "Type": "run",
        "ExpectOutput": "10\n1000\n201\n20\n200\n2000\n30\n3000\n301\n30\n300\n4000\n40\n5000\n40\n400",
    },
    {
        "Name": "errdefer/err_non_result",
        "File": "tests/errdefer/err_non_result.mtm",
        "Type": "compile_error",
        "ExpectErrors": "'errdefer' can only be used in a function returning a Result",
    },
    {
        "Name": "errdefer/err_return_in_errdefer",
        "File": "tests/errdefer/err_return_in_errdefer.mtm",
        "Type": "compile_error",
        "ExpectErrors": "'return' is not allowed inside an errdefer block",
    },
    {
        "Name": "errdefer/err_qmark_in_errdefer",
        "File": "tests/errdefer/err_qmark_in_errdefer.mtm",
        "Type": "compile_error",
        "ExpectErrors": "'?' is not allowed inside an errdefer block",
    },
    {
        "Name": "errdefer/err_break_in_errdefer",
        "File": "tests/errdefer/err_break_in_errdefer.mtm",
        "Type": "compile_error",
        "ExpectErrors": "'break' cannot exit an errdefer block",
    },
]


def _maybe_check_8086_reject():
    compiler = os.environ.get("MATUM_COMPILER", "")
    if not compiler:
        return []
    is_l2 = (os.path.basename(compiler).startswith("l2_stage")
             and compiler.endswith(".exe") == (sys.platform == "win32"))
    if not is_l2:
        return []
    src = ROOT / "tests" / "errdefer" / "err_non_result.mtm"
    proc = subprocess.run(
        [compiler, "--target=8086-rom", str(src), "-o", "nul"],
        capture_output=True, text=True, cwd=str(ROOT), timeout=30
    )
    out = (proc.stdout or "") + (proc.stderr or "")
    ok = (proc.returncode != 0) and ("'errdefer' is not supported on target 8086-rom" in out)
    return [(ok, "errdefer/err_8086_reject", out if not ok else "")]


if __name__ == "__main__":
    res = tr.invoke_test_cases(TEST_CASES, category="errdefer Cleanup (ADR-0058)")
    extra = _maybe_check_8086_reject()
    for ok, name, msg in extra:
        res["Total"] += 1
        if ok:
            res["Passed"] += 1
            print(f"  [PASS] {name}")
        else:
            res["Failed"] += 1
            print(f"  [FAIL] {name}: {msg.strip()[:200]}")
    tr.emit_suite_result(res)
