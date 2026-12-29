"""tests/fetch/test.py — path & closure dependency fetch orchestration (TC-0034 / TC-0139)."""
import hashlib
import re
import shutil
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TC146_REG_ROOT = "r" * 810

TEST_CASES = [
    {"Name": "fetch/missing_dir", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/fetch/missing_dir.toml", "--fetch"], "ExpectErrors": "missing_dir.toml:6: error: dependency 'm': path '../checksum/nope' is not a directory"},
    {"Name": "fetch/not_a_dir", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/fetch/not_a_dir.toml", "--fetch"], "ExpectErrors": "not_a_dir.toml:6: error: dependency 'm': path '../checksum/tree/a.mtm' is not a directory"},
    {"Name": "fetch/checksum_mismatch", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/fetch/checksum_mismatch.toml", "--fetch", "--lock", "tests/fetch/checksum_mismatch.lock"], "ExpectErrors": "checksum_mismatch.toml:6: error: checksum mismatch for 'local:../checksum/tree': expected 'sha256:0000000000000000000000000000000000000000000000000000000000000000', got 'sha256:c171ba76024282fb95a736e3bb3ade9c2b3a89da16865e67c6987ceed6a3af60'"},
    {"Name": "fetch/registry_missing_dir", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/fetch/registry.toml", "--fetch"], "ExpectErrors": "registry.toml:6: error: dependency 'r': registry source 'acme.json/1.2.3' does not exist"},
    {"Name": "fetch/git_no_lock", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/fetch/git.toml", "--fetch"], "ExpectErrors": "git.toml:6: error: dependency 'g': cannot resolve git revision without a lock entry for 'git:https://example.com/a.git'"},
    {"Name": "fetch/tc0146_registry_source_path_too_long", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "SkipCompiler": "l2_stage3", "CompilerArgs": ["--manifest", "tests/fetch/tc0146_registry_source_path.toml", "--fetch", "--registry", TC146_REG_ROOT, "--lock", "tests/fetch/tc0146_registry_source_path.lock"], "ExpectErrors": "tests/fetch/tc0146_registry_source_path.toml:5: error: registry source path for 'm' is too long (2090 bytes, limit 2047 bytes)"},
]


def closure_fixture_checksum(fpath: Path) -> str:
    data = fpath.read_bytes()
    file_hash = hashlib.sha256(data).hexdigest()
    record = f"matum.toml\x00{len(data)}\x00{file_hash}\n".encode("utf-8")
    return "sha256:" + hashlib.sha256(record).hexdigest()


if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Fetch")
    work = Path(res["WorkDir"])

    tree_sum = "sha256:c171ba76024282fb95a736e3bb3ade9c2b3a89da16865e67c6987ceed6a3af60"
    single_sum = "sha256:a753b67c2b5c618c87fb544fcca325ccc77777132626e3f3214223c23123ac69"
    closure_dir = work / "closure"
    if closure_dir.exists():
        shutil.rmtree(closure_dir)
    closure_dir.mkdir(parents=True, exist_ok=True)
    closure_manifest = closure_dir / "matum.toml"
    shutil.copyfile(ROOT / "tests/fetch/closure.toml", closure_manifest)
    closure_registry = ROOT / "tests/resolve/registry"
    closure_app_sum = "sha256:6e8facf3207f41cda6e2a91453ec81ff64cd79e22d9da305e1fbcd9962b9ac52"
    closure_json_sum = "sha256:17fc5f28c3bb907872446f0e5d51f42229b5322411d4439a4bf6de174d435501"

    path_dir = work / "closure-path"
    if path_dir.exists():
        shutil.rmtree(path_dir)
    shutil.copytree(ROOT / "tests/depverify/closure", path_dir)
    path_app_sum = closure_fixture_checksum(path_dir / "app/matum.toml")
    path_leaf_sum = closure_fixture_checksum(path_dir / "leaf/matum.toml")

    cycle_dir = work / "closure-cycle"
    cycle_dir.mkdir(parents=True, exist_ok=True)
    cycle_manifest = cycle_dir / "matum.toml"
    shutil.copyfile(ROOT / "tests/fetch/closure_cycle.toml", cycle_manifest)

    cli_cases = [
        {"Name": "fetch/closure_cross_root_cycle", "SkipCompiler": "l2_stage3", "Args": ["--manifest", str(cycle_manifest), "--fetch", "--registry", str(closure_registry)], "ExpectError": "circular dependency detected: acme.cyca -> acme.cycb -> acme.cyca"},
        {"Name": "fetch/closure_path", "SkipCompiler": "l2_stage3", "Args": ["--manifest", str(path_dir / "matum.toml"), "--fetch"], "ExpectOutput": f"fetched=app source=local:./app version=- checksum={path_app_sum} cache=- lock=none\nfetched=demo.app source=local:../leaf version=- checksum={path_leaf_sum} cache=- lock=none", "UnchangedFile": path_dir / "ok.lock"},
        {"Name": "fetch/closure_registry", "SkipCompiler": "l2_stage3", "Args": ["--manifest", str(closure_manifest), "--fetch", "--registry", str(closure_registry)], "ExpectOutput": f"fetched=app source=registry:acme.app version=1.0.0 checksum={closure_app_sum} cache=.matum/deps/registry-00b0eb7ffea2789e lock=none\nfetched=acme.app source=registry:acme.json version=1.9.0 checksum={closure_json_sum} cache=.matum/deps/registry-8d97a475ad59d105 lock=none"},
        {"Name": "fetch/closure_checksum_mismatch", "SkipCompiler": "l2_stage3", "Args": ["--manifest", str(closure_manifest), "--fetch", "--registry", str(closure_registry), "--lock", str(ROOT / "tests/fetch/closure_bad.lock")], "ExpectError": f"checksum mismatch for 'registry:acme.json': expected 'sha256:0000000000000000000000000000000000000000000000000000000000000000', got '{closure_json_sum}'"},
        {"Name": "fetch/closure_cached", "SkipCompiler": "l2_stage3", "Args": ["--manifest", str(closure_manifest), "--fetch", "--registry", str(closure_registry)], "ExpectOutput": f"cached=app source=registry:acme.app version=1.0.0 checksum={closure_app_sum} cache=.matum/deps/registry-00b0eb7ffea2789e lock=none\ncached=acme.app source=registry:acme.json version=1.9.0 checksum={closure_json_sum} cache=.matum/deps/registry-8d97a475ad59d105 lock=none"},
        {"Name": "fetch/path", "Args": ["--manifest", "tests/fetch/path.toml", "--fetch"], "ExpectOutput": f"fetched=m source=local:../checksum/tree version=- checksum={tree_sum} cache=- lock=none"},
        {"Name": "fetch/two_deps", "Args": ["--manifest", "tests/fetch/two_deps.toml", "--fetch"], "ExpectOutput": f"fetched=m source=local:../checksum/tree version=- checksum={tree_sum} cache=- lock=none\nfetched=s source=local:../checksum/single version=- checksum={single_sum} cache=- lock=none"},
        {"Name": "fetch/lock_ok", "Args": ["--manifest", "tests/fetch/lock_ok.toml", "--fetch", "--lock", "tests/fetch/lock_ok.lock"], "ExpectOutput": f"fetched=m source=local:../checksum/tree version=- checksum={tree_sum} cache=- lock=ok"},
        {"Name": "fetch/lock_missing", "Args": ["--manifest", "tests/fetch/lock_missing.toml", "--fetch", "--lock", "tests/fetch/lock_missing.lock"], "ExpectOutput": f"fetched=m source=local:../checksum/tree version=- checksum={tree_sum} cache=- lock=missing"},
        {"Name": "fetch/requires_manifest", "Args": ["--fetch"], "ExpectError": "error: --fetch requires --manifest <file>"},
    ]

    for c in cli_cases:
        skip_pat = c.get("SkipCompiler")
        if skip_pat and re.search(skip_pat, comp, re.IGNORECASE):
            print(f"  [SKIP] {c['Name']} (compiler skipped: {skip_pat})")
            continue
        uf = c.get("UnchangedFile")
        before = uf.read_bytes() if uf else None
        t0 = time.perf_counter()
        rc, out, _, _ = tr.run_cmd([comp, *c["Args"]], cwd=ROOT)
        dur = int((time.perf_counter() - t0) * 1000)
        unchanged = True if not uf else (uf.is_file() and uf.read_bytes() == before)
        actual = out.replace("\r\n", "\n").strip()
        if "ExpectError" in c:
            expect = c["ExpectError"]
            ok = rc != 0 and (expect in actual) and unchanged
        else:
            expect = c["ExpectOutput"].strip()
            ok = rc == 0 and actual == expect and unchanged
        tr.add_custom_result(res, c["Name"], "cli", expect.replace("\n", "\\n"), actual, ok,
                             command=" ".join([comp, *c["Args"]]), output="" if ok else actual, duration_ms=dur)

    tr.emit_suite_result(res)
