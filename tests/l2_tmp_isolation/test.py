"""临时目录隔离与并发编译回归套件（BUG-067 / TC-0169）。

双前端通用：C11 与 L2 自举前端都应在 -o 模式下把内部过渡 .asm/.obj
放入进程私有临时工作目录，输出目录只留调用方要求的产物；同时保持
-S -c <asm> 与 --manifest 的模块 .asm/.mtmi 输出路径契约不变。
"""
import concurrent.futures
import json
import os
import subprocess
import sys
import tempfile
import time

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
COMPILER = os.environ.get("MATUM_COMPILER", "") or os.path.join(root, "build", "matumc.exe")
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


def run_cmd(args):
    t0 = time.time()
    p = subprocess.run(args, capture_output=True, text=True, encoding="utf-8", errors="replace")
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
    exe1 = os.path.join(d1, "hello.exe")
    cmd1 = [COMPILER, "-o", exe1, src]
    rc, out, dur = run_cmd(cmd1)
    run_rc, run_out, _ = run_cmd([exe1]) if rc == 0 and os.path.isfile(exe1) else (1, "", 0)
    files1 = file_set(d1)
    expect1 = ["hello.exe"]
    ok1 = rc == 0 and run_rc == 0 and run_out.strip() == "Hello, World!" and files1 == expect1
    record("tmp_isolation/single_no_intermediates", "run",
           f"exit=0, output='Hello, World!', files={expect1}",
           f"exit={rc}, run_exit={run_rc}, output={run_out.strip()!r}, files={files1}",
           ok1, dur, src, " ".join(cmd1), out)

    # 2: 6 路并发 -o 编译：每路输出目录都只留 exe，且产物可执行
    def compile_one(i):
        cdir = os.path.join(tmp, f"conc_{i}")
        os.makedirs(cdir)
        cexe = os.path.join(cdir, f"c{i}.exe")
        ccmd = [COMPILER, "-o", cexe, src]
        crc, cout, cdur = run_cmd(ccmd)
        rrc, rout, _ = run_cmd([cexe]) if crc == 0 and os.path.isfile(cexe) else (1, "", 0)
        return i, crc, cout, cdur, rrc, rout.strip(), file_set(cdir), " ".join(ccmd)

    t0 = time.time()
    with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
        conc = list(pool.map(compile_one, range(6)))
    cdur = time.time() - t0
    bad = [c for c in conc if c[1] != 0 or c[4] != 0 or c[5] != "Hello, World!"
           or c[6] != [f"c{c[0]}.exe"]]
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
    m_asm = os.path.join(d4, "pkg_ok.asm")
    m_exe = os.path.join(d4, "pkg_ok.exe")
    cmd4 = [COMPILER, "--manifest", m_src, "-c", m_asm, "-o", m_exe]
    rc, out, dur = run_cmd(cmd4)
    run_rc, run_out, _ = run_cmd([m_exe]) if rc == 0 and os.path.isfile(m_exe) else (1, "", 0)
    files4 = file_set(d4)
    expect4 = ["app.asm", "app.mtmi", "core_mod.asm", "core_mod.mtmi", "pkg_ok.exe"]
    ok4 = (rc == 0 and run_rc == 0 and run_out.strip() == "42"
           and files4 == expect4
           and all(os.path.getsize(os.path.join(d4, f)) > 0 for f in expect4))
    record("tmp_isolation/manifest_mtmi_contract_preserved", "run",
           f"exit=0, output='42', files={expect4}",
           f"exit={rc}, run_exit={run_rc}, output={run_out.strip()!r}, files={files4}",
           ok4, dur, m_src, " ".join(cmd4), out)

payload = {
    "Passed": passed,
    "Failed": failed,
    "Total": passed + failed,
    "Results": results,
}
print("MATUM_TEST_JSON:" + json.dumps(payload, ensure_ascii=False))
sys.exit(0 if failed == 0 else 1)
