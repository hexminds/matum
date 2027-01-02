#!/usr/bin/env python3
"""tests/avx2_vec/test.py — ADR-0084 S3 / TC-0376 C11 SSA AVX2/FMA loop auto-vectorization suite."""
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
TMP = ROOT / f"tests/_test_tmp/avx2_vec-{PID}"
EXE_EXT = ".exe" if os.name == "nt" else ""

PI_SRC = """
function compute_pi(n: i64): f64 {
    let one: f64 = 1.0;
    let half: f64 = 0.5;
    let four: f64 = 4.0;
    let fn_val: f64 = n;
    let step: f64 = one / fn_val;
    let sum: f64 = 0.0;
    let i: i64 = 0;
    while (i < n) {
        let fi: f64 = i;
        let x: f64 = (fi + half) * step;
        sum = sum + four / (one + x * x);
        i = i + 1;
    }
    return step * sum;
}

function main(): void {
    let v: f64 = compute_pi(10000);
    let ip: i64 = to_i64(v);
    let frac: i64 = to_i64((v - ip) * 1000000000.0 + 0.5);
    println(ip);
    println(frac);
}
"""

EDGE_SRC = """
function poly_sum(start: i64, n: i64): f64 {
    let one: f64 = 1.0;
    let two: f64 = 2.0;
    let sum: f64 = 0.0;
    let i: i64 = start;
    while (i < n) {
        let fi: f64 = i;
        sum = sum + (fi * two + one);
        i = i + 1;
    }
    return sum;
}

function main(): void {
    println(to_i64(poly_sum(0, 0)));
    println(to_i64(poly_sum(0, 1)));
    println(to_i64(poly_sum(0, 3)));
    println(to_i64(poly_sum(0, 4)));
    println(to_i64(poly_sum(0, 5)));
    println(to_i64(poly_sum(0, 7)));
    println(to_i64(poly_sum(0, 8)));
    println(to_i64(poly_sum(0, 9)));
    println(to_i64(poly_sum(0, 100)));
    println(to_i64(poly_sum(-3, 5)));
}
"""

INIT_SRC = """
function poly_sum_init(start: i64, n: i64, init: f64): f64 {
    let one: f64 = 1.0;
    let two: f64 = 2.0;
    let sum: f64 = init;
    let i: i64 = start;
    while (i < n) {
        let fi: f64 = i;
        sum = sum + (fi * two + one);
        i = i + 1;
    }
    return sum;
}

function main(): void {
    println(to_i64(poly_sum_init(0, 0, 10.0)));
    println(to_i64(poly_sum_init(0, 100, 5.0)));
}
"""

PI_EXPECTED = "3\n141592654"
# sum_{i=0}^{n-1} (2i + 1) = n^2; sum_{i=-3}^{4} (2i + 1) = -5 -3 -1 +1 +3 +5 +7 +9 = 16
EDGE_EXPECTED = "\n".join(["0", "1", "9", "16", "25", "49", "64", "81", "10000", "16"])
INIT_EXPECTED = "10\n10005"


def main() -> int:
    tr.remove_path_safe(TMP, recurse=True)
    (TMP / "src").mkdir(parents=True, exist_ok=True)
    (TMP / "out").mkdir(parents=True, exist_ok=True)
    comp = tr.resolve_compiler("", ROOT)
    is_l2 = tr.is_self_hosted_compiler(comp)

    res: dict = {"Passed": 0, "Failed": 0, "Total": 0, "Results": []}

    def record(name: str, ctype: str, exp: str, act: str, ok: bool, cmd: str = "") -> None:
        tr.add_custom_result(res, f"avx2_vec/{name}", ctype, exp, act, ok, command=cmd)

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
        missing = [m for m in must_have if not re.search(rf"(?m)^\s+{re.escape(m)}\b", body)]
        forbidden = [m for m in must_not if re.search(rf"(?m)^\s+{re.escape(m)}\b", body)]
        ok = (not missing and not forbidden)
        act = "ok" if ok else f"missing={missing} forbidden={forbidden}"
        record(name, "asm", f"has={must_have} not={must_not}", act, ok, " ".join(cmd))

    pi_src = write_src("pi", PI_SRC)
    edge_src = write_src("edge", EDGE_SRC)

    run_prog("pi_scalar_run", pi_src, PI_EXPECTED, ["-O1"])
    run_prog("edge_scalar_run", edge_src, EDGE_EXPECTED, ["-O1"])

    if not is_l2:
        init_src = write_src("init", INIT_SRC)
        check_asm("pi_default_no_avx", pi_src, [], ["vaddpd", "vmulpd", "vdivpd", "vfmadd213pd"], ["-O1"])
        check_asm("pi_avx2_asm", pi_src, ["vaddpd", "vmulpd", "vdivpd", "vextractf128", "vzeroupper"],
                  ["vfmadd213pd"], ["-O1", "--target-feature=+avx2"])
        check_asm("pi_fma_asm", pi_src, ["vaddpd", "vdivpd", "vfmadd213pd", "vextractf128", "vzeroupper"],
                  [], ["-O1", "--target-feature=+avx2,+fma"])
        check_asm("edge_fma_asm", edge_src, ["vfmadd213pd", "vzeroupper"], [], ["-O1", "--target-feature=+avx2,+fma"])
        run_prog("pi_avx2_run", pi_src, PI_EXPECTED, ["-O1", "--target-feature=+avx2"])
        run_prog("pi_fma_run", pi_src, PI_EXPECTED, ["-O1", "--target-feature=+avx2,+fma"])
        run_prog("edge_avx2_run", edge_src, EDGE_EXPECTED, ["-O1", "--target-feature=+avx2"])
        run_prog("edge_fma_run", edge_src, EDGE_EXPECTED, ["-O1", "--target-feature=+avx2,+fma"])
        # Non-zero f64 init passed in Win64 xmm2 slot; L2 tracked separately in BUG-184.
        run_prog("init_scalar_run", init_src, INIT_EXPECTED, ["-O1"])
        run_prog("init_fma_run", init_src, INIT_EXPECTED, ["-O1", "--target-feature=+avx2,+fma"])

    try:
        return tr.emit_suite_result(res)
    finally:
        tr.remove_path_safe(TMP, recurse=True)


if __name__ == "__main__":
    raise SystemExit(main())
