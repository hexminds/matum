"""ABI 边界与节区控制套件（ADR-0053 S1 / TC-0177；S2 / TC-0178）。

双前端通用（C11 与 L2）：
- 正例（S1）：#[export_name] 修饰顶层函数/全局、#[section] 修饰代码/已初始化数据/BSS 全局、
  非根模块 #[export_name] 绕过模块前缀、两属性组合；同时校验 -S 汇编文本与运行结果。
- 负例（S1）：非法节名、默认节名、内部点号节名、非法导出名、同一节混用代码与数据或已初始化与 BSS、
  同模块与跨模块重复导出符号、private/package 与 export_name 冲突、错挂目标（extern function /
  extern let / struct）、重复属性、--target=8086-rom 拒绝。
- 正例/负例（S2，双前端；L2 同步见 ADR-0053 S3 / TC-0179）：extern "<abi>" 显式调用约定
  （C / win64 / sysv64 / efiapi）的跨 ABI 调用、寄存器/影子空间断言、带标签定义导出、负例诊断。
- Linux 与 GCC 互操作夹具（tests/abi/linux_fixtures/）仅在 Linux 宿主且 C11 前端条件运行；L2 不宣称
  （其 --target=linux-x64 默认 Win64 模型，见 TC-0179 决策 C），Windows 宿主跳过并登记为未验证面。
"""
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import time

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
COMPILER = os.environ.get("MATUM_COMPILER", "") or os.path.join(root, "build", "matumc.exe")
L2_COMPILER = os.path.join(root, "bootstrap", "matumc.exe") if sys.platform == "win32" \
    else os.path.join(root, "bootstrap", "matumc")
IS_L2 = (os.path.isfile(L2_COMPILER)
         and os.path.normcase(os.path.abspath(L2_COMPILER))
         == os.path.normcase(os.path.abspath(COMPILER)))
TMP_BASE = os.path.join(root, "tests", "_test_tmp", "abi")
os.makedirs(TMP_BASE, exist_ok=True)

sys.path.insert(0, os.path.join(root, "tests", "scripts"))
import test_runner as tr  # noqa: E402

CAPS = tr.get_host_caps()
# Tatum Mach-O 节名上限 15 字节（OB003）：COFF64 保留原长节名，其余宿主取 13 字节等价节名
DOTTED_DATA_SEC = ".data.ro_after_init" if CAPS["object_format"] == "coff64" else ".data.ro_init"
# 负例要测「非默认 ABI」：与前端实际默认 ABI 反向选择。C11 取宿主目标默认 ABI
# （Win64 宿主测 sysv64，SysV 宿主测 win64）；matumc 按 ADR-0053 决策 11 保持 Win64 模型
# （TC-0364：Linux 宿主上 matumc 的 win64 即默认 ABI，不应被当作非默认）。
FRONTEND_DEFAULT_ABI = "win64" if IS_L2 else CAPS["default_abi"]
NON_DEFAULT_ABI = "win64" if FRONTEND_DEFAULT_ABI == "sysv64" else "sysv64"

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
    return tr.asm_func_label(asm, sym)


def has_public_sym(asm, sym):
    return tr.asm_has_public(asm, sym)


def find_func_def(asm, name):
    for pat in (f"\nmatum_fn_{name} PROC\n", f"\n{name} PROC\n",
                f"\nmatum_fn_{name}:\n", f"\n{name}:\n"):
        pos = asm.find(pat)
        if pos >= 0:
            return pos
    return -1


def has_data_label(asm, sym):
    # TC-0364：matumc Linux POSIX 转换输出为 `<sym>: dq 5`（Tatum 小写数据指令）。
    return (f"\n{sym}:\n" in asm or asm.startswith(f"{sym}:\n")
            or f"\n{sym} DQ " in asm or f"\n{sym} DB " in asm
            or f"\n{sym} DD " in asm or f"\n{sym} DW " in asm
            or f"\n{sym}: dq " in asm or asm.startswith(f"{sym}: dq ")
            or f"\n{sym}: db " in asm or asm.startswith(f"{sym}: db ")
            or f"\n{sym}: dd " in asm or asm.startswith(f"{sym}: dd ")
            or f"\n{sym}: dw " in asm or asm.startswith(f"{sym}: dw "))


def find_global_def(asm, name):
    for pat in (f"\nmatum_g_{name}:\n", f"\n{name}:\n", f"\n{name} DQ ", f"\n{name} DB ",
                f"\n{name} DD ", f"\n{name} DW ", f"\n{name}: dq ", f"\n{name}: db ",
                f"\n{name}: dd ", f"\n{name}: dw "):
        pos = asm.find(pat)
        if pos >= 0:
            return pos
    return -1


def call_sym(asm, sym):
    return f"    call {sym}\n" in asm


def has_all(asm, *items):
    return all(item in asm for item in items)


def run_s2_positive(tmp, name, files, main_file, expect_out, asm_check, expect_desc):
    run_positive(tmp, name, files, main_file, expect_out, asm_check, expect_desc)


def run_s2_compile_error(tmp, name, files, main_file, expect_substr, extra_args=None):
    run_compile_error(tmp, name, files, main_file, expect_substr, extra_args)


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


def run_linux_interop(tmp):
    """ADR-0053 S2 Linux/GCC 互操作夹具：仅在 Linux 宿主且存在 C 编译器时执行。

    本机 Windows 跳过并登记为未验证面（见 docs/plan/status.md）；夹具源码位于
    tests/abi/linux_fixtures/。L2 前端不执行本夹具（其目标默认模型为 Win64，TC-0179 决策 C）。"""
    name = "extern_abi/linux_interop_fixture"
    if IS_L2:
        print(f'  [SKIP] {name} (C11-only: Linux/GCC interop fixture; L2 target-default model is '
              'Win64 — TC-0179 decision C, native SysV tracked separately)')
        return
    if not sys.platform.startswith("linux"):
        print(f"  [SKIP] {name} (Linux-only GCC interop fixture; host={sys.platform} — "
              "unverified surface registered in docs/plan/status.md)")
        return
    cc = os.environ.get("CC", "cc")
    if not shutil.which(cc):
        print(f"  [SKIP] {name} (C compiler '{cc}' not found)")
        return
    fixture_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "linux_fixtures")
    mtm_src = os.path.join(fixture_dir, "interop.mtm")
    c_src = os.path.join(fixture_dir, "driver.c")
    d = os.path.join(tmp, name.replace("/", "_"))
    os.makedirs(d, exist_ok=True)
    asm_path = os.path.join(d, "interop.s")
    obj_path = os.path.join(d, "interop.o")
    exe_path = os.path.join(d, "interop")

    cmd_c = [COMPILER, "--target=x64-freestanding", "-c", asm_path, "-o", obj_path, mtm_src]
    rc_c, out_c, dur_c = run_cmd(cmd_c)
    if rc_c != 0:
        record(name, "run", "compile rc=0, link rc=0, run rc=0, stdout=''",
               f"compile rc={rc_c}: {out_c.strip()}", False, dur_c, "interop.mtm",
               " ".join(cmd_c), out_c)
        return
    cmd_l = [cc, "-no-pie", c_src, obj_path, "-o", exe_path]
    rc_l, out_l, dur_l = run_cmd(cmd_l)
    if rc_l != 0:
        record(name, "run", "compile rc=0, link rc=0, run rc=0, stdout=''",
               f"link rc={rc_l}: {out_l.strip()}", False, dur_c + dur_l, "driver.c",
               " ".join(cmd_l), out_l)
        return
    rc_r, out_r, dur_r = run_cmd([exe_path])
    ok = rc_r == 0 and out_r.strip() == ""
    record(name, "run", "compile rc=0, link rc=0, run rc=0, stdout=''",
           f"run rc={rc_r}, stdout={out_r.strip()!r}", ok, dur_c + dur_l + dur_r, "interop.mtm",
           " ".join(cmd_c), out_r)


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
            '    unsafe {\n'
            '        g = g + 7;\n'
            '        print(g);\n'
            '    }\n'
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
            '    unsafe { print(x); }\n'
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
            '    unsafe {\n'
            '        z = 13;\n'
            '        print(z);\n'
            '    }\n'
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
                'namespace m;\n'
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
            (has_func_label(asm, "custom_add") or tr.asm_has_extern_fn(asm, "custom_add"))
            and (has_public_sym(asm, "custom_add") or "call custom_add\n" in asm)
            and "m__add" not in asm
            and "mtm_m1__add" not in asm,
            "ok" if ((has_func_label(asm, "custom_add") or tr.asm_has_extern_fn(asm, "custom_add"))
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

    run_positive(
        tmp, "section/dotted_code",
        {"main.mtm": (
            '#[section(".text.boot")]\n'
            'function boot_fn(): i32 { return 77; }\n'
            'function main(): i32 {\n'
            '    print(boot_fn());\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "77",
        lambda asm: (
            "section .text.boot(exec, alloc, align=16)\n" in asm
            and find_func_def(asm, "boot_fn") > asm.find("section .text.boot(exec, alloc, align=16)\n"),
            "ok" if ("section .text.boot(exec, alloc, align=16)\n" in asm
                     and find_func_def(asm, "boot_fn") > asm.find("section .text.boot(exec, alloc, align=16)\n"))
            else "missing section .text.boot(exec, alloc, align=16) before boot_fn"
        ),
        "section .text.boot(exec, alloc, align=16) before boot_fn"
    )

    run_positive(
        tmp, "section/dotted_data_init",
        {"main.mtm": (
            f'#[section("{DOTTED_DATA_SEC}")]\n'
            'let cfg_val: i64 = 88;\n'
            'function main(): i32 {\n'
            '    unsafe { print(cfg_val); }\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "88",
        lambda asm: (
            f"section {DOTTED_DATA_SEC}(write, alloc)\n" in asm
            and find_global_def(asm, "cfg_val") > asm.find(f"section {DOTTED_DATA_SEC}(write, alloc)\n"),
            "ok" if (f"section {DOTTED_DATA_SEC}(write, alloc)\n" in asm
                     and find_global_def(asm, "cfg_val") > asm.find(f"section {DOTTED_DATA_SEC}(write, alloc)\n"))
            else f"missing section {DOTTED_DATA_SEC}(write, alloc) before cfg_val"
        ),
        f"section {DOTTED_DATA_SEC}(write, alloc) before cfg_val"
    )

    run_positive(
        tmp, "section/dotted_bss",
        {"main.mtm": (
            '#[section(".bss.stack")]\n'
            'let stk_top: i64;\n'
            'function main(): i32 {\n'
            '    unsafe {\n'
            '        stk_top = 66;\n'
            '        print(stk_top);\n'
            '    }\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "66",
        lambda asm: (
            "section .bss.stack(nobits, write, alloc)\n" in asm
            and find_global_def(asm, "stk_top") > asm.find("section .bss.stack(nobits, write, alloc)\n"),
            "ok" if ("section .bss.stack(nobits, write, alloc)\n" in asm
                     and find_global_def(asm, "stk_top") > asm.find("section .bss.stack(nobits, write, alloc)\n"))
            else "missing section .bss.stack(nobits, write, alloc) before stk_top"
        ),
        "section .bss.stack(nobits, write, alloc) before stk_top"
    )

    run_positive(
        tmp, "section/dotted_num_segment",
        {"main.mtm": (
            '#[section(".rodata.str1.1")]\n'
            'let tag_v: i64 = 55;\n'
            'function main(): i32 {\n'
            '    unsafe { print(tag_v); }\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "55",
        lambda asm: (
            "section .rodata.str1.1(write, alloc)\n" in asm
            and find_global_def(asm, "tag_v") > asm.find("section .rodata.str1.1(write, alloc)\n"),
            "ok" if ("section .rodata.str1.1(write, alloc)\n" in asm
                     and find_global_def(asm, "tag_v") > asm.find("section .rodata.str1.1(write, alloc)\n"))
            else "missing section .rodata.str1.1(write, alloc) before tag_v"
        ),
        "section .rodata.str1.1(write, alloc) before tag_v"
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
        tmp, "err/section_double_dot",
        {"main.mtm": '#[section(".text..boot")]\nfunction f(): void {}\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "invalid section name"
    )
    run_compile_error(
        tmp, "err/section_trailing_dot",
        {"main.mtm": '#[section(".text.")]\nfunction f(): void {}\nfunction main(): i32 { return 0; }\n'},
        "main.mtm", "invalid section name"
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
                'namespace a;\n'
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

    # ---- ADR-0053 S2 / TC-0178 + S3 / TC-0179: extern "<abi>"（双前端） ----
    run_s2_positive(
        tmp, "extern_abi/sysv64_i64_args",
        {"main.mtm": (
            'extern "sysv64" function sysv_sum6(a: i64, b: i64, c: i64, d: i64, e: i64, f: i64): i64 {\n'
            '    return a + b + c + d + e + f;\n'
            '}\n'
            'function main(): i32 {\n'
            '    print(sysv_sum6(11, 12, 13, 14, 15, 26));\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "91",
        lambda asm: (
            (has_func_label(asm, "sysv_sum6") and has_public_sym(asm, "sysv_sum6")
             and call_sym(asm, "sysv_sum6") and "rdi" in asm and "r9" in asm
             and "matum_fn_sysv_sum6" not in asm),
            "ok" if (has_func_label(asm, "sysv_sum6") and has_public_sym(asm, "sysv_sum6")
                     and call_sym(asm, "sysv_sum6") and "rdi" in asm and "r9" in asm
                     and "matum_fn_sysv_sum6" not in asm)
            else "missing sysv_sum6 label/PUBLIC/call or rdi/r9 or found matum_fn_sysv_sum6"
        ),
        "sysv_sum6 label + PUBLIC + call, SysV arg regs rdi/r9, no mangle"
    )

    run_s2_positive(
        tmp, "extern_abi/sysv64_stack_args",
        {"main.mtm": (
            'extern "sysv64" function sysv_sum8(a: i64, b: i64, c: i64, d: i64, e: i64, f: i64, g: i64, h: i64): i64 {\n'
            '    return a + b + c + d + e + f + g + h;\n'
            '}\n'
            'function main(): i32 {\n'
            '    print(sysv_sum8(22, 23, 24, 25, 26, 27, 28, 29));\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "204",
        lambda asm: (
            (has_func_label(asm, "sysv_sum8") and has_public_sym(asm, "sysv_sum8")
             and tr.asm_mem("qword", "[rbp + 16]") in asm
             and tr.asm_mem("qword", "[rbp + 24]") in asm),
            "ok" if (has_func_label(asm, "sysv_sum8") and has_public_sym(asm, "sysv_sum8")
                     and tr.asm_mem("qword", "[rbp + 16]") in asm
                     and tr.asm_mem("qword", "[rbp + 24]") in asm)
            else "missing sysv_sum8 label/PUBLIC or SysV stack-arg reads [rbp+16]/[rbp+24]"
        ),
        "sysv_sum8 reads 7th/8th args from SysV stack area [rbp+16]/[rbp+24]"
    )

    run_s2_positive(
        tmp, "extern_abi/sysv64_floats",
        {"main.mtm": (
            'extern "sysv64" function sysv_fsum6(a: f64, b: f64, c: f64, d: f64, e: f64, f: f64): f64 {\n'
            '    return a + b + c + d + e + f;\n'
            '}\n'
            'function main(): i32 {\n'
            '    let s: f64 = sysv_fsum6(1.0, 2.0, 3.0, 4.0, 5.0, 6.0);\n'
            '    if (s == 21.0) {\n'
            '        print(1);\n'
            '    } else {\n'
            '        print(0);\n'
            '    }\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "1",
        lambda asm: (
            (has_func_label(asm, "sysv_fsum6") and has_public_sym(asm, "sysv_fsum6")
             and "xmm5" in asm),
            "ok" if (has_func_label(asm, "sysv_fsum6") and has_public_sym(asm, "sysv_fsum6")
                     and "xmm5" in asm)
            else "missing sysv_fsum6 or xmm5 (6th SysV SSE arg register)"
        ),
        "sysv_fsum6 uses xmm5 for 6th float arg, sum == 21.0"
    )

    run_s2_positive(
        tmp, "extern_abi/sysv64_i128",
        {"main.mtm": (
            'extern "sysv64" function sysv_add128(a: i128, b: i128): i128 {\n'
            '    return a + b;\n'
            '}\n'
            'function main(): i32 {\n'
            '    let r: i128 = sysv_add128(1i128 << 70, 5i128);\n'
            '    if (r == (1i128 << 70) + 5i128) {\n'
            '        print(1);\n'
            '    } else {\n'
            '        print(0);\n'
            '    }\n'
            '    print(cast(i64, r >> 64));\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "1\n64",
        lambda asm: (
            (has_func_label(asm, "sysv_add128") and has_public_sym(asm, "sysv_add128")
             and call_sym(asm, "sysv_add128") and "rdi" in asm),
            "ok" if (has_func_label(asm, "sysv_add128") and has_public_sym(asm, "sysv_add128")
                     and call_sym(asm, "sysv_add128") and "rdi" in asm)
            else "missing sysv_add128 label/PUBLIC/call or rdi"
        ),
        "sysv_add128 i128 arg/return across Win64->SysV call"
    )

    run_s2_positive(
        tmp, "extern_abi/sysv64_struct_direct",
        {"main.mtm": (
            'struct Pair {\n'
            '    x: i64;\n'
            '    y: i64;\n'
            '}\n'
            'extern "sysv64" function sysv_shift(p: Pair, dx: i64): Pair {\n'
            '    let q: Pair;\n'
            '    q.x = p.x + dx;\n'
            '    q.y = p.y * 2;\n'
            '    return q;\n'
            '}\n'
            'function main(): i32 {\n'
            '    let a: Pair;\n'
            '    a.x = 10;\n'
            '    a.y = 11;\n'
            '    let b: Pair = sysv_shift(a, 10);\n'
            '    print(b.x + b.y);\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "42",
        lambda asm: (
            (has_func_label(asm, "sysv_shift") and has_public_sym(asm, "sysv_shift")
             and call_sym(asm, "sysv_shift")),
            "ok" if (has_func_label(asm, "sysv_shift") and has_public_sym(asm, "sysv_shift")
                     and call_sym(asm, "sysv_shift"))
            else "missing sysv_shift label/PUBLIC/call"
        ),
        "16-byte Pair passed/returned in SysV registers across ABI"
    )

    run_s2_positive(
        tmp, "extern_abi/sysv64_struct_sret",
        {"main.mtm": (
            'struct Big {\n'
            '    a: i64;\n'
            '    b: i64;\n'
            '    c: i64;\n'
            '}\n'
            'extern "sysv64" function sysv_big(big: Big, k: i64): Big {\n'
            '    let r: Big;\n'
            '    r.a = big.a + k;\n'
            '    r.b = big.b + k;\n'
            '    r.c = big.c + k;\n'
            '    return r;\n'
            '}\n'
            'function main(): i32 {\n'
            '    let b: Big;\n'
            '    b.a = 1;\n'
            '    b.b = 2;\n'
            '    b.c = 3;\n'
            '    let r: Big = sysv_big(b, 12);\n'
            '    print(r.a + r.b + r.c);\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "42",
        lambda asm: (
            (has_func_label(asm, "sysv_big") and has_public_sym(asm, "sysv_big")
             and call_sym(asm, "sysv_big") and "rdi" in asm),
            "ok" if (has_func_label(asm, "sysv_big") and has_public_sym(asm, "sysv_big")
                     and call_sym(asm, "sysv_big") and "rdi" in asm)
            else "missing sysv_big label/PUBLIC/call or rdi"
        ),
        "24-byte Big uses hidden sret pointer + SysV stack aggregate"
    )

    run_s2_positive(
        tmp, "extern_abi/sysv64_naked",
        {"main.mtm": (
            '#[naked]\n'
            'extern "sysv64" unsafe function sysv_store_sum(out: pointer(i64), a: i64, b: i64, c: i64, d: i64, e: i64): void {\n'
            '    asm {\n'
            '        mov rax, rsi\n'
            '        add rax, rdx\n'
            '        add rax, rcx\n'
            '        add rax, r8\n'
            '        add rax, r9\n'
            '        mov [rdi], rax\n'
            '        ret\n'
            '    }\n'
            '}\n'
            'function main(): i32 {\n'
            '    let out: i64 = 0;\n'
            '    sysv_store_sum(address(out), 2, 3, 4, 5, 7);\n'
            '    print(out);\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "21",
        lambda asm: (
            (has_func_label(asm, "sysv_store_sum") and has_public_sym(asm, "sysv_store_sum")
             and call_sym(asm, "sysv_store_sum") and "mov rax, rsi" in asm
             and "mov [rdi], rax" in asm),
            "ok" if (has_func_label(asm, "sysv_store_sum") and has_public_sym(asm, "sysv_store_sum")
                     and call_sym(asm, "sysv_store_sum") and "mov rax, rsi" in asm
                     and "mov [rdi], rax" in asm)
            else "missing sysv_store_sum label/PUBLIC/call or naked asm body"
        ),
        "#[naked] extern \"sysv64\" body reads SysV regs rdi/rsi/rdx/rcx/r8/r9"
    )

    # 跨 ABI 保存契约：默认 ABI 调用方在调用非默认 ABI 函数前后，自己的被调者保存
    # 寄存器不得被破坏。Win64 默认宿主：调用 extern "sysv64" 时保护 rdi/rsi 与
    # xmm6..xmm15；SysV 默认宿主：调用 extern "win64" 时保护 r12/r13。
    if CAPS["default_abi"] == "win64":
        preserve_src = (
            'let out1: i64 = 0;\n'
            'let out2: i64 = 0;\n'
            'extern "sysv64" function sysv_clobber(a: i64, b: i64): i64 {\n'
            '    return a + b;\n'
            '}\n'
            '#[naked]\n'
            'unsafe function save_rdi_rsi(p: pointer(i64), q: pointer(i64)): void {\n'
            '    asm {\n'
            '        mov [rcx], rdi\n'
            '        mov [rdx], rsi\n'
            '        ret\n'
            '    }\n'
            '}\n'
            'unsafe function main(): i32 {\n'
            '    let r: i64 = 0;\n'
            '    asm {\n'
            '        mov rdi, 111\n'
            '        mov rsi, 222\n'
            '    }\n'
            '    r = sysv_clobber(5, 6);\n'
            '    save_rdi_rsi(address(out1), address(out2));\n'
            '    print(r);\n'
            '    print(out1);\n'
            '    print(out2);\n'
            '    return 0;\n'
            '}\n'
        )

        def preserve_asm_check(asm):
            ok = (call_sym(asm, "sysv_clobber") and "movdqu" in asm and "xmm6" in asm
                  and "xmm15" in asm)
            return (ok, "ok" if ok
                    else "missing sysv_clobber call or movdqu save/restore of xmm6..xmm15")
        preserve_desc = "Win64 caller preserves rdi/rsi and xmm6..xmm15 across SysV call"
    else:
        preserve_src = (
            'let out1: i64 = 0;\n'
            'let out2: i64 = 0;\n'
            'extern "win64" function win_clobber(a: i64, b: i64): i64 {\n'
            '    return a + b;\n'
            '}\n'
            '#[naked]\n'
            'unsafe function snapshot(): void {\n'
            '    asm {\n'
            '        mov qword [out1], r12\n'
            '        mov qword [out2], r13\n'
            '        ret\n'
            '    }\n'
            '}\n'
            'unsafe function main(): i32 {\n'
            '    let r: i64 = 0;\n'
            '    asm {\n'
            '        mov r12, 111\n'
            '        mov r13, 222\n'
            '    }\n'
            '    r = win_clobber(5, 6);\n'
            '    snapshot();\n'
            '    print(r);\n'
            '    print(out1);\n'
            '    print(out2);\n'
            '    return 0;\n'
            '}\n'
        )

        def preserve_asm_check(asm):
            ok = (call_sym(asm, "win_clobber") and "mov r12, 111" in asm
                  and "mov r13, 222" in asm
                  and re.search(r"mov qword \[(?:rel )?out1\], r12\n", asm) is not None
                  and re.search(r"mov qword \[(?:rel )?out2\], r13\n", asm) is not None)
            return (ok, "ok" if ok
                    else "missing win_clobber call or r12/r13 snapshot moves")
        preserve_desc = "SysV caller preserves r12/r13 across Win64 call"

    run_s2_positive(
        tmp, "extern_abi/sysv64_win64_preserve",
        {"main.mtm": preserve_src},
        "main.mtm", "11\n111\n222",
        preserve_asm_check,
        preserve_desc
    )

    run_s2_positive(
        tmp, "extern_abi/efiapi_c_win64_defs",
        {"main.mtm": (
            'extern "C" function c_add(a: i32, b: i32): i32 {\n'
            '    return a + b;\n'
            '}\n'
            'extern "win64" function w_mul(a: i32, b: i32): i32 {\n'
            '    return a * b;\n'
            '}\n'
            'extern "efiapi" function e_add(a: i32, b: i32): i32 {\n'
            '    return a + b;\n'
            '}\n'
            'function apply2(f: function(i32, i32): i32, a: i32, b: i32): i32 {\n'
            '    return f(a, b);\n'
            '}\n'
            'function main(): i32 {\n'
            '    print(c_add(2, 3));\n'
            '    print(w_mul(4, 5));\n'
            '    print(e_add(2, 3));\n'
            '    let fp: function(i32, i32): i32 = address(c_add);\n'
            '    print(apply2(fp, 5, 6));\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "5\n20\n5\n11",
        lambda asm: (
            (has_func_label(asm, "c_add") and has_public_sym(asm, "c_add")
             and has_func_label(asm, "w_mul") and has_public_sym(asm, "w_mul")
             and has_func_label(asm, "e_add") and has_public_sym(asm, "e_add")
             and "matum_fn_c_add" not in asm and "matum_fn_w_mul" not in asm
             and "matum_fn_e_add" not in asm),
            "ok" if (has_func_label(asm, "c_add") and has_public_sym(asm, "c_add")
                     and has_func_label(asm, "w_mul") and has_public_sym(asm, "w_mul")
                     and has_func_label(asm, "e_add") and has_public_sym(asm, "e_add")
                     and "matum_fn_c_add" not in asm and "matum_fn_w_mul" not in asm
                     and "matum_fn_e_add" not in asm)
            else "extern ABI definitions not exported under source name / found matum_fn_ prefix"
        ),
        "C/win64/efiapi definitions export source name + PUBLIC; address(c_add) allowed"
    )

    run_s2_positive(
        tmp, "extern_abi/c_export_module",
        {
            "mod_m.mtm": (
                'namespace m;\n'
                'extern "C" function c_mod_add(a: i64, b: i64): i64 {\n'
                '    return a + b;\n'
                '}\n'
            ),
            "main.mtm": (
                'import "mod_m.mtm" as m;\n'
                'function main(): i32 {\n'
                '    print(m::c_mod_add(20, 22));\n'
                '    return 0;\n'
                '}\n'
            ),
        },
        "main.mtm", "42",
        # 双前端 -S 形态：C11 把导入单元并入同一汇编（定义标签 + PUBLIC）；L2 单单元 -S
        # 只输出根单元（对本单元外定义发 EXTERN，定义与 PUBLIC 在依赖单元 .obj），
        # 故按 S1 export_name/module_prefix_bypass 的既有双前端写法接受 EXTERN + call。
        lambda asm: (
            ((has_func_label(asm, "c_mod_add") and has_public_sym(asm, "c_mod_add"))
             or (tr.asm_has_extern_fn(asm, "c_mod_add") and call_sym(asm, "c_mod_add")))
            and call_sym(asm, "c_mod_add") and "m__c_mod_add" not in asm,
            "ok" if (((has_func_label(asm, "c_mod_add") and has_public_sym(asm, "c_mod_add"))
                      or (tr.asm_has_extern_fn(asm, "c_mod_add") and call_sym(asm, "c_mod_add")))
                     and call_sym(asm, "c_mod_add") and "m__c_mod_add" not in asm)
            else "c_mod_add export/module-prefix-bypass check failed"
        ),
        "non-root module extern \"C\" definition exports c_mod_add without module prefix"
    )

    run_s2_positive(
        tmp, "extern_abi/decl_only_sysv64",
        {"main.mtm": (
            'extern "sysv64" function declared_add2(a: i64, b: i64): i64;\n'
            '#[export_name("declared_add2")]\n'
            'extern "sysv64" function impl_add2(a: i64, b: i64): i64 {\n'
            '    return a + b;\n'
            '}\n'
            'unsafe function main(): i32 {\n'
            '    print(declared_add2(30, 12));\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm", "42",
        lambda asm: (
            (call_sym(asm, "declared_add2") and has_func_label(asm, "declared_add2")
             and has_public_sym(asm, "declared_add2") and "impl_add2" not in asm),
            "ok" if (call_sym(asm, "declared_add2") and has_func_label(asm, "declared_add2")
                     and has_public_sym(asm, "declared_add2") and "impl_add2" not in asm)
            else "declared_add2 declaration-only call / export_name link check failed"
        ),
        "declaration-only extern \"sysv64\" call linked to #[export_name] definition"
    )

    run_linux_interop(tmp)

    # ---- ADR-0053 S2 / S3 negative cases（双前端） ----
    run_s2_compile_error(
        tmp, "err/unknown_abi",
        {"main.mtm": (
            'extern "bogus" function f_bad(): i32 { return 1; }\n'
            'function main(): i32 { return 0; }\n'
        )},
        "main.mtm", "unknown ABI 'bogus'"
    )
    run_s2_compile_error(
        tmp, "err/private_extern_abi",
        {"main.mtm": (
            'private extern "C" function f_priv(): i32 { return 1; }\n'
            'function main(): i32 { return 0; }\n'
        )},
        "main.mtm", "extern ABI function cannot be private or package"
    )
    run_s2_compile_error(
        tmp, "err/package_extern_abi",
        {"main.mtm": (
            'package extern "sysv64" function f_pkg(): i32 { return 1; }\n'
            'function main(): i32 { return 0; }\n'
        )},
        "main.mtm", "extern ABI function cannot be private or package"
    )
    run_s2_compile_error(
        tmp, "err/address_nondefault_abi",
        {"main.mtm": (
            f'extern "{NON_DEFAULT_ABI}" function f_addr(): i64 {{ return 7; }}\n'
            'function main(): i32 {\n'
            '    let fp: function(): i64 = address(f_addr);\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm",
        f"cannot use function 'f_addr' with non-default ABI '{NON_DEFAULT_ABI}' as a function pointer"
    )
    run_s2_compile_error(
        tmp, "err/cast_nondefault_abi",
        {"main.mtm": (
            f'extern "{NON_DEFAULT_ABI}" function f_cast(): i64 {{ return 7; }}\n'
            'function main(): i32 {\n'
            '    let fp: function(): i64 = cast(function(): i64, f_cast);\n'
            '    return 0;\n'
            '}\n'
        )},
        "main.mtm",
        f"cannot use function 'f_cast' with non-default ABI '{NON_DEFAULT_ABI}' as a function pointer"
    )
    run_s2_compile_error(
        tmp, "err/abi_conflict_decls",
        {"main.mtm": (
            'extern "sysv64" function f_conf_decl(a: i64): i64;\n'
            'extern "win64" function f_conf_decl(a: i64): i64;\n'
            'function main(): i32 { return 0; }\n'
        )},
        "main.mtm", "conflicting ABI for function 'f_conf_decl'"
    )
    run_s2_compile_error(
        tmp, "err/abi_conflict_def",
        {"main.mtm": (
            'extern "sysv64" function f_conf_def(a: i64): i64;\n'
            'extern "win64" function f_conf_def(a: i64): i64 {\n'
            '    return a;\n'
            '}\n'
            'function main(): i32 { return 0; }\n'
        )},
        "main.mtm", "conflicting ABI for function 'f_conf_def'"
    )
    run_s2_compile_error(
        tmp, "err/8086_reject_extern_abi",
        {"main.mtm": (
            'extern "sysv64" function f_8086(): void {}\n'
            'function main(): void {}\n'
        )},
        "main.mtm", "'extern \"<abi>\"' is not supported on the 8086-rom target",
        extra_args=["--target=8086-rom"]
    )

payload = {"Passed": passed, "Failed": failed, "Total": passed + failed, "Results": results}
print(f"MATUM_TEST_JSON:{json.dumps(payload, ensure_ascii=False)}")
sys.exit(0 if failed == 0 else 1)
