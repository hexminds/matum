#!/usr/bin/env python3
"""tests/cfg/test.py — ADR-0056 / FR-37 / TC-0214 #[cfg] 条件编译契约套件。

同一套断言在 C11 与 L2 双前端下运行（由 tools/test.py 的 --compiler 传入）。
所有期望值手工推导：目标映射按 ADR-0056 决策 3 表，诊断文案按 ADR-0056 §5 表。
"""
from __future__ import annotations

import os
from pathlib import Path
import sys

SUITE_DIR = Path(__file__).resolve().parent
ROOT = SUITE_DIR.parent.parent
SCRIPTS_DIR = ROOT / "tests" / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import test_runner as tr  # noqa: E402

PID = os.getpid()
TMP_REL = f"tests/_test_tmp/cfg-{PID}"
TMP = ROOT / TMP_REL
EXE_EXT = ".exe" if os.name == "nt" else ""


def main() -> int:
    tr.remove_path_safe(TMP, recurse=True)
    (TMP / "src").mkdir(parents=True, exist_ok=True)
    (TMP / "out").mkdir(parents=True, exist_ok=True)
    comp = tr.resolve_compiler("", ROOT)
    is_l2 = tr.is_self_hosted_compiler(comp)
    host_os = "windows" if sys.platform == "win32" else ("darwin" if sys.platform == "darwin" else "linux")

    res: dict = {"Passed": 0, "Failed": 0, "Total": 0, "Results": []}

    def record(name: str, ctype: str, exp: str, act: str, ok: bool, cmd: str = "") -> None:
        tr.add_custom_result(res, f"cfg/{name}", ctype, exp, act, ok, command=cmd)

    def run_fixture(name: str, fixture: str, expected_out: str, extra: list[str] | None = None) -> None:
        src = SUITE_DIR / fixture
        exe = TMP / "out" / f"{name}{EXE_EXT}"
        cmd = [comp, *(extra or []), "-o", str(exe), str(src)]
        rc, out, err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=180)
        comp_out = tr._norm_nl(out + err).strip()
        if rc != 0 or to or not exe.is_file():
            record(name, "run", expected_out.replace("\n", "\\n"),
                   f"compile rc={rc} to={to}: {comp_out[:500]}", False, " ".join(cmd))
            return
        rrc, rout, rerr, rto = tr.run_cmd([str(exe.resolve())], cwd=ROOT, timeout=60)
        got = tr._norm_nl(rout).strip()
        ok = (rrc == 0 and not rto and got == expected_out.strip())
        act = got if ok else f"exit={rrc} to={rto} out={got!r} err={tr._norm_nl(rerr)[:300]!r}"
        record(name, "run", expected_out.replace("\n", "\\n"), act.replace("\n", "\\n"), ok,
               " ".join([str(exe), *([])]))

    # 1. Predicate truth table (expected hand-derived from target_os / target_arch / freestanding)
    win = 1 if host_os == "windows" else 0
    lin = 1 if host_os == "linux" else 0
    dar = 1 if host_os == "darwin" else 0
    all_wx = 1 if host_os == "windows" else 0  # arch x86_64 and freestanding=false on hosted
    any_mix = 1 if host_os in ("darwin", "linux") else 0
    pred_lines = [win, lin, dar, 0, 0, 1, 0, 0, all_wx, any_mix, 42, 7, 1, 42]
    run_fixture("predicates", "cfg_predicates.mtm", "\n".join(str(x) for x in pred_lines))

    # 1b. Non-parameterized type Alias = struct { ... } layout and field access (BUG-107)
    alias_struct_src = (
        "type ActiveT1 = struct { x: i32; };\n"
        "type ActiveT2 = struct { x: i32; y: i32; };\n"
        "type ActiveT3 = struct { a: i64; b: i64; };\n"
        "function main(): i32 {\n"
        "    println(size_of(ActiveT1));\n"
        "    println(size_of(ActiveT2));\n"
        "    println(size_of(ActiveT3));\n"
        "    let at: ActiveT2;\n"
        "    at.x = 5;\n"
        "    at.y = 7;\n"
        "    println(at.x + at.y);\n"
        "    return 0;\n"
        "}\n"
    )
    alias_struct_mtm = TMP / "src" / "type_alias_struct.mtm"
    alias_struct_mtm.write_text(alias_struct_src, encoding="utf-8")
    alias_exe = TMP / "out" / f"type_alias_struct{EXE_EXT}"
    alias_cmd = [comp, "-o", str(alias_exe), str(alias_struct_mtm)]
    arc, aout, aerr, ato = tr.run_cmd(alias_cmd, cwd=ROOT, timeout=180)
    if arc != 0 or ato or not alias_exe.is_file():
        record("type_alias_struct", "run", "8\\n8\\n16\\n12",
               f"compile rc={arc} to={ato}: {tr._norm_nl(aout + aerr).strip()[:400]}", False, " ".join(alias_cmd))
    else:
        rrc, rout, rerr, rto = tr.run_cmd([str(alias_exe.resolve())], cwd=ROOT, timeout=60)
        got = tr._norm_nl(rout).strip()
        exp = "8\n8\n16\n12"
        ok = (rrc == 0 and not rto and got == exp)
        act = got if ok else f"exit={rrc} to={rto} out={got!r} err={tr._norm_nl(rerr)[:300]!r}"
        record("type_alias_struct", "run", exp.replace("\n", "\\n"), act.replace("\n", "\\n"), ok, str(alias_exe))

    # 2. Same-name struct and function across two platform cfg branches
    sn_lines = ["16", "11", "100"] if host_os == "windows" else ["8", "22", "100"]
    run_fixture("same_name", "cfg_same_name.mtm", "\n".join(sn_lines))

    # 3. Inactive import / use pointing to nonexistent files/namespaces are never loaded
    helpers_dir = TMP / "helpers"
    helpers_dir.mkdir(parents=True, exist_ok=True)
    (helpers_dir / "cfg_helper.mtm").write_bytes((SUITE_DIR / "cfg_helper.mtm").read_bytes())
    run_fixture("import_skip", "cfg_import_skip.mtm", "77",
                extra=["-L", (helpers_dir.relative_to(ROOT)).as_posix()])

    # 4. Token-skip safety: nested braces, brace/semicolon strings, missing inner semicolon, fwd decl
    run_fixture("skip_safety", "cfg_skip_safety.mtm", "613\n937\n4242")

    # 5. Target matrix via -S label presence (no external runner dependency)
    def asm_probe(name: str, extra: list[str], expect_present: list[str], expect_absent: list[str]) -> None:
        src = SUITE_DIR / "cfg_targets_asm.mtm"
        asm = TMP / "out" / f"{name}.s"
        cmd = [comp, *extra, str(src), "-S", "-c", str(asm)]
        rc, out, err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=180)
        if rc != 0 or to or not asm.is_file():
            record(name, "run", "asm rc=0 with expected probe labels",
                   f"compile rc={rc} to={to}: {tr._norm_nl(out + err).strip()[:400]}", False, " ".join(cmd))
            return
        text = asm.read_text(encoding="utf-8", errors="replace")
        missing = [p for p in expect_present if p not in text]
        present_bad = [p for p in expect_absent if p in text]
        ok = not missing and not present_bad
        record(name, "run", f"present={expect_present} absent={expect_absent}",
               f"missing={missing} leaked={present_bad}", ok, " ".join(cmd))

    asm_probe("asm_hosted", [], ["probe_b"], ["probe_a", "probe_c", "probe_d", "probe_e"])
    asm_probe("asm_freestanding", ["--target=x64-freestanding"],
              ["probe_a", "probe_c"], ["probe_b", "probe_d", "probe_e"])
    asm_probe("asm_8086", ["--target=8086-rom"],
              ["probe_a", "probe_c", "probe_d"], ["probe_b", "probe_e"])

    # 5b. Skipped attribute after false #[cfg] must not emit its export symbol
    sk_asm = TMP / "out" / "skip_safety.s"
    rc, out, err, to = tr.run_cmd([comp, str(SUITE_DIR / "cfg_skip_safety.mtm"), "-S", "-c", str(sk_asm)],
                                  cwd=ROOT, timeout=180)
    sk_text = sk_asm.read_text(encoding="utf-8", errors="replace") if rc == 0 and sk_asm.is_file() else ""
    sk_ok = rc == 0 and "cfg_skipped_export_sym_should_vanish" not in sk_text and "skipped_sym" not in sk_text
    record("skipped_attr_symbol_absent", "run", "no skipped_sym symbol in asm",
           f"rc={rc} leaked={not sk_ok and bool(sk_text)}", sk_ok)

    # 6. Non-cfg program wrapped in true #[cfg] + junk false #[cfg] compiles to byte-identical -S
    base_src = (
        "struct PairS {\n    x: i32;\n    y: i32;\n}\n"
        "let g_val: const i32 = 17;\n"
        "function add_one(a: i32): i32 {\n    return a + 1;\n}\n"
        "function main(): i32 {\n    let p: PairS;\n    p.x = g_val;\n    p.y = 2;\n"
        "    return add_one(p.x) + p.y;\n}\n"
    )
    wrapped_src = (
        "#[cfg(freestanding)]\nstruct JunkOnlyFree { zz: i64; }\n"
        "#[cfg(freestanding)]\nfunction junk_free_fn(): i32 { return undefined_junk_sym(); }\n"
        "#[cfg(not(freestanding))]\nstruct PairS {\n    x: i32;\n    y: i32;\n}\n"
        "#[cfg(not(freestanding))]\nlet g_val: const i32 = 17;\n"
        "#[cfg(not(freestanding))]\nfunction add_one(a: i32): i32 {\n    return a + 1;\n}\n"
        "#[cfg(not(freestanding))]\nfunction main(): i32 {\n    let p: PairS;\n    p.x = g_val;\n    p.y = 2;\n"
        "    return add_one(p.x) + p.y;\n}\n"
    )
    same_mtm = TMP / "src" / "same_prog.mtm"
    asm_a = TMP / "out" / "unchanged_a.s"
    asm_b = TMP / "out" / "unchanged_b.s"
    same_mtm.write_text(base_src, encoding="utf-8")
    rca, oa, ea, _ = tr.run_cmd([comp, str(same_mtm), "-S", "-c", str(asm_a)], cwd=ROOT, timeout=180)
    same_mtm.write_text(wrapped_src, encoding="utf-8")
    rcb, ob, eb, _ = tr.run_cmd([comp, str(same_mtm), "-S", "-c", str(asm_b)], cwd=ROOT, timeout=180)
    ba = asm_a.read_bytes() if rca == 0 and asm_a.is_file() else b""
    bb = asm_b.read_bytes() if rcb == 0 and asm_b.is_file() else b"junk-fail"
    record("noncfg_unchanged", "run", f"asm bytes identical (len={len(ba)})",
           f"identical (len={len(bb)})" if ba == bb else f"mismatch len_a={len(ba)} len_b={len(bb)} rc={rca}/{rcb} {tr._norm_nl(oa+ob+ea+eb)[:300]}",
           rca == 0 and rcb == 0 and ba == bb and len(ba) > 0)

    # 6b. Baseline -S assembly SHA-256 (C11/L2).
    # The programs contain no #[cfg].
    # BUG-113 / TC-0229: C11 emits implicitly imported sys_win.mtm helpers into the same .s file,
    # so C11 hashes only the target user PROC..ENDP blocks (decoupling std.sys growth from cfg
    # baselines). L2 keeps full-file SHA-256 unchanged.
    import hashlib
    import re
    def extract_user_procs(asm_path: Path, procs: tuple[str, ...]) -> bytes:
        """仅提取目标用户函数的精确文本块，与隐式内联的平台库解耦（BUG-113）。

        Windows（MASM）为 `name PROC ... name ENDP`；POSIX（Tatum）为
        `name:` 起至下一个 `section` / 顶层标签或空行前的函数体。
        """
        txt = asm_path.read_text(encoding="utf-8").replace("\r\n", "\n")
        masm_parts: list[str] = []
        tatum_parts: list[str] = []
        for p in procs:
            m = re.search(rf"^{re.escape(p)} PROC\b.*?^{re.escape(p)} ENDP\b", txt, re.M | re.S)
            if m:
                masm_parts.append(m.group(0))
                continue
            t = re.search(rf"^{re.escape(p)}:\s*\n", txt, re.M)
            if t:
                tail = txt[t.end():]
                stop = re.search(r"^(?:section\b|[A-Za-z_][A-Za-z0-9_.]*:|\s*$)", tail, re.M)
                body = tail[:stop.start()] if stop else tail
                tatum_parts.append(f"{p}:\n" + body.rstrip("\n"))
                continue
            return b""
        return ("\n".join(masm_parts) if masm_parts else "\n".join(tatum_parts)).encode("utf-8")

    base_hashes = {
        False: {  # C11 (user function blocks only; MASM on Windows, Tatum on POSIX)
            "hw": "876FC9DBDFFF049198D4873D7A1FA7CF8F902DF21393DBD944FB0AAEEEF362E9"
                  if host_os == "windows"
                  else "85A187013F74A32501108915993CF30FDEF28ECAD88284AC1A0CB5AE6BED74BE"
                  if host_os == "linux"
                  else "25A2B55699CB7BBBD70515BD174E254D95BEF75A0D37DEB25D95B61BD8E92863",
            "multi": "F1F6CB946B90DEFB763F30B9094F21A5BC7BBB84326624A03A738A46D50DCC98"
                     if host_os == "windows" else "A9423FA6FEDE384C04CDAA5DDA788597E9D5D1DF851C27AAC37EA3CDDC2C8567",
        },
        True: {  # L2 (full file; Windows MASM vs POSIX Tatum; Darwin updated for TC-0371 SysV flip)
            "hw": "338AF9183EF0D2764FAE5E764E980E4B33601F04856294078A8111341C1635DC"
                  if host_os == "windows"
                  else "2CA4C84F63C47477C0E09260F382AC91E5597350DA4E62FC975192D0467083DE"
                  if host_os == "linux"
                  else "098DE6074D070C8AD2D04AE0940F04B096BF7BB52B61D65FCD5EF97365231011",
            "multi": "90235DF386E18ABB530CE044F5867A63902AD2932E8BB1C4EC720577A73DDBA0"
                     if host_os == "windows"
                     else "57BBBB837DF16E605970F66FBBC6C2BFE7859DD674DC955871F4B82FAE1CD939"
                     if host_os == "linux"
                     else "FE001F20BC21A23D2EEB92FCF3E4990875CDB57D75041DD58C7796DED043CCCA",
        },
    }
    user_procs = {
        "hw": ("main",),
        # Windows MASM 带 `matum_fn_` 前缀；POSIX Tatum 直接用模块限定名。
        "multi": (("matum_fn_noncfg_multi_helper__triple", "main")
                  if host_os == "windows" else ("noncfg_multi_helper__triple", "main")),
    }
    for tag, cmd_args, exp in (
        ("hw", [str(SUITE_DIR.parent / "basics" / "HelloWorld.mtm")], base_hashes[is_l2]["hw"]),
        ("multi", ["-L", str(SUITE_DIR), str(SUITE_DIR / "noncfg_multi_main.mtm")],
         base_hashes[is_l2]["multi"]),
    ):
        asm_out = TMP / "out" / f"baseline_{tag}.s"
        cmd = [comp, *cmd_args, "-S", "-c", str(asm_out)]
        if not is_l2:
            cmd.insert(1, "-O0")
        rc, out, err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=180)
        if rc == 0 and asm_out.is_file():
            payload = asm_out.read_bytes() if is_l2 else extract_user_procs(asm_out, user_procs[tag])
            got = hashlib.sha256(payload).hexdigest().upper() if payload else "MISSING_PROC"
        else:
            got = "MISSING"
        record(f"noncfg_baseline_{tag}", "run", exp, got,
               rc == 0 and not to and got == exp, " ".join(cmd))

    # 7. compile_error negative cases — line numbers derived from marker position, hand-derived fragments
    def pos_line(text: str, needle: str) -> int:
        idx = text.index(needle)
        return text.count("\n", 0, idx) + 1

    FRAG_POS = "cfg attribute must precede a top-level declaration or import"
    neg_cases: list[tuple[str, str, str, str]] = [
        ("err_bare", "#[cfg]\nfunction f(): i32 { return 1; }\n", "#[cfg", "cfg attribute requires a predicate in parentheses"),
        ("err_unknown_key_eq", "#[cfg(target_platform = \"windows\")]\nfunction f(): i32 { return 1; }\n", "#[cfg", "unknown cfg predicate 'target_platform'"),
        ("err_unknown_flag", "#[cfg(linux)]\nfunction f(): i32 { return 1; }\n", "#[cfg", "unknown cfg predicate 'linux'"),
        ("err_bad_os_val", "#[cfg(target_os = \"window\")]\nfunction f(): i32 { return 1; }\n", "#[cfg", "invalid value 'window' for cfg predicate 'target_os'"),
        ("err_bad_arch_val", "#[cfg(target_arch = \"arm64\")]\nfunction f(): i32 { return 1; }\n", "#[cfg", "invalid value 'arm64' for cfg predicate 'target_arch'"),
        ("err_bad_case_val", "#[cfg(target_os = \"Windows\")]\nfunction f(): i32 { return 1; }\n", "#[cfg", "invalid value 'Windows' for cfg predicate 'target_os'"),
        ("err_key_eqeq", "#[cfg(target_os == \"windows\")]\nfunction f(): i32 { return 1; }\n", "#[cfg", "cfg key predicate expects a string value"),
        ("err_key_nonstring", "#[cfg(target_os = 123)]\nfunction f(): i32 { return 1; }\n", "#[cfg", "cfg key predicate expects a string value"),
        ("err_all_empty", "#[cfg(all())]\nfunction f(): i32 { return 1; }\n", "#[cfg", "invalid cfg predicate operator arguments"),
        ("err_not_two", "#[cfg(not(freestanding, freestanding))]\nfunction f(): i32 { return 1; }\n", "#[cfg", "invalid cfg predicate operator arguments"),
        ("err_any_trail_comma", "#[cfg(any(freestanding,))]\nfunction f(): i32 { return 1; }\n", "#[cfg", "invalid cfg predicate operator arguments"),
        ("err_free_eq", "#[cfg(freestanding = 1)]\nfunction f(): i32 { return 1; }\n", "#[cfg", "invalid cfg predicate operator arguments"),
        ("err_not_empty", "#[cfg(not())]\nfunction f(): i32 { return 1; }\n", "#[cfg", "invalid cfg predicate operator arguments"),
        ("err_toplevel_comma", "#[cfg(target_os = \"windows\", target_arch = \"x86_64\")]\nfunction f(): i32 { return 1; }\n", "#[cfg", "top-level cfg predicate cannot be a comma list; use all(...) or any(...)"),
        ("err_false_but_bad_inner", "#[cfg(all(freestanding, unknown_inner_key))]\nfunction f(): i32 { return 1; }\n", "#[cfg", "unknown cfg predicate 'unknown_inner_key'"),
        ("err_false_bad_val_inner", "#[cfg(any(freestanding, target_os = \"bogus_os\"))]\nfunction f(): i32 { return 1; }\n", "#[cfg", "invalid value 'bogus_os' for cfg predicate 'target_os'"),
        ("err_pos_module_active", "#[cfg(not(freestanding))]\nmodule foo_bar;\n", "#[cfg", FRAG_POS),
        ("err_pos_module_false", "#[cfg(freestanding)]\nmodule foo_bar;\n", "#[cfg", FRAG_POS),
        ("err_unclosed_eof", "#[cfg(freestanding)]\nfunction f(): i32 {\n    if (1 == 1) {\n", "#[cfg", "unclosed cfg-excluded item"),
        ("err_extra_close", "#[cfg(freestanding)]\nlet x: i32 = );\n", "#[cfg", "unexpected closing bracket in cfg-excluded item"),
        ("err_active_other_attr", "#[cfg(not(freestanding))]\n#[align(3)]\nstruct BadA { a: i32; }\n", "#[align(3)]", "align attribute requires N to be a power of two between 1 and 16"),
    ]

    # Seven misplacement positions, each tested with active cfg and inactive cfg
    pos_bodies = [
        ("stmt", "function main(): i32 {\n    {NEEDLE}\n    return 0;\n}\n", "let x: i32 = 1;"),
        ("field", "struct S {\n    {NEEDLE}\n    a: i32;\n}\n", ""),
        ("method", "class C {\n    {NEEDLE}\n    function m(): i32 { return 1; }\n}\n", ""),
        ("expr", "function main(): i32 {\n    let y: i32 = {NEEDLE_EXPR};\n    return 0;\n}\n", ""),
        ("variant", "enum E {\n    {NEEDLE}\n    A = 1\n}\n", ""),
        ("trait", "trait Tr {\n    {NEEDLE}\n    function m(): i32;\n}\n", ""),
    ]
    for pname, tmpl, tail in pos_bodies:
        for active_flag, cond in (("active", "not(freestanding)"), ("false", "freestanding")):
            if pname == "expr":
                code = tmpl.replace("{NEEDLE_EXPR}", f"#[cfg({cond})] 5").replace("{NEEDLE}", "")
            else:
                code = tmpl.replace("{NEEDLE}", f"#[cfg({cond})]{tail}")
            neg_cases.append((f"err_pos_{pname}_{active_flag}", code, f"#[cfg({cond})]", FRAG_POS))

    for name, code, needle, frag in neg_cases:
        src = TMP / "src" / f"{name}.mtm"
        src.write_text(code, encoding="utf-8")
        line = pos_line(code, needle)
        exe = TMP / "out" / f"{name}{EXE_EXT}"
        cmd = [comp, str(src), "-o", str(exe)]
        rc, out, err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=120)
        combined = tr._norm_nl(out + err)
        snippet = f"{src.name}:{line}: error: {frag}"
        ok = (rc != 0 and not to and snippet in combined)
        record(name, "compile_error", snippet,
               f"rc={rc} " + (snippet if ok else combined.strip()[:400]), ok, " ".join(cmd))

    # Reference to a cfg-excluded symbol is still reported as undefined by existing symbol checks
    ref_code = "#[cfg(freestanding)]\nlet EXCLUDED_G: i32 = 7;\nfunction main(): i32 { return EXCLUDED_G; }\n"
    ref_src = TMP / "src" / "err_ref_excluded.mtm"
    ref_src.write_text(ref_code, encoding="utf-8")
    ref_exe = TMP / "out" / f"err_ref_excluded{EXE_EXT}"
    rc, out, err, to = tr.run_cmd([comp, str(ref_src), "-o", str(ref_exe)], cwd=ROOT, timeout=120)
    combined = tr._norm_nl(out + err)
    ref_frag = "undefined symbol 'EXCLUDED_G'"
    ref_snip = f"err_ref_excluded.mtm:3: error: {ref_frag}"
    record("err_ref_excluded", "compile_error", ref_snip, f"rc={rc} {combined.strip()[:300]}", rc != 0 and not to and ref_snip in combined)

    # ADR-0084 (CM-16 S1): --target-feature and #[cfg(target_feature = "...")]
    tf_src = TMP / "src" / "target_features.mtm"
    tf_code = (
        '#[cfg(target_feature = "sse2")]\nfunction f_sse2(): i32 { return 1; }\n'
        '#[cfg(not(target_feature = "sse2"))]\nfunction f_sse2(): i32 { return 0; }\n'
        '#[cfg(target_feature = "sse4.2")]\nfunction f_sse42(): i32 { return 1; }\n'
        '#[cfg(not(target_feature = "sse4.2"))]\nfunction f_sse42(): i32 { return 0; }\n'
        '#[cfg(target_feature = "popcnt")]\nfunction f_popcnt(): i32 { return 1; }\n'
        '#[cfg(not(target_feature = "popcnt"))]\nfunction f_popcnt(): i32 { return 0; }\n'
        '#[cfg(target_feature = "bmi1")]\nfunction f_bmi1(): i32 { return 1; }\n'
        '#[cfg(not(target_feature = "bmi1"))]\nfunction f_bmi1(): i32 { return 0; }\n'
        '#[cfg(target_feature = "bmi2")]\nfunction f_bmi2(): i32 { return 1; }\n'
        '#[cfg(not(target_feature = "bmi2"))]\nfunction f_bmi2(): i32 { return 0; }\n'
        '#[cfg(target_feature = "lzcnt")]\nfunction f_lzcnt(): i32 { return 1; }\n'
        '#[cfg(not(target_feature = "lzcnt"))]\nfunction f_lzcnt(): i32 { return 0; }\n'
        '#[cfg(target_feature = "avx")]\nfunction f_avx(): i32 { return 1; }\n'
        '#[cfg(not(target_feature = "avx"))]\nfunction f_avx(): i32 { return 0; }\n'
        '#[cfg(target_feature = "avx2")]\nfunction f_avx2(): i32 { return 1; }\n'
        '#[cfg(not(target_feature = "avx2"))]\nfunction f_avx2(): i32 { return 0; }\n'
        '#[cfg(target_feature = "fma")]\nfunction f_fma(): i32 { return 1; }\n'
        '#[cfg(not(target_feature = "fma"))]\nfunction f_fma(): i32 { return 0; }\n'
        "function main(): i32 {\n"
        "    println(f_sse2());\n"
        "    println(f_sse42());\n"
        "    println(f_popcnt());\n"
        "    println(f_bmi1());\n"
        "    println(f_bmi2());\n"
        "    println(f_lzcnt());\n"
        "    println(f_avx());\n"
        "    println(f_avx2());\n"
        "    println(f_fma());\n"
        "    return 0;\n"
        "}\n"
    )
    tf_src.write_text(tf_code, encoding="utf-8")

    def run_tf_pos(name: str, extra: list[str], exp: str) -> None:
        exe = TMP / "out" / f"{name}{EXE_EXT}"
        cmd = [comp, *extra, "-o", str(exe), str(tf_src)]
        rc, out, err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=180)
        if rc != 0 or to or not exe.is_file():
            record(name, "run", exp.replace("\n", "\\n"),
                   f"compile rc={rc} to={to}: {tr._norm_nl(out + err).strip()[:400]}", False, " ".join(cmd))
            return
        rrc, rout, rerr, rto = tr.run_cmd([str(exe.resolve())], cwd=ROOT, timeout=60)
        got = tr._norm_nl(rout).strip()
        ok = (rrc == 0 and not rto and got == exp)
        record(name, "run", exp.replace("\n", "\\n"),
               (got if ok else f"exit={rrc} out={got!r} err={tr._norm_nl(rerr)[:200]!r}").replace("\n", "\\n"),
               ok, " ".join(cmd))

    run_tf_pos("tf_default", [], "1\n0\n0\n0\n0\n0\n0\n0\n0")
    run_tf_pos("tf_bitops", ["--target-feature=+popcnt,+bmi1,+lzcnt"], "1\n0\n1\n1\n0\n1\n0\n0\n0")
    run_tf_pos("tf_avx2_fma", ["--target-feature=+avx2,+fma"], "1\n1\n0\n0\n0\n0\n1\n1\n1")
    run_tf_pos("tf_override", ["--target-feature=+popcnt", "--target-feature=-popcnt"], "1\n0\n0\n0\n0\n0\n0\n0\n0")

    tf_neg_cases = [
        ("tf_err_native", ["--target-feature=+native"], "unknown target feature 'native'"),
        ("tf_err_missing_sign", ["--target-feature=avx2"], "invalid target feature specifier 'avx2' (expected +<feature> or -<feature>)"),
        ("tf_err_conflict_avx2", ["--target-feature=+avx2,-avx"], "conflicting target feature flags: 'avx' is required by 'avx2'"),
        ("tf_err_disable_sse2", ["--target-feature=-sse2"], "cannot disable baseline target feature 'sse2' on x86-64"),
    ]
    for name, extra, frag in tf_neg_cases:
        exe = TMP / "out" / f"{name}{EXE_EXT}"
        cmd = [comp, *extra, "-o", str(exe), str(tf_src)]
        rc, out, err, to = tr.run_cmd(cmd, cwd=ROOT, timeout=120)
        combined = tr._norm_nl(out + err)
        ok = (rc != 0 and not to and frag in combined)
        record(name, "compile_error", frag, f"rc={rc} {combined.strip()[:300]}", ok, " ".join(cmd))

    tf_bad_cfg = TMP / "src" / "tf_err_bad_cfg.mtm"
    tf_bad_cfg.write_text('#[cfg(target_feature = "bogus")]\nfunction f(): i32 { return 1; }\nfunction main(): i32 { return 0; }\n', encoding="utf-8")
    rc, out, err, to = tr.run_cmd([comp, str(tf_bad_cfg), "-o", str(TMP / "out" / f"tf_err_bad_cfg{EXE_EXT}")], cwd=ROOT, timeout=120)
    combined = tr._norm_nl(out + err)
    bad_cfg_snip = "tf_err_bad_cfg.mtm:1: error: invalid value 'bogus' for cfg predicate 'target_feature'"
    record("tf_err_bad_cfg", "compile_error", bad_cfg_snip, f"rc={rc} {combined.strip()[:300]}", rc != 0 and not to and bad_cfg_snip in combined)

    # Non-cfg symbol definition (cfg keyword remains usable as identifier) check is covered in predicates.

    try:
        return tr.emit_suite_result(res)
    finally:
        tr.remove_path_safe(TMP, recurse=True)


if __name__ == "__main__":
    raise SystemExit(main())
