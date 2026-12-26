#!/usr/bin/env python3
"""Cross-platform native self-hosting bootstrap for Matum (Windows / Linux).

Replaces the legacy `bootstrap.ps1` and `bootstrap.sh` scripts with a single
Python 3 standard-library entry point:
  - stage0: build host `matumc` via `tools/build.py` (skipped with `--no-build`)
  - L1 (`--mode l1|all`): `matumc` -> `stage1` -> `stage1.asm` -> `stage2` -> `stage2.asm`,
    verifies SHA-256 fixed point (`stage1.asm == stage2.asm`).
  - L2 (`--mode l2|all`): multi-module compiler (`compiler/matum.toml`):
    `matumc` -> `l2_stage1` -> `l2_stage2` -> `l2_stage3`, verifies per-module
    assembly SHA-256 fixed point (and ELF64 binary fixed point on Linux).

Examples:
    python tools/bootstrap.py --mode l2
    python tools/bootstrap.py --mode all --no-build
    python tools/bootstrap.py --mode l1 --toolchain msvc
"""

from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import build as build_mod  # noqa: E402
import env_config as ec  # noqa: E402

REPO_ROOT = ec.REPO_ROOT
IS_WIN = sys.platform == "win32"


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
    exe = "matumc.exe" if IS_WIN else "matumc"
    preferred = REPO_ROOT / "build" / cfg / exe
    if preferred.is_file():
        return preferred
    found, _ = ec.resolve_compiler(local_cfg=local_cfg, env=env, repo_root=REPO_ROOT)
    if found and found.is_file():
        return found
    _fail(f"host compiler not found (expected {preferred}); run `python tools/build.py -c {cfg}` first")
    raise AssertionError("unreachable")


def _run_l2_windows(
    matumc: Path,
    boot_dir: Path,
    toolchain: str,
    env: dict[str, str],
) -> None:
    manifest = REPO_ROOT / "compiler" / "matum.toml"
    if not manifest.is_file():
        _fail("compiler/matum.toml not found")

    s1 = boot_dir / "l2_stage1.exe"
    s2 = boot_dir / "l2_stage2.exe"
    s3 = boot_dir / "l2_stage3.exe"
    for p in (s1, s2, s3):
        _rm_if_exists(p)
    for stale in boot_dir.glob("l2_stage*.exe_*.asm"):
        _rm_if_exists(stale)
    for stale in boot_dir.glob("l2_stage*.exe_*.obj"):
        _rm_if_exists(stale)

    run_env = dict(env)
    run_env["MATUM_TOOLCHAIN"] = toolchain

    print(f"\n[L2 stage1] {matumc.name} --manifest compiler/matum.toml -> l2_stage1.exe (toolchain={toolchain})", flush=True)
    if _run([str(matumc), "--manifest", str(manifest), "-o", str(s1)], run_env) != 0 or not s1.is_file():
        _fail("L2 stage1 build failed")

    print("[L2 stage2] l2_stage1.exe --manifest compiler/matum.toml -> l2_stage2.exe", flush=True)
    if _run([str(s1), "--manifest", str(manifest), "-o", str(s2)], run_env) != 0 or not s2.is_file():
        _fail("L2 stage2 build failed")

    print("[L2 stage3] l2_stage2.exe --manifest compiler/matum.toml -> l2_stage3.exe", flush=True)
    if _run([str(s2), "--manifest", str(manifest), "-o", str(s3)], run_env) != 0 or not s3.is_file():
        _fail("L2 stage3 build failed")

    mod_re = re.compile(r"^l2_stage2\.exe_(\d+)\.asm$")
    indexed: list[tuple[int, Path]] = []
    for p in boot_dir.glob("l2_stage2.exe_*.asm"):
        m = mod_re.match(p.name)
        if m:
            indexed.append((int(m.group(1)), p))
    indexed.sort(key=lambda x: x[0])
    if not indexed:
        _fail("No L2 module asm outputs found")

    for idx, p2 in indexed:
        p3 = boot_dir / f"l2_stage3.exe_{idx}.asm"
        if not p3.is_file():
            _fail(f"Missing stage3 module asm: {p3.name}")
        h2 = _sha256(p2)
        h3 = _sha256(p3)
        print(f"  module {idx} SHA256: {h2}")
        if h2 != h3:
            _fail(f"L2 fixed-point mismatch on module {idx} ({h2} != {h3})")

    print("\n============================================================")
    print(f" native L2 bootstrap OK ({len(indexed)} modules)")
    print("============================================================")
    print(f"  l2_stage2.asm[0..{len(indexed) - 1}] == l2_stage3.asm[0..{len(indexed) - 1}]")
    print(f"  stage1: {s1}")
    print(f"  stage2: {s2}")
    print(f"  stage3: {s3}\n")


def _run_l1_windows(
    matumc: Path,
    boot_dir: Path,
    toolchain: str,
    local_cfg: dict,
    env: dict[str, str],
) -> None:
    matum_src = REPO_ROOT / "matumc.mtm"
    if not matum_src.is_file():
        _fail("matumc.mtm not found")

    s1_exe = boot_dir / "stage1.exe"
    s1_asm = boot_dir / "stage1.asm"
    s1_obj = boot_dir / "stage1.obj"
    s2_exe = boot_dir / "stage2.exe"
    s2_asm = boot_dir / "stage2.asm"
    s1_in = boot_dir / "stage1.mtm"
    s2_in = boot_dir / "stage2.mtm"

    for p in (s1_exe, s1_asm, s1_obj, s2_exe, s2_asm, s1_in, s2_in):
        _rm_if_exists(p)

    run_env = dict(env)
    run_env["MATUM_TOOLCHAIN"] = toolchain
    run_env["TMP"] = str(boot_dir)
    run_env["TEMP"] = str(boot_dir)

    print(f"\n[stage1] {matumc.name} compiles matumc.mtm -> stage1.exe (toolchain={toolchain})", flush=True)
    if _run([str(matumc), str(matum_src), "-o", str(s1_exe)], run_env) != 0 or not s1_exe.is_file():
        _fail("stage1 build failed")

    print("[stage1] stage1.exe compiles matumc.mtm -> stage1.asm", flush=True)
    shutil.copy2(matum_src, s1_in)
    rc = _run([str(s1_exe), str(s1_in)], run_env)
    if rc != 0 or not s1_asm.is_file():
        _fail(f"stage1 execution failed (exit {rc})")

    if toolchain == "tatum":
        tatum_exe, _ = ec.resolve_tatum(local_cfg=local_cfg, env=run_env, repo_root=REPO_ROOT)
        tatum_link, _ = ec.resolve_tatum_link(tatum_exe=tatum_exe, local_cfg=local_cfg, env=run_env, repo_root=REPO_ROOT)
        if not tatum_exe:
            _fail("tatum.exe not found (set MATUM_TATUM, .matum.local.json, or add to PATH)")
        if not tatum_link:
            _fail("tatum-link.exe not found (set MATUM_TATUM_LINK or add to PATH)")

        print("\n[stage2] tatum assembles stage1.asm", flush=True)
        rc = _run([tatum_exe, "--syntax=masm", "-f", "win64", "-o", "stage1.obj", "stage1.asm"], run_env, cwd=boot_dir)
        if rc != 0 or not s1_obj.is_file():
            _fail(f"tatum failed (exit {rc})")

        lib_args: list[str] = []
        for d in run_env.get("LIB", "").split(";"):
            if d.strip():
                lib_args.extend(["-L", d.strip()])
        print("[stage2] tatum-link -> stage2.exe", flush=True)
        link_cmd = [
            tatum_link,
            "--image-base", "0x400000",
            "-e", "matum_start",
            "--subsystem", "console",
            "-o", "stage2.exe",
            "stage1.obj",
            *lib_args,
            "-l", "kernel32",
        ]
        rc = _run(link_cmd, run_env, cwd=boot_dir)
        if rc != 0 or not s2_exe.is_file():
            _fail(f"tatum-link failed (exit {rc})")
    else:
        path_val = run_env.get(ec.get_path_key(run_env), "")
        ml64 = shutil.which("ml64.exe", path=path_val)
        link = shutil.which("link.exe", path=path_val)
        if not ml64:
            _fail("ml64.exe not found in PATH")
        if not link:
            _fail("link.exe not found in PATH")

        print("\n[stage2] ml64 assembles stage1.asm", flush=True)
        rc = _run([ml64, "/nologo", "/c", "stage1.asm"], run_env, cwd=boot_dir)
        if rc != 0 or not s1_obj.is_file():
            _fail(f"ml64 failed (exit {rc})")

        print("[stage2] link -> stage2.exe", flush=True)
        rc = _run(
            [link, "/nologo", "/subsystem:console", "/out:stage2.exe", "stage1.obj",
             "libcmt.lib", "libvcruntime.lib", "oldnames.lib", "kernel32.lib"],
            run_env,
            cwd=boot_dir,
        )
        if rc != 0 or not s2_exe.is_file():
            _fail(f"link failed (exit {rc})")

    print("[stage2] stage2.exe compiles matumc.mtm -> stage2.asm", flush=True)
    shutil.copy2(matum_src, s2_in)
    rc = _run([str(s2_exe), str(s2_in)], run_env)
    if rc != 0 or not s2_asm.is_file():
        _fail(f"stage2 execution failed (exit {rc})")

    h1 = _sha256(s1_asm)
    h2 = _sha256(s2_asm)
    print(f"\nstage1.asm SHA256: {h1}")
    print(f"stage2.asm SHA256: {h2}")
    if h1 != h2:
        _fail("bootstrap fixed point not reached (stage1.asm != stage2.asm)")

    print("\n============================================================")
    print(" native bootstrap OK")
    print("============================================================")
    print("  stage1.asm == stage2.asm")
    print(f"  stage1: {s1_exe}")
    print(f"  stage2: {s2_exe}\n")


def _run_linux(
    matumc: Path,
    boot_dir: Path,
    mode: str,
    asm_dialect: str,
    local_cfg: dict,
    env: dict[str, str],
) -> None:
    run_env = dict(env)
    tatum_exe, _ = ec.resolve_tatum(local_cfg=local_cfg, env=run_env, repo_root=REPO_ROOT)
    tatum_link, _ = ec.resolve_tatum_link(tatum_exe=tatum_exe, local_cfg=local_cfg, env=run_env, repo_root=REPO_ROOT)
    if tatum_exe:
        ec.prepend_path(run_env, str(Path(tatum_exe).parent))
    if not tatum_exe or not tatum_link:
        _fail("tatum / tatum-link not found on Linux")

    if mode in ("l1", "all"):
        src = REPO_ROOT / "matumc_linux.mtm"
        s1 = boot_dir / "stage1"
        s2 = boot_dir / "stage2"
        s1_asm = boot_dir / "stage1.asm"
        s2_asm = boot_dir / "stage2.asm"
        s2_obj = boot_dir / "stage2.o"
        root_asm = REPO_ROOT / "matumc_linux.asm"

        print("=== [L1 stage1] matumc -> bootstrap/stage1 ===", flush=True)
        if _run([str(matumc), "-o", str(s1), str(src)], run_env) != 0:
            _fail("L1 stage1 build failed")

        _rm_if_exists(root_asm)
        if _run([str(s1), str(src), f"--asm-dialect={asm_dialect}"], run_env) != 0 or not root_asm.is_file():
            _fail("L1 stage1 execution failed")
        shutil.move(str(root_asm), str(s1_asm))

        if _run([tatum_exe, f"--syntax={asm_dialect}", "-f", "elf64", "-o", str(s2_obj), str(s1_asm)], run_env) != 0:
            _fail("tatum assemble failed")
        if _run([tatum_link, "-e", "_start", "-o", str(s2), str(s2_obj)], run_env) != 0:
            _fail("tatum-link failed")

        if _run([str(s2), str(src), f"--asm-dialect={asm_dialect}"], run_env) != 0 or not root_asm.is_file():
            _fail("L1 stage2 execution failed")
        shutil.move(str(root_asm), str(s2_asm))

        h1, h2 = _sha256(s1_asm), _sha256(s2_asm)
        print(f"L1 stage1.asm SHA256: {h1}")
        print(f"L1 stage2.asm SHA256: {h2}")
        if h1 != h2:
            _fail("L1 fixed-point mismatch")
        print("L1 BOOTSTRAP FIXED-POINT OK")

    if mode in ("l2", "all"):
        manifest = REPO_ROOT / "compiler" / "matum.toml"
        l2_s1 = boot_dir / "l2_stage1"
        s2_dir = boot_dir / "l2_s2"
        s3_dir = boot_dir / "l2_s3"
        _rm_if_exists(s2_dir)
        _rm_if_exists(s3_dir)
        s2_dir.mkdir(parents=True, exist_ok=True)
        s3_dir.mkdir(parents=True, exist_ok=True)

        print("=== [L2 stage1] matumc --manifest compiler/matum.toml -> bootstrap/l2_stage1 ===", flush=True)
        if _run([str(matumc), "--manifest", str(manifest), "-o", str(l2_s1)], run_env) != 0:
            _fail("L2 stage1 build failed")

        l2_s2 = s2_dir / "l2_stage2"
        l2_s3 = s3_dir / "l2_stage3"
        if _run([str(l2_s1), "--target=linux-x64", f"--asm-dialect={asm_dialect}", "--manifest", str(manifest), "-o", str(l2_s2)], run_env) != 0:
            _fail("L2 stage2 build failed")
        if _run([str(l2_s2), "--target=linux-x64", f"--asm-dialect={asm_dialect}", "--manifest", str(manifest), "-o", str(l2_s3)], run_env) != 0:
            _fail("L2 stage3 build failed")

        for mod_asm in sorted(s2_dir.glob("*.asm")):
            m3 = s3_dir / mod_asm.name
            if not m3.is_file():
                _fail(f"Missing L2 stage3 module asm: {mod_asm.name}")
            if _sha256(mod_asm) != _sha256(m3):
                _fail(f"L2 module {mod_asm.name} mismatch")

        b2, b3 = _sha256(l2_s2), _sha256(l2_s3)
        print(f"L2 l2_stage2 ELF64 SHA256: {b2}")
        print(f"L2 l2_stage3 ELF64 SHA256: {b3}")
        if b2 != b3:
            _fail("L2 binary fixed-point mismatch")
        print("L2 BOOTSTRAP FIXED-POINT OK")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Cross-platform Matum self-hosting bootstrap.")
    parser.add_argument("--mode", choices=("l1", "l2", "all"), default="l1", help="Bootstrap mode (default: l1).")
    parser.add_argument("--toolchain", choices=("tatum", "msvc"), default="tatum", help="Windows assembler/linker toolchain.")
    parser.add_argument("--asm-dialect", choices=("tatum", "nasm"), default="tatum", help="Linux asm dialect.")
    parser.add_argument("--out-dir", default="bootstrap", help="Output directory relative to repo root.")
    parser.add_argument("--debug", action="store_true", help="Build stage0 with debug preset instead of release.")
    parser.add_argument("--clean", action="store_true", help="Clean stage0 build directory before building.")
    parser.add_argument("--no-build", action="store_true", help="Skip stage0 build and reuse existing host matumc.")
    args = parser.parse_args(argv)

    local_cfg, cfg_err = ec.load_local_config(REPO_ROOT)
    if cfg_err:
        _fail(cfg_err)

    env = ec.sanitized_env()
    if IS_WIN:
        build_mod._setup_msvc_env(env)
        # Ensure sibling tatum/tatum-link are visible when invoking matumc / l2_stage*.exe
        tatum_exe, _ = ec.resolve_tatum(local_cfg=local_cfg, env=env, repo_root=REPO_ROOT)
        if tatum_exe:
            ec.prepend_path(env, str(Path(tatum_exe).parent))

    cfg = "debug" if args.debug else "release"
    if not args.no_build:
        print(f"\n[stage0] build host matumc ({cfg}) via tools/build.py", flush=True)
        cmd = [sys.executable, str(TOOLS_DIR / "build.py"), "-c", cfg]
        if args.clean:
            cmd.append("--clean")
        if _run(cmd, env) != 0:
            _fail("stage0 build failed")

    matumc = _resolve_host_compiler(cfg, local_cfg, env)
    boot_dir = REPO_ROOT / args.out_dir
    boot_dir.mkdir(parents=True, exist_ok=True)

    if IS_WIN:
        if args.mode in ("l2", "all"):
            _run_l2_windows(matumc, boot_dir, args.toolchain, env)
        if args.mode in ("l1", "all"):
            _run_l1_windows(matumc, boot_dir, args.toolchain, local_cfg, env)
    else:
        _run_linux(matumc, boot_dir, args.mode, args.asm_dialect, local_cfg, env)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
