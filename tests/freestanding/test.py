import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import time

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(root, "tests", "scripts"))
import test_runner as tr  # noqa: E402

CAPS = tr.get_host_caps()
COMPILER = os.environ.get("MATUM_COMPILER", "")
if not COMPILER:
    COMPILER = os.path.join(root, "build", "matumc.exe")

TMP_BASE = os.path.join(root, "tests", "_test_tmp", "freestanding")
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


with tempfile.TemporaryDirectory(dir=TMP_BASE) as tmp:
    # 1. Minimal kernel assembly: no Win32 / matum_start glue
    k_src = os.path.join(tmp, "kernel_min.mtm")
    k_asm = os.path.join(tmp, "kernel_min.asm")
    with open(k_src, "w", encoding="utf-8") as f:
        f.write(
            "unsafe function kernel_main(): i64 {\n"
            "    let vga: pointer(u16) = cast(pointer(u16), 0xB8000);\n"
            "    dereference(vga) = cast(u16, 0x0F41);\n"
            "    return 42;\n"
            "}\n"
        )
    cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", k_asm, k_src]
    rc, out, dur = run_cmd(cmd)
    asm_txt = ""
    if os.path.exists(k_asm):
        with open(k_asm, "r", encoding="utf-8", errors="replace") as f:
            asm_txt = f.read()
    forbidden = ["matum_start", "ExitProcess", "GetProcessHeap", "HeapAlloc", "GetStdHandle", "WriteFile"]
    leaks = [sym for sym in forbidden if sym in asm_txt]
    ok = (rc == 0) and tr.asm_has_public(asm_txt, "kernel_main") and ("kernel_main" in asm_txt) and (len(leaks) == 0)
    record(
        "freestanding/asm_no_win32_glue",
        "freestanding",
        "exit=0, PUBLIC kernel_main, zero Win32 glue",
        f"exit={rc}, leaks={leaks}",
        ok,
        dur,
        k_src,
        " ".join(cmd),
        out,
    )

    # 2. Assemble freestanding COFF64 .obj via tatum
    k_obj = os.path.join(tmp, "kernel_min.obj")
    cmd = [COMPILER, "--target=x64-freestanding", "-c", k_asm, "-o", k_obj, k_src]
    rc, out, dur = run_cmd(cmd)
    # 对象格式按宿主能力断言：COFF64 校验 0x8664 魔数；Mach-O 64 校验
    # 魔数 0xfeedfacf + cputype x86_64(0x01000007) + filetype MH_OBJECT(1)。
    obj_fmt = CAPS["object_format"]
    magic_ok = False
    hdr_actual = f"magic_ok={magic_ok}"
    if os.path.exists(k_obj) and os.path.getsize(k_obj) >= 20:
        with open(k_obj, "rb") as f:
            hdr = f.read(20)
        if obj_fmt == "coff64":
            magic_ok = (hdr[:2] == b"\x64\x86")
            hdr_actual = f"magic_ok={magic_ok}"
        elif obj_fmt == "elf64":
            # TC-0360: ELF64 小端 ET_REL——magic 0x7f454c46、EI_CLASS=2
            # （64 位）、EI_DATA=1（LSB）、e_type=1（ET_REL）、
            # e_machine=62（x86-64）。
            e_type, e_machine = struct.unpack_from("<HH", hdr, 16)
            magic_ok = (hdr[:4] == b"\x7fELF" and hdr[4] == 2 and hdr[5] == 1
                        and e_type == 1 and e_machine == 62)
            hdr_actual = (f"magic=0x{struct.unpack_from('<I', hdr, 0)[0]:08x}, "
                          f"ei_class={hdr[4]}, ei_data={hdr[5]}, "
                          f"e_type={e_type}, e_machine={e_machine}, magic_ok={magic_ok}")
        else:
            magic, cputype, _cpusub, filetype = struct.unpack_from("<IIII", hdr, 0)
            magic_ok = (magic == 0xfeedfacf and cputype == 0x01000007 and filetype == 1)
            hdr_actual = (f"magic=0x{magic:08x}, cputype=0x{cputype:08x}, "
                          f"filetype={filetype}, magic_ok={magic_ok}")
    if obj_fmt == "coff64":
        obj_expect = "exit=0, COFF64 magic 0x8664"
    elif obj_fmt == "elf64":
        obj_expect = ("exit=0, ELF64 ET_REL magic 0x7f454c46, ei_class=2, ei_data=1, "
                      "e_type=1, e_machine=62 (x86-64)")
    else:
        obj_expect = ("exit=0, Mach-O 64-bit object magic 0xfeedfacf, "
                      "cputype 0x01000007, filetype 1 (MH_OBJECT)")
    record(
        "freestanding/tatum_coff64_obj",
        "freestanding",
        obj_expect,
        f"exit={rc}, {hdr_actual}",
        (rc == 0 and magic_ok),
        dur,
        k_src,
        " ".join(cmd),
        out,
    )

    # 3. Custom entry symbol
    c_src = os.path.join(tmp, "custom_entry.mtm")
    c_asm = os.path.join(tmp, "custom_entry.asm")
    with open(c_src, "w", encoding="utf-8") as f:
        f.write("function os_entry(): void { return; }\n")
    cmd = [COMPILER, "--target=x64-freestanding", "--entry", "os_entry", "-S", "-c", c_asm, c_src]
    rc, out, dur = run_cmd(cmd)
    c_txt = ""
    if os.path.exists(c_asm):
        with open(c_asm, "r", encoding="utf-8", errors="replace") as f:
            c_txt = f.read()
    ok = (rc == 0) and tr.asm_has_public(c_txt, "os_entry") and ("matum_start" not in c_txt)
    record(
        "freestanding/custom_entry",
        "freestanding",
        "exit=0, PUBLIC os_entry",
        f"exit={rc}",
        ok,
        dur,
        c_src,
        " ".join(cmd),
        out,
    )

    # 4. Reject host runtime println in freestanding mode
    p_src = os.path.join(tmp, "reject_println.mtm")
    p_asm = os.path.join(tmp, "reject_println.asm")
    with open(p_src, "w", encoding="utf-8") as f:
        f.write(
            "function kernel_main(): void {\n"
            "    println(\"hello\");\n"
            "}\n"
        )
    cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", p_asm, p_src]
    rc, out, dur = run_cmd(cmd)
    ok = (rc != 0) and ("println" in out)
    record(
        "freestanding/reject_host_println",
        "compile_error",
        "non-zero exit and undeclared 'println'",
        f"exit={rc}",
        ok,
        dur,
        p_src,
        " ".join(cmd),
        out,
    )

    # 5. Naked + port/halt inline asm compiles to .obj via tatum
    i_src = os.path.join(tmp, "naked_and_io.mtm")
    i_asm = os.path.join(tmp, "naked_and_io.asm")
    i_obj = os.path.join(tmp, "naked_and_io.obj")
    with open(i_src, "w", encoding="utf-8") as f:
        f.write(
            "#[naked]\n"
            "unsafe function isr_stub(): void {\n"
            "    asm { cli; hlt }\n"
            "}\n"
            "unsafe function pic_eoi(): void {\n"
            # 十进制 32（== 0x20）两方言（MASM 与 Tatum）都接受；`20h` 仅在 MASM 方言合法。
            "    asm { mov dx, 32; mov al, 32; out dx, al }\n"
            "}\n"
            "function kernel_main(): void {\n"
            "    pic_eoi();\n"
            "    return;\n"
            "}\n"
        )
    cmd = [COMPILER, "--target=x64-freestanding", "-c", i_asm, "-o", i_obj, i_src]
    rc, out, dur = run_cmd(cmd)
    ok = (rc == 0) and os.path.exists(i_obj)
    record(
        "freestanding/naked_and_port_io",
        "freestanding",
        "exit=0, obj generated",
        f"exit={rc}",
        ok,
        dur,
        i_src,
        " ".join(cmd),
        out,
    )

    # 6. #[interrupt] emits iretq in -S assembly
    irq_src = os.path.join(tmp, "irq_fn.mtm")
    irq_asm = os.path.join(tmp, "irq_fn.asm")
    with open(irq_src, "w", encoding="utf-8") as f:
        f.write(
            "#[interrupt]\n"
            "unsafe function irq_noop(): void {\n"
            "    return;\n"
            "}\n"
        )
    cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", irq_asm, irq_src]
    rc, out, dur = run_cmd(cmd)
    irq_txt = ""
    if os.path.exists(irq_asm):
        with open(irq_asm, "r", encoding="utf-8", errors="replace") as f:
            irq_txt = f.read()
    ok = (rc == 0) and ("iretq" in irq_txt)
    record(
        "freestanding/interrupt_emits_iretq",
        "freestanding",
        "exit=0, iretq emitted",
        f"exit={rc}",
        ok,
        dur,
        irq_src,
        " ".join(cmd),
        out,
    )

    # 6b. BUG-168 / TC-0359: #[interrupt] saves and restores all GP registers
    # around the handler body before iretq.
    irq_save_src = os.path.join(tmp, "irq_save_gp.mtm")
    irq_save_asm = os.path.join(tmp, "irq_save_gp.asm")
    with open(irq_save_src, "w", encoding="utf-8") as f:
        f.write(
            "let irq_counter: u64 = 0;\n"
            "unsafe function irq_bump(x: u64): u64 {\n"
            "    return x + 1;\n"
            "}\n"
            "#[interrupt]\n"
            "unsafe function irq_save_probe(): void {\n"
            "    irq_counter = irq_bump(irq_counter);\n"
            "    return;\n"
            "}\n"
        )
    cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", irq_save_asm, irq_save_src]
    rc, out, dur = run_cmd(cmd)
    irq_save_txt = ""
    if os.path.exists(irq_save_asm):
        with open(irq_save_asm, "r", encoding="utf-8", errors="replace") as f:
            irq_save_txt = f.read()
    gp_regs = [
        "rax", "rbx", "rcx", "rdx", "rsi", "rdi",
        "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15",
    ]
    missing = [
        f"{op} {reg}"
        for op in ("push", "pop")
        for reg in gp_regs
        if not re.search(rf"\b{op}\s+{reg}\b", irq_save_txt)
    ]
    has_cld = re.search(r"\bcld\b", irq_save_txt) is not None
    ok = (rc == 0) and ("iretq" in irq_save_txt) and has_cld and not missing
    record(
        "freestanding/interrupt_saves_gp_regs",
        "freestanding",
        "exit=0, push/pop all 14 GP regs + cld + iretq",
        f"exit={rc}, missing={len(missing)}, cld={has_cld}",
        ok,
        dur,
        irq_save_src,
        " ".join(cmd),
        out + ("" if not missing else " missing: " + ", ".join(missing)),
    )

    # 6c. ADR-0083 / TC-0373: #[interrupt] signature checks and #[naked] body check
    adr83_neg_cases = [
        (
            "freestanding/interrupt_rejects_param",
            "#[interrupt]\nunsafe function bad_irq(code: u64): void {\n    return;\n}\n",
            "'#[interrupt]' function must take no parameters and return void, (), or never",
        ),
        (
            "freestanding/interrupt_rejects_non_void_return",
            "#[interrupt]\nunsafe function bad_irq_ret(): i32 {\n    return 0;\n}\n",
            "'#[interrupt]' function must take no parameters and return void, (), or never",
        ),
        (
            "freestanding/naked_rejects_non_asm_stmt",
            "#[naked]\nunsafe function bad_naked(): void {\n    let x: i32 = 1;\n}\n",
            "naked function body may only contain asm blocks",
        ),
    ]
    for cname, src_body, expected_diag in adr83_neg_cases:
        n_src = os.path.join(tmp, f"{cname.split('/')[-1]}.mtm")
        n_asm = os.path.join(tmp, f"{cname.split('/')[-1]}.asm")
        with open(n_src, "w", encoding="utf-8") as f:
            f.write(src_body)
        ncmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", n_asm, n_src]
        nrc, nout, ndur = run_cmd(ncmd)
        nok = (nrc != 0) and (expected_diag in nout)
        record(
            cname,
            "freestanding",
            f"exit!=0, diag contains: {expected_diag}",
            f"exit={nrc}",
            nok,
            ndur,
            n_src,
            " ".join(ncmd),
            nout,
        )

    # 7. Heap-hook contract (ADR-0027 / TC-0098): user-provided malloc/realloc/
    # free must emit unmangled PUBLIC symbols (not matum_fn_*), direct calls wire
    # to call malloc/realloc/free, and no Win32 heap glue leaks into freestanding output.
    hh_src = os.path.join(tmp, "heap_hook.mtm")
    hh_asm = os.path.join(tmp, "heap_hook.asm")
    with open(hh_src, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "class Box {\n"
            "    v: int;\n"
            "    function init(x: int): void { self.v = x; }\n"
            "}\n"
            "function malloc(size: usize): pointer(byte) {\n"
            "    return cast(pointer(byte), 0x100000);\n"
            "}\n"
            "function realloc(p: pointer(byte), new_size: usize): pointer(byte) {\n"
            "    return p;\n"
            "}\n"
            "function free(p: pointer(byte)): void {\n"
            "    return;\n"
            "}\n"
            "unsafe function kernel_main(): int {\n"
            "    let b: pointer(byte) = malloc(size_of(Box));\n"
            "    let q: pointer(byte) = realloc(b, 16);\n"
            "    free(q);\n"
            "    return 0;\n"
            "}\n"
        )
    cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", hh_asm, hh_src]
    rc, out, dur = run_cmd(cmd)
    hh_txt = ""
    if os.path.exists(hh_asm):
        with open(hh_asm, "r", encoding="utf-8", errors="replace") as f:
            hh_txt = f.read()
    mangled = [s for s in ["matum_fn_malloc", "matum_fn_realloc", "matum_fn_free"]
               if s in hh_txt]
    glue = [s for s in ["GetProcessHeap", "HeapAlloc", "HeapFree", "ExitProcess"]
            if s in hh_txt]
    ok = ((rc == 0)
          and tr.asm_has_public(hh_txt, "malloc")
          and tr.asm_has_public(hh_txt, "realloc")
          and tr.asm_has_public(hh_txt, "free")
          and ("call malloc" in hh_txt)
          and ("call realloc" in hh_txt)
          and ("call free" in hh_txt)
          and (len(mangled) == 0)
          and (len(glue) == 0))
    record(
        "freestanding/heap_hook_unmangled_symbols",
        "freestanding",
        "exit=0, PUBLIC malloc/realloc/free (unmangled), call malloc/realloc/free, no Win32 heap glue",
        f"exit={rc}, mangled={mangled}, glue={glue}",
        ok,
        dur,
        hh_src,
        " ".join(cmd),
        out,
    )

    # 8-9. ADR-0062 D-A: new/delete are removed on all targets (including freestanding).
    diag = "new/delete are removed; use explicit Allocator (alloc_raw/free_raw or Arena)"
    for cname, body in [
        ("heap_hook_missing_malloc",
         "class Box {\n"
         "    v: int;\n"
         "    function init(x: int): void { self.v = x; }\n"
         "}\n"
         "function kernel_main(): int {\n"
         "    let b: pointer(Box) = new Box(7);\n"
         "    return 0;\n"
         "}\n"),
        ("heap_hook_missing_free",
         "class Box {\n"
         "    v: int;\n"
         "    function init(x: int): void { self.v = x; }\n"
         "}\n"
         "function malloc(size: usize): pointer(byte) {\n"
         "    return cast(pointer(byte), 0x100000);\n"
         "}\n"
         "function kernel_main(): int {\n"
         "    let b: pointer(Box) = new Box(7);\n"
         "    delete b;\n"
         "    return 0;\n"
         "}\n"),
    ]:
        src = os.path.join(tmp, cname + ".mtm")
        asm = os.path.join(tmp, cname + ".asm")
        with open(src, "w", encoding="utf-8", newline="\n") as f:
            f.write(body)
        cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", asm, src]
        rc, out, dur = run_cmd(cmd)
        ok = (rc != 0) and (diag in out)
        record(
            "freestanding/" + cname,
            "compile_error",
            f"non-zero exit + {diag!r}",
            f"exit={rc}, contains={diag in out}",
            ok,
            dur,
            src,
            " ".join(cmd),
            out,
        )

    # 10. TC-0133: core.memory L3 views in freestanding pull in byte-op externs
    # but zero heap-hook references (FR-33 / ADR-0030 "core has no heap").
    cm_src = os.path.join(tmp, "core_memory_only.mtm")
    cm_asm = os.path.join(tmp, "core_memory_only.asm")
    with open(cm_src, "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "import \"memory\";\n"
            "unsafe function kernel_main(): int {\n"
            "    let dst: pointer(byte) = cast(pointer(byte), 0x10000);\n"
            "    let s: Slice;\n"
            "    s.data = dst;\n"
            "    s.length = 4;\n"
            "    dereference(s.data) = 65;\n"
            "    return cast(int, s.length);\n"
            "}\n"
        )
    cmd = [COMPILER, "--target=x64-freestanding", "-S", "-c", cm_asm, cm_src]
    rc, out, dur = run_cmd(cmd)
    cm_txt = ""
    if os.path.exists(cm_asm):
        with open(cm_asm, "r", encoding="utf-8", errors="replace") as f:
            cm_txt = f.read()
    heap_refs = [sym for sym in ("malloc", "realloc", "free") if sym in cm_txt]
    has_core_bytes = tr.asm_has_extern_fn(cm_txt, "memcpy")
    ok = ((rc == 0)
          and tr.asm_has_public(cm_txt, "kernel_main")
          and has_core_bytes
          and (len(heap_refs) == 0))
    record(
        "freestanding/core_memory_no_heap_refs",
        "freestanding",
        "exit=0, PUBLIC kernel_main, core.memory byte externs, zero malloc/realloc/free",
        f"exit={rc}, has_core_bytes={has_core_bytes}, heap_refs={heap_refs}",
        ok,
        dur,
        cm_src,
        " ".join(cmd),
        out,
    )

    # 11. TC-0134 / ADR-0030 decision 5: --target=x64-freestanding admits only
    # core/alloc layers and explicitly rejects std layer modules by their
    # `module` declaration (I-06: positive capability + compile_error negative
    # cases asserting diagnostic text, not just exit codes).
    lib_dir = os.path.join(root, "src", "lib")

    def write_case(fname, text):
        path = os.path.join(tmp, fname)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        return path

    layer_pos_src = write_case(
        "layer_core_alloc.mtm",
        "import \"memory\";\n"
        "import \"alloc_heap\";\n"
        "unsafe function kernel_main(): int {\n"
        "    let dst: pointer(byte) = cast(pointer(byte), 0x10000);\n"
        "    let s: Slice;\n"
        "    s.data = dst;\n"
        "    s.length = 4;\n"
        "    dereference(s.data) = 65;\n"
        "    return cast(int, s.length);\n"
        "}\n",
    )
    layer_pos_asm = os.path.join(tmp, "layer_core_alloc.asm")
    cmd = [COMPILER, "--target=x64-freestanding", "-L", lib_dir, "-S", "-c", layer_pos_asm, layer_pos_src]
    rc, out, dur = run_cmd(cmd)
    pos_txt = ""
    if os.path.exists(layer_pos_asm):
        with open(layer_pos_asm, "r", encoding="utf-8", errors="replace") as f:
            pos_txt = f.read()
    ok = (rc == 0) and tr.asm_has_public(pos_txt, "kernel_main")
    record(
        "freestanding/core_alloc_layers_allowed",
        "freestanding",
        "exit=0, core.memory + alloc.heap allowed, PUBLIC kernel_main",
        f"exit={rc}, has_main={tr.asm_has_public(pos_txt, 'kernel_main')}",
        ok,
        dur,
        layer_pos_src,
        " ".join(cmd),
        out,
    )

    std_modules = [
        "stdio", "sys", "stdio_intrinsics", "stdio_linux", "stdio_win",
        "fileio", "fileio_intrinsics",
    ]
    for idx, mod in enumerate(std_modules):
        neg_src = write_case(
            f"std_layer_{mod}.mtm",
            f"import \"{mod}\";\n"
            "unsafe function kernel_main(): i64 { return 0; }\n",
        )
        neg_asm = os.path.join(tmp, f"std_layer_{mod}.asm")
        cmd = [COMPILER, "--target=x64-freestanding", "-L", lib_dir, "-S", "-c", neg_asm, neg_src]
        rc, out, dur = run_cmd(cmd)
        has_module = f"std layer module 'std::{mod}'" in out
        has_target = "x64-freestanding" in out
        has_loc = ("error:" in out) and (":1:" in out)
        ok = (rc != 0) and has_module and has_target and has_loc
        record(
            f"freestanding/std_layer_rejected_{mod}",
            "compile_error",
            f"non-zero exit + std layer module 'std::{mod}' + x64-freestanding + file:line",
            f"exit={rc}, module={has_module}, target={has_target}, loc={has_loc}",
            ok,
            dur,
            neg_src,
            " ".join(cmd),
            out,
        )

    # Layer gate must follow the `namespace` declaration rather than the file name.
    custom_std_src = write_case(
        "custom_std_decl.mtm",
        "namespace std::custom;\n"
        "export function custom_helper(): i64 { return 1; }\n",
    )
    decl_neg_src = write_case(
        "std_layer_custom_decl.mtm",
        "import \"custom_std_decl\";\n"
        "unsafe function kernel_main(): i64 { return 0; }\n",
    )
    decl_neg_asm = os.path.join(tmp, "std_layer_custom_decl.asm")
    cmd = [COMPILER, "--target=x64-freestanding", "-L", tmp, "-S", "-c", decl_neg_asm, decl_neg_src]
    rc, out, dur = run_cmd(cmd)
    has_module = "std layer module 'std::custom'" in out
    has_target = "x64-freestanding" in out
    has_loc = ("error:" in out) and (":1:" in out)
    ok = (rc != 0) and has_module and has_target and has_loc
    record(
        "freestanding/std_layer_rejected_by_module_decl",
        "compile_error",
        "non-zero exit + std layer module 'std::custom' + x64-freestanding + file:line",
        f"exit={rc}, module={has_module}, target={has_target}, loc={has_loc}",
        ok,
        dur,
        decl_neg_src,
        " ".join(cmd),
        out,
    )

    # Host target must still import std normally (no false positives).
    host_std_src = write_case(
        "host_std_allowed.mtm",
        "import \"stdio\";\n"
        "function kernel_main(): void { println(\"ok\"); }\n",
    )
    host_std_asm = os.path.join(tmp, "host_std_allowed.asm")
    cmd = [COMPILER, "-L", lib_dir, "-S", "-c", host_std_asm, host_std_src]
    rc, out, dur = run_cmd(cmd)
    ok = rc == 0
    record(
        "freestanding/host_target_std_allowed",
        "compile_error",
        "exit=0 for std import on host target",
        f"exit={rc}",
        ok,
        dur,
        host_std_src,
        " ".join(cmd),
        out,
    )

    # 以下 8 条为 C11 专属驱动选项（--object-format=win64 / --user-program / --format=kex，ADR-0044）
    # 以及依赖 C11 跨模块 freestanding 合并符号检查的用例，L2 自举驱动按设计跳过。
    is_l2 = tr.is_self_hosted_compiler(COMPILER)
    if is_l2:
        print("  [SKIP] freestanding/win64_* & atalanta_* & core_utf8_no_heap (C11 driver-only: stage3 skipped)")
    else:
        # Win64 ABI with Tatum syntax is independent of the host default ABI.
        win_src = write_case("win64_abi.mtm",
            "let value: i64 = 7;\n"
            "export unsafe function add(a: i64, b: i64, c: i64, d: i64, e: i64): i64 { "
            "return value + a + b + c + d + e; }\n")
        win_asm = os.path.join(tmp, "win64_abi.asm")
        cmd = [COMPILER, "--target=x64-freestanding", "--object-format=win64",
               "--entry", "add", "-S", "-c", win_asm, win_src]
        rc, out, dur = run_cmd(cmd)
        asm = open(win_asm, encoding="utf-8").read() if rc == 0 else ""
        required = ["mov qword [rbp -8], rcx", "mov qword [rbp -16], rdx",
                    "mov qword [rbp -24], r8", "mov qword [rbp -32], r9",
                    "[rbp + 48]", "[rel "]
        ok = rc == 0 and all(part in asm for part in required)
        record("freestanding/win64_tatum_abi", "freestanding", str(required),
               f"exit={rc}, missing={[part for part in required if part not in asm]}",
               ok, dur, win_src, " ".join(cmd), out)

        cmd = [COMPILER, "--object-format=win64", "-S", "-c", win_asm, win_src]
        rc, out, dur = run_cmd(cmd)
        record("freestanding/win64_requires_target", "compile_error",
               "error: --object-format=win64 requires", f"exit={rc}",
               rc != 0 and "--object-format=win64 requires" in out,
               dur, win_src, " ".join(cmd), out)

        user_src = write_case("user_program.mtm",
            'export function main(): i32 { sys_putstr("hello from ring 3"); return 0; }\n')
        user_asm = os.path.join(tmp, "user_program.asm")
        cmd = [COMPILER, "--target=x64-freestanding", "--user-program",
               "-S", "-c", user_asm, user_src]
        rc, out, dur = run_cmd(cmd)
        if rc == 0:
            with open(user_asm, encoding="utf-8") as f:
                asm = f.read()
        else:
            asm = ""
        required = ["_start:", "mov rcx, [rsp]", "lea r8, [rdx + rcx*8 + 8]",
                    "sub rsp, 32", "call main", "call sys_exit", "sys_putstr:",
                    "mov rdi, rcx", "syscall", "mov eax, 1", "[rel matum_str",
                    "section .rdata"]
        record("freestanding/atalanta_startup", "freestanding", str(required),
               f"exit={rc}, missing={[part for part in required if part not in asm]}",
               rc == 0 and all(part in asm for part in required),
               dur, user_src, " ".join(cmd), out)

        import struct
        obj_a = os.path.join(tmp, "user_a.obj")
        obj_b = os.path.join(tmp, "user_b.obj")
        cmd = [COMPILER, "--target=x64-freestanding", "--user-program",
               "-c", user_asm, "-o", obj_a, user_src]
        rc, out, dur = run_cmd(cmd)
        cmd_b = [COMPILER, "--target=x64-freestanding", "--user-program",
                 "-c", user_asm, "-o", obj_b, user_src]
        rc_b, out_b, _ = run_cmd(cmd_b)
        a = open(obj_a, "rb").read() if rc == 0 else b""
        b = open(obj_b, "rb").read() if rc_b == 0 else b""
        sections = {}
        reltypes = []
        if len(a) >= 20 and a[:2] == bytes([0x64, 0x86]):
            count = struct.unpack_from("<H", a, 2)[0]
            for i in range(count):
                off = 20 + i * 40
                name = a[off:off + 8].rstrip(bytes([0]))
                sections[name] = struct.unpack_from("<I", a, off + 36)[0]
                reloc_off = struct.unpack_from("<I", a, off + 24)[0]
                reloc_count = struct.unpack_from("<H", a, off + 32)[0]
                for j in range(reloc_count):
                    reltypes.append(struct.unpack_from("<H", a, reloc_off + j * 10 + 8)[0])
        ok = (rc == 0 and rc_b == 0 and a == b and b".text" in sections
              and b".rdata" in sections and sections[b".text"] & 0x20000000
              and not sections[b".text"] & 0x80000000
              and not sections[b".rdata"] & 0xA0000000
              and reltypes and all(t == 4 for t in reltypes))
        record("freestanding/atalanta_coff_pic", "freestanding",
               "deterministic COFF, RX text, R rodata, REL32 relocations",
               f"exit={rc}/{rc_b}, sections={sections}, relocations={reltypes}",
               bool(ok), dur, user_src, " ".join(cmd), out + out_b)

        missing_main = write_case("missing_user_main.mtm",
            "export function helper(): i32 { return 0; }\n")
        cmd = [COMPILER, "--target=x64-freestanding", "--user-program",
               "-S", "-c", user_asm, missing_main]
        rc, out, dur = run_cmd(cmd)
        record("freestanding/atalanta_requires_main", "compile_error",
               "static user program requires main", f"exit={rc}",
               rc != 0 and "static user program requires main" in out,
               dur, missing_main, " ".join(cmd), out)

        asm_src = write_case("user_asm.mtm",
            "unsafe function main(): i32 { asm { nop } return 0; }\n")
        cmd = [COMPILER, "--target=x64-freestanding", "--user-program",
               "-S", "-c", user_asm, asm_src]
        rc, out, dur = run_cmd(cmd)
        record("freestanding/atalanta_reject_asm", "compile_error",
               "inline assembly is not supported in static user programs", f"exit={rc}",
               rc != 0 and "inline assembly is not supported in static user programs" in out,
               dur, asm_src, " ".join(cmd), out)

        # Read KEX independently of the linker and check the Atalanta loader contract.
        import zlib
        kex_src = write_case("atalanta_image.mtm",
            'let initialized: i64 = 7;\n'
            'let counter: i64;\n'
            'export unsafe function main(): i32 { counter = initialized; '
            'sys_putstr("hello from ring 3"); return 0; }\n')
        image_a = os.path.join(tmp, "a.kex")
        image_b = os.path.join(tmp, "b.kex")
        cmd = [COMPILER, "--target=x64-freestanding", "--format=kex", "--static",
               "--pie=no", "--no-relocations", "--entry=_start",
               "-c", user_asm, "-o", image_a, kex_src]
        rc, out, dur = run_cmd(cmd)
        cmd_b = cmd.copy()
        cmd_b[cmd_b.index(image_a)] = image_b
        rc_b, out_b, _ = run_cmd(cmd_b)
        a = open(image_a, "rb").read() if rc == 0 else b""
        b = open(image_b, "rb").read() if rc_b == 0 else b""
        valid = False
        if len(a) >= 72:
            h = struct.unpack_from("<IHHHHIQQIIQIIQII", a)
            segs = [struct.unpack_from("<IIQQQQQ", a, h[7] + i * h[9])
                    for i in range(h[8])]
            valid = (h[:6] == (0x58454B7F, 2, 0, 1, 1, 0x32)
                     and h[9] == 48 and h[11] == 0 and h[12] == 24
                     and h[13] == 0x8000000000 and h[14] == 12
                     and zlib.crc32(a[:68] + bytes(4)) == h[15]
                     and [seg[1] for seg in segs] == [5, 1, 3]
                     and all(seg[0] == 1 and seg[2] % 4096 == 0
                             and seg[3] % 4096 == 0 and seg[4] <= seg[5]
                             and seg[2] + seg[4] <= len(a) for seg in segs)
                     and segs[0][3] <= h[6] < segs[0][3] + segs[0][4]
                     and segs[2][5] > segs[2][4])
        record("freestanding/atalanta_kex_image", "freestanding",
               "deterministic KEX v2, loader base, CRC, RX/R/RW and BSS",
               f"exit={rc}/{rc_b}, valid={valid}, identical={a == b}",
               rc == 0 and rc_b == 0 and valid and a == b,
               dur, kex_src, " ".join(cmd), out + out_b)

        # TC-0152 / TC-0154 / TC-0155: core.memory UTF-8 + CStr primitives stay heap-free.
        utf8_src = write_case("utf8_kernel.mtm",
            "import \"core\";\n"
            "import \"memory\";\n"
            "unsafe function kernel_main(): i64 {\n"
            "    let raw: byte[3];\n"
            "    raw[0] = 0xE4;\n"
            "    raw[1] = 0xBD;\n"
            "    raw[2] = 0xA0;\n"
            "    let s: Str;\n"
            "    s.ptr = address(raw[0]);\n"
            "    s.length = 3;\n"
            "    let pos: usize = 0;\n"
            "    let r: Result(u32, StringError) = utf8_decode_next(s, address(pos));\n"
            "    let cp: i64 = match r { Ok(c) => cast(i64, c), Err(_) => -1 };\n"
            "    let sl: Result(Str, StringError) = str_slice_checked(s, 0, 3);\n"
            "    let sln: i64 = match sl { Ok(sub) => cast(i64, sub.length), Err(_) => -1 };\n"
            "    let cb: byte[4];\n"
            "    cb[0] = 65;\n"
            "    cb[1] = 0;\n"
            "    cb[2] = 0;\n"
            "    cb[3] = 0;\n"
            "    let cs: CStr = cstr_from_ptr(address(cb[0]));\n"
            "    let cl: i64 = cast(i64, cstr_len(cs));\n"
            "    let cr: Result(Str, StringError) = cstr_to_str(cs);\n"
            "    let cn: i64 = match cr { Ok(v) => cast(i64, v.length), Err(_) => -1 };\n"
            "    let sb: Slice;\n"
            "    sb.data = address(cb[0]);\n"
            "    sb.length = 2;\n"
            "    let nb: Result(CStr, StringError) = cstr_from_bytes_with_nul(sb);\n"
            "    let nbl: i64 = match nb { Ok(c) => cast(i64, cstr_len(c)), Err(_) => -1 };\n"
            "    let bs: Slice = cstr_to_bytes(cs);\n"
            "    let bsl: i64 = cast(i64, bs.length);\n"
            "    let us: Str = cstr_to_str_unchecked(cs);\n"
            "    let usl: i64 = cast(i64, us.length);\n"
            "    let lossy: byte[16];\n"
            "    let lr: Result(Str, StringError) = cstr_to_str_lossy(cs, address(lossy[0]), 16);\n"
            "    let ll: i64 = match lr { Ok(v) => cast(i64, v.length), Err(_) => -1 };\n"
            "    let outb: byte[8];\n"
            "    let wr: Result(CStr, StringError) = str_to_cstr_buf(s, address(outb[0]), 8);\n"
            "    let wl: i64 = match wr { Ok(c) => cast(i64, cstr_len(c)), Err(_) => -1 };\n"
            "    let gs: Slice(u8);\n"
            "    gs.data = address(cb[0]);\n"
            "    gs.length = 2;\n"
            "    let og: Option(Slice(u8)) = Option::Some(gs);\n"
            "    let ogl: i64 = match og { Some(v) => cast(i64, v.length), None => -1 };\n"
            "    let rsg: Result(Slice(u8), AllocError) = Result::Ok(gs);\n"
            "    let rsl: i64 = match rsg { Ok(v) => cast(i64, v.length), Err(_) => -1 };\n"
            "    let oi: Option(i32) = Option::None;\n"
            "    let oil: i64 = match oi { Some(v) => cast(i64, v), None => 10 };\n"
            "    return cp + cast(i64, pos) + cast(i64, str_len_chars(s)) + sln\n"
            "         + cl + cn + nbl + bsl + usl + ll + wl + ogl + rsl + oil - 16;\n"
            "}\n")
        utf8_asm = os.path.join(tmp, "utf8_kernel.asm")
        lib_dir = os.path.join(root, "src", "lib")
        cmd = [COMPILER, "-L", lib_dir, "--target=x64-freestanding", "-S", "-c",
               utf8_asm, utf8_src]
        rc, out, dur = run_cmd(cmd)
        utf8_text = ""
        if rc == 0 and os.path.exists(utf8_asm):
            with open(utf8_asm, "r", encoding="utf-8", errors="replace") as f:
                utf8_text = f.read()
        forbidden_heap = ["malloc", "realloc", "free", "HeapAlloc", "GetProcessHeap"]
        leaks = [sym for sym in forbidden_heap if sym in utf8_text]
        cstr_symbols = ["__cstr_from_ptr", "__cstr_len",
                        "__cstr_to_str", "__cstr_to_str_lossy",
                        "__cstr_to_str_unchecked",
                        "__cstr_from_bytes_with_nul",
                        "__str_to_cstr_buf"]
        ok = (rc == 0 and tr.asm_has_public(utf8_text, "kernel_main")
              and "__utf8_decode_next" in utf8_text
              and "__str_slice_checked" in utf8_text
              and all(sym in utf8_text for sym in cstr_symbols)
              and len(utf8_text) > 0 and len(leaks) == 0)
        record(
            "freestanding/core_utf8_no_heap",
            "freestanding",
            "exit=0, PUBLIC kernel_main, core.memory UTF-8 + slice + CStr + core Option/Slice calls, zero heap references",
            f"exit={rc}, leaks={leaks}",
            ok,
            dur,
            utf8_src,
            " ".join(cmd),
            out,
        )

payload = {
    "Passed": passed,
    "Failed": failed,
    "Total": passed + failed,
    "Results": results,
}
print("MATUM_TEST_JSON:" + json.dumps(payload, ensure_ascii=False))
sys.exit(0 if failed == 0 else 1)
