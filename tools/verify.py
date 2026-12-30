#!/usr/bin/env python3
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
    print(f"\n=== {title} ===", flush=True)


def _run(cmd: list[str], env: dict[str, str]) -> int:
    proc = subprocess.run(cmd, cwd=str(REPO_ROOT), env=env, check=False)
    return proc.returncode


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
        print(f"改动文件 {len(changed)} 个；其中代码/配置/脚本 {len(code_changed)} 个。")
    else:
        print("未检测到改动（按全量验证处理）。")

    if args.docs_only and code_changed:
        print("--docs-only 与代码改动冲突，拒绝跳过构建与测试：", file=sys.stderr)
        for f in code_changed:
            print(f"  {f}", file=sys.stderr)
        return 1

    failed: list[str] = []

    _step("文档一致性 check_docs")
    if _run([sys.executable, str(TOOLS_DIR / "check_docs.py")], env) != 0:
        failed.append("check_docs")

    _step("文档版本锁 doc_version")
    if _run([sys.executable, str(TOOLS_DIR / "doc_version.py"), "--check"], env) != 0:
        failed.append("doc_version")

    gen_ai = TOOLS_DIR / "gen_ai_index.py"
    if gen_ai.is_file():
        _step(".ai 索引一致性 gen_ai_index")
        if _run([sys.executable, str(gen_ai), "--check"], env) != 0:
            failed.append("gen_ai_index")

    ctx_budget = TOOLS_DIR / "check_context_budget.py"
    if ctx_budget.is_file():
        _step("上下文预算 check_context_budget")
        if _run([sys.executable, str(ctx_budget)], env) != 0:
            failed.append("check_context_budget")

    _step("文档站点渲染自检 gen_docs_site --selftest")
    if _run([sys.executable, str(TOOLS_DIR / "gen_docs_site.py"), "--selftest"], env) != 0:
        failed.append("docs_site_selftest")

    if (REPO_ROOT / "docs" / "site").is_dir():
        _step("文档站点一致性")
        if _run([sys.executable, str(TOOLS_DIR / "gen_docs_site.py"), "--check"], env) != 0:
            failed.append("docs_site")

    c_changed = [
        f
        for f in changed
        if f.replace("\\", "/").startswith("src/")
        and f.endswith((".c", ".h"))
        and (REPO_ROOT / f).is_file()
    ]
    if c_changed:
        _step("C 源码格式检查 clang-format")
        fmt_cmd = [sys.executable, str(TOOLS_DIR / "format.py"), "--check", *c_changed]
        if _run(fmt_cmd, env) != 0:
            failed.append("clang_format")

    if args.docs_only or args.gates_only:
        mode_tag = "docs-only" if args.docs_only else "gates-only"
        if not failed:
            if args.docs_only:
                print("\n[SKIP] 纯文档改动：已跳过构建与测试（--docs-only）。")
            else:
                print("\n[SKIP] 仅门禁复验：已跳过构建与测试（--gates-only）。")
            print(f"VERIFY OK（{mode_tag}）")
            return 0
        print(f"\nVERIFY FAILED：{', '.join(failed)}", file=sys.stderr)
        return 1

    if failed:
        print(f"\n文档门禁已失败，停止后续构建与测试：{', '.join(failed)}", file=sys.stderr)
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
                    print(
                        f"\n[SKIP] Code/test contents unchanged since last {stamp['tier']} pass "
                        f"({stamp.get('timestamp', 'unknown')}, sha256={matched_fp[:12]}); "
                        "reusing verification result (pass --force to re-run)."
                    )
                    print("VERIFY OK")
                    return 0

    timings: list[tuple[str, float]] = []

    _step("构建 matumc")
    build_cfg = "release" if args.bootstrap else "debug"
    build_cmd = [sys.executable, str(TOOLS_DIR / "build.py"), "-c", build_cfg]
    t0 = time.perf_counter()
    if _run(build_cmd, env) != 0:
        print("\nVERIFY FAILED：build（可运行 `python tools/doctor.py` 诊断环境）", file=sys.stderr)
        return 1
    timings.append((f"build matumc ({build_cfg})", time.perf_counter() - t0))

    built_compiler = REPO_ROOT / "build" / build_cfg / ("matumc.exe" if sys.platform == "win32" else "matumc")

    if not args.no_tests:
        if args.category:
            label = f"定向套件测试（--category {args.category}）"
        elif args.fast:
            label = "快速测试（--fast）"
        else:
            label = f"全量并发测试（{build_cfg}）"
        _step(label)
        test_cmd = [sys.executable, str(TOOLS_DIR / "test.py")]
        if built_compiler.is_file():
            test_cmd.extend(["--compiler", str(built_compiler)])
        if args.category:
            test_cmd.extend(["-c", args.category])
        elif args.fast:
            test_cmd.append("--fast")
        if args.report:
            test_cmd.append("--report")
        if args.jobs > 0:
            test_cmd.extend(["-j", str(args.jobs)])
        t0 = time.perf_counter()
        if _run(test_cmd, env) != 0:
            print("\nVERIFY FAILED：test（如遇环境问题请先运行 `python tools/doctor.py`）", file=sys.stderr)
            return 1
        timings.append((f"C11 test ({build_cfg})", time.perf_counter() - t0))

    if args.bootstrap:
        _step("L2 自举固定点（tools/bootstrap.py --mode l2）")
        boot_cmd = [
            sys.executable,
            str(TOOLS_DIR / "bootstrap.py"),
            "--mode",
            "l2",
            "--toolchain",
            "tatum",
            "--no-build",
        ]
        t0 = time.perf_counter()
        if _run(boot_cmd, env) != 0:
            print("\nVERIFY FAILED：bootstrap（L2 固定点未通过）", file=sys.stderr)
            return 1
        timings.append(("L2 bootstrap (s1+s2+s3)", time.perf_counter() - t0))

        l2_exe = REPO_ROOT / "bootstrap" / ("l2_stage3.exe" if sys.platform == "win32" else "l2_s3/l2_stage3")
        _step("L2 编译器全量复验（0 Failed 门禁）")
        # BUG-067 / TC-0169 已修复：L2 驱动层按进程隔离临时目录并覆盖 TMP/TEMP/TMPDIR，
        # 复验沿用 tools/test.py 默认并发（用户可通过 -j 显式指定）。
        l2_jobs = args.jobs
        l2_test_cmd = [sys.executable, str(TOOLS_DIR / "test.py"), "--compiler", str(l2_exe), "-j", str(l2_jobs)]
        t0 = time.perf_counter()
        if _run(l2_test_cmd, env) != 0:
            print("\nVERIFY FAILED：L2 编译器全量复验失败", file=sys.stderr)
            return 1
        timings.append(("L2 test", time.perf_counter() - t0))

    if timings:
        _step("耗时汇总")
        total = sum(dt for _, dt in timings)
        for name, dt in timings:
            print(f"  {name:<26} {dt:6.2f}s")
        print(f"  {'TOTAL':<26} {total:6.2f}s")

    if use_stamp and fp:
        _save_stamp(requested_tier, fp, head)

    print("\nVERIFY OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
