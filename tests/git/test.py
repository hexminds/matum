"""tests/git/test.py — git: dependency fetch orchestration (TC-0036)."""
import hashlib
import os
import re
import shutil
import stat
import sys
import time
from pathlib import Path


def _rmtree_force(path: Path) -> None:
    """Remove a directory tree including read-only files (e.g. Windows .git pack files)."""
    if not path.exists():
        return

    def _handle_err(func, p, _exc):
        try:
            os.chmod(p, stat.S_IWRITE | stat.S_IREAD)
            func(p)
        except OSError:
            pass

    if sys.version_info >= (3, 12):
        shutil.rmtree(path, onexc=_handle_err)
    else:
        shutil.rmtree(path, onerror=_handle_err)

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    git_exe = shutil.which("git")
    if not git_exe:
        print("  [SKIP] git suite: git not found on PATH")
        tr.emit_suite_result({"Passed": 0, "Failed": 0, "Total": 0, "Results": []})

    work = tr.new_test_work_dir(ROOT, "git")
    repo = work / "repo.git"
    url = "https://test.local/repo.git"
    if repo.exists():
        _rmtree_force(repo)
    (repo / "src").mkdir(parents=True, exist_ok=True)
    (repo / "lib.mtm").write_text("module lib\nvalue = 42\n", encoding="utf-8", newline="\n")
    (repo / "src" / "nested.mtm").write_text("module nested\nvalue = 7\n", encoding="utf-8", newline="\n")

    def git_ok(*args: str, env: dict | None = None) -> str:
        rc, out, _, _ = tr.run_cmd([git_exe, "-C", str(repo), *args], env=env)
        if rc != 0:
            raise RuntimeError(f"git {' '.join(args)} failed (rc={rc}): {out}")
        return out.strip()

    git_ok("init", "-q")
    git_ok("config", "user.name", "matum test")
    git_ok("config", "user.email", "matum@example.invalid")
    git_ok("config", "commit.gpgsign", "false")
    git_ok("add", "-A")
    c_env = os.environ.copy()
    c_env["GIT_AUTHOR_DATE"] = "2024-01-01T00:00:00+00:00"
    c_env["GIT_COMMITTER_DATE"] = "2024-01-01T00:00:00+00:00"
    git_ok("-c", "commit.gpgsign=false", "commit", "-q", "-m", "fixture", env=c_env)

    commit = git_ok("rev-parse", "HEAD")
    short = commit[:7]
    _, sum_out, _, _ = tr.run_cmd([comp, "--checksum", str(repo)], cwd=ROOT)
    tree_sum = sum_out.strip()

    key = "git-" + hashlib.sha256(f"git:{url}\n{commit}".encode("utf-8")).hexdigest()[:16]
    cache = f".matum/deps/{key}"

    work_fwd = str(work.resolve()).replace("\\", "/")
    if re.match(r"^[a-z]:", work_fwd):
        work_fwd = work_fwd[0].upper() + work_fwd[1:]
    file_base = f"file:///{work_fwd}" if not work_fwd.startswith("/") else f"file://{work_fwd}"

    manifest_full = work / "clone.toml"
    manifest_short = work / "short.toml"
    lock_ok = work / "lock_ok.lock"
    lock_missing = work / "lock_missing.lock"
    lock_bad = work / "lock_bad.lock"

    header = (
        "# git fixture\n[package]\nname = \"app\"\nid = \"test.app\"\nversion = \"0.1.0\"\n"
        "dependencies = { g = \"git:https://test.local/repo.git#REV\" }\n"
    )
    manifest_full.write_text(header.replace("REV", commit), encoding="utf-8", newline="\n")
    manifest_short.write_text(header.replace("REV", short), encoding="utf-8", newline="\n")

    zero_sum = "sha256:0000000000000000000000000000000000000000000000000000000000000000"
    lock_ok.write_text(f'version = 1\n\n[[package]]\nname = "test.repo"\nversion = "1.0.0"\nsource = "git:{url}#{commit}"\nchecksum = "{tree_sum}"\n', encoding="utf-8", newline="\n")
    lock_missing.write_text(f'version = 1\n\n[[package]]\nname = "other.lib"\nversion = "0.1.0"\nsource = "registry:other.lib"\nchecksum = "{zero_sum}"\n', encoding="utf-8", newline="\n")
    lock_bad.write_text(f'version = 1\n\n[[package]]\nname = "test.repo"\nversion = "1.0.0"\nsource = "git:{url}#{commit}"\nchecksum = "{zero_sum}"\n', encoding="utf-8", newline="\n")

    cache_root = work / ".matum"
    missing_git = r"C:\nonexistent\git-missing.exe" if os.name == "nt" else "/nonexistent/git-missing"

    cli_cases = [
        {"Name": "git/clone", "Args": ["--manifest", str(manifest_full), "--fetch"], "ExpectOutput": f"fetched=g source=git:{url} version={commit} checksum={tree_sum} cache={cache} lock=none"},
        {"Name": "git/cached", "Args": ["--manifest", str(manifest_full), "--fetch"], "RunTwice": True, "ExpectOutput": f"fetched=g source=git:{url} version={commit} checksum={tree_sum} cache={cache} lock=none", "SecondExpectOutput": f"cached=g source=git:{url} version={commit} checksum={tree_sum} cache={cache} lock=none"},
        {"Name": "git/lock_ok", "Args": ["--manifest", str(manifest_full), "--fetch", "--lock", str(lock_ok)], "ExpectOutput": f"fetched=g source=git:{url} version={commit} checksum={tree_sum} cache={cache} lock=ok"},
        {"Name": "git/lock_missing", "Args": ["--manifest", str(manifest_full), "--fetch", "--lock", str(lock_missing)], "ExpectOutput": f"fetched=g source=git:{url} version={commit} checksum={tree_sum} cache={cache} lock=missing"},
        {"Name": "git/checksum_mismatch", "Args": ["--manifest", str(manifest_full), "--fetch", "--lock", str(lock_bad)], "ExpectError": f"checksum mismatch for 'git:{url}': expected '{zero_sum}', got '{tree_sum}'"},
        {"Name": "git/short_rev", "Args": ["--manifest", str(manifest_short), "--fetch"], "ExpectOutput": f"fetched=g source=git:{url} version={commit} checksum={tree_sum} cache={cache} lock=none"},
        {"Name": "git/core_config_override", "Args": ["--manifest", str(manifest_full), "--fetch"], "Env": {"GIT_CONFIG_COUNT": "2", "GIT_CONFIG_KEY_1": "core.autocrlf", "GIT_CONFIG_VALUE_1": "true"}, "ExpectOutput": f"fetched=g source=git:{url} version={commit} checksum={tree_sum} cache={cache} lock=none"},
        {"Name": "git/matum_git_missing", "Args": ["--manifest", str(manifest_full), "--fetch"], "Env": {"MATUM_GIT": missing_git}, "ExpectError": "git is not available"},
    ]

    res = {"Passed": 0, "Failed": 0, "Total": 0, "Results": []}
    for c in cli_cases:
        if cache_root.exists():
            _rmtree_force(cache_root)
        env = os.environ.copy()
        env["GIT_CONFIG_COUNT"] = "1"
        env["GIT_CONFIG_KEY_0"] = f"url.{file_base}.insteadOf"
        env["GIT_CONFIG_VALUE_0"] = "https://test.local"
        if c.get("Env"):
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
                expect = c["ExpectOutput"] if r_idx == 1 else c["SecondExpectOutput"]
                ok = rc == 0 and actual == expect
            if not ok:
                break
        dur = int((time.perf_counter() - t0) * 1000)
        tr.add_custom_result(res, c["Name"], "cli", expect.replace("\n", "\\n"), actual, ok,
                             command=" ".join([comp, *c["Args"]]), output="" if ok else actual, duration_ms=dur)

    tr.emit_suite_result(res)
