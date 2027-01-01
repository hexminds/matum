#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Parallel test suite orchestrator for Matum (Python 3 stdlib only).

Runs independent test suites concurrently in isolated child processes:
- All test suites live in tests/<cat>/test.py and are invoked directly via
  sys.executable in isolated child processes (distinct PID -> isolated _test_tmp).
- Auto-discovers matumc (build/, build/debug/, build/release/), sibling tatum,
  and src/lib MATUM_LIB_PATH so any AI/shell can run directly without manual env setup.

Examples:
    python tools/test.py                        # parallel full run (default)
    python tools/test.py --fast                 # skip slow suites (rom8086/x64_os/limits)
    python tools/test.py -c basics,arrays       # run selected suites
    python tools/test.py --report               # collect IR/AST/SSA dumps + HTML report
    python tools/test.py --compiler bootstrap/l2_stage3.exe
"""

from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import env_config as ec  # noqa: E402

REPO_ROOT = Path(__file__).resolve().parent.parent
TESTS_DIR = REPO_ROOT / "tests"
TESTS_SCRIPTS_DIR = TESTS_DIR / "scripts"
if str(TESTS_SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(TESTS_SCRIPTS_DIR))

import test_runner as tr  # noqa: E402

# Platform-specific or opt-in suites excluded from default discovery (run via -c <name>)
NON_DEFAULT_SUITES = {"bootstrap_linux", "compiler_pkg"}

FAST_SKIP_SUITES = {"rom8086", "x64_os", "limits", "compiler_pkg"}

# Longest-Processing-Time-first scheduling hints to avoid tail latency
HEAVY_SUITES_PRIORITY = {
    "compiler_pkg": 100,
    "ir_ssa": 98,
    "datatypes": 95,
    "generics": 90,
    "limits": 85,
    "abi": 82,
    "std_sys": 81,
    "os_primitives": 80,
    "memory": 75,
    "modules": 70,
    "functions": 65,
    "allocator": 60,
    "borrow_xor": 58,
    "class": 55,
    "arrays": 50,
    "freestanding": 45,
    "resolve": 40,
    "depspec": 35,
    "basics": 30,
}


def find_compiler(explicit: str, local_cfg: dict) -> Path:
    comp, _ = ec.resolve_compiler(explicit=explicit, local_cfg=local_cfg, repo_root=REPO_ROOT)
    if not comp:
        print(
            "matumc not found. Build first: python tools/build.py "
            "(run `python tools/doctor.py` to diagnose)",
            file=sys.stderr,
        )
        sys.exit(1)
    return comp


def prepare_env(compiler: Path, report: bool, local_cfg: dict) -> tuple[dict[str, str], str]:
    env = ec.sanitized_env()
    env["MATUM_COMPILER"] = str(compiler)
    env["MATUM_TEST_NO_REPORT"] = "" if report else "1"
    # 宿主能力表（MAC-03）：套件读取 `MATUM_HOST_CAPS`；run_suite 再叠加套件
    # meta.json 的可选 `"host_caps": {...}` 覆写。
    env[tr.HOST_CAPS_ENV] = json.dumps(tr.detect_host_caps(), ensure_ascii=False)

    # Ensure MATUM_LIB_PATH includes src/lib (deduplicated)
    lib_dir = str(REPO_ROOT / "src" / "lib")
    sep = ";" if sys.platform == "win32" else ":"
    cur_lib = env.get("MATUM_LIB_PATH", "")
    parts = [p for p in cur_lib.split(sep) if p]
    if lib_dir not in parts:
        parts.insert(0, lib_dir)
    env["MATUM_LIB_PATH"] = sep.join(parts)

    tatum, tatum_src = ec.resolve_tatum(local_cfg=local_cfg, env=env, repo_root=REPO_ROOT)
    if tatum:
        ec.prepend_path(env, str(Path(tatum).parent))
        env.setdefault("MATUM_TATUM", tatum)
    tlink, _ = ec.resolve_tatum_link(tatum, local_cfg=local_cfg, env=env, repo_root=REPO_ROOT)
    if tlink:
        env.setdefault("MATUM_TATUM_LINK", tlink)
    nasm, _ = ec.resolve_nasm(local_cfg=local_cfg, env=env, repo_root=REPO_ROOT)
    if nasm:
        env.setdefault("MATUM_NASM", nasm)
    bochs, _ = ec.resolve_bochs(local_cfg=local_cfg, env=env, repo_root=REPO_ROOT)
    if bochs:
        env.setdefault("MATUM_BOCHS", bochs)

    # Ensure MSVC LIB / link.exe available on Windows (needed by extern_let and msvc fallback)
    if sys.platform == "win32":
        path_val = env.get(ec.get_path_key(env), "")
        if not env.get("LIB") or not shutil.which("link.exe", path=path_val):
            try:
                import build as _build_mod

                _build_mod._setup_msvc_env(env)
            except Exception:
                pass

    tatum_info = f"{tatum} ({tatum_src})" if tatum else "not found"
    return env, tatum_info


def read_meta(cat_dir: Path) -> dict | None:
    meta_file = cat_dir / "meta.json"
    if not meta_file.is_file():
        return None
    try:
        return json.loads(meta_file.read_text(encoding="utf-8"))
    except Exception:
        return None


def discover_suites(
    categories: list[str],
    fast: bool,
    skip_rom8086: bool,
    include_bootstrap: bool = False,
) -> list[Path]:
    if categories:
        dirs = []
        for cat in categories:
            d = TESTS_DIR / cat
            if not (d / "test.py").is_file():
                print(f"Category '{cat}' not found under {TESTS_DIR}", file=sys.stderr)
                sys.exit(1)
            dirs.append(d)
        return dirs

    dirs = []
    for entry in sorted(TESTS_DIR.iterdir(), key=lambda p: p.name):
        if not entry.is_dir():
            continue
        if entry.name in ("scripts", "test_reports", "_test_tmp"):
            continue
        if entry.name in NON_DEFAULT_SUITES:
            if not (include_bootstrap and entry.name == "compiler_pkg"):
                continue
        if not (entry / "test.py").is_file():
            continue
        if skip_rom8086 and entry.name == "rom8086":
            continue
        if fast and entry.name in FAST_SKIP_SUITES:
            continue
        dirs.append(entry)
    return dirs


def _no_window_kwargs() -> dict:
    if os.name != "nt":
        return {}
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = subprocess.SW_HIDE
    return {
        "startupinfo": si,
        "creationflags": getattr(subprocess, "CREATE_NO_WINDOW", 0x08000000),
    }


def _extract_json_line(output: str) -> tuple[dict | None, list[str]]:
    json_payload = None
    display_lines = []
    for line in output.splitlines():
        if line.startswith("MATUM_TEST_JSON:"):
            raw = line[len("MATUM_TEST_JSON:") :].strip()
            try:
                json_payload = json.loads(raw)
            except Exception:
                pass
        else:
            display_lines.append(line)
    return json_payload, display_lines


def run_suite(
    cat_dir: Path,
    compiler: Path,
    base_env: dict[str, str],
    report: bool,
) -> dict:
    cat = cat_dir.name
    t0 = time.monotonic()
    env = base_env.copy()
    meta = read_meta(cat_dir)
    if isinstance(meta, dict) and isinstance(meta.get("host_caps"), dict):
        base_caps = tr.detect_host_caps()
        try:
            base_caps = json.loads(env.get(tr.HOST_CAPS_ENV) or "{}")
        except Exception:
            pass
        effective = tr.apply_host_caps_override(base_caps, meta["host_caps"])
        env[tr.HOST_CAPS_ENV] = json.dumps(effective, ensure_ascii=False)

    cmd = [sys.executable, str(cat_dir / "test.py")]

    proc = subprocess.run(
        cmd,
        cwd=str(REPO_ROOT),
        env=env,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        **_no_window_kwargs(),
    )
    dur = time.monotonic() - t0
    merged = (proc.stdout or "") + (
        ("\n" + proc.stderr) if proc.stderr else ""
    )
    payload, display_lines = _extract_json_line(merged)

    if payload is None:
        return {
            "category": cat,
            "passed": 0,
            "failed": 1,
            "total": 1,
            "duration": dur,
            "results": [
                {
                    "Name": f"{cat}/harness",
                    "Type": "harness",
                    "Expected": "MATUM_TEST_JSON",
                    "Actual": f"no JSON output (exit={proc.returncode})",
                    "Status": "FAIL",
                    "Duration": round(dur * 1000),
                    "Category": cat,
                }
            ],
            "output": "\n".join(display_lines),
        }

    results = payload.get("Results") or []
    if isinstance(results, dict):
        results = [results]
    for row in results:
        if isinstance(row, dict):
            row["Category"] = cat

    passed = int(payload.get("Passed", 0))
    failed = int(payload.get("Failed", 0))
    return {
        "category": cat,
        "passed": passed,
        "failed": failed,
        "total": passed + failed,
        "duration": dur,
        "results": results,
        "output": "\n".join(display_lines),
    }


def write_reports(suite_outputs: list[dict], metas: dict[str, dict | None]) -> None:
    report_dir = TESTS_DIR / "test_reports"
    report_dir.mkdir(parents=True, exist_ok=True)
    json_path = report_dir / "results.json"
    html_path = report_dir / "report.html"

    total_passed = sum(s["passed"] for s in suite_outputs)
    total_failed = sum(s["failed"] for s in suite_outputs)
    all_details = []
    cat_metas = []

    for s in suite_outputs:
        cat = s["category"]
        all_details.extend(s["results"])
        meta = metas.get(cat)
        if meta:
            loc = meta.get("zh-Hans-CN") or meta
            en = meta.get("en") or {}
            cat_metas.append(
                {
                    "id": cat,
                    "name": loc.get("name") or cat,
                    "name_en": en.get("name") or cat,
                    "description": loc.get("description") or "",
                    "description_en": en.get("description") or "",
                    "order": int(meta.get("order") or 99),
                }
            )

    obj = {
        "date": time.strftime("%Y-%m-%d %H:%M:%S"),
        "total": total_passed + total_failed,
        "passed": total_passed,
        "failed": total_failed,
        "categories": cat_metas,
        "results": all_details,
    }
    json_path.write_text(json.dumps(obj, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Results JSON: {json_path}")

    node = shutil.which("node")
    if node:
        subprocess.run(
            [node, str(TESTS_DIR / "scripts" / "gen_html.js")],
            cwd=str(REPO_ROOT),
            check=False,
        )
        print(f"Report HTML: {html_path}")


def main(argv: list[str] | None = None) -> int:
    default_jobs = min(6, max(1, os.cpu_count() or 4))
    parser = argparse.ArgumentParser(
        description="Parallel test suite orchestrator for Matum."
    )
    parser.add_argument(
        "-c",
        "--category",
        default="",
        help="Comma-separated suite names to run (default: all).",
    )
    parser.add_argument(
        "--compiler",
        default="",
        help="Path to compiler executable (default: newest build/matumc.exe).",
    )
    parser.add_argument(
        "-j",
        "--jobs",
        type=int,
        default=default_jobs,
        help=f"Parallel suite workers (default: {default_jobs}).",
    )
    parser.add_argument(
        "--fast",
        action="store_true",
        help="Skip slow suites (rom8086, x64_os, limits) for quick iteration.",
    )
    parser.add_argument(
        "--skip-rom8086",
        action="store_true",
        help="Skip rom8086 suite.",
    )
    parser.add_argument(
        "--report",
        action="store_true",
        help="Collect IR/AST/SSA dumps and generate results.json + report.html.",
    )
    parser.add_argument(
        "-v",
        "--verbose",
        action="store_true",
        help="Print full per-suite stdout even when passing.",
    )
    parser.add_argument(
        "--include-bootstrap",
        action="store_true",
        help="Include compiler_pkg suite in default discovery (used by verify.py --bootstrap).",
    )
    args = parser.parse_args(argv)

    local_cfg, cfg_err = ec.load_local_config(REPO_ROOT)
    if cfg_err:
        print(f"[warn] {cfg_err}", file=sys.stderr)

    compiler = find_compiler(args.compiler, local_cfg)
    categories = [c.strip() for c in args.category.split(",") if c.strip()]
    suite_dirs = discover_suites(
        categories, args.fast, args.skip_rom8086, args.include_bootstrap
    )
    if not suite_dirs:
        print(f"No test suites found under {TESTS_DIR}")
        return 0

    env, tatum_info = prepare_env(compiler, args.report, local_cfg)
    cfg_jobs = int(local_cfg.get("jobs") or 0) if isinstance(local_cfg.get("jobs"), int) else 0
    req_jobs = args.jobs if args.jobs > 0 else (cfg_jobs or default_jobs)
    jobs = max(1, min(req_jobs, len(suite_dirs)))

    report_tag = "on" if args.report else "off"
    print(f"Compiler: {compiler}")
    print(f"Tatum   : {tatum_info}")
    print(f"Suites  : {len(suite_dirs)} | Workers: {jobs} | Report: {report_tag}")
    if args.fast:
        print(
            f"[INFO] fast mode: skipping slow suites ({', '.join(sorted(FAST_SKIP_SUITES))}); "
            "run `python tools/verify.py` before closing out."
        )
    elif not categories and not args.include_bootstrap:
        print(
            "[INFO] compiler_pkg is excluded from default runs; pass --include-bootstrap, "
            "`-c compiler_pkg`, or run `python tools/verify.py --bootstrap`."
        )
    # L1 stage1 只在 Windows（bootstrap/stage1.exe）与 Linux（bootstrap/stage1）产出；
    # macOS 尚无 L1 自举（bootstrap.py --mode l1 明确不支持），不打告警。
    stage1_name = "stage1.exe" if os.name == "nt" else "stage1"
    if sys.platform != "darwin" and not (REPO_ROOT / "bootstrap" / stage1_name).is_file():
        print(
            f"[WARN] bootstrap/{stage1_name} not found: bootstrap suite will skip stage1."
        )
    print("")

    metas = {d.name: read_meta(d) for d in suite_dirs}
    # Schedule heaviest suites first to minimize tail wait time
    scheduled = sorted(
        suite_dirs,
        key=lambda d: (-HEAVY_SUITES_PRIORITY.get(d.name, 0), d.name),
    )

    t_start = time.monotonic()
    results_by_cat: dict[str, dict] = {}
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        fut_map = {
            pool.submit(run_suite, d, compiler, env, args.report): d
            for d in scheduled
        }
        for fut in as_completed(fut_map):
            res = fut.result()
            cat = res["category"]
            results_by_cat[cat] = res
            mark = "PASS" if res["failed"] == 0 else "FAIL"
            counts = f"{res['passed']}/{res['total']}"
            print(
                f"[{mark}] {cat:<18s} {counts:>7s}  ({res['duration']:5.1f}s)",
                flush=True,
            )
            if res["failed"] > 0 or args.verbose:
                for line in res["output"].splitlines():
                    if line.strip():
                        print(f"       {line}", flush=True)

    wall = time.monotonic() - t_start
    ordered = [results_by_cat[d.name] for d in sorted(suite_dirs, key=lambda p: p.name)]
    total_passed = sum(s["passed"] for s in ordered)
    total_failed = sum(s["failed"] for s in ordered)
    total_sum = sum(s["duration"] for s in ordered)
    grand = total_passed + total_failed
    failed_suites = [s for s in ordered if s["failed"] > 0]

    print("")
    if failed_suites:
        print("-" * 60)
        print("Failed suites:")
        for s in failed_suites:
            print(
                f"  [FAIL] {s['category']} ({s['failed']} failed, "
                f"{s['passed']}/{s['total']}, {s['duration']:.1f}s)"
            )
    print("-" * 60)
    suite_word = "suite" if len(ordered) == 1 else "suites"
    print(
        f"Summary: {len(ordered)} {suite_word} | "
        f"{total_passed}/{grand} passed | {total_failed} failed | "
        f"wall {wall:.1f}s (sum {total_sum:.1f}s)"
    )

    if args.report:
        write_reports(ordered, metas)

    if total_failed > 0:
        print("RESULT: FAIL")
        return 1
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
