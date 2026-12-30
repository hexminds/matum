"""tests/uefi/test.py — ADR-0031 / NP-07 --target=uefi PE32+ .efi tests."""
import os
import shutil
import struct
import subprocess
import sys
import time
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TMP_BASE = ROOT / "tests" / "_test_tmp" / "uefi"
TMP_BASE.mkdir(parents=True, exist_ok=True)


def _make_work_dir(prefix: str) -> Path:
    d = TMP_BASE / f"{prefix}_{uuid.uuid4().hex[:8]}"
    d.mkdir(parents=True, exist_ok=True)
    return d


def _parse_pe32plus(path: Path) -> dict:
    data = path.read_bytes()
    if len(data) < 0x80:
        raise AssertionError(f"EFI image too small: {len(data)} bytes")
    mz = struct.unpack_from("<H", data, 0)[0]
    if mz != 0x5A4D:
        raise AssertionError(f"bad DOS signature: 0x{mz:04X} (expected 0x5A4D)")
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_off + 24 > len(data) or data[pe_off:pe_off + 4] != b"PE\x00\x00":
        raise AssertionError(f"bad PE signature at offset 0x{pe_off:X}")
    coff_off = pe_off + 4
    machine, num_sections, _ts, _sym_ptr, _num_sym, opt_size, chars = struct.unpack_from(
        "<HHIIIHH", data, coff_off
    )
    opt_off = coff_off + 20
    if opt_off + opt_size > len(data):
        raise AssertionError("truncated optional header")
    magic = struct.unpack_from("<H", data, opt_off)[0]
    entry_rva = struct.unpack_from("<I", data, opt_off + 16)[0]
    subsystem = struct.unpack_from("<H", data, opt_off + 68)[0]
    num_rva_sizes = struct.unpack_from("<I", data, opt_off + 108)[0]
    dd_off = opt_off + 112
    import_rva, import_size = (0, 0)
    iat_rva, iat_size = (0, 0)
    if num_rva_sizes > 1:
        import_rva, import_size = struct.unpack_from("<II", data, dd_off + 1 * 8)
    if num_rva_sizes > 12:
        iat_rva, iat_size = struct.unpack_from("<II", data, dd_off + 12 * 8)

    sec_off = opt_off + opt_size
    sections = {}
    for i in range(num_sections):
        off = sec_off + i * 40
        raw_name = data[off:off + 8].split(b"\x00", 1)[0].decode("ascii", errors="replace")
        vsize, rva, raw_size = struct.unpack_from("<III", data, off + 8)
        sections[raw_name] = (vsize, rva, raw_size)

    return {
        "data": data,
        "machine": machine,
        "chars": chars,
        "magic": magic,
        "entry_rva": entry_rva,
        "subsystem": subsystem,
        "import_rva": import_rva,
        "import_size": import_size,
        "iat_rva": iat_rva,
        "iat_size": iat_size,
        "sections": sections,
    }


def _assert_valid_uefi_pe(path: Path) -> None:
    pe = _parse_pe32plus(path)
    if pe["machine"] != 0x8664:
        raise AssertionError(f"Machine=0x{pe['machine']:04X}, expected 0x8664 (AMD64)")
    if pe["magic"] != 0x020B:
        raise AssertionError(f"Magic=0x{pe['magic']:04X}, expected 0x020B (PE32+)")
    if pe["subsystem"] != 10:
        raise AssertionError(f"Subsystem={pe['subsystem']}, expected 10 (EFI_APPLICATION)")
    if pe["import_rva"] != 0 or pe["import_size"] != 0:
        raise AssertionError(
            f"unexpected import directory: RVA=0x{pe['import_rva']:X} Size={pe['import_size']}"
        )
    if pe["iat_rva"] != 0 or pe["iat_size"] != 0:
        raise AssertionError(
            f"unexpected IAT: RVA=0x{pe['iat_rva']:X} Size={pe['iat_size']}"
        )
    if ".idata" in pe["sections"]:
        raise AssertionError("unexpected .idata section in zero-import UEFI image")
    if b"kernel32.dll" in pe["data"].lower():
        raise AssertionError("unexpected kernel32.dll reference in UEFI image")
    if ".text" not in pe["sections"]:
        raise AssertionError("missing .text section")
    text_vsize, text_rva, _text_raw = pe["sections"][".text"]
    if not (text_rva <= pe["entry_rva"] < text_rva + max(text_vsize, 1)):
        raise AssertionError(
            f"entry RVA 0x{pe['entry_rva']:X} outside .text [0x{text_rva:X}, +0x{text_vsize:X})"
        )
    has_reloc = ".reloc" in pe["sections"]
    stripped = bool(pe["chars"] & 0x0001)
    if has_reloc and stripped:
        raise AssertionError("IMAGE_FILE_RELOCS_STRIPPED must be cleared when .reloc is present")
    if not has_reloc and not stripped:
        raise AssertionError("IMAGE_FILE_RELOCS_STRIPPED must be set when .reloc is absent")


def _run_compiler(compiler: str, args: list[str], cwd: Path | None = None) -> subprocess.CompletedProcess:
    env = os.environ.copy()
    tatum_bin = ROOT.parent / "tatum" / "build" / "release" / "bin"
    if tatum_bin.is_dir():
        sep = os.pathsep
        env["PATH"] = str(tatum_bin) + sep + env.get("PATH", "")
    return subprocess.run(
        [compiler] + args,
        cwd=str(cwd or ROOT),
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=60,
        env=env,
    )


def _case_basic_efi(compiler: str) -> None:
    tmp_dir = _make_work_dir("basic")
    try:
        out_efi = tmp_dir / "bootx64.efi"
        src = ROOT / "tests" / "uefi" / "efi_basic.mtm"
        p = _run_compiler(compiler, ["--target=uefi", "-o", str(out_efi), str(src)])
        if p.returncode != 0:
            raise AssertionError(f"compile failed ({p.returncode}): {p.stdout}{p.stderr}")
        _assert_valid_uefi_pe(out_efi)
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


def _case_custom_entry(compiler: str) -> None:
    tmp_dir = _make_work_dir("entry")
    try:
        out_efi = tmp_dir / "custom.efi"
        src = ROOT / "tests" / "uefi" / "efi_custom_entry.mtm"
        p = _run_compiler(
            compiler, ["--target=uefi", "--entry", "CustomEntry", "-o", str(out_efi), str(src)]
        )
        if p.returncode != 0:
            raise AssertionError(f"compile failed ({p.returncode}): {p.stdout}{p.stderr}")
        _assert_valid_uefi_pe(out_efi)
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


def _case_default_efi_ext(compiler: str) -> None:
    tmp_dir = _make_work_dir("default")
    try:
        src_copy = tmp_dir / "sample.mtm"
        src_copy.write_text(
            (ROOT / "tests" / "uefi" / "efi_basic.mtm").read_text(encoding="utf-8"),
            encoding="utf-8",
        )
        p = _run_compiler(compiler, ["--target=uefi", str(src_copy)], cwd=tmp_dir)
        if p.returncode != 0:
            raise AssertionError(f"compile failed ({p.returncode}): {p.stdout}{p.stderr}")
        out_efi = tmp_dir / "sample.efi"
        if not out_efi.exists():
            raise AssertionError(f"expected default output {out_efi} to exist")
        _assert_valid_uefi_pe(out_efi)
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


def _case_reject_std_layer(compiler: str) -> None:
    tmp_dir = _make_work_dir("std_err")
    try:
        lib_dir = tmp_dir / "lib"
        lib_dir.mkdir()
        (lib_dir / "std_mod.mtm").write_text(
            "namespace std::custom;\nexport function f(): i32 { return 1; }\n", encoding="utf-8"
        )
        out_efi = tmp_dir / "bad.efi"
        src = ROOT / "tests" / "uefi" / "err_uefi_std_import.mtm"
        p = _run_compiler(
            compiler,
            ["--target=uefi", "--lib-path", str(lib_dir), "-o", str(out_efi), str(src)],
        )
        if p.returncode == 0:
            raise AssertionError("expected non-zero exit when importing std layer module")
        combined = p.stdout + p.stderr
        if "not allowed" not in combined:
            raise AssertionError(f"expected std-layer rejection diagnostic, got: {combined!r}")
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


def _case_reject_missing_panic_handler(compiler: str) -> None:
    tmp_dir = _make_work_dir("panic_err")
    try:
        out_efi = tmp_dir / "bad.efi"
        src = ROOT / "tests" / "uefi" / "err_uefi_panic_no_handler.mtm"
        p = _run_compiler(compiler, ["--target=uefi", "-o", str(out_efi), str(src)])
        if p.returncode == 0:
            raise AssertionError("expected non-zero exit when panic() has no #[panic_handler]")
        combined = p.stdout + p.stderr
        if "panic_handler" not in combined:
            raise AssertionError(f"expected #[panic_handler] diagnostic, got: {combined!r}")
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


def main() -> int:
    compiler = tr.resolve_compiler(os.environ.get("MATUM_COMPILER", ""), ROOT)
    cases = [
        ("uefi/basic_pe32plus", "uefi", _case_basic_efi),
        ("uefi/custom_entry", "uefi", _case_custom_entry),
        ("uefi/default_efi_ext", "uefi", _case_default_efi_ext),
        ("uefi/err_reject_std_layer", "compile_error", _case_reject_std_layer),
        ("uefi/err_missing_panic_handler", "compile_error", _case_reject_missing_panic_handler),
    ]
    results = []
    passed = 0
    failed = 0
    for name, ctype, fn in cases:
        t0 = time.monotonic()
        try:
            fn(compiler)
            ok = True
            actual = "OK"
        except Exception as exc:
            ok = False
            actual = str(exc)
        dur = round(time.monotonic() - t0, 3)
        if ok:
            passed += 1
            print(f"  [PASS] {name}")
        else:
            failed += 1
            print(f"  [FAIL] {name}: {actual}")
        results.append({
            "Name": name,
            "Type": ctype,
            "Expected": "OK",
            "Actual": actual,
            "Status": "PASS" if ok else "FAIL",
            "Duration": dur,
            "Source": "",
            "CompileCommand": "",
            "RunCommand": "",
            "Input": "",
            "CompileOutput": actual if not ok else "",
            "Tokens": "",
            "Ast": "",
            "Ir": "",
            "Ssa": "",
        })
    tr.emit_suite_result({
        "Category": "UEFI",
        "Total": len(cases),
        "Passed": passed,
        "Failed": failed,
        "Results": results,
    })
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
