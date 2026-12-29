"""Hosted executable smoke suite (MAC-12 / TC-0197).

Validates that the compiler produces a host-native executable header (Mach-O 64,
PE32+, or ELF64 per format specification) and that the produced executable
really runs with the expected stdout and exit code. Every host runs every case;
no skip or platform-specific assertion weakening is used.
"""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import time
import uuid

root = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(root / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

SUITE_DIR = Path(__file__).resolve().parent
CAPS = tr.get_host_caps()
COMPILER = tr.resolve_compiler(os.environ.get("MATUM_COMPILER", ""), root)
EXE_EXT = CAPS["exe_ext"]
TMP_BASE = root / "tests" / "_test_tmp" / "hosted_smoke"
TMP_BASE.mkdir(parents=True, exist_ok=True)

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
        "Ssa": "",
    })


def check_executable_header(exe_path: Path, fmt: str) -> tuple[bool, str]:
    """Check the executable header against published binary format specs."""
    data = exe_path.read_bytes()
    if fmt == "macho64":
        if len(data) < 32:
            return False, f"macho64: too short ({len(data)} bytes)"
        magic, cputype, _cpusub, filetype, ncmds, sizeofcmds = struct.unpack_from("<IIIIII", data, 0)
        if not (magic == 0xfeedfacf and cputype == 0x01000007 and filetype == 2):
            return False, (f"macho64: magic=0x{magic:08x} cputype=0x{cputype:08x} "
                           f"filetype={filetype} (expect 0xfeedfacf / 0x01000007 / 2)")
        off = 32
        end = min(len(data), 32 + sizeofcmds)
        data_seg = None
        linkedit_seg = None
        bss_info = None
        for _ in range(ncmds):
            if off + 8 > end:
                return False, "macho64: truncated load command"
            cmd, cmdsize = struct.unpack_from("<II", data, off)
            if cmdsize < 8 or off + cmdsize > end:
                return False, f"macho64: invalid cmdsize {cmdsize} at offset {off}"
            if cmd == 0x19 and cmdsize >= 72:  # LC_SEGMENT_64
                segname = data[off + 8:off + 24].split(b"\x00", 1)[0].decode("ascii", errors="replace")
                vmaddr, vmsize, fileoff, filesize = struct.unpack_from("<QQQQ", data, off + 24)
                nsects = struct.unpack_from("<I", data, off + 64)[0]
                if segname == "__DATA":
                    data_seg = (vmaddr, vmsize, fileoff, filesize)
                    soff = off + 72
                    for _s in range(nsects):
                        if soff + 80 > off + cmdsize:
                            return False, "macho64: truncated __DATA section header"
                        sectname = data[soff:soff + 16].split(b"\x00", 1)[0].decode("ascii", errors="replace")
                        s_size = struct.unpack_from("<Q", data, soff + 40)[0]
                        s_flags = struct.unpack_from("<I", data, soff + 64)[0]
                        if sectname == "__bss":
                            bss_info = (s_size, s_flags & 0xff)
                        soff += 80
                elif segname == "__LINKEDIT":
                    linkedit_seg = (vmaddr, vmsize, fileoff, filesize)
            off += cmdsize
        if data_seg is None or linkedit_seg is None:
            return False, f"macho64: missing __DATA or __LINKEDIT segment (data={data_seg}, linkedit={linkedit_seg})"
        if bss_info is None or bss_info[1] != 0x1 or bss_info[0] == 0:
            return False, f"macho64: missing non-empty S_ZEROFILL __DATA.__bss section (got {bss_info})"
        d_vm, d_vmsz, d_foff, d_fsz = data_seg
        l_vm, _l_vmsz, l_foff, _l_fsz = linkedit_seg
        if l_vm < d_vm + d_vmsz or l_foff != d_foff + d_fsz:
            return False, (f"macho64: __LINKEDIT overlaps __DATA or fileoff mismatch "
                           f"(DATA vm=0x{d_vm:x}+0x{d_vmsz:x} file=0x{d_foff:x}+0x{d_fsz:x}, "
                           f"LINKEDIT vm=0x{l_vm:x} file=0x{l_foff:x})")
        return True, (f"macho64: magic=0x{magic:08x} cputype=0x{cputype:08x} "
                      f"filetype={filetype} __bss=S_ZEROFILL({bss_info[0]}B) "
                      f"__LINKEDIT ok")
    if fmt == "coff64":
        if len(data) < 0x40 or data[:2] != b"MZ":
            return False, "coff64: missing MZ DOS stub"
        pe_off = struct.unpack_from("<I", data, 0x3c)[0]
        if pe_off + 6 > len(data) or data[pe_off:pe_off + 4] != b"PE\0\0":
            return False, f"coff64: missing PE signature at 0x{pe_off:x}"
        machine = struct.unpack_from("<H", data, pe_off + 4)[0]
        ok = (machine == 0x8664)
        return ok, f"coff64: PE32+ Machine=0x{machine:04x} (expect 0x8664)"
    if fmt == "elf64":
        if len(data) < 64 or data[:4] != b"\x7fELF":
            return False, "elf64: missing ELF magic"
        ei_class, ei_data = data[4], data[5]
        e_type, e_machine = struct.unpack_from("<HH", data, 16)
        ok = (ei_class == 2 and ei_data == 1 and e_type == 2 and e_machine == 62)
        return ok, (f"elf64: class={ei_class} data={ei_data} type={e_type} "
                    f"machine={e_machine} (expect 2 / 1 / 2 / 62)")
    return False, f"unsupported object_format '{fmt}'"


def compile_and_run(name, src_name, expect_out, expect_exit, run_args=None,
                    verify_header=False, expect_header=""):
    src_path = SUITE_DIR / src_name
    tag = uuid.uuid4().hex[:10]
    exe_path = TMP_BASE / f"smoke_{tag}{EXE_EXT}"
    compile_cmd = [COMPILER, "-o", str(exe_path), str(src_path)]
    t0 = time.time()
    try:
        p = subprocess.run(compile_cmd, capture_output=True, text=True,
                           encoding="utf-8", errors="replace")
        compile_out = ((p.stdout or "") + (p.stderr or "")).strip()
        if p.returncode != 0 or not exe_path.is_file():
            record(name, "run", expect_out,
                   f"compile failed (exit={p.returncode}): {compile_out}",
                   False, time.time() - t0, src_name,
                   " ".join(compile_cmd), compile_out)
            return
        header_desc = ""
        if verify_header:
            hdr_ok, header_desc = check_executable_header(exe_path, CAPS["object_format"])
            if not hdr_ok:
                record(name, "run",
                       f"header {expect_header}, stdout={expect_out!r}, exit={expect_exit}",
                       f"header {header_desc}", False, time.time() - t0,
                       src_name, " ".join(compile_cmd), compile_out)
                return
        r = subprocess.run([str(exe_path.resolve()), *(run_args or [])],
                           capture_output=True, text=True,
                           encoding="utf-8", errors="replace")
        actual_out = ((r.stdout or "") + (r.stderr or "")).replace("\r\n", "\n").strip()
        expected_desc = (f"header {expect_header}, stdout={expect_out!r}, exit={expect_exit}"
                         if verify_header else f"stdout={expect_out!r}, exit={expect_exit}")
        actual_desc = (f"header {header_desc}, stdout={actual_out!r}, exit={r.returncode}"
                       if verify_header else f"stdout={actual_out!r}, exit={r.returncode}")
        ok = (actual_out == expect_out and r.returncode == expect_exit)
        record(name, "run", expected_desc, actual_desc, ok,
               time.time() - t0, src_name, " ".join(compile_cmd), compile_out)
    finally:
        tr.remove_path_safe(exe_path)


print("\n--- Hosted Smoke (MAC-12) ---")

compile_and_run(
    "hosted_smoke/hello_executable_header_and_run",
    "hello.mtm",
    "Hello, World!",
    0,
    verify_header=True,
    expect_header="Mach-O 64 MH_EXECUTE x86_64 / PE32+ 0x8664 / ELF64 EM_X86_64 ET_EXEC",
)

compile_and_run(
    "hosted_smoke/argv_and_exit_code",
    "args_exit.mtm",
    "2\nsmoke-arg",
    7,
    run_args=["smoke-arg"],
)

compile_and_run(
    "hosted_smoke/multifile_run",
    "mod_main.mtm",
    "42",
    0,
)


def check_newline_bytes(name, src_name, expect_bytes):
    """Byte-exact stdout check (BUG-102): test_runner normalizes CRLF, so this
    assertion must inspect raw bytes on both front ends."""
    src_path = SUITE_DIR / src_name
    tag = uuid.uuid4().hex[:10]
    exe_path = TMP_BASE / f"nl_{tag}{EXE_EXT}"
    compile_cmd = [COMPILER, "-o", str(exe_path), str(src_path)]
    t0 = time.time()
    try:
        p = subprocess.run(compile_cmd, capture_output=True)
        compile_out = ((p.stdout or b"") + (p.stderr or b"")).decode("utf-8", errors="replace").strip()
        if p.returncode != 0 or not exe_path.is_file():
            record(name, "run", f"stdout bytes={expect_bytes!r}, exit=0",
                   f"compile failed (exit={p.returncode}): {compile_out}",
                   False, time.time() - t0, src_name, " ".join(compile_cmd), compile_out)
            return
        r = subprocess.run([str(exe_path.resolve())], capture_output=True)
        actual = r.stdout or b""
        ok = (r.returncode == 0 and actual == expect_bytes)
        record(name, "run", f"stdout bytes={expect_bytes!r}, exit=0",
               f"stdout bytes={actual!r}, exit={r.returncode}",
               ok, time.time() - t0, src_name, " ".join(compile_cmd), compile_out)
    finally:
        tr.remove_path_safe(exe_path)


expect_nl = b"A\r\n" if os.name == "nt" else b"A\n"
check_newline_bytes("hosted_smoke/println_newline_bytes", "println_newline.mtm", expect_nl)

payload = {
    "Passed": passed,
    "Failed": failed,
    "Total": passed + failed,
    "Results": results,
}
print("MATUM_TEST_JSON:" + json.dumps(payload, ensure_ascii=False))
sys.exit(0 if failed == 0 else 1)
