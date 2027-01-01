import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(root, "tests", "scripts"))
import test_runner as tr  # noqa: E402

CAPS = tr.get_host_caps()
ASM_SYNTAX = CAPS["asm_syntax"]
OBJ_FMT = CAPS["object_format"]
HOST_IS_WINDOWS = CAPS["host_os"] == "windows"
ASM_MODE_LABEL = ("--syntax=masm -f win64" if ASM_SYNTAX == "masm"
                  else f"--syntax=tatum -f {OBJ_FMT}")
COMPILER = os.environ.get("MATUM_COMPILER", "")
if not COMPILER:
    COMPILER = os.path.join(root, "build", "matumc.exe")

TMP_BASE = os.path.join(root, "tests", "_test_tmp", "extern_let")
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
    p = subprocess.run(args, capture_output=True, text=True,
                       encoding="utf-8", errors="replace", cwd=cwd)
    return p.returncode, (p.stdout or "") + (p.stderr or ""), time.time() - t0


def norm(s):
    return (s or "").replace("\r\n", "\n").replace("\r", "\n").strip()


# BUG-064：tatum COFF64 长符号名须写为 Zeros=0 + 二进制字符串表偏移，
# 而不是 ASCII "/N"；逐个探测候选二进制，避免本机旧 release 构建误选。
LONG_NAME = "__matum_coff64_probe_123456"


def tatum_supports_long_names(exe, tmp):
    asm = os.path.join(tmp, "coff64_probe.asm")
    obj = os.path.join(tmp, "coff64_probe.obj")
    with open(asm, "w", encoding="ascii", newline="\n") as f:
        f.write(f".data\nPUBLIC {LONG_NAME}\n{LONG_NAME} DQ 1\nEND\n")
    rc, _, _ = run_cmd([exe, "--syntax=masm", "-f", "win64", "-o", obj, asm], cwd=tmp)
    if rc != 0 or not os.path.isfile(obj):
        return False
    with open(obj, "rb") as f:
        b = f.read()
    if len(b) < 20:
        return False
    symoff, nsym = struct.unpack_from("<II", b, 8)
    stroff = symoff + nsym * 18
    for i in range(nsym):
        e = symoff + i * 18
        if e + 18 > len(b):
            return False
        raw = b[e:e + 8]
        if raw[:4] == b"\0\0\0\0":
            off, = struct.unpack_from("<I", raw, 4)
            if b[stroff + off:stroff + off + len(LONG_NAME)] == LONG_NAME.encode("ascii"):
                return True
    return False


def find_tatum(tmp):
    candidates = []
    env = os.environ.get("MATUM_TATUM", "")
    if env:
        candidates.append(env)
    on_path = shutil.which("tatum.exe") or shutil.which("tatum")
    if on_path:
        candidates.append(os.path.abspath(on_path))
    parent = os.path.dirname(root)
    for rel in [
        ("tatum", "build", "debug", "bin", "tatum.exe"),
        ("tatum", "build", "release", "bin", "tatum.exe"),
        ("tatum", "build", "bin", "tatum.exe"),
        ("tatum", "build-release", "bin", "Release", "tatum.exe"),
        ("tatum", "build", "bin", "Release", "tatum.exe"),
    ]:
        candidates.append(os.path.join(parent, *rel))
    seen = set()
    for exe in candidates:
        if not exe or exe in seen or not os.path.isfile(exe):
            continue
        seen.add(exe)
        if tatum_supports_long_names(exe, tmp):
            return exe
    return ""


def find_tatum_link():
    env = os.environ.get("MATUM_TATUM_LINK", "")
    if env and os.path.isfile(env):
        return env
    on_path = shutil.which("tatum-link.exe") or shutil.which("tatum-link")
    if on_path:
        return os.path.abspath(on_path)
    parent = os.path.dirname(root)
    for rel in [
        ("tatum", "build", "release", "bin", "tatum-link"),
        ("tatum", "build", "debug", "bin", "tatum-link"),
        ("tatum", "build", "bin", "tatum-link"),
        ("tatum", "build", "release", "bin", "tatum-link.exe"),
        ("tatum", "build", "debug", "bin", "tatum-link.exe"),
    ]:
        p = os.path.join(parent, *rel)
        if os.path.isfile(p):
            return p
    return ""


TATUM_LINK = "" if HOST_IS_WINDOWS else find_tatum_link()

# 外部汇编定义（真实链接符号、非 0 初值、链接脚本边界相邻字节）。
# Windows 宿主使用 MASM 语法（与改前逐字节一致）；POSIX/Tatum 宿主使用 Tatum 原生
# 数据指令（`global <sym>` + `db/dw/dd/dq`），符号名与数值一一对应。
EXT_ASM_MASM = """.data
PUBLIC g_e_u8
g_e_u8 DB 5
PUBLIC g_e_u16
g_e_u16 DW 1001
PUBLIC g_e_u32
g_e_u32 DD 70000
PUBLIC g_e_u64
g_e_u64 DQ 1234567890123
PUBLIC g_e_i32
g_e_i32 DD -77
PUBLIC g_e_arr4
g_e_arr4 DB 10, 20, 30, 40
PUBLIC __linker_a
__linker_a DB 11
PUBLIC __linker_b
__linker_b DB 22
PUBLIC g_e_pair
g_e_pair DQ 111, 222
END
"""

EXT_ASM_TATUM = """section .data
global g_e_u8
g_e_u8: db 5
global g_e_u16
g_e_u16: dw 1001
global g_e_u32
g_e_u32: dd 70000
global g_e_u64
g_e_u64: dq 1234567890123
global g_e_i32
g_e_i32: dd -77
global g_e_arr4
g_e_arr4: db 10, 20, 30, 40
global __linker_a
__linker_a: db 11
global __linker_b
__linker_b: db 22
global g_e_pair
g_e_pair: dq 111, 222
"""

run_cases = [
    # (name, must_contain_in_asm, must_not_contain_in_asm)
    ("scalar_rw_widths",
     ["EXTERN g_e_u8:BYTE", "EXTERN g_e_u16:WORD", "EXTERN g_e_u32:DWORD",
      "EXTERN g_e_u64:QWORD", "EXTERN g_e_i32:DWORD"],
     []),
    ("address_and_linker_sym",
     ["EXTERN __linker_a:BYTE"],
     ["EXTERN __linker_b"]),
    ("array_and_struct_ref",
     ["EXTERN g_e_arr4:BYTE", "EXTERN g_e_pair:BYTE"],
     []),
    ("unreferenced_no_extern",
     [],
     ["g_never_defined_a", "g_never_defined_b", "EXTERN"]),
    ("export_public_prefix",
     ["EXTERN g_e_u64:QWORD", "EXTERN g_e_u32:DWORD"],
     ["PUBLIC g_e_u64", "PUBLIC g_e_u32"]),
    ("s2_immut_and_linker_symbol",
     ["EXTERN g_e_u64:QWORD", "EXTERN __linker_a:BYTE", "EXTERN __linker_b:BYTE"],
     []),
]


def build_and_link_run(tmp, cname, src):
    asm = os.path.join(tmp, cname + CAPS["asm_ext"])
    obj = os.path.join(tmp, cname + "_prog" + CAPS["obj_ext"])
    ext_asm = os.path.join(tmp, "ext_defs" + CAPS["asm_ext"])
    ext_obj = os.path.join(tmp, "ext_defs" + CAPS["obj_ext"])
    exe = os.path.join(tmp, cname + CAPS["exe_ext"])
    ext_text = EXT_ASM_MASM if ASM_SYNTAX == "masm" else EXT_ASM_TATUM
    with open(ext_asm, "w", encoding="ascii", newline="\n") as f:
        f.write(ext_text)

    cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", asm, src]
    rc, out, dur = run_cmd(cmd, cwd=tmp)
    if rc != 0:
        return False, rc, out, dur, cmd, ""
    with open(asm, "r", encoding="utf-8", errors="replace") as f:
        asm_txt = f.read()

    if ASM_SYNTAX == "masm":
        tcmd = [TATUM, "--syntax=masm", "-f", "win64", "-o", obj, asm]
        tcmd_ext = [TATUM, "--syntax=masm", "-f", "win64", "-o", ext_obj, ext_asm]
    else:
        tcmd = [TATUM, "--syntax=tatum", "-f", OBJ_FMT, "-o", obj, asm]
        tcmd_ext = [TATUM, "--syntax=tatum", "-f", OBJ_FMT, "-o", ext_obj, ext_asm]
    rc_a, out_a, _ = run_cmd(tcmd, cwd=tmp)
    if rc_a != 0:
        return False, rc_a, out + "\ntatum: " + out_a, dur, cmd, asm_txt
    rc_ea, out_ea, _ = run_cmd(tcmd_ext, cwd=tmp)
    if rc_ea != 0:
        return False, rc_ea, out + "\ntatum ext: " + out_ea, dur, cmd, asm_txt
    if HOST_IS_WINDOWS:
        lcmd = ["link", "/nologo", "/nodefaultlib", "/entry:kernel_main",
                "/subsystem:console", "/out:" + exe, obj, ext_obj, "kernel32.lib"]
    else:
        if not TATUM_LINK:
            return (False, -1, out + "\ntatum-link: not found (set MATUM_TATUM_LINK)",
                    dur, cmd, asm_txt)
        if sys.platform.startswith("linux"):
            # TC-0360：Linux ELF 静态可执行无 PE 那层入口返回包装（kernel32
            # BaseProcessStartup），`ret` 会弹出 argc 当返回地址（实测 RIP=argc
            # → SIGSEGV）。freestanding 契约禁止产物含运行时胶水，进程退出属
            # OS 层职责——由测试提供 `_start` 启动垫片，模拟真实 OS 加载器：
            # 调 kernel_main 后以 exit(2) 系统调用带回返回值。
            start_asm = os.path.join(tmp, "matum_start_shim" + CAPS["asm_ext"])
            start_obj = os.path.join(tmp, "matum_start_shim" + CAPS["obj_ext"])
            with open(start_asm, "w", encoding="ascii", newline="\n") as f:
                f.write(
                    "section .text\n"
                    "extern kernel_main\n"
                    "global _start\n"
                    "_start:\n"
                    "    xor ebp, ebp\n"
                    "    call kernel_main\n"
                    "    mov edi, eax\n"
                    "    mov eax, 60\n"
                    "    syscall\n"
                )
            shim_cmd = [TATUM, "--syntax=tatum", "-f", OBJ_FMT, "-o", start_obj, start_asm]
            rc_sh, out_sh, _ = run_cmd(shim_cmd, cwd=tmp)
            if rc_sh != 0:
                return False, rc_sh, out + "\ntatum shim: " + out_sh, dur, cmd, asm_txt
            lcmd = [TATUM_LINK, "-e", "_start", "-o", exe, start_obj, obj, ext_obj]
        else:
            lcmd = [TATUM_LINK, "-e", "kernel_main", "-o", exe, obj, ext_obj]
    rc_l, out_l, _ = run_cmd(lcmd, cwd=tmp)
    if rc_l != 0:
        return False, rc_l, out + "\nlink: " + out_l, dur, cmd + [" && "] + lcmd, asm_txt
    rc_r, out_r, _ = run_cmd([exe], cwd=tmp)
    return True, rc_r, out_r, dur, cmd, asm_txt


def extern_contract_holds(asm_txt, spec):
    """Evaluate one MASM-shaped contract needle (EXTERN/PUBLIC/plain) on host syntax."""
    if spec.startswith("EXTERN "):
        return tr.asm_has_extern(asm_txt, spec.split()[1].split(":")[0])
    if spec == "EXTERN":
        return re.search(r"(?m)^(EXTERN |extern )", asm_txt) is not None
    if spec.startswith("PUBLIC "):
        return tr.asm_has_public(asm_txt, spec.split()[1])
    return spec in asm_txt


with tempfile.TemporaryDirectory(dir=TMP_BASE) as probe_tmp:
    TATUM = find_tatum(probe_tmp)
if not TATUM:
    msg = "tatum.exe with COFF64 long-name support (BUG-064) not found; set MATUM_TATUM"
    print("  [fail] " + msg)
    payload = {
        "Passed": 0, "Failed": 1, "Total": 1,
        "Results": [{
            "Name": "extern_let/harness", "Type": "extern_let",
            "Expected": "tatum with COFF64 long-name fix", "Actual": msg,
            "Status": "FAIL", "Duration": 0, "Source": "tests/extern_let/test.py",
            "CompileCommand": "", "RunCommand": "", "Input": "",
            "CompileOutput": "", "Tokens": "", "Ast": "", "Ir": "",
        }],
    }
    print("MATUM_TEST_JSON:" + json.dumps(payload, ensure_ascii=False))
    sys.exit(1)
print("  assembler: " + TATUM + " (" + ASM_MODE_LABEL + ")")

with tempfile.TemporaryDirectory(dir=TMP_BASE) as tmp:
    for cname, want_asm, not_asm in run_cases:
        src = os.path.join(root, "tests", "extern_let", cname + ".mtm")
        ok_compile, rc, out, dur, cmd, asm_txt = build_and_link_run(tmp, cname, src)
        problems = []
        if not ok_compile or rc != 0:
            problems.append(f"run exit={rc} compile_or_run_out={norm(out)[:200]!r}")
        if ASM_SYNTAX == "masm":
            for needle in want_asm:
                if needle not in asm_txt:
                    problems.append(f"missing asm {needle!r}")
            for needle in not_asm:
                if needle in asm_txt:
                    problems.append(f"unexpected asm {needle!r}")
        else:
            for spec in want_asm:
                if not extern_contract_holds(asm_txt, spec):
                    problems.append(f"missing asm {spec!r} (host syntax {ASM_SYNTAX})")
            for spec in not_asm:
                if extern_contract_holds(asm_txt, spec):
                    problems.append(f"unexpected asm {spec!r} (host syntax {ASM_SYNTAX})")
        # 同一 extern 符号 EXTERN 行只能出现一次（幂等去重 + 按需去重）
        if asm_txt:
            ext_lines = [ln.strip() for ln in asm_txt.splitlines()
                         if ln.strip().startswith("EXTERN ") or ln.strip() == "extern" or ln.strip().startswith("extern ")]
            data_ext = [ln for ln in ext_lines if not ln.endswith(":PROC")]
            names = [ln.split()[1].split(":")[0] for ln in data_ext]
            if len(names) != len(set(names)):
                problems.append(f"duplicate EXTERN data lines: {data_ext}")
        actual = "ok" if not problems else "; ".join(problems)
        record("extern_let/" + cname, "run", "exit=0 + EXTERN contract", actual,
               not problems, dur, src, " ".join(cmd), out)

    # 负例（compile_error）：同目录 .mtm 文件名与用例名一致
    err_cases = [
        ("err_extern_let_local", "extern let is only allowed at top level", False),
        ("err_extern_let_init", "extern let cannot have an initializer", False),
        ("err_extern_let_no_type", "", False),
        ("err_extern_let_read_not_unsafe", "accessing extern variable 'g_x' requires an unsafe block or function", False),
        ("err_extern_let_write_not_unsafe", "accessing extern variable 'g_x' requires an unsafe block or function", False),
        ("err_extern_let_addr_not_unsafe", "accessing extern variable 'g_x' requires an unsafe block or function", False),
        ("err_extern_let_type_conflict", "conflicting types for extern variable 'g_x'", False),
        ("err_extern_let_vs_let", "duplicate global variable 'g_x'", False),
        ("err_extern_let_8086", "extern let is not supported on the 8086-rom target", True),
        ("err_extern_let_immut_write", "cannot write to immutable extern variable 'g_x'", False),
        ("err_extern_let_immut_write_deref", "cannot write to immutable extern variable 'g_x'", False),
        ("err_extern_let_immut_write_volatile", "cannot write to immutable extern variable 'g_x'", False),
        ("err_extern_let_immut_redecl", "conflicting types for extern variable 'g_x'", False),
        ("err_extern_let_immut_not_unsafe", "accessing extern variable 'g_x' requires an unsafe block or function", False),
        ("err_extern_let_linker_read", "linker symbol '__linker_a' is address-only and cannot be read or written", False),
        ("err_extern_let_linker_write", "linker symbol '__linker_a' is address-only and cannot be read or written", False),
        ("err_extern_let_linker_attr_misplaced", "linker_symbol attribute must precede an extern let declaration", False),
    ]
    for cname, expect, is_8086 in err_cases:
        src = os.path.join(root, "tests", "extern_let", cname + ".mtm")
        if is_8086:
            # 8086 默认产物名派生自输入文件；复制到 tmp 避免污染源目录
            work_src = os.path.join(tmp, cname + ".mtm")
            shutil.copyfile(src, work_src)
            cmd = [COMPILER, "--target=8086-rom", work_src]
            rc, out, dur = run_cmd(cmd, cwd=tmp)
        else:
            asm = os.path.join(tmp, cname + ".asm")
            cmd = [COMPILER, "-S", "-c", asm, src]
            rc, out, dur = run_cmd(cmd, cwd=tmp)
        ok = (rc != 0) and (expect == "" or expect in out)
        record("extern_let/" + cname, "compile_error",
               f"non-zero exit + {expect!r}",
               f"exit={rc}, contains={expect in out}", ok, dur, src,
               " ".join(cmd), out)


payload = {
    "Passed": passed,
    "Failed": failed,
    "Total": passed + failed,
    "Results": results,
}
print("MATUM_TEST_JSON:" + json.dumps(payload, ensure_ascii=False))
sys.exit(0 if failed == 0 else 1)
