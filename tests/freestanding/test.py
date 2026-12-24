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
    ok = (rc == 0) and ("PUBLIC kernel_main" in asm_txt) and ("kernel_main" in asm_txt) and (len(leaks) == 0)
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
    magic_ok = False
    if os.path.exists(k_obj) and os.path.getsize(k_obj) >= 20:
        with open(k_obj, "rb") as f:
            hdr = f.read(2)
            magic_ok = (hdr == b"\x64\x86")
    record(
        "freestanding/tatum_coff64_obj",
        "freestanding",
        "exit=0, COFF64 magic 0x8664",
        f"exit={rc}, magic_ok={magic_ok}",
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
    ok = (rc == 0) and ("PUBLIC os_entry" in c_txt) and ("matum_start" not in c_txt)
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
            "    asm { mov dx, 20h; mov al, 20h; out dx, al }\n"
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

    # 7. Heap-hook contract (ADR-0027 / TC-0098): user-provided malloc/realloc/
    # free must emit unmangled PUBLIC symbols (not matum_fn_*), new/delete wire
    # to call malloc/free, and no Win32 heap glue leaks into freestanding output.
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
            "function kernel_main(): int {\n"
            "    let b: pointer(Box) = new Box(7);\n"
            "    let q: pointer(byte) = realloc(cast(pointer(byte), b), 16);\n"
            "    delete b;\n"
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
          and ("PUBLIC malloc" in hh_txt)
          and ("PUBLIC realloc" in hh_txt)
          and ("PUBLIC free" in hh_txt)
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

    # 8-9. Heap-hook contract: using new/delete without the matching allocator
    # in freestanding must fail with a readable compile_error (not an undefined
    # symbol at link time).
    diag = "freestanding target requires custom allocator (malloc/free) or avoid heap allocation"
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
    has_core_bytes = "EXTERN memcpy:PROC" in cm_txt
    ok = ((rc == 0)
          and ("PUBLIC kernel_main" in cm_txt)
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
    ok = (rc == 0) and ("PUBLIC kernel_main" in pos_txt)
    record(
        "freestanding/core_alloc_layers_allowed",
        "freestanding",
        "exit=0, core.memory + alloc.heap allowed, PUBLIC kernel_main",
        f"exit={rc}, has_main={'PUBLIC kernel_main' in pos_txt}",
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
        has_module = f"std layer module 'std.{mod}'" in out
        has_target = "x64-freestanding" in out
        has_loc = ("error:" in out) and (":1:" in out)
        ok = (rc != 0) and has_module and has_target and has_loc
        record(
            f"freestanding/std_layer_rejected_{mod}",
            "compile_error",
            f"non-zero exit + std layer module 'std.{mod}' + x64-freestanding + file:line",
            f"exit={rc}, module={has_module}, target={has_target}, loc={has_loc}",
            ok,
            dur,
            neg_src,
            " ".join(cmd),
            out,
        )

    # Layer gate must follow the `module` declaration rather than the file name.
    custom_std_src = write_case(
        "custom_std_decl.mtm",
        "module std.custom;\n"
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
    has_module = "std layer module 'std.custom'" in out
    has_target = "x64-freestanding" in out
    has_loc = ("error:" in out) and (":1:" in out)
    ok = (rc != 0) and has_module and has_target and has_loc
    record(
        "freestanding/std_layer_rejected_by_module_decl",
        "compile_error",
        "non-zero exit + std layer module 'std.custom' + x64-freestanding + file:line",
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

payload = {
    "Passed": passed,
    "Failed": failed,
    "Total": passed + failed,
    "Results": results,
}
print("MATUM_TEST_JSON:" + json.dumps(payload, ensure_ascii=False))
sys.exit(0 if failed == 0 else 1)
