"""ABI 边界与节区控制套件（ADR-0053 S1 / TC-0177）。

双前端通用（C11 与 L2）：
- 正例：#[export_name] 修饰顶层函数/全局、#[section] 修饰代码/已初始化数据/BSS 全局、
  非根模块 #[export_name] 绕过模块前缀、两属性组合；同时校验 -S 汇编文本与运行结果。
- 负例：非法节名、默认节名、内部点号节名、非法导出名、同一节混用代码与数据或已初始化与 BSS、
  同模块与跨模块重复导出符号、private/package 与 export_name 冲突、错挂目标（extern function /
  extern let / struct）、重复属性、--target=8086-rom 拒绝。
"""
import json
import os
import re
import subprocess
import sys
import tempfile
import time

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
COMPILER = os.environ.get("MATUM_COMPILER", "") or os.path.join(root, "build", "matumc.exe")
TMP_BASE = os.path.join(root, "tests", "_test_tmp", "abi")
os.makedirs(TMP_BASE, exist_ok=True)

results = []
passed = 0
failed = 0


def record(name, ctype, expected, actual, ok, dur, src, cmd, out=""):
    global passed, failed
    if ok:
        passed += 1
        print(f"  [PASS] {name}")
    else:
        failed += 1
        print(f"  [FAIL] {name}: expected {expected}, got {actual}")
    results.append({
        "Name": name,
        "Type": ctype,
        "Expected": expected,
        "Actual": actual,
        "Status": "PASS" if ok else "FAIL",
        "Duration": round(dur, 3),
        "Source": src,
        "CompileCommand": cmd,
        "RunCommand": "",
        "Input": "",
        "CompileOutput": out,
        "Tokens": "",
        "Ast": "",
        "Ir": "",
    })


def run_cmd(args, cwd=None):
    t0 = time.time()
    p = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace",
                       cwd=cwd)
    return p.returncode, (p.stdout or "") + (p.stderr or ""), time.time() - t0


def write_src(d, filename, code):
    path = os.path.join(d, filename)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(code)
    return path


def has_func_label(asm, sym):
    return (f"\n{sym} PROC\n" in asm or asm.startswith(f"{sym} PROC\n")
            or f"\n{sym}:\n" in asm or asm.startswith(f"{sym}:\n"))


def has_public_sym(asm, sym):
    return f"PUBLIC {sym}\n" in asm or f"global {sym}\n" in asm


def find_func_def(asm, name):
    for pat in (f"\nmatum_fn_{name} PROC\n", f"\n{name} PROC\n",
                f"\nmatum_fn_{name}:\n", f"\n{name}:\n"):
        pos = asm.find(pat)
        if pos >= 0:
            return pos
    return -1


def has_data_label(asm, sym):
    return (f"\n{sym}:\n" in asm or asm.startswith(f"{sym}:\n")
            or f"\n{sym} DQ " in asm or f"\n{sym} DB " in asm
            or f"\n{sym} DD " in asm or f"\n{sym} DW " in asm)


def find_global_def(asm, name):
    for pat in (f"\nmatum_g_{name}:\n", f"\n{name}:\n", f"\n{name} DQ ", f"\n{name} DB ",
                f"\n{name} DD ", f"\n{name} DW "):
        pos = asm.find(pat)
        if pos >= 0:
            return pos
    return -1


def run_positive(tmp, name, files, main_file, expect_out, asm_check, expect_desc):
    d = os.path.join(tmp, name.replace("/", "_"))
    os.makedirs(d, exist_ok=True)
    for fname, code in files.items():
        write_src(d, fname, code)
    src_path = os.path.join(d, main_file)
    asm_path = os.path.join(d, "out.asm")
    exe_path = os.path.join(d, "out.exe")

    cmd_s = [COMPILER, "-S", "-c", asm_path, src_path]
    rc_s, out_s, dur_s = run_cmd(cmd_s)
    asm_text = ""
    if rc_s == 0 and os.path.isfile(asm_path):
        with open(asm_path, "r", encoding="utf-8", errors="replace") as f:
            asm_text = f.read().replace("\r\n", "\n")

    asm_ok, asm_msg = (False, f"-S failed rc={rc_s}: {out_s.strip()}") if rc_s != 0 else asm_check(asm_text)

    cmd_o = [COMPILER, "-o", exe_path, src_path]
    rc_o, out_o, dur_o = run_cmd(cmd_o)
    run_rc, run_out = -1, ""
    if rc_o == 0 and os.path.isfile(exe_path):
        run_rc, run_out, _ = run_cmd([exe_path])

    run_ok = (rc_o == 0 and run_rc == 0 and run_out.strip() == expect_out)
    ok = asm_ok and run_ok
    actual = f"asm=({asm_msg}), compile_rc={rc_o}, run_rc={run_rc}, stdout={run_out.strip()!r}"
    record(name, "run", f"{expect_desc}, stdout={expect_out!r}", actual, ok,
           dur_s + dur_o, main_file, " ".join(cmd_o), (out_s + "\n" + out_o).strip())


def run_compile_error(tmp, name, files, main_file, expect_substr, extra_args=None):
    d = os.path.join(tmp, name.replace("/", "_"))
    os.makedirs(d, exist_ok=True)
    for fname, code in files.items():
        write_src(d, fname, code)
    src_path = os.path.join(d, main_file)
    out_path = os.path.join(d, "out.bin" if extra_args and "--target=8086-rom" in extra_args else "out.exe")
    cmd = [COMPILER] + (extra_args or []) + ["-o", out_path, src_path]
    rc, out, dur = run_cmd(cmd)
    ok = (rc != 0 and expect_substr in out)
    record(name, "compile_error", f"rc!=0 and {expect_substr!r} in output",
           f"rc={rc}, out={out.strip()!r}", ok, dur, main_file, " ".join(cmd), out)


with tempfile.TemporaryDirectory(dir=TMP_BASE) as tmp:
    # ---- Positive cases ----
    run_positive(
        tmp, "export_name/function",
        {"main.mtm": (
            '#[export_name("my_entry")]\n'
            'public function my_func_target(): i32 { return 7; }\n'
            'function main(): i32 {\n'
            '    print(my_func_target());\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "7",
        lambda asm: (
            has_func_label(asm, "my_entry")
            and has_public_sym(asm, "my_entry")
            and "matum_fn_my_func_target" not in asm,
            "ok" if (has_func_label(asm, "my_entry") and has_public_sym(asm, "my_entry")
                     and "matum_fn_my_func_target" not in asm)
            else "missing my_entry label/PUBLIC or found matum_fn_my_func_target"
        ),
        "my_entry label + PUBLIC, no matum_fn_my_func_target"
    )

    run_positive(
        tmp, "export_name/global",
        {"main.mtm": (
            '#[export_name("g_export")]\n'
            'let g: i64 = 5;\n'
            'function main(): i32 {\n'
            '    g = g + 7;\n'
            '    print(g);\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "12",
        lambda asm: (
            has_data_label(asm, "g_export")
            and has_public_sym(asm, "g_export")
            and "matum_g_g" not in asm,
            "ok" if (has_data_label(asm, "g_export") and has_public_sym(asm, "g_export")
                     and "matum_g_g" not in asm)
            else "missing g_export label/PUBLIC or found matum_g_g"
        ),
        "g_export label + PUBLIC, no matum_g_g"
    )

    run_positive(
        tmp, "section/function",
        {"main.mtm": (
            '#[section(".boot_text")]\n'
            'function helper(): i32 { return 42; }\n'
            'function main(): i32 {\n'
            '    print(helper());\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "42",
        lambda asm: (
            "section .boot_text(exec, alloc, align=16)\n" in asm
            and find_func_def(asm, "helper") > asm.find("section .boot_text(exec, alloc, align=16)\n"),
            "ok" if ("section .boot_text(exec, alloc, align=16)\n" in asm
                     and find_func_def(asm, "helper") > asm.find("section .boot_text(exec, alloc, align=16)\n"))
            else "missing section .boot_text(exec, alloc, align=16) before helper"
        ),
        "section .boot_text(exec, alloc, align=16) before helper"
    )

    run_positive(
        tmp, "section/data_init",
        {"main.mtm": (
            '#[section(".boot_data")]\n'
            'let x: i64 = 9;\n'
            'function main(): i32 {\n'
            '    print(x);\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "9",
        lambda asm: (
            "section .boot_data(write, alloc)\n" in asm
            and find_global_def(asm, "x") > asm.find("section .boot_data(write, alloc)\n"),
            "ok" if ("section .boot_data(write, alloc)\n" in asm
                     and find_global_def(asm, "x") > asm.find("section .boot_data(write, alloc)\n"))
            else "missing section .boot_data(write, alloc) before global x"
        ),
        "section .boot_data(write, alloc) before global x"
    )

    run_positive(
        tmp, "section/bss",
        {"main.mtm": (
            '#[section(".boot_bss")]\n'
            'let z: i64;\n'
            'function main(): i32 {\n'
            '    z = 13;\n'
            '    print(z);\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "13",
        lambda asm: (
            "section .boot_bss(nobits, write, alloc)\n" in asm
            and find_global_def(asm, "z") > asm.find("section .boot_bss(nobits, write, alloc)\n"),
            "ok" if ("section .boot_bss(nobits, write, alloc)\n" in asm
                     and find_global_def(asm, "z") > asm.find("section .boot_bss(nobits, write, alloc)\n"))
            else "missing section .boot_bss(nobits, write, alloc) before global z"
        ),
        "section .boot_bss(nobits, write, alloc) before global z"
    )

    run_positive(
        tmp, "export_name/module_prefix_bypass",
        {
            "mod_m.mtm": (
                'module m;\n'
                '#[export_name("custom_add")]\n'
                'public function add(a: i32, b: i32): i32 { return a + b; }\n'
                'public function sub(a: i32, b: i32): i32 { return a - b; }\n'
            ),
            "main.mtm": (
                'import "mod_m.mtm" as m;\n'
                'function main(): i32 {\n'
                '    print(m::add(10, 3));\n'
                '    print(m::sub(10, 3));\n'
                '    return 0;\n'
                '}\n'
            ),
        },
        "main.mtm", "13\n7",
        lambda asm: (
            (has_func_label(asm, "custom_add") or "EXTERN custom_add:PROC\n" in asm)
            and (has_public_sym(asm, "custom_add") or "call custom_add\n" in asm)
            and "m__add" not in asm
            and "mtm_m1__add" not in asm,
            "ok" if ((has_func_label(asm, "custom_add") or "EXTERN custom_add:PROC\n" in asm)
                     and (has_public_sym(asm, "custom_add") or "call custom_add\n" in asm)
                     and "m__add" not in asm and "mtm_m1__add" not in asm)
            else "custom_add prefix bypass check failed"
        ),
        "custom_add exported/called without module prefix"
    )

    run_positive(
        tmp, "section/export_combined",
        {"main.mtm": (
            '#[section(".init_code")]\n'
            '#[export_name("boot_entry")]\n'
            'public function boot(): i32 { return 99; }\n'
            'function main(): i32 {\n'
            '    print(boot());\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "99",
        lambda asm: (
            "section .init_code(exec, alloc, align=16)\n" in asm
            and has_func_label(asm, "boot_entry")
            and has_public_sym(asm, "boot_entry")
            and asm.find("section .init_code(exec, alloc, align=16)\n")
                < (asm.find("\nboot_entry PROC\n") if "\nboot_entry PROC\n" in asm
                   else asm.find("\nboot_entry:\n")),
            "ok" if ("section .init_code(exec, alloc, align=16)\n" in asm
                     and has_func_label(asm, "boot_entry") and has_public_sym(asm, "boot_entry"))
            else "combined section + export_name check failed"
        ),
        "section .init_code + boot_entry exported"
    )

    # ---- Negative cases ----
    run_compile_error(
        tmp, "err/bad_section_name",
        {"main.mtm": '#[section("123bad")]\nfunction f(): void {}\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "invalid section name"
    )
    run_compile_error(
        tmp, "err/section_default",
        {"main.mtm": '#[section(".text")]\nfunction f(): void {}\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "cannot use default section"
    )
    run_compile_error(
        tmp, "err/section_dotted",
        {"main.mtm": '#[section(".text.boot")]\nfunction f(): void {}\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "internal dots"
    )
    run_compile_error(
        tmp, "err/bad_export_name",
        {"main.mtm": '#[export_name(".bad")]\nfunction f(): void {}\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "invalid export_name"
    )
    run_compile_error(
        tmp, "err/section_mixed_code_data",
        {"main.mtm": (
            '#[section(".mix")]\nfunction f(): void {}\n'
            '#[section(".mix")]\nlet g: i64 = 1;\n'
            'function main(): i32 { return 0; }\n'
        )},
        "main.mtm", "section '.mix' cannot mix"
    )
    run_compile_error(
        tmp, "err/section_mixed_init_bss",
        {"main.mtm": (
            '#[section(".mixd")]\nlet a: i64 = 1;\n'
            '#[section(".mixd")]\nlet b: i64;\n'
            'function main(): i32 { return 0; }\n'
        )},
        "main.mtm", "section '.mixd' cannot mix"
    )
    run_compile_error(
        tmp, "err/duplicate_export_name_same",
        {"main.mtm": (
            '#[export_name("dup_sym")]\nfunction f1(): i32 { return 1; }\n'
            '#[export_name("dup_sym")]\nfunction f2(): i32 { return 2; }\n'
            'function main(): i32 { return 0; }\n'
        )},
        "main.mtm", "duplicate exported symbol 'dup_sym'"
    )
    run_compile_error(
        tmp, "err/duplicate_export_name_cross",
        {
            "mod_a.mtm": (
                'module a;\n'
                '#[export_name("dup_cross")]\n'
                'public function fa(): i32 { return 1; }\n'
            ),
            "main.mtm": (
                'import "mod_a.mtm";\n'
                '#[export_name("dup_cross")]\n'
                'public function fb(): i32 { return 2; }\n'
                'function main(): i32 { return 0; }\n'
            ),
        },
        "main.mtm", "duplicate exported symbol 'dup_cross'"
    )
    run_compile_error(
        tmp, "err/export_private",
        {"main.mtm": '#[export_name("p_fn")]\nprivate function f(): void {}\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "export_name cannot be private"
    )
    run_compile_error(
        tmp, "err/export_package",
        {"main.mtm": '#[export_name("pkg_fn")]\npackage function f(): void {}\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "export_name cannot be private"
    )
    run_compile_error(
        tmp, "err/section_wrong_target_extern_fn",
        {"main.mtm": '#[section(".s")]\nextern function foo(): void;\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "section attribute must precede a function definition or a global variable definition"
    )
    run_compile_error(
        tmp, "err/export_wrong_target_extern_let",
        {"main.mtm": '#[export_name("x")]\nextern let g: i64;\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "export_name attribute must precede a function definition or a global variable definition"
    )
    run_compile_error(
        tmp, "err/section_wrong_target_struct",
        {"main.mtm": '#[section(".s")]\nstruct S { a: i32; }\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "section attribute must precede a function definition or a global variable definition"
    )
    run_compile_error(
        tmp, "err/duplicate_attr_section",
        {"main.mtm": '#[section(".a")]\n#[section(".b")]\nfunction f(): void {}\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "duplicate section attribute"
    )
    run_compile_error(
        tmp, "err/duplicate_attr_export",
        {"main.mtm": '#[export_name("a")]\n#[export_name("b")]\nfunction f(): void {}\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "duplicate export_name attribute"
    )
    run_compile_error(
        tmp, "err/8086_reject_section",
        {"main.mtm": '#[section(".boot")]\nfunction main(): void {}\n'},
        "main.mtm", "'#[section]' is not supported on the 8086-rom target",
        extra_args=["--target=8086-rom"]
    )
    run_compile_error(
        tmp, "err/8086_reject_export",
        {"main.mtm": '#[export_name("boot")]\nfunction main(): void {}\n'},
        "main.mtm", "'#[export_name]' is not supported on the 8086-rom target",
        extra_args=["--target=8086-rom"]
    )

payload = {"Passed": passed, "Failed": failed, "Total": passed + failed, "Results": results}
print(f"MATUM_TEST_JSON:{json.dumps(payload, ensure_ascii=False)}")
sys.exit(0 if failed == 0 else 1)
