#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""tests/rom8086/test.py - 16 位 8086 实模式 ROM 目标（ADR-0014 / ADR-0015 / TC-0018~0020）

这个套件与其它套件不同：判定不在「程序输出对比」，而在「ROM 在模拟器里
真的跑到我们自己的代码」。因此它需要两个外部工具：
  - NASM（`nasm -f bin`，出 flat 镜像）
  - Bochs（执行镜像，端口 0xE9 作证据通道）
两者缺任一个，整段显式跳过并说明原因，不伪装成通过。

约定（测试脚本语言约束，2026-11-18）：
  新增测试一律用 Python 写，跨平台可跑。本文件不得依赖第三方包，
  只用标准库；外部工具用环境变量 + 常见安装位置兜底。

输出：
  给人看 → 逐条打印在 stdout
  给 .ps1 编排壳看 → 末尾一行 `MATUM_TEST_JSON: {...}`
"""

from concurrent.futures import ThreadPoolExecutor
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))

sys.path.insert(0, os.path.join(ROOT, "tests", "scripts"))
import bochs_caps  # noqa: E402

PORT_E9_TIMEOUT = 20.0


def hidden_console():
    """禁止子进程在 Windows 上弹控制台窗口；POSIX 上返回空字典。

    NASM / matumc / Bochs 都是控制台程序。从没有控制台的父进程（IDE、
    桌面端助手）启动时，Windows 会为每个子进程新建一个控制台窗口；
    rom8086 一轮要起十几个，于是反复弹窗，Bochs 还往窗口里刷帧信息，
    看起来就像系统卡死。CREATE_NO_WINDOW + SW_HIDE 双重屏蔽。

    注意 bochsrc 里的 `display_library: nogui` 只管客户机显示，
    管不到宿主的这个控制台窗口，两者不能互相替代（BUG-017）。
    """
    if os.name != "nt":
        return {}
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = subprocess.SW_HIDE
    return {
        "creationflags": getattr(subprocess, "CREATE_NO_WINDOW", 0x08000000),
        "startupinfo": si,
    }


def make_workdir():
    """工作目录必须留在仓库内（tests/_test_tmp）：宿主沙箱只允许写工作区，
    放到系统 %TEMP% 时 matumc 的 fopen 会被静默拒绝（cannot write file）。
    这与 tests/scripts/test_runner.ps1 的 New-TestWorkDir 一致。"""
    base = os.path.join(ROOT, "tests", "_test_tmp")
    os.makedirs(base, exist_ok=True)
    return tempfile.mkdtemp(prefix="rom8086_", dir=base)


# ---------------------------------------------------------------- 工具定位

def find_executable(env_name, candidates, extra_names=()):
    p = os.environ.get(env_name)
    if p and os.path.isfile(p):
        return p
    for name in extra_names:
        found = shutil.which(name)
        if found:
            return found
    for c in candidates:
        if os.path.isfile(c):
            return c
    return None


def find_nasm():
    return find_executable(
        "MATUM_NASM",
        [
            r"C:\Program Files\NASM\nasm.exe",
            r"C:\Program Files (x86)\NASM\nasm.exe",
            os.path.expanduser(r"~\AppData\Local\Programs\NASM\nasm.exe"),
            "/usr/bin/nasm",
            "/usr/local/bin/nasm",
        ],
        extra_names=("nasm",),
    )


def is_tatum(tool):
    """工具名里带 tatum 即视为 tatum。"""
    return bool(tool) and "tatum" in os.path.basename(tool).lower()


def asm_argv(tool, *args):
    """给出调用汇编器的完整参数。

    tatum 默认 `--syntax=tatum`（`;` 不是行注释），而 rom8086 产出 NASM 语法
    文本，所以走 tatum 时必须显式补 `--syntax=nasm`（跨仓交接单
    `TATUM-20261215-rom8086`）。NASM 路径不加，保持既有命令行不变。
    """
    argv = [tool]
    if is_tatum(tool):
        argv.append("--syntax=nasm")
    argv.extend(args)
    return argv


def find_bochs():
    return find_executable(
        "MATUM_BOCHS",
        [
            r"C:\Program Files\Bochs-3.1\bochs.exe",
            r"C:\Program Files (x86)\Bochs-3.1\bochs.exe",
            "/usr/bin/bochs",
            "/usr/local/bin/bochs",
        ],
        extra_names=("bochs",),
    )


def find_compiler():
    env = os.environ.get("MATUM_COMPILER")
    if env and os.path.isfile(env):
        return env
    cands = []
    for rel in ("build/matumc.exe", "build/debug/matumc.exe", "build/release/matumc.exe",
                "build/Debug/matumc.exe", "build/Release/matumc.exe",
                "matumc.exe", "build/matumc", "build/debug/matumc", "build/release/matumc",
                "matumc"):
        p = os.path.join(ROOT, rel)
        if os.path.isfile(p):
            cands.append(p)
    if cands:
        cands.sort(key=lambda x: os.path.getmtime(x), reverse=True)
        return cands[0]
    return None


# ---------------------------------------------------------------- 执行 ROM

def build_bochsrc_lines(image, log, caps):
    """生成 ROM 运行配置行。

    注意：romimage 不能写 address=。Bochs 3.1 里 load_BIOS 按
    `romaddress & BIOS_MASK` 往 4MB 缓冲写，而读路径用
    `BIOS_MAP_LAST128K` 把 0xE0000-0xFFFFF 映到 0x3EB000 起的最后 128K；
    一旦显式给 address=0xE0000/0xF0000，两者错位，ROM 在客户机里根本不可见。
    port_e9_hack 方言按运行时探测取（Bochs 2.7 不接受 all_rings，TC-0191）。
    日志动作统一取 bochs_caps.SAFE_LOG_LINES（Windows 上 ask/fatal/warn 都会弹框，BUG-089）。
    """
    lines = list(bochs_caps.SAFE_LOG_LINES) + [
        "romimage: file=%s" % image,
        "memory: guest=16, host=32",
    ]
    if caps["e9_line"]:
        lines.append(caps["e9_line"])
    lines += [
        "display_library: nogui",
        "log: %s" % log,
        "ata0-master: type=none",
        "boot: disk",
    ]
    return lines


def run_rom(bochs, image, workdir, tag, stop_on=None, stop_substring=False):
    """用 Bochs 跑一个 ROM，返回（过滤后的 stdout 文本）。

    两个约束来自实测（2026-12-11，BUG 记录在 09-operations）：

    1. **这些 ROM 打完证据就原地自旋，不会自己退出**。以前用
       `communicate(timeout=20)` 等它退出，于是每个用例都白等 20 秒，
       整条套件跑一轮要两三分钟。给了 stop_on（整行相等的证据串）时，
       一看到就 kill，省掉等待。
    2. **Bochs 在等待期间每帧刷一行 `libpng warning: iCCP: ...`**
       （它自带 PNG 资源的 sRGB profile 不合规，与客户机程序无关）。
       这行一律丢弃，报告里不再被它淹没；其它行原样保留，包括真正的
       Bochs 报错——不能把错误也一起吞掉。
    """
    cfg = os.path.join(workdir, tag + ".bochsrc")
    out = os.path.join(workdir, tag + ".stdout")
    log = os.path.join(workdir, tag + ".bochs.log")
    caps = bochs_caps.get_bochs_caps(bochs)

    lines = build_bochsrc_lines(image, log, caps)
    with open(cfg, "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(lines) + "\n")

    argv = [bochs, "-q", "-f", cfg]
    if caps["needs_continue_rc"]:
        # 调试器构建的 Bochs 在 `-q -f` 后仍停在 <bochs:N> 提示符，
        # 用 -rc 喂一条 `c`（continue）才会真正执行客户机代码。
        rc_path = os.path.join(workdir, tag + ".rc")
        with open(rc_path, "w", encoding="ascii", newline="\n") as f:
            f.write("c\n")
        argv += ["-rc", rc_path]

    proc = subprocess.Popen(
        argv,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        cwd=workdir,
        **hidden_console(),
    )

    chunks = []
    seen = threading.Event()

    def pump():
        # 按字节块读取（os.read）：部分用例（如 emit_loop 输出 "OK"、s2_tables 输出 "S2"）
        # 不输出末尾 '\n'，若用 readline() 会一直阻塞到 20s 超时才返回。
        fd = proc.stdout.fileno()
        buf = ""
        while True:
            try:
                raw = os.read(fd, 4096)
            except OSError:
                break
            if not raw:
                break
            buf += raw.decode("utf-8", "replace")
            while "\n" in buf:
                line, buf = buf.split("\n", 1)
                line_with_nl = line + "\n"
                if line_with_nl.startswith("libpng warning:"):
                    continue
                chunks.append(line_with_nl)
                if stop_on is not None and line.strip() == stop_on:
                    seen.set()
                    return
            if stop_substring and stop_on is not None and stop_on in buf:
                if not buf.startswith("libpng warning:"):
                    chunks.append(buf)
                    buf = ""
                seen.set()
                return
        if buf and not buf.startswith("libpng warning:"):
            chunks.append(buf)
        seen.set()  # EOF：进程自己退了（或已被 kill）

    reader = threading.Thread(target=pump, daemon=True)
    reader.start()
    deadline = time.monotonic() + PORT_E9_TIMEOUT
    while not seen.is_set() and time.monotonic() < deadline:
        time.sleep(0.02)

    if proc.poll() is None:
        proc.kill()  # 证据到手（或超时）即收工——这些 ROM 停在 _halt 自旋，不会退出
    reader.join(timeout=5.0)
    try:
        proc.wait(timeout=5.0)
    except subprocess.TimeoutExpired:
        pass

    text = "".join(chunks)
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    return text


# ---------------------------------------------------------------- 结果收集

class Report:
    def __init__(self):
        self.results = []

    def add(self, name, ok, expected, actual, source, command, run_command="bochs -q -f <cfg>"):
        self.results.append({
            "Name": name,
            "Type": "rom",
            "Expected": expected,
            "Actual": actual,
            "Status": "PASS" if ok else "FAIL",
            "Duration": 0,
            "Source": source,
            "CompileCommand": command,
            "RunCommand": run_command,
            "Input": "",
            "CompileOutput": "",
            "Tokens": "",
            "Ast": "",
            "Ir": "",
        })
        mark = "PASS" if ok else "FAIL"
        print("  %-28s %s" % (name + " ...", mark))
        return ok


def decode_text(path):
    with open(path, "rb") as f:
        raw = f.read()
    for enc in ("utf-8-sig", "utf-8", "gbk"):
        try:
            return raw.decode(enc)
        except UnicodeDecodeError:
            continue
    return raw.decode("latin-1")


# ---------------------------------------------------------------- 用例实现

def case_smoke(report, nasm, bochs, workdir):
    """手写 asm -> nasm -> bochs：先证明判定通道本身可用，不经过 matum。"""
    src = os.path.join(HERE, "smoke_bios.asm")
    image = os.path.join(workdir, "smoke_bios.bin")
    proc = subprocess.run(asm_argv(nasm, "-f", "bin", "-o", image, src),
                          capture_output=True, text=True, **hidden_console())
    ok = proc.returncode == 0 and os.path.isfile(image)
    detail = "nasm exit=%d" % proc.returncode
    if ok:
        text = run_rom(bochs, image, workdir, "smoke", stop_on="MATUM-SMOKE")
        ok = "MATUM-SMOKE" in text
        detail = "MATUM-SMOKE" if ok else text.strip().splitlines()[-1:] or ""
        if not ok:
            detail = "Bochs 输出里没有 MATUM-SMOKE"
    return report.add("rom8086/smoke", ok, "MATUM-SMOKE",
                      "MATUM-SMOKE" if ok else str(detail),
                      "tests/rom8086/smoke_bios.asm",
                      "nasm -f bin -o smoke_bios.bin smoke_bios.asm")


def compile_rom(compiler, nasm, src_name, workdir):
    """把用例复制到工作目录后编译，返回 (exit, 合并输出, asm 路径, bin 路径)。

    TC-0174 / ADR-0052：默认编译不再在源文件旁留下过渡 `.asm`，因此这里用
    显式 `-c <asm> -o <bin>`——两者都是调用方要的产物，按既有路径写出并保留。"""
    src = os.path.join(HERE, src_name)
    stem = os.path.splitext(src_name)[0]
    work_src = os.path.join(workdir, src_name)
    shutil.copyfile(src, work_src)
    asm_path = os.path.join(workdir, stem + ".asm")
    bin_path = os.path.join(workdir, stem + ".bin")

    env = dict(os.environ)
    env["MATUM_NASM"] = nasm
    proc = subprocess.run([compiler, "--target=8086-rom", "-c", asm_path, "-o", bin_path,
                           work_src],
                          capture_output=True, text=True, env=env, cwd=workdir,
                          **hidden_console())
    return (proc.returncode,
            (proc.stdout or "") + (proc.stderr or ""),
            asm_path,
            bin_path,
            work_src)


def case_emit_loop(report, compiler, nasm, bochs, workdir):
    """正向：循环/调用/比较都对才输出 OK；同时校验镜像是 16 位 64KB + 复位向量。"""
    code, out, asm_path, bin_path, work_src = compile_rom(
        compiler, nasm, "emit_loop.mtm", workdir)
    ok = code == 0 and os.path.isfile(asm_path) and os.path.isfile(bin_path)
    detail = "exit=%d" % code
    if ok:
        asm_text = decode_text(asm_path)
        has_bits = any(line.strip() == "bits 16" for line in asm_text.splitlines())
        has_org = any(line.strip() == "org 0" for line in asm_text.splitlines())
        ok = has_bits and has_org
        if not ok:
            detail = "asm 缺 bits 16 / org 0"
    if ok:
        with open(bin_path, "rb") as f:
            image = f.read()
        ok = len(image) == 65536
        if not ok:
            detail = "ROM 长度 %d != 65536" % len(image)
        elif image[0xFFF0] != 0xEA:
            ok = False
            detail = "复位向量首字节 0x%02X != 0xEA" % image[0xFFF0]
    if ok:
        text = run_rom(bochs, bin_path, workdir, "emit_loop", stop_on="OK", stop_substring=True)
        ok = "OK" in text
        if not ok:
            detail = "Bochs 输出里没有 OK"
    return report.add("rom8086/emit_loop", ok, "OK",
                      "OK" if ok else detail,
                      "tests/rom8086/emit_loop.mtm",
                      "matumc --target=8086-rom emit_loop.mtm")


def case_image_contract(report, compiler, nasm, workdir):
    """镜像契约（ADR-0015）：恰好 64KB + 整块校验和 mod 256 == 0 +
    复位向量在 0xFFF0 + 数据镜像有 start/end 标签 + 启动桩真的拷数据。

    这几条只要坏一条，镜像在真机/模拟器上的行为就不可信：尺寸不对说明
    复位向量错位，校验和不为零说明 8086 复位规范不满足，缺标签或没有
    rep movsb 说明全局对象根本没有落到 RAM——而后者在 Bochs 里可能只表现
    为「某个变量值不对」，极难反查。"""
    code, out, asm_path, bin_path, work_src = compile_rom(
        compiler, nasm, "s3_ram.mtm", workdir)
    ok = code == 0 and os.path.isfile(asm_path) and os.path.isfile(bin_path)
    detail = "exit=%d %s" % (code, out.strip()[:300])
    if ok:
        with open(bin_path, "rb") as f:
            image = f.read()
        checksum = sum(image) % 256
        if len(image) != 65536:
            ok, detail = False, "ROM 长度 %d != 65536" % len(image)
        elif checksum != 0:
            ok, detail = False, "整块校验和 mod 256 = %d（应为 0）" % checksum
        elif image[0xFFF0] != 0xEA:
            ok, detail = False, "复位向量首字节 0x%02X != 0xEA" % image[0xFFF0]
    if ok:
        asm_text = decode_text(asm_path)
        has_labels = ("mtm_data_start:" in asm_text and
                      "mtm_data_end:" in asm_text)
        has_copy = "rep movsb" in asm_text
        if not has_labels:
            ok, detail = False, "asm 里缺 mtm_data_start/mtm_data_end 标签"
        elif not has_copy:
            ok, detail = False, "启动桩没有 rep movsb（数据镜像没拷到 RAM）"
    return report.add("rom8086/image", ok, "64KB + 校验和 0 + EA @0xFFF0 + 数据镜像拷贝",
                      "契约全满足" if ok else detail,
                      "tests/rom8086/s3_ram.mtm",
                      "matumc --target=8086-rom s3_ram.mtm")


def case_positive_exact(report, compiler, nasm, bochs, workdir, src_name,
                        expect, label):
    """正向：断言 0xE9 上的整串输出与 expect 逐字符相等（不是子串包含）。

    逐项检查的用例每项输出一个字符，子串匹配会让「多输出了几项」也算过，
    所以这类用例要求**整行相等**。Bochs 自带的 `libpng warning: ...` 噪声
    已在 run_rom 里丢弃，这里仍要求存在一整行恰好等于 expect——不靠「末行」，
    因为被 kill 的那一刻之后可能还有半行没读完。"""
    code, out, asm_path, bin_path, work_src = compile_rom(
        compiler, nasm, src_name, workdir)
    ok = code == 0 and os.path.isfile(bin_path)
    detail = "exit=%d %s" % (code, out.strip()[:300])
    if ok:
        text = run_rom(bochs, bin_path, workdir, label, stop_on=expect)
        lines = [ln.strip() for ln in text.strip().splitlines() if ln.strip()]
        hit = [ln for ln in lines if ln == expect]
        ok = bool(hit)
        detail = expect if ok else "没有整行等于 %r，末行：%s" % (
            expect, lines[-1] if lines else "")
    return report.add("rom8086/" + label, ok, expect,
                      expect if ok else detail,
                      "tests/rom8086/" + src_name,
                      "matumc --target=8086-rom " + src_name)


def case_positive(report, compiler, nasm, bochs, workdir, src_name, expect, label):
    """正向：编译 -> nasm -> bochs，断言端口 0xE9 上的证据串出现在输出里。"""
    code, out, asm_path, bin_path, work_src = compile_rom(
        compiler, nasm, src_name, workdir)
    ok = code == 0 and os.path.isfile(bin_path)
    detail = "exit=%d %s" % (code, out.strip()[:300])
    if ok:
        text = run_rom(bochs, bin_path, workdir, label, stop_on=expect, stop_substring=True)
        ok = expect in text
        detail = expect if ok else "Bochs 输出里没有 %r（末行：%s）" % (
            expect, (text.strip().splitlines() or [""])[-1])
    return report.add("rom8086/" + label, ok, expect,
                      expect if ok else detail,
                      "tests/rom8086/" + src_name,
                      "matumc --target=8086-rom " + src_name)


def case_reject(report, compiler, nasm, workdir, src_name, label, expect):
    """负向：编译期必须报 <文件>:<行>: error: ...，且不产出 .bin。"""
    code, out, asm_path, bin_path, work_src = compile_rom(
        compiler, nasm, src_name, workdir)
    joined = out.strip()
    ok = code != 0 and expect in joined and not os.path.isfile(bin_path)
    if ok:
        actual = "(error) " + expect
    elif code == 0:
        actual = "编译成功但本应报错"
    elif expect not in joined:
        actual = "诊断不匹配，实际：" + joined.replace("\n", " | ")[:300]
    else:
        actual = ".bin 仍然产出了"
    return report.add("rom8086/" + label, ok, "(error) " + expect, actual,
                      "tests/rom8086/" + src_name,
                      "matumc --target=8086-rom " + src_name)


def case_data_budget_boundary(report, compiler, nasm, bochs, workdir):
    """边界双向锁（TC-0023）：终点恰好 0xE000 放行并跑通；多一字节必须拒绝。

    两条源码只差一个数组字节，代码长度相同，因此第二个程序的终点必然是
    0xE001。只报一条用例，避免因边界守卫把套件计数从 14 抬到 15。"""
    code, out, _, bin_path, _ = compile_rom(
        compiler, nasm, "data_budget_boundary.mtm", workdir)
    ok = code == 0 and os.path.isfile(bin_path)
    detail = "exit=%d %s" % (code, out.strip()[:300])
    if ok:
        text = run_rom(bochs, bin_path, workdir, "data_budget_boundary", stop_on="1")
        lines = [ln.strip() for ln in text.strip().splitlines() if ln.strip()]
        ok = any(ln == "1" for ln in lines)
        detail = "没有整行等于 '1'（末行：%s）" % (
            lines[-1] if lines else "")

    if ok:
        code2, out2, _, bin2, _ = compile_rom(
            compiler, nasm, "data_budget_over_by_one.mtm", workdir)
        expect = "error: data segment budget exceeded: image ends at 0xE001"
        ok = code2 != 0 and expect in out2 and not os.path.isfile(bin2)
        if code2 == 0:
            detail = "超出一字节仍编译成功并产出 .bin"
        elif expect not in out2:
            detail = "诊断不匹配，实际：" + out2.strip().replace("\n", " | ")[:300]
        elif os.path.isfile(bin2):
            detail = "已报错但仍产出 .bin"

    expected = "0xE000 放行并输出 1；0xE001 拒绝且不产出 .bin"
    return report.add("rom8086/data_budget_boundary", ok, expected,
                      expected if ok else detail,
                      "tests/rom8086/data_budget_boundary.mtm + data_budget_over_by_one.mtm",
                      "matumc --target=8086-rom data_budget_boundary.mtm")


def case_bochs_harness_guard(report, bochs):
    """回归守卫（BUG-089）：配置不得用会弹模态框的日志动作，探测不得被 PANIC 框卡住。"""
    unsafe_actions = ("action=fatal", "action=ask", "action=warn")
    probe_cfg = bochs_caps.build_probe_bochsrc(bochs_caps.E9_CANDIDATES[0][1])
    rom_cfg = "\n".join(build_bochsrc_lines(
        "guard.bin", "guard.log", {"e9_line": bochs_caps.E9_CANDIDATES[0][1]}))
    t0 = time.monotonic()
    e9_line, dialect = bochs_caps._probe_e9_dialect(bochs)
    dur = time.monotonic() - t0
    problems = []
    if any(a in probe_cfg for a in unsafe_actions):
        problems.append("探测配置含不安全日志动作")
    if any(a in rom_cfg for a in unsafe_actions):
        problems.append("rom8086 配置含不安全日志动作")
    if ("panic: action=report" not in bochs_caps.SAFE_LOG_LINES
            or "error: action=report" not in bochs_caps.SAFE_LOG_LINES
            or (os.name == "nt" and "warn: action=ignore" not in bochs_caps.SAFE_LOG_LINES)):
        problems.append("SAFE_LOG_LINES 缺 report/ignore 条目")
    if os.name != "nt" and "warn: action=ignore" in bochs_caps.SAFE_LOG_LINES:
        problems.append("非 Windows Bochs 2.7 不支持 warn 指令（BUG-092）")
    if "romimage:" in probe_cfg:
        problems.append("探测配置仍引用 ROM（会触发 ROM panic）")
    if "matum_bochs_probe_stop" not in probe_cfg:
        problems.append("探测配置缺解析期快速退出哨兵")
    if e9_line is None:
        problems.append("探测未得到 port_e9_hack 方言")
    if dur >= 3.0:
        problems.append("探测耗时 %.1fs（疑似被弹窗阻塞超时）" % dur)
    ok = not problems
    expected = "仅 report/ignore 日志动作；探测无 ROM panic 且 <3s"
    actual = "ok（%.3fs, %s）" % (dur, dialect) if ok else "；".join(problems)
    return report.add("rom8086/bochs_guard", ok, expected, actual,
                      "tests/scripts/bochs_caps.py + tests/rom8086/test.py",
                      "python tests/rom8086/test.py")


# ---------------------------------------------------------------- 入口

def main():
    compiler = find_compiler()
    nasm = find_nasm()
    bochs = find_bochs()

    if not compiler:
        print("[fail] matumc 未找到（先构建：.\\build.ps1）", file=sys.stderr)
        return 2

    missing = []
    if not nasm:
        missing.append("nasm（设 MATUM_NASM 或放进 PATH）")
    if not bochs:
        missing.append("bochs（设 MATUM_BOCHS 或装到 Program Files\\Bochs-3.1）")
    if missing:
        print("[skip] rom8086 套件需要外部工具，缺: %s" % "；".join(missing))
        print("       跳过不等于通过——8086 目标目前只有这一个套件守着。")
        print("MATUM_TEST_JSON: " + json.dumps(
            {"Passed": 0, "Failed": 0, "Total": 0, "Results": []},
            ensure_ascii=False))
        return 0

    print("  nasm : %s" % nasm)
    print("  bochs: %s" % bochs)
    # 预探一次（带进程内缓存），避免工作线程并发重复探测。
    bochs_caps.get_bochs_caps(bochs)

    workdir = make_workdir()
    report = Report()

    def sub_workdir(tag):
        d = os.path.join(workdir, tag)
        os.makedirs(d, exist_ok=True)
        return d

    class _LocalReport:
        def __init__(self):
            self.rows = []
        def add(self, name, ok, expected, actual, source, command, run_command="bochs -q -f <cfg>"):
            self.rows.append((name, ok, expected, actual, source, command, run_command))
            return ok

    def run_task(tag, fn):
        lr = _LocalReport()
        fn(lr, sub_workdir(tag))
        return lr.rows

    tasks = [
        ("smoke", lambda r, d: case_smoke(r, nasm, bochs, d)),
        ("emit_loop", lambda r, d: case_emit_loop(r, compiler, nasm, bochs, d)),
        ("s2_tables", lambda r, d: case_positive(r, compiler, nasm, bochs, d, "s2_tables.mtm", "S2", "s2_tables")),
        ("s2_arith", lambda r, d: case_positive_exact(r, compiler, nasm, bochs, d, "s2_arith.mtm", "1" * 23, "s2_arith")),
        ("s3_ram", lambda r, d: case_positive_exact(r, compiler, nasm, bochs, d, "s3_ram.mtm", "1" * 5, "s3_ram")),
        ("s3b_seg", lambda r, d: case_positive_exact(r, compiler, nasm, bochs, d, "s3b_seg.mtm", "1" * 4, "s3b_seg")),
        ("s3c_interrupt", lambda r, d: case_positive_exact(r, compiler, nasm, bochs, d, "s3c_interrupt.mtm", "11", "s3c_interrupt")),
        ("image", lambda r, d: case_image_contract(r, compiler, nasm, d)),
        ("reject_f64", lambda r, d: case_reject(r, compiler, nasm, d, "reject_f64.mtm", "reject_f64", "reject_f64.mtm:3: error: floating point is not supported on target 8086-rom")),
        ("reject_i64", lambda r, d: case_reject(r, compiler, nasm, d, "reject_i64.mtm", "reject_i64", "reject_i64.mtm:5: error: type i64 is not supported on target 8086-rom")),
        ("reject_i128", lambda r, d: case_reject(r, compiler, nasm, d, "reject_i128.mtm", "reject_i128", "reject_i128.mtm:3: error: type i128 is not supported on target 8086-rom")),
        ("reject_literal_range", lambda r, d: case_reject(r, compiler, nasm, d, "reject_literal_range.mtm", "reject_literal_range", "reject_literal_range.mtm:5: error: integer literal 70000 does not fit in 16 bits on target 8086-rom")),
        ("reject_local_array", lambda r, d: case_reject(r, compiler, nasm, d, "reject_local_array.mtm", "reject_local_array", "reject_local_array.mtm:4: error: local arrays are not supported on target 8086-rom")),
        ("reject_local_address", lambda r, d: case_reject(r, compiler, nasm, d, "reject_local_address.mtm", "reject_local_address", "reject_local_address.mtm:5: error: taking the address of a local variable is not supported on target 8086-rom")),
        ("reject_data_budget", lambda r, d: case_reject(r, compiler, nasm, d, "reject_data_budget.mtm", "reject_data_budget", "error: data segment budget exceeded")),
        ("data_budget_boundary", lambda r, d: case_data_budget_boundary(r, compiler, nasm, bochs, d)),
        ("bochs_guard", lambda r, d: case_bochs_harness_guard(r, bochs)),
    ]

    try:
        workers = int(os.environ.get("MATUM_ROM8086_WORKERS", "8"))
        if workers < 1:
            workers = 1
        with ThreadPoolExecutor(max_workers=workers) as pool:
            futs = [pool.submit(run_task, tag, fn) for tag, fn in tasks]
            for fut in futs:
                for row in fut.result():
                    report.add(*row)
    except Exception:
        # 用例内部抛异常时也必须交出结果：编排壳靠这一行判定，
        # 没有它整条套件会变成一条不含信息的 FAIL。
        import traceback
        traceback.print_exc()
        report.add("rom8086/harness", False, "用例不抛异常",
                   "harness 异常（见 stderr）", "tests/rom8086/test.py",
                   "python test.py")

    passed = sum(1 for r in report.results if r["Status"] == "PASS")
    failed = len(report.results) - passed
    # 先交结果再清理：清理可能被宿主的删除配额钩子拦下，
    # 若把它放在打印之前，一次清理失败就会把整轮结果一起吃掉（实测发生过）。
    print("MATUM_TEST_JSON: " + json.dumps(
        {"Passed": passed, "Failed": failed,
         "Total": len(report.results), "Results": report.results},
        ensure_ascii=False))
    sys.stdout.flush()
    try:
        shutil.rmtree(workdir, ignore_errors=True)
    except Exception:
        pass
    return 0 if failed == 0 else 1


def harness_failure_row(actual):
    return {
        "Name": "rom8086/harness", "Type": "rom", "Expected": "正常结束",
        "Actual": actual, "Status": "FAIL", "Duration": 0,
        "Source": "tests/rom8086/test.py", "CompileCommand": "python test.py",
        "RunCommand": "", "Input": "", "CompileOutput": "",
        "Tokens": "", "Ast": "", "Ir": "",
    }


if __name__ == "__main__":
    try:
        sys.exit(main())
    except SystemExit:
        raise
    except Exception:
        import traceback
        traceback.print_exc()
        print("MATUM_TEST_JSON: " + json.dumps(
            {"Passed": 0, "Failed": 1, "Total": 1,
             "Results": [harness_failure_row("test.py 异常退出（见 stderr）")]},
            ensure_ascii=False))
        sys.exit(1)
