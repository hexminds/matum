#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Cross-platform unified verification entry point for Matum (`python tools/verify.py`).

Tiered verification aligned with the tri-repo governance baseline:
    T0: python tools/verify.py --docs-only           # pure-doc card guard (rejects code edits)
    T0+: python tools/verify.py --gates-only         # fast doc/index/budget/site gates for post-Handoff closeout
    T1: python tools/verify.py --category arrays     # targeted single-suite TDD
    T2: python tools/verify.py --fast                # doc gates + build + fast regression
    T3: python tools/verify.py                       # doc gates + build + full parallel suite (stamps .verify_stamp.json)
    T4: python tools/verify.py --bootstrap           # T3 + L2 fixed point + L2 full 0-Fail re-run (stamps .verify_stamp.json)
"""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import time

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import env_config as ec  # noqa: E402

REPO_ROOT = ec.REPO_ROOT
STAMP_FILE = REPO_ROOT / ".verify_stamp.json"
CODE_PATTERN = re.compile(r"\.(c|h|mtm|ps1|py|js|mjs|json|yml|yaml|cmake)$|^CMakeLists\.txt$")
TIER_RANK = {"t3": 1, "t4_bootstrap": 2}


def _step(title: str) -> None:
    print(f"\n--- {title} ---", flush=True)


def _run(cmd: list[str], env: dict[str, str]) -> int:
    proc = subprocess.run(cmd, cwd=str(REPO_ROOT), env=env, check=False)
    return proc.returncode


def _gate_pass_detail(stdout: str) -> str:
    lines = [ln.strip() for ln in (stdout or "").splitlines() if ln.strip()]
    if not lines:
        return ""
    if len(lines) > 1 and all(ln.startswith("OK ") for ln in lines):
        return f"{len(lines)} ok"
    return lines[-1]


def _run_gate(
    name: str,
    cmd: list[str],
    env: dict[str, str],
    records: list[tuple[str, str, float]],
) -> bool:
    """Run a fast verification gate with concise PASS/FAIL output; dump full logs on failure."""
    t0 = time.perf_counter()
    proc = subprocess.run(
        cmd,
        cwd=str(REPO_ROOT),
        env=env,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    dt = time.perf_counter() - t0
    ok = proc.returncode == 0
    mark = "PASS" if ok else "FAIL"
    detail = _gate_pass_detail(proc.stdout) if ok else ""
    suffix = f"  {detail}" if detail else ""
    print(f"[{mark}] {name:<22s} ({dt:5.2f}s){suffix}", flush=True)
    if not ok:
        combined = "\n".join(part.rstrip() for part in (proc.stdout, proc.stderr) if part and part.strip())
        for line in combined.splitlines():
            print(f"       {line}", file=sys.stderr, flush=True)
    records.append((name, mark, dt))
    return ok


def _print_summary(records: list[tuple[str, str, float]]) -> None:
    print("\n" + "=" * 60)
    print("Summary")
    total = 0.0
    for name, mark, dt in records:
        total += dt
        print(f"  [{mark}] {name:<22s} ({dt:6.2f}s)")
    print(f"  Total time: {total:.2f}s")
    print("=" * 60)


def _git_stdout(args: list[str], env: dict[str, str]) -> str:
    p = subprocess.run(
        ["git", *args],
        cwd=str(REPO_ROOT),
        env=env,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    return p.stdout or ""


def _changed_files(staged: bool, env: dict[str, str]) -> list[str]:
    cmds = (
        [["diff", "--cached", "--name-only"]]
        if staged
        else [
            ["diff", "--name-only", "HEAD"],
            ["ls-files", "--others", "--exclude-standard"],
        ]
    )
    out: set[str] = set()
    for cmd in cmds:
        for line in _git_stdout(cmd, env).splitlines():
            s = line.strip()
            if s:
                out.add(s)
    return sorted(out)


def _is_doc_only_path(rel: str) -> bool:
    norm = rel.replace("\\", "/").removeprefix("./")
    return (
        norm == ".verify_stamp.json"
        or norm.startswith(".ai/")
        or norm.startswith("tracking/")
        or norm.startswith("docs/site/")
        or norm.endswith(".md")
    )


def _compute_code_fingerprint(env: dict[str, str], base_ref: str = "HEAD") -> tuple[str, str]:
    """Compute a deterministic SHA-256 over non-doc workspace changes vs base_ref and upstream tools."""
    head = _git_stdout(["rev-parse", "HEAD"], env).strip() or "UNKNOWN"
    h = hashlib.sha256()
    h.update(f"platform={sys.platform}\n".encode("utf-8"))

    changed: set[str] = set()
    for cmd in (["diff", "--name-only", base_ref], ["ls-files", "--others", "--exclude-standard"]):
        for line in _git_stdout(cmd, env).splitlines():
            s = line.strip()
            if s:
                changed.add(s)

    for rel in sorted(changed):
        if _is_doc_only_path(rel):
            continue
        p = REPO_ROOT / rel
        if p.is_file():
            fh = hashlib.sha256(p.read_bytes()).hexdigest()
            h.update(f"file:{rel}:{fh}\n".encode("utf-8"))
        else:
            h.update(f"deleted:{rel}\n".encode("utf-8"))

    # Include resolved upstream toolchain binary stats so rebuilding tatum invalidates the stamp.
    for name, resolver in (("tatum", ec.resolve_tatum), ("tatum_link", ec.resolve_tatum_link)):
        try:
            tool_path, _ = resolver(env=env)
        except Exception:
            tool_path = None
        if tool_path:
            tp = Path(tool_path)
            try:
                st = tp.stat()
                h.update(f"tool:{name}:{tp.resolve()}:{st.st_size}:{st.st_mtime_ns}\n".encode("utf-8"))
            except OSError:
                h.update(f"tool:{name}:{tool_path}:missing\n".encode("utf-8"))
        else:
            h.update(f"tool:{name}:none\n".encode("utf-8"))

    return h.hexdigest(), head


def _stamp_is_valid(stamp: dict, requested_tier: str, env: dict[str, str]) -> tuple[bool, str]:
    if TIER_RANK.get(str(stamp.get("tier", "")), 0) < TIER_RANK[requested_tier]:
        return False, ""
    stamped_head = str(stamp.get("head", "")).strip()
    if not stamped_head or stamped_head == "UNKNOWN":
        return False, ""
    chk = subprocess.run(
        ["git", "cat-file", "-e", f"{stamped_head}^{{commit}}"],
        cwd=str(REPO_ROOT),
        env=env,
        capture_output=True,
        check=False,
    )
    if chk.returncode != 0:
        return False, ""
    fp_vs_stamped, _ = _compute_code_fingerprint(env, base_ref=stamped_head)
    return fp_vs_stamped == stamp.get("fingerprint"), fp_vs_stamped


def _load_stamp() -> dict | None:
    if not STAMP_FILE.is_file():
        return None
    try:
        data = json.loads(STAMP_FILE.read_text(encoding="utf-8"))
        if isinstance(data, dict) and data.get("version") == 1:
            return data
    except Exception:
        return None
    return None


def _save_stamp(tier: str, fingerprint: str, head: str) -> None:
    payload = {
        "version": 1,
        "tier": tier,
        "fingerprint": fingerprint,
        "head": head,
        "platform": sys.platform,
        "timestamp": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
    }
    STAMP_FILE.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Cross-platform Matum verification entry point.")
    parser.add_argument("--docs-only", action="store_true", help="T0: Run doc/index/budget gates only (rejects code edits).")
    parser.add_argument(
        "--gates-only",
        action="store_true",
        help="Run fast doc/version/index/budget/site gates only (allows code edits; for post-Handoff closeout).",
    )
    parser.add_argument("-c", "--category", default="", help="T1: Run build + a single test suite.")
    parser.add_argument("--fast", action="store_true", help="T2: Run doc gates + build + fast regression.")
    parser.add_argument("--bootstrap", action="store_true", help="T4: T3 + L2 12-module fixed point + L2 full suite.")
    parser.add_argument("--force", action="store_true", help="Ignore .verify_stamp.json and force full build/test re-run.")
    parser.add_argument("--no-tests", action="store_true", help="Run doc gates + build only.")
    parser.add_argument("--staged", action="store_true", help="Inspect staged files only.")
    parser.add_argument("--report", action="store_true", help="Generate results.json + report.html.")
    parser.add_argument("--doctor", action="store_true", help="Run tools/doctor.py first.")
    parser.add_argument("-j", "--jobs", type=int, default=0, help="Parallel test workers.")
    args = parser.parse_args(argv)

    env = ec.sanitized_env()

    if args.doctor:
        _step("环境体检 doctor")
        if _run([sys.executable, str(TOOLS_DIR / "doctor.py")], env) != 0:
            print("\nVERIFY FAILED：doctor", file=sys.stderr)
            return 1

    changed = _changed_files(args.staged, env)
    code_changed = [f for f in changed if CODE_PATTERN.search(f)]
    if changed:
        print(f"Changed files: {len(changed)} (code/config/script: {len(code_changed)})")
    else:
        print("Changed files: none (running full verification)")

    if args.docs_only and code_changed:
        print("[FAIL] --docs-only conflicts with code changes:", file=sys.stderr)
        for f in code_changed:
            print(f"       {f}", file=sys.stderr)
        return 1

    records: list[tuple[str, str, float]] = []
    failed: list[str] = []

    if not _run_gate("check_docs", [sys.executable, str(TOOLS_DIR / "check_docs.py")], env, records):
        failed.append("check_docs")

    if not _run_gate("doc_version", [sys.executable, str(TOOLS_DIR / "doc_version.py"), "--check"], env, records):
        failed.append("doc_version")

    if not _run_gate("version", [sys.executable, str(TOOLS_DIR / "version.py"), "--check"], env, records):
        failed.append("version")

    check_copy = TOOLS_DIR / "check_copyright.py"
    if check_copy.is_file():
        if not _run_gate("check_copyright", [sys.executable, str(check_copy)], env, records):
            failed.append("check_copyright")

    check_drift = TOOLS_DIR / "check_drift.py"
    if check_drift.is_file():
        if not _run_gate("check_drift", [sys.executable, str(check_drift)], env, records):
            failed.append("check_drift")

    gen_ai = TOOLS_DIR / "gen_ai_index.py"
    if gen_ai.is_file():
        if not _run_gate("gen_ai_index", [sys.executable, str(gen_ai), "--check"], env, records):
            failed.append("gen_ai_index")

    ctx_budget = TOOLS_DIR / "check_context_budget.py"
    if ctx_budget.is_file():
        if not _run_gate("check_context_budget", [sys.executable, str(ctx_budget)], env, records):
            failed.append("check_context_budget")

    if not _run_gate(
        "docs_site_selftest",
        [sys.executable, str(TOOLS_DIR / "gen_docs_site.py"), "--selftest"],
        env,
        records,
    ):
        failed.append("docs_site_selftest")

    if (REPO_ROOT / "docs" / "site").is_dir():
        if not _run_gate("docs_site", [sys.executable, str(TOOLS_DIR / "gen_docs_site.py"), "--check"], env, records):
            failed.append("docs_site")

    c_changed = [
        f
        for f in changed
        if f.replace("\\", "/").startswith("src/")
        and f.endswith((".c", ".h"))
        and (REPO_ROOT / f).is_file()
    ]
    if c_changed:
        fmt_cmd = [sys.executable, str(TOOLS_DIR / "format.py"), "--check", *c_changed]
        if not _run_gate("clang_format", fmt_cmd, env, records):
            failed.append("clang_format")

    if args.docs_only or args.gates_only:
        mode_tag = "docs-only" if args.docs_only else "gates-only"
        _print_summary(records)
        if not failed:
            print(f"[SKIP] build & test ({mode_tag})")
            print(f"VERIFY OK ({mode_tag})")
            return 0
        print(f"VERIFY FAILED: {', '.join(failed)}", file=sys.stderr)
        return 1

    if failed:
        _print_summary(records)
        print(f"VERIFY FAILED: {', '.join(failed)}", file=sys.stderr)
        return 1

    use_stamp = not (args.category or args.fast or args.no_tests or args.report or args.staged)
    requested_tier = "t4_bootstrap" if args.bootstrap else "t3"
    fp = ""
    head = ""
    if use_stamp:
        fp, head = _compute_code_fingerprint(env)
        if not args.force:
            stamp = _load_stamp()
            if stamp is not None:
                ok_stamp, matched_fp = _stamp_is_valid(stamp, requested_tier, env)
                if ok_stamp:
                    _print_summary(records)
                    print(
                        f"[SKIP] build & test: unchanged since last {stamp['tier']} pass "
                        f"({stamp.get('timestamp', 'unknown')}, sha256={matched_fp[:12]}; "
                        "pass --force to re-run)."
                    )
                    print("VERIFY OK")
                    return 0

    build_cfg = "release" if args.bootstrap else "debug"
    _step("build (stage0)")
    build_cmd = [sys.executable, str(TOOLS_DIR / "build.py"), "-c", build_cfg]
    t0 = time.perf_counter()
    if _run(build_cmd, env) != 0:
        dt = time.perf_counter() - t0
        records.append(("build (stage0)", "FAIL", dt))
        _print_summary(records)
        print("VERIFY FAILED: build (run `python tools/doctor.py` to diagnose)", file=sys.stderr)
        return 1
    records.append(("build (stage0)", "PASS", time.perf_counter() - t0))

    built_compiler = REPO_ROOT / "build" / build_cfg / ("matumc-stage0.exe" if sys.platform == "win32" else "matumc-stage0")
    test_env = env
    self_hosted_exe: Path | None = None

    if args.bootstrap:
        _step("bootstrap (stage1→2→3)")
        boot_cmd = [
            sys.executable,
            str(TOOLS_DIR / "bootstrap.py"),
            "--toolchain",
            "tatum",
            "--no-build",
        ]
        t0 = time.perf_counter()
        if _run(boot_cmd, env) != 0:
            records.append(("bootstrap (stage1→2→3)", "FAIL", time.perf_counter() - t0))
            _print_summary(records)
            print("VERIFY FAILED: bootstrap (fixed-point mismatch)", file=sys.stderr)
            return 1
        records.append(("bootstrap (stage1→2→3)", "PASS", time.perf_counter() - t0))

        # TC-0281: reuse the freshly built stage1/2/3 inside compiler_pkg suites
        # to eliminate redundant multi-module compiles while keeping every assertion.
        if sys.platform == "win32":
            s1 = REPO_ROOT / "bootstrap" / "matumc-stage1.exe"
            s2 = REPO_ROOT / "bootstrap" / "matumc-stage2.exe"
            s3 = REPO_ROOT / "bootstrap" / "matumc-stage3.exe"
            final_bin = REPO_ROOT / "bootstrap" / "matumc.exe"
        else:
            s1 = REPO_ROOT / "bootstrap" / "matumc-stage1"
            s2 = REPO_ROOT / "bootstrap" / "s2" / "matumc-stage2"
            s3 = REPO_ROOT / "bootstrap" / "s3" / "matumc-stage3"
            final_bin = REPO_ROOT / "bootstrap" / "matumc"
        self_hosted_exe = final_bin
        test_env = env.copy()
        test_env["MATUM_L2_STAGE1"] = str(s1)
        test_env["MATUM_L2_STAGE2"] = str(s2)
        test_env["MATUM_L2_STAGE3"] = str(s3)

    if not args.no_tests:
        if args.category:
            label = f"test ({args.category})"
        elif args.fast:
            label = "test (fast)"
        else:
            label = "test (stage0)"
        _step(label)
        test_cmd = [sys.executable, str(TOOLS_DIR / "test.py")]
        if built_compiler.is_file():
            test_cmd.extend(["--compiler", str(built_compiler)])
        if args.category:
            test_cmd.extend(["-c", args.category])
        elif args.fast:
            test_cmd.append("--fast")
        elif args.bootstrap:
            test_cmd.append("--include-bootstrap")
        if args.report:
            test_cmd.append("--report")
        if args.jobs > 0:
            test_cmd.extend(["-j", str(args.jobs)])
        t0 = time.perf_counter()
        if _run(test_cmd, test_env) != 0:
            records.append((label, "FAIL", time.perf_counter() - t0))
            _print_summary(records)
            print("VERIFY FAILED: test (run `python tools/doctor.py` for environment diagnostics)", file=sys.stderr)
            return 1
        records.append((label, "PASS", time.perf_counter() - t0))

    if args.bootstrap and self_hosted_exe is not None:
        _step("test (self-hosted)")
        self_jobs = args.jobs
        self_test_cmd = [
            sys.executable,
            str(TOOLS_DIR / "test.py"),
            "--compiler",
            str(self_hosted_exe),
            "--include-bootstrap",
            "-j",
            str(self_jobs),
        ]
        t0 = time.perf_counter()
        if _run(self_test_cmd, test_env) != 0:
            records.append(("test (self-hosted)", "FAIL", time.perf_counter() - t0))
            _print_summary(records)
            print("VERIFY FAILED: test (self-hosted)", file=sys.stderr)
            return 1
        records.append(("test (self-hosted)", "PASS", time.perf_counter() - t0))

    _print_summary(records)

    if use_stamp and fp:
        _save_stamp(requested_tier, fp, head)

    print("VERIFY OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
