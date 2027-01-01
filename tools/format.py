#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Matum C11 源码格式化与静态检查统一入口（对齐 tatum/tools/format.py）。

格式化以仓库根 `.clang-format` 为唯一依据（style=file）。
受管范围：`src/**/*.c`、`src/**/*.h` 中已被 git 跟踪的文件（不触碰 `.mtm` 源码）。

用法：
    python tools/format.py                   # 就地格式化全部受管 C/H 文件
    python tools/format.py --check           # 只检查，不改文件（有差异退出码 1）
    python tools/format.py --check --staged  # 只检查已暂存的 C/H 文件（pre-commit 用）
    python tools/format.py --tidy            # 对受管文件跑 clang-tidy（需 compile_commands.json）
"""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
from pathlib import Path

import env_config  # noqa: F401

ROOT = Path(__file__).resolve().parent.parent
SOURCES = ("src",)
EXCLUDE: set[str] = set()


def find_clang_format() -> str | None:
    for name in ("clang-format", "clang-format.exe"):
        found = shutil.which(name)
        if found:
            return found
    return None


def find_clang_tidy() -> str | None:
    for name in ("clang-tidy", "clang-tidy.exe"):
        found = shutil.which(name)
        if found:
            return found
    return None


def tracked_files() -> list[str]:
    try:
        out = subprocess.run(
            ["git", "ls-files", "--", *SOURCES],
            cwd=ROOT,
            capture_output=True,
            text=True,
            check=True,
        ).stdout
    except (OSError, subprocess.CalledProcessError) as exc:
        print(f"format: 无法列出 git 跟踪文件：{exc}", file=sys.stderr)
        return []
    return [
        line.strip()
        for line in out.splitlines()
        if line.strip() and line.strip() not in EXCLUDE and line.strip().endswith((".c", ".h"))
    ]


def staged_files() -> list[str]:
    try:
        out = subprocess.run(
            ["git", "diff", "--cached", "--name-only", "--diff-filter=ACMR", "--", *SOURCES],
            cwd=ROOT,
            capture_output=True,
            text=True,
            check=True,
        ).stdout
    except (OSError, subprocess.CalledProcessError) as exc:
        print(f"format: 无法列出暂存文件：{exc}", file=sys.stderr)
        return []
    return [
        line.strip()
        for line in out.splitlines()
        if line.strip() and line.strip() not in EXCLUDE and line.strip().endswith((".c", ".h"))
    ]


def check(files: list[str], tool: str) -> int:
    bad = []
    for rel in files:
        res = subprocess.run(
            [tool, "--dry-run", "-Werror", f"--style=file:{ROOT / '.clang-format'}", rel],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        if res.returncode != 0:
            bad.append(rel)
    if not bad:
        print(f"OK clang-format ({len(files)} files)")
        return 0
    print(f"FAIL clang-format: {len(bad)} file(s) violate .clang-format", file=sys.stderr)
    for rel in bad:
        print(f"  {rel}", file=sys.stderr)
    print("", file=sys.stderr)
    print("Fix: python tools/format.py " + " ".join(bad), file=sys.stderr)
    return 1


def format_in_place(files: list[str], tool: str) -> int:
    changed = []
    for rel in files:
        path = ROOT / rel
        before = path.read_bytes()
        res = subprocess.run(
            [tool, "-i", f"--style=file:{ROOT / '.clang-format'}", rel],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        if res.returncode != 0:
            print(f"FAIL clang-format: {rel}", file=sys.stderr)
            if res.stderr:
                print(res.stderr.rstrip(), file=sys.stderr)
            return 1
        if path.read_bytes() != before:
            changed.append(rel)
    print(f"clang-format: scanned {len(files)} file(s), reformatted {len(changed)}")
    for rel in changed:
        print(f"  {rel}")
    return 0


def run_tidy(files: list[str], tool: str) -> int:
    compdb = ROOT / "build" / "debug" / "compile_commands.json"
    if not compdb.is_file():
        compdb = ROOT / "build" / "compile_commands.json"
    if not compdb.is_file():
        print(
            "format: 缺少 compile_commands.json；先配置一次 "
            "cmake --preset debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
            file=sys.stderr,
        )
        return 2
    bad = 0
    for rel in files:
        res = subprocess.run(
            [tool, "-p", str(compdb.parent), "--quiet", rel],
            cwd=ROOT,
            capture_output=True,
            text=True,
        )
        if res.returncode != 0:
            bad += 1
            print(f"FAIL clang-tidy：{rel}", file=sys.stderr)
            if res.stdout:
                print(res.stdout.rstrip(), file=sys.stderr)
    if bad:
        print(f"clang-tidy: {bad} file(s) with warnings", file=sys.stderr)
        return 1
    print(f"OK clang-tidy ({len(files)} files)")
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Matum C11 源码格式化与静态检查")
    ap.add_argument("--check", action="store_true", help="只检查，不改文件")
    ap.add_argument("--staged", action="store_true", help="只处理已暂存的 C/H 文件")
    ap.add_argument("--tidy", action="store_true", help="跑 clang-tidy 而不是 clang-format")
    ap.add_argument("files", nargs="*", help="可选：限定文件（相对仓库根）")
    args = ap.parse_args(argv)

    if args.files:
        files = [f for f in args.files if f not in EXCLUDE and f.endswith((".c", ".h"))]
    elif args.staged:
        files = staged_files()
    else:
        files = tracked_files()

    if not files:
        print("OK clang-format (no C/H files to check)")
        return 0

    tool = find_clang_tidy() if args.tidy else find_clang_format()
    if not tool:
        name = "clang-tidy" if args.tidy else "clang-format"
        print(f"format: 未找到 {name}；安装 LLVM 后重试", file=sys.stderr)
        return 2

    if args.tidy:
        return run_tidy(files, tool)
    if args.check:
        return check(files, tool)
    return format_in_place(files, tool)


if __name__ == "__main__":
    sys.exit(main())
