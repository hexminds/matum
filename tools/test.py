#!/usr/bin/env python3
"""Parallel test suite orchestrator for Matum (Python 3 stdlib only).

Runs independent test suites concurrently in isolated child processes:
- Pure-Python suites (rom8086, x64_os, freestanding, os_primitives, extern_let,
  unsafe, checksum) are invoked directly with sys.executable (no PowerShell hop).
- PowerShell suites are invoked via pwsh (or Windows PowerShell 5.1 fallback)
  with each suite in its own process (distinct PID -> isolated _test_tmp).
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

REPO_ROOT = Path(__file__).resolve().parent.parent
TESTS_DIR = REPO_ROOT / "tests"

# Suites whose primary test logic lives directly in tests/<cat>/test.py
PYTHON_SUITES = {
    "checksum",
    "extern_let",
    "freestanding",
    "os_primitives",
    "rom8086",
    "unsafe",
    "x64_os",
}

FAST_SKIP_SUITES = {"rom8086", "x64_os", "limits", "compiler_pkg"}

# Longest-Processing-Time-first scheduling hints to avoid tail latency
HEAVY_SUITES_PRIORITY = {
    "compiler_pkg": 100,
    "datatypes": 95,
    "generics": 90,
    "limits": 85,
    "os_primitives": 80,
    "memory": 75,
    "modules": 70,
    "functions": 65,
    "allocator": 60,
    "class": 55,
    "arrays": 50,
    "freestanding": 45,
    "resolve": 40,
    "depspec": 35,
    "basics": 30,
}


def find_compiler(explicit: str) -> Path:
    if explicit:
        p = Path(explicit)
        if not p.is_absolute():
            p = REPO_ROOT / p
        if not p.is_file():
            print(f"Specified compiler not found: {p}", file=sys.stderr)
            sys.exit(1)
        return p.resolve()

    cands = []
    rel_list = (
        "build/matumc.exe",
        "build/debug/matumc.exe",
        "build/release/matumc.exe",
        "build/Debug/matumc.exe",
        "build/Release/matumc.exe",
        "matumc.exe",
        "build/matumc",
        "build/debug/matumc",
        "build/release/matumc",
        "matumc",
    )
    for rel in rel_list:
        p = REPO_ROOT / rel
        if p.is_file():
            cands.append(p)
    if not cands:
        print(
            "matumc not found. Build first: .\\build.ps1 or python tools/build.py",
            file=sys.stderr,
        )
        sys.exit(1)
    cands.sort(key=lambda x: x.stat().st_mtime, reverse=True)
    return cands[0].resolve()


def find_powershell() -> str | None:
    for name in ("pwsh", "powershell.exe", "powershell"):
        p = shutil.which(name)
        if p:
            return p
    return None


def prepare_env(compiler: Path, report: bool) -> dict[str, str]:
    env = os.environ.copy()
    env["MATUM_COMPILER"] = str(compiler)
    env["PYTHONIOENCODING"] = "utf-8"
    env["MATUM_TEST_NO_REPORT"] = "" if report else "1"

    # Ensure MATUM_LIB_PATH includes src/lib (deduplicated)
    lib_dir = str(REPO_ROOT / "src" / "lib")
    sep = ";" if sys.platform == "win32" else ":"
    cur_lib = env.get("MATUM_LIB_PATH", "")
    parts = [p for p in cur_lib.split(sep) if p]
    if lib_dir not in parts:
        parts.insert(0, lib_dir)
    env["MATUM_LIB_PATH"] = sep.join(parts)

    # Auto-discover sibling tatum/tatum-link on Windows if not on PATH
    if sys.platform == "win32":
        path_key = "PATH"
        for k in list(env.keys()):
            if k.lower() == "path":
                path_key = k
                break
        path_parts = [p for p in env.get(path_key, "").split(";") if p]
        if not shutil.which("tatum.exe", path=env.get(path_key, "")):
            parent = REPO_ROOT.parent
            for rel in (
                "tatum/build/release/bin",
                "tatum/build/debug/bin",
                "tatum/build/bin",
                "tatum/build-release/bin/Release",
                "tatum/build/bin/Release",
            ):
                d = parent / rel
                if (d / "tatum.exe").is_file():
                    ds = str(d.resolve())
                    if ds not in path_parts:
                        path_parts.insert(0, ds)
                    env.setdefault("MATUM_TATUM", str((d / "tatum.exe").resolve()))
                    if (d / "tatum-link.exe").is_file():
                        env.setdefault(
                            "MATUM_TATUM_LINK", str((d / "tatum-link.exe").resolve())
                        )
                    break
            env[path_key] = ";".join(path_parts)

        # Ensure MSVC LIB / link.exe available (needed by extern_let and msvc fallback)
        if not env.get("LIB") or not shutil.which("link.exe", path=env.get(path_key, "")):
            try:
                sys.path.insert(0, str(REPO_ROOT / "tools"))
                import build as _build_mod

                _build_mod._setup_msvc_env(env)
            except Exception:
                pass

    return env


def read_meta(cat_dir: Path) -> dict | None:
    meta_file = cat_dir / "meta.json"
    if not meta_file.is_file():
        return None
    try:
        return json.loads(meta_file.read_text(encoding="utf-8"))
    except Exception:
        return None


def discover_suites(
    categories: list[str], fast: bool, skip_rom8086: bool
) -> list[Path]:
    if categories:
        dirs = []
        for cat in categories:
            d = TESTS_DIR / cat
            if not (d / "test.ps1").is_file() and not (d / "test.py").is_file():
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
        if not (entry / "test.ps1").is_file():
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
    ps_exe: str | None,
    report: bool,
) -> dict:
    cat = cat_dir.name
    t0 = time.monotonic()
    env = base_env.copy()

    use_py = cat in PYTHON_SUITES and (cat_dir / "test.py").is_file()
    if use_py:
        cmd = [sys.executable, str(cat_dir / "test.py")]
    else:
        if not ps_exe:
            return {
                "category": cat,
                "passed": 0,
                "failed": 1,
                "total": 1,
                "duration": 0.0,
                "results": [],
                "output": f"[fail] PowerShell not found for suite {cat}",
            }
        # Wrapper invokes tests/<cat>/test.ps1 and emits MATUM_TEST_JSON: {...}
        # Depth 5 matches test.ps1 ConvertTo-Json -Depth 5.
        ps_script = str((cat_dir / "test.ps1").resolve()).replace("'", "''")
        comp_s = str(compiler).replace("'", "''")
        root_s = str(REPO_ROOT).replace("'", "''")
        wrapper = (
            "[Console]::OutputEncoding = [System.Text.Encoding]::UTF8; "
            f"$r = & '{ps_script}' -Compiler '{comp_s}' -RootDir '{root_s}'; "
            "if ($r -is [hashtable]) { "
            "$out = @{ Passed=[int]$r.Passed; Failed=[int]$r.Failed; "
            "Total=[int]($r.Passed + $r.Failed); Results=@($r.Results) }; "
            "$j = $out | ConvertTo-Json -Depth 5 -Compress; "
            "[Console]::WriteLine('MATUM_TEST_JSON:' + $j) }"
        )
        cmd = [
            ps_exe,
            "-NoProfile",
            "-ExecutionPolicy",
            "Bypass",
            "-Command",
            wrapper,
        ]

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
    args = parser.parse_args(argv)

    compiler = find_compiler(args.compiler)
    categories = [c.strip() for c in args.category.split(",") if c.strip()]
    suite_dirs = discover_suites(categories, args.fast, args.skip_rom8086)
    if not suite_dirs:
        print(f"No test suites found under {TESTS_DIR}")
        return 0

    env = prepare_env(compiler, args.report)
    ps_exe = find_powershell()
    jobs = max(1, min(args.jobs, len(suite_dirs)))

    print(f"Compiler: {compiler}")
    print(f"Suites  : {len(suite_dirs)}  |  Workers: {jobs}  |  Report: {args.report}")
    if args.fast:
        print(
            f"[fast] 快速回归模式：跳过慢套件 ({', '.join(sorted(FAST_SKIP_SUITES))})。"
            "收口前请跑完整 .\\verify.ps1。"
        )
    if not (REPO_ROOT / "bootstrap" / "stage1.exe").is_file():
        print(
            "[warn] bootstrap\\stage1.exe 不存在：bootstrap 套件将少跑 stage1 段。"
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
            pool.submit(run_suite, d, compiler, env, ps_exe, args.report): d
            for d in scheduled
        }
        for fut in as_completed(fut_map):
            res = fut.result()
            cat = res["category"]
            results_by_cat[cat] = res
            mark = "PASS" if res["failed"] == 0 else "FAIL"
            print(
                f"  [{mark}] {cat:<16s} {res['passed']:>3d}/{res['total']:<3d} "
                f"({res['duration']:5.1f}s)",
                flush=True,
            )
            if res["failed"] > 0 or args.verbose:
                for line in res["output"].splitlines():
                    if line.strip():
                        print(f"         {line}")

    wall = time.monotonic() - t_start
    ordered = [results_by_cat[d.name] for d in sorted(suite_dirs, key=lambda p: p.name)]

    print("")
    print("=" * 60)
    print("  MATUM TEST SUITE - RESULTS")
    print("=" * 60)
    total_passed = 0
    total_failed = 0
    for s in ordered:
        total_passed += s["passed"]
        total_failed += s["failed"]
        cat = s["category"]
        mark = "PASS" if s["failed"] == 0 else "WARN"
        meta = metas.get(cat)
        loc = (meta.get("zh-Hans-CN") or meta) if meta else None
        label = f"{cat} ({loc['name']})" if (loc and loc.get("name")) else cat
        fail_txt = f" ({s['failed']} failed)" if s["failed"] > 0 else ""
        print(
            f"  {mark} {label}: {s['passed']}/{s['total']}{fail_txt} [{s['duration']:.1f}s]"
        )

    grand = total_passed + total_failed
    print("")
    print(
        f"  Total: {grand}  |  Passed: {total_passed}  |  Failed: {total_failed}  |  Wall: {wall:.1f}s"
    )
    print("")

    if args.report:
        write_reports(ordered, metas)

    if total_failed > 0:
        print(f"FAILURE: {total_failed} test(s) failed.")
        return 1
    print(f"SUCCESS: All {total_passed} tests passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
