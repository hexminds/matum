#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Cross-platform native self-hosting bootstrap for Matum (Windows / Linux / macOS).

Builds the multi-module self-hosted compiler (`compiler/matum.toml`):
  - stage0: build host `matumc-stage0` via `tools/build.py` (skipped with `--no-build`)
  - stage1..3: `matumc-stage0` -> `matumc-stage1` -> `matumc-stage2` -> `matumc-stage3`,
    verifying binary SHA-256 fixed point (`matumc-stage2` == `matumc-stage3`,
    Windows PE64 / Linux ELF64 / macOS Mach-O), then emitting `bootstrap/matumc[.exe]`.
    Internal .asm/.obj are isolated per process and cleaned up, so the fixed
    point is verified on the deterministic final binaries.

Examples:
    python tools/bootstrap.py
    python tools/bootstrap.py --no-build
    python tools/bootstrap.py --toolchain msvc
"""

from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import time

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import build as build_mod  # noqa: E402
import env_config as ec  # noqa: E402
import version as version_mod  # noqa: E402

REPO_ROOT = ec.REPO_ROOT
IS_WIN = sys.platform == "win32"
IS_DARWIN = sys.platform == "darwin"


def _fail(msg: str) -> None:
    print(f"\n[FAIL] {msg}", file=sys.stderr)
    raise SystemExit(1)


def _sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest().upper()


def _run(cmd: list[str], env: dict[str, str], cwd: Path = REPO_ROOT) -> int:
    proc = subprocess.run(cmd, cwd=str(cwd), env=env, stdin=subprocess.DEVNULL, check=False)
    return proc.returncode


def _rm_if_exists(path: Path) -> None:
    if path.is_dir():
        shutil.rmtree(path, ignore_errors=True)
    elif path.exists():
        try:
            path.unlink()
        except OSError:
            pass


def _resolve_host_compiler(cfg: str, local_cfg: dict, env: dict[str, str]) -> Path:
    exe = "matumc-stage0.exe" if IS_WIN else "matumc-stage0"
    preferred = REPO_ROOT / "build" / cfg / exe
    if preferred.is_file():
        return preferred
    found, _ = ec.resolve_compiler(local_cfg=local_cfg, env=env, repo_root=REPO_ROOT)
    if found and found.is_file():
        return found
    _fail(f"host compiler not found (expected {preferred}); run `python tools/build.py -c {cfg}` first")
    raise AssertionError("unreachable")


def _build_define_flags(stamp: dict[str, object]) -> list[str]:
    """ADR-0082 / FR-38: every stage compiles with the same injected triple."""
    return version_mod.build_define_args(stamp)


def _run_windows(
    stage0: Path,
    boot_dir: Path,
    toolchain: str,
    env: dict[str, str],
    defines: list[str],
) -> None:
    manifest = REPO_ROOT / "compiler" / "matum.toml"
    if not manifest.is_file():
        _fail("compiler/matum.toml not found")

    s1 = boot_dir / "matumc-stage1.exe"
    s2 = boot_dir / "matumc-stage2.exe"
    s3 = boot_dir / "matumc-stage3.exe"
    final_bin = boot_dir / "matumc.exe"
    for p in (s1, s2, s3, final_bin):
        _rm_if_exists(p)
    for stale in boot_dir.glob("matumc-stage*.exe_*.asm"):
        _rm_if_exists(stale)
    for stale in boot_dir.glob("matumc-stage*.exe_*.obj"):
        _rm_if_exists(stale)

    run_env = dict(env)
    run_env["MATUM_TOOLCHAIN"] = toolchain

    print(f"\n[stage1] {stage0.name} --manifest compiler/matum.toml -> matumc-stage1.exe (toolchain={toolchain})", flush=True)
    t0 = time.perf_counter()
    if _run([str(stage0), *defines, "--manifest", str(manifest), "-o", str(s1)], run_env) != 0 or not s1.is_file():
        _fail("stage1 build failed")
    t_s1 = time.perf_counter() - t0
    print(f"  [TIME] stage1: {t_s1:.2f}s", flush=True)

    print("[stage2] matumc-stage1.exe --manifest compiler/matum.toml -> matumc-stage2.exe", flush=True)
    t0 = time.perf_counter()
    if _run([str(s1), *defines, "--manifest", str(manifest), "-o", str(s2)], run_env) != 0 or not s2.is_file():
        _fail("stage2 build failed")
    t_s2 = time.perf_counter() - t0
    print(f"  [TIME] stage2: {t_s2:.2f}s", flush=True)

    print("[stage3] matumc-stage2.exe --manifest compiler/matum.toml -> matumc-stage3.exe", flush=True)
    t0 = time.perf_counter()
    if _run([str(s2), *defines, "--manifest", str(manifest), "-o", str(s3)], run_env) != 0 or not s3.is_file():
        _fail("stage3 build failed")
    t_s3 = time.perf_counter() - t0
    print(f"  [TIME] stage3: {t_s3:.2f}s", flush=True)

    b2, b3 = _sha256(s2), _sha256(s3)
    print(f"  matumc-stage2.exe SHA256: {b2}")
    print(f"  matumc-stage3.exe SHA256: {b3}")
    if b2 != b3:
        _fail(f"bootstrap binary fixed-point mismatch ({b2} != {b3})")

    shutil.copy2(s3, final_bin)

    print("\n============================================================")
    mod_count = manifest.read_text(encoding="utf-8").count("[[module]]") + 1
    print(f" native bootstrap OK ({mod_count} modules, binary fixed point)")
    print("============================================================")
    print("  matumc-stage2.exe == matumc-stage3.exe -> matumc.exe")
    print(f"  stage1: {s1} ({t_s1:.2f}s)")
    print(f"  stage2: {s2} ({t_s2:.2f}s)")
    print(f"  stage3: {s3} ({t_s3:.2f}s)")
    print(f"  final : {final_bin}")
    print(f"  bootstrap total: {t_s1 + t_s2 + t_s3:.2f}s\n")


def _run_linux(
    stage0: Path,
    boot_dir: Path,
    asm_dialect: str,
    local_cfg: dict,
    env: dict[str, str],
    defines: list[str],
) -> None:
    run_env = dict(env)
    tatum_exe, _ = ec.resolve_tatum(local_cfg=local_cfg, env=run_env, repo_root=REPO_ROOT)
    tatum_link, _ = ec.resolve_tatum_link(tatum_exe=tatum_exe, local_cfg=local_cfg, env=run_env, repo_root=REPO_ROOT)
    if tatum_exe:
        ec.prepend_path(run_env, str(Path(tatum_exe).parent))
    if not tatum_exe or not tatum_link:
        _fail("tatum / tatum-link not found on Linux")

    manifest = REPO_ROOT / "compiler" / "matum.toml"
    s1 = boot_dir / "matumc-stage1"
    s2_dir = boot_dir / "s2"
    s3_dir = boot_dir / "s3"
    final_bin = boot_dir / "matumc"
    _rm_if_exists(s2_dir)
    _rm_if_exists(s3_dir)
    _rm_if_exists(final_bin)
    s2_dir.mkdir(parents=True, exist_ok=True)
    s3_dir.mkdir(parents=True, exist_ok=True)

    print("=== [stage1] matumc-stage0 --manifest compiler/matum.toml -> bootstrap/matumc-stage1 ===", flush=True)
    if _run([str(stage0), *defines, "--manifest", str(manifest), "-o", str(s1)], run_env) != 0:
        _fail("stage1 build failed")

    s2 = s2_dir / "matumc-stage2"
    s3 = s3_dir / "matumc-stage3"
    if _run([str(s1), *defines, "--target=linux-x64", f"--asm-dialect={asm_dialect}", "--manifest", str(manifest), "-o", str(s2)], run_env) != 0:
        _fail("stage2 build failed")
    if _run([str(s2), *defines, "--target=linux-x64", f"--asm-dialect={asm_dialect}", "--manifest", str(manifest), "-o", str(s3)], run_env) != 0:
        _fail("stage3 build failed")

    b2, b3 = _sha256(s2), _sha256(s3)
    print(f"matumc-stage2 ELF64 SHA256: {b2}")
    print(f"matumc-stage3 ELF64 SHA256: {b3}")
    if b2 != b3:
        _fail("bootstrap binary fixed-point mismatch")
    shutil.copy2(s3, final_bin)
    print(f"BOOTSTRAP FIXED-POINT OK -> {final_bin}")


def _run_darwin(
    stage0: Path,
    boot_dir: Path,
    local_cfg: dict,
    env: dict[str, str],
    defines: list[str],
) -> None:
    """macOS native multi-module bootstrap (`matumc-stage0` -> `matumc-stage1` -> `s2/matumc-stage2` -> `s3/matumc-stage3` -> `matumc`)."""
    run_env = dict(env)
    tatum_exe, _ = ec.resolve_tatum(local_cfg=local_cfg, env=run_env, repo_root=REPO_ROOT)
    tatum_link, _ = ec.resolve_tatum_link(tatum_exe=tatum_exe, local_cfg=local_cfg, env=run_env, repo_root=REPO_ROOT)
    if tatum_exe:
        ec.prepend_path(run_env, str(Path(tatum_exe).parent))
    if not tatum_exe or not tatum_link:
        _fail("tatum / tatum-link not found on macOS")

    manifest = REPO_ROOT / "compiler" / "matum.toml"
    s1 = boot_dir / "matumc-stage1"
    s2_dir = boot_dir / "s2"
    s3_dir = boot_dir / "s3"
    final_bin = boot_dir / "matumc"
    _rm_if_exists(s2_dir)
    _rm_if_exists(s3_dir)
    _rm_if_exists(final_bin)
    s2_dir.mkdir(parents=True, exist_ok=True)
    s3_dir.mkdir(parents=True, exist_ok=True)

    print("=== [stage1] matumc-stage0 --manifest compiler/matum.toml -> bootstrap/matumc-stage1 ===", flush=True)
    if _run([str(stage0), *defines, "--manifest", str(manifest), "-o", str(s1)], run_env) != 0:
        _fail("stage1 build failed")

    s2 = s2_dir / "matumc-stage2"
    s3 = s3_dir / "matumc-stage3"
    if _run([str(s1), *defines, "--manifest", str(manifest), "-o", str(s2)], run_env) != 0:
        _fail("stage2 build failed")
    if _run([str(s2), *defines, "--manifest", str(manifest), "-o", str(s3)], run_env) != 0:
        _fail("stage3 build failed")

    b2, b3 = _sha256(s2), _sha256(s3)
    print(f"matumc-stage2 Mach-O SHA256: {b2}")
    print(f"matumc-stage3 Mach-O SHA256: {b3}")
    if b2 != b3:
        _fail("bootstrap binary fixed-point mismatch")
    shutil.copy2(s3, final_bin)
    print(f"BOOTSTRAP FIXED-POINT OK -> {final_bin}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Cross-platform Matum self-hosting bootstrap.")
    parser.add_argument("--toolchain", choices=("tatum", "msvc"), default="tatum", help="Windows assembler/linker toolchain.")
    parser.add_argument("--asm-dialect", choices=("tatum", "nasm"), default="tatum", help="Linux asm dialect.")
    parser.add_argument("--out-dir", default="bootstrap", help="Output directory relative to repo root.")
    parser.add_argument("--debug", action="store_true", help="Build stage0 with debug preset instead of release.")
    parser.add_argument("--clean", action="store_true", help="Clean stage0 build directory before building.")
    parser.add_argument("--no-build", action="store_true", help="Skip stage0 build and reuse existing matumc-stage0.")
    args = parser.parse_args(argv)

    local_cfg, cfg_err = ec.load_local_config(REPO_ROOT)
    if cfg_err:
        _fail(cfg_err)

    env = ec.sanitized_env()
    if IS_WIN:
        build_mod._setup_msvc_env(env)
        # Ensure sibling tatum/tatum-link are visible when invoking matumc-stage*.exe
        tatum_exe, _ = ec.resolve_tatum(local_cfg=local_cfg, env=env, repo_root=REPO_ROOT)
        if tatum_exe:
            ec.prepend_path(env, str(Path(tatum_exe).parent))

    cfg = "debug" if args.debug else "release"
    if not args.no_build:
        print(f"\n[stage0] build matumc-stage0 ({cfg}) via tools/build.py", flush=True)
        cmd = [sys.executable, str(TOOLS_DIR / "build.py"), "-c", cfg]
        if args.clean:
            cmd.append("--clean")
        if _run(cmd, env) != 0:
            _fail("stage0 build failed")

    stage0 = _resolve_host_compiler(cfg, local_cfg, env)
    boot_dir = REPO_ROOT / args.out_dir
    boot_dir.mkdir(parents=True, exist_ok=True)

    # ADR-0082 / FR-38: compute the stamp once; every stage receives the same triple.
    defines = _build_define_flags(version_mod.compute_stamp())

    if IS_WIN:
        _run_windows(stage0, boot_dir, args.toolchain, env, defines)
    elif IS_DARWIN:
        _run_darwin(stage0, boot_dir, local_cfg, env, defines)
    else:
        _run_linux(stage0, boot_dir, args.asm_dialect, local_cfg, env, defines)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
