#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""会话启动上下文的体积门禁（对齐 tatum / atalanta 统一治理基线）。

只依赖 Python 3 标准库。控制入口文档与新增会话交接/任务卡的体积，
防止「单份写成长文」拉高后续每轮 AI 的检索与启动成本。

用法：
    python tools/check_context_budget.py            # 检查仓库
    python tools/check_context_budget.py --boot     # 估算启动必读 token 总量
    python tools/check_context_budget.py --selftest # 自检（临时目录）
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path

import env_config  # noqa: F401

ROOT = Path(__file__).resolve().parent.parent
KB = 1024

# (glob, 单份上限字节, 说明, 生效日期)；生效日期为 None 表示全量检查。
# 生效日期 2026-12-27 用于「新记录必须达标、既有历史记录不动」。
RULES: tuple[tuple[str, int, str, str | None], ...] = (
    ("AGENTS.md", 24 * KB, "AI 协作契约（每次会话注入）", None),
    (".ai/STATUS.md", 6 * KB, "自动状态看板（会话启动必读，由 gen_ai_index.py 生成）", None),
    ("docs/index.md", 24 * KB, "文档总索引（按需查）", None),
    ("docs/development-status.md", 24 * KB, "里程碑状态快照（按需查，大阶段切换时更新）", None),
    (".ai/sessions/SESSION-*.md", 8 * KB, "单份会话交接", "2026-12-27"),
    ("tracking/task-cards/TC-*.md", 24 * KB, "单张任务卡", "2026-12-27"),
)

SESSION_DATE_RE = re.compile(r"SESSION-(\d{4})(\d{2})(\d{2})-")
CARD_DATE_RE = re.compile(r"^created:\s*(\d{4})-(\d{2})-(\d{2})\s*$", re.MULTILINE)


def file_date(path: Path, glob: str) -> str | None:
    if glob.endswith("SESSION-*.md"):
        match = SESSION_DATE_RE.search(path.name)
        if match:
            return f"{match.group(1)}-{match.group(2)}-{match.group(3)}"
        return None
    if glob.endswith("TC-*.md"):
        head = path.read_text(encoding="utf-8", errors="replace")[:600]
        match = CARD_DATE_RE.search(head)
        if match:
            return f"{match.group(1)}-{match.group(2)}-{match.group(3)}"
    return None


def measure(glob: str, root: Path) -> list[Path]:
    if "/" in glob:
        head, tail = glob.rsplit("/", 1)
        base = root / head
        if not base.is_dir():
            return []
        return sorted(p for p in base.rglob(tail) if p.is_file())
    base = root / glob
    return [base] if base.is_file() else []


def check_root(root: Path, rules=RULES) -> tuple[list[str], list[str]]:
    errors: list[str] = []
    notes: list[str] = []
    for glob, cap, label, since in rules:
        files = measure(glob, root)
        if not files:
            continue
        sizes = sorted(((p.stat().st_size, p) for p in files), reverse=True)
        notes.append(f"{label}: {len(files)} 份，最大 {sizes[0][0] / KB:.1f} KB / 上限 {cap / KB:.0f} KB")
        for size, path in sizes:
            if size <= cap:
                continue
            if since is not None:
                d = file_date(path, glob)
                if d is not None and d < since:
                    continue
            rel = path.relative_to(root).as_posix()
            errors.append(f"{rel}: {size / KB:.1f} KB 超过上限 {cap / KB:.0f} KB（{label}）")
    return errors, notes


def selftest() -> int:
    failures: list[str] = []
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / "docs" / "plan").mkdir(parents=True)
        (root / ".ai" / "sessions").mkdir(parents=True)
        (root / "AGENTS.md").write_text("ok", encoding="utf-8")
        errors, notes = check_root(root, (("AGENTS.md", 100, "样例", None),))
        if errors or not notes:
            failures.append("小文件应通过并给出统计")
        (root / "AGENTS.md").write_text("x" * 200, encoding="utf-8")
        errors, _ = check_root(root, (("AGENTS.md", 100, "样例", None),))
        if not errors:
            failures.append("超限文件应报错")
        old_s = root / ".ai" / "sessions" / "SESSION-20261226-01.md"
        old_s.write_text("y" * 200, encoding="utf-8")
        errors, _ = check_root(root, ((".ai/sessions/SESSION-*.md", 100, "交接", "2026-12-27"),))
        if errors:
            failures.append("生效日之前的旧交接应放行")
        new_s = root / ".ai" / "sessions" / "SESSION-20261227-01.md"
        new_s.write_text("z" * 200, encoding="utf-8")
        errors, _ = check_root(root, ((".ai/sessions/SESSION-*.md", 100, "交接", "2026-12-27"),))
        if not errors:
            failures.append("生效日之后的新交接应报错")
    for item in failures:
        print(f"selftest: {item}")
    if not failures:
        print("selftest: ok")
    return 0 if not failures else 1


def boot_files(root: Path) -> list[tuple[str, Path]]:
    items: list[tuple[str, Path]] = []
    agents = root / "AGENTS.md"
    if agents.is_file():
        items.append(("AGENTS.md（每次注入）", agents))
    ai_status = root / ".ai" / "STATUS.md"
    if ai_status.is_file():
        items.append((".ai/STATUS.md（自动状态看板）", ai_status))
    else:
        status = root / "docs" / "plan" / "status.md"
        if status.is_file():
            items.append(("docs/development-status.md（当前状态快照）", status))
    sessions = root / ".ai" / "sessions"
    if sessions.is_dir():
        names = sorted((p for p in sessions.glob("SESSION-*.md")), key=lambda p: p.name, reverse=True)
        if names:
            items.append((f"{names[0].name}（最新交接）", names[0]))
    return items


def estimate_tokens(path: Path) -> int:
    text = path.read_text(encoding="utf-8", errors="replace")
    cjk = sum(1 for ch in text if "\u4e00" <= ch <= "\u9fff")
    return int(cjk * 0.65 + (len(text) - cjk) / 3.8)


def check_boot(root: Path, max_tokens: int) -> tuple[list[str], list[str]]:
    errors: list[str] = []
    notes: list[str] = []
    total = 0
    for label, path in boot_files(root):
        tokens = estimate_tokens(path)
        total += tokens
        notes.append(f"{label}: {path.stat().st_size / KB:.1f} KB ≈ {tokens:,} tokens")
    notes.append(f"启动合计 ≈ {total:,} tokens / 上限 {max_tokens:,}")
    if total > max_tokens:
        errors.append(f"启动必读合计 ≈ {total:,} tokens，超过上限 {max_tokens:,}")
    return errors, notes


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="检查会话启动上下文的体积上限")
    parser.add_argument("--selftest", action="store_true", help="在临时目录跑自检")
    parser.add_argument("--boot", action="store_true", help="估算启动必读的 token 总量")
    parser.add_argument("--max-tokens", type=int, default=20000, help="--boot 的告警阈值（默认 20000）")
    args = parser.parse_args(argv)

    if args.selftest:
        return selftest()

    if args.boot:
        errors, notes = check_boot(ROOT, args.max_tokens)
        for note in notes:
            print(f"· {note}")
        if errors:
            for err in errors:
                print(f"FAIL {err}", file=sys.stderr)
            return 1
        print("context-boot: ok")
        return 0

    errors, notes = check_root(ROOT)
    for note in notes:
        print(f"· {note}")
    if errors:
        for err in errors:
            print(f"FAIL {err}", file=sys.stderr)
        return 1
    print("context-budget: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
