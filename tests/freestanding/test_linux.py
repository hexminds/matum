import os
import struct
import subprocess
import tempfile


ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
COMPILER = os.environ.get("MATUM_COMPILER", os.path.join(ROOT, "build", "matumc"))
TATUM_BIN = "tatum"


def run(args, env=None):
    return subprocess.run(
        args, capture_output=True, text=True, encoding="utf-8",
        errors="replace", env=env,
    )


def check(name, condition, detail=""):
    status = "PASS" if condition else "FAIL"
    print(f"[{status}] {name}" + (f": {detail}" if detail and not condition else ""))
    return condition


def check_sysv_abi(tmp):
    source = os.path.join(tmp, "abi.mtm")
    asm = os.path.join(tmp, "abi.s")
    obj = os.path.join(tmp, "abi.o")
    driver = os.path.join(tmp, "abi_driver.c")
    executable = os.path.join(tmp, "abi_driver")
    with open(source, "w", encoding="utf-8") as f:
        f.write(
            "struct Pair { first: i64; second: i64; }\n"
            "struct Mixed { first: i64; second: f64; }\n"
            "struct FloatInt { first: f64; second: i64; }\n"
            "struct DoublePair { first: f64; second: f64; }\n"
            "struct FloatSingle { value: f32; }\n"
            "struct Large { first: i64; second: i64; third: i64; }\n"
            "enum Tagged { Number(i64), Ratio(f64) }\n"
            "class Counter {\n"
            "    value: i64;\n"
            "    function read(): i64 { return self.value; }\n"
            "}\n"
            "function pair_roundtrip(value: Pair): Pair {\n"
            "    return value;\n"
            "}\n"
            "function mixed_roundtrip(value: Mixed): Mixed {\n"
            "    return value;\n"
            "}\n"
            "function float_int_roundtrip(value: FloatInt): FloatInt {\n"
            "    return value;\n"
            "}\n"
            "function float_roundtrip(value: FloatSingle): FloatSingle {\n"
            "    return value;\n"
            "}\n"
            "function large_roundtrip(value: Large): Large {\n"
            "    return value;\n"
            "}\n"
            "function tagged_roundtrip(value: Tagged): Tagged {\n"
            "    return value;\n"
            "}\n"
            "function pair_with_five("
            "a0: i64, a1: i64, a2: i64, a3: i64, a4: i64, value: Pair): i64 {\n"
            "    return a0 + a4 + value.first + value.second;\n"
            "}\n"
            "function double_pair_with_seven("
            "x0: f64, x1: f64, x2: f64, x3: f64, x4: f64, x5: f64, x6: f64, "
            "value: DoublePair): i64 {\n"
            "    return cast(i64, x0 + x6 + value.first + value.second);\n"
            "}\n"
            "extern function c_scalar_mix("
            "a0: i64, a1: i64, a2: i64, a3: i64, a4: i64, a5: i64, a6: i64, "
            "x0: f64, x1: f64, x2: f64, x3: f64, x4: f64, "
            "x5: f64, x6: f64, x7: f64, x8: f64): i64;\n"
            "extern function c_slice_len("
            "a0: i64, a1: i64, a2: i64, a3: i64, a4: i64, value: String): i64;\n"
            "extern function c_pair_sum(value: Pair): i64;\n"
            "extern function c_make_slice(): String;\n"
            "export unsafe function forward_pair(value: Pair): Pair {\n"
            "    return pair_roundtrip(value);\n"
            "}\n"
            "export unsafe function forward_mixed(value: Mixed): Mixed {\n"
            "    return mixed_roundtrip(value);\n"
            "}\n"
            "export unsafe function forward_float_int(value: FloatInt): FloatInt {\n"
            "    return float_int_roundtrip(value);\n"
            "}\n"
            "export unsafe function forward_float(value: FloatSingle): FloatSingle {\n"
            "    return float_roundtrip(value);\n"
            "}\n"
            "export unsafe function forward_large(value: Large): Large {\n"
            "    return large_roundtrip(value);\n"
            "}\n"
            "export unsafe function forward_tagged(value: Tagged): Tagged {\n"
            "    return tagged_roundtrip(value);\n"
            "}\n"
            "export unsafe function read_counter(value: Counter): i64 {\n"
            "    return value.read();\n"
            "}\n"
            "export unsafe function call_c_pair_sum(value: Pair): i64 {\n"
            "    return c_pair_sum(value);\n"
            "}\n"
            "export unsafe function call_c_make_slice(): String {\n"
            "    return c_make_slice();\n"
            "}\n"
            "export unsafe function forward_pair_with_five("
            "a0: i64, a1: i64, a2: i64, a3: i64, a4: i64, value: Pair): i64 {\n"
            "    return pair_with_five(a0, a1, a2, a3, a4, value);\n"
            "}\n"
            "export unsafe function forward_double_pair_with_seven("
            "x0: f64, x1: f64, x2: f64, x3: f64, x4: f64, x5: f64, x6: f64, "
            "value: DoublePair): i64 {\n"
            "    return double_pair_with_seven(x0, x1, x2, x3, x4, x5, x6, value);\n"
            "}\n"
            "export unsafe function forward_scalar_mix("
            "a0: i64, a1: i64, a2: i64, a3: i64, a4: i64, a5: i64, a6: i64, "
            "x0: f64, x1: f64, x2: f64, x3: f64, x4: f64, "
            "x5: f64, x6: f64, x7: f64, x8: f64): i64 {\n"
            "    return c_scalar_mix("
            "a0, a1, a2, a3, a4, a5, a6, "
            "x0, x1, x2, x3, x4, x5, x6, x7, x8);\n"
            "}\n"
            "export unsafe function forward_slice("
            "a0: i64, a1: i64, a2: i64, a3: i64, a4: i64, value: String): i64 {\n"
            "    return c_slice_len(a0, a1, a2, a3, a4, value);\n"
            "}\n"
        )
    with open(driver, "w", encoding="utf-8") as f:
        f.write(
            "#include <stdint.h>\n"
            "struct Pair { int64_t first, second; };\n"
            "struct Mixed { int64_t first; double second; };\n"
            "struct FloatInt { double first; int64_t second; };\n"
            "struct DoublePair { double first, second; };\n"
            "struct FloatSingle { float value; };\n"
            "struct Large { int64_t first, second, third; };\n"
            "struct Tagged { int32_t tag; union { int64_t number; double ratio; } payload; };\n"
            "struct Counter { int64_t value; };\n"
            "struct Slice { const char *ptr; uint64_t len; };\n"
            "struct Pair forward_pair(struct Pair);\n"
            "struct Mixed forward_mixed(struct Mixed);\n"
            "struct FloatInt forward_float_int(struct FloatInt);\n"
            "struct FloatSingle forward_float(struct FloatSingle);\n"
            "struct Large forward_large(struct Large);\n"
            "struct Tagged forward_tagged(struct Tagged);\n"
            "int64_t read_counter(struct Counter);\n"
            "int64_t call_c_pair_sum(struct Pair);\n"
            "struct Slice call_c_make_slice(void);\n"
            "int64_t forward_pair_with_five("
            "int64_t, int64_t, int64_t, int64_t, int64_t, struct Pair);\n"
            "int64_t forward_double_pair_with_seven("
            "double, double, double, double, double, double, double, struct DoublePair);\n"
            "int64_t forward_scalar_mix("
            "int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, "
            "double, double, double, double, double, double, double, double, double);\n"
            "int64_t forward_slice("
            "int64_t, int64_t, int64_t, int64_t, int64_t, struct Slice);\n"
            "int64_t c_scalar_mix("
            "int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4, "
            "int64_t a5, int64_t a6, double x0, double x1, double x2, "
            "double x3, double x4, double x5, double x6, double x7, double x8) {\n"
            "    return a0 + a6 + (int64_t)(x0 + x4 + x7 + x8);\n"
            "}\n"
            "int64_t c_slice_len("
            "int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4, "
            "struct Slice value) {\n"
            "    return a0 + a4 + (int64_t)value.len + (unsigned char)value.ptr[0];\n"
            "}\n"
            "int64_t c_pair_sum(struct Pair value) {\n"
            "    return value.first + value.second;\n"
            "}\n"
            "struct Slice c_make_slice(void) {\n"
            "    struct Slice value = {\"abc\", 3};\n"
            "    return value;\n"
            "}\n"
            "int main(void) {\n"
            "    struct Pair p = {11, 29}, pr = forward_pair(p);\n"
            "    struct Mixed m = {13, 17.5}, mr = forward_mixed(m);\n"
            "    struct FloatInt fi = {19.5, 23}, fir = forward_float_int(fi);\n"
            "    struct DoublePair dp = {8, 9};\n"
            "    struct FloatSingle f = {3.25f}, fr = forward_float(f);\n"
            "    struct Large l = {31, 37, 41}, lr = forward_large(l);\n"
            "    struct Tagged t = {0, {.number = 47}}, tr = forward_tagged(t);\n"
            "    struct Counter counter = {53};\n"
            "    struct Slice s = {\"xyz\", 3};\n"
            "    struct Slice cs = call_c_make_slice();\n"
            "    return pr.first != 11 || pr.second != 29 ||\n"
            "        mr.first != 13 || mr.second != 17.5 ||\n"
            "        fir.first != 19.5 || fir.second != 23 ||\n"
            "        fr.value != 3.25f || lr.first != 31 || lr.second != 37 ||\n"
            "        lr.third != 41 ||\n"
            "        tr.tag != 0 || tr.payload.number != 47 ||\n"
            "        read_counter(counter) != 53 ||\n"
            "        call_c_pair_sum(p) != 40 ||\n"
            "        cs.len != 3 || cs.ptr[0] != 'a' ||\n"
            "        forward_pair_with_five(1,2,3,4,5,p) != 46 ||\n"
            "        forward_double_pair_with_seven(1,2,3,4,5,6,7,dp) != 25 ||\n"
            "        forward_scalar_mix(1,2,3,4,5,6,7,1,2,3,4,5,6,7,8,9) != 31 ||\n"
            "        forward_slice(1,2,3,4,5,s) != 129;\n"
            "}\n"
        )

    compiled = run([
        COMPILER, "--target=x64-freestanding", "-c", asm, "-o", obj, source,
    ])
    if compiled.returncode != 0:
        return check(
            "linux_sysv_abi_interop", False,
            f"compiler exit={compiled.returncode}, output={compiled.stderr.strip()}",
        )
    linked = run([
        os.environ.get("CC", "cc"), "-no-pie", driver, obj, "-o", executable,
    ])
    if linked.returncode != 0:
        return check(
            "linux_sysv_abi_interop", False,
            f"linker exit={linked.returncode}, output={linked.stderr.strip()}",
        )
    executed = run([executable])
    return check(
        "linux_sysv_abi_interop",
        executed.returncode == 0,
        f"exit={executed.returncode}, output={executed.stderr.strip()}",
    )


def main():
    failures = 0
    with tempfile.TemporaryDirectory(prefix="matum-freestanding-linux-") as tmp:
        source = os.path.join(tmp, "kernel.mtm")
        asm = os.path.join(tmp, "kernel.s")
        asm_repeat = os.path.join(tmp, "kernel-repeat.s")
        obj = os.path.join(tmp, "kernel.o")
        with open(source, "w", encoding="utf-8") as f:
            f.write(
                "unsafe function kernel_main(): i64 {\n"
                "    let vga: pointer(u16) = cast(pointer(u16), 0xB8000);\n"
                "    dereference(vga) = cast(u16, 0x0F41);\n"
                "    return 42;\n"
                "}\n"
            )

        result = run([
            COMPILER, "--target=x64-freestanding", "-S", "-c", asm, source,
        ])
        asm_text = ""
        if os.path.isfile(asm):
            with open(asm, "r", encoding="utf-8") as f:
                asm_text = f.read()
        no_glue = not any(
            item in asm_text
            for item in ("syscall", "matum_start", "ExitProcess", "GetStdHandle")
        )
        failures += not check(
            "linux_no_host_glue",
            result.returncode == 0
            and "#macro matum_public" in asm_text
            and "matum_public(kernel_main)" in asm_text
            and " ptr " not in asm_text
            and "default rel" not in asm_text
            and no_glue,
            f"exit={result.returncode}, output={result.stderr.strip()}",
        )

        repeated = run([
            COMPILER, "--target=x64-freestanding", "-S", "-c",
            asm_repeat, source,
        ])
        repeat_text = ""
        if os.path.isfile(asm_repeat):
            with open(asm_repeat, "r", encoding="utf-8") as f:
                repeat_text = f.read()
        failures += not check(
            "linux_deterministic_assembly",
            repeated.returncode == 0 and asm_text == repeat_text,
            f"exit={repeated.returncode}, output={repeated.stderr.strip()}",
        )

        assembled = run([
            COMPILER, "--target=x64-freestanding", "-c", asm, "-o", obj, source,
        ])
        elf_ok = False
        if os.path.isfile(obj):
            with open(obj, "rb") as f:
                header = f.read(64)
            elf_ok = (
                len(header) == 64
                and header[:4] == b"\x7fELF"
                and header[4:6] == b"\x02\x01"
                and struct.unpack_from("<HH", header, 16) == (1, 62)
            )
        failures += not check(
            "linux_elf64_object",
            assembled.returncode == 0 and elf_ok,
            f"exit={assembled.returncode}, output={assembled.stderr.strip()}",
        )

        missing_path = os.path.join(tmp, "empty-path")
        os.mkdir(missing_path)
        env = os.environ.copy()
        env["PATH"] = missing_path
        missing = run([
            COMPILER, "--target=x64-freestanding", "-c", asm, "-o",
            os.path.join(tmp, "missing.o"), source,
        ], env=env)
        failures += not check(
            "linux_missing_tatum",
            missing.returncode != 0 and "tatum" in missing.stderr.lower(),
            f"exit={missing.returncode}, output={missing.stderr.strip()}",
        )

        ordinary_asm = os.path.join(tmp, "ordinary.s")
        generated = run([
            COMPILER, "-S", "-c", ordinary_asm,
            os.path.join(ROOT, "examples", "hello.mtm"),
        ])
        ordinary_text = ""
        if os.path.isfile(ordinary_asm):
            with open(ordinary_asm, "r", encoding="utf-8") as f:
                ordinary_text = f.read()
        failures += not check(
            "linux_native_tatum_assembly",
            generated.returncode == 0
            and "#macro matum_public" in ordinary_text
            and " ptr " not in ordinary_text
            and "default rel" not in ordinary_text,
            f"exit={generated.returncode}, output={generated.stderr.strip()}",
        )

        ordinary_exe = os.path.join(tmp, "ordinary")
        ordinary_compile_asm = os.path.join(tmp, "ordinary-compile.s")
        compiled = run([
            COMPILER, "-c", ordinary_compile_asm,
            os.path.join(ROOT, "examples", "hello.mtm"), "-o", ordinary_exe,
        ])
        executed = run([ordinary_exe]) if compiled.returncode == 0 else None
        failures += not check(
            "linux_ordinary_target_behavior",
            executed is not None
            and executed.returncode == 0
            and executed.stdout == "30\n45\n120\n100\n65\n",
            f"compile={compiled.stderr.strip()}, "
            f"run={executed.stderr.strip() if executed else 'not run'}",
        )
        failures += not check_sysv_abi(tmp)

    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
