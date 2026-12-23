#!/usr/bin/env python3
"""Cross-platform build and test entry point for matum (Windows / Linux / macOS).

Mirrors tatum's `tools/build.py`: uses only the Python 3 standard library and
drives the Ninja single-config presets defined in `CMakePresets.json`
(`debug` -> `build/debug`, `release` -> `build/release`).

On Windows, automatically discovers Visual Studio via `vswhere.exe` and loads
`Launch-VsDevShell.ps1` so `cmake --preset` always uses MSVC `cl.exe` instead
of silently falling back to `clang` on `PATH`.

Examples:
    python tools/build.py                    # Debug full build (default)
    python tools/build.py -c release         # Release full build
    python tools/build.py -c both            # Build debug and release
    python tools/build.py -c release --test  # Build release + run test suite
    python tools/build.py --clean            # Remove target build dir first
    python tools/build.py -j 8 -d build-dev  # Override jobs and build dir
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
VSWHERE = Path(
    r"C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe"
)
PROXY_VARS = ("http_proxy", "https_proxy", "HTTP_PROXY", "HTTPS_PROXY", "PYTHONPATH")


def _clean_env(jobs: int) -> dict[str, str]:
    env = os.environ.copy()
    for key in PROXY_VARS:
        env.pop(key, None)
    env["CMAKE_BUILD_PARALLEL_LEVEL"] = str(jobs)
    return env


def _get_path(env: dict[str, str]) -> str:
    for key in ("PATH", "Path"):
        if key in env:
            return env[key]
    return ""


def _set_path(env: dict[str, str], value: str) -> None:
    if sys.platform == "win32":
        for key in list(env.keys()):
            if key.lower() == "path" and key != "PATH":
                del env[key]
    env["PATH"] = value


def _vs_install_path() -> Path | None:
    if sys.platform != "win32" or not VSWHERE.is_file():
        return None
    queries = [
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
        [
            str(VSWHERE),
            "-latest",
            "-products",
            "*",
            "-property",
            "installationPath",
        ],
    ]
    for cmd in queries:
        try:
            proc = subprocess.run(
                cmd,
                capture_output=True,
                text=True,
                stdin=subprocess.DEVNULL,
                check=False,
            )
        except OSError:
            continue
        out = proc.stdout.strip()
        if out:
            return Path(out.splitlines()[0].strip())
    return None


def _find_tool(name: str, env: dict[str, str]) -> str:
    found = shutil.which(name, path=_get_path(env))
    if found:
        return found

    if sys.platform == "win32":
        vs_root = _vs_install_path()
        if vs_root is not None:
            candidate = (
                vs_root
                / "Common7"
                / "IDE"
                / "CommonExtensions"
                / "Microsoft"
                / "CMake"
                / "CMake"
                / "bin"
                / f"{name}.exe"
            )
            if candidate.is_file():
                return str(candidate)

    print(
        f"Error: '{name}' not found on PATH or inside Visual Studio installation.\n"
        "See docs/09-operations.md for setup details.",
        file=sys.stderr,
    )
    sys.exit(1)


def _ensure_ninja(env: dict[str, str]) -> None:
    path = _get_path(env)
    if shutil.which("ninja", path=path):
        return

    if sys.platform == "win32":
        vs_root = _vs_install_path()
        if vs_root is not None:
            ninja = (
                vs_root
                / "Common7"
                / "IDE"
                / "CommonExtensions"
                / "Microsoft"
                / "CMake"
                / "Ninja"
                / "ninja.exe"
            )
            if ninja.is_file():
                _set_path(env, f"{ninja.parent}{os.pathsep}{path}")
                return

    print(
        "Error: 'ninja' not found. Ninja single-config presets require ninja on PATH "
        "(or bundled with Visual Studio).",
        file=sys.stderr,
    )
    sys.exit(1)


def _setup_msvc_env(env: dict[str, str]) -> None:
    """Load MSVC + Windows SDK environment on Windows via Launch-VsDevShell.ps1.

    Without this, `cmake --preset` can silently fall back to `clang` on `PATH`
    instead of MSVC `cl.exe`.
    """
    if sys.platform != "win32":
        return
    if shutil.which("cl", path=_get_path(env)):
        return

    vs_root = _vs_install_path()
    if vs_root is None:
        return
    devshell = vs_root / "Common7" / "Tools" / "Launch-VsDevShell.ps1"
    if not devshell.is_file():
        return

    powershell = shutil.which("pwsh") or shutil.which("powershell.exe")
    if not powershell:
        print(
            "Error: cannot find pwsh/powershell.exe to load Launch-VsDevShell.ps1.",
            file=sys.stderr,
        )
        sys.exit(1)

    ps_script = (
        f"& '{devshell}' -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null; "
        "[Console]::OutputEncoding = [System.Text.Encoding]::UTF8; "
        "Get-ChildItem env: | ForEach-Object { [Console]::WriteLine($_.Name + '=' + $_.Value) }"
    )
    proc = subprocess.run(
        [powershell, "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps_script],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        stdin=subprocess.DEVNULL,
        check=False,
    )
    if proc.returncode != 0:
        print(
            f"Error: Launch-VsDevShell.ps1 failed (rc={proc.returncode}).\n{proc.stderr}",
            file=sys.stderr,
        )
        sys.exit(proc.returncode or 1)

    for raw_line in proc.stdout.splitlines():
        if "=" not in raw_line:
            continue
        key, value = raw_line.split("=", 1)
        if not key:
            continue
        if key.lower() == "path":
            _set_path(env, value)
        elif key not in PROXY_VARS:
            env[key] = value

    if not shutil.which("cl", path=_get_path(env)):
        print(
            "Error: 'cl.exe' still not found after running Launch-VsDevShell.ps1.",
            file=sys.stderr,
        )
        sys.exit(1)


def _run(cmd: list[str], env: dict[str, str]) -> None:
    proc = subprocess.run(
        cmd, cwd=REPO_ROOT, env=env, stdin=subprocess.DEVNULL, check=False
    )
    if proc.returncode != 0:
        sys.exit(proc.returncode)


def _build_and_test(
    cfg: str,
    args: argparse.Namespace,
    env: dict[str, str],
    cmake: str,
) -> None:
    build_dir = args.dir or f"build/{cfg}"
    build_path = REPO_ROOT / build_dir
    cache = build_path / "CMakeCache.txt"

    if args.clean and build_path.exists():
        print(f"==> Cleaning {build_dir}")
        shutil.rmtree(build_path)

    if args.dir:
        if not cache.is_file():
            build_type = cfg.capitalize()
            print(
                f"==> Configuring {build_dir} "
                f"(-G Ninja -DCMAKE_BUILD_TYPE={build_type})"
            )
            _run(
                [
                    cmake,
                    "-S",
                    str(REPO_ROOT),
                    "-B",
                    build_dir,
                    "-G",
                    "Ninja",
                    f"-DCMAKE_BUILD_TYPE={build_type}",
                ],
                env,
            )
        build_args = [cmake, "--build", build_dir]
    else:
        if not cache.is_file():
            print(f"==> Configuring preset {cfg} (cmake --preset {cfg})")
            _run([cmake, "--preset", cfg], env)
        build_args = [cmake, "--build", "--preset", cfg]

    if args.target:
        build_args.extend(["--target", args.target])

    print(f"==> {' '.join(build_args[1:])}  [parallel={args.jobs}]")
    t0 = time.monotonic()
    _run(build_args, env)
    elapsed = int(time.monotonic() - t0)
    exe_name = "matumc.exe" if sys.platform == "win32" else "matumc"
    compiler_path = build_path / exe_name
    print(f"<== {cfg} build finished in {elapsed}s: {compiler_path}")

    if args.test:
        if sys.platform == "win32":
            powershell = shutil.which("pwsh") or shutil.which("powershell.exe")
            if not powershell:
                print("Error: pwsh/powershell.exe not found for test.ps1.", file=sys.stderr)
                sys.exit(1)
            test_cmd = [
                powershell,
                "-NoProfile",
                "-ExecutionPolicy",
                "Bypass",
                "-File",
                str(REPO_ROOT / "test.ps1"),
                "-Compiler",
                str(compiler_path),
            ]
            print(f"==> test.ps1 -Compiler {compiler_path}")
            t1 = time.monotonic()
            _run(test_cmd, env)
            print(f"<== {cfg} tests finished in {int(time.monotonic() - t1)}s")
        else:
            print(
                f"Note: --test on {sys.platform} is not wired yet; built {compiler_path}",
                file=sys.stderr,
            )


def main(argv: list[str] | None = None) -> int:
    default_jobs = int(os.environ.get("CMAKE_BUILD_PARALLEL_LEVEL", "6"))

    parser = argparse.ArgumentParser(
        description=(
            "Cross-platform build and test entry point for matum "
            "(Ninja single-config presets)."
        ),
    )
    parser.add_argument(
        "-c",
        "--config",
        choices=("debug", "release", "both"),
        default="debug",
        help="Build configuration preset (default: debug).",
    )
    parser.add_argument(
        "-t",
        "--target",
        default="",
        help="CMake build target name (default: all).",
    )
    parser.add_argument(
        "-j",
        "--jobs",
        type=int,
        default=default_jobs,
        help="CMake build parallelism (default: CMAKE_BUILD_PARALLEL_LEVEL or 6).",
    )
    parser.add_argument(
        "-d",
        "--dir",
        default="",
        help="Override build directory (default: build/<config>).",
    )
    parser.add_argument(
        "--clean",
        action="store_true",
        help="Remove the target build directory before configuring and building.",
    )
    parser.add_argument(
        "--test",
        action="store_true",
        help="Run test.ps1 after building each configuration (Windows).",
    )
    args = parser.parse_args(argv)

    if args.dir and args.config == "both":
        print(
            "Error: '-c both' cannot be combined with '-d' under Ninja single-config.",
            file=sys.stderr,
        )
        return 2

    configs = ("debug", "release") if args.config == "both" else (args.config,)
    env = _clean_env(args.jobs)
    _ensure_ninja(env)
    _setup_msvc_env(env)
    cmake = _find_tool("cmake", env)

    for cfg in configs:
        _build_and_test(cfg, args, env, cmake)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
