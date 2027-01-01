#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Local offline SHA-256 drift gate for shared Python governance scripts.

Pure Python 3 standard library. Manifest schema matches `platform/governance.manifest.json`
(`schema`, `source`, `version`, `generated`, `algorithm: "sha256"`, `content: "text-lf"`, `files`)
so repositories can verify shared scripts offline without cross-repo lookups.
"""

from __future__ import annotations

import argparse
from datetime import date
import hashlib
import json
from pathlib import Path
import sys
import tempfile

MANIFEST_SCHEMA = 1
DEFAULT_MANIFEST_REL = "tools/manifest.json"
DEFAULT_SOURCE = "hexminds/native-tools"
DEFAULT_VERSION = "0.1.0"
DEFAULT_FILES = (
    "tools/check_copyright.py",
    "tools/check_drift.py",
)


def normalize_eol(text: str) -> str:
    return text.replace("\r\n", "\n").replace("\r", "\n")


def hash_file_lf(path: Path) -> str:
    raw = path.read_text(encoding="utf-8")
    return hashlib.sha256(normalize_eol(raw).encode("utf-8")).hexdigest()


def build_manifest(repo_root: Path, rel_paths: list[str], *, version: str, generated: str) -> dict:
    files: dict[str, str] = {}
    for rel in sorted(p.replace("\\", "/") for p in rel_paths):
        target = repo_root / rel
        if not target.is_file():
            raise FileNotFoundError(f"tracked script missing: {rel}")
        files[rel] = hash_file_lf(target)
    return {
        "schema": MANIFEST_SCHEMA,
        "source": DEFAULT_SOURCE,
        "version": version,
        "generated": generated,
        "algorithm": "sha256",
        "content": "text-lf",
        "files": files,
    }


def verify_manifest(repo_root: Path, manifest_path: Path) -> list[str]:
    if not manifest_path.is_file():
        return [f"missing manifest: {manifest_path.as_posix()}"]
    try:
        data = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        return [f"invalid manifest JSON {manifest_path.as_posix()}: {exc}"]

    errors: list[str] = []
    if not isinstance(data, dict):
        return [f"manifest must be a JSON object: {manifest_path.as_posix()}"]
    if data.get("schema") != MANIFEST_SCHEMA:
        errors.append(f"unsupported manifest schema {data.get('schema')!r} (expected {MANIFEST_SCHEMA})")
    if data.get("algorithm") != "sha256":
        errors.append(f"unsupported manifest algorithm {data.get('algorithm')!r} (expected 'sha256')")
    if data.get("content") != "text-lf":
        errors.append(f"unsupported manifest content mode {data.get('content')!r} (expected 'text-lf')")

    files = data.get("files")
    if not isinstance(files, dict) or not files:
        errors.append("manifest 'files' must be a non-empty object")
        return errors

    for rel, expected in sorted(files.items()):
        target = repo_root / rel
        if not target.is_file():
            errors.append(f"{rel}: missing file listed in manifest")
            continue
        actual = hash_file_lf(target)
        if actual != expected:
            errors.append(
                f"{rel}: sha256 mismatch (expected {str(expected)[:12]}, got {actual[:12]})"
            )
    return errors


def _selftest() -> int:
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        (root / "tools").mkdir()
        script = root / "tools" / "sample.py"
        script.write_bytes(b"print('hello')\n")

        manifest_path = root / "tools" / "manifest.json"
        m = build_manifest(root, ["tools/sample.py"], version="0.1.0", generated="2027-01-01")
        manifest_path.write_text(json.dumps(m, indent=2) + "\n", encoding="utf-8")
        assert verify_manifest(root, manifest_path) == []

        # CRLF checkout must match LF-normalized hash
        script.write_bytes(b"print('hello')\r\n")
        assert verify_manifest(root, manifest_path) == []

        # Real edit must fail
        script.write_bytes(b"print('modified')\n")
        errs = verify_manifest(root, manifest_path)
        assert len(errs) == 1 and "sha256 mismatch" in errs[0], errs

        # Missing file must fail
        script.unlink()
        errs = verify_manifest(root, manifest_path)
        assert len(errs) == 1 and "missing file" in errs[0], errs

    print("check_drift selftest: OK")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Verify shared Python tools against tools/manifest.json.")
    parser.add_argument("--manifest", type=Path, default=None, help="Path to manifest JSON.")
    parser.add_argument("--update", action="store_true", help="Regenerate manifest from current files.")
    parser.add_argument("--version", default=DEFAULT_VERSION, help="Manifest version for --update.")
    parser.add_argument("--selftest", action="store_true", help="Run built-in self-test.")
    args = parser.parse_args(argv)

    if args.selftest:
        return _selftest()

    repo_root = Path(__file__).resolve().parent.parent
    manifest_path = args.manifest if args.manifest is not None else repo_root / DEFAULT_MANIFEST_REL

    if args.update:
        manifest = build_manifest(
            repo_root,
            list(DEFAULT_FILES),
            version=args.version,
            generated=date.today().isoformat(),
        )
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        print(f"check_drift: updated {manifest_path.as_posix()} ({len(manifest['files'])} files)")
        return 0

    errors = verify_manifest(repo_root, manifest_path)
    if errors:
        for err in errors:
            print(f"[FAIL] {err}", file=sys.stderr)
        print(f"check_drift: {len(errors)} error(s).", file=sys.stderr)
        return 1

    data = json.loads(manifest_path.read_text(encoding="utf-8"))
    print(f"check_drift: OK ({len(data['files'])} files verified, version={data.get('version')})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
