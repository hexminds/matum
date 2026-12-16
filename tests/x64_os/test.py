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
        os.path.join(ROOT, "..", "tatum", "build-release", "bin", "Release", "tatum.exe"),
        os.path.join(ROOT, "..", "tatum", "build", "bin", "Release", "tatum.exe"),
    ],
    "tatum",
)
TATUM_LINK = find_exe(
    "MATUM_TATUM_LINK",
    [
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

bochs_dir = os.path.dirname(BOCHS)
bios_rom = os.path.join(bochs_dir, "BIOS-bochs-latest")
vga_rom = os.path.join(bochs_dir, "VGABIOS-lgpl-latest.bin")
if not os.path.isfile(vga_rom):
    vga_rom = os.path.join(bochs_dir, "VGABIOS-lgpl-latest")


def run_group(compiler, prefix):
    """Build and boot the same kernel with one compiler; record 3 cases."""
    with tempfile.TemporaryDirectory(dir=TMP_BASE) as tmp:
        mbr_bin = os.path.join(tmp, "mbr.bin")
        ldr_bin = os.path.join(tmp, "loader.bin")
        isr_obj = os.path.join(tmp, "isr.obj")
        krn_asm = os.path.join(tmp, "kernel.asm")
        krn_obj = os.path.join(tmp, "kernel.obj")
        krn_exe = os.path.join(tmp, "kernel.exe")
        os_img = os.path.join(tmp, "os.img")

        # 1. Assemble bootloader + ISR + compile Matum kernel + link PE64
        rc1, out1, d1 = run_tool([TATUM, "--syntax=nasm", "-f", "bin", "-o", mbr_bin, os.path.join(SUITE_DIR, "boot", "mbr.asm")])
        rc2, out2, d2 = run_tool([TATUM, "--syntax=nasm", "-f", "bin", "-o", ldr_bin, os.path.join(SUITE_DIR, "boot", "loader.asm")])
        rc3, out3, d3 = run_tool([TATUM, "--syntax=nasm", "-f", "win64", "-o", isr_obj, os.path.join(SUITE_DIR, "kernel", "isr.asm")])
        rc4, out4, d4 = run_tool([compiler, "--target=x64-freestanding", "--entry", "kernel_main", "-c", krn_asm, "-o", krn_obj, os.path.join(SUITE_DIR, "kernel", "kernel.mtm")])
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
            with open(os_img, "wb") as f:
                f.write(img)

            # Pick an unused local TCP port for COM1 socket-server
            s_tmp = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            s_tmp.bind(("127.0.0.1", 0))
            port = s_tmp.getsockname()[1]
            s_tmp.close()

            bochs_log = os.path.join(tmp, "bochs.log")
            bochsrc = os.path.join(tmp, "os.bochsrc")
            with open(bochsrc, "w", encoding="utf-8") as f:
                f.write(
                    f"memory: guest=32, host=32\n"
                    f"romimage: file=\"{bios_rom}\"\n"
                    f"vgaromimage: file=\"{vga_rom}\"\n"
                    f"ata0: enabled=1, ioaddr1=0x1f0, ioaddr2=0x3f0, irq=14\n"
                    f"ata0-master: type=disk, path=\"{os_img}\", mode=flat, cylinders=20, heads=16, spt=63\n"
                    f"boot: disk\n"
                    f"com1: enabled=1, mode=socket-server, dev=127.0.0.1:{port}\n"
                    f"port_e9_hack: enabled=1, all_rings=1\n"
                    f"display_library: nogui\n"
                    f"panic: action=fatal\n"
                    f"error: action=report\n"
                    f"info: action=ignore\n"
                    f"debug: action=ignore\n"
                    f"log: \"{bochs_log}\"\n"
                )

            t0 = time.time()
            proc = subprocess.Popen(
                [BOCHS, "-q", "-f", bochsrc],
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

            if sock is not None:
                sock.settimeout(0.2)

                booted = read_until("matum> ", 8.0)
                if booted:
                    sock.sendall(b"help\n")
                    read_until("Commands: help clear echo mem info halt reboot", 3.0)
                    sock.sendall(b"info\n")
                    read_until("Long Mode (64-bit)", 3.0)
                    sock.sendall(b"mem\n")
                    read_until("Usable RAM:", 3.0)
                    sock.sendall(b"echo hello_matum_x64\n")
                    read_until("hello_matum_x64", 3.0)
                    sock.sendall(b"halt\n")
                    read_until("System halted.", 3.0)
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
