from concurrent.futures import ThreadPoolExecutor
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SUITE_DIR = os.path.dirname(os.path.abspath(__file__))

sys.path.insert(0, os.path.join(ROOT, "tests", "scripts"))
import bochs_caps  # noqa: E402
import test_runner as tr  # noqa: E402

HOST_CAPS = tr.get_host_caps()

COMPILER = os.environ.get("MATUM_COMPILER", "")
if not COMPILER:
    COMPILER = os.path.join(ROOT, "build", "matumc.exe")

TMP_BASE = os.path.join(ROOT, "tests", "_test_tmp", "x64_os")
os.makedirs(TMP_BASE, exist_ok=True)


def find_exe(env_name, candidates, fallback_name):
    v = os.environ.get(env_name)
    if v and os.path.isfile(v):
        return v
    for c in candidates:
        if os.path.isfile(c):
            return c
    return shutil.which(fallback_name)


TATUM = find_exe(
    "MATUM_TATUM",
    [
        os.path.join(ROOT, "..", "tatum", "build", "release", "bin", "tatum.exe"),
        os.path.join(ROOT, "..", "tatum", "build", "debug", "bin", "tatum.exe"),
        os.path.join(ROOT, "..", "tatum", "build", "bin", "tatum.exe"),
        os.path.join(ROOT, "..", "tatum", "build-release", "bin", "Release", "tatum.exe"),
        os.path.join(ROOT, "..", "tatum", "build", "bin", "Release", "tatum.exe"),
    ],
    "tatum",
)
TATUM_LINK = find_exe(
    "MATUM_TATUM_LINK",
    [
        os.path.join(ROOT, "..", "tatum", "build", "release", "bin", "tatum-link.exe"),
        os.path.join(ROOT, "..", "tatum", "build", "debug", "bin", "tatum-link.exe"),
        os.path.join(ROOT, "..", "tatum", "build", "bin", "tatum-link.exe"),
        os.path.join(ROOT, "..", "tatum", "build-release", "bin", "Release", "tatum-link.exe"),
        os.path.join(ROOT, "..", "tatum", "build", "bin", "Release", "tatum-link.exe"),
    ],
    "tatum-link",
)
BOCHS = find_exe(
    "MATUM_BOCHS",
    [
        r"C:\Program Files\Bochs-3.1\bochs.exe",
        r"C:\Program Files (x86)\Bochs-3.1\bochs.exe",
        "/usr/bin/bochs",
        "/usr/local/bin/bochs",
    ],
    "bochs",
)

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


def no_window_kwargs():
    if os.name != "nt":
        return {}
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = subprocess.SW_HIDE
    return {
        "startupinfo": si,
        "creationflags": subprocess.CREATE_NO_WINDOW,
    }


def run_tool(args):
    t0 = time.time()
    p = subprocess.run(
        args,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        **no_window_kwargs(),
    )
    return p.returncode, (p.stdout or "") + (p.stderr or ""), time.time() - t0


if not TATUM or not TATUM_LINK or not BOCHS:
    print(f"[skip] x64_os 套件需要 tatum/tatum-link/bochs (tatum={TATUM}, link={TATUM_LINK}, bochs={BOCHS})")
    print("MATUM_TEST_JSON:" + json.dumps({"Passed": 0, "Failed": 0, "Total": 0, "Results": []}))
    sys.exit(0)

bochs_dir = bochs_caps.get_bochs_rom_dir(BOCHS)
bios_rom = os.path.join(bochs_dir, "BIOS-bochs-latest")
vga_rom = os.path.join(bochs_dir, "VGABIOS-lgpl-latest.bin")
if not os.path.isfile(vga_rom):
    vga_rom = os.path.join(bochs_dir, "VGABIOS-lgpl-latest")
BOCHS_CAPS = bochs_caps.get_bochs_caps(BOCHS)


def pack_image(tmp, mbr_bin, ldr_bin, krn_exe, name="os.img"):
    # Pack 10 MiB flat disk image (C=20, H=16, S=63 => 20160 sectors = 10321920 bytes)
    with open(mbr_bin, "rb") as f:
        mbr_bytes = f.read()
    with open(ldr_bin, "rb") as f:
        ldr_bytes = f.read()
    with open(krn_exe, "rb") as f:
        krn_bytes = f.read()

    img_size = 20 * 16 * 63 * 512
    img = bytearray(img_size)
    img[0:len(mbr_bytes)] = mbr_bytes
    img[512:512 + len(ldr_bytes)] = ldr_bytes
    img[5 * 512:5 * 512 + len(krn_bytes)] = krn_bytes
    os_img = os.path.join(tmp, name)
    with open(os_img, "wb") as f:
        f.write(img)
    return os_img


def boot_and_drive(tmp, os_img, steps, tag="boot"):
    """Boot os_img in Bochs, drive `steps` over COM1, return (serial_out, e9_text, dur, booted)."""
    # Pick an unused local TCP port for COM1 socket-server
    s_tmp = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s_tmp.bind(("127.0.0.1", 0))
    port = s_tmp.getsockname()[1]
    s_tmp.close()

    boot_dir = os.path.join(tmp, tag)
    os.makedirs(boot_dir, exist_ok=True)
    bochs_log = os.path.join(boot_dir, "bochs.log")
    bochsrc = os.path.join(boot_dir, "os.bochsrc")
    e9_line = (BOCHS_CAPS["e9_line"] + "\n") if BOCHS_CAPS["e9_line"] else ""
    safe_log = "".join(line + "\n" for line in bochs_caps.SAFE_LOG_LINES)
    with open(bochsrc, "w", encoding="utf-8") as f:
        f.write(
            # 日志动作放最前，统一取 SAFE_LOG_LINES（Windows 上 ask/fatal/warn
            # 都会弹模态框阻塞宿主，BUG-089）。
            safe_log
            + f"memory: guest=32, host=32\n"
            f"romimage: file=\"{bios_rom}\"\n"
            f"vgaromimage: file=\"{vga_rom}\"\n"
            f"ata0: enabled=1, ioaddr1=0x1f0, ioaddr2=0x3f0, irq=14\n"
            f"ata0-master: type=disk, path=\"{os_img}\", mode=flat, cylinders=20, heads=16, spt=63\n"
            f"boot: disk\n"
            f"com1: enabled=1, mode=socket-server, dev=127.0.0.1:{port}\n"
            + e9_line
            + f"display_library: nogui\n"
            f"log: \"{bochs_log}\"\n"
        )

    argv = [BOCHS, "-q", "-f", bochsrc]
    if BOCHS_CAPS["needs_continue_rc"]:
        # 调试器构建的 Bochs 停在 <bochs:N> 提示符；每个 boot_dir 独立 rc
        # 文件，避免 5 路并发互相覆盖。
        rc_path = os.path.join(boot_dir, "continue.rc")
        with open(rc_path, "w", encoding="ascii", newline="\n") as f:
            f.write("c\n")
        argv += ["-rc", rc_path]

    t0 = time.time()
    proc = subprocess.Popen(
        argv,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        stdin=subprocess.DEVNULL,
        **no_window_kwargs(),
    )

    e9_chunks = []

    def drain_e9():
        try:
            while True:
                chunk = proc.stdout.read(256)
                if not chunk:
                    break
                e9_chunks.append(chunk.decode("utf-8", errors="replace"))
        except Exception:
            pass

    t_e9 = threading.Thread(target=drain_e9, daemon=True)
    t_e9.start()

    serial_out = ""

    def read_until(marker, timeout_s=8.0):
        nonlocal serial_out
        end_t = time.time() + timeout_s
        while time.time() < end_t:
            if marker in serial_out:
                return True
            try:
                data = sock.recv(4096)
                if data:
                    serial_out += data.decode("utf-8", errors="replace")
                else:
                    time.sleep(0.02)
            except socket.timeout:
                pass
        return marker in serial_out

    sock = None
    deadline = time.time() + 10.0
    while time.time() < deadline:
        try:
            sock = socket.create_connection(("127.0.0.1", port), timeout=1.0)
            break
        except OSError:
            if proc.poll() is not None:
                break
            time.sleep(0.05)

    booted = False
    conn_status = "sock=none"
    if sock is None:
        log_tail = ""
        try:
            with open(bochs_log, "r", encoding="utf-8", errors="replace") as lf:
                log_tail = lf.read()[-400:]
        except Exception as _e:
            log_tail = f"<log-read-error {_e!r}>"
        conn_status = f"sock=none(proc_exit={proc.poll()}) log={log_tail!r}"
    else:
        sock.settimeout(0.2)
        booted = read_until("matum> ", 8.0)
        conn_status = "booted" if booted else f"no-prompt(len={len(serial_out)})"
        if booted:
            for send, marker, timeout in steps:
                sock.sendall(send)
                read_until(marker, timeout)

    try:
        proc.kill()
        proc.wait(timeout=3)
    except Exception:
        pass
    if sock is not None:
        try:
            sock.close()
        except Exception:
            pass
    t_e9.join(timeout=1.0)
    dur_run = time.time() - t0
    e9_text = "".join(e9_chunks)
    return serial_out, e9_text, dur_run, booted, conn_status


def run_group(compiler, prefix):
    """Build and boot the same kernel with one compiler; record shell + exception cases."""
    with tempfile.TemporaryDirectory(dir=TMP_BASE) as tmp:
        mbr_bin = os.path.join(tmp, "mbr.bin")
        ldr_bin = os.path.join(tmp, "loader.bin")
        isr_obj = os.path.join(tmp, "isr.obj")
        krn_asm = os.path.join(tmp, "kernel.asm")
        krn_obj = os.path.join(tmp, "kernel.obj")
        krn_exe = os.path.join(tmp, "kernel.exe")

        # 1. Assemble bootloader + ISR + compile Matum kernel + link PE64
        rc1, out1, d1 = run_tool([TATUM, "--syntax=nasm", "-f", "bin", "-o", mbr_bin, os.path.join(SUITE_DIR, "boot", "mbr.asm")])
        rc2, out2, d2 = run_tool([TATUM, "--syntax=nasm", "-f", "bin", "-o", ldr_bin, os.path.join(SUITE_DIR, "boot", "loader.asm")])
        rc3, out3, d3 = run_tool([TATUM, "--syntax=nasm", "-f", "win64", "-o", isr_obj, os.path.join(SUITE_DIR, "kernel", "isr.asm")])
        # 内核需与 `tatum --syntax=nasm -f win64` 的 isr.obj 链接并被 PE64 引导器加载：
        # 非 COFF 宿主（如 macOS Mach-O 默认）显式追加 --object-format=win64，
        # 产出 COFF64 + Win64 ABI；Windows 宿主命令与改前逐字一致。
        kernel_cmd = [compiler, "--target=x64-freestanding"]
        if HOST_CAPS["object_format"] != "coff64":
            kernel_cmd.append("--object-format=win64")
        kernel_cmd += ["--entry", "kernel_main", "-c", krn_asm, "-o", krn_obj,
                       os.path.join(SUITE_DIR, "kernel", "kernel.mtm")]
        rc4, out4, d4 = run_tool(kernel_cmd)
        rc5, out5, d5 = run_tool([TATUM_LINK, "--image-base", "0x100000", "-e", "kernel_main", "-o", krn_exe, krn_obj, isr_obj])

        build_ok = (rc1 == 0 and rc2 == 0 and rc3 == 0 and rc4 == 0 and rc5 == 0 and os.path.isfile(krn_exe))
        record(
            prefix + "/build_image",
            "x64_os",
            "all 5 build steps exit=0",
            f"rc=({rc1},{rc2},{rc3},{rc4},{rc5})",
            build_ok,
            d1 + d2 + d3 + d4 + d5,
            "tests/x64_os/kernel/kernel.mtm",
            f"{compiler} --target=x64-freestanding kernel.mtm + tatum + tatum-link",
            out1 + out2 + out3 + out4 + out5,
        )

        if build_ok:
            # Bochs locks the disk image exclusively; give each boot its own file
            # so a freshly-killed VM cannot block the next launch with "image locked".
            os_img = pack_image(tmp, mbr_bin, ldr_bin, krn_exe, "os.img")
            os_img_ud = pack_image(tmp, mbr_bin, ldr_bin, krn_exe, "os_ud.img")
            os_img_pf = pack_image(tmp, mbr_bin, ldr_bin, krn_exe, "os_pf.img")
            os_img_pmm = pack_image(tmp, mbr_bin, ldr_bin, krn_exe, "os_pmm.img")
            os_img_vmm = pack_image(tmp, mbr_bin, ldr_bin, krn_exe, "os_vmm.img")

            # 5 个独立的 Bochs 启动各自拥有独立磁盘镜像、独立配置目录与随机端口，可并行执行
            boot_specs = [
                ("cli", os_img, [
                    (b"help\n", "Commands: help clear echo mem info halt reboot", 3.0),
                    (b"info\n", "Long Mode (64-bit)", 3.0),
                    (b"mem\n", "PMM free memory:", 3.0),
                    (b"echo hello_matum_x64\n", "hello_matum_x64", 3.0),
                    (b"halt\n", "System halted.", 3.0),
                ]),
                ("ud", os_img_ud, [(b"ud\n", "vec=6", 3.0)]),
                ("pf", os_img_pf, [(b"pf\n", "cr2=0xDEADBEEF", 3.0)]),
                ("pmm", os_img_pmm, [(b"pmmtest\n", "PMM self-test: OK", 3.0)]),
                ("vmm", os_img_vmm, [(b"vmmtest\n", "PF cr2=0x20000000", 5.0)]),
            ]
            with ThreadPoolExecutor(max_workers=len(boot_specs)) as pool:
                futs = [pool.submit(boot_and_drive, tmp, img, st, tag) for tag, img, st in boot_specs]
                boot_res = [f.result() for f in futs]

            serial_out, e9_text, dur_run, _booted, _conn = boot_res[0]

            boot_ok = "Matum x64 OS booted in 64-bit Long Mode!" in serial_out
            record(
                prefix + "/bochs_boot_long_mode",
                "x64_os",
                "Long Mode boot banner on COM1",
                "booted" if boot_ok else f"serial={serial_out[:400]!r}, e9={e9_text!r}",
                boot_ok,
                dur_run,
                "tests/x64_os/boot/loader.asm",
                "bochs -q -f os.bochsrc",
                serial_out,
            )

            cli_ok = (
                "Commands: help clear echo mem info halt reboot" in serial_out
                and "Long Mode (64-bit)" in serial_out
                and "Usable RAM:" in serial_out
                and "hello_matum_x64" in serial_out
                and "System halted." in serial_out
            )
            record(
                prefix + "/bochs_shell_cli",
                "x64_os",
                "help, info, mem, echo, halt responses on COM1",
                "all matched" if cli_ok else f"serial={serial_out[:400]!r}",
                cli_ok,
                dur_run,
                "tests/x64_os/kernel/kernel.mtm",
                "COM1 interactive commands",
                serial_out,
            )

            pmm_mem_ok = (
                "PMM total frames:" in serial_out
                and "PMM used frames:" in serial_out
                and "PMM free frames:" in serial_out
                and "PMM free memory:" in serial_out
            )
            record(
                prefix + "/pmm_mem_stats",
                "x64_os",
                "PMM total/used/free frames + free memory on COM1 after 'mem'",
                "all matched" if pmm_mem_ok else f"serial={serial_out[:400]!r}",
                pmm_mem_ok,
                dur_run,
                "tests/x64_os/kernel/kernel.mtm",
                "COM1 'mem' PMM statistics",
                serial_out,
            )

            # Boot 2: #UD exception (no error code) via 'ud' command
            serial_ud, _e9_ud, dur_ud, _booted_ud, conn_ud = boot_res[1]
            ud_ok = "vec=6" in serial_ud
            record(
                prefix + "/exception_ud",
                "x64_os",
                "EXC vec=6 on COM1 after 'ud'",
                "vec=6" if ud_ok else f"conn={conn_ud} serial={serial_ud[:400]!r}",
                ud_ok,
                dur_ud,
                "tests/x64_os/kernel/kernel.mtm",
                "COM1 'ud' triggers #UD",
                serial_ud,
            )

            # Boot 3: #PF exception (error code) via 'pf' command
            serial_pf, _e9_pf, dur_pf, _booted_pf, conn_pf = boot_res[2]
            pf_ok = "vec=14" in serial_pf and "cr2=0xDEADBEEF" in serial_pf
            record(
                prefix + "/exception_pf",
                "x64_os",
                "EXC vec=14 + PF cr2=0xDEADBEEF on COM1 after 'pf'",
                "vec=14,cr2=0xDEADBEEF" if pf_ok else f"conn={conn_pf} serial={serial_pf[:400]!r}",
                pf_ok,
                dur_pf,
                "tests/x64_os/kernel/kernel.mtm",
                "COM1 'pf' triggers #PF",
                serial_pf,
            )

            # Boot 4: PMM self-test via 'pmmtest' command
            serial_pmm, _e9_pmm, dur_pmm, _booted_pmm, conn_pmm = boot_res[3]
            pmm_ok = "PMM self-test: OK" in serial_pmm
            record(
                prefix + "/pmm_self_test",
                "x64_os",
                "PMM self-test: OK on COM1 after 'pmmtest'",
                "OK" if pmm_ok else f"conn={conn_pmm} serial={serial_pmm[:400]!r}",
                pmm_ok,
                dur_pmm,
                "tests/x64_os/kernel/kernel.mtm",
                "COM1 'pmmtest' alloc/free/exhaust/reset",
                serial_pmm,
            )

            # Boot 5: VMM self-test via 'vmmtest' command (map/verify/unmap/#PF)
            serial_vmm, _e9_vmm, dur_vmm, _booted_vmm, conn_vmm = boot_res[4]
            vmm_ok = ("VMM map/verify: OK" in serial_vmm) and ("PF cr2=0x20000000" in serial_vmm)
            record(
                prefix + "/vmm_self_test",
                "x64_os",
                "VMM map/verify: OK + PF cr2=0x20000000 on COM1 after 'vmmtest'",
                "OK" if vmm_ok else f"conn={conn_vmm} serial={serial_vmm[:400]!r}",
                vmm_ok,
                dur_vmm,
                "tests/x64_os/kernel/kernel.mtm",
                "COM1 'vmmtest' map/verify/unmap/#PF",
                serial_vmm,
            )


# Primary group: whatever compiler the harness selected (C11 by default).
run_group(COMPILER, "x64_os")

# Secondary group: the L2 bootstrap frontend must compile and boot the same
# kernel with identical observable behavior (T-18 dual-frontend contract).
L2_COMPILER = os.path.join(ROOT, "bootstrap", "l2_stage3.exe")
if os.path.isfile(L2_COMPILER) and os.path.abspath(L2_COMPILER) != os.path.abspath(COMPILER):
    run_group(L2_COMPILER, "x64_os_l2")
else:
    print("[skip] x64_os_l2 需要 bootstrap/l2_stage3.exe（由 bootstrap.ps1 -Mode l2 生成）")

payload = {
    "Passed": passed,
    "Failed": failed,
    "Total": passed + failed,
    "Results": results,
}
print("MATUM_TEST_JSON:" + json.dumps(payload, ensure_ascii=False))
sys.exit(0 if failed == 0 else 1)
