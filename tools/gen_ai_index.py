#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""生成 .ai/sessions/INDEX.md、tracking/task-cards/INDEX.md 与 .ai/STATUS.md。

两份索引都是生成物：由本脚本按目录现状重写，**不要手工编辑**。
sessions 一行一条（日期 / 会话 / 主体 / 位置，按 `### <YYYY-MM>` 分月），
task-cards 按状态分组（只读卡片的 status 字段，不改任何卡）。

用法：
    python tools/gen_ai_index.py           # 重新生成两份索引
    python tools/gen_ai_index.py --check   # 只校验，不写文件（不一致则退出码 1）
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

import env_config  # noqa: F401

ROOT = Path(__file__).resolve().parent.parent
SESSIONS = ROOT / ".ai" / "sessions"
CARDS = ROOT / "tracking" / "task-cards"

SESSION_RE = re.compile(r"^SESSION-(\d{4})(\d{2})(\d{2})-\d+$")
CARD_RE = re.compile(r"^(TC-\d+)(?:-.*)?$")

CARD_STATUS_ORDER = ["Confirmed", "In Progress", "Done", "Completed", "Complete", "Draft", "Open", "Superseded"]


def read_frontmatter(path: Path) -> dict[str, str]:
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return {}
    if not text.startswith("---"):
        return {}
    end = text.find("\n---", 3)
    if end < 0:
        return {}
    fm: dict[str, str] = {}
    for raw in text[3:end].splitlines():
        if not raw.strip() or raw.startswith((" ", "\t", "#")):
            continue
        if ":" not in raw:
            continue
        key, value = raw.split(":", 1)
        fm[key.strip()] = value.strip().strip('"').strip("'")
    return fm


def first_heading(path: Path) -> str:
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""
    for line in text.splitlines():
        if line.startswith("# "):
            return line[2:].strip()
    return ""


GOAL_PREFIX = "本轮"
GOAL_HEADINGS_EN = {"Objective", "Goal", "Summary", "Outcome"}
GOAL_RANK = (("目标", 0), ("完成", 1), ("做了什么", 2), ("流程", 3))


def goal_section(path: Path) -> str:
    try:
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError:
        return ""
    candidates: list[tuple[int, int]] = []
    for i, line in enumerate(lines):
        if not line.startswith("## "):
            continue
        head = line[3:].strip()
        if not (head.startswith(GOAL_PREFIX) or head in GOAL_HEADINGS_EN):
            continue
        rank = len(GOAL_RANK)
        for needle, order in GOAL_RANK:
            if needle in head:
                rank = order
                break
        candidates.append((rank, i))
    for _, start in sorted(candidates):
        for follow in lines[start + 1 :]:
            text = follow.strip()
            if not text:
                continue
            if text.startswith("#"):
                break
            return text
    return ""


def cell(text: str) -> str:
    return text.replace("|", "\\|").strip()


TOPIC_LIMIT = 100


def topic_cell(text: str) -> str:
    text = text.strip()
    stripped = re.sub(r"^(?:[-*+]|\d+[.)])\s+", "", text)
    if stripped:
        text = stripped
    if len(text) > TOPIC_LIMIT:
        text = text[: TOPIC_LIMIT - 1].rstrip() + "…"
    return cell(text)


def collect_sessions() -> list[dict[str, str]]:
    rows: list[dict[str, str]] = []
    paths = sorted(SESSIONS.glob("SESSION-*.md"))
    archive_dir = SESSIONS / "archive"
    if archive_dir.is_dir():
        paths += sorted(archive_dir.rglob("SESSION-*.md"))
    for path in paths:
        m = SESSION_RE.match(path.stem)
        if not m:
            continue
        fm = read_frontmatter(path)
        date = fm.get("date") or f"{m.group(1)}-{m.group(2)}-{m.group(3)}"
        topic = fm.get("topic") or fm.get("title") or first_heading(path)
        topic = topic.strip()
        if topic.startswith(path.stem):
            topic = topic[len(path.stem) :].strip(" :-—")
        if not topic:
            topic = goal_section(path)
        rows.append(
            {
                "date": date,
                "month": date[:7],
                "session": path.stem,
                "topic": topic,
                "location": path.relative_to(SESSIONS).as_posix(),
            }
        )
    rows.sort(key=lambda r: (r["date"], r["session"]), reverse=True)
    return rows


def render_sessions(rows: list[dict[str, str]]) -> str:
    months: dict[str, list[dict[str, str]]] = {}
    for row in rows:
        months.setdefault(row["month"], []).append(row)
    current = sum(1 for _ in SESSIONS.glob("SESSION-*.md"))
    archive_dir = SESSIONS / "archive"
    archived = sum(1 for _ in archive_dir.rglob("SESSION-*.md")) if archive_dir.is_dir() else 0
    out = [
        "# Sessions Index",
        "",
        "> 生成物：`python tools/gen_ai_index.py`。**不要手工编辑**——新交接记录写完后重跑生成器。",
        "> 定位：`grep -n '^### ' .ai/sessions/INDEX.md` 直接跳到月份。",
        "> **不要整读**本文件：用 grep 找条，只打开命中的那一份。",
        f"> 收录 {len(rows)} 份：当前 {current} 份，归档 {archived} 份。",
        "",
    ]
    for month in sorted(months, reverse=True):
        out.append(f"### {month}（{len(months[month])} 份）")
        out.append("")
        out.append("| Date | Session | Topic | Location |")
        out.append("| --- | --- | --- | --- |")
        for row in months[month]:
            out.append(
                f"| {row['date']} | `{row['session']}` | {topic_cell(row['topic'])} | "
                f"[{row['location']}]({row['location']}) |"
            )
        out.append("")
    return "\n".join(out).rstrip("\n") + "\n"


def collect_cards() -> tuple[list[dict[str, str]], dict[str, int]]:
    rows: list[dict[str, str]] = []
    counts: dict[str, int] = {}
    for path in sorted(CARDS.glob("TC-*.md")):
        m = CARD_RE.match(path.stem)
        if not m:
            continue
        fm = read_frontmatter(path)
        status = fm.get("status") or "Unknown"
        counts[status] = counts.get(status, 0) + 1
        rows.append(
            {
                "card": m.group(1),
                "title": fm.get("title") or first_heading(path) or m.group(1),
                "level": fm.get("level") or "-",
                "created": fm.get("created") or "-",
                "status": status,
                "location": path.name,
            }
        )
    rows.sort(key=lambda r: r["card"])
    return rows, counts


def render_cards(rows: list[dict[str, str]], counts: dict[str, int]) -> str:
    order = [s for s in CARD_STATUS_ORDER if s in counts]
    order += sorted(s for s in counts if s not in CARD_STATUS_ORDER)
    out = [
        "# Task Cards Index",
        "",
        "> 生成物：`python tools/gen_ai_index.py`。**不要手工编辑**——卡片状态改完后重跑生成器。",
        "> 本索引只读 `status` 字段，不改变任何卡的状态。",
        f"> 收录 {len(rows)} 张：" + "、".join(f"{s} {counts[s]}" for s in order) + "。",
        "",
        "## By Status",
        "",
    ]
    for status in order:
        group = [r for r in rows if r["status"] == status]
        out.append(f"### {status}（{len(group)}）")
        out.append("")
        out.append("| Card | Title | Level | Created | Location |")
        out.append("| --- | --- | --- | --- | --- |")
        for row in group:
            out.append(
                f"| {row['card']} | {cell(row['title'])} | {row['level']} | {row['created']} | "
                f"[{row['location']}]({row['location']}) |"
            )
        out.append("")
    return "\n".join(out).rstrip("\n") + "\n"


def write_or_check(path: Path, content: str, check: bool) -> bool:
    old = path.read_text(encoding="utf-8") if path.exists() else ""
    if old == content:
        print(f"OK {path.relative_to(ROOT).as_posix()}")
        return True
    if check:
        old_lines = old.splitlines()
        new_lines = content.splitlines()
        print(f"FAIL {path.relative_to(ROOT).as_posix()} is out of date", file=sys.stderr)
        print(f"  has {len(old_lines)} lines, expected {len(new_lines)} lines", file=sys.stderr)
        print("  Fix: python tools/gen_ai_index.py", file=sys.stderr)
        return False
    path.write_text(content, encoding="utf-8", newline="\n")
    print(f"UPDATED {path.relative_to(ROOT).as_posix()}")
    return True


def _card_num(card_id: str) -> int:
    m = re.search(r"(\d+)", card_id)
    return int(m.group(1)) if m else 0


def count_adrs() -> int:
    adr_dir = ROOT / "docs" / "adr"
    if not adr_dir.is_dir():
        return 0
    return sum(
        1
        for p in adr_dir.glob("[0-9]*.md")
        if p.is_file() and not p.name.startswith("0000-")
    )


def collect_open_bugs() -> list[str]:
    bug_log = ROOT / "tracking" / "bug-log.md"
    if not bug_log.is_file():
        return []
    text = bug_log.read_text(encoding="utf-8", errors="replace")
    parts = re.split(r"(?m)^(?=#{2,3}\s+BUG-\d+)", text)
    open_ids: list[str] = []
    for part in parts:
        m = re.match(r"^#{2,3}\s+(BUG-\d+)", part)
        if not m:
            continue
        if re.search(r"(?im)(?:status|状态)\s*[*：:]+\s*`?Open`?(?:\b|$|[（(])", part):
            open_ids.append(m.group(1))
    return open_ids


def render_status(
    sessions: list[dict[str, str]],
    cards: list[dict[str, str]],
    counts: dict[str, int],
) -> str:
    order = [s for s in CARD_STATUS_ORDER if s in counts]
    order += sorted(s for s in counts if s not in CARD_STATUS_ORDER)
    summary_counts = ", ".join(f"{s} {counts[s]}" for s in order)
    adr_count = count_adrs()
    open_bugs = collect_open_bugs()
    latest_session = sessions[0] if sessions else None
    active_states = {"Confirmed", "In Progress"}
    active_cards = sorted(
        [c for c in cards if c["status"] in active_states],
        key=lambda r: _card_num(r["card"]),
        reverse=True,
    )
    active_total = len(active_cards)
    active_cards = active_cards[:10]
    recent_cards = sorted(cards, key=lambda r: _card_num(r["card"]), reverse=True)[:5]
    recent_sessions = sessions[:5]

    out = [
        "# Workspace Status Board",
        "",
        "> Generated by `python tools/gen_ai_index.py`. Do not edit by hand.",
        "> Session-start quick view (<= 6 KB). Milestone-level snapshot lives in `docs/development-status.md` (updated at milestone boundaries only).",
        "",
        "## Overview",
        "",
        f"- **Task cards**: {len(cards)} ({summary_counts})",
        f"- **Sessions**: {len(sessions)}"
        + (
            f" (latest: [{latest_session['session']}](sessions/{latest_session['location']}))"
            if latest_session
            else ""
        ),
        f"- **ADRs**: {adr_count}",
        f"- **Open bugs**: {len(open_bugs)}"
        + (f" ({', '.join(open_bugs)})" if open_bugs else " (none)"),
        "",
        "## Active Task Cards",
        "",
    ]
    if active_cards:
        out.append("| Card | Status | Level | Title |")
        out.append("| --- | --- | --- | --- |")
        for row in active_cards:
            out.append(
                f"| [{row['card']}](../tracking/task-cards/{row['location']}) | {row['status']} | {row['level']} | {cell(row['title'])} |"
            )
    else:
        out.append("None.")
    out.extend(
        [
            "",
            "## Recent 5 Task Cards",
            "",
            "| Card | Status | Level | Created | Title |",
            "| --- | --- | --- | --- | --- |",
        ]
    )
    for row in recent_cards:
        out.append(
            f"| [{row['card']}](../tracking/task-cards/{row['location']}) | {row['status']} | {row['level']} | {row['created']} | {cell(row['title'])} |"
        )
    out.extend(
        [
            "",
            "## Recent 5 Sessions",
            "",
            "| Date | Session | Topic |",
            "| --- | --- | --- |",
        ]
    )
    for row in recent_sessions:
        out.append(
            f"| {row['date']} | [{row['session']}](sessions/{row['location']}) | {topic_cell(row['topic'])} |"
        )
    out.append("")
    return "\n".join(out)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="生成 .ai 下的索引与状态看板")
    ap.add_argument("--check", action="store_true", help="只校验，不写文件")
    args = ap.parse_args(argv)

    sessions = collect_sessions()
    cards, counts = collect_cards()
    if not sessions:
        print("gen_ai_index: 没找到 SESSION-*.md", file=sys.stderr)
        return 1
    if not cards:
        print("gen_ai_index: 没找到 TC-*.md", file=sys.stderr)
        return 1

    ok = write_or_check(SESSIONS / "INDEX.md", render_sessions(sessions), args.check)
    ok &= write_or_check(CARDS / "INDEX.md", render_cards(cards, counts), args.check)
    ok &= write_or_check(ROOT / ".ai" / "STATUS.md", render_status(sessions, cards, counts), args.check)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
