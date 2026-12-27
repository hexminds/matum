"""tests/panic/test.py — ADR-0051 / TC-0172 + TC-0173: panic builtin and #[panic_handler]."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [
    {"Name": "panic/panic_default", "File": "tests/panic/panic_default.mtm", "Type": "run", "ExpectOutput": "before\npanic: boom", "ExpectExit": 101},
    {"Name": "panic/custom_handler", "File": "tests/panic/custom_handler.mtm", "Type": "run", "ExpectOutput": "handler: custom", "ExpectExit": 101},
    {"Name": "panic/xmod_handler", "File": "tests/panic/xmod_handler.mtm", "Type": "run", "ExpectOutput": "xmod: cross", "ExpectExit": 101},
    {"Name": "panic/err_duplicate", "File": "tests/panic/err_duplicate.mtm", "Type": "compile_error", "ExpectErrors": "duplicate #[panic_handler] function"},
    {"Name": "panic/err_not_unsafe", "File": "tests/panic/err_not_unsafe.mtm", "Type": "compile_error", "ExpectErrors": "must be declared 'unsafe function'"},
    {"Name": "panic/err_sig", "File": "tests/panic/err_sig.mtm", "Type": "compile_error", "ExpectErrors": "must take exactly one String parameter"},
    {"Name": "panic/err_position", "File": "tests/panic/err_position.mtm", "Type": "compile_error", "ExpectErrors": "panic_handler attribute must precede a function"},
    {"Name": "panic/err_freestanding_missing", "File": "tests/panic/err_freestanding_missing.mtm", "Type": "compile_error", "CompilerArgs": ["--target=x64-freestanding"], "ExpectErrors": "freestanding target requires a #[panic_handler] function"},
    {"Name": "panic/err_panic_args", "File": "tests/panic/err_panic_args.mtm", "Type": "compile_error", "ExpectErrors": "panic() requires 1 argument"},
    {"Name": "panic/err_panic_type", "File": "tests/panic/err_panic_type.mtm", "Type": "compile_error", "ExpectErrors": "panic() requires a String argument"},
    {"Name": "panic/err_8086_panic", "File": "tests/panic/err_8086_panic.mtm", "Type": "compile_error", "CompilerArgs": ["--target=8086-rom"], "ExpectErrors": "panic is not supported on the 8086-rom target"},
    {"Name": "panic/err_8086_handler", "File": "tests/panic/err_8086_handler.mtm", "Type": "compile_error", "CompilerArgs": ["--target=8086-rom"], "ExpectErrors": "'#[panic_handler]' is not supported on the 8086-rom target"},
]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Panic")
    work_dir = Path(res["WorkDir"])

    # 13. freestanding 有处理器：调用处理器后 ud2，处理器收尾也是 ud2。
    fs_asm = work_dir / "panic_freestanding_handler.asm"
    fs_cmd = [comp, "-S", "-c", str(fs_asm), "--target=x64-freestanding", "tests/panic/freestanding_handler_asm.mtm"]
    fs_rc, fs_out, _, _ = tr.run_cmd(fs_cmd, cwd=ROOT)
    fs_text = fs_asm.read_text(encoding="utf-8", errors="replace") if fs_asm.is_file() else ""
    tr.remove_path_safe(fs_asm)
    fs_call_ok = fs_rc == 0 and bool(re.search(r"call\s+[A-Za-z0-9_]*fh\b", fs_text))
    fs_ud2 = len(re.findall(r"(?m)^\s*ud2\b", fs_text))
    tr.add_custom_result(
        res, "panic/freestanding_handler_asm", "asm_contains",
        "call <…fh> once; ud2 >= 2",
        f"exit={fs_rc}; handler_call={fs_call_ok}; ud2={fs_ud2}",
        fs_call_ok and fs_ud2 >= 2,
        command=" ".join(fs_cmd), output=fs_out,
    )

    # 14. 静态用户程序（Atalanta）：--user-program 为 C11 驱动选项，L2 不参与。
    if not re.search(r"l2_stage3", comp, re.IGNORECASE):
        up_asm = work_dir / "panic_user_program_handler.asm"
        up_cmd = [comp, "-S", "-c", str(up_asm), "--target=x64-freestanding", "--user-program", "tests/panic/user_program_handler_asm.mtm"]
        up_rc, up_out, _, _ = tr.run_cmd(up_cmd, cwd=ROOT)
        up_text = up_asm.read_text(encoding="utf-8", errors="replace") if up_asm.is_file() else ""
        tr.remove_path_safe(up_asm)
        up_rdi = len(re.findall(r"mov rdi, 101\b", up_text))
        up_eax = len(re.findall(r"mov eax, 1\b", up_text))
        tr.add_custom_result(
            res, "panic/user_program_handler_asm", "asm_contains",
            "mov rdi, 101 >= 2; mov eax, 1 >= 2",
            f"exit={up_rc}; rdi101={up_rdi}; eax1={up_eax}",
            up_rc == 0 and up_rdi >= 2 and up_eax >= 2,
            command=" ".join(up_cmd), output=up_out,
        )

    # 15. 诊断位置
    pos_checks = [
        ("tests/panic/err_duplicate.mtm", [], "duplicate",
         r"err_duplicate\.mtm:7(?::\d+)?: error: duplicate #\[panic_handler\] function"),
        ("tests/panic/err_freestanding_missing.mtm", ["--target=x64-freestanding"], "freestanding-missing",
         r"err_freestanding_missing\.mtm:3(?::\d+)?: error: freestanding target requires a #\[panic_handler\] function"),
        ("tests/panic/err_8086_panic.mtm", ["--target=8086-rom"], "8086-panic",
         r"err_8086_panic\.mtm:3(?::\d+)?: error: panic is not supported on the 8086-rom target"),
    ]
    pos_fails, pos_outputs, pos_cmd = [], [], ""
    for fpath, extra, tag, pat in pos_checks:
        pos_exe = work_dir / f"panic_pos_{tag}{tr.EXE_EXT}"
        cmd = [comp, "-o", str(pos_exe), *extra, fpath]
        pos_cmd = " ".join(cmd)
        rc, out, _, _ = tr.run_cmd(cmd, cwd=ROOT)
        pos_outputs.append(f"[{tag}] {out.strip()}")
        if rc == 0 or not re.search(pat, out):
            pos_fails.append(f"{tag}: expected /{pat}/")
        tr.remove_path_safe(pos_exe)
    tr.add_custom_result(
        res, "panic/diag_positions", "diag_position",
        "3 diagnostics carry file:line",
        "all 3 matched" if not pos_fails else "; ".join(pos_fails),
        len(pos_fails) == 0,
        command=pos_cmd, output="\n".join(pos_outputs),
    )

    # 16. TC-0173 / BUG-070：manifest 多单元包
    pkg_exe = work_dir / f"panic_pkg_handler{tr.EXE_EXT}"
    pkg_cmd = [comp, "--manifest", "tests/panic/pkg_handler/matum.toml", "-o", str(pkg_exe)]
    pkg_rc, pkg_out, _, _ = tr.run_cmd(pkg_cmd, cwd=ROOT)
    pkg_actual, pkg_run_rc = "", -1
    if pkg_rc == 0 and pkg_exe.is_file():
        pkg_run_rc, r_out, _, _ = tr.run_cmd([str(pkg_exe)], cwd=ROOT)
        pkg_actual = r_out.replace("\r\n", "\n").strip()
    pkg_ok = pkg_rc == 0 and pkg_run_rc == 101 and pkg_actual == "go\nhandler:\npkg"
    tr.add_custom_result(
        res, "panic/pkg_handler", "run",
        "go\nhandler:\npkg (exit 101)",
        f"compile_exit={pkg_rc}; exit={pkg_run_rc}; output={pkg_actual}",
        pkg_ok,
        command=" ".join(pkg_cmd), output=pkg_out.strip(),
    )
    tr.remove_path_safe(pkg_exe)
    tr.emit_suite_result(res)
