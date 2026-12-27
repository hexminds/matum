"""tests/lockwrite/test.py — --update-lock and --locked / --frozen (TC-0141 / ADR-0045 / ADR-0046)."""
import hashlib
import re
import shutil
import sys
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    if re.search(r"l2_stage3", comp, re.IGNORECASE):
        print("  [SKIP] lockwrite (C11 driver-only: l2_stage3 skipped)")
        tr.emit_suite_result({"Passed": 0, "Failed": 0, "Total": 0, "Results": []})

    here = Path(__file__).resolve().parent
    work_dir = tr.new_test_work_dir(ROOT, "lockwrite")
    reg = str(here / "registry")

    sum_json = "sha256:1518638bb4b3b34e4e6e4f1b8f4d87963903fa65982cd4436a7879b76d8f9bb3"
    sum_util = "sha256:1b2b177f5780a24361f5fe6d5469360242c756e586ff090a6c8ce040ff466400"
    sum_app = "sha256:be3c0be87ce419b5d94b25414d0121b89267f69cc381fe5710b02d4dd1e8d2fb"
    sum_leaf = "sha256:dc7402a459a97e6e0cf0c677a0c0b19b6403527b75db41744440747aa18dd79f"
    sum_git = "sha256:0bafd72a255e5089ae6082ce8d2596141782b0dadf10d5aadf3a68035d5b87b0"
    commit = "0123456789abcdef0123456789abcdef01234567"
    git_url = "https://example.com/util.git"

    def new_case_dir(name: str) -> Path:
        d = work_dir / f"case_{name}_{uuid.uuid4().hex[:8]}"
        shutil.copytree(here / "cases" / name, d)
        if name == "d2":
            sibling = work_dir / "leaf"
            if not sibling.exists():
                shutil.copytree(here / "cases" / "d2" / "leaf", sibling)
        return d

    def invoke_raw(args: list[str]) -> tuple[int, str, str]:
        rc, out, err, _ = tr.run_cmd([comp, *args], cwd=ROOT, merge_stderr=False)
        return rc, out.replace("\r\n", "\n"), err.replace("\r\n", "\n")

    def tmp_files(d: Path) -> list[Path]:
        return [p for p in d.iterdir() if p.is_file() and ".tmp-" in p.name]

    def new_git_cache(case_dir: Path) -> Path:
        hx = hashlib.sha256(f"git:{git_url}\n{commit}".encode("utf-8")).hexdigest()[:16]
        cd = case_dir / ".matum" / "deps" / f"git-{hx}"
        cd.mkdir(parents=True, exist_ok=True)
        (cd / "util.txt").write_text("git source\n", encoding="utf-8", newline="\n")
        return cd

    test_cases = [
        {"Name": "lockwrite/requires_manifest", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--update-lock"], "ExpectErrors": "error: --update-lock requires --manifest <file>"},
        {"Name": "lockwrite/d3_git_uncached", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/lockwrite/cases/git_uncached/matum.toml", "--update-lock", "--registry", reg], "ExpectErrors": "cannot compute checksum for 'https://example.com/util.git': run --fetch first"},
        {"Name": "lockwrite/d5_locked_missing", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/lockwrite/cases/stale/matum.toml", "--locked", "--verify-lock", "tests/lockwrite/cases/stale/absent.lock"], "ExpectErrors": "no lock file present, run --update-lock first"},
        {"Name": "lockwrite/d6_frozen_no_lock", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/lockwrite/cases/frozen/matum.toml", "--frozen", "--verify-lock", "tests/lockwrite/cases/frozen/absent.lock"], "ExpectErrors": "no lock file present, run --update-lock first"},
        {"Name": "lockwrite/d6_frozen_conflicts_update", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/lockwrite/cases/d1/matum.toml", "--frozen", "--update-lock"], "ExpectErrors": "error: --frozen cannot be combined with --update-lock"},
    ]
    res = tr.invoke_test_cases(test_cases, compiler=comp, category="Lockwrite")

    # D1
    d1 = new_case_dir("d1")
    d1_lock = d1 / "matum.lock"
    rc, out, err = invoke_raw(["--manifest", str(d1 / "matum.toml"), "--update-lock", "--registry", reg])
    d1_expect = f'version = 1\n\n[[package]]\nname = "acme.json"\nversion = "1.2.3"\nsource = "registry:acme.json"\nchecksum = "{sum_json}"\n\n[[package]]\nname = "beta.util"\nversion = "2.0.0"\nsource = "registry:beta.util"\nchecksum = "{sum_util}"\n'
    d1_actual = d1_lock.read_text(encoding="utf-8") if d1_lock.is_file() else "(no lock file)"
    d1_tmps = tmp_files(d1)
    tr.add_custom_result(res, "lockwrite/d1_bytes", "cli", d1_expect,
                         f"exit={rc} stdout={out.strip()} err={err.strip()} lock=[{d1_actual}] tmps={len(d1_tmps)}",
                         rc == 0 and out.strip() == "updated=2" and d1_actual == d1_expect and len(d1_tmps) == 0,
                         command=f"{comp} --manifest <tmp>/d1/matum.toml --update-lock --registry <reg>")

    # D2
    d2 = new_case_dir("d2")
    new_git_cache(d2)
    d2_lock = d2 / "matum.lock"
    rc, out, err = invoke_raw(["--manifest", str(d2 / "matum.toml"), "--update-lock", "--registry", reg])
    d2_expect = f'version = 1\n\n[[package]]\nname = "acme.json"\nversion = "1.2.3"\nsource = "registry:acme.json"\nchecksum = "{sum_json}"\n\n[[package]]\nname = "demo.pkg"\nversion = "1.0.0"\nsource = "local:./app"\nchecksum = "{sum_app}"\n\n[[package]]\nname = "git:{git_url}"\nversion = "-"\nsource = "git:{git_url}#{commit}"\nchecksum = "{sum_git}"\n\n[[package]]\nname = "local:../leaf"\nversion = "-"\nsource = "local:../leaf"\nchecksum = "{sum_leaf}"\n'
    d2_actual = d2_lock.read_text(encoding="utf-8") if d2_lock.is_file() else "(no lock file)"
    tr.add_custom_result(res, "lockwrite/d2_name_mapping", "cli", d2_expect,
                         f"exit={rc} stdout={out.strip()} err={err.strip()} lock=[{d2_actual}]",
                         rc == 0 and out.strip() == "updated=4" and d2_actual == d2_expect,
                         command=f"{comp} --manifest <tmp>/d2/matum.toml --update-lock --registry <reg>")

    # leaf_roundtrip
    rt_l_rc, rt_l_out, rt_l_err = invoke_raw(["--lock", str(d2_lock)])
    rt_v_rc, rt_v_out, rt_v_err = invoke_raw(["--manifest", str(d2 / "matum.toml"), "--verify-lock", str(d2_lock), "--registry", reg])
    rt_l_exp = f"version=1\npackage=acme.json 1.2.3 registry:acme.json {sum_json}\npackage=demo.pkg 1.0.0 local:./app {sum_app}\npackage=git:{git_url} - git:{git_url}#{commit} {sum_git}\npackage=local:../leaf - local:../leaf {sum_leaf}"
    rt_v_exp = f"dep=json source=registry:acme.json version=1.2.3\ndep=app source=local:./app version=-\ndep=leaf source=local:../leaf version=-\ndep=util source=git:{git_url} version=-\nverified=4"
    tr.add_custom_result(res, "lockwrite/leaf_roundtrip", "cli", f'lock: "{rt_l_exp}"; verify: "{rt_v_exp}"',
                         f"lock: exit={rt_l_rc} stdout={rt_l_out.strip()} err={rt_l_err.strip()}; verify: exit={rt_v_rc} stdout={rt_v_out.strip()} err={rt_v_err.strip()}",
                         rt_l_rc == 0 and rt_l_out.strip() == rt_l_exp and rt_v_rc == 0 and rt_v_out.strip() == rt_v_exp,
                         command=f"{comp} --lock <written.lock>; --verify-lock <written.lock>")

    # D4 atomic failure
    af = new_case_dir("stale")
    af_lock = af / "matum.lock"
    orig_lock = f'version = 1\n\n[[package]]\nname = "acme.json"\nversion = "1.2.3"\nsource = "registry:acme.json"\nchecksum = "{sum_json}"\n'
    af_lock.write_text(orig_lock, encoding="utf-8", newline="\n")
    rc, out, err = invoke_raw(["--manifest", "tests/lockwrite/cases/git_uncached/matum.toml", "--update-lock", str(af_lock), "--registry", reg])
    af_after = af_lock.read_text(encoding="utf-8")
    af_tmps = tmp_files(af)
    tr.add_custom_result(res, "lockwrite/d4_atomic_failure", "cli", "nonzero exit + D3 diagnostic + unchanged + 0 tmps",
                         f"exit={rc} err={err.strip()} unchanged={af_after == orig_lock} tmps={len(af_tmps)}",
                         rc != 0 and ("cannot compute checksum for 'https://example.com/util.git': run --fetch first" in err) and af_after == orig_lock and len(af_tmps) == 0)

    # D4 atomic success
    a_s = new_case_dir("stale")
    as_lock = a_s / "custom.lock"
    as_lock.write_text(f'version = 1\n\n[[package]]\nname = "obsolete.pkg"\nversion = "9.9.9"\nsource = "registry:obsolete.pkg"\nchecksum = "{sum_json}"\n', encoding="utf-8", newline="\n")
    as_args = ["--manifest", str(a_s / "matum.toml"), "--update-lock", str(as_lock), "--registry", reg]
    r1, _, _ = invoke_raw(as_args)
    b1 = as_lock.read_text(encoding="utf-8")
    r2, _, _ = invoke_raw(as_args)
    b2 = as_lock.read_text(encoding="utf-8")
    as_tmps = tmp_files(a_s)
    tr.add_custom_result(res, "lockwrite/d4_atomic_success", "cli", orig_lock,
                         f"exit={r1}/{r2} tmps={len(as_tmps)}",
                         r1 == 0 and r2 == 0 and b1 == orig_lock and b2 == orig_lock and len(as_tmps) == 0)

    # D5 locked ok
    lk = new_case_dir("stale")
    lk_lock = lk / "matum.lock"
    lk_lock.write_text(orig_lock, encoding="utf-8", newline="\n")
    rc, out, err = invoke_raw(["--manifest", str(lk / "matum.toml"), "--locked", "--verify-lock", str(lk_lock), "--registry", reg])
    lk_exp = "dep=json source=registry:acme.json version=1.2.3\nverified=1"
    tr.add_custom_result(res, "lockwrite/d5_locked_ok", "cli", lk_exp,
                         f"exit={rc} stdout={out.strip()} err={err.strip()}",
                         rc == 0 and out.strip() == lk_exp and lk_lock.read_text(encoding="utf-8") == orig_lock)

    # D5 locked out of date
    lo = new_case_dir("stale")
    lo_lock = lo / "matum.lock"
    lo_stale = f'version = 1\n\n[[package]]\nname = "obsolete.pkg"\nversion = "9.9.9"\nsource = "registry:obsolete.pkg"\nchecksum = "{sum_json}"\n'
    lo_lock.write_text(lo_stale, encoding="utf-8", newline="\n")
    rc, out, err = invoke_raw(["--manifest", str(lo / "matum.toml"), "--locked", "--verify-lock", str(lo_lock), "--registry", reg])
    tr.add_custom_result(res, "lockwrite/d5_locked_out_of_date", "cli", "lock file is out of date, run --update-lock",
                         f"exit={rc} err={err.strip()}",
                         rc != 0 and ("lock file is out of date, run --update-lock" in err) and lo_lock.read_text(encoding="utf-8") == lo_stale)

    # D6 frozen missing entry
    fm = new_case_dir("frozen")
    fm_lock = fm / "partial.lock"
    fm_lock.write_text(orig_lock, encoding="utf-8", newline="\n")
    rc, out, err = invoke_raw(["--manifest", str(fm / "matum.toml"), "--frozen", "--verify-lock", str(fm_lock), "--registry", reg])
    tr.add_custom_result(res, "lockwrite/d6_frozen_missing_entry", "cli", "no lock entry for 'beta.util'",
                         f"exit={rc} err={err.strip()}",
                         rc != 0 and ("no lock entry for 'beta.util'" in err) and fm_lock.read_text(encoding="utf-8") == orig_lock)

    # D6 frozen ok
    fo = new_case_dir("frozen")
    fo_lock = fo / "matum.lock"
    fo_lock.write_text(d1_expect, encoding="utf-8", newline="\n")
    rc, out, err = invoke_raw(["--manifest", str(fo / "matum.toml"), "--frozen", "--verify-lock", str(fo_lock), "--registry", reg])
    fo_exp = "dep=json source=registry:acme.json version=1.2.3\ndep=util source=registry:beta.util version=2.0.0\nverified=2"
    tr.add_custom_result(res, "lockwrite/d6_frozen_ok", "cli", fo_exp,
                         f"exit={rc} stdout={out.strip()} err={err.strip()}",
                         rc == 0 and out.strip() == fo_exp)

    # ADR-0046 leaf_bad_combo
    bl = work_dir / "bad_leaf.lock"
    bl.write_text(f'version = 1\n\n[[package]]\nname = "local:../leaf"\nversion = "1.0.0"\nsource = "local:../leaf"\nchecksum = "{sum_leaf}"\n', encoding="utf-8", newline="\n")
    rc, out, err = invoke_raw(["--lock", str(bl)])
    tr.add_custom_result(res, "lockwrite/leaf_bad_combo", "cli", "invalid leaf entry",
                         f"exit={rc} err={err.strip()}",
                         rc != 0 and ("invalid leaf entry" in err))

    # SL-07 input order independent
    s7a, s7b = new_case_dir("d1"), new_case_dir("d1")
    (s7b / "matum.toml").write_text('[package]\nname = "app"\nid = "demo.app"\nversion = "1.0.0"\ndependencies = { util = "registry:beta.util@2.0.0", json = "registry:acme.json@1.2.3" }\n', encoding="utf-8", newline="\n")
    ra, _, _ = invoke_raw(["--manifest", str(s7a / "matum.toml"), "--update-lock", "--registry", reg])
    rb, _, _ = invoke_raw(["--manifest", str(s7b / "matum.toml"), "--update-lock", "--registry", reg])
    ta = (s7a / "matum.lock").read_text(encoding="utf-8")
    tb = (s7b / "matum.lock").read_text(encoding="utf-8")
    tr.add_custom_result(res, "lockwrite/sl07_input_order_independent", "cli", d1_expect,
                         f"exit={ra}/{rb}",
                         ra == 0 and rb == 0 and ta == d1_expect and tb == d1_expect)

    tr.emit_suite_result(res)
