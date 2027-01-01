#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Benchmark runner comparing Release C vs Release Matum for computing pi.

Algorithm: Midpoint Riemann sum of 4 / (1 + x^2) on [0, 1] with N = 100,000,000.

Usage:
    python benchmarks/pi/run.py
    python benchmarks/pi/run.py --runs 5 --warmup 1
    python benchmarks/pi/run.py --cc msvc     # or clang / gcc / auto
    python benchmarks/pi/run.py --keep        # keep compiled binaries in _out/
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parent.parent
OUT_DIR = HERE / "_out"
EXPECTED_PI = "3.141592653590"

VSWHERE = Path(
    r"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe"
)


def _find_vs_root() -> Path | None:
    if sys.platform != "win32" or not VSWHERE.is_file():
        return None
    proc = subprocess.run(
        [
            str(VSWHERE),
            "-latest",
            "-products",
            "*",
            "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
            "-property",
            "installationPath",
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    out = proc.stdout.strip()
    return Path(out.splitlines()[0].strip()) if out else None


def _msvc_env() -> dict[str, str] | None:
    vs_root = _find_vs_root()
    if vs_root is None:
        return None
    devshell = vs_root / "Common7" / "Tools" / "Launch-VsDevShell.ps1"
    if not devshell.is_file():
        return None
    shell = shutil.which("pwsh") or shutil.which("powershell")
    if not shell:
        return None
    cmd = (
        f"& '{devshell}' -Arch amd64 -HostArch amd64 -SkipAutomaticLocation *> $null; "
        "Get-ChildItem Env: | ForEach-Object { '{0}={1}' -f $_.Name, $_.Value }"
    )
    proc = subprocess.run(
        [shell, "-NoProfile", "-Command", cmd],
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        return None
    env = os.environ.copy()
    for line in proc.stdout.splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            env[k] = v
    return env


def _build_c(cc: str, out_exe: Path) -> str:
    src = HERE / "pi.c"
    if cc == "auto":
        if sys.platform == "win32":
            cc = "msvc" if _find_vs_root() is not None else "clang"
        else:
            cc = "clang" if shutil.which("clang") else "gcc"

    if cc == "msvc":
        env = _msvc_env()
        cl_exe = shutil.which("cl", path=env.get("PATH", "")) if env else None
        if env is None or not cl_exe:
            raise RuntimeError("MSVC cl.exe not found; pass --cc clang or --cc gcc")
        obj = OUT_DIR / "pi_c.obj"
        cmd = [
            cl_exe,
            "/nologo",
            "/O2",
            "/DNDEBUG",
            str(src),
            f"/Fo{obj}",
            f"/Fe{out_exe}",
        ]
        res = subprocess.run(cmd, env=env, capture_output=True, text=True, check=False)
        if res.returncode != 0:
            raise RuntimeError(f"MSVC build failed:\n{res.stdout}\n{res.stderr}")
        ver = subprocess.run(
            [cl_exe], env=env, capture_output=True, text=True, check=False
        )
        first = (ver.stderr or ver.stdout).splitlines()[0].strip()
        return f"C (MSVC /O2) [{first}]"

    compiler = shutil.which(cc)
    if not compiler:
        raise RuntimeError(f"C compiler '{cc}' not found on PATH")
    cmd = [compiler, "-O2", "-DNDEBUG", str(src), "-o", str(out_exe)]
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"{cc} build failed:\n{res.stdout}\n{res.stderr}")
    ver = subprocess.run([compiler, "--version"], capture_output=True, text=True, check=False)
    first = (ver.stdout or ver.stderr).splitlines()[0].strip()
    return f"C ({cc} -O2) [{first}]"


def _build_rust(out_exe: Path, opt_flag: str, label: str) -> str:
    rustc = shutil.which("rustc")
    if not rustc:
        raise RuntimeError("rustc not found on PATH")
    src = HERE / "pi.rs"
    cmd = [rustc, "-C", f"opt-level={opt_flag}", str(src), "-o", str(out_exe)]
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"{label} build failed:\n{res.stdout}\n{res.stderr}")
    ver = subprocess.run([rustc, "--version"], capture_output=True, text=True, check=False)
    first = (ver.stdout or ver.stderr).splitlines()[0].strip()
    return f"{label} [{first}]"


def _build_matum(matumc: Path, out_exe: Path, extra_args: list[str], label: str) -> str:
    src = HERE / "pi.mtm"
    cmd = [str(matumc), *extra_args, "-o", str(out_exe), str(src)]
    res = subprocess.run(cmd, cwd=REPO_ROOT, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"{label} build failed:\n{res.stdout}\n{res.stderr}")
    return label


def _normalize_pi(stdout: str) -> str:
    lines = [ln.strip() for ln in stdout.strip().splitlines() if ln.strip()]
    if len(lines) == 1:
        return lines[0]
    if len(lines) == 2 and re.fullmatch(r"\d+", lines[0]) and re.fullmatch(r"\d+", lines[1]):
        return f"{lines[0]}.{lines[1].zfill(12)}"
    return " | ".join(lines)


def _measure_cmd(cmd: list[str], label: str, warmup: int, runs: int) -> tuple[list[float], str]:
    output = ""
    for _ in range(warmup):
        res = subprocess.run(cmd, capture_output=True, text=True, check=False)
        if res.returncode != 0:
            raise RuntimeError(f"{label} failed during warmup: rc={res.returncode}\n{res.stderr}")
        output = _normalize_pi(res.stdout)

    times: list[float] = []
    for _ in range(runs):
        t0 = time.perf_counter()
        res = subprocess.run(cmd, capture_output=True, text=True, check=False)
        t1 = time.perf_counter()
        if res.returncode != 0:
            raise RuntimeError(f"{label} failed: rc={res.returncode}\n{res.stderr}")
        output = _normalize_pi(res.stdout)
        times.append(t1 - t0)
    return times, output


def _measure(exe: Path, warmup: int, runs: int) -> tuple[list[float], str]:
    return _measure_cmd([str(exe)], exe.name, warmup, runs)


def main() -> int:
    parser = argparse.ArgumentParser(description="Benchmark Release C vs Release Matum (pi)")
    parser.add_argument("--runs", type=int, default=5, help="Measured runs per binary (default: 5)")
    parser.add_argument("--warmup", type=int, default=1, help="Warmup runs per binary (default: 1)")
    parser.add_argument("--cc", choices=("auto", "msvc", "clang", "gcc"), default="auto")
    parser.add_argument("--keep", action="store_true", help="Keep compiled binaries in _out/")
    args = parser.parse_args()

    ext = ".exe" if sys.platform == "win32" else ""
    matumc = REPO_ROOT / "build" / "release" / f"matumc{ext}"
    if not matumc.is_file():
        print(
            f"Error: release compiler not found at {matumc}\n"
            "Build it first with: python tools/build.py -c release",
            file=sys.stderr,
        )
        return 1

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    targets: list[tuple[str, list[str]]] = []

    try:
        c_exe = OUT_DIR / f"pi_c{ext}"
        c_label = _build_c(args.cc, c_exe)
        targets.append((c_label, [str(c_exe)]))

        if shutil.which("rustc"):
            for opt_flag, suffix, label in (
                ("3", "_o3", "Rust (rustc -C opt-level=3)"),
                ("1", "_o1", "Rust (rustc -C opt-level=1)"),
                ("0", "_o0", "Rust (rustc -C opt-level=0)"),
            ):
                rs_exe = OUT_DIR / f"pi_rs{suffix}{ext}"
                try:
                    rs_label = _build_rust(rs_exe, opt_flag, label)
                    targets.append((rs_label, [str(rs_exe)]))
                except RuntimeError as exc:
                    print(f"[SKIP] {label}: {exc}", file=sys.stderr)

        mtm_exe = OUT_DIR / f"pi_matum{ext}"
        mtm_label = _build_matum(matumc, mtm_exe, [], "Matum (release matumc, default)")
        targets.append((mtm_label, [str(mtm_exe)]))

        for flag, label in (
            (["-O0"], "Matum (release matumc, -O0)"),
            (["-O1"], "Matum (release matumc, -O1)"),
            (["--ssa-codegen"], "Matum (release matumc, --ssa-codegen)"),
        ):
            opt_exe = OUT_DIR / f"pi_matum_{flag[0].lstrip('-').replace('-', '_')}{ext}"
            try:
                opt_label = _build_matum(matumc, opt_exe, flag, label)
                targets.append((opt_label, [str(opt_exe)]))
            except RuntimeError as exc:
                print(f"[SKIP] {flag[0]}: {exc}", file=sys.stderr)

        stage3 = REPO_ROOT / "bootstrap" / f"l2_stage3{ext}"
        if stage3.is_file():
            for flag, suffix, label in (
                ([], "", "Matum (bootstrap l2_stage3)"),
                (["-O0"], "_o0", "Matum (bootstrap l2_stage3, -O0)"),
                (["-O1"], "_o1", "Matum (bootstrap l2_stage3, -O1)"),
            ):
                s3_exe = OUT_DIR / f"pi_matum_stage3{suffix}{ext}"
                try:
                    s3_label = _build_matum(stage3, s3_exe, flag, label)
                    targets.append((s3_label, [str(s3_exe)]))
                except RuntimeError as exc:
                    print(f"[SKIP] {label}: {exc}", file=sys.stderr)

        py_script = HERE / "pi.py"
        if py_script.is_file():
            py_ver = f"{sys.version_info.major}.{sys.version_info.minor}.{sys.version_info.micro}"
            targets.append((f"Python ({py_ver}) [CPython {py_ver}: {sys.executable}]", [sys.executable, str(py_script)]))

        print(f"Algorithm : Midpoint Riemann sum, N = 100,000,000 (FP64)")
        print(f"Runs      : {args.runs} measured (warmup {args.warmup})")
        print(f"Expected  : {EXPECTED_PI}")
        print()

        results: list[tuple[str, float, float, float, float, str]] = []
        for label, cmd in targets:
            times, out = _measure_cmd(cmd, label, args.warmup, args.runs)
            med = statistics.median(times)
            mean = statistics.mean(times)
            mn = min(times)
            sd = statistics.stdev(times) if len(times) > 1 else 0.0
            results.append((label, med, mean, mn, sd, out))

        baseline = results[0][1]
        print(f"{'Target':<42} {'Median':>9} {'Mean':>9} {'Min':>9} {'Std':>8} {'Ratio':>8} {'Pi':>16}")
        print("-" * 107)
        for label, med, mean, mn, sd, out in results:
            ratio = med / baseline if baseline > 0 else 0.0
            ok = "OK" if out == EXPECTED_PI else "MISMATCH"
            short = label.split(" [", 1)[0]
            print(
                f"{short:<42} {med*1000:>7.2f}ms {mean*1000:>7.2f}ms {mn*1000:>7.2f}ms "
                f"{sd*1000:>6.2f}ms {ratio:>7.2f}x {out:>14} ({ok})"
            )

        print()
        for label, *_ in results:
            if " [" in label:
                print(f"Info: {label}")
        print(f"Info: Matum compiler: {matumc}")

        return 0 if all(r[5] == EXPECTED_PI for r in results) else 1
    finally:
        if not args.keep and OUT_DIR.exists():
            shutil.rmtree(OUT_DIR, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
