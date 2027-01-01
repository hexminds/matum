#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Shared environment sanitization, local config, and tool discovery for Matum.

Resolution precedence (deterministic across machines and shells):
    1. Explicit CLI argument (when provided by caller)
    2. Explicit environment variable (MATUM_TATUM, MATUM_TATUM_LINK, ...)
    3. Repository-local `.matum.local.json` (gitignored, see `.matum.local.example.json`)
    4. System PATH
    5. Repository `.tools/bin` (for prebuilt toolchain bundles)
    6. Sibling development directories / standard OS install locations
"""

from __future__ import annotations

import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

REPO_ROOT = Path(__file__).resolve().parent.parent

# Single source of truth: docs/process/build-environment-requirements.md §2.
PYTHON_MIN = (3, 10)
if sys.version_info < PYTHON_MIN:
    print(
        f"[FATAL] Python {'.'.join(map(str, PYTHON_MIN))}+ required to run Matum tools; "
        f"current is {'.'.join(map(str, sys.version_info[:3]))} at {sys.executable}.",
        file=sys.stderr,
    )
    print(
        "Install a 3.10+ interpreter and ensure `python`/`python3` resolves to it: "
        "docs/process/build-environment-requirements.md §2.",
        file=sys.stderr,
    )
    sys.exit(1)

POISON_VARS = (
    "http_proxy",
    "https_proxy",
    "HTTP_PROXY",
    "HTTPS_PROXY",
    "PYTHONPATH",
    "PYTHONHOME",
)


def load_local_config(repo_root: Path = REPO_ROOT) -> tuple[dict, str | None]:
    """Load optional `.matum.local.json`. Returns (config_dict, error_message)."""
    cfg_path = repo_root / ".matum.local.json"
    if not cfg_path.is_file():
        return {}, None
    try:
        data = json.loads(cfg_path.read_text(encoding="utf-8"))
        if not isinstance(data, dict):
            return {}, f"{cfg_path.name} must be a JSON object"
        return data, None
    except Exception as exc:
        return {}, f"failed to parse {cfg_path.name}: {exc}"


def detect_duplicate_case_env(env: dict[str, str] | None = None) -> list[list[str]]:
    """Detect environment variable keys that differ only by letter case."""
    src = env if env is not None else os.environ
    buckets: dict[str, list[str]] = {}
    for k in src.keys():
        buckets.setdefault(k.lower(), []).append(k)
    return [sorted(v) for v in buckets.values() if len(v) > 1]


def sanitized_env(base_env: dict[str, str] | None = None) -> dict[str, str]:
    """Return a clean copy of the environment with known poison vars removed."""
    env = dict(base_env if base_env is not None else os.environ)
    for key in list(env.keys()):
        if key in POISON_VARS or key.lower() in (
            "http_proxy",
            "https_proxy",
            "pythonpath",
            "pythonhome",
        ):
            env.pop(key, None)
    env["PYTHONIOENCODING"] = "utf-8"
    return env


def get_path_key(env: dict[str, str]) -> str:
    if sys.platform == "win32":
        for k in env.keys():
            if k.lower() == "path":
                return k
    return "PATH"


def prepend_path(env: dict[str, str], directory: str) -> None:
    if not directory:
        return
    key = get_path_key(env)
    sep = ";" if sys.platform == "win32" else ":"
    parts = [p for p in env.get(key, "").split(sep) if p]
    norm = os.path.normcase(os.path.normpath(directory))
    if not any(os.path.normcase(os.path.normpath(p)) == norm for p in parts):
        parts.insert(0, directory)
    env[key] = sep.join(parts)


def resolve_tool(
    config_key: str,
    env_var: str,
    exe_names: tuple[str, ...],
    fallback_candidates: list[Path],
    local_cfg: dict | None = None,
    env: dict[str, str] | None = None,
    explicit: str = "",
    repo_root: Path = REPO_ROOT,
) -> tuple[str | None, str]:
    """Resolve a tool executable following the deterministic precedence chain."""
    env_map = env if env is not None else os.environ
    cfg = local_cfg or {}

    if explicit:
        p = Path(explicit)
        if not p.is_absolute():
            p = repo_root / p
        if p.is_file():
            return str(p.resolve()), "cli"

    ev = env_map.get(env_var, "").strip()
    if ev and Path(ev).is_file():
        return str(Path(ev).resolve()), f"env:{env_var}"

    lv = str(cfg.get(config_key, "") or "").strip()
    if lv:
        p = Path(lv)
        if not p.is_absolute():
            p = repo_root / p
        if p.is_file():
            return str(p.resolve()), ".matum.local.json"

    path_val = env_map.get(get_path_key(env_map), "")
    for name in exe_names:
        found = shutil.which(name, path=path_val)
        if found:
            return str(Path(found).resolve()), "PATH"

    tools_bin = repo_root / ".tools" / "bin"
    for name in exe_names:
        cand = tools_bin / name
        if cand.is_file():
            return str(cand.resolve()), ".tools/bin"

    for cand in fallback_candidates:
        if cand.is_file():
            return str(cand.resolve()), "fallback"

    return None, "missing"


def tatum_fallback_candidates(exe_name: str, repo_root: Path = REPO_ROOT) -> list[Path]:
    parent = repo_root.parent
    rels = (
        "tatum/build/release/bin",
        "tatum/build/debug/bin",
        "tatum/build/bin",
        "tatum/build-release/bin/Release",
        "tatum/build/bin/Release",
    )
    return [parent / rel / exe_name for rel in rels]


def resolve_tatum(
    local_cfg: dict | None = None,
    env: dict[str, str] | None = None,
    repo_root: Path = REPO_ROOT,
) -> tuple[str | None, str]:
    exe = "tatum.exe" if sys.platform == "win32" else "tatum"
    return resolve_tool(
        "tatum",
        "MATUM_TATUM",
        (exe, "tatum"),
        tatum_fallback_candidates(exe, repo_root),
        local_cfg=local_cfg,
        env=env,
        repo_root=repo_root,
    )


def resolve_tatum_link(
    tatum_exe: str | None = None,
    local_cfg: dict | None = None,
    env: dict[str, str] | None = None,
    repo_root: Path = REPO_ROOT,
) -> tuple[str | None, str]:
    exe = "tatum-link.exe" if sys.platform == "win32" else "tatum-link"
    cands: list[Path] = []
    if tatum_exe:
        cands.append(Path(tatum_exe).parent / exe)
    cands.extend(tatum_fallback_candidates(exe, repo_root))
    return resolve_tool(
        "tatum_link",
        "MATUM_TATUM_LINK",
        (exe, "tatum-link"),
        cands,
        local_cfg=local_cfg,
        env=env,
        repo_root=repo_root,
    )


def resolve_nasm(
    local_cfg: dict | None = None,
    env: dict[str, str] | None = None,
    repo_root: Path = REPO_ROOT,
) -> tuple[str | None, str]:
    cands = [
        Path(r"C:\Program Files\NASM\nasm.exe"),
        Path(r"C:\Program Files (x86)\NASM\nasm.exe"),
        Path.home() / r"AppData\Local\Programs\NASM\nasm.exe",
        Path("/usr/bin/nasm"),
        Path("/usr/local/bin/nasm"),
    ]
    exe = ("nasm.exe", "nasm") if sys.platform == "win32" else ("nasm",)
    return resolve_tool(
        "nasm",
        "MATUM_NASM",
        exe,
        cands,
        local_cfg=local_cfg,
        env=env,
        repo_root=repo_root,
    )


def resolve_bochs(
    local_cfg: dict | None = None,
    env: dict[str, str] | None = None,
    repo_root: Path = REPO_ROOT,
) -> tuple[str | None, str]:
    cands = [
        Path(r"C:\Program Files\Bochs-3.1\bochs.exe"),
        Path(r"C:\Program Files (x86)\Bochs-3.1\bochs.exe"),
        Path("/usr/bin/bochs"),
        Path("/usr/local/bin/bochs"),
    ]
    exe = ("bochs.exe", "bochs") if sys.platform == "win32" else ("bochs",)
    return resolve_tool(
        "bochs",
        "MATUM_BOCHS",
        exe,
        cands,
        local_cfg=local_cfg,
        env=env,
        repo_root=repo_root,
    )


def resolve_compiler(
    explicit: str = "",
    local_cfg: dict | None = None,
    env: dict[str, str] | None = None,
    repo_root: Path = REPO_ROOT,
) -> tuple[Path | None, str]:
    env_map = env if env is not None else os.environ
    cfg = local_cfg or {}

    if explicit:
        p = Path(explicit)
        if not p.is_absolute():
            p = repo_root / p
        return (p.resolve(), "cli") if p.is_file() else (None, "cli-missing")

    ev = env_map.get("MATUM_COMPILER", "").strip()
    if ev and Path(ev).is_file():
        return Path(ev).resolve(), "env:MATUM_COMPILER"

    lv = str(cfg.get("compiler", "") or "").strip()
    if lv:
        p = Path(lv)
        if not p.is_absolute():
            p = repo_root / p
        if p.is_file():
            return p.resolve(), ".matum.local.json"

    rels = (
        "build/matumc-stage0.exe",
        "build/debug/matumc-stage0.exe",
        "build/release/matumc-stage0.exe",
        "build/Debug/matumc-stage0.exe",
        "build/Release/matumc-stage0.exe",
        "bootstrap/matumc.exe",
        "build/matumc-stage0",
        "build/debug/matumc-stage0",
        "build/release/matumc-stage0",
        "bootstrap/matumc",
    )
    found = [repo_root / r for r in rels if (repo_root / r).is_file()]
    if not found:
        return None, "missing"
    found.sort(key=lambda x: x.stat().st_mtime, reverse=True)
    return found[0].resolve(), "auto-newest"


def probe_tatum_long_names(tatum_exe: str) -> tuple[bool, str]:
    """Verify tatum emits COFF64 long symbol names using Zeros=0 + binary offset (BUG-064)."""
    long_sym = "matum_doctor_long_symbol_probe"
    asm_src = f".code\nPUBLIC {long_sym}\n{long_sym}:\n  ret\nEND\n"
    try:
        with tempfile.TemporaryDirectory(prefix="matum_probe_") as td:
            asm_p = Path(td) / "probe.asm"
            obj_p = Path(td) / "probe.obj"
            asm_p.write_text(asm_src, encoding="ascii")
            kwargs = {}
            if os.name == "nt":
                si = subprocess.STARTUPINFO()
                si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                si.wShowWindow = subprocess.SW_HIDE
                kwargs = {
                    "startupinfo": si,
                    "creationflags": getattr(subprocess, "CREATE_NO_WINDOW", 0x08000000),
                }
            proc = subprocess.run(
                [tatum_exe, "--syntax=masm", "-f", "win64", "-o", str(obj_p), str(asm_p)],
                capture_output=True,
                text=True,
                timeout=15,
                **kwargs,
            )
            if proc.returncode != 0 or not obj_p.is_file():
                return False, f"assemble failed (exit={proc.returncode})"
            b = obj_p.read_bytes()
            if len(b) < 20:
                return False, "invalid COFF header"
            symoff, nsym = struct.unpack_from("<II", b, 8)
            stroff = symoff + nsym * 18
            for i in range(nsym):
                e = symoff + i * 18
                if e + 18 > len(b):
                    break
                raw = b[e : e + 8]
                if raw[:4] == b"\0\0\0\0":
                    (off,) = struct.unpack_from("<I", raw, 4)
                    if b[stroff + off : stroff + off + len(long_sym)] == long_sym.encode("ascii"):
                        return True, "COFF64 long-symbol binary offset OK"
            return False, "legacy ASCII '/offset' encoding (rebuild tatum >= 6522c142)"
    except Exception as exc:
        return False, f"probe error: {exc}"
