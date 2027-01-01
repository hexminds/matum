#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Matum 文档版本提交锁（ADR-0010 / 宪章 I-08）。

规则：
  * 受控文档（docs/**/*.md 与 AGENTS.md）正文改动必须伴随 version +0.1
  * 一次提交只能升一级（HEAD 与工作区相差 >0.1 视为连升两级）
  * 只改版本不改正文视为错误
  * 历史文件首次纳入版本锁时必须为 0.1
  * 新增受控文档初始版本必须为 0.1

用法：
  python tools/doc_version.py --check
  python tools/doc_version.py --bump docs/requirements.md [更多文件...]
"""

from __future__ import annotations

import argparse
import datetime as dt
import re
import subprocess
import sys
from pathlib import Path

import env_config  # noqa: F401

REPO_ROOT = Path(__file__).resolve().parent.parent
VERSION_RE = re.compile(r"^(\d+)\.(\d+)$")


def git(*args: str) -> tuple[int, str]:
    proc = subprocess.run(
        ["git", *args], cwd=REPO_ROOT, capture_output=True, text=True, encoding="utf-8"
    )
    return proc.returncode, proc.stdout


def has_head() -> bool:
    code, _ = git("rev-parse", "--verify", "HEAD")
    return code == 0


_rename_map: dict[str, str] | None = None


def _renames() -> dict[str, str]:
    """返回 {新路径: 旧路径}，基于 HEAD 与工作区的 rename 检测。

    目录更名（如 documents/ → docs/）后，受控文档在 HEAD 中仍位于旧路径，
    直接 `git show HEAD:<新路径>` 会失败并误判为"新增文件"。这里用 git 的
    rename 检测反查旧路径，保证版本锁在更名提交周期内仍能比对 HEAD 原文。
    """
    global _rename_map
    if _rename_map is None:
        _rename_map = {}
        # Mass link updates during a rename can drop byte similarity below git's
        # default 50% (e.g., 07-traceability.md -> traceability.md at 21%).
        code, out = git("-c", "core.quotepath=false", "diff", "--name-status", "-M20", "HEAD", "--")
        if code == 0:
            for line in out.splitlines():
                parts = line.split("\t")
                if len(parts) == 3 and parts[0].startswith("R"):
                    _rename_map[parts[2]] = parts[1]
    return _rename_map


def head_text(rel_path: str) -> str | None:
    code, out = git("show", f"HEAD:{rel_path}")
    if code == 0:
        return out
    old = _renames().get(rel_path)
    if old is not None:
        code2, out2 = git("show", f"HEAD:{old}")
        if code2 == 0:
            return out2
    return None


def read_frontmatter(text: str):
    if not text.startswith("---"):
        return None, text
    lines = text.split("\n")
    if lines[0].strip() != "---":
        return None, text
    for i in range(1, len(lines)):
        if lines[i].strip() == "---":
            meta = {}
            for raw in lines[1:i]:
                if ":" in raw:
                    k, _, v = raw.partition(":")
                    meta[k.strip()] = v.strip()
            return meta, "\n".join(lines[i + 1 :])
    return None, text


def normalize(text: str) -> str:
    return "\n".join(line.rstrip() for line in text.replace("\r\n", "\n").split("\n")).strip()


def parse_version(value: str | None):
    if not value:
        return None
    m = VERSION_RE.match(value.strip())
    if not m:
        return None
    return (int(m.group(1)), int(m.group(2)))


def is_zh_mirror(path: Path) -> bool:
    try:
        rel_parts = path.resolve().relative_to((REPO_ROOT / "docs").resolve()).parts
        return bool(rel_parts) and rel_parts[0] == "zh-Hans"
    except ValueError:
        return False


def controlled_files() -> list[Path]:
    files = []
    for path in sorted((REPO_ROOT / "docs").rglob("*.md")):
        if "site" in path.parts or is_zh_mirror(path):
            continue
        files.append(path)
    agents = REPO_ROOT / "AGENTS.md"
    if agents.exists():
        files.append(agents)
    return files


def bump_one(path: Path) -> str:
    rel = path.relative_to(REPO_ROOT).as_posix()
    if is_zh_mirror(path):
        raise SystemExit(
            f"{rel}: docs/zh-Hans/ 中文镜像豁免版本锁，无需 bump；"
            "请直接复制对应英文事实源的 version 与 last_reviewed"
        )
    work = path.read_text(encoding="utf-8-sig")
    meta, body = read_frontmatter(work)
    if meta is None:
        raise SystemExit(f"{rel}: 缺少 frontmatter，无法升版")

    head = head_text(rel)
    if head is None:
        raise SystemExit(f"{rel}: 文件不在 HEAD 中，新文档直接写 version: 0.1，无需 bump")

    head_meta, _ = read_frontmatter(head)
    if head_meta is None or "version" not in head_meta:
        raise SystemExit(f"{rel}: HEAD 版本无 version 字段（历史文件），请手工设为 0.1")

    current = parse_version(meta.get("version"))
    head_version = parse_version(head_meta.get("version"))
    if current is None or head_version is None:
        raise SystemExit(f"{rel}: version 格式非法（{meta.get('version')}）")
    if current != head_version:
        raise SystemExit(
            f"{rel}: 存在未提交的版本升级（HEAD {head_meta['version']} → 工作区 {meta['version']}），"
            "必须先 git commit 再开启新一轮升级"
        )

    new_version = f"{head_version[0]}.{head_version[1] + 1}"
    today = dt.date.today().isoformat()
    text = work
    text = re.sub(r"(?m)^version:\s*.*$", f"version: {new_version}", text, count=1)
    if re.search(r"(?m)^last_reviewed:", text):
        text = re.sub(r"(?m)^last_reviewed:\s*.*$", f"last_reviewed: {today}", text, count=1)
    path.write_text(text, encoding="utf-8", newline="\n")
    return f"{rel}: {meta['version']} → {new_version}"


def check() -> int:
    if not has_head():
        print("ERROR 仓库尚无提交，版本锁无法比对 HEAD；请先建立基线提交")
        return 1

    errors: list[str] = []
    checked = 0
    for path in controlled_files():
        rel = path.relative_to(REPO_ROOT).as_posix()
        work = path.read_text(encoding="utf-8-sig")
        meta, body = read_frontmatter(work)
        if meta is None:
            errors.append(f"{rel}: 缺少 frontmatter")
            continue
        work_version = parse_version(meta.get("version"))
        if work_version is None:
            errors.append(f"{rel}: version 缺失或格式非法")
            continue

        head = head_text(rel)
        if head is None:
            # 新增文件：必须从 0.1 起
            if work_version != (0, 1):
                errors.append(
                    f"{rel}: 新增受控文档的初始版本必须为 0.1（当前 {meta.get('version')}）"
                )
            continue

        head_meta, head_body = read_frontmatter(head)
        if head_meta is None or "version" not in head_meta:
            # 历史文件首次纳入版本锁
            if work_version != (0, 1):
                errors.append(
                    f"{rel}: 历史文件首次纳入版本锁时必须为 0.1（当前 {meta.get('version')}）"
                )
            continue

        checked += 1
        head_version = parse_version(head_meta.get("version"))
        if head_version is None:
            errors.append(f"{rel}: HEAD 中的 version 格式非法")
            continue

        body_changed = normalize(body) != normalize(head_body)
        version_changed = work_version != head_version

        if body_changed and not version_changed:
            errors.append(
                f"{rel}: 文档内容已变更但未升级版本（HEAD {head_meta['version']}），"
                f"请运行 python tools/doc_version.py --bump {rel}"
            )
        elif version_changed and not body_changed:
            errors.append(
                f"{rel}: 内容未变却改动了版本（{head_meta['version']} → {meta['version']}）"
            )
        elif version_changed:
            dh, dm = work_version[0] - head_version[0], work_version[1] - head_version[1]
            if dh != 0 or dm != 1:
                errors.append(
                    f"{rel}: 连续升级版本而未提交（HEAD {head_meta['version']} → {meta['version']}），"
                    "一次提交只能 +0.1"
                )

    for e in errors:
        print(f"ERROR {e}")
    print()
    print(f"doc_version: {len(errors)} error ({checked} locked docs checked)")
    return 1 if errors else 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Matum 文档版本提交锁")
    parser.add_argument("--check", action="store_true", help="校验版本锁状态")
    parser.add_argument("--bump", nargs="+", metavar="FILE", help="把指定受控文档版本 +0.1")
    args = parser.parse_args()

    if args.bump:
        for name in args.bump:
            path = (REPO_ROOT / name).resolve()
            if not path.exists():
                print(f"ERROR {name}: 文件不存在")
                return 1
            print(bump_one(path))
        return 0

    return check()


if __name__ == "__main__":
    sys.exit(main())
