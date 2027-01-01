"""Shared pure Python 3 test execution engine for Matum (replaces test_runner.ps1).

Provides:
- resolve_compiler()
- new_test_work_dir()
- remove_path_safe()
- remove_stale_masm_dirs()
- run_cmd()
- invoke_test_cases()
- emit_suite_result()
"""
from __future__ import annotations

import json
import os
import re
import shutil
import subprocess
import sys
import time
import uuid
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
DEFAULT_TIMEOUT_SEC = int(os.environ.get("MATUM_RUN_TIMEOUT_SEC", "60") or "60")

# ---- 宿主能力描述（ADR-0054 决策 7 / MAC-03） ----
# 套件查询入口：get_host_caps() 读取宿主检测值，再叠加 tools/test.py 按套件
# meta.json `"host_caps": {...}` 经 MATUM_HOST_CAPS 下发的覆写（只接受下表字段）。
HOST_CAPS_ENV = "MATUM_HOST_CAPS"

# bochs_config_dialect 由 Bochs 能力探测在运行时填写（MAC-05）；未探测时为 None，
# 也可由套件 meta.json 固定。其余字段全部由宿主平台决定。
HOST_CAPS_FIELDS = (
    "host_os",
    "object_format",
    "asm_syntax",
    "obj_ext",
    "asm_ext",
    "exe_ext",
    "default_abi",
    "arg_regs_int",
    "entry_symbol",
    "path_list_sep",
    "shell_argv",
    "bochs_config_dialect",
)


def detect_host_caps(platform_name: str | None = None) -> dict:
    """Return the host capability table for the current (or given) platform.

    `platform_name` accepts values shaped like `sys.platform` ("win32",
    "darwin", "linux1", ...); used by suites and by synthetic-platform checks.
    Windows values match the historical hard-coded constants byte for byte.
    """
    plat = (platform_name if platform_name is not None else sys.platform).lower()
    if plat.startswith("win"):
        return {
            "host_os": "windows",
            "object_format": "coff64",
            "asm_syntax": "masm",
            "obj_ext": ".obj",
            "asm_ext": ".asm",
            "exe_ext": ".exe",
            "default_abi": "win64",
            "arg_regs_int": ["rcx", "rdx", "r8", "r9"],
            "entry_symbol": "matum_start",
            "path_list_sep": ";",
            "shell_argv": ["cmd", "/c"],
            "bochs_config_dialect": None,
        }
    host_os = "darwin" if plat == "darwin" else "linux"
    return {
        "host_os": host_os,
        "object_format": "macho64" if host_os == "darwin" else "elf64",
        "asm_syntax": "tatum",
        "obj_ext": ".o",
        "asm_ext": ".s",
        "exe_ext": "",
        "default_abi": "sysv64",
        "arg_regs_int": ["rdi", "rsi", "rdx", "rcx", "r8", "r9"],
        "entry_symbol": "_start",
        "path_list_sep": ":",
        "shell_argv": ["/bin/sh", "-c"],
        "bochs_config_dialect": None,
    }


def apply_host_caps_override(base: dict, override: object) -> dict:
    """Overlay known capability fields from `override` onto a copy of `base`."""
    caps = dict(base)
    if isinstance(override, dict):
        for key, value in override.items():
            if key in HOST_CAPS_FIELDS:
                caps[key] = value
    return caps


def is_self_hosted_compiler(comp: str) -> bool:
    """Return True for the self-hosted Matum compiler (`matumc` or `matumc-stage[123]`)."""
    stem = Path(comp).stem.lower()
    return stem == "matumc" or stem in {"matumc-stage1", "matumc-stage2", "matumc-stage3"}


def should_skip_compiler(skip_pat: str | None, comp: str) -> bool:
    if not skip_pat:
        return False
    if skip_pat == "self-hosted":
        return is_self_hosted_compiler(comp)
    return bool(re.search(skip_pat, comp, re.IGNORECASE))


def get_host_caps() -> dict:
    """Host capabilities as seen by a suite: detected host + meta.json override."""
    caps = detect_host_caps()
    raw = os.environ.get(HOST_CAPS_ENV, "").strip()
    if raw:
        try:
            override = json.loads(raw)
        except Exception:
            override = None
        caps = apply_host_caps_override(caps, override)
    return caps


# ---- 断言助手：按宿主方言匹配等价形态，只做识别不改变断言强度（MAC-03） ----

def asm_has_public(asm: str, sym: str) -> bool:
    """Public symbol declaration in any supported syntax."""
    return (f"PUBLIC {sym}\n" in asm or f"global {sym}\n" in asm
            or f"matum_public({sym})\n" in asm)


def asm_has_extern(asm: str, sym: str) -> bool:
    """External symbol declaration (function or data) in any supported syntax."""
    return (re.search(rf"(?m)^EXTERN {re.escape(sym)}:", asm) is not None
            or re.search(rf"(?m)^extern {re.escape(sym)}$", asm) is not None)


def asm_has_extern_fn(asm: str, sym: str) -> bool:
    """External function declaration in any supported syntax."""
    return (f"EXTERN {sym}:PROC\n" in asm
            or re.search(rf"(?m)^extern {re.escape(sym)}$", asm) is not None)


def asm_func_label(asm: str, sym: str) -> bool:
    """Function label/definition marker in MASM (`sym PROC`) or Tatum (`sym:`)."""
    return (re.search(rf"(?m)^{re.escape(sym)} PROC$", asm) is not None
            or re.search(rf"(?m)^{re.escape(sym)}:$", asm) is not None)


def asm_func_body(asm: str, name: str) -> str:
    """Return the body text of function `name`, or "" when not found.

    MASM: between `<sym> PROC` and `<sym> ENDP`; Tatum: from the line after
    `<sym>:` up to the next blank line (function trailer). Tries the plain name
    first, then the MASM `matum_fn_` mangled name.
    """
    text = asm.replace("\r\n", "\n")
    for sym in (name, f"matum_fn_{name}"):
        m = re.search(rf"(?m)^{re.escape(sym)} PROC\n?", text)
        if m:
            start = m.end()
            end = text.find(f"\n{sym} ENDP", start)
            return text[start:end] if end >= 0 else text[start:]
        m = re.search(rf"(?m)^{re.escape(sym)}:\n?", text)
        if m:
            start = m.end()
            end = text.find("\n\n", start)
            return text[start:end] if end >= 0 else text[start:]
    return ""


def asm_mem(size: str, addr: str, syntax: str | None = None) -> str:
    """Render a sized memory operand needle: MASM `qword ptr [rbp + 16]` vs Tatum `qword [rbp + 16]`."""
    syn = syntax or get_host_caps()["asm_syntax"]
    return f"{size} ptr {addr}" if syn == "masm" else f"{size} {addr}"


EXE_EXT = detect_host_caps()["exe_ext"]

_cleanup_disabled = False
_cleanup_warned = False


def resolve_compiler(explicit: str = "", root_dir: Path | None = None) -> str:
    root = Path(root_dir) if root_dir else REPO_ROOT
    if explicit:
        return explicit
    env_c = os.environ.get("MATUM_COMPILER", "").strip()
    if env_c:
        return env_c
    for rel in (
        f"build/debug/matumc{EXE_EXT}",
        f"build/release/matumc{EXE_EXT}",
        f"build/matumc{EXE_EXT}",
        f"matumc{EXE_EXT}",
    ):
        cand = root / rel
        if cand.is_file():
            return str(cand)
    return str(root / f"build/matumc{EXE_EXT}")


def remove_path_safe(path: Path | str, recurse: bool = False) -> None:
    global _cleanup_disabled, _cleanup_warned
    if _cleanup_disabled:
        return
    p = Path(path)
    if not p.exists() and not p.is_symlink():
        return
    try:
        if recurse and p.is_dir() and not p.is_symlink():
            shutil.rmtree(p)
        else:
            p.unlink()
    except OSError as exc:
        _cleanup_disabled = True
        if not _cleanup_warned:
            _cleanup_warned = True
            print(f"\n  [warn] 临时文件清理被环境拒绝，本轮不再尝试清理（不影响用例判定）：{exc}")


def _safe_dir_name(name: str) -> str:
    safe = re.sub(r"[^A-Za-z0-9_-]+", "_", name or "").strip("_")
    return safe or "suite"


def new_test_work_dir(root_dir: Path | str | None = None, category: str = "") -> Path:
    root = Path(root_dir) if root_dir else REPO_ROOT
    base = root / "tests" / "_test_tmp"
    base.mkdir(parents=True, exist_ok=True)
    d = base / f"{_safe_dir_name(category)}-{os.getpid()}"
    d.mkdir(parents=True, exist_ok=True)
    return d


def remove_stale_masm_dirs(temp_dir: Path | str) -> None:
    if _cleanup_disabled:
        return
    td = Path(temp_dir)
    if not td.is_dir():
        return
    for _ in range(10):
        left = [p for p in td.iterdir() if p.is_dir() and p.name.startswith(".matum_masm_")]
        if not left:
            return
        for p in left:
            remove_path_safe(p, recurse=True)
        if _cleanup_disabled:
            return
        time.sleep(0.05)


def run_cmd(
    args: list[str],
    cwd: Path | str | None = None,
    env: dict[str, str] | None = None,
    input_text: str | None = None,
    timeout: int | float | None = None,
    merge_stderr: bool = True,
) -> tuple[int, str, str, bool]:
    """Run subprocess and return (returncode, stdout, stderr, timed_out)."""
    try:
        proc = subprocess.run(
            args,
            cwd=str(cwd) if cwd else None,
            env=env,
            input=input_text,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT if merge_stderr else subprocess.PIPE,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout,
        )
        return proc.returncode, proc.stdout or "", ("" if merge_stderr else (proc.stderr or "")), False
    except subprocess.TimeoutExpired as exc:
        out = exc.stdout.decode("utf-8", errors="replace") if isinstance(exc.stdout, bytes) else (exc.stdout or "")
        err = exc.stderr.decode("utf-8", errors="replace") if isinstance(exc.stderr, bytes) else (exc.stderr or "")
        return -1, out, err, True


def get_compiler_dump_text(
    compiler: str,
    compiler_args: list[str],
    src_file: Path,
    temp_dir: Path,
    env: dict[str, str] | None = None,
) -> dict[str, str]:
    out = {"Tokens": "", "Ast": "", "Ir": "", "Ssa": ""}
    dump_asm = temp_dir / f"dump_{uuid.uuid4().hex}.asm"
    cmd = [compiler, "--tokens", "--ast", "--ir", "--ssa", "-S", "-c", str(dump_asm), *compiler_args, str(src_file)]
    try:
        _, raw, _, _ = run_cmd(cmd, env=env, timeout=DEFAULT_TIMEOUT_SEC, merge_stderr=False)
    except OSError:
        raw = ""
    remove_path_safe(dump_asm)
    if not raw:
        return out

    marker = re.compile(r"(?m)^=== (Tokens \([0-9]+\)|AST|IR \(TAC\)|IR \(SSA\)) ===\r?\n")
    parts = marker.split(raw)
    for i in range(1, len(parts) - 1, 2):
        label = parts[i]
        text = parts[i + 1].rstrip()
        if label.startswith("Tokens"):
            key = "Tokens"
        elif label == "AST":
            key = "Ast"
        elif label == "IR (TAC)":
            key = "Ir"
        else:
            key = "Ssa"
        if len(text) > 20000:
            text = text[:20000] + "\n... (输出过长，已截断)"
        out[key] = text
    return out


def _norm_nl(s: str) -> str:
    return s.replace("\r\n", "\n").replace("\r", "\n")


def invoke_test_cases(
    test_cases: list[dict],
    compiler: str = "",
    root_dir: Path | str | None = None,
    category: str = "",
) -> dict:
    root = Path(root_dir) if root_dir else REPO_ROOT
    comp = resolve_compiler(compiler, root)
    temp_dir = new_test_work_dir(root, category)

    passed = 0
    failed = 0
    results: list[dict] = []

    if category:
        print(f"\n--- {category} ---")

    for t in test_cases:
        name = t["Name"]
        src_file = root / t["File"]
        exe = temp_dir / f"{src_file.stem}_test{EXE_EXT}"
        ctype = t.get("Type", "run")

        if not src_file.is_file():
            print(f"  [SKIP] {name} (file not found)")
            continue

        skip_pat = t.get("SkipCompiler")
        if should_skip_compiler(skip_pat, comp):
            print(f"  [SKIP] {name} (compiler skipped: {skip_pat})")
            continue

        t0 = time.perf_counter()
        compiler_args = [str(a) for a in (t.get("CompilerArgs") or [])]
        case_env = None
        if t.get("Env"):
            case_env = os.environ.copy()
            for k, v in t["Env"].items():
                case_env[str(k)] = str(v)

        case_timeout = int(t.get("TimeoutSec") or DEFAULT_TIMEOUT_SEC)
        compile_args = [*compiler_args, "-o", str(exe), str(src_file)]
        compile_cmd = ""
        run_cmd_str = ""
        compile_output = ""
        actual_exit = -1
        actual_output = ""
        status = "FAIL"

        try:
            source = src_file.read_text(encoding="utf-8", errors="replace")
        except OSError:
            source = "(unable to read source)"
        if len(source) > 8000:
            source = source[:8000] + "\n... (truncated)"

        if ctype == "compile_error":
            compile_cmd = " ".join([comp, *compile_args])
            rc, out, _, _ = run_cmd([comp, *compile_args], env=case_env, timeout=case_timeout)
            actual_exit = rc
            actual_output = _norm_nl(out).strip()
            compile_output = actual_output
            expect = str(t.get("ExpectErrors", ""))
            if expect.lower() in actual_output.lower():
                status = "PASS"

        elif ctype == "run_input":
            compile_cmd = " ".join([comp, *compile_args])
            rc, out, _, _ = run_cmd([comp, *compile_args], env=case_env, timeout=case_timeout)
            if rc == 0:
                run_cmd_str = f"{exe.resolve()} <stdin>"
                r_rc, r_out, r_err, timed_out = run_cmd(
                    [str(exe.resolve())],
                    env=case_env,
                    input_text=str(t.get("Input", "")),
                    timeout=case_timeout,
                    merge_stderr=False,
                )
                actual_exit = -1 if timed_out else r_rc
                combined = r_out.strip()
                if r_err.strip():
                    combined = (combined + "\n" + r_err.strip()) if combined else r_err.strip()
                if timed_out:
                    combined = f"[TIMEOUT after {case_timeout}s]\n{combined}"
                actual_output = _norm_nl(combined)
            else:
                actual_exit = rc
                actual_output = _norm_nl(out)
                compile_output = actual_output
            expect_out = _norm_nl(str(t.get("ExpectOutput", "")))
            if actual_exit == 0 and actual_output.strip() == expect_out.strip():
                status = "PASS"

        elif ctype == "asm_expect":
            expect_asm = [str(p) for p in (t.get("ExpectAsm") or [])]
            min_count = int(t.get("ExpectAsmMin") or 1)
            asm_ok = True
            asm_detail = ""
            sym_sets: list[str] = []
            for rnd in range(2):
                asm_file = temp_dir / f"asm_{uuid.uuid4().hex}.asm"
                asm_args = ["-S", "-c", str(asm_file), *compiler_args, str(src_file)]
                if rnd == 0:
                    compile_cmd = " ".join([comp, *asm_args])
                arc, aerr, _, _ = run_cmd([comp, *asm_args], env=case_env, timeout=case_timeout)
                asm_text = asm_file.read_text(encoding="utf-8", errors="replace") if asm_file.is_file() else ""
                remove_path_safe(asm_file)
                if arc != 0 or not asm_text:
                    asm_ok = False
                    asm_detail += f"round {rnd} compile failed (exit={arc}): {aerr}\n"
                    sym_sets.append("")
                else:
                    for pat in expect_asm:
                        cnt = asm_text.count(pat)
                        if cnt < min_count:
                            asm_ok = False
                            asm_detail += f"round {rnd} pattern '{pat}' count={cnt} (min={min_count})\n"
                    found = ",".join(sorted(set(re.findall(r"[A-Za-z_][A-Za-z0-9_]*__T[0-9a-f]{8}", asm_text))))
                    sym_sets.append(found)
            if len(sym_sets) == 2 and sym_sets[0] != sym_sets[1]:
                asm_ok = False
                asm_detail += f"symbol set differs between compilations: '{sym_sets[0]}' vs '{sym_sets[1]}'\n"
            if sym_sets and not sym_sets[0]:
                asm_ok = False
                asm_detail += "no __T<8hex> symbol found in asm\n"
            actual_output = asm_detail
            compile_output = asm_detail
            if asm_ok:
                status = "PASS"

        elif ctype == "ssa_expect":
            expect_ssa = [str(p) for p in (t.get("ExpectSsa") or [])]
            forbid_ssa = [str(p) for p in (t.get("ForbidSsa") or [])]
            ssa_flag = str(t.get("SsaFlag") or "--ssa")
            min_count = int(t.get("ExpectSsaMin") or 1)
            ssa_ok = True
            ssa_detail = ""
            asm_file = temp_dir / f"ssa_{uuid.uuid4().hex}.asm"
            ssa_args = [ssa_flag, "-S", "-c", str(asm_file), *compiler_args, str(src_file)]
            compile_cmd = " ".join([comp, *ssa_args])
            src_rc, ssa_out, _, _ = run_cmd([comp, *ssa_args], env=case_env, timeout=case_timeout, merge_stderr=False)
            remove_path_safe(asm_file)
            if src_rc != 0 or not ssa_out:
                ssa_ok = False
                ssa_detail += f"compile failed (exit={src_rc})\n"
            else:
                for pat in expect_ssa:
                    cnt = ssa_out.count(pat)
                    if cnt < min_count:
                        ssa_ok = False
                        ssa_detail += f"pattern '{pat}' count={cnt} (min={min_count})\n"
                for pat in forbid_ssa:
                    cnt = ssa_out.count(pat)
                    if cnt > 0:
                        ssa_ok = False
                        ssa_detail += f"forbidden pattern '{pat}' count={cnt}\n"
            actual_output = ssa_detail
            compile_output = ssa_detail
            if ssa_ok:
                status = "PASS"

        else:  # run
            compile_cmd = " ".join([comp, *compile_args])
            rc, out, _, _ = run_cmd([comp, *compile_args], env=case_env, timeout=case_timeout)
            forbid_compile = t.get("ForbidCompileOutput")
            compile_out_clean = True
            if forbid_compile and str(forbid_compile).lower() in out.lower():
                compile_out_clean = False
            if rc == 0:
                run_cmd_str = str(exe.resolve())
                r_rc, r_out, r_err, timed_out = run_cmd(
                    [str(exe.resolve())],
                    env=case_env,
                    timeout=case_timeout,
                    merge_stderr=False,
                )
                actual_exit = -1 if timed_out else r_rc
                combined = r_out.strip()
                if r_err.strip():
                    combined = (combined + "\n" + r_err.strip()) if combined else r_err.strip()
                if timed_out:
                    combined = f"[TIMEOUT after {case_timeout}s]\n{combined}"
                actual_output = _norm_nl(combined)
            else:
                actual_exit = rc
                actual_output = _norm_nl(out)
                compile_output = actual_output
            expect_out = _norm_nl(str(t.get("ExpectOutput", "")))
            expected_exit = int(t["ExpectExit"]) if "ExpectExit" in t else 0
            if not compile_out_clean:
                compile_output = _norm_nl(out)
            elif actual_exit == expected_exit and actual_output.strip() == expect_out.strip():
                status = "PASS"

        dur_ms = int((time.perf_counter() - t0) * 1000)
        if status == "PASS":
            passed += 1
            print(f"  [PASS] {name}")
        else:
            failed += 1
            print(f"  [FAIL] {name} (exit={actual_exit})")

        if os.environ.get("MATUM_TEST_NO_REPORT") == "1":
            dumps = {"Tokens": "", "Ast": "", "Ir": "", "Ssa": ""}
        else:
            dumps = get_compiler_dump_text(comp, compiler_args, src_file, temp_dir, case_env)

        expected_str = (
            f"(error) {t.get('ExpectErrors', '')}"
            if ctype == "compile_error"
            else str(t.get("ExpectOutput", "")).replace("\n", "\\n")
        )
        results.append({
            "Name": name,
            "Type": ctype,
            "Expected": expected_str,
            "Actual": actual_output,
            "Status": status,
            "Duration": dur_ms,
            "Source": source,
            "CompileCommand": compile_cmd,
            "RunCommand": run_cmd_str,
            "Input": str(t.get("Input", "") or ""),
            "CompileOutput": compile_output,
            "Tokens": dumps["Tokens"],
            "Ast": dumps["Ast"],
            "Ir": dumps["Ir"],
            "Ssa": dumps["Ssa"],
        })

    remove_stale_masm_dirs(temp_dir)
    return {
        "Passed": passed,
        "Failed": failed,
        "Total": passed + failed,
        "Results": results,
        "WorkDir": str(temp_dir),
    }


def add_custom_result(
    res: dict,
    name: str,
    ctype: str,
    expected: str,
    actual: str,
    ok: bool,
    command: str = "",
    output: str = "",
    source: str = "",
    tokens: str = "",
    duration_ms: int = 0,
) -> None:
    if ok:
        res["Passed"] += 1
        print(f"  [PASS] {name}")
    else:
        res["Failed"] += 1
        print(f"  [FAIL] {name}")
    res["Total"] = res["Passed"] + res["Failed"]
    res["Results"].append({
        "Name": name,
        "Type": ctype,
        "Expected": expected,
        "Actual": actual,
        "Status": "PASS" if ok else "FAIL",
        "Duration": duration_ms,
        "Source": source,
        "CompileCommand": command,
        "RunCommand": "",
        "Input": "",
        "CompileOutput": output,
        "Tokens": tokens,
        "Ast": "",
        "Ir": "",
        "Ssa": "",
    })


def run_cli_cases(res: dict, cli_cases: list[dict], comp: str, root_dir: Path | None = None) -> None:
    root = Path(root_dir) if root_dir else REPO_ROOT
    for c in cli_cases:
        skip_pat = c.get("SkipCompiler")
        if should_skip_compiler(skip_pat, comp):
            print(f"  [SKIP] {c['Name']} (compiler skipped: {skip_pat})")
            continue
        t0 = time.perf_counter()
        args = [str(a) for a in c["Args"]]
        case_env = None
        if c.get("Env"):
            case_env = os.environ.copy()
            for k, v in c["Env"].items():
                case_env[str(k)] = str(v)
        rc, out, _, _ = run_cmd([comp, *args], cwd=root, env=case_env, timeout=DEFAULT_TIMEOUT_SEC)
        dur = int((time.perf_counter() - t0) * 1000)
        actual = _norm_nl(out).strip()
        if "ExpectError" in c:
            expect = str(c["ExpectError"])
            ok = rc != 0 and (expect in actual)
        else:
            expect = _norm_nl(str(c.get("ExpectOutput", ""))).strip()
            ok = rc == 0 and actual == expect
        add_custom_result(
            res, c["Name"], "cli", expect.replace("\n", "\\n"), actual, ok,
            command=" ".join([comp, *args]),
            output="" if ok else actual,
            duration_ms=dur,
        )


def emit_suite_result(res: dict) -> None:
    payload = {
        "Passed": int(res["Passed"]),
        "Failed": int(res["Failed"]),
        "Total": int(res["Total"]),
        "Results": res["Results"],
    }
    print(f"MATUM_TEST_JSON:{json.dumps(payload, ensure_ascii=False)}")
    sys.exit(0 if payload["Failed"] == 0 else 1)
