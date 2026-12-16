import json
import os
import subprocess
import sys
import tempfile
import time

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
COMPILER = os.environ.get("MATUM_COMPILER", "")
if not COMPILER:
    COMPILER = os.path.join(root, "build", "matumc.exe")

TMP_BASE = os.path.join(root, "tests", "_test_tmp", "os_primitives")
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


def run_cmd(args):
    t0 = time.time()
    p = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace")
    return p.returncode, (p.stdout or "") + (p.stderr or ""), time.time() - t0


def norm(s):
    return (s or "").replace("\r\n", "\n").replace("\r", "\n").strip()


with tempfile.TemporaryDirectory(dir=TMP_BASE) as tmp:
    # 1-2: run cases (host win64): single sized load/store across widths
    run_cases = [
        ("volatile_basic", "tests/os_primitives/volatile_basic.mtm",
         "200\n50000\n305419896\n1234567890123\n-123456\n-9876543210"),
        ("volatile_width", "tests/os_primitives/volatile_width.mtm",
         "287454123\n171\n287489775\n48879"),
    ]
    for cname, rel, expect in run_cases:
        src = os.path.join(root, rel)
        exe = os.path.join(tmp, cname + ".exe")
        cmd = [COMPILER, "-o", exe, src]
        rc, out, dur = run_cmd(cmd)
        if rc == 0:
            rc2, rout, _ = run_cmd([exe])
            actual = f"exit={rc2}, out={norm(rout)!r}"
            ok = (rc2 == 0) and (norm(rout) == expect)
        else:
            actual = f"compile exit={rc}: {norm(out)[:200]!r}"
            ok = False
        record("os_primitives/" + cname, "run", expect.replace("\n", "\\n"),
               actual, ok, dur, src, " ".join(cmd), out)

    # 3: --ir dump must show the IRF_VOLATILE marker on load_ind/store_ind
    probe_src = os.path.join(tmp, "volatile_probe.mtm")
    with open(probe_src, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "let g_v: u16 = 0;\n"
            "function probe(p: pointer(u16)): u16 {\n"
            "    volatile_write(p, cast(u16, 1));\n"
            "    return volatile_read(p);\n"
            "}\n"
        )
    probe_asm = os.path.join(tmp, "volatile_probe.asm")
    cmd = [COMPILER, "--ir", "-S", "-c", probe_asm, probe_src]
    rc, out, dur = run_cmd(cmd)
    ok = (rc == 0) and ("load_ind.volatile" in out) and ("store_ind.volatile" in out)
    record("os_primitives/ir_volatile_flag", "ir",
           "load_ind.volatile + store_ind.volatile in --ir dump",
           f"exit={rc}, load={'load_ind.volatile' in out}, store={'store_ind.volatile' in out}",
           ok, dur, probe_src, " ".join(cmd), out)

    # 4: -S asm: direct mov-based load/store with no helper call.
    # 检查范围限定在被测函数 matum_fn_probe 的 PROC..ENDP 体内（整份 asm 含
    # 入口胶水与运行时的 call，不属于 volatile 降级本身）。
    asm_path = os.path.join(tmp, "volatile_probe_plain.asm")
    cmd = [COMPILER, "-S", "-c", asm_path, probe_src]
    rc, out, dur = run_cmd(cmd)
    asm_txt = ""
    if os.path.exists(asm_path):
        asm_txt = open(asm_path, "r", encoding="utf-8", errors="replace").read()
    body = ""
    start = asm_txt.find("matum_fn_probe PROC")
    end = asm_txt.find("matum_fn_probe ENDP")
    if start >= 0 and end > start:
        body = asm_txt[start:end].lower()
    ok = (rc == 0) and (body != "") and ("word ptr" in body) and ("call " not in body)
    record("os_primitives/asm_single_mov_no_call", "asm",
           "exit=0, probe body has direct mov word ptr, no call",
           f"exit={rc}, has_body={body != ''}, has_mov={'word ptr' in body}, "
           f"has_call={'call ' in body}",
           ok, dur, probe_src, " ".join(cmd), out)

    # 5-10: compile_error cases (must fail with the specific diagnostic text)
    err_cases = [
        ("err_volatile_read_nonptr", "volatile_read() requires a pointer"),
        ("err_volatile_write_nonptr", "volatile_write() requires a pointer"),
        ("err_volatile_read_arity", "volatile_read() requires 1 argument"),
        ("err_volatile_write_arity", "volatile_write() requires 2 arguments"),
        ("err_volatile_read_float", "volatile_read() requires an integer pointer"),
        ("err_volatile_write_float", "volatile_write() requires an integer pointer"),
    ]
    for cname, expect in err_cases:
        src = os.path.join(root, "tests", "os_primitives", cname + ".mtm")
        asm = os.path.join(tmp, cname + ".asm")
        cmd = [COMPILER, "-S", "-c", asm, src]
        rc, out, dur = run_cmd(cmd)
        ok = (rc != 0) and (expect in out)
        record("os_primitives/" + cname, "compile_error",
               f"non-zero exit + {expect!r}",
               f"exit={rc}, contains={expect in out}", ok, dur, src, " ".join(cmd), out)

    # 11: freestanding target compiles volatile builtins cleanly (-S)
    fs_src = os.path.join(tmp, "volatile_freestanding.mtm")
    with open(fs_src, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "function kernel_main(): void {\n"
            "    let p: pointer(u16) = cast(pointer(u16), 0xB8000);\n"
            "    volatile_write(p, cast(u16, 0x0F41));\n"
            "    let v: u16 = volatile_read(p);\n"
            "    volatile_write(p, v);\n"
            "    return;\n"
            "}\n"
        )
    fs_asm = os.path.join(tmp, "volatile_freestanding.asm")
    cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", fs_asm, fs_src]
    rc, out, dur = run_cmd(cmd)
    fs_txt = ""
    if os.path.exists(fs_asm):
        fs_txt = open(fs_asm, "r", encoding="utf-8", errors="replace").read()
    ok = ((rc == 0) and ("PUBLIC kernel_main" in fs_txt)
          and ("ExitProcess" not in fs_txt) and ("matum_start" not in fs_txt))
    record("os_primitives/freestanding_compile", "freestanding",
           "exit=0, PUBLIC kernel_main, no Win32 glue",
           f"exit={rc}, has_kernel_main={'PUBLIC kernel_main' in fs_txt}",
           ok, dur, fs_src, " ".join(cmd), out)

# 双前端一致性（I-05 / ADR-0024 决策 4）：同一批语义用例用自举前端
# bootstrap/l2_stage3.exe（由 bootstrap.ps1 -Mode l2 构建）再跑一遍。
L2_COMPILER = os.path.join(root, "bootstrap", "l2_stage3.exe")
if os.path.isfile(L2_COMPILER) and os.path.abspath(L2_COMPILER) != os.path.abspath(COMPILER):
    with tempfile.TemporaryDirectory(dir=TMP_BASE) as tmp:
        for cname, rel, expect in run_cases:
            src = os.path.join(root, rel)
            exe = os.path.join(tmp, cname + ".exe")
            cmd = [L2_COMPILER, "-o", exe, src]
            rc, out, dur = run_cmd(cmd)
            if rc == 0:
                rc2, rout, _ = run_cmd([exe])
                actual = f"exit={rc2}, out={norm(rout)!r}"
                ok = (rc2 == 0) and (norm(rout) == expect)
            else:
                actual = f"compile exit={rc}: {norm(out)[:200]!r}"
                ok = False
            record("os_primitives_l2/" + cname, "run", expect.replace("\n", "\\n"),
                   actual, ok, dur, src, " ".join(cmd), out)

        for cname, expect in err_cases:
            src = os.path.join(root, "tests", "os_primitives", cname + ".mtm")
            asm = os.path.join(tmp, cname + ".asm")
            cmd = [L2_COMPILER, "-S", "-c", asm, src]
            rc, out, dur = run_cmd(cmd)
            ok = (rc != 0) and (expect in out)
            record("os_primitives_l2/" + cname, "compile_error",
                   f"non-zero exit + {expect!r}",
                   f"exit={rc}, contains={expect in out}", ok, dur, src,
                   " ".join(cmd), out)

        fs_src = os.path.join(tmp, "volatile_freestanding.mtm")
        with open(fs_src, "w", encoding="utf-8", newline="\n") as f:
            f.write(
                "function kernel_main(): void {\n"
                "    let p: pointer(u16) = cast(pointer(u16), 0xB8000);\n"
                "    volatile_write(p, cast(u16, 0x0F41));\n"
                "    let v: u16 = volatile_read(p);\n"
                "    volatile_write(p, v);\n"
                "    return;\n"
                "}\n"
            )
        fs_asm = os.path.join(tmp, "volatile_freestanding.asm")
        cmd = [L2_COMPILER, "--target=x64-freestanding", "-S", "-c", fs_asm, fs_src]
        rc, out, dur = run_cmd(cmd)
        fs_txt = ""
        if os.path.exists(fs_asm):
            fs_txt = open(fs_asm, "r", encoding="utf-8", errors="replace").read()
        ok = ((rc == 0) and ("PUBLIC kernel_main" in fs_txt)
              and ("ExitProcess" not in fs_txt) and ("matum_start" not in fs_txt))
        record("os_primitives_l2/freestanding_compile", "freestanding",
               "exit=0, PUBLIC kernel_main, no Win32 glue",
               f"exit={rc}, has_kernel_main={'PUBLIC kernel_main' in fs_txt}",
               ok, dur, fs_src, " ".join(cmd), out)
else:
    print("[skip] os_primitives_l2 需要 bootstrap/l2_stage3.exe（由 bootstrap.ps1 -Mode l2 生成）")

payload = {
    "Passed": passed,
    "Failed": failed,
    "Total": passed + failed,
    "Results": results,
}
print("MATUM_TEST_JSON:" + json.dumps(payload, ensure_ascii=False))
sys.exit(0 if failed == 0 else 1)
