#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Check repository LICENSE, NOTICE, and SPDX copyright headers.

Pure Python 3 standard library. Repository-specific settings are loaded from
`tools/governance.json` so this script can stay byte-identical across repos.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

CONFIG_SCHEMA = 1
DEFAULT_CONFIG_REL = "tools/governance.json"

DEFAULT_HOLDER = "Hexminds Technology Co., Ltd."
DEFAULT_SPDX = "SPDX-License-Identifier: Apache-2.0"
DEFAULT_SKIP_DIRS = (
    ".ai/",
    ".git/",
    "build/",
)
DEFAULT_C_EXTS = (".c", ".h", ".cpp", ".hpp")
DEFAULT_SLASH_EXTS = ()
DEFAULT_HASH_EXTS = (".py", ".sh")
DEFAULT_HASH_FILENAMES = ("CMakeLists.txt",)
DEPRECATED_HOLDERS = ("Beijing Hexminds",)


def _load_config(repo_root: Path, config_path: Path | None = None) -> dict:
    cfg_file = config_path if config_path is not None else repo_root / DEFAULT_CONFIG_REL
    if not cfg_file.is_file():
        raise ValueError(f"missing governance config: {cfg_file.as_posix()}")
    try:
        data = json.loads(cfg_file.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ValueError(f"invalid governance config {cfg_file.as_posix()}: {exc}") from exc
    if not isinstance(data, dict):
        raise ValueError(f"governance config must be a JSON object: {cfg_file.as_posix()}")
    if data.get("schema") != CONFIG_SCHEMA:
        raise ValueError(
            f"unsupported governance config schema {data.get('schema')!r} "
            f"(expected {CONFIG_SCHEMA}): {cfg_file.as_posix()}"
        )
    product = data.get("product")
    if not isinstance(product, str) or not product.strip():
        raise ValueError(f"governance config missing non-empty 'product': {cfg_file.as_posix()}")

    copy_cfg = data.get("copyright", {})
    if not isinstance(copy_cfg, dict):
        raise ValueError(f"governance config 'copyright' must be an object: {cfg_file.as_posix()}")

    return {
        "product": product.strip(),
        "holder": str(copy_cfg.get("holder", DEFAULT_HOLDER)),
        "spdx": str(copy_cfg.get("spdx", DEFAULT_SPDX)),
        "skip_dirs": tuple(str(x) for x in copy_cfg.get("skip_dirs", DEFAULT_SKIP_DIRS)),
        "c_exts": {str(x).lower() for x in copy_cfg.get("c_exts", DEFAULT_C_EXTS)},
        "slash_exts": {str(x).lower() for x in copy_cfg.get("slash_exts", DEFAULT_SLASH_EXTS)},
        "hash_exts": {str(x).lower() for x in copy_cfg.get("hash_exts", DEFAULT_HASH_EXTS)},
        "hash_filenames": {str(x) for x in copy_cfg.get("hash_filenames", DEFAULT_HASH_FILENAMES)},
        "require_blank_after_shebang": bool(copy_cfg.get("require_blank_after_shebang", True)),
        "require_blank_after_header": bool(copy_cfg.get("require_blank_after_header", True)),
        "deprecated_holders": tuple(str(x) for x in copy_cfg.get("deprecated_holders", DEPRECATED_HOLDERS)),
    }


def _iter_tracked_files(repo_root: Path) -> list[str]:
    proc = subprocess.run(
        ["git", "ls-files"],
        cwd=str(repo_root),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        check=False,
    )
    if proc.returncode == 0:
        return [ln.strip().replace("\\", "/") for ln in proc.stdout.splitlines() if ln.strip()]
    out: list[str] = []
    for p in repo_root.rglob("*"):
        if p.is_file():
            out.append(p.relative_to(repo_root).as_posix())
    return sorted(out)


def _needs_check(rel: str, cfg: dict) -> str | None:
    if any(rel.startswith(prefix) for prefix in cfg["skip_dirs"]):
        return None
    name = Path(rel).name
    if name in cfg["hash_filenames"]:
        return "hash"
    ext = Path(rel).suffix.lower()
    if ext in cfg["c_exts"]:
        return "c"
    if ext in cfg["slash_exts"]:
        return "slash"
    if ext in cfg["hash_exts"]:
        return "hash"
    return None


def _check_header(path: Path, style: str, cfg: dict) -> list[str]:
    try:
        raw = path.read_text(encoding="utf-8")
    except UnicodeDecodeError:
        return ["not valid UTF-8"]
    lines = raw.splitlines()
    if not lines:
        return ["empty file (missing SPDX header)"]

    expected_spdx = cfg["spdx"]
    expected_holder = cfg["holder"]

    idx = 0
    errors: list[str] = []
    if style == "hash" and lines[0].startswith("#!"):
        if cfg["require_blank_after_shebang"] and len(lines) > 1 and lines[1].strip() != "":
            errors.append("missing blank line after shebang before copyright header")
        idx = 2 if len(lines) > 1 and lines[1].strip() == "" else 1

    window = lines[idx : idx + 6]
    joined = "\n".join(window)

    if expected_spdx not in joined:
        errors.append(f"missing '{expected_spdx}'")
    if expected_holder not in joined:
        errors.append(f"missing copyright holder '{expected_holder}'")
    for dep in cfg["deprecated_holders"]:
        if dep and dep in joined:
            errors.append(f"contains deprecated '{dep}' attribution")

    if cfg["require_blank_after_header"]:
        for i in range(idx, min(len(lines), idx + 6)):
            if expected_spdx in lines[i]:
                end_i = i + 1 if (style == "c" and i + 1 < len(lines) and lines[i + 1].strip() == "*/") else i
                if end_i + 1 < len(lines) and lines[end_i + 1].strip() != "":
                    errors.append("missing blank line after SPDX copyright header")
                break
    return errors


def _check_root_files(repo_root: Path, cfg: dict) -> list[str]:
    errors: list[str] = []
    lic = repo_root / "LICENSE"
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

    notice = repo_root / "NOTICE"
    if not notice.is_file():
        errors.append("NOTICE: missing root NOTICE file")
    else:
        ntext = notice.read_text(encoding="utf-8", errors="replace")
        if cfg["product"] not in ntext:
            errors.append(f"NOTICE: missing product name '{cfg['product']}'")
        if cfg["holder"] not in ntext:
            errors.append(f"NOTICE: missing '{cfg['holder']}'")
    return errors


def _selftest() -> int:
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        (root / "tools").mkdir()
        (root / "LICENSE").write_text(
            "Apache License\nVersion 2.0, January 2004\nEND OF TERMS AND CONDITIONS\n",
            encoding="utf-8",
        )
        (root / "NOTICE").write_text(
            "DemoApp\nCopyright (c) 2026 Hexminds Technology Co., Ltd.\n",
            encoding="utf-8",
        )
        cfg_file = root / "tools" / "governance.json"
        cfg_file.write_text(
            json.dumps({"schema": 1, "product": "DemoApp", "copyright": {"slash_exts": [".demo"]}}),
            encoding="utf-8",
        )
        cfg = _load_config(root, cfg_file)

        good_py = root / "ok.py"
        good_py.write_text(
            "#!/usr/bin/env python3\n\n"
            "# Copyright (c) 2026 Hexminds Technology Co., Ltd.\n"
            "# SPDX-License-Identifier: Apache-2.0\n\n"
            '"""Doc."""\n',
            encoding="utf-8",
        )
        assert _check_header(good_py, "hash", cfg) == [], _check_header(good_py, "hash", cfg)

        bad_py = root / "bad.py"
        bad_py.write_text(
            "#!/usr/bin/env python3\n"
            "# Copyright (c) 2026 Hexminds Technology Co., Ltd.\n"
            "# SPDX-License-Identifier: Apache-2.0\n"
            '"""Doc."""\n',
            encoding="utf-8",
        )
        errs = _check_header(bad_py, "hash", cfg)
        assert any("shebang" in e for e in errs), errs
        assert any("after SPDX" in e for e in errs), errs

        bad_c = root / "bad.c"
        bad_c.write_text(
            "/*\n"
            " * Copyright (c) 2026 Hexminds Technology Co., Ltd.\n"
            " * SPDX-License-Identifier: Apache-2.0\n"
            " */\n"
            "#include <stdio.h>\n",
            encoding="utf-8",
        )
        errs_c = _check_header(bad_c, "c", cfg)
        assert any("after SPDX" in e for e in errs_c), errs_c

        assert _check_root_files(root, cfg) == [], _check_root_files(root, cfg)

        # Missing config must fail loudly
        cfg_file.unlink()
        try:
            _load_config(root, cfg_file)
        except ValueError:
            pass
        else:
            raise AssertionError("expected ValueError when governance.json is missing")

    print("check_copyright selftest: OK")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Check LICENSE, NOTICE, and SPDX headers.")
    parser.add_argument("files", nargs="*", help="Optional subset of relative paths to check.")
    parser.add_argument("--config", type=Path, default=None, help="Path to governance.json.")
    parser.add_argument("--selftest", action="store_true", help="Run built-in self-test.")
    args = parser.parse_args(argv)

    if args.selftest:
        return _selftest()

    repo_root = Path(__file__).resolve().parent.parent
    try:
        cfg = _load_config(repo_root, args.config)
    except ValueError as exc:
        print(f"[FAIL] {exc}", file=sys.stderr)
        return 1

    errors = _check_root_files(repo_root, cfg)
    candidates = [f.replace("\\", "/") for f in args.files] if args.files else _iter_tracked_files(repo_root)

    checked = 0
    for rel in candidates:
        style = _needs_check(rel, cfg)
        if style is None:
            continue
        p = repo_root / rel
        if not p.is_file():
            continue
        checked += 1
        for msg in _check_header(p, style, cfg):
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
