#!/usr/bin/env python3
"""Cross-platform unified verification entry point for Matum (`python tools/verify.py`).

Runs the same 4-gate pipeline on Windows, Linux, and macOS using only the Python 3
standard library (no PowerShell 5.1/7 dialect differences):
    1. check_docs.py
    2. doc_version.py --check
    3. gen_docs_site.py --check (if docs/site exists)
    4. build + parallel test suite (tools/test.py)

Examples:
    python tools/verify.py                 # full gate (docs + build + parallel tests)
    python tools/verify.py --fast          # docs + build + fast regression
    python tools/verify.py --docs-only     # docs gates only (aborts if code changed)
    python tools/verify.py --no-tests      # docs + build only
    python tools/verify.py --doctor        # run tools/doctor.py before verifying
"""

from __future__ import annotations

import argparse
from pathlib import Path
import re
import subprocess
import sys

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import env_config as ec  # noqa: E402

REPO_ROOT = ec.REPO_ROOT
CODE_PATTERN = re.compile(r"\.(c|h|mtm|ps1|py|js|mjs|json|yml|yaml|cmake)$|^CMakeLists\.txt$")


def _step(title: str) -> None:
    print(f"\n=== {title} ===", flush=True)


def _run(cmd: list[str], env: dict[str, str]) -> int:
    proc = subprocess.run(cmd, cwd=str(REPO_ROOT), env=env, check=False)
    return proc.returncode


def _changed_files(staged: bool, env: dict[str, str]) -> list[str]:
    cmds = (
        [["git", "diff", "--cached", "--name-only"]]
        if staged
        else [
            ["git", "diff", "--name-only", "HEAD"],
            ["git", "ls-files", "--others", "--exclude-standard"],
        ]
    )
    out: set[str] = set()
    for cmd in cmds:
        p = subprocess.run(
            cmd,
            cwd=str(REPO_ROOT),
            env=env,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            check=False,
        )
        for line in (p.stdout or "").splitlines():
            s = line.strip()
            if s:
                out.add(s)
    return sorted(out)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Cross-platform Matum verification entry point.")
    parser.add_argument("--docs-only", action="store_true", help="Run doc gates only.")
    parser.add_argument("--no-tests", action="store_true", help="Run doc gates + build only.")
    parser.add_argument("--staged", action="store_true", help="Inspect staged files only.")
    parser.add_argument("--fast", action="store_true", help="Use fast regression profile.")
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

    if (REPO_ROOT / "docs" / "site").is_dir():
        _step("文档站点一致性")
        if _run([sys.executable, str(TOOLS_DIR / "gen_docs_site.py"), "--check"], env) != 0:
            failed.append("docs_site")

    if args.docs_only:
        if not failed:
            print("\n[SKIP] 纯文档改动：已跳过构建与测试（--docs-only）。")
            print("VERIFY OK（docs-only）")
            return 0
        print(f"\nVERIFY FAILED：{', '.join(failed)}", file=sys.stderr)
        return 1

    if failed:
        print(f"\n文档门禁已失败，停止后续构建与测试：{', '.join(failed)}", file=sys.stderr)
        return 1

    _step("构建 matumc")
    if _run([sys.executable, str(TOOLS_DIR / "build.py")], env) != 0:
        print("\nVERIFY FAILED：build（可运行 `python tools/doctor.py` 诊断环境）", file=sys.stderr)
        return 1

    if not args.no_tests:
        label = "快速测试（--fast）" if args.fast else "全量并发测试"
        _step(label)
        test_cmd = [sys.executable, str(TOOLS_DIR / "test.py")]
        if args.fast:
            test_cmd.append("--fast")
        if args.report:
            test_cmd.append("--report")
        if args.jobs > 0:
            test_cmd.extend(["-j", str(args.jobs)])
        if _run(test_cmd, env) != 0:
            print("\nVERIFY FAILED：test（如遇环境问题请先运行 `python tools/doctor.py`）", file=sys.stderr)
            return 1

    print("\nVERIFY OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
