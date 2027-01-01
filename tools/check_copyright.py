#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Check repository LICENSE, NOTICE, and SPDX copyright headers (ADR-0078)."""

from __future__ import annotations

import argparse
from pathlib import Path
import subprocess
import sys

REPO_ROOT = Path(__file__).resolve().parent.parent

EXPECTED_HOLDER = "Hexminds Technology Co., Ltd."
EXPECTED_SPDX = "SPDX-License-Identifier: Apache-2.0"

SKIP_DIRS = (
    "tests/",
    ".ai/",
    ".git/",
    "build/",
    "bootstrap/",
    "docs/site/",
    "temp/",
    ".local/",
    ".trae/",
    ".trae-html-share-packages/",
    ".freebuff/",
    ".workbuddy/",
)

C_STYLE_EXTS = {".c", ".h", ".cpp", ".hpp"}
SLASH_STYLE_EXTS = {".mtm"}
HASH_STYLE_EXTS = {".py", ".sh"}


def _iter_tracked_files() -> list[str]:
    proc = subprocess.run(
        ["git", "ls-files"],
        cwd=str(REPO_ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    if proc.returncode == 0:
        return [ln.strip().replace("\\", "/") for ln in proc.stdout.splitlines() if ln.strip()]
    out: list[str] = []
    for p in REPO_ROOT.rglob("*"):
        if p.is_file():
            out.append(p.relative_to(REPO_ROOT).as_posix())
    return sorted(out)


def _needs_check(rel: str) -> str | None:
    if any(rel.startswith(prefix) for prefix in SKIP_DIRS):
        return None
    name = Path(rel).name
    if name == "CMakeLists.txt":
        return "hash"
    ext = Path(rel).suffix.lower()
    if ext in C_STYLE_EXTS:
        return "c"
    if ext in SLASH_STYLE_EXTS:
        return "slash"
    if ext in HASH_STYLE_EXTS:
        return "hash"
    return None


def _check_header(path: Path, style: str) -> list[str]:
    try:
        raw = path.read_text(encoding="utf-8")
    except UnicodeDecodeError:
        return ["not valid UTF-8"]
    lines = raw.splitlines()
    if not lines:
        return ["empty file (missing SPDX header)"]

    idx = 0
    errors: list[str] = []
    if style == "hash" and lines[0].startswith("#!"):
        if len(lines) > 1 and lines[1].strip() != "":
            errors.append("missing blank line after shebang before copyright header")
        idx = 2 if len(lines) > 1 and lines[1].strip() == "" else 1

    window = lines[idx : idx + 6]
    joined = "\n".join(window)

    if EXPECTED_SPDX not in joined:
        errors.append(f"missing '{EXPECTED_SPDX}'")
    if EXPECTED_HOLDER not in joined:
        errors.append(f"missing copyright holder '{EXPECTED_HOLDER}'")
    if "Beijing Hexminds" in joined:
        errors.append("contains deprecated 'Beijing Hexminds' attribution")

    for i in range(idx, min(len(lines), idx + 6)):
        if EXPECTED_SPDX in lines[i]:
            end_i = i + 1 if (style == "c" and i + 1 < len(lines) and lines[i + 1].strip() == "*/") else i
            if end_i + 1 < len(lines) and lines[end_i + 1].strip() != "":
                errors.append("missing blank line after SPDX copyright header")
            break
    return errors


def _check_root_files() -> list[str]:
    errors: list[str] = []
    lic = REPO_ROOT / "LICENSE"
    if not lic.is_file():
        errors.append("LICENSE: missing root LICENSE file")
    else:
        text = lic.read_text(encoding="utf-8", errors="replace")
        if "Apache License" not in text or "Version 2.0, January 2004" not in text:
            errors.append("LICENSE: does not appear to be Apache License 2.0")
        if "END OF TERMS AND CONDITIONS" not in text:
            errors.append("LICENSE: truncated or missing Apache License 2.0 ending")
        if "MIT License" in text:
            errors.append("LICENSE: still contains MIT License text")

    notice = REPO_ROOT / "NOTICE"
    if not notice.is_file():
        errors.append("NOTICE: missing root NOTICE file")
    else:
        ntext = notice.read_text(encoding="utf-8", errors="replace")
        if "Matum" not in ntext:
            errors.append("NOTICE: missing product name 'Matum'")
        if EXPECTED_HOLDER not in ntext:
            errors.append(f"NOTICE: missing '{EXPECTED_HOLDER}'")
    return errors


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Check LICENSE, NOTICE, and SPDX headers.")
    parser.add_argument("files", nargs="*", help="Optional subset of relative paths to check.")
    args = parser.parse_args(argv)

    errors = _check_root_files()
    candidates = [f.replace("\\", "/") for f in args.files] if args.files else _iter_tracked_files()

    checked = 0
    for rel in candidates:
        style = _needs_check(rel)
        if style is None:
            continue
        p = REPO_ROOT / rel
        if not p.is_file():
            continue
        checked += 1
        for msg in _check_header(p, style):
            errors.append(f"{rel}: {msg}")

    if errors:
        for err in errors:
            print(f"[FAIL] {err}", file=sys.stderr)
        print(f"check_copyright: {len(errors)} error(s) in {checked} checked file(s).", file=sys.stderr)
        return 1

    print(f"check_copyright: OK ({checked} files checked, 0 errors)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
