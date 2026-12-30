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

# 双前端约定差异（I-05 / ADR-0024 决策 4）：自举前端（bootstrap/l2_stage3.exe）
# 不实现 --ir 转储，且 -S 输出路径与符号命名约定和 C11 前端不同。IS_L2 用于在
# 直跑 l2_stage3.exe 时跳过 C11 专属用例或适配其 CLI。
L2_COMPILER = os.path.join(root, "bootstrap", "l2_stage3.exe") if sys.platform == "win32" \
    else os.path.join(root, "bootstrap", "l2_s3", "l2_stage3")
# Windows 盘符大小写不敏感：os.path.abspath 不会归一化盘符大小写，
# 需用 os.path.normcase 后再比较，否则 env 的小写 c: 与 __file__ 的大写 C:
# 会被误判为不同路径，导致 IS_L2 与 L2 段条件判定错误。
IS_L2 = (os.path.isfile(L2_COMPILER)
         and os.path.normcase(os.path.abspath(L2_COMPILER))
         == os.path.normcase(os.path.abspath(COMPILER)))

TMP_BASE = os.path.join(root, "tests", "_test_tmp", "os_primitives")
os.makedirs(TMP_BASE, exist_ok=True)

sys.path.insert(0, os.path.join(root, "tests", "scripts"))
import test_runner as tr  # noqa: E402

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
        ("atomic_basic", "tests/os_primitives/atomic_basic.mtm",
         "10\n20\n20\n25\n25\n77\n1\n100\n0\n100\n100"),
        ("atomic_width", "tests/os_primitives/atomic_width.mtm",
         "68\n287454123\n171\n171\n172\n287489775\n48879\n-10\n-7\n-5000000000\n9000000000"),
        ("atomic_orderings", "tests/os_primitives/atomic_orderings.mtm",
         "10\n20\n20\n25\n25\n42\n1\n0\n99"),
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
            "unsafe function probe(p: pointer(u16)): u16 {\n"
            "    volatile_write(p, cast(u16, 1));\n"
            "    return volatile_read(p);\n"
            "}\n"
        )
    probe_asm = os.path.join(tmp, "volatile_probe.asm")
    if IS_L2:
        print("[skip] os_primitives/ir_volatile_flag 需要 C11 前端 --ir 转储（自举前端不支持）")
    else:
        cmd = [COMPILER, "--ir", "-S", "-c", probe_asm, probe_src]
        rc, out, dur = run_cmd(cmd)
        ok = (rc == 0) and ("load_ind.volatile" in out) and ("store_ind.volatile" in out)
        record("os_primitives/ir_volatile_flag", "ir",
               "load_ind.volatile + store_ind.volatile in --ir dump",
               f"exit={rc}, load={'load_ind.volatile' in out}, store={'store_ind.volatile' in out}",
               ok, dur, probe_src, " ".join(cmd), out)

    # 4: -S asm: direct mov-based load/store with no helper call.
    # 检查范围限定在被测函数 probe 的 PROC..ENDP（或 Tatum 函数体）内（整份 asm 含
    # 入口胶水与运行时的 call，不属于 volatile 降级本身）。C11 前端符号名为
    # "matum_fn_probe"，自举前端为 "probe"；形态由宿主汇编方言决定。
    asm_path = os.path.join(tmp, "volatile_probe_plain.asm")
    if IS_L2:
        cmd = [COMPILER, "-S", asm_path, probe_src]
    else:
        cmd = [COMPILER, "-S", "-c", asm_path, probe_src]
    rc, out, dur = run_cmd(cmd)
    asm_txt = ""
    if os.path.exists(asm_path):
        asm_txt = open(asm_path, "r", encoding="utf-8", errors="replace").read()
    body = tr.asm_func_body(asm_txt, "probe").lower()
    has_mov = tr.asm_mem("word", "") in body
    mov_desc = tr.asm_mem("word", "").strip()
    ok = (rc == 0) and (body != "") and has_mov and ("call " not in body)
    record("os_primitives/asm_single_mov_no_call", "asm",
           f"exit=0, probe body has direct mov {mov_desc}, no call",
           f"exit={rc}, has_body={body != ''}, has_mov={has_mov}, "
           f"has_call={'call ' in body}",
           ok, dur, probe_src, " ".join(cmd), out)

    # 5: atomic probe for --ir markers and -S instruction audit
    atomic_src = os.path.join(tmp, "atomic_probe.mtm")
    with open(atomic_src, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "let g_a: u32 = 0;\n"
            "unsafe function probe(p: pointer(u32), v: u32): u32 {\n"
            "    atomic_store(p, v, Ordering::SeqCst);\n"
            "    let x: u32 = atomic_load(p, Ordering::SeqCst);\n"
            "    x = atomic_fetch_add(p, cast(u32, 1), Ordering::SeqCst);\n"
            "    x = atomic_exchange(p, v, Ordering::SeqCst);\n"
            "    let ok: bool = atomic_compare_exchange(p, v, cast(u32, 7), Ordering::SeqCst, Ordering::SeqCst);\n"
            "    let q: pointer(u8) = cast(pointer(u8), p);\n"
            "    let b: u8 = atomic_load(q, Ordering::SeqCst);\n"
            "    memory_barrier(Ordering::SeqCst);\n"
            "    return x + cast(u32, ok) + cast(u32, b);\n"
            "}\n"
        )
    atomic_asm = os.path.join(tmp, "atomic_probe.asm")
    if IS_L2:
        print("[skip] os_primitives/ir_atomic_markers 需要 C11 前端 --ir 转储（自举前端不支持）")
    else:
        cmd = [COMPILER, "--ir", "-S", "-c", atomic_asm, atomic_src]
        rc, out, dur = run_cmd(cmd)
        markers = ["load_ind.atomic", "store_ind.atomic", "atomic_fetch_add",
                   "atomic_exchange", "atomic_compare_exchange", "fence"]
        missing = [m for m in markers if m not in out]
        ok = (rc == 0) and not missing
        record("os_primitives/ir_atomic_markers", "ir",
               "all atomic/fence IR markers in --ir dump",
               f"exit={rc}, missing={missing}", ok, dur, atomic_src, " ".join(cmd), out)

    atomic_asm2 = os.path.join(tmp, "atomic_probe_plain.asm")
    if IS_L2:
        cmd = [COMPILER, "-S", atomic_asm2, atomic_src]
    else:
        cmd = [COMPILER, "-S", "-c", atomic_asm2, atomic_src]
    rc, out, dur = run_cmd(cmd)
    asm_txt = ""
    if os.path.exists(atomic_asm2):
        asm_txt = open(atomic_asm2, "r", encoding="utf-8", errors="replace").read()
    body = tr.asm_func_body(asm_txt, "probe").lower()
    need = ["lock xchg", "lock xadd", "lock cmpxchg", "mfence", "sete"]
    miss = [m for m in need if m not in body]
    ok = (rc == 0) and (body != "") and (not miss) and ("call " not in body)
    record("os_primitives/asm_atomic_seq", "asm",
           "probe body has lock xchg/xadd/cmpxchg, mfence, sete, no call",
           f"exit={rc}, has_body={body != ''}, missing={miss}, has_call={'call ' in body}",
           ok, dur, atomic_src, " ".join(cmd), out)

    # 5b: TSO weak ordering probe (store Release -> mov without lock xchg; fence Acquire -> no mfence)
    tso_src = os.path.join(tmp, "atomic_tso_probe.mtm")
    with open(tso_src, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "unsafe function tso_probe(p: pointer(u32), v: u32): u32 {\n"
            "    atomic_store(p, v, Ordering::Release);\n"
            "    memory_barrier(Ordering::Acquire);\n"
            "    let r: u32 = atomic_load(p, Ordering::Acquire);\n"
            "    atomic_store(p, r, Ordering::Relaxed);\n"
            "    return r;\n"
            "}\n"
        )
    if IS_L2:
        print("[skip] os_primitives/ir_atomic_orderings 需要 C11 前端 --ir 转储（自举前端不支持）")
    else:
        tso_ir_asm = os.path.join(tmp, "atomic_tso_ir.asm")
        cmd = [COMPILER, "--ir", "-S", "-c", tso_ir_asm, tso_src]
        rc, out, dur = run_cmd(cmd)
        ord_markers = ["store_ind.atomic.release", "fence.acquire", "load_ind.atomic.acquire", "store_ind.atomic.relaxed"]
        ord_miss = [m for m in ord_markers if m not in out]
        ok = (rc == 0) and not ord_miss
        record("os_primitives/ir_atomic_orderings", "ir",
               "weak ordering suffixes in --ir dump",
               f"exit={rc}, missing={ord_miss}", ok, dur, tso_src, " ".join(cmd), out)

    tso_asm = os.path.join(tmp, "atomic_tso_probe.asm")
    cmd = [COMPILER, "-S", tso_asm, tso_src] if IS_L2 else [COMPILER, "-S", "-c", tso_asm, tso_src]
    rc, out, dur = run_cmd(cmd)
    tso_txt = open(tso_asm, "r", encoding="utf-8", errors="replace").read() if os.path.exists(tso_asm) else ""
    tbody = tr.asm_func_body(tso_txt, "tso_probe").lower()
    ok = (rc == 0) and (tbody != "") and ("lock xchg" not in tbody) and ("mfence" not in tbody)
    record("os_primitives/asm_atomic_tso_weak", "asm",
           "tso_probe has no lock xchg and no mfence",
           f"exit={rc}, has_body={tbody != ''}, has_lock_xchg={'lock xchg' in tbody}, has_mfence={'mfence' in tbody}",
           ok, dur, tso_src, " ".join(cmd), out)

    # 6-15: compile_error cases (must fail with the specific diagnostic text)
    err_cases = [
        ("err_volatile_read_nonptr", "volatile_read() requires a pointer"),
        ("err_volatile_write_nonptr", "volatile_write() requires a pointer"),
        ("err_volatile_read_arity", "volatile_read() requires 1 argument"),
        ("err_volatile_write_arity", "volatile_write() requires 2 arguments"),
        ("err_volatile_read_float", "volatile_read() requires an integer pointer"),
        ("err_volatile_write_float", "volatile_write() requires an integer pointer"),
        ("err_atomic_load_nonptr", "atomic_load() requires a pointer"),
        ("err_atomic_load_arity", "atomic_load() requires 2 arguments"),
        ("err_atomic_load_float", "atomic_load() requires an integer pointer"),
        ("err_atomic_store_nonptr", "atomic_store() requires a pointer"),
        ("err_atomic_store_arity", "atomic_store() requires 3 arguments"),
        ("err_atomic_store_float", "atomic_store() requires an integer pointer"),
        ("err_atomic_exchange_float", "atomic_exchange() requires an integer pointer"),
        ("err_atomic_fetch_add_arity", "atomic_fetch_add() requires 3 arguments"),
        ("err_atomic_cmpxchg_arity", "atomic_compare_exchange() requires 5 arguments"),
        ("err_memory_barrier_arity", "memory_barrier() requires 1 argument"),
        ("err_atomic_order_invalid", "invalid atomic memory ordering"),
        ("err_atomic_order_load_release", "atomic_load() does not allow Release or AcqRel ordering"),
        ("err_atomic_order_store_acquire", "atomic_store() does not allow Acquire or AcqRel ordering"),
        ("err_atomic_order_cmpxchg_fail", "atomic_compare_exchange() failure ordering must be Relaxed, Acquire, or SeqCst and not stronger than success ordering"),
        ("err_atomic_order_fence_relaxed", "memory_barrier() does not allow Relaxed ordering"),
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
            "unsafe function kernel_main(): void {\n"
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
    has_kernel_main = tr.asm_has_public(fs_txt, "kernel_main")
    ok = ((rc == 0) and has_kernel_main
          and ("ExitProcess" not in fs_txt) and ("matum_start" not in fs_txt))
    record("os_primitives/freestanding_compile", "freestanding",
           "exit=0, PUBLIC kernel_main, no Win32 glue",
           f"exit={rc}, has_kernel_main={has_kernel_main}",
           ok, dur, fs_src, " ".join(cmd), out)

    # 16: freestanding target compiles atomic builtins to inline lock/mfence
    afs_src = os.path.join(tmp, "atomic_freestanding.mtm")
    with open(afs_src, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "unsafe function kernel_main(): void {\n"
            "    let p: pointer(u32) = cast(pointer(u32), 0xB8000);\n"
            "    atomic_store(p, cast(u32, 0x0F41), Ordering::SeqCst);\n"
            "    let v: u32 = atomic_fetch_add(p, cast(u32, 1), Ordering::SeqCst);\n"
            "    let ok: bool = atomic_compare_exchange(p, v, cast(u32, 0x1F42), Ordering::SeqCst, Ordering::SeqCst);\n"
            "    memory_barrier(Ordering::SeqCst);\n"
            "    return;\n"
            "}\n"
        )
    afs_asm = os.path.join(tmp, "atomic_freestanding.asm")
    cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", afs_asm, afs_src]
    rc, out, dur = run_cmd(cmd)
    afs_txt = ""
    if os.path.exists(afs_asm):
        afs_txt = open(afs_asm, "r", encoding="utf-8", errors="replace").read()
    alow = afs_txt.lower()
    has_kernel_main = tr.asm_has_public(afs_txt, "kernel_main")
    ok = ((rc == 0) and has_kernel_main
          and ("ExitProcess" not in afs_txt) and ("matum_start" not in afs_txt)
          and ("lock xadd" in alow) and ("mfence" in alow))
    record("os_primitives/freestanding_atomic", "freestanding",
           "exit=0, PUBLIC kernel_main, lock xadd + mfence, no Win32 glue",
           f"exit={rc}, has_kernel_main={has_kernel_main}, "
           f"has_lock_xadd={'lock xadd' in alow}, has_mfence={'mfence' in alow}",
           ok, dur, afs_src, " ".join(cmd), out)

# 双前端一致性（I-05 / ADR-0024 决策 4）：同一批语义用例用自举前端
# bootstrap/l2_stage3.exe（由 bootstrap.ps1 -Mode l2 构建）再跑一遍。
# （L2_COMPILER 已在文件顶部定义，此处复用。）
if (os.path.isfile(L2_COMPILER)
        and os.path.normcase(os.path.abspath(L2_COMPILER))
        != os.path.normcase(os.path.abspath(COMPILER))):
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
                "unsafe function kernel_main(): void {\n"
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
        has_kernel_main = tr.asm_has_public(fs_txt, "kernel_main")
        ok = ((rc == 0) and has_kernel_main
              and ("ExitProcess" not in fs_txt) and ("matum_start" not in fs_txt))
        record("os_primitives_l2/freestanding_compile", "freestanding",
               "exit=0, PUBLIC kernel_main, no Win32 glue",
               f"exit={rc}, has_kernel_main={has_kernel_main}",
               ok, dur, fs_src, " ".join(cmd), out)

        # L2 atomic asm audit: same inline locked instructions as C11
        abody = ""
        l2_atomic_src = os.path.join(tmp, "l2_atomic_probe.mtm")
        with open(l2_atomic_src, "w", encoding="utf-8", newline="\n") as f:
            f.write(
                "let g_a: u32 = 0;\n"
                "unsafe function probe(p: pointer(u32), v: u32): u32 {\n"
                "    atomic_store(p, v, Ordering::SeqCst);\n"
                "    let x: u32 = atomic_load(p, Ordering::SeqCst);\n"
                "    x = atomic_fetch_add(p, cast(u32, 1), Ordering::SeqCst);\n"
                "    x = atomic_exchange(p, v, Ordering::SeqCst);\n"
                "    let ok: bool = atomic_compare_exchange(p, v, cast(u32, 7), Ordering::SeqCst, Ordering::SeqCst);\n"
                "    let q: pointer(u8) = cast(pointer(u8), p);\n"
                "    let b: u8 = atomic_load(q, Ordering::SeqCst);\n"
                "    memory_barrier(Ordering::SeqCst);\n"
                "    return x + cast(u32, ok) + cast(u32, b);\n"
                "}\n"
            )
        l2_path = os.path.join(tmp, "l2_atomic_probe.asm")
        # 自举前端 mode==1 取 -S 后的位置参数作为输出路径（-S -c 会忽略 -c）
        cmd = [L2_COMPILER, "-S", l2_path, l2_atomic_src]
        rc, out, dur = run_cmd(cmd)
        l2_asm = ""
        if os.path.exists(l2_path):
            l2_asm = open(l2_path, "r", encoding="utf-8", errors="replace").read()
        abody = tr.asm_func_body(l2_asm, "probe").lower()
        miss2 = [m for m in ["lock xchg", "lock xadd", "lock cmpxchg", "mfence", "sete"]
                 if m not in abody]
        ok = (rc == 0) and (abody != "") and (not miss2) and ("call " not in abody)
        record("os_primitives_l2/asm_atomic_seq", "asm",
               "probe body has lock xchg/xadd/cmpxchg, mfence, sete, no call",
               f"exit={rc}, has_body={abody != ''}, missing={miss2}, has_call={'call ' in abody}",
               ok, dur, l2_atomic_src, " ".join(cmd), out)

        l2_tso_src = os.path.join(tmp, "l2_atomic_tso_probe.mtm")
        with open(l2_tso_src, "w", encoding="utf-8", newline="\n") as f:
            f.write(
                "unsafe function tso_probe(p: pointer(u32), v: u32): u32 {\n"
                "    atomic_store(p, v, Ordering::Release);\n"
                "    memory_barrier(Ordering::Acquire);\n"
                "    let r: u32 = atomic_load(p, Ordering::Acquire);\n"
                "    atomic_store(p, r, Ordering::Relaxed);\n"
                "    return r;\n"
                "}\n"
            )
        l2_tso_asm = os.path.join(tmp, "l2_atomic_tso_probe.asm")
        cmd = [L2_COMPILER, "-S", l2_tso_asm, l2_tso_src]
        rc, out, dur = run_cmd(cmd)
        l2_tso_txt = open(l2_tso_asm, "r", encoding="utf-8", errors="replace").read() if os.path.exists(l2_tso_asm) else ""
        l2_tbody = tr.asm_func_body(l2_tso_txt, "tso_probe").lower()
        ok = (rc == 0) and (l2_tbody != "") and ("lock xchg" not in l2_tbody) and ("mfence" not in l2_tbody)
        record("os_primitives_l2/asm_atomic_tso_weak", "asm",
               "tso_probe has no lock xchg and no mfence",
               f"exit={rc}, has_body={l2_tbody != ''}, has_lock_xchg={'lock xchg' in l2_tbody}, has_mfence={'mfence' in l2_tbody}",
               ok, dur, l2_tso_src, " ".join(cmd), out)

        afs_src = os.path.join(tmp, "atomic_freestanding.mtm")
        with open(afs_src, "w", encoding="utf-8", newline="\n") as f:
            f.write(
                "unsafe function kernel_main(): void {\n"
                "    let p: pointer(u32) = cast(pointer(u32), 0xB8000);\n"
                "    atomic_store(p, cast(u32, 0x0F41), Ordering::SeqCst);\n"
                "    let v: u32 = atomic_fetch_add(p, cast(u32, 1), Ordering::SeqCst);\n"
                "    let ok: bool = atomic_compare_exchange(p, v, cast(u32, 0x1F42), Ordering::SeqCst, Ordering::SeqCst);\n"
                "    memory_barrier(Ordering::SeqCst);\n"
                "    return;\n"
                "}\n"
            )
        afs_asm = os.path.join(tmp, "atomic_freestanding.asm")
        cmd = [L2_COMPILER, "--target=x64-freestanding", "-S", "-c", afs_asm, afs_src]
        rc, out, dur = run_cmd(cmd)
        afs_txt = ""
        if os.path.exists(afs_asm):
            afs_txt = open(afs_asm, "r", encoding="utf-8", errors="replace").read()
        alow = afs_txt.lower()
        has_kernel_main = tr.asm_has_public(afs_txt, "kernel_main")
        ok = ((rc == 0) and has_kernel_main
              and ("ExitProcess" not in afs_txt) and ("matum_start" not in afs_txt)
              and ("lock xadd" in alow) and ("mfence" in alow))
        record("os_primitives_l2/freestanding_atomic", "freestanding",
               "exit=0, PUBLIC kernel_main, lock xadd + mfence, no Win32 glue",
               f"exit={rc}, has_kernel_main={has_kernel_main}, "
               f"has_lock_xadd={'lock xadd' in alow}, has_mfence={'mfence' in alow}",
               ok, dur, afs_src, " ".join(cmd), out)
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
