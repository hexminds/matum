#!/usr/bin/env python3
"""tests/version/test.py — ADR-0082 / FR-38 / TC-0366 version identity suite.

Checks `-V`/`--version`, the `--help` banner, `tools/version.py` (`--check`,
`--print`, `--header`) and cross-frontend identity equality. The expected
version prefix is derived at runtime from CMakeLists.txt / compiler/matum.toml
(never hardcoded).
"""
from __future__ import annotations

import os
from pathlib import Path
import re
import sys

SUITE_DIR = Path(__file__).resolve().parent
ROOT = SUITE_DIR.parent.parent
SCRIPTS_DIR = ROOT / "tests" / "scripts"
TOOLS_DIR = ROOT / "tools"
for _p in (SCRIPTS_DIR, TOOLS_DIR):
    if str(_p) not in sys.path:
        sys.path.insert(0, str(_p))

import test_runner as tr  # noqa: E402
import version as version_mod  # noqa: E402

PID = os.getpid()
TMP_REL = f"tests/_test_tmp/version-{PID}"
TMP = ROOT / TMP_REL
EXE_EXT = ".exe" if os.name == "nt" else ""

IDENTITY_RE = re.compile(r"^matumc (\d+\.\d+\.\d+)(\+g([0-9a-f]{12})(\.dirty)?)?$")


def read_declared_versions() -> tuple[str, str]:
    cmake_text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    m = re.search(r"^\s*project\s*\(\s*matumc\s+VERSION\s+(\S+)\s+LANGUAGES\s+C\s*\)", cmake_text, re.M)
    cmake_v = m.group(1) if m else "<missing>"
    toml_v = "<missing>"
    in_pkg = False
    for line in (ROOT / "compiler" / "matum.toml").read_text(encoding="utf-8").splitlines():
        st = line.strip()
        if st.startswith("[") and st.endswith("]"):
            in_pkg = st == "[package]"
            continue
        if in_pkg:
            tm = re.match(r'^\s*version\s*=\s*"([^"]*)"', line)
            if tm:
                toml_v = tm.group(1)
                break
    return cmake_v, toml_v


def main() -> int:
    tr.remove_path_safe(TMP, recurse=True)
    (TMP / "out").mkdir(parents=True, exist_ok=True)
    comp = tr.resolve_compiler("", ROOT)
    is_l2 = tr.is_self_hosted_compiler(comp)
    cmake_ver, toml_ver = read_declared_versions()

    res: dict = {"Passed": 0, "Failed": 0, "Total": 0, "Results": []}

    def record(name: str, ctype: str, exp: str, act: str, ok: bool, cmd: str = "") -> None:
        tr.add_custom_result(res, f"version/{name}", ctype, exp, act, ok, command=cmd)

    def first_existing(cands: list[str | None]) -> str | None:
        for c in cands:
            if c and Path(c).is_file():
                return str(c)
        return None

    if is_l2:
        stage0 = first_existing([
            str(ROOT / "build" / "release" / f"matumc-stage0{EXE_EXT}"),
            str(ROOT / "build" / "debug" / f"matumc-stage0{EXE_EXT}"),
            str(ROOT / "build" / f"matumc-stage0{EXE_EXT}"),
        ])
        self_hosted = comp
    else:
        stage0 = comp
        self_hosted = first_existing([
            os.environ.get("MATUM_L2_STAGE3", ""),
            os.environ.get("MATUM_L2_STAGE2", ""),
            os.environ.get("MATUM_L2_STAGE1", ""),
            str(ROOT / "bootstrap" / ("matumc.exe" if os.name == "nt" else "matumc")),
        ])

    frontends: list[tuple[str, str]] = []
    if stage0:
        frontends.append(("stage0", stage0))
    if self_hosted:
        frontends.append(("self_hosted", self_hosted))
    if not frontends:
        frontends.append(("under_test", comp))
    if not self_hosted:
        print("  [SKIP] version/self_hosted (no self-hosted compiler artifact available)")

    identity_lines: dict[str, str] = {}

    def version_probe(label: str, compiler: str, flag: str) -> str:
        cmd = [compiler, flag]
        rc, out, err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=60, merge_stderr=False)
        out_norm = tr._norm_nl(out)
        err_norm = tr._norm_nl(err)
        lines = out_norm.splitlines()
        single_line = out_norm.count("\n") == 1 and out_norm.endswith("\n") and len(lines) == 1
        line = lines[0] if single_line else out_norm.strip()
        m = IDENTITY_RE.match(line)
        ok = (rc == 0 and not to and err_norm == "" and single_line and m is not None
              and m.group(1) == cmake_ver and m.group(1) == toml_ver)
        exp = f"rc=0 one stdout line matching {IDENTITY_RE.pattern} with version {cmake_ver}"
        act = f"rc={rc} to={to} stdout={out_norm[:120]!r} stderr={err_norm[:120]!r}"
        record(f"{label}_{flag}", "cli", exp, act, ok, " ".join(cmd))
        return line

    for label, c in frontends:
        line_v = version_probe(label, c, "-V")
        line_ver = version_probe(label, c, "--version")
        identity_lines[label] = line_ver
        ok_agree = line_v == line_ver and bool(IDENTITY_RE.match(line_v))
        record(f"{label}_flags_agree", "cli", "-V == --version",
               f"-V={line_v!r} --version={line_ver!r}", ok_agree, f"{c} -V")

        hcmd = [c, "--help"]
        hrc, hout, herr, hto = tr.run_cmd(hcmd, cwd=ROOT, timeout=60, merge_stderr=False)
        hnorm = tr._norm_nl(hout)
        hlines = hnorm.splitlines()
        h_ok = (hrc == 0 and not hto and tr._norm_nl(herr) == "" and "v0.0.1" not in hnorm
                and len(hlines) > 0 and hlines[0].strip() == line_ver
                and any("Usage:" in ln for ln in hlines))
        record(f"{label}_help_identity", "cli",
               f"help first line == {line_ver!r}, no 'v0.0.1', Usage present",
               f"rc={hrc} to={hto} first={hlines[0] if hlines else ''!r} "
               f"has_v001={'v0.0.1' in hnorm}", h_ok, " ".join(hcmd))

    if "stage0" in identity_lines and "self_hosted" in identity_lines:
        eq = identity_lines["stage0"] == identity_lines["self_hosted"]
        record("cross_frontend_equal", "cli", "stage0 == self_hosted identity",
               f"stage0={identity_lines['stage0']!r} self_hosted={identity_lines['self_hosted']!r}",
               eq, "stage0 --version ; self-hosted --version")

    # tools/version.py --check
    check_cmd = [sys.executable, str(TOOLS_DIR / "version.py"), "--check"]
    crc, cout, cerr, cto = tr.run_cmd(check_cmd, cwd=ROOT, timeout=60, merge_stderr=False)
    c_ok = crc == 0 and not cto and tr._norm_nl(cerr) == "" and "OK version" in cout
    record("check_gate", "cli", "rc=0 stdout contains 'OK version'",
           f"rc={crc} to={cto} out={tr._norm_nl(cout).strip()[:160]!r} "
           f"err={tr._norm_nl(cerr).strip()[:160]!r}", c_ok, " ".join(check_cmd))

    # tools/version.py --print equals each compiler's identity line
    print_cmd = [sys.executable, str(TOOLS_DIR / "version.py"), "--print"]
    prc, pout, perr, pto = tr.run_cmd(print_cmd, cwd=ROOT, timeout=60, merge_stderr=False)
    print_line = tr._norm_nl(pout).strip()
    p_ok = (prc == 0 and not pto and tr._norm_nl(perr) == ""
            and bool(IDENTITY_RE.match(print_line))
            and all(print_line == line for line in identity_lines.values()))
    record("print_matches_compilers", "cli", "version.py --print == compiler identities",
           f"rc={prc} print={print_line!r} compilers={identity_lines}", p_ok, " ".join(print_cmd))

    # tools/version.py --header writes only when content changes + macro alignment
    header = TMP / "out" / "matum_version.h"
    h1_cmd = [sys.executable, str(TOOLS_DIR / "version.py"), "--header", str(header)]
    r1, o1, _e1, _t1 = tr.run_cmd(h1_cmd, cwd=ROOT, timeout=60)
    wrote_first = header.is_file()
    set_unchanged = False
    if wrote_first:
        content1 = header.read_text(encoding="utf-8")
        old_time = 1_000_000_000
        os.utime(header, (old_time, old_time))
        r2, o2, _e2, _t2 = tr.run_cmd(h1_cmd, cwd=ROOT, timeout=60)
        st = header.stat()
        set_unchanged = (r2 == 0 and st.st_mtime == old_time
                         and header.read_text(encoding="utf-8") == content1)
        # Mutate then re-run: must rewrite the generated header.
        header.write_text("stale\n", encoding="utf-8")
        r3, o3, _e3, _t3 = tr.run_cmd(h1_cmd, cwd=ROOT, timeout=60)
        rewrote = (r3 == 0 and header.read_text(encoding="utf-8") == content1)
    else:
        rewrote = False
    ok_hdr = r1 == 0 and wrote_first and set_unchanged and rewrote
    record("header_write_if_changed", "cli", "writes once; unchanged mtime; rewrites stale",
           f"r1={r1} wrote={wrote_first} unchanged={set_unchanged} rewrote={rewrote}",
           ok_hdr, " ".join(h1_cmd))

    if wrote_first and identity_lines:
        htext = header.read_text(encoding="utf-8")
        ident = next(iter(identity_lines.values())).removeprefix("matumc ")
        m_id = IDENTITY_RE.match("matumc " + ident)
        rev = m_id.group(3) if m_id and m_id.group(3) else ""
        dirty = "1" if m_id and m_id.group(4) else "0"
        want = (f'#define MATUM_VERSION "{cmake_ver}"\n'
                f'#define MATUM_REVISION "{rev}"\n'
                f'#define MATUM_DIRTY "{dirty}"\n')
        ok_mac = want in htext
        record("header_macros", "cli", want.replace("\n", " | "),
               f"header={htext.replace(chr(10), ' | ')[:220]}", ok_mac, " ".join(h1_cmd))
    else:
        record("header_macros", "cli", "header generated", "header missing", False, " ".join(h1_cmd))

    try:
        return tr.emit_suite_result(res)
    finally:
        tr.remove_path_safe(TMP, recurse=True)


if __name__ == "__main__":
    raise SystemExit(main())
