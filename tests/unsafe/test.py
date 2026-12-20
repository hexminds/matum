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
# 由 bootstrap.ps1 -Mode l2 生成，CLI 与 C11 前端一致，但符号命名约定不同。
# IS_L2 用于在直跑 l2_stage3.exe 时跳过 C11 专属用例或适配其 CLI。
L2_COMPILER = os.path.join(root, "bootstrap", "l2_stage3.exe")
IS_L2 = (os.path.isfile(L2_COMPILER)
         and os.path.normcase(os.path.abspath(L2_COMPILER))
         == os.path.normcase(os.path.abspath(COMPILER)))

TMP_BASE = os.path.join(root, "tests", "_test_tmp", "unsafe")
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


# ADR-0032 正例：unsafe { } 块 / unsafe function 内的 unsafe 操作可正常编译运行
run_cases = [
    ("unsafe_block_deref", "tests/unsafe/unsafe_block_deref.mtm", "42"),
    ("unsafe_block_nested", "tests/unsafe/unsafe_block_nested.mtm", "20"),
]

# ADR-0032 负例：六类 unsafe 操作不在 unsafe 上下文内必须报 compile_error
err_cases = [
    ("err_deref_not_unsafe", "'dereference' requires an unsafe block or function"),
    ("err_asm_not_unsafe", "'asm' requires an unsafe block or function"),
    ("err_extern_not_unsafe", "calling extern function 'sys_exit' requires an unsafe block or function"),
    ("err_volatile_not_unsafe", "'volatile_read' requires an unsafe block or function"),
    ("err_atomic_not_unsafe", "'atomic_store' requires an unsafe block or function"),
    ("err_naked_not_unsafe", "'#[naked]' function must be declared 'unsafe function'"),
    ("err_interrupt_not_unsafe", "'#[interrupt]' function must be declared 'unsafe function'"),
]


def run_suite(compiler, prefix):
    with tempfile.TemporaryDirectory(dir=TMP_BASE) as tmp:
        for cname, rel, expect in run_cases:
            src = os.path.join(root, rel)
            exe = os.path.join(tmp, cname + ".exe")
            cmd = [compiler, "-o", exe, src]
            rc, out, dur = run_cmd(cmd)
            if rc == 0:
                rc2, rout, _ = run_cmd([exe])
                actual = f"exit={rc2}, out={norm(rout)!r}"
                ok = (rc2 == 0) and (norm(rout) == expect)
            else:
                actual = f"compile exit={rc}: {norm(out)[:200]!r}"
                ok = False
            record(prefix + cname, "run", expect, actual, ok, dur, src, " ".join(cmd), out)

        for cname, expect in err_cases:
            src = os.path.join(root, "tests", "unsafe", cname + ".mtm")
            asm = os.path.join(tmp, cname + ".asm")
            cmd = [compiler, "-S", "-c", asm, src]
            rc, out, dur = run_cmd(cmd)
            ok = (rc != 0) and (expect in out)
            record(prefix + cname, "compile_error",
                   f"non-zero exit + {expect!r}",
                   f"exit={rc}, contains={expect in out}", ok, dur, src,
                   " ".join(cmd), out)


# C11 前端
run_suite(COMPILER, "unsafe/")

# 双前端一致性（I-05 / ADR-0024 决策 4）：同一批语义用例用自举前端
# bootstrap/l2_stage3.exe 再跑一遍，验证两套前端对 unsafe 边界的诊断文案一致。
if (os.path.isfile(L2_COMPILER)
        and os.path.normcase(os.path.abspath(L2_COMPILER))
        != os.path.normcase(os.path.abspath(COMPILER))):
    run_suite(L2_COMPILER, "unsafe_l2/")
else:
    print("[skip] unsafe_l2 需要 bootstrap/l2_stage3.exe（由 bootstrap.ps1 -Mode l2 生成）")

payload = {
    "Passed": passed,
    "Failed": failed,
    "Total": passed + failed,
    "Results": results,
}
print("MATUM_TEST_JSON:" + json.dumps(payload, ensure_ascii=False))
sys.exit(0 if failed == 0 else 1)