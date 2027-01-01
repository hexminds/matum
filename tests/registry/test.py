"""tests/registry/test.py — registry: local mirror fetch + cache skeleton (TC-0035 / TC-0147)."""
import os
import re
import shutil
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

SUM1 = "sha256:601a9e6f4928a86aee055ff88b487b98c6334f590a5971562cd0e241f433b65a"
SUM_ALT = "sha256:f16c528cfa6f7c33756ea1420bbea674981363d44c9f4d93767b987e52d4e8e7"
ZERO_SUM = "sha256:0000000000000000000000000000000000000000000000000000000000000000"
CACHE1 = ".matum/deps/registry-f21d65217863c84e"
TOO_LONG_REG = "r" * 2048
TOO_LONG_LOCK = "l" * 2048
CACHE_ROOT = Path(__file__).resolve().parent / ".matum"

TEST_CASES = [
    {"Name": "registry/star_no_lock", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/registry/star_no_lock.toml", "--fetch"], "ExpectErrors": "star_no_lock.toml:6: error: dependency 'r': cannot resolve version '*' without a lock entry for 'acme.json'"},
    {"Name": "registry/checksum_mismatch", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/registry/checksum_mismatch.toml", "--fetch", "--lock", "tests/registry/checksum_mismatch.lock"], "ExpectErrors": f"checksum_mismatch.toml:6: error: checksum mismatch for 'registry:acme.json': expected '{ZERO_SUM}', got '{SUM1}'"},
    {"Name": "registry/missing_ver", "File": "tests/manifest/empty.mtm", "Type": "compile_error", "CompilerArgs": ["--manifest", "tests/registry/missing_ver.toml", "--fetch"], "ExpectErrors": "missing_ver.toml:6: error: dependency 'r': registry source 'acme.json/9.9.9' does not exist"},
]

CLI_CASES = [
    {"Name": "registry/fetch", "Args": ["--manifest", "tests/registry/fetch.toml", "--fetch"], "ExpectOutput": f"fetched=r source=registry:acme.json version=1.0.0 checksum={SUM1} cache={CACHE1} lock=none"},
    {"Name": "registry/star_locked", "Args": ["--manifest", "tests/registry/star_locked.toml", "--fetch", "--lock", "tests/registry/star_locked.lock"], "ExpectOutput": f"fetched=r source=registry:acme.json version=1.0.0 checksum={SUM1} cache={CACHE1} lock=ok"},
    {"Name": "registry/lock_ok", "Args": ["--manifest", "tests/registry/lock_ok.toml", "--fetch", "--lock", "tests/registry/lock_ok.lock"], "ExpectOutput": f"fetched=r source=registry:acme.json version=1.0.0 checksum={SUM1} cache={CACHE1} lock=ok"},
    {"Name": "registry/cached", "Args": ["--manifest", "tests/registry/fetch.toml", "--fetch"], "ExpectOutput": f"fetched=r source=registry:acme.json version=1.0.0 checksum={SUM1} cache={CACHE1} lock=none", "RunTwice": True, "SecondExpectOutput": f"cached=r source=registry:acme.json version=1.0.0 checksum={SUM1} cache={CACHE1} lock=none"},
    {"Name": "registry/root_cli", "Args": ["--manifest", "tests/registry/root_cli.toml", "--fetch", "--registry", "tests/registry/altroot"], "ExpectOutput": f"fetched=r source=registry:acme.json version=1.0.0 checksum={SUM_ALT} cache={CACHE1} lock=none"},
    {"Name": "registry/root_env", "Args": ["--manifest", "tests/registry/root_env.toml", "--fetch"], "Env": {"MATUM_REGISTRY": "tests/registry/altroot"}, "ExpectOutput": f"fetched=r source=registry:acme.json version=1.0.0 checksum={SUM_ALT} cache={CACHE1} lock=none"},
    {"Name": "registry/root_config", "Args": ["--manifest", "tests/registry/root_config.toml", "--fetch", "--config", "tests/registry/root_config.json"], "ExpectOutput": f"fetched=r source=registry:acme.json version=1.0.0 checksum={SUM_ALT} cache={CACHE1} lock=none"},
    {"Name": "registry/tc0147_cli_registry_fetch_too_long", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/registry/fetch.toml", "--fetch", "--registry", TOO_LONG_REG], "ExpectError": "--registry: error: registry root is too long (2048 bytes, limit 2047 bytes)"},
    {"Name": "registry/tc0147_env_registry_resolve_too_long", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/resolve/star_locked.toml", "--resolve"], "Env": {"MATUM_REGISTRY": TOO_LONG_REG}, "ExpectError": "MATUM_REGISTRY: error: registry root is too long (2048 bytes, limit 2047 bytes)"},
    {"Name": "registry/tc0147_locked_registry_too_long", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/registry/lock_ok.toml", "--fetch", "--locked", "--lock", "tests/registry/lock_ok.lock", "--registry", TOO_LONG_REG], "ExpectError": "--registry: error: registry root is too long (2048 bytes, limit 2047 bytes)"},
    {"Name": "registry/tc0147_verify_lock_registry_too_long", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/registry/lock_ok.toml", "--verify-lock", "tests/registry/lock_ok.lock", "--registry", TOO_LONG_REG], "ExpectError": "--registry: error: registry root is too long (2048 bytes, limit 2047 bytes)"},
    {"Name": "registry/tc0147_update_lock_registry_too_long", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/registry/fetch.toml", "--update-lock", "--registry", TOO_LONG_REG], "ExpectError": "--registry: error: registry root is too long (2048 bytes, limit 2047 bytes)"},
    {"Name": "registry/tc0147_config_registry_too_long", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/registry/fetch.toml", "--fetch", "--config", "tests/registry/tc0147_registry_root_too_long.json"], "ExpectError": "tests/registry/tc0147_registry_root_too_long.json: error: registry root is too long (2048 bytes, limit 2047 bytes)"},
    {"Name": "registry/tc0148_update_lock_target_too_long", "SkipCompiler": "self-hosted", "Args": ["--manifest", "tests/registry/fetch.toml", "--update-lock", TOO_LONG_LOCK], "ExpectError": "--update-lock: error: lock file path is too long (2048 bytes, limit 2047 bytes)"},
    {"Name": "registry/registry_requires_arg", "Args": ["--registry"], "ExpectError": "error: --registry requires <dir>"},
    {"Name": "registry/fetch_requires_manifest", "Args": ["--fetch"], "ExpectError": "error: --fetch requires --manifest <file>"},
]


def clear_cache() -> None:
    if CACHE_ROOT.exists():
        shutil.rmtree(CACHE_ROOT, ignore_errors=True)


if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Registry")
    for c in CLI_CASES:
        skip_pat = c.get("SkipCompiler")
        if tr.should_skip_compiler(skip_pat, comp):
            print(f"  [SKIP] {c['Name']} (compiler skipped: {skip_pat})")
            continue
        clear_cache()
        env = None
        if c.get("Env"):
            env = os.environ.copy()
            env.update(c["Env"])
        runs = 2 if c.get("RunTwice") else 1
        ok, actual, expect = True, "", ""
        t0 = time.perf_counter()
        for r_idx in range(1, runs + 1):
            rc, out, _, _ = tr.run_cmd([comp, *c["Args"]], cwd=ROOT, env=env)
            actual = out.replace("\r\n", "\n").strip()
            if "ExpectError" in c:
                expect = c["ExpectError"]
                ok = rc != 0 and (expect in actual)
            else:
                expect = (c["ExpectOutput"] if r_idx == 1 else c["SecondExpectOutput"]).strip()
                ok = rc == 0 and actual == expect
            if not ok:
                break
        dur = int((time.perf_counter() - t0) * 1000)
        tr.add_custom_result(res, c["Name"], "cli", expect.replace("\n", "\\n"), actual, ok,
                             command=" ".join([comp, *c["Args"]]), output="" if ok else actual, duration_ms=dur)
    clear_cache()
    tr.emit_suite_result(res)
