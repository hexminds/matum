import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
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


# 外部汇编定义（真实链接符号、非 0 初值、链接脚本边界相邻字节）。
EXT_ASM = """.data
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
]


def build_and_link_run(tmp, cname, src):
    asm = os.path.join(tmp, cname + ".asm")
    obj = os.path.join(tmp, cname + "_prog.obj")
    ext_asm = os.path.join(tmp, "ext_defs.asm")
    ext_obj = os.path.join(tmp, "ext_defs.obj")
    exe = os.path.join(tmp, cname + ".exe")
    with open(ext_asm, "w", encoding="ascii", newline="\n") as f:
        f.write(EXT_ASM)

    cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", asm, src]
    rc, out, dur = run_cmd(cmd, cwd=tmp)
    if rc != 0:
        return False, rc, out, dur, cmd, ""
    with open(asm, "r", encoding="utf-8", errors="replace") as f:
        asm_txt = f.read()

    rc_a, out_a, _ = run_cmd(["ml64", "/nologo", "/c", "/Fo", obj, asm], cwd=tmp)
    if rc_a != 0:
        return False, rc_a, out + "\nml64: " + out_a, dur, cmd, asm_txt
    rc_ea, out_ea, _ = run_cmd(["ml64", "/nologo", "/c", "/Fo", ext_obj, ext_asm], cwd=tmp)
    if rc_ea != 0:
        return False, rc_ea, out + "\nml64 ext: " + out_ea, dur, cmd, asm_txt
    lcmd = ["link", "/nologo", "/nodefaultlib", "/entry:kernel_main",
            "/subsystem:console", "/out:" + exe, obj, ext_obj, "kernel32.lib"]
    rc_l, out_l, _ = run_cmd(lcmd, cwd=tmp)
    if rc_l != 0:
        return False, rc_l, out + "\nlink: " + out_l, dur, cmd + [" && "] + lcmd, asm_txt
    rc_r, out_r, _ = run_cmd([exe], cwd=tmp)
    return True, rc_r, out_r, dur, cmd, asm_txt


with tempfile.TemporaryDirectory(dir=TMP_BASE) as tmp:
    for cname, want_asm, not_asm in run_cases:
        src = os.path.join(root, "tests", "extern_let", cname + ".mtm")
        ok_compile, rc, out, dur, cmd, asm_txt = build_and_link_run(tmp, cname, src)
        problems = []
        if not ok_compile or rc != 0:
            problems.append(f"run exit={rc} compile_or_run_out={norm(out)[:200]!r}")
        for needle in want_asm:
            if needle not in asm_txt:
                problems.append(f"missing asm {needle!r}")
        for needle in not_asm:
            if needle in asm_txt:
                problems.append(f"unexpected asm {needle!r}")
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
