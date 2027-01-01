#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Environment diagnostics tool for Matum (`python tools/doctor.py`).

Checks required and optional developer tools, detects known environment hazards
(duplicate-case proxy vars, stale tatum COFF64 long-symbol bug, missing git hooks),
and prints actionable remediation commands.
"""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import env_config as ec  # noqa: E402


def _run_first_line(cmd: list[str], env: dict[str, str] | None = None) -> tuple[int, str]:
    kwargs = {}
    if os.name == "nt":
        si = subprocess.STARTUPINFO()
        si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        si.wShowWindow = subprocess.SW_HIDE
        kwargs = {
            "startupinfo": si,
            "creationflags": getattr(subprocess, "CREATE_NO_WINDOW", 0x08000000),
        }
    try:
        p = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            env=env,
            timeout=10,
            **kwargs,
        )
        out = ((p.stdout or "") + "\n" + (p.stderr or "")).strip().splitlines()
        return p.returncode, (out[0].strip() if out else "")
    except Exception as exc:
        return -1, str(exc)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Diagnose Matum development environment.")
    parser.add_argument("--json", action="store_true", help="Emit machine-readable JSON.")
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Exit non-zero on warnings as well as failures.",
    )
    args = parser.parse_args(argv)

    checks: list[dict] = []

    def add(name: str, level: str, required: bool, detail: str, fix: str = "") -> None:
        checks.append(
            {
                "name": name,
                "status": level,  # OK | WARN | FAIL
                "required": required,
                "detail": detail,
                "fix": fix,
            }
        )

    # 1. Python
    py_ver = platform.python_version()
    py_ok = sys.version_info >= (3, 10)
    add(
        "python",
        "OK" if py_ok else "FAIL",
        True,
        f"{py_ver} ({sys.executable})",
        "" if py_ok else "Install Python 3.10+ (see docs/process/build-environment-requirements.md §2)",
    )

    # 2. Local config (.matum.local.json)
    local_cfg, cfg_err = ec.load_local_config()
    if cfg_err:
        add("local_config", "WARN", False, cfg_err, "Fix JSON syntax in .matum.local.json")
    elif local_cfg:
        add("local_config", "OK", False, ".matum.local.json loaded")
    else:
        add(
            "local_config",
            "OK",
            False,
            "not set (optional; copy .matum.local.example.json to override tool paths)",
        )

    # 3. Duplicate-case env vars hazard (MSBuild MSB6001)
    dups = ec.detect_duplicate_case_env()
    if dups:
        add(
            "env_duplicate_case",
            "WARN",
            False,
            f"host env has duplicate-case keys: {dups} (tools/*.py auto-sanitizes, but raw MSBuild may fail)",
            "Prefer `python tools/build.py` or clean duplicate proxy vars from host env",
        )
    else:
        add("env_duplicate_case", "OK", False, "no duplicate-case environment variables")

    # 4. Git & hooksPath
    git_exe = shutil.which("git")
    if not git_exe:
        add("git", "FAIL", True, "git not found on PATH", "Install Git")
    else:
        rc, hooks = _run_first_line([git_exe, "-C", str(ec.REPO_ROOT), "config", "--get", "core.hooksPath"])
        if rc == 0 and hooks == ".githooks":
            add("git_hooks", "OK", True, "core.hooksPath = .githooks")
        else:
            add(
                "git_hooks",
                "WARN",
                False,
                f"core.hooksPath = '{hooks or '(unset)'}' (expected '.githooks')",
                "python tools/setup_hooks.py",
            )

    # Prepare sanitized env + MSVC auto-probe on Windows
    clean_env = ec.sanitized_env()
    if sys.platform == "win32":
        try:
            import build as _build_mod

            _build_mod._ensure_ninja(clean_env)
            _build_mod._setup_msvc_env(clean_env)
        except Exception:
            pass

    path_val = clean_env.get(ec.get_path_key(clean_env), "")

    # 5. CMake & Ninja
    cmake = shutil.which("cmake", path=path_val)
    if cmake:
        _, ver = _run_first_line([cmake, "--version"], env=clean_env)
        add("cmake", "OK", True, f"{ver} ({cmake})")
    else:
        add("cmake", "FAIL", True, "cmake not found", "Install CMake >= 3.21")

    ninja = shutil.which("ninja", path=path_val)
    if ninja:
        _, ver = _run_first_line([ninja, "--version"], env=clean_env)
        add("ninja", "OK", False, f"v{ver} ({ninja})")
    else:
        add("ninja", "WARN", False, "ninja not found", "Install Ninja or VS CMake tools")

    # 6. C compiler toolchain
    if sys.platform == "win32":
        cl = shutil.which("cl.exe", path=path_val)
        link = shutil.which("link.exe", path=path_val)
        rc_exe = shutil.which("rc.exe", path=path_val)
        if cl and link and rc_exe and clean_env.get("LIB"):
            add("msvc_sdk", "OK", True, f"cl={cl}")
        else:
            missing = [n for n, v in (("cl", cl), ("link", link), ("rc", rc_exe), ("LIB", clean_env.get("LIB"))) if not v]
            add(
                "msvc_sdk",
                "FAIL",
                True,
                f"incomplete MSVC/SDK env (missing: {', '.join(missing)})",
                "Install Visual Studio C++ workload + Windows 10/11 SDK",
            )
    else:
        cc = shutil.which("gcc", path=path_val) or shutil.which("clang", path=path_val)
        if cc:
            _, ver = _run_first_line([cc, "--version"], env=clean_env)
            add("c_compiler", "OK", True, f"{ver} ({cc})")
        else:
            add("c_compiler", "FAIL", True, "neither gcc nor clang found", "Install gcc or clang")

    # 7. matumc artifact
    comp, comp_src = ec.resolve_compiler(local_cfg=local_cfg, env=clean_env)
    if comp:
        add("matumc", "OK", False, f"{comp} (via {comp_src})")
    else:
        add("matumc", "WARN", False, "not built yet", "python tools/build.py")

    # 8. tatum & tatum-link (+ COFF64 long-symbol probe on Windows)
    tatum, tatum_src = ec.resolve_tatum(local_cfg=local_cfg, env=clean_env)
    if tatum:
        _, tver = _run_first_line([tatum, "--version"], env=clean_env)
        add("tatum", "OK", True, f"{tatum} (via {tatum_src}; {tver or 'ok'})")
        if sys.platform == "win32":
            ok_long, msg_long = ec.probe_tatum_long_names(tatum)
            add(
                "tatum_coff64_long_names",
                "OK" if ok_long else "WARN",
                False,
                msg_long,
                "" if ok_long else "Rebuild ../tatum release binary (>= 6522c142) or point .matum.local.json `tatum` to updated build",
            )
    else:
        add(
            "tatum",
            "FAIL",
            True,
            "tatum not found",
            "Build ../tatum, add to PATH, or set `tatum` in .matum.local.json",
        )

    tlink, tlink_src = ec.resolve_tatum_link(tatum, local_cfg=local_cfg, env=clean_env)
    if tlink:
        add("tatum_link", "OK", True, f"{tlink} (via {tlink_src})")
    else:
        add(
            "tatum_link",
            "FAIL",
            True,
            "tatum-link not found",
            "Build ../tatum, add to PATH, or set `tatum_link` in .matum.local.json",
        )

    # 9. Optional tools: nasm, bochs, node
    nasm, nasm_src = ec.resolve_nasm(local_cfg=local_cfg, env=clean_env)
    add(
        "nasm",
        "OK" if nasm else "WARN",
        False,
        f"{nasm} (via {nasm_src})" if nasm else "not found (optional: rom8086 suite will skip)",
        "" if nasm else "Install NASM or set `nasm` in .matum.local.json",
    )

    bochs, bochs_src = ec.resolve_bochs(local_cfg=local_cfg, env=clean_env)
    add(
        "bochs",
        "OK" if bochs else "WARN",
        False,
        f"{bochs} (via {bochs_src})" if bochs else "not found (optional: rom8086/x64_os suites will skip)",
        "" if bochs else "Install Bochs 3.1 or set `bochs` in .matum.local.json",
    )

    node = shutil.which("node", path=path_val)
    add(
        "node",
        "OK" if node else "WARN",
        False,
        f"{node}" if node else "not found (optional: only needed for --report HTML generation)",
        "" if node else "Install Node.js >= 18",
    )

    fails = [c for c in checks if c["status"] == "FAIL"]
    warns = [c for c in checks if c["status"] == "WARN"]

    if args.json:
        print(
            json.dumps(
                {
                    "ok": len(fails) == 0 and (not args.strict or len(warns) == 0),
                    "fails": len(fails),
                    "warns": len(warns),
                    "checks": checks,
                },
                ensure_ascii=False,
                indent=2,
            )
        )
    else:
        print("Matum Environment Doctor")
        print("=" * 60)
        for c in checks:
            tag = f"[{c['status']:4s}]"
            req = "required" if c["required"] else "optional"
            print(f"  {tag} {c['name']:<24s} ({req})  {c['detail']}")
            if c["fix"]:
                print(f"         fix: {c['fix']}")
        print("=" * 60)
        print(f"Summary: {len(checks) - len(fails) - len(warns)} OK, {len(warns)} WARN, {len(fails)} FAIL")

    if fails or (args.strict and warns):
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())