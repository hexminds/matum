"""tests/multimod/test.py — T-16 Slice 2/3: multi-file modules, DAG, visibility & .mtmi."""
import os
import re
import shutil
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

CAPS = tr.get_host_caps()
ASM_EXT = CAPS["asm_ext"]

TEST_CASES = [
    {"Name": "multimod/cycle", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/multimod/cycle/matum.toml"], "ExpectErrors": "cyclic module dependency"},
    {"Name": "multimod/dup_source", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/multimod/dup_source/matum.toml"], "ExpectErrors": "duplicate source"},
    {"Name": "multimod/missing_dep", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/multimod/missing_dep/matum.toml"], "ExpectErrors": "unknown module dependency"},
]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Multi-file Modules & Visibility")
    work = Path(res["WorkDir"])

    # 1. private_cross_module
    priv_dir = work / "priv_err"
    priv_dir.mkdir(parents=True, exist_ok=True)
    priv_manifest = ROOT / "tests/multimod/priv_err/matum.toml"
    priv_exe = priv_dir / f"priv_err{tr.EXE_EXT}"
    priv_asm = priv_dir / "priv_err.asm"
    t0 = time.perf_counter()
    priv_rc, priv_out, _, _ = tr.run_cmd([comp, "--manifest", str(priv_manifest), "-c", str(priv_asm), "-o", str(priv_exe)])
    dur = int((time.perf_counter() - t0) * 1000)
    priv_actual = priv_out.replace("\r\n", "\n").strip()
    priv_ok = priv_rc != 0 and ("is private" in priv_actual.lower())
    tr.add_custom_result(res, "multimod/private_cross_module", "compile_error", "is private", priv_actual, priv_ok,
                         command=f"{comp} --manifest tests/multimod/priv_err/matum.toml -c {priv_asm} -o {priv_exe}",
                         output=priv_actual, duration_ms=dur)

    # 2. pkg_ok
    pkg_dir = work / "pkg_ok"
    pkg_dir.mkdir(parents=True, exist_ok=True)
    pkg_manifest = ROOT / "tests/multimod/pkg_ok/matum.toml"
    out_exe = pkg_dir / f"pkg_ok{tr.EXE_EXT}"
    out_asm = pkg_dir / "pkg_ok.asm"
    t0 = time.perf_counter()
    comp_rc, comp_out, _, _ = tr.run_cmd([comp, "--manifest", str(pkg_manifest), "-c", str(out_asm), "-o", str(out_exe)])
    run_rc, actual = -1, comp_out.replace("\r\n", "\n").strip()
    if comp_rc == 0 and out_exe.is_file():
        run_rc, r_out, _, _ = tr.run_cmd([str(out_exe)])
        actual = r_out.replace("\r\n", "\n").strip()
    dur = int((time.perf_counter() - t0) * 1000)
    pkg_ok = comp_rc == 0 and run_rc == 0 and actual == "42"
    tr.add_custom_result(res, "multimod/pkg_ok", "run", "42", actual, pkg_ok,
                         command=f"{comp} --manifest tests/multimod/pkg_ok/matum.toml -c {out_asm} -o {out_exe}",
                         output="" if comp_rc == 0 else actual, duration_ms=dur)

    # 3. mtmi_emit
    mtmi_dir = work / "mtmi"
    mtmi_dir.mkdir(parents=True, exist_ok=True)
    mtmi_exe = mtmi_dir / f"pkg_ok{tr.EXE_EXT}"
    mtmi_asm = mtmi_dir / "pkg_ok.asm"
    t0 = time.perf_counter()
    m_rc, m_out, _, _ = tr.run_cmd([comp, "--manifest", str(pkg_manifest), "-c", str(mtmi_asm), "-o", str(mtmi_exe)])
    core_mtmi, app_mtmi = mtmi_dir / "core_mod.mtmi", mtmi_dir / "app.mtmi"
    core_asm, app_asm = mtmi_dir / f"core_mod{ASM_EXT}", mtmi_dir / f"app{ASM_EXT}"
    mtmi_ok = False
    if m_rc == 0 and core_mtmi.is_file() and app_mtmi.is_file() and core_asm.is_file() and app_asm.is_file():
        ct = core_mtmi.read_text(encoding="utf-8", errors="replace")
        at = app_mtmi.read_text(encoding="utf-8", errors="replace")
        has_exp = ("core_compute" in ct) and ("Pair" in ct) and ("main" in at)
        no_priv = ("helper_add" not in ct) and ("secret_bias" not in ct)
        mtmi_ok = has_exp and no_priv
        mtmi_actual = f"core.mtmi={len(ct)}B, app.mtmi={len(at)}B, exports={has_exp}, noPrivate={no_priv}"
    else:
        mtmi_actual = f"exit={m_rc} coreMtmi={core_mtmi.is_file()} appMtmi={app_mtmi.is_file()} coreAsm={core_asm.is_file()} appAsm={app_asm.is_file()} out={m_out.strip()}"
    dur = int((time.perf_counter() - t0) * 1000)
    tr.add_custom_result(res, "multimod/mtmi_emit", "cli", f"core_mod.mtmi & app.mtmi + per-module {ASM_EXT}", mtmi_actual, mtmi_ok,
                         command=f"{comp} --manifest tests/multimod/pkg_ok/matum.toml -c {mtmi_asm} -o {mtmi_exe}",
                         output=mtmi_actual, duration_ms=dur)

    # 4. tatum_separate_link
    t_env = os.environ.copy()
    t_env["MATUM_TOOLCHAIN"] = "tatum"
    tatum_exe = mtmi_dir / f"pkg_tatum{tr.EXE_EXT}"
    tatum_asm = mtmi_dir / "pkg_tatum.asm"
    t0 = time.perf_counter()
    tc_rc, tc_out, _, _ = tr.run_cmd([comp, "--manifest", str(pkg_manifest), "-c", str(tatum_asm), "-o", str(tatum_exe)], env=t_env)
    tr_rc, t_actual = -1, tc_out.replace("\r\n", "\n").strip()
    if tc_rc == 0 and tatum_exe.is_file():
        tr_rc, r_out, _, _ = tr.run_cmd([str(tatum_exe)], env=t_env)
        t_actual = r_out.replace("\r\n", "\n").strip()
    dur = int((time.perf_counter() - t0) * 1000)
    tr.add_custom_result(res, "multimod/tatum_separate_link", "run", "42", t_actual, tc_rc == 0 and tr_rc == 0 and t_actual == "42",
                         command=f"MATUM_TOOLCHAIN=tatum {comp} --manifest tests/multimod/pkg_ok/matum.toml -c {tatum_asm} -o {tatum_exe}",
                         output="" if tc_rc == 0 else t_actual, duration_ms=dur)

    # 5. namespace_use
    ns_dir = work / "ns_use"
    ns_dir.mkdir(parents=True, exist_ok=True)
    ns_manifest = ROOT / "tests/multimod/ns_use/matum.toml"
    ns_exe = ns_dir / f"ns_use{tr.EXE_EXT}"
    ns_asm = ns_dir / "ns_use.asm"
    t0 = time.perf_counter()
    nc_rc, nc_out, _, _ = tr.run_cmd([comp, "--manifest", str(ns_manifest), "-c", str(ns_asm), "-o", str(ns_exe)])
    nr_rc, n_actual = -1, nc_out.replace("\r\n", "\n").strip()
    if nc_rc == 0 and ns_exe.is_file():
        nr_rc, r_out, _, _ = tr.run_cmd([str(ns_exe)])
        n_actual = r_out.replace("\r\n", "\n").strip()
    dur = int((time.perf_counter() - t0) * 1000)
    tr.add_custom_result(res, "multimod/namespace_use", "run", "27", n_actual, nc_rc == 0 and nr_rc == 0 and n_actual == "27",
                         command=f"{comp} --manifest tests/multimod/ns_use/matum.toml -c {ns_asm} -o {ns_exe}",
                         output="" if nc_rc == 0 else n_actual, duration_ms=dur)

    # 6. ns_relaxed (one [[module]], multiple namespaces)
    nrx_dir = work / "ns_relaxed"
    nrx_dir.mkdir(parents=True, exist_ok=True)
    nrx_manifest = ROOT / "tests/multimod/ns_relaxed/matum.toml"
    nrx_exe = nrx_dir / f"ns_relaxed{tr.EXE_EXT}"
    nrx_asm = nrx_dir / "ns_relaxed.asm"
    t0 = time.perf_counter()
    nrx_rc, nrx_out, _, _ = tr.run_cmd([comp, "--manifest", str(nrx_manifest), "-c", str(nrx_asm), "-o", str(nrx_exe)])
    nrx_run_rc, nrx_actual = -1, nrx_out.replace("\r\n", "\n").strip()
    if nrx_rc == 0 and nrx_exe.is_file():
        nrx_run_rc, r_out, _, _ = tr.run_cmd([str(nrx_exe)])
        nrx_actual = r_out.replace("\r\n", "\n").strip()
    dur = int((time.perf_counter() - t0) * 1000)
    tr.add_custom_result(res, "multimod/ns_relaxed", "run", "42", nrx_actual, nrx_rc == 0 and nrx_run_rc == 0 and nrx_actual == "42",
                         command=f"{comp} --manifest tests/multimod/ns_relaxed/matum.toml -c {nrx_asm} -o {nrx_exe}",
                         output="" if nrx_rc == 0 else nrx_actual, duration_ms=dur)

    # 7. ns_alias_merge (use demo::math as m; across two modules)
    nam_dir = work / "ns_alias_merge"
    nam_dir.mkdir(parents=True, exist_ok=True)
    nam_manifest = ROOT / "tests/multimod/ns_alias_merge/matum.toml"
    nam_exe = nam_dir / f"ns_alias_merge{tr.EXE_EXT}"
    nam_asm = nam_dir / "ns_alias_merge.asm"
    t0 = time.perf_counter()
    nam_rc, nam_out, _, _ = tr.run_cmd([comp, "--manifest", str(nam_manifest), "-c", str(nam_asm), "-o", str(nam_exe)])
    nam_run_rc, nam_actual = -1, nam_out.replace("\r\n", "\n").strip()
    if nam_rc == 0 and nam_exe.is_file():
        nam_run_rc, r_out, _, _ = tr.run_cmd([str(nam_exe)])
        nam_actual = r_out.replace("\r\n", "\n").strip()
    dur = int((time.perf_counter() - t0) * 1000)
    tr.add_custom_result(res, "multimod/ns_alias_merge", "run", "24", nam_actual, nam_rc == 0 and nam_run_rc == 0 and nam_actual == "24",
                         command=f"{comp} --manifest tests/multimod/ns_alias_merge/matum.toml -c {nam_asm} -o {nam_exe}",
                         output="" if nam_rc == 0 else nam_actual, duration_ms=dur)

    # 8. ns_ambiguous (colliding visible exports across two modules in same namespace)
    namb_dir = work / "ns_ambiguous"
    namb_dir.mkdir(parents=True, exist_ok=True)
    namb_manifest = ROOT / "tests/multimod/ns_ambiguous/matum.toml"
    namb_exe = namb_dir / f"ns_ambiguous{tr.EXE_EXT}"
    namb_asm = namb_dir / "ns_ambiguous.asm"
    t0 = time.perf_counter()
    namb_rc, namb_out, _, _ = tr.run_cmd([comp, "--manifest", str(namb_manifest), "-c", str(namb_asm), "-o", str(namb_exe)])
    dur = int((time.perf_counter() - t0) * 1000)
    namb_actual = namb_out.replace("\r\n", "\n").strip()
    namb_ok = namb_rc != 0 and ("ambiguous symbol" in namb_actual.lower())
    tr.add_custom_result(res, "multimod/ns_ambiguous", "compile_error", "ambiguous symbol", namb_actual, namb_ok,
                         command=f"{comp} --manifest tests/multimod/ns_ambiguous/matum.toml -c {namb_asm} -o {namb_exe}",
                         output=namb_actual, duration_ms=dur)

    shutil.rmtree(work, ignore_errors=True)
    tr.emit_suite_result(res)
