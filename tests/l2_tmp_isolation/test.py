"""临时目录隔离与并发编译回归套件（BUG-067 / TC-0169；BUG-071 / TC-0174；BUG-073 / TC-0176）。

双前端通用：C11 与 L2 自举前端都应在 -o 模式下把内部过渡 .asm/.obj
放入进程私有临时工作目录，输出目录只留调用方要求的产物；同时保持
-S -c <asm> 与 --manifest 的模块 .asm/.mtmi 输出路径契约不变。

TC-0174 / BUG-071 追加：非 -S 模式不再把中间汇编写在源文件旁
（hosted 默认与 -o、裸机 .obj、8086-rom .bin；C11 另含 KEX 与 -S 默认派生）。
TC-0176 / BUG-073 追加：L2 的 freestanding .obj 与 8086-rom .bin 同样不再
在源文件旁留下过渡 .asm。
"""
import concurrent.futures
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(root, "tests", "scripts"))
import test_runner as tr  # noqa: E402
EXE_EXT = ".exe" if os.name == "nt" else ""
# TC-0360: Windows 宿主 matumc 默认发射 `.asm`，POSIX（Darwin/Linux）发射 `.s`。
ASM_EXT = ".asm" if os.name == "nt" else ".s"
COMPILER = os.environ.get("MATUM_COMPILER", "") or os.path.join(root, "build", "release", "matumc-stage0" + EXE_EXT)
TMP_BASE = os.path.join(root, "tests", "_test_tmp", "l2_tmp_isolation")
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


def file_set(d):
    return sorted(os.listdir(d))


def uniq(items):
    return sorted(set(items))


with tempfile.TemporaryDirectory(dir=TMP_BASE) as tmp:
    # 1: -o 单源文件：输出目录只允许最终 exe，禁止内部 .asm/.obj 残留
    src = "tests/basics/HelloWorld.mtm"
    d1 = os.path.join(tmp, "single")
    os.makedirs(d1)
    exe1 = os.path.join(d1, "hello" + EXE_EXT)
    cmd1 = [COMPILER, "-o", exe1, src]
    rc, out, dur = run_cmd(cmd1)
    run_rc, run_out, _ = run_cmd([exe1]) if rc == 0 and os.path.isfile(exe1) else (1, "", 0)
    files1 = file_set(d1)
    expect1 = ["hello" + EXE_EXT]
    ok1 = rc == 0 and run_rc == 0 and run_out.strip() == "Hello, World!" and files1 == expect1
    record("tmp_isolation/single_no_intermediates", "run",
           f"exit=0, output='Hello, World!', files={expect1}",
           f"exit={rc}, run_exit={run_rc}, output={run_out.strip()!r}, files={files1}",
           ok1, dur, src, " ".join(cmd1), out)

    # 2: 6 路并发 -o 编译：每路输出目录都只留 exe，且产物可执行
    def compile_one(i):
        cdir = os.path.join(tmp, f"conc_{i}")
        os.makedirs(cdir)
        cexe = os.path.join(cdir, f"c{i}" + EXE_EXT)
        ccmd = [COMPILER, "-o", cexe, src]
        crc, cout, cdur = run_cmd(ccmd)
        rrc, rout, _ = run_cmd([cexe]) if crc == 0 and os.path.isfile(cexe) else (1, "", 0)
        return i, crc, cout, cdur, rrc, rout.strip(), file_set(cdir), " ".join(ccmd)

    t0 = time.time()
    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
        conc = list(pool.map(compile_one, range(6)))
    cdur = time.time() - t0
    bad = [c for c in conc if c[1] != 0 or c[4] != 0 or c[5] != "Hello, World!"
           or c[6] != [f"c{c[0]}" + EXE_EXT]]
    record("tmp_isolation/concurrent_six", "run",
           "6/6 exit=0, output='Hello, World!', each dir contains only its exe",
           "; ".join(f"{c[0]}:compile={c[1]},run={c[4]},out={c[5]!r},files={c[6]}" for c in bad)
           if bad else "6/6 ok",
           not bad, cdur, src, "6 parallel -o compiles",
           "\n".join(c[2] for c in bad))

    # 3: 显式 -S -c <asm> 契约保持不变
    d3 = os.path.join(tmp, "explicit_s")
    os.makedirs(d3)
    asm3 = os.path.join(d3, "hello.asm")
    cmd3 = [COMPILER, "-S", "-c", asm3, src]
    rc, out, dur = run_cmd(cmd3)
    files3 = file_set(d3)
    size3 = os.path.getsize(asm3) if os.path.isfile(asm3) else 0
    ok3 = rc == 0 and files3 == ["hello.asm"] and size3 > 0
    record("tmp_isolation/explicit_S_asm_preserved", "run",
           "exit=0, files=['hello.asm'], size>0",
           f"exit={rc}, files={files3}, size={size3}",
           ok3, dur, src, " ".join(cmd3), out)

    # 4: --manifest 模块 .asm/.mtmi 契约保持不变，内部过渡 .asm/.obj 不残留
    d4 = os.path.join(tmp, "manifest")
    os.makedirs(d4)
    m_src = "tests/multimod/pkg_ok/matum.toml"
    m_asm = os.path.join(d4, "pkg_ok" + ASM_EXT)
    m_exe = os.path.join(d4, "pkg_ok" + EXE_EXT)
    cmd4 = [COMPILER, "--manifest", m_src, "-c", m_asm, "-o", m_exe]
    rc, out, dur = run_cmd(cmd4)
    run_rc, run_out, _ = run_cmd([m_exe]) if rc == 0 and os.path.isfile(m_exe) else (1, "", 0)
    files4 = file_set(d4)
    expect4 = sorted(["app" + ASM_EXT, "app.mtmi", "core_mod" + ASM_EXT, "core_mod.mtmi", "pkg_ok" + EXE_EXT])
    ok4 = (rc == 0 and run_rc == 0 and run_out.strip() == "42"
           and files4 == expect4
           and all(os.path.getsize(os.path.join(d4, f)) > 0 for f in expect4))
    record("tmp_isolation/manifest_mtmi_contract_preserved", "run",
           f"exit=0, output='42', files={expect4}",
           f"exit={rc}, run_exit={run_rc}, output={run_out.strip()!r}, files={files4}",
           ok4, dur, m_src, " ".join(cmd4), out)

    # ---- TC-0174 / BUG-071：非 -S 模式的中间汇编不得落在源目录（ADR-0052） ----
    # 每个用例先把源文件复制进独立临时源目录，再比较编译前后的文件集合——
    # 直接在 tests/ 原目录比较会漏掉「被重写」的情况。
    is_l2 = tr.is_self_hosted_compiler(COMPILER)
    hello_src = os.path.join(root, "tests", "basics", "HelloWorld.mtm")

    def new_dirs(tag):
        d = os.path.join(tmp, tag)
        s = os.path.join(d, "src")
        o = os.path.join(d, "out")
        os.makedirs(s)
        os.makedirs(o)
        return s, o

    # 5: hosted -o 到另一目录：源目录不被写入（不出现 <输入>.asm），输出目录只有 exe
    s5, o5 = new_dirs("beside_source")
    src5 = os.path.join(s5, "HelloWorld.mtm")
    shutil.copy(hello_src, src5)
    before5 = file_set(s5)
    exe5 = os.path.join(o5, "hello" + EXE_EXT)
    cmd5 = [COMPILER, "-o", exe5, src5]
    rc, out, dur = run_cmd(cmd5)
    run_rc, run_out, _ = run_cmd([exe5]) if rc == 0 and os.path.isfile(exe5) else (1, "", 0)
    src_after5, out_after5 = file_set(s5), file_set(o5)
    ok5 = (rc == 0 and run_rc == 0 and run_out.strip() == "Hello, World!"
           and src_after5 == before5 and out_after5 == ["hello" + EXE_EXT])
    record("tmp_isolation/single_no_asm_beside_source", "run",
           "exit=0, output='Hello, World!', src dir=['HelloWorld.mtm'], out dir=['hello" + EXE_EXT + "']",
           f"exit={rc}, run_exit={run_rc}, output={run_out.strip()!r}, src={src_after5}, out={out_after5}",
           ok5, dur, src5, " ".join(cmd5), out)

    # 6: 编译失败（-o）：退出非 0，源目录与输出目录都没有 .asm
    s6, o6 = new_dirs("failed_build")
    src6 = os.path.join(s6, "bad.mtm")
    with open(src6, "w", encoding="utf-8") as f:
        f.write("function main(): i32 { return missing_symbol; }\n")
    before6 = file_set(s6)
    exe6 = os.path.join(o6, "bad.exe")
    cmd6 = [COMPILER, "-o", exe6, src6]
    rc, out, dur = run_cmd(cmd6)
    src_after6, out_after6 = file_set(s6), file_set(o6)
    ok6 = rc != 0 and src_after6 == before6 and out_after6 == []
    record("tmp_isolation/failed_build_no_asm_left", "compile_error",
           "exit!=0, src dir unchanged, out dir empty",
           f"exit={rc}, src={src_after6}, out={out_after6}", ok6, dur, src6, " ".join(cmd6), out)

    if is_l2:
        print("  [SKIP] tmp_isolation/default_build_no_asm_left & explicit_S_default_asm_preserved "
              "& kex_no_asm_left (C11 driver-only: stage3 skipped)")
    else:
        # 7: hosted 默认编译（不带 -o）：exe 落在 cwd，不留下 <输入>.asm
        s7, o7 = new_dirs("default_build")
        src7 = os.path.join(s7, "HelloWorld.mtm")
        shutil.copy(hello_src, src7)
        before7 = file_set(s7)
        cmd7 = [COMPILER, src7]
        rc, out, dur = run_cmd(cmd7, cwd=o7)
        def_exe = "HelloWorld.exe" if os.name == "nt" else "HelloWorld"
        exe7 = os.path.join(o7, def_exe)
        run_rc, run_out, _ = run_cmd([exe7]) if rc == 0 and os.path.isfile(exe7) else (1, "", 0)
        src_after7, out_after7 = file_set(s7), file_set(o7)
        ok7 = (rc == 0 and run_rc == 0 and run_out.strip() == "Hello, World!"
               and src_after7 == before7 and out_after7 == [def_exe])
        record("tmp_isolation/default_build_no_asm_left", "run",
               f"exit=0, output='Hello, World!', src dir=['HelloWorld.mtm'], cwd=[{def_exe!r}]",
               f"exit={rc}, run_exit={run_rc}, output={run_out.strip()!r}, src={src_after7}, cwd={out_after7}",
               ok7, dur, src7, " ".join(cmd7), out)

        # 8: -S 不带 -c：仍按既有契约把 <输入><ASM_EXT> 写在输入旁（宿主平台扩展名）
        s8, o8 = new_dirs("explicit_S_default")
        src8 = os.path.join(s8, "HelloWorld.mtm")
        shutil.copy(hello_src, src8)
        cmd8 = [COMPILER, "-S", src8]
        rc, out, dur = run_cmd(cmd8, cwd=o8)
        asm8 = os.path.join(s8, "HelloWorld" + ASM_EXT)
        size8 = os.path.getsize(asm8) if os.path.isfile(asm8) else 0
        src_after8, out_after8 = file_set(s8), file_set(o8)
        ok8 = (rc == 0 and src_after8 == sorted(["HelloWorld" + ASM_EXT, "HelloWorld.mtm"])
               and size8 > 0 and out_after8 == [])
        record("tmp_isolation/explicit_S_default_asm_preserved", "run",
               "exit=0, src dir=['HelloWorld" + ASM_EXT + "', 'HelloWorld.mtm'], size>0, cwd empty",
               f"exit={rc}, src={src_after8}, size={size8}, cwd={out_after8}",
               ok8, dur, src8, " ".join(cmd8), out)

    # 9: 裸机目标 -o 到另一目录：只得到 .obj，源目录不变（C11 与 L2）
    s9, o9 = new_dirs("freestanding")
    src9 = os.path.join(s9, "prog.mtm")
    with open(src9, "w", encoding="utf-8") as f:
        f.write("unsafe function kernel_main(): i64 {\n    return 42;\n}\n")
    before9 = file_set(s9)
    obj9 = os.path.join(o9, "prog.obj")
    cmd9 = [COMPILER, "--target=x64-freestanding", "-o", obj9, src9]
    rc, out, dur = run_cmd(cmd9)
    src_after9, out_after9 = file_set(s9), file_set(o9)
    size9 = os.path.getsize(obj9) if os.path.isfile(obj9) else 0
    ok9 = rc == 0 and src_after9 == before9 and out_after9 == ["prog.obj"] and size9 > 0
    record("tmp_isolation/freestanding_no_asm_left", "run",
           "exit=0, src dir=['prog.mtm'], out dir=['prog.obj'], size>0",
           f"exit={rc}, src={src_after9}, out={out_after9}, size={size9}",
           ok9, dur, src9, " ".join(cmd9), out)

    # 10: 8086-rom 目标 -o 到另一目录：只得到 64KB .bin，源目录不变（C11 与 L2）
    s10, o10 = new_dirs("rom8086")
    src10 = os.path.join(s10, "prog.mtm")
    with open(src10, "w", encoding="utf-8") as f:
        f.write("unsafe function main(): int {\n    asm {\n        mov al, 79\n"
                "        out 0xE9, al\n    }\n    return 0;\n}\n")
    before10 = file_set(s10)
    bin10 = os.path.join(o10, "prog.bin")
    cmd10 = [COMPILER, "--target=8086-rom", "-o", bin10, src10]
    rc, out, dur = run_cmd(cmd10)
    src_after10, out_after10 = file_set(s10), file_set(o10)
    size10 = os.path.getsize(bin10) if os.path.isfile(bin10) else 0
    ok10 = (rc == 0 and src_after10 == before10 and out_after10 == ["prog.bin"]
            and size10 == 65536)
    record("tmp_isolation/rom8086_no_asm_left", "run",
           "exit=0, src dir=['prog.mtm'], out dir=['prog.bin'], size=65536",
           f"exit={rc}, src={src_after10}, out={out_after10}, size={size10}",
           ok10, dur, src10, " ".join(cmd10), out)

    if not is_l2:
        # 11: KEX 目标（本机 tatum/tatum-link 可用）：只得到 .kex，源目录不变
        s11, o11 = new_dirs("kex")
        src11 = os.path.join(s11, "prog.mtm")
        with open(src11, "w", encoding="utf-8") as f:
            f.write("let initialized: i64 = 7;\nlet counter: i64;\n"
                    "export unsafe function main(): i32 { counter = initialized; "
                    'sys_putstr("hello from ring 3"); return 0; }\n')
        before11 = file_set(s11)
        kex11 = os.path.join(o11, "prog.kex")
        cmd11 = [COMPILER, "--target=x64-freestanding", "--format=kex", "--static",
                 "--pie=no", "--no-relocations", "--entry=_start", "-o", kex11, src11]
        rc, out, dur = run_cmd(cmd11)
        src_after11, out_after11 = file_set(s11), file_set(o11)
        size11 = os.path.getsize(kex11) if os.path.isfile(kex11) else 0
        ok11 = rc == 0 and src_after11 == before11 and out_after11 == ["prog.kex"] and size11 > 0
        record("tmp_isolation/kex_no_asm_left", "run",
               "exit=0, src dir=['prog.mtm'], out dir=['prog.kex'], size>0",
               f"exit={rc}, src={src_after11}, out={out_after11}, size={size11}",
               ok11, dur, src11, " ".join(cmd11), out)

payload = {
    "Passed": passed,
    "Failed": failed,
    "Total": passed + failed,
    "Results": results,
}
print("MATUM_TEST_JSON:" + json.dumps(payload, ensure_ascii=False))
sys.exit(0 if failed == 0 else 1)
