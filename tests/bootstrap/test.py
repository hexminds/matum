#!/usr/bin/env python3
"""tests/bootstrap/test.py - Bootstrapping tests (self-hosting compiler)."""

from __future__ import annotations

import os
from pathlib import Path
import shutil
import sys

SCRIPTS_DIR = Path(__file__).resolve().parent.parent / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import test_runner as tr  # noqa: E402

TEST_CASES = [
    {
        "Name": "bootstrap/bootstrap_test",
        "File": "tests/bootstrap/bootstrap_test.mtm",
        "Type": "run",
        "ExpectOutput": "10 / 10\nALL TESTS PASSED",
    },
    {
        "Name": "bootstrap/stage1_int_literals",
        "File": "tests/bootstrap/stage1_int_literals.mtm",
        "Type": "run",
        "ExpectOutput": "42\n255\n255\n15\n511\n10\n3\n1000000\n31\n63\n170\n2147483647\n69\n99",
    },
    {
        "Name": "bootstrap/stage1_err_hex_empty",
        "File": "tests/bootstrap/stage1_err_hex_empty.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_hex_empty.mtm:3:18: error: invalid hexadecimal literal",
    },
    {
        "Name": "bootstrap/stage1_err_hex_alpha",
        "File": "tests/bootstrap/stage1_err_hex_alpha.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_hex_alpha.mtm:3:18: error: invalid hexadecimal literal",
    },
    {
        "Name": "bootstrap/stage1_err_bin_digit",
        "File": "tests/bootstrap/stage1_err_bin_digit.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_bin_digit.mtm:3:18: error: invalid binary literal",
    },
    {
        "Name": "bootstrap/stage1_err_oct_digit",
        "File": "tests/bootstrap/stage1_err_oct_digit.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_oct_digit.mtm:3:18: error: invalid octal literal",
    },
    {
        "Name": "bootstrap/stage1_err_sep_double",
        "File": "tests/bootstrap/stage1_err_sep_double.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_sep_double.mtm:3:18: error: invalid integer literal",
    },
    {
        "Name": "bootstrap/stage1_err_hex_lead_sep",
        "File": "tests/bootstrap/stage1_err_hex_lead_sep.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_hex_lead_sep.mtm:3:18: error: invalid hexadecimal literal",
    },
    {
        "Name": "bootstrap/stage1_err_hex_trail_sep",
        "File": "tests/bootstrap/stage1_err_hex_trail_sep.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_hex_trail_sep.mtm:3:18: error: invalid hexadecimal literal",
    },
    {
        "Name": "bootstrap/stage1_err_neg_prefixed",
        "File": "tests/bootstrap/stage1_err_neg_prefixed.mtm",
        "Type": "compile_error",
        "ExpectErrors": "stage1_err_neg_prefixed.mtm:3: error: '-' cannot prefix a hexadecimal, octal or binary literal",
    },
]

STAGE1_CAPS = {"tokens": 65536, "locals": 512, "globals": 256}


def gen_limit_input(kind: str, out_file: Path) -> None:
    """Generate just-over-limit inputs for stage1 capacity checks (TC-0016)."""
    lines: list[str] = []
    if kind == "tokens":
        lines.append("function answer(): int { return 42; }")
        lines.append("function main(): int { return answer(); }")
        lines.append(";" * (STAGE1_CAPS["tokens"] + 500))
    elif kind == "locals":
        lines.append("function main(): int {")
        for i in range(STAGE1_CAPS["locals"] + 1):
            lines.append(f"    let v{i}: i32 = 1;")
        lines.append("    return 0;")
        lines.append("}")
    elif kind == "globals":
        for i in range(STAGE1_CAPS["globals"] + 1):
            lines.append(f"let g{i}: i32 = {i};")
        lines.append("function main(): int {")
        lines.append("    return 0;")
        lines.append("}")
    else:
        raise ValueError(f"Unknown limit kind: {kind}")

    out_file.parent.mkdir(parents=True, exist_ok=True)
    # No BOM: stage1 reads bytes directly and would treat BOM as invalid token.
    out_file.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    compiler = tr.resolve_compiler()
    root = tr.REPO_ROOT
    res = tr.invoke_test_cases(TEST_CASES, compiler, root, "Bootstrap")

    exe_ext = ".exe" if os.name == "nt" else ""
    stage1 = root / "bootstrap" / f"stage1{exe_ext}"

    if stage1.is_file():
        print("\n--- Bootstrap (stage1) ---")
        tmp = tr.new_test_work_dir(root, "Bootstrap_stage1")
        try:
            # 1) normal path: stage1 compiles literal fixtures; check emitted MASM text
            asm_cases = [
                {
                    "Name": "bootstrap/stage1_int_literals (stage1 asm)",
                    "File": "tests/bootstrap/stage1_int_literals.mtm",
                    "Patterns": [
                        "mov eax, 255",
                        "mov eax, 15",
                        "mov eax, 511",
                        "mov eax, 1000000",
                        "mov eax, 31",
                        "mov eax, 63",
                        "mov eax, 170",
                        "mov eax, 2147483647",
                        "DWORD 42",
                        "DWORD 8 DUP (?)",
                    ],
                },
                {
                    "Name": "bootstrap/stage1_int_wrap (stage1 asm)",
                    "File": "tests/bootstrap/stage1_int_wrap.mtm",
                    "Patterns": ["mov eax, -2147483648", "mov eax, -1"],
                },
                {
                    "Name": "bootstrap/stage1_scope_fields (stage1 asm)",
                    "File": "tests/bootstrap/stage1_scope_fields.mtm",
                    "Patterns": [
                        "mov eax, 42",
                        "mov eax, 99",
                        "mov dword ptr [rdx], eax",
                    ],
                },
            ]
            for c in asm_cases:
                src_path = root / c["File"]
                work = tmp / f"{src_path.stem}_s1.mtm"
                asm = work.with_suffix(".asm")
                shutil.copy2(src_path, work)
                if src_path.name == "stage1_int_literals.mtm":
                    # Legacy L1 stage1.exe predates `unsafe { ... }` blocks; keep G2 unsafe
                    # blocks in the shared fixture for C11/L2 while unwrapping only for L1.
                    raw_lines = work.read_text(encoding="utf-8").splitlines()
                    unwrapped: list[str] = []
                    in_u = False
                    for ln in raw_lines:
                        if ln.strip() == "unsafe {":
                            in_u = True
                            continue
                        if in_u and ln.strip() == "}":
                            in_u = False
                            continue
                        unwrapped.append(ln[4:] if in_u and ln.startswith("    ") else ln)
                    work.write_text("\n".join(unwrapped) + "\n", encoding="utf-8")
                tr.remove_path_safe(asm)
                rc, out, _, _ = tr.run_cmd([str(stage1), str(work)])
                asm_text = asm.read_text(encoding="utf-8", errors="replace") if asm.is_file() else ""
                asm_lower = asm_text.lower()
                missing = [p for p in c["Patterns"] if p.lower() not in asm_lower]
                ok = (rc == 0) and (len(missing) == 0)
                if ok:
                    actual = "asm contains all expected immediates"
                elif rc != 0:
                    actual = f"stage1 exit={rc} {out.strip()}"
                else:
                    actual = f"missing in asm: {', '.join(missing)}"
                src_text = src_path.read_text(encoding="utf-8", errors="replace") if src_path.is_file() else ""
                tr.add_custom_result(
                    res,
                    c["Name"],
                    "asm",
                    "; ".join(c["Patterns"]),
                    actual,
                    ok,
                    command=f"stage1.exe {c['File']}",
                    output=actual,
                    source=src_text,
                )
                tr.remove_path_safe(asm)
                tr.remove_path_safe(work)

            # 2) error path: stage1 must reject invalid literals with matching messages
            err_cases = [
                ("tests/bootstrap/stage1_err_hex_empty.mtm", "stage1_err_hex_empty_s1.mtm:3: error: invalid hexadecimal literal"),
                ("tests/bootstrap/stage1_err_hex_alpha.mtm", "stage1_err_hex_alpha_s1.mtm:3: error: invalid hexadecimal literal"),
                ("tests/bootstrap/stage1_err_bin_digit.mtm", "stage1_err_bin_digit_s1.mtm:3: error: invalid binary literal"),
                ("tests/bootstrap/stage1_err_oct_digit.mtm", "stage1_err_oct_digit_s1.mtm:3: error: invalid octal literal"),
                ("tests/bootstrap/stage1_err_sep_double.mtm", "stage1_err_sep_double_s1.mtm:3: error: invalid integer literal"),
                ("tests/bootstrap/stage1_err_hex_lead_sep.mtm", "stage1_err_hex_lead_sep_s1.mtm:3: error: invalid hexadecimal literal"),
                ("tests/bootstrap/stage1_err_hex_trail_sep.mtm", "stage1_err_hex_trail_sep_s1.mtm:3: error: invalid hexadecimal literal"),
                ("tests/bootstrap/stage1_err_neg_prefixed.mtm", "stage1_err_neg_prefixed_s1.mtm:3: error: '-' cannot prefix a hexadecimal, octal or binary literal"),
                ("tests/bootstrap/stage1_undefined_ident.mtm", "stage1_undefined_ident_s1.mtm:4: error: undefined symbol 'nosuch'"),
            ]
            for rel_file, expect in err_cases:
                src_path = root / rel_file
                name = f"bootstrap/{src_path.stem} (stage1)"
                work = tmp / f"{src_path.stem}_s1.mtm"
                asm = work.with_suffix(".asm")
                shutil.copy2(src_path, work)
                if src_path.name == "stage1_int_literals.mtm":
                    # Legacy L1 stage1.exe predates `unsafe { ... }` blocks; keep G2 unsafe
                    # blocks in the shared fixture for C11/L2 while unwrapping only for L1.
                    raw_lines = work.read_text(encoding="utf-8").splitlines()
                    unwrapped: list[str] = []
                    in_u = False
                    for ln in raw_lines:
                        if ln.strip() == "unsafe {":
                            in_u = True
                            continue
                        if in_u and ln.strip() == "}":
                            in_u = False
                            continue
                        unwrapped.append(ln[4:] if in_u and ln.startswith("    ") else ln)
                    work.write_text("\n".join(unwrapped) + "\n", encoding="utf-8")
                tr.remove_path_safe(asm)
                _, out, _, _ = tr.run_cmd([str(stage1), str(work)])
                out_s = out.strip()
                ok = expect.lower() in out_s.lower()
                src_text = src_path.read_text(encoding="utf-8", errors="replace") if src_path.is_file() else ""
                tr.add_custom_result(
                    res,
                    name,
                    "compile_error",
                    expect,
                    out_s,
                    ok,
                    command=f"stage1.exe {rel_file}",
                    output=out_s,
                    source=src_text,
                )
                tr.remove_path_safe(asm)
                tr.remove_path_safe(work)

            # 3) capacity limits: over-limit input must be reported, not silently truncated (TC-0016)
            limit_cases = [
                ("tokens", "error: too many tokens (limit 65536)"),
                ("locals", "error: too many local variables (limit 512)"),
                ("globals", "error: too many global variables (limit 256)"),
            ]
            for kind, expect in limit_cases:
                name = f"bootstrap/stage1_limit_{kind}"
                work = tmp / f"limit_{kind}.mtm"
                asm = work.with_suffix(".asm")
                gen_limit_input(kind, work)
                tr.remove_path_safe(asm)
                rc, out, _, _ = tr.run_cmd([str(stage1), str(work)])
                out_s = out.strip()
                asm_left = asm.is_file()
                matched = expect.lower() in out_s.lower()
                ok = matched and (rc != 0) and (not asm_left)
                if ok:
                    actual = f"reported and aborted (exit={rc}, no asm)"
                elif not asm_left and rc == 0:
                    actual = "silent: exit=0, no diagnostic"
                elif asm_left and not matched:
                    actual = f"silent truncation: exit={rc}, asm written ({asm.name})"
                else:
                    actual = f"exit={rc} asm={asm_left} out={out_s}"
                tr.add_custom_result(
                    res,
                    name,
                    "limit",
                    expect,
                    actual,
                    ok,
                    command=f"stage1.exe <generated {kind}>",
                    output=actual,
                )
                tr.remove_path_safe(asm)
                tr.remove_path_safe(work)
        finally:
            tr.remove_path_safe(tmp, recurse=True)
    else:
        print("")
        rel_stage1 = stage1.relative_to(root).as_posix()
        print(f"  [skip] stage1 pass skipped: {rel_stage1} not found.")
        if sys.platform == "darwin":
            print("         L1 bootstrap is not supported on macOS yet (L2 only).")
        else:
            print("         Run `python tools/bootstrap.py --mode all` to build stage1.")

    return tr.emit_suite_result(res)


if __name__ == "__main__":
    raise SystemExit(main())
