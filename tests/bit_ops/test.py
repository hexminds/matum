#!/usr/bin/env python3
"""tests/bit_ops/test.py — ADR-0084 S2 / TC-0375 bit-manipulation intrinsics & -O1 cmov* suite."""
from __future__ import annotations

import os
from pathlib import Path
import re
import sys

SUITE_DIR = Path(__file__).resolve().parent
ROOT = SUITE_DIR.parent.parent
SCRIPTS_DIR = ROOT / "tests" / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import test_runner as tr  # noqa: E402

PID = os.getpid()
TMP = ROOT / f"tests/_test_tmp/bit_ops-{PID}"
EXE_EXT = ".exe" if os.name == "nt" else ""

BIT_OPS_SRC = """
function main(): void {
    let z: u64 = 0;
    let one: u64 = 1;
    let eight: u64 = 8;
    let msb: u64 = 1;
    msb = msb << 63;
    let all1: u64 = 0;
    all1 = all1 - 1;
    let pat: u64 = 1085102592571150095;
    let b8: u8 = 170;
    let w32: u32 = 16;

    println(popcnt(z));
    println(popcnt(one));
    println(popcnt(msb));
    println(popcnt(all1));
    println(popcnt(pat));
    println(popcnt(b8));

    println(tzcnt(z));
    println(tzcnt(one));
    println(tzcnt(eight));
    println(tzcnt(msb));
    println(tzcnt(w32));

    println(lzcnt(z));
    println(lzcnt(one));
    println(lzcnt(eight));
    println(lzcnt(msb));
    println(lzcnt(all1));
    println(lzcnt(b8));
}
"""

BIT_OPS_EXPECTED = "\n".join([
    "0", "1", "1", "64", "32", "4",
    "64", "0", "3", "63", "4",
    "64", "63", "60", "0", "0", "56",
])

CMOV_SRC = """
function sel(cond: i64, a: i64, b: i64): i64 {
    let x: i64 = a;
    if (cond) {
        x = b;
    }
    return x;
}

function main(): void {
    println(sel(0, 11, 22));
    println(sel(1, 11, 22));
    println(sel(5, 99, 7));
}
"""

CMOV_EXPECTED = "11\n22\n7"


def main() -> int:
    tr.remove_path_safe(TMP, recurse=True)
    (TMP / "src").mkdir(parents=True, exist_ok=True)
    (TMP / "out").mkdir(parents=True, exist_ok=True)
    comp = tr.resolve_compiler("", ROOT)
    is_l2 = tr.is_self_hosted_compiler(comp)

    res: dict = {"Passed": 0, "Failed": 0, "Total": 0, "Results": []}

    def record(name: str, ctype: str, exp: str, act: str, ok: bool, cmd: str = "") -> None:
        tr.add_custom_result(res, f"bit_ops/{name}", ctype, exp, act, ok, command=cmd)

    def write_src(name: str, text: str) -> Path:
        p = TMP / "src" / f"{name}.mtm"
        p.write_text(text, encoding="utf-8")
        return p

    def run_prog(name: str, src: Path, expected: str, extra: list[str] | None = None) -> None:
        exe = TMP / "out" / f"{name}{EXE_EXT}"
        cmd = [comp, *(extra or []), "-o", str(exe), str(src)]
        rc, out, err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=180)
        comp_out = tr._norm_nl(out + err).strip()
        if rc != 0 or to or not exe.is_file():
            record(name, "run", expected.replace("\n", "\\n"),
                   f"compile rc={rc} to={to}: {comp_out[:500]}", False, " ".join(cmd))
            return
        rrc, rout, rerr, rto = tr.run_cmd([str(exe.resolve())], cwd=ROOT, timeout=60)
        got = tr._norm_nl(rout).strip()
        ok = (rrc == 0 and not rto and got == expected.strip())
        act = got if ok else f"exit={rrc} to={rto} out={got!r} err={tr._norm_nl(rerr)[:300]!r}"
        record(name, "run", expected.replace("\n", "\\n"), act.replace("\n", "\\n"), ok, " ".join(cmd))

    def check_asm(name: str, src: Path, must_have: list[str], must_not: list[str],
                  extra: list[str] | None = None) -> None:
        if is_l2:
            asm = TMP / "out" / f"{name}.asm"
            if asm.exists():
                asm.unlink()
            cmd = [comp, *(extra or []), str(src), "-S", str(asm)]
        else:
            asm = src.with_suffix(".asm")
            if asm.exists():
                asm.unlink()
            cmd = [comp, *(extra or []), "-S", str(src)]
        rc, out, err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=180)
        if rc != 0 or to or not asm.is_file():
            record(name, "asm", f"has={must_have} not={must_not}",
                   f"compile rc={rc} to={to}: {tr._norm_nl(out + err)[:400]}", False, " ".join(cmd))
            return
        body = asm.read_text(encoding="utf-8", errors="replace")
        # Match mnemonics at instruction position so comments/symbol names don't interfere.
        missing = [m for m in must_have if not re.search(rf"(?m)^\s+{re.escape(m)}\b", body)]
        forbidden = [m for m in must_not if re.search(rf"(?m)^\s+{re.escape(m)}\b", body)]
        ok = (not missing and not forbidden)
        act = "ok" if ok else f"missing={missing} forbidden={forbidden}"
        record(name, "asm", f"has={must_have} not={must_not}", act, ok, " ".join(cmd))

    def check_err(name: str, code: str, expected_msg: str) -> None:
        src = write_src(name, code)
        exe = TMP / "out" / f"{name}{EXE_EXT}"
        cmd = [comp, "-o", str(exe), str(src)]
        rc, out, err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=180)
        combined = tr._norm_nl(out + err).strip()
        ok = (rc != 0 and not to and expected_msg in combined)
        record(name, "compile_error", expected_msg, combined[:300], ok, " ".join(cmd))

    bit_src = write_src("bit_ops", BIT_OPS_SRC)
    run_prog("swar_run", bit_src, BIT_OPS_EXPECTED)
    run_prog("hw_run", bit_src, BIT_OPS_EXPECTED, ["--target-feature=+popcnt,+bmi1,+lzcnt"])
    check_asm("swar_asm", bit_src, [], ["popcnt", "tzcnt", "lzcnt", "cpuid"])
    check_asm("hw_asm", bit_src, ["popcnt", "tzcnt", "lzcnt"], ["cpuid"],
              ["--target-feature=+popcnt,+bmi1,+lzcnt"])
    check_asm("popcnt_only_asm", bit_src, ["popcnt"], ["tzcnt", "lzcnt", "cpuid"],
              ["--target-feature=+popcnt"])

    check_err("popcnt_arity_err", "function main(): void { let x: u64 = popcnt(); }\n", "popcnt() requires 1 argument")
    check_err("tzcnt_arity_err", "function main(): void { let x: u64 = tzcnt(1, 2); }\n", "tzcnt() requires 1 argument")
    check_err("lzcnt_arity_err", "function main(): void { let x: u64 = lzcnt(); }\n", "lzcnt() requires 1 argument")
    check_err("popcnt_non_int_err", "function main(): void { let x: u64 = popcnt(1.5); }\n", "popcnt() requires an integer argument")
    check_err("tzcnt_bool_err", "function main(): void { let b: bool = (1 == 1); let x: u64 = tzcnt(b); }\n", "tzcnt() requires an integer argument")

    cmov_src = write_src("cmov", CMOV_SRC)
    run_prog("cmov_run", cmov_src, CMOV_EXPECTED, ["-O1"])
    if not is_l2:
        check_asm("cmov_o1_asm", cmov_src, ["cmovne"], [], ["-O1"])

    try:
        return tr.emit_suite_result(res)
    finally:
        tr.remove_path_safe(TMP, recurse=True)


if __name__ == "__main__":
    raise SystemExit(main())
