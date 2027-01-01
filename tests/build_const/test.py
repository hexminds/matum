#!/usr/bin/env python3
"""tests/build_const/test.py — ADR-0082 / FR-38 / TC-0366 build_const suite.

Runs identically against the C11 stage0 compiler and the self-hosted L2
compiler (selected by tools/test.py --compiler). Expected outputs and
diagnostics are hand-derived from ADR-0082 and docs/low-level-design.md.
"""
from __future__ import annotations

import os
from pathlib import Path
import re
import subprocess
import sys

SUITE_DIR = Path(__file__).resolve().parent
ROOT = SUITE_DIR.parent.parent
SCRIPTS_DIR = ROOT / "tests" / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import test_runner as tr  # noqa: E402

PID = os.getpid()
TMP_REL = f"tests/_test_tmp/build_const-{PID}"
TMP = ROOT / TMP_REL
EXE_EXT = ".exe" if os.name == "nt" else ""


def main() -> int:
    tr.remove_path_safe(TMP, recurse=True)
    (TMP / "src").mkdir(parents=True, exist_ok=True)
    (TMP / "out").mkdir(parents=True, exist_ok=True)
    comp = tr.resolve_compiler("", ROOT)

    res: dict = {"Passed": 0, "Failed": 0, "Total": 0, "Results": []}

    def record(name: str, ctype: str, exp: str, act: str, ok: bool, cmd: str = "") -> None:
        tr.add_custom_result(res, f"build_const/{name}", ctype, exp, act, ok, command=cmd)

    def defs(*pairs: tuple[str, str]) -> list[str]:
        out: list[str] = []
        for k, v in pairs:
            out.extend(["--build-define", f"{k}={v}"])
        return out

    def norm_bytes(path: Path) -> bytes:
        return path.read_bytes().replace(b"\r\n", b"\n")

    def compile_src(name: str, src: Path, extra: list[str], out_exe: Path) -> tuple[int, str, bool]:
        cmd = [comp, *extra, "-o", str(out_exe), str(src)]
        rc, out, _err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=180)
        combined = tr._norm_nl(out).strip()
        if rc != 0 or to or not out_exe.is_file():
            record(name, "run", "compile exit=0", f"rc={rc} to={to}: {combined[:300]}", False,
                   " ".join(cmd))
            return rc, combined, False
        return rc, combined, True

    def run_exe(exe: Path) -> tuple[int, str, bool]:
        rc, outst, _err, to = tr.run_cmd([str(exe.resolve())], cwd=ROOT, timeout=60)
        return rc, tr._norm_nl(outst), to

    def run_case(name: str, src: Path, extra: list[str], expected: str) -> None:
        exe = TMP / "out" / f"{name}{EXE_EXT}"
        rc, comp_out, ok_c = compile_src(name, src, extra, exe)
        if not ok_c:
            return
        rrc, rout, rto = run_exe(exe)
        got = rout.strip()
        ok = rrc == 0 and not rto and got == expected
        act = got if ok else f"exit={rrc} to={rto} out={got!r}"
        record(name, "run", expected.replace("\n", "\\n"), act.replace("\n", "\\n"), ok,
               " ".join([comp, *extra, "-o", str(exe), str(src)]))

    # 1. Hosted String lowering (repeated occurrences of the same key).
    run_case("hosted_string", SUITE_DIR / "bc_hosted.mtm", defs(("APP_NAME", "matum")),
             "matum\nmatum")

    # 2. str-expected context (zero-heap fat pointer, local and direct argument).
    run_case("str_context", SUITE_DIR / "bc_str.mtm", defs(("APP_REV", "abcdef")), "6\n6")

    # 3. Empty value + unused define allowed; String and str lengths are both 0.
    empty_src = TMP / "src" / "bc_empty.mtm"
    empty_src.write_text(
        "function main(): i32 {\n"
        '    let a: str = build_const("EMPTY");\n'
        "    println(cast(i32, a.len));\n"
        '    let b: String = build_const("EMPTY");\n'
        "    let bv: str = b.as_str();\n"
        "    println(cast(i32, bv.len));\n"
        "    return 0;\n"
        "}\n",
        encoding="utf-8",
    )
    run_case("empty_value_unused_define", empty_src,
             defs(("EMPTY", ""), ("UNUSED_DEFINE", "ignored")), "0\n0")

    # 4. Injected bytes are never re-lexed: quotes, backslashes, spaces, '='.
    raw_src = TMP / "src" / "bc_raw.mtm"
    raw_src.write_text(
        "function main(): i32 {\n"
        '    println(build_const("RAW"));\n'
        '    println(build_const("EQ"));\n'
        "    return 0;\n"
        "}\n",
        encoding="utf-8",
    )
    raw_value = 'a"b\\c= d'
    run_case("value_not_relexed", raw_src, defs(("RAW", raw_value), ("EQ", "=x")),
             f"{raw_value}\n=x")

    # 5. UTF-8 value (multi-byte + symbol) passes through verbatim.
    utf8_src = TMP / "src" / "bc_utf8.mtm"
    utf8_src.write_text(
        "function main(): i32 {\n"
        '    println(build_const("UTF8"));\n'
        "    return 0;\n"
        "}\n",
        encoding="utf-8",
    )
    run_case("utf8_value", utf8_src, defs(("UTF8", "café ✓")), "café ✓")

    # 6. 256-byte value is accepted (upper boundary; 257 is a CLI error below).
    len_src = TMP / "src" / "bc_len.mtm"
    len_src.write_text(
        "function main(): i32 {\n"
        '    let s: String = build_const("LONG");\n'
        "    let sv: str = s.as_str();\n"
        "    println(cast(i32, sv.len));\n"
        "    return 0;\n"
        "}\n",
        encoding="utf-8",
    )
    run_case("value_256_boundary", len_src, defs(("LONG", "a" * 256)), "256")

    # 7. Lowered exactly like an equal string literal: byte-identical assembly.
    lit_s = TMP / "out" / "lit.s"
    bc_s = TMP / "out" / "bc.s"
    cmd_lit = [comp, "-S", "-c", str(lit_s), str(SUITE_DIR / "bc_lit.mtm")]
    cmd_bc = [comp, *defs(("KEY", "hello")), "-S", "-c", str(bc_s), str(SUITE_DIR / "bc_bc.mtm")]
    rc_l, out_l, _e, to_l = tr.run_cmd(cmd_lit, cwd=ROOT, timeout=120)
    rc_b, out_b, _e, to_b = tr.run_cmd(cmd_bc, cwd=ROOT, timeout=120)
    ok_eq = (rc_l == 0 and rc_b == 0 and not to_l and not to_b and lit_s.is_file() and bc_s.is_file()
             and norm_bytes(lit_s) == norm_bytes(bc_s))
    record("literal_equivalence", "run", "asm(build_const)==asm(equal literal)",
           f"rc={rc_l}/{rc_b} equal={ok_eq} {(out_l + out_b).strip()[:200]}", ok_eq,
           " ".join(cmd_bc))

    # 8. x64-freestanding: build_const lowers like an equal literal, zero heap.
    free_build_src = TMP / "src" / "free_bc.mtm"
    free_lit_src = TMP / "src" / "free_lit.mtm"
    free_build_src.write_text(
        "function slen(x: str): i32 {\n    return x.len;\n}\n"
        "function main(): i32 {\n    return slen(build_const(\"FREE_TAG\"));\n}\n",
        encoding="utf-8",
    )
    free_lit_src.write_text(
        "function slen(x: str): i32 {\n    return x.len;\n}\n"
        "function main(): i32 {\n    return slen(\"abc\");\n}\n",
        encoding="utf-8",
    )
    f_bc_s = TMP / "out" / "free_bc.s"
    f_lit_s = TMP / "out" / "free_lit.s"
    cmd_fb = [comp, "--target=x64-freestanding", *defs(("FREE_TAG", "abc")),
              "-S", "-c", str(f_bc_s), str(free_build_src)]
    cmd_fl = [comp, "--target=x64-freestanding", "-S", "-c", str(f_lit_s), str(free_lit_src)]
    rc_fb, out_fb, _e, to_fb = tr.run_cmd(cmd_fb, cwd=ROOT, timeout=120)
    rc_fl, out_fl, _e, to_fl = tr.run_cmd(cmd_fl, cwd=ROOT, timeout=120)
    asm_ok = rc_fb == 0 and rc_fl == 0 and not to_fb and not to_fl and f_bc_s.is_file() and f_lit_s.is_file()
    free_asm = tr._norm_nl(f_bc_s.read_text(encoding="utf-8", errors="replace")) if asm_ok else ""
    low_asm = free_asm.lower()
    heap_tokens = [t for t in ("malloc", "calloc", "realloc", "heapalloc", "alloc_heap") if t in low_asm]
    db_vals: list[int] = []
    for line in free_asm.splitlines():
        m = re.match(r"^\s*(?:[A-Za-z0-9_]+:)?\s*(?:[A-Za-z0-9_]+\s+)?db\s+(.+?)\s*$", line, re.I)
        if not m:
            continue
        for part in m.group(1).split(","):
            part = part.strip()
            if part.isdigit():
                db_vals.append(int(part))
    flat = ",".join(str(v) for v in db_vals)
    bytes_ok = ("97,98,99,0" in flat)
    eq_free = asm_ok and norm_bytes(f_bc_s) == norm_bytes(f_lit_s)
    ok_free = asm_ok and bytes_ok and not heap_tokens and eq_free
    record("freestanding_zero_heap", "run",
           "build_const == literal in x64-freestanding asm; bytes 97,98,99,0; no heap allocator",
           f"rc={rc_fb}/{rc_fl} equal={eq_free} bytes_ok={bytes_ok} heap={heap_tokens} "
           f"{(out_fb + out_fl).strip()[:200]}", ok_free, " ".join(cmd_fb))

    # 9. Multi-module package (--manifest): the define table reaches every unit.
    pkg = TMP / "pkg"
    pkg.mkdir(parents=True, exist_ok=True)
    (pkg / "matum.toml").write_text(
        '[package]\nname = "bcmulti"\nid = "test.bcmulti"\nversion = "0.1.0"\n\n'
        '[[module]]\nname = "libmod"\nsources = ["libmod.mtm"]\n\n'
        '[[module]]\nname = "mainmod"\ndeps = ["libmod"]\nsources = ["mainmod.mtm"]\n',
        encoding="utf-8",
    )
    (pkg / "libmod.mtm").write_bytes((SUITE_DIR / "bc_manifest_lib.mtm").read_bytes())
    (pkg / "mainmod.mtm").write_bytes((SUITE_DIR / "bc_manifest_main.mtm").read_bytes())
    mm_exe = TMP / "out" / f"manifest_multi{EXE_EXT}"
    mm_cmd = [comp, *defs(("APP_TAG", "abcde")), "--manifest", str(pkg / "matum.toml"),
              "-o", str(mm_exe)]
    rc_m, out_m, _e, to_m = tr.run_cmd(mm_cmd, cwd=ROOT, timeout=180)
    if rc_m == 0 and not to_m and mm_exe.is_file():
        rrc_m, rout_m, rto_m = run_exe(mm_exe)
        got_m = rout_m.strip()
        ok_m = rrc_m == 0 and not rto_m and got_m == "5\nabcde"
        act_m = got_m if ok_m else f"exit={rrc_m} to={rto_m} out={got_m!r}"
        record("manifest_multi_module", "run", "5\\nabcde", act_m.replace("\n", "\\n"), ok_m,
               " ".join(mm_cmd))
    else:
        record("manifest_multi_module", "run", "compile exit=0",
               f"rc={rc_m} to={to_m}: {tr._norm_nl(out_m).strip()[:300]}", False, " ".join(mm_cmd))

    # 10. Determinism: identical source + identical defines => byte-identical asm.
    det_a = TMP / "out" / "det_a.s"
    det_b = TMP / "out" / "det_b.s"
    da_cmd = [comp, *defs(("APP_NAME", "matum")), "-S", "-c", str(det_a),
              str(SUITE_DIR / "bc_hosted.mtm")]
    db_cmd = [comp, *defs(("APP_NAME", "matum")), "-S", "-c", str(det_b),
              str(SUITE_DIR / "bc_hosted.mtm")]
    rc_da, out_da, _e, to_da = tr.run_cmd(da_cmd, cwd=ROOT, timeout=120)
    rc_db, out_db, _e, to_db = tr.run_cmd(db_cmd, cwd=ROOT, timeout=120)
    ok_det = (rc_da == 0 and rc_db == 0 and not to_da and not to_db
              and det_a.is_file() and det_b.is_file()
              and norm_bytes(det_a) == norm_bytes(det_b))
    record("deterministic_output", "run", "two runs byte-identical",
           f"rc={rc_da}/{rc_db} equal={ok_det} {(out_da + out_db).strip()[:200]}", ok_det,
           " ".join(da_cmd))

    # 11. Source-level diagnostics (identical text on both frontends).
    neg_src_cases: list[tuple[str, str, int, str]] = [
        ("unknown_key",
         "function main(): i32 {\n"
         '    println(build_const("NO_SUCH"));\n'
         "    return 0;\n"
         "}\n",
         2, "unknown build_const key 'NO_SUCH'"),
        ("invalid_key_dash",
         "function main(): i32 {\n"
         '    println(build_const("bad-key"));\n'
         "    return 0;\n"
         "}\n",
         2, "invalid build_const key 'bad-key'"),
        ("invalid_key_digit",
         "function main(): i32 {\n"
         '    println(build_const("1BAD"));\n'
         "    return 0;\n"
         "}\n",
         2, "invalid build_const key '1BAD'"),
        ("invalid_key_empty",
         "function main(): i32 {\n"
         '    println(build_const(""));\n'
         "    return 0;\n"
         "}\n",
         2, "invalid build_const key ''"),
        ("non_literal_arg",
         "function main(): i32 {\n"
         '    let k: String = "K";\n'
         "    println(build_const(k));\n"
         "    return 0;\n"
         "}\n",
         3, "build_const requires a string literal key"),
    ]
    for name, code, line, msg in neg_src_cases:
        src = TMP / "src" / f"neg_{name}.mtm"
        src.write_text(code, encoding="utf-8")
        exe = TMP / "out" / f"neg_{name}{EXE_EXT}"
        try:
            exe.unlink()
        except OSError:
            pass
        cmd = [comp, "-o", str(exe), str(src)]
        rc, out, _err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=120)
        combined = tr._norm_nl(out)
        snippet = f"{src.name}:{line}: error: {msg}"
        ok = rc != 0 and not to and snippet in combined and not exe.exists()
        record(f"neg_{name}", "compile_error", snippet,
               f"rc={rc} " + (snippet if ok else combined.strip()[:400]), ok, " ".join(cmd))

    # 12. CLI diagnostics: non-zero exit, empty stdout, exact stderr line.
    valid_src = SUITE_DIR / "bc_hosted.mtm"

    def cli_neg(name: str, args: list[str], expected_line: str) -> None:
        exe = TMP / "out" / f"cli_{name}{EXE_EXT}"
        try:
            exe.unlink()
        except OSError:
            pass
        cmd = [comp, *args, "-o", str(exe), str(valid_src)]
        rc, outst, errst, to = tr.run_cmd(cmd, cwd=ROOT, timeout=120, merge_stderr=False)
        got_err = tr._norm_nl(errst).strip()
        ok = rc != 0 and not to and outst.strip() == "" and got_err == expected_line and not exe.exists()
        record(f"cli_{name}", "compile_error", f"stderr={expected_line}",
               f"rc={rc} stdout={outst.strip()[:100]!r} stderr={got_err[:200]!r}", ok,
               " ".join(cmd))

    cli_neg("malformed", ["--build-define", "NOEQUALS"],
            "error: malformed --build-define 'NOEQUALS' (expected NAME=VALUE)")
    cli_neg("invalid_name_digit", ["--build-define", "1NAME=x"],
            "error: invalid --build-define name '1NAME'")
    cli_neg("invalid_name_empty", ["--build-define", "=x"],
            "error: invalid --build-define name ''")
    cli_neg("invalid_name_char", ["--build-define", "BAD-NAME=x"],
            "error: invalid --build-define name 'BAD-NAME'")
    cli_neg("duplicate", ["--build-define", "DUP=1", "--build-define", "DUP=2"],
            "error: duplicate --build-define 'DUP'")
    cli_neg("overlong_value", ["--build-define", "LONG=" + "a" * 257],
            "error: --build-define value for 'LONG' exceeds 256 bytes")
    cli_neg("too_many", [x for i in range(65) for x in ("--build-define", f"V{i}=1")],
            "error: too many --build-define entries (max 64)")
    cli_neg("control_value", ["--build-define", "CTRL=a\tb"],
            "error: invalid --build-define value for 'CTRL' (must be valid UTF-8 without control bytes)")
    cli_neg("del_value", ["--build-define", "DEL=a\x7fb"],
            "error: invalid --build-define value for 'DEL' (must be valid UTF-8 without control bytes)")

    # Missing final argument (flag at end of argv).
    miss_exe = TMP / "out" / f"cli_missing_arg{EXE_EXT}"
    miss_cmd = [comp, "-S", "-c", str(TMP / "out" / "miss.s"), str(valid_src), "--build-define"]
    rc_mg, out_mg, err_mg, to_mg = tr.run_cmd(miss_cmd, cwd=ROOT, timeout=120, merge_stderr=False)
    exp_miss = "error: --build-define requires NAME=VALUE"
    got_miss = tr._norm_nl(err_mg).strip()
    ok_miss = rc_mg != 0 and not to_mg and out_mg.strip() == "" and got_miss == exp_miss
    record("cli_missing_arg", "compile_error", f"stderr={exp_miss}",
           f"rc={rc_mg} stdout={out_mg.strip()[:100]!r} stderr={got_miss[:200]!r}", ok_miss,
           " ".join(miss_cmd))

    # Invalid UTF-8 bytes cannot be represented in a Windows Unicode command line;
    # on POSIX hosts assert the dedicated diagnostic with raw byte argv.
    if os.name != "nt":
        bad_exe = TMP / "out" / "cli_bad_utf8"
        bcmd = [os.fsencode(comp), b"--build-define", b"BAD=\xff", b"-o", os.fsencode(str(bad_exe)),
                os.fsencode(str(valid_src))]
        proc = subprocess.run(bcmd, cwd=str(ROOT), stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              timeout=120, check=False)
        berr = proc.stderr.decode("utf-8", errors="replace").replace("\r\n", "\n").strip()
        bexp = "error: invalid --build-define value for 'BAD' (must be valid UTF-8 without control bytes)"
        bok = proc.returncode != 0 and proc.stdout.strip() == b"" and berr == bexp
        record("cli_invalid_utf8", "compile_error", f"stderr={bexp}",
               f"rc={proc.returncode} stdout={proc.stdout[:80]!r} stderr={berr[:200]!r}", bok,
               " ".join(x.decode("utf-8", "replace") for x in bcmd))

    try:
        return tr.emit_suite_result(res)
    finally:
        tr.remove_path_safe(TMP, recurse=True)


if __name__ == "__main__":
    raise SystemExit(main())
