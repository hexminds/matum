#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Unified commit message gate for the Hexminds native tri-repo stack (tatum/matum/atalanta).

Enforces:
    <type>(<scope>): <ANCHOR> <subject>

Where:
    - type   : feat | fix | perf | refactor | test | docs | build | ci | chore | style | revert
    - scope  : lowercase slug (e.g. ir, backend, cli, docs, tools, build, tests, kernel, boot)
    - ANCHOR : traceability anchor at the start of the subject, e.g.
               TC-0166, TC-431, ADR-0050, FR-35, NFR-04, INV-08, BUG-067, ENV-REPRO, TRI-REPO, RELEASE
    - subject: non-empty concise description after the anchor

Auto-generated Merge / Revert / fixup! / squash! commits are allowed.

Usage:
    python tools/check_commit_msg.py <commit-msg-file>
    python tools/check_commit_msg.py --selftest
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

import env_config  # noqa: F401

TYPES = (
    "feat",
    "fix",
    "perf",
    "refactor",
    "test",
    "docs",
    "build",
    "ci",
    "chore",
    "style",
    "revert",
)

HEADER_RE = re.compile(
    r"^(?P<type>"
    + "|".join(TYPES)
    + r")\([a-z0-9][a-z0-9_-]*\):\s+"
    r"(?P<anchor>[A-Z][A-Z0-9_-]{1,24})\s+"
    r"(?P<subject>.+)$"
)

BUG_HEADING_RE = re.compile(r"^###\s+(BUG-\d{3,})\b", re.MULTILINE)
BUG_REF_RE = re.compile(r"\bBUG-\d{3,}\b")

BYPASS_PREFIXES = ("Merge ", "Revert ", "fixup! ", "squash! ")


def load_known_bugs(bug_log_path: Path) -> set[str]:
    try:
        content = bug_log_path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return set()
    return set(BUG_HEADING_RE.findall(content))


def strip_comments(text: str) -> str:
    return "\n".join(line for line in text.splitlines() if not line.lstrip().startswith("#"))


def validate_subject(first_line: str) -> tuple[bool, str]:
    line = first_line.strip()
    if not line:
        return False, "commit subject line is empty"
    if line.startswith(BYPASS_PREFIXES):
        return True, "auto-generated commit bypassed"
    m = HEADER_RE.match(line)
    if not m:
        return (
            False,
            "commit subject must match `<type>(<scope>): <ANCHOR> <subject>` "
            "(e.g. `feat(cli): TC-0166 add --version flag`)",
        )
    if len(m.group("subject").strip()) < 3:
        return False, "commit subject description after anchor is too short"
    return True, "ok"


def validate_message(text: str, known_bugs: set[str] | None = None) -> tuple[bool, str]:
    first = first_non_comment_line(text)
    ok, reason = validate_subject(first)
    if not ok:
        return False, reason
    if first.startswith(BYPASS_PREFIXES):
        return True, reason
    m = HEADER_RE.match(first)
    if m and m.group("type") == "fix":
        body = strip_comments(text)
        refs = sorted(set(BUG_REF_RE.findall(body)))
        if not refs:
            return (
                False,
                "fix(...) commit must reference a registered BUG-xxx in tracking/bug-log.md",
            )
        if known_bugs is not None:
            missing = [b for b in refs if b not in known_bugs]
            if missing:
                return (
                    False,
                    f"referenced {', '.join(missing)} not found in tracking/bug-log.md",
                )
    return True, "ok"


def first_non_comment_line(text: str) -> str:
    for raw in text.splitlines():
        s = raw.strip()
        if not s or s.startswith("#"):
            continue
        return s
    return ""


def selftest() -> int:
    good = [
        "feat(cli): TC-0166 add --version output",
        "docs(docs): TC-431 add CHANGELOG and commit-msg hook",
        "chore(build): TC-051 align root governance files",
        "fix(backend): BUG-067 isolate L2 temp directories per process",
        "docs(plan): TRI-REPO update Wave E plan",
        "Merge branch 'master' into feature",
        'Revert "feat(cli): TC-0166 add --version output"',
    ]
    bad = [
        "",
        "update docs",
        "feat: missing scope and anchor",
        "feat(cli): missing anchor lowercase subject",
        "feat(cli): add feature [TC-0166]",
        "unknown(cli): TC-0166 invalid type",
        "feat(cli): TC-0166 a",
    ]
    failures: list[str] = []
    for msg in good:
        ok, reason = validate_subject(msg)
        if not ok:
            failures.append(f"expected PASS for {msg!r}, got FAIL: {reason}")
    for msg in bad:
        ok, _ = validate_subject(msg)
        if ok:
            failures.append(f"expected FAIL for {msg!r}, got PASS")
    msg_good = [
        "fix(backend): BUG-067 isolate L2 temp directories per process",
        "fix(ir): TC-0299 bind enum locals\n\n- fixes BUG-124\n",
        "feat(cli): TC-0166 add --version output",
    ]
    msg_bad = [
        "fix(ir): TC-0299 missing bug id",
        "fix(ir): BUG-999 unregistered bug id",
        "fix(ir): TC-0299 bad ref\n\n- fixes BUG-999\n",
    ]
    fake_bugs = {"BUG-067", "BUG-124"}
    for msg in msg_good:
        ok, reason = validate_message(msg, fake_bugs)
        if not ok:
            failures.append(f"expected PASS for {msg!r}, got FAIL: {reason}")
    for msg in msg_bad:
        ok, _ = validate_message(msg, fake_bugs)
        if ok:
            failures.append(f"expected FAIL for {msg!r}, got PASS")
    if failures:
        for f in failures:
            print(f"FAIL {f}", file=sys.stderr)
        return 1
    print(
        f"commit-msg selftest: OK ({len(good)} valid subjects, {len(bad)} invalid subjects, "
        f"{len(msg_good)} valid fix msgs, {len(msg_bad)} invalid fix msgs)"
    )
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Validate commit message format.")
    parser.add_argument("--selftest", action="store_true", help="Run built-in unit tests.")
    parser.add_argument("msg_file", nargs="?", help="Path to commit message file.")
    args = parser.parse_args(argv)

    if args.selftest:
        return selftest()
    if not args.msg_file:
        parser.error("msg_file is required unless --selftest is given")

    path = Path(args.msg_file)
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        print(f"commit-msg: failed to read {path}: {exc}", file=sys.stderr)
        return 1

    bug_log = Path(__file__).resolve().parent.parent / "tracking" / "bug-log.md"
    known_bugs = load_known_bugs(bug_log) if bug_log.is_file() else None
    first = first_non_comment_line(text)
    ok, reason = validate_message(text, known_bugs)
    if not ok:
        print(f"[commit-msg] FAIL: {reason}", file=sys.stderr)
        print(f"[commit-msg] got : {first!r}", file=sys.stderr)
        print(
            "[commit-msg] expected: <type>(<scope>): <ANCHOR> <subject>\n"
            "  types : feat | fix | perf | refactor | test | docs | build | ci | chore | style | revert\n"
            "  anchor: TC-xxxx / ADR-xxxx / BUG-xxx / FR-xx / ENV-REPRO / TRI-REPO",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
