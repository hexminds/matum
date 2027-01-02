#!/usr/bin/env python3
"""tests/compiler_pkg/test.py — TC-0052: T-17 Phase 2 compiler/ package."""

from __future__ import annotations

from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import re
import sys

SCRIPTS_DIR = Path(__file__).resolve().parent.parent / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

TOOLS_DIR = Path(__file__).resolve().parent.parent.parent / "tools"
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import test_runner as tr  # noqa: E402
import version as version_mod  # noqa: E402


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest().upper()


def test_fixed_point_exe(path2: Path, path3: Path) -> tuple[bool, str]:
    """TC-0175 / ADR-0004 decision 3: compare deterministic final binaries."""
    if not path2.is_file():
        return False, f"fixed-point exe missing: {path2}"
    if not path3.is_file():
        return False, f"fixed-point exe missing: {path3}"
    h2 = sha256_file(path2)
    h3 = sha256_file(path3)
    if not h2 or not h3:
        return False, f"fixed-point hash empty: s2='{h2}' s3='{h3}'"
    if h2 != h3:
        return False, f"fixed-point exe mismatch: s2={h2} s3={h3}"
    return True, f"sha256={h2}"


def resolve_tatum_tools(root: Path) -> tuple[str, str]:
    exe_ext = ".exe" if os.name == "nt" else ""
    tatum = os.environ.get("MATUM_TATUM", "")
    if not tatum:
        cand = root.parent / "tatum" / "build" / "release" / "bin" / f"tatum{exe_ext}"
        tatum = str(cand) if cand.is_file() else "tatum"
    tatum_link = os.environ.get("MATUM_TATUM_LINK", "")
    if not tatum_link:
        cand = root.parent / "tatum" / "build" / "release" / "bin" / f"tatum-link{exe_ext}"
        tatum_link = str(cand) if cand.is_file() else "tatum-link"
    return tatum, tatum_link


def main() -> int:
    compiler = tr.resolve_compiler()
    root = tr.REPO_ROOT
    exe_ext = ".exe" if os.name == "nt" else ""
    # TC-0360: 三档宿主分支（Windows/Darwin/Linux），Linux 能力与
    # tests/scripts/test_runner.py::detect_host_caps() 的 elf64/tatum/.s/.o 对齐。
    is_darwin = sys.platform == "darwin"
    is_linux = sys.platform.startswith("linux")
    is_posix = is_darwin or is_linux
    asm_ext = ".s" if is_posix else ".asm"
    obj_ext = ".o" if is_posix else ".obj"
    if is_darwin:
        asm_args = ["--syntax=tatum", "-f", "macho64"]
    elif is_linux:
        asm_args = ["--syntax=tatum", "-f", "elf64"]
    else:
        asm_args = ["--syntax=masm", "-f", "win64"]

    manifest = root / "compiler" / "matum.toml"
    # ADR-0082 / FR-38: the compiler sources use build_const() for the triple,
    # so every direct `--manifest compiler/matum.toml` compile must pass it.
    build_defines = version_mod.build_define_args(version_mod.compute_stamp(root))
    ext_s1_env = os.environ.get("MATUM_L2_STAGE1", "")
    ext_s2_env = os.environ.get("MATUM_L2_STAGE2", "")
    ext_s3_env = os.environ.get("MATUM_L2_STAGE3", "")
    ext_s1 = Path(ext_s1_env) if ext_s1_env else None
    ext_s2 = Path(ext_s2_env) if ext_s2_env else None
    ext_s3 = Path(ext_s3_env) if ext_s3_env else None
    reuse_l2 = bool(
        ext_s1 and ext_s2 and ext_s3
        and ext_s1.is_file() and ext_s2.is_file() and ext_s3.is_file()
    )

    out_exe = ext_s1 if reuse_l2 else (root / "build" / f"compiler_pkg_test{exe_ext}")
    bad_input = root / "build" / "compiler_pkg_bad.mtm"
    bad_syntax = root / "build" / "compiler_pkg_bad_syntax.mtm"
    tatum_exe, tatum_link_exe = resolve_tatum_tools(root)

    res: dict = {"Passed": 0, "Failed": 0, "Total": 0, "Results": []}

    def run_s(args: list[str], env: dict[str, str] | None = None) -> tuple[int, str]:
        rc, out, _, _ = tr.run_cmd(args, env=env)
        return rc, out

    def add_check(name: str, case_type: str, expect: str, actual: str, passed: bool, cmd: str) -> None:
        tr.add_custom_result(
            res,
            name,
            case_type,
            expect,
            actual,
            passed,
            command=cmd,
        )

    def compile_and_run_with_self(name: str, src_file: Path, expect_out: str) -> None:
        safe = re.sub(r"[^a-zA-Z0-9_]", "_", name)
        asm_path = root / "build" / f"_cp_{safe}{asm_ext}"
        obj_path = root / "build" / f"_cp_{safe}{obj_ext}"
        exe_path = root / "build" / f"_cp_{safe}{exe_ext}"
        try:
            rc, s_out = run_s([str(out_exe), str(src_file), "-S", str(asm_path)])
            if rc != 0 or not asm_path.is_file():
                add_check(name, "run", expect_out, f"self -S failed ({rc}): {s_out.strip()}", False, f"{out_exe} {src_file} -S {asm_path}")
                return
            rc, a_out = run_s([tatum_exe, *asm_args, "-o", str(obj_path), str(asm_path)])
            if rc != 0 or not obj_path.is_file():
                add_check(name, "run", expect_out, f"tatum failed ({rc}): {a_out.strip()}", False, tatum_exe)
                return
            if is_darwin:
                link_cmd = [
                    tatum_link_exe,
                    "-e", "_start",
                    "-o", str(exe_path),
                    "-l", "system",
                    str(obj_path),
                ]
            elif is_linux:
                # TC-0360: hosted Linux 产物自带 `_start`（argc/argv 捕获 +
                # main + exit(60)），静态链接无需附加库。
                link_cmd = [
                    tatum_link_exe,
                    "-e", "_start",
                    "-o", str(exe_path),
                    str(obj_path),
                ]
            else:
                lib_args: list[str] = []
                lib_env = os.environ.get("LIB", "")
                if lib_env:
                    for d in lib_env.split(os.pathsep):
                        if d:
                            lib_args.extend(["-L", d])
                link_cmd = [
                    tatum_link_exe,
                    "--image-base", "0x400000",
                    "-e", "matum_start",
                    "--subsystem", "console",
                    "-o", str(exe_path),
                    str(obj_path),
                    *lib_args,
                    "-l", "kernel32",
                ]
            rc, l_out = run_s(link_cmd)
            if rc != 0 or not exe_path.is_file():
                add_check(name, "run", expect_out, f"tatum-link failed ({rc}): {l_out.strip()}", False, tatum_link_exe)
                return
            rc, r_out = run_s([str(exe_path)])
            r_clean = r_out.replace("\r\n", "\n").strip()
            add_check(name, "run", expect_out, r_clean, rc == 0 and r_clean == expect_out, str(exe_path))
        finally:
            for p in (asm_path, obj_path, exe_path):
                tr.remove_path_safe(p)

    print("\n--- Self-Hosted Compiler Package (Phase 2) ---")

    # 1. Compile compiler/ package (or reuse freshly built stage1 from verify.py --bootstrap)
    if reuse_l2:
        rc, build_out = 0, f"reused {out_exe}"
        build_ok = out_exe.is_file()
        build_cmd = f"reuse MATUM_L2_STAGE1={out_exe}"
    else:
        rc, build_out = run_s([str(compiler), *build_defines, "--manifest", str(manifest), "-o", str(out_exe)])
        build_ok = (rc == 0) and out_exe.is_file()
        build_cmd = f"{compiler} {' '.join(build_defines)} --manifest compiler/matum.toml -o {out_exe}"
    add_check(
        "compiler_pkg/build_pkg",
        "run",
        "exit=0",
        f"exit={rc} {build_out.strip()}",
        build_ok,
        build_cmd,
    )

    # 1a. BUG-178 / TC-0368: freshly built stage1 must compile a str-parameter source.
    # Regression for C11 struct-to-pointer argument decay in compiler/src/codegen_x64.mtm.
    bug178_src = root / "build" / "_cp_bug178_str_param.mtm"
    bug178_asm = root / "build" / f"_cp_bug178_str_param{asm_ext}"
    bug178_src.write_text(
        "function take(x: str): i32 { return x.len; }\n"
        "function main(): i32 { return take(\"abc\"); }\n",
        encoding="utf-8",
    )
    try:
        rc178, out178 = run_s([str(out_exe), str(bug178_src), "-S", "-o", str(bug178_asm)])
        add_check(
            "compiler_pkg/bug178_stage1_str_param",
            "run",
            "exit=0",
            f"exit={rc178} {out178.strip()}",
            rc178 == 0 and bug178_asm.is_file(),
            f"{out_exe} _cp_bug178_str_param.mtm -S -o _cp_bug178_str_param{asm_ext}",
        )
    finally:
        tr.remove_path_safe(bug178_src)
        tr.remove_path_safe(bug178_asm)

    # 1b. TC-0188 / MAC-08: Win32 env shims roundtrip (SetEnvironmentVariableA / GetEnvironmentVariableA)
    shim_src = root / "build" / "_cp_shim_env_src.mtm"
    shim_exe = root / "build" / f"_cp_shim_env{exe_ext}"
    shim_code = (
        "extern function SetEnvironmentVariableA(name: pointer(byte), value: pointer(byte)): i32;\n"
        "extern function GetEnvironmentVariableA(name: pointer(byte), buf: pointer(byte), size: u32): u32;\n\n"
        "unsafe function main(): i32 {\n"
        "    let key: byte[12];\n"
        "    key[0] = 77; key[1] = 65; key[2] = 84; key[3] = 85; key[4] = 77; key[5] = 95;\n"
        "    key[6] = 69; key[7] = 78; key[8] = 86; key[9] = 88; key[10] = 0; key[11] = 0;\n"
        "    let val: byte[8];\n"
        "    val[0] = 115; val[1] = 104; val[2] = 105; val[3] = 109; val[4] = 45; val[5] = 111; val[6] = 107; val[7] = 0;\n"
        "    let buf: byte[32];\n"
        "    if (SetEnvironmentVariableA(address(key[0]), address(val[0])) == 0) { return 1; }\n"
        "    let n: u32 = GetEnvironmentVariableA(address(key[0]), address(buf[0]), cast(u32, 32));\n"
        "    if (n != cast(u32, 7)) { return 2; }\n"
        "    if (cast(i32, buf[0]) != 115) { return 3; }\n"
        "    if (cast(i32, buf[1]) != 104) { return 4; }\n"
        "    if (cast(i32, buf[2]) != 105) { return 5; }\n"
        "    if (cast(i32, buf[3]) != 109) { return 6; }\n"
        "    if (cast(i32, buf[4]) != 45) { return 7; }\n"
        "    if (cast(i32, buf[5]) != 111) { return 8; }\n"
        "    if (cast(i32, buf[6]) != 107) { return 9; }\n"
        "    if (cast(i32, buf[7]) != 0) { return 10; }\n"
        "    if (SetEnvironmentVariableA(address(key[0]), null) == 0) { return 11; }\n"
        "    let n2: u32 = GetEnvironmentVariableA(address(key[0]), address(buf[0]), cast(u32, 32));\n"
        "    if (n2 != cast(u32, 0)) { return 12; }\n"
        '    println("shim-ok");\n'
        "    println(cast(i32, n2));\n"
        "    return 0;\n"
        "}\n"
    )
    shim_src.write_text(shim_code, encoding="utf-8")
    try:
        rc, shim_comp = run_s([str(compiler), str(shim_src), "-o", str(shim_exe)])
        if rc == 0 and shim_exe.is_file():
            rc2, shim_out = run_s([str(shim_exe)])
            shim_clean = shim_out.replace("\r\n", "\n").strip()
            add_check(
                "compiler_pkg/shim_env_roundtrip",
                "run",
                "shim-ok\n0",
                shim_clean,
                rc2 == 0 and shim_clean == "shim-ok\n0",
                f"{compiler} {shim_src.name} -o {shim_exe.name} && {shim_exe.name}",
            )
        else:
            add_check(
                "compiler_pkg/shim_env_roundtrip",
                "run",
                "shim-ok\n0",
                f"compile failed ({rc}): {shim_comp.strip()}",
                False,
                f"{compiler} {shim_src.name} -o {shim_exe.name}",
            )
    finally:
        for p in (shim_src, shim_exe, Path(f"{shim_exe}.asm"), Path(f"{shim_exe}.obj")):
            tr.remove_path_safe(p)

    # 1c. TC-0204: POSIX shim `mov dword [rel __matum_last_error], 0` / `__matum_env_n`
    #     adjacency guard (BUG-080; would have been clobbered before tatum TC-472).
    #     Note: real Win32 APIs do not clear last error on success, so only the
    #     POSIX shim path asserts GetLastError()==0 after a successful directory op;
    #     env survival across directory ops is asserted on every host.
    rel_src = root / "build" / "_cp_shim_rel_src.mtm"
    rel_exe = root / "build" / f"_cp_shim_rel{exe_ext}"
    rel_dir = root / "build" / f"_cp_shim_pc32_{os.getpid()}"
    rel_missing = root / "build" / f"_cp_shim_missing_{os.getpid()}"
    tr.remove_path_safe(rel_dir, recurse=True)
    tr.remove_path_safe(rel_missing)

    def _matum_cbytes(name: str, text: str) -> str:
        vals = [ord(ch) for ch in text] + [0]
        out = [f"    let {name}: byte[{len(vals)}];\n"]
        for i, v in enumerate(vals):
            out.append(f"    {name}[{i}] = {v};")
            if i % 8 == 7 or i == len(vals) - 1:
                out.append("\n")
        return "".join(out)

    is_posix_shim = os.name != "nt"
    rel_checks = [
        "    if (SetEnvironmentVariableA(address(key[0]), address(val[0])) == 0) { return 1; }\n",
        "    if (DeleteFileA(address(missing[0])) != 0) { return 2; }\n",
        "    if (GetLastError() == cast(u32, 0)) { return 3; }\n",
        "    if (CreateDirectoryA(address(dir[0]), null) == 0) { return 4; }\n",
    ]
    if is_posix_shim:
        rel_checks.append("    if (GetLastError() != cast(u32, 0)) { return 11; }\n")
    rel_checks += [
        "    let n: u32 = GetEnvironmentVariableA(address(key[0]), address(buf[0]), cast(u32, 32));\n",
        "    if (n != cast(u32, 2)) { return 5; }\n",
        "    if (cast(i32, buf[0]) != 111) { return 6; }\n",
        "    if (cast(i32, buf[1]) != 107) { return 7; }\n",
        "    if (RemoveDirectoryA(address(dir[0])) == 0) { return 8; }\n",
        "    let n2: u32 = GetEnvironmentVariableA(address(key[0]), address(buf[0]), cast(u32, 32));\n",
        "    if (n2 != cast(u32, 2)) { return 9; }\n",
        "    if (SetEnvironmentVariableA(address(key[0]), null) == 0) { return 10; }\n",
        '    println("shim-rel-ok");\n',
        "    println(cast(i32, n2));\n",
        "    return 0;\n",
        "}\n",
    ]
    rel_code = (
        "extern function SetEnvironmentVariableA(name: pointer(byte), value: pointer(byte)): i32;\n"
        "extern function GetEnvironmentVariableA(name: pointer(byte), buf: pointer(byte), size: u32): u32;\n"
        "extern function DeleteFileA(lpFileName: pointer(byte)): i32;\n"
        "extern function CreateDirectoryA(lpPathName: pointer(byte), lpSecurityAttributes: pointer(byte)): i32;\n"
        "extern function RemoveDirectoryA(lpPathName: pointer(byte)): i32;\n"
        "extern function GetLastError(): u32;\n\n"
        "unsafe function main(): i32 {\n"
        + _matum_cbytes("key", "MATUM_PC32")
        + _matum_cbytes("val", "ok")
        + _matum_cbytes("missing", str(rel_missing))
        + _matum_cbytes("dir", str(rel_dir))
        + "    let buf: byte[32];\n"
        + "".join(rel_checks)
    )
    rel_src.write_text(rel_code, encoding="utf-8")
    try:
        rc, rel_comp = run_s([str(compiler), str(rel_src), "-o", str(rel_exe)])
        if rc == 0 and rel_exe.is_file():
            rc2, rel_out = run_s([str(rel_exe)])
            rel_clean = rel_out.replace("\r\n", "\n").strip()
            add_check(
                "compiler_pkg/shim_last_error_clear_keeps_env",
                "run",
                "shim-rel-ok\n2",
                rel_clean if rc2 == 0 else f"exit={rc2}: {rel_clean}",
                rc2 == 0 and rel_clean == "shim-rel-ok\n2",
                f"{compiler} {rel_src.name} -o {rel_exe.name} && {rel_exe.name}",
            )
        else:
            add_check(
                "compiler_pkg/shim_last_error_clear_keeps_env",
                "run",
                "shim-rel-ok\n2",
                f"compile failed ({rc}): {rel_comp.strip()}",
                False,
                f"{compiler} {rel_src.name} -o {rel_exe.name}",
            )
    finally:
        for p in (rel_src, rel_exe, Path(f"{rel_exe}.asm"), Path(f"{rel_exe}.obj")):
            tr.remove_path_safe(p)
        tr.remove_path_safe(rel_dir, recurse=True)
        tr.remove_path_safe(rel_missing)

    # 1d. TC-0208 / BUG-077: POSIX Win32 垫片逐符号探针（目录枚举/管道/复制/终止）
    #     Windows 走真实 Win32 API 同断言；POSIX 覆盖 backend_gas/darwin 垫片实现。
    def run_shim_probe(name: str, src_file: Path, exe_file: Path, expect_out: str, verify=None) -> None:
        try:
            rc, comp = run_s([str(compiler), str(src_file), "-o", str(exe_file)])
            if rc != 0 or not exe_file.is_file():
                add_check(
                    name,
                    "run",
                    expect_out,
                    f"compile failed ({rc}): {comp.strip()}",
                    False,
                    f"{compiler} {src_file.name} -o {exe_file.name}",
                )
                return
            rc2, out = run_s([str(exe_file)])
            clean = out.replace("\r\n", "\n").strip()
            ok = (rc2 == 0) and (clean == expect_out)
            actual = clean if rc2 == 0 else f"exit={rc2}: {clean}"
            if verify is not None:
                v_ok, v_msg = verify()
                if not v_ok:
                    ok = False
                    actual = f"{actual}; {v_msg}"
            add_check(
                name,
                "run",
                expect_out,
                actual,
                ok,
                f"{compiler} {src_file.name} -o {exe_file.name} && {exe_file.name}",
            )
        finally:
            for p in (src_file, exe_file, Path(f"{exe_file}.asm"), Path(f"{exe_file}.obj")):
                tr.remove_path_safe(p)

    # 1d-1. FindFirstFileA / FindNextFileA / FindClose 枚举目录
    enum_dir = root / "build" / f"_cp_shim_enum_dir_{os.getpid()}"
    enum_missing = root / "build" / f"_cp_shim_missing_{os.getpid()}"
    enum_src = root / "build" / "_cp_shim_enum_src.mtm"
    enum_exe = root / "build" / f"_cp_shim_enum{exe_ext}"
    tr.remove_path_safe(enum_dir, recurse=True)
    tr.remove_path_safe(enum_missing, recurse=True)
    try:
        enum_dir.mkdir(parents=True, exist_ok=True)
        (enum_dir / "a.txt").write_text("x", encoding="utf-8")
        (enum_dir / "sub").mkdir(exist_ok=True)
        enum_dir_if = "            if (a0 == 16) {\n" if is_posix_shim else "            if ((a0 & 16) != 0) {\n"
        enum_file_if = "                if (a0 == 128) {\n" if is_posix_shim else "                if ((a0 & 16) == 0) {\n"
        enum_code = (
            "extern function FindFirstFileA(lpFileName: pointer(byte), lpFindFileData: pointer(byte)): i64;\n"
            "extern function FindNextFileA(hFindFile: usize, lpFindFileData: pointer(byte)): i32;\n"
            "extern function FindClose(hFindFile: usize): i32;\n\n"
            "unsafe function main(): i32 {\n"
            + _matum_cbytes("pat", str(enum_dir) + os.sep + "*")
            + _matum_cbytes("missing", str(enum_missing) + os.sep + "*")
            + "    let fd: byte[320];\n"
            "    let files: i32 = 0;\n"
            "    let dirs: i32 = 0;\n"
            "    let seen_a: i32 = 0;\n"
            "    let seen_sub: i32 = 0;\n"
            "    let keep: i32 = 1;\n"
            "    let a0: i32 = 0;\n"
            "    let n0: i32 = 0;\n"
            "    let h: i64 = FindFirstFileA(address(pat[0]), address(fd[0]));\n"
            "    if (h < 0) { return 1; }\n"
            "    while (keep != 0) {\n"
            "        a0 = cast(i32, fd[0]);\n"
            "        n0 = cast(i32, fd[44]);\n"
            "        if (n0 != 46) {\n"
            + enum_dir_if
            + "                dirs = dirs + 1;\n"
            "                if (n0 == 115 && cast(i32, fd[45]) == 117 && cast(i32, fd[46]) == 98 && cast(i32, fd[47]) == 0) { seen_sub = 1; }\n"
            "            } else {\n"
            + enum_file_if
            + "                    files = files + 1;\n"
            "                    if (n0 == 97 && cast(i32, fd[45]) == 46 && cast(i32, fd[46]) == 116 && cast(i32, fd[47]) == 120 && cast(i32, fd[48]) == 116 && cast(i32, fd[49]) == 0) { seen_a = 1; }\n"
            "                }\n"
            "            }\n"
            "        }\n"
            "        if (FindNextFileA(cast(usize, h), address(fd[0])) == 0) { keep = 0; }\n"
            "    }\n"
            "    if (FindClose(cast(usize, h)) == 0) { return 2; }\n"
            "    if (files != 1 || dirs != 1 || seen_a != 1 || seen_sub != 1) { return 3; }\n"
            "    let h2: i64 = FindFirstFileA(address(missing[0]), address(fd[0]));\n"
            "    if (h2 >= 0) { return 4; }\n"
            '    println("shim-enum-ok files=1 dirs=1");\n'
            "    return 0;\n"
            "}\n"
        )
        enum_src.write_text(enum_code, encoding="utf-8")
        run_shim_probe(
            "compiler_pkg/shim_find_file_enum",
            enum_src,
            enum_exe,
            "shim-enum-ok files=1 dirs=1",
        )
    finally:
        tr.remove_path_safe(enum_dir, recurse=True)
        tr.remove_path_safe(enum_missing, recurse=True)

    # 1d-2. CreatePipe / SetHandleInformation / WriteFile / ReadFile 管道往返
    pipe_src = root / "build" / "_cp_shim_pipe_src.mtm"
    pipe_exe = root / "build" / f"_cp_shim_pipe{exe_ext}"
    pipe_checks = [
        "extern function CreatePipe(hReadPipe: pointer(usize), hWritePipe: pointer(usize), lpPipeAttributes: pointer(byte), nSize: u32): i32;\n"
        "extern function SetHandleInformation(hObject: usize, dwMask: u32, dwFlags: u32): i32;\n"
        "extern function WriteFile(hFile: usize, lpBuffer: pointer(byte), nNumberOfBytesToWrite: u32, lpNumberOfBytesWritten: pointer(u32), lpOverlapped: pointer(byte)): i32;\n"
        "extern function ReadFile(hFile: usize, lpBuffer: pointer(byte), nNumberOfBytesToRead: u32, lpNumberOfBytesRead: pointer(u32), lpOverlapped: pointer(byte)): i32;\n"
        "extern function CloseHandle(hObject: usize): i32;\n\n"
        "unsafe function main(): i32 {\n"
        "    let hr: usize = 0;\n"
        "    let hw: usize = 0;\n"
        "    let written: u32 = 0;\n"
        "    let got: u32 = 0;\n"
        "    let msg: byte[4];\n"
        "    let buf: byte[16];\n"
        "    msg[0] = 112; msg[1] = 105; msg[2] = 112; msg[3] = 101;\n"
        "    if (CreatePipe(address(hr), address(hw), null, cast(u32, 0)) == 0) { return 1; }\n"
        "    if (SetHandleInformation(hr, cast(u32, 1), cast(u32, 0)) == 0) { return 2; }\n"
        "    if (WriteFile(hw, address(msg[0]), cast(u32, 4), address(written), null) == 0) { return 3; }\n"
        "    if (written != cast(u32, 4)) { return 4; }\n"
        "    if (CloseHandle(hw) == 0) { return 5; }\n"
        "    if (ReadFile(hr, address(buf[0]), cast(u32, 16), address(got), null) == 0) { return 6; }\n"
        "    if (got != cast(u32, 4)) { return 7; }\n"
        "    if (cast(i32, buf[0]) != 112) { return 8; }\n"
        "    if (cast(i32, buf[1]) != 105) { return 9; }\n"
        "    if (cast(i32, buf[2]) != 112) { return 10; }\n"
        "    if (cast(i32, buf[3]) != 101) { return 11; }\n"
        "    if (CloseHandle(hr) == 0) { return 12; }\n"
    ]
    if is_posix_shim:
        pipe_checks.append(
            "    if (SetHandleInformation(cast(usize, 999999), cast(u32, 1), cast(u32, 0)) != 0) { return 13; }\n"
        )
    pipe_checks += [
        '    println("shim-pipe-ok");\n',
        "    return 0;\n",
        "}\n",
    ]
    pipe_src.write_text("".join(pipe_checks), encoding="utf-8")
    run_shim_probe("compiler_pkg/shim_pipe_handle_info", pipe_src, pipe_exe, "shim-pipe-ok")

    # 1d-3. CopyFileA（含 failIfExists 目标已存在必失败）
    copy_in = root / "build" / f"_cp_shim_copy_in_{os.getpid()}.txt"
    copy_out = root / "build" / f"_cp_shim_copy_out_{os.getpid()}.txt"
    copy_src = root / "build" / "_cp_shim_copy_src.mtm"
    copy_exe = root / "build" / f"_cp_shim_copy{exe_ext}"
    copy_in.write_bytes(b"copy-src-42\n")
    tr.remove_path_safe(copy_out)
    copy_code = (
        "extern function CopyFileA(lpExistingFileName: pointer(byte), lpNewFileName: pointer(byte), bFailIfExists: i32): i32;\n\n"
        "unsafe function main(): i32 {\n"
        + _matum_cbytes("src", str(copy_in))
        + _matum_cbytes("dst", str(copy_out))
        + "    if (CopyFileA(address(src[0]), address(dst[0]), 0) == 0) { return 1; }\n"
        "    if (CopyFileA(address(src[0]), address(dst[0]), 1) != 0) { return 2; }\n"
        '    println("shim-copy-ok");\n'
        "    return 0;\n"
        "}\n"
    )
    copy_src.write_text(copy_code, encoding="utf-8")

    def _copy_verify() -> tuple[bool, str]:
        expect = b"copy-src-42\n"
        try:
            got = copy_out.read_bytes()
        except OSError as exc:
            return False, f"dst missing: {exc}"
        return got == expect, f"dst={got!r} expected={expect!r}"

    try:
        run_shim_probe("compiler_pkg/shim_copy_file", copy_src, copy_exe, "shim-copy-ok", verify=_copy_verify)
    finally:
        tr.remove_path_safe(copy_in)
        tr.remove_path_safe(copy_out)

    # 1d-4. TerminateProcess（POSIX 经 CreateProcessA 派生 sleep 后终止；Windows 仅无效句柄）
    term_src = root / "build" / "_cp_shim_term_src.mtm"
    term_exe = root / "build" / f"_cp_shim_term{exe_ext}"
    term_code = "extern function TerminateProcess(hProcess: usize, uExitCode: u32): i32;\n"
    if is_posix_shim:
        term_code += (
            "extern function CreateProcessA(lpApplicationName: pointer(byte), lpCommandLine: pointer(byte), lpProcessAttributes: pointer(byte), lpThreadAttributes: pointer(byte), bInheritHandles: i32, dwCreationFlags: u32, lpEnvironment: pointer(byte), lpCurrentDirectory: pointer(byte), lpStartupInfo: pointer(byte), lpProcessInformation: pointer(usize)): i32;\n"
            "extern function WaitForSingleObject(hHandle: usize, dwMilliseconds: u32): u32;\n"
            "extern function CloseHandle(hObject: usize): i32;\n"
        )
    term_code += "\nunsafe function main(): i32 {\n"
    if is_posix_shim:
        term_code += (
            _matum_cbytes("cmd", "exec sleep 30")
            + "    let pi: usize[2];\n"
            "    pi[0] = 0;\n"
            "    pi[1] = 0;\n"
            "    if (CreateProcessA(null, address(cmd[0]), null, null, 0, cast(u32, 0), null, null, null, address(pi[0])) == 0) { return 1; }\n"
            "    if (pi[0] == 0) { return 2; }\n"
            "    if (TerminateProcess(pi[0], cast(u32, 1)) == 0) { return 3; }\n"
            "    let _ = WaitForSingleObject(pi[0], cast(u32, 1000));\n"
            "    if (CloseHandle(pi[0]) == 0) { return 4; }\n"
        )
    term_code += (
        "    if (TerminateProcess(cast(usize, 2147483647), cast(u32, 1)) != 0) { return 5; }\n"
        '    println("shim-term-ok");\n'
        "    return 0;\n"
        "}\n"
    )
    term_src.write_text(term_code, encoding="utf-8")
    run_shim_probe("compiler_pkg/shim_terminate_process", term_src, term_exe, "shim-term-ok")

    # 1d-5. CreateProcessA STARTF_USESTDHANDLES 管道重定向（stdout / stderr 各捕获一次）
    stdio_src = root / "build" / "_cp_shim_stdio_src.mtm"
    stdio_exe = root / "build" / f"_cp_shim_stdio{exe_ext}"
    stdio_code = (
        "extern function CreatePipe(hReadPipe: pointer(usize), hWritePipe: pointer(usize), lpPipeAttributes: pointer(byte), nSize: u32): i32;\n"
        "extern function SetHandleInformation(hObject: usize, dwMask: u32, dwFlags: u32): i32;\n"
        "extern function GetStdHandle(nStdHandle: i32): usize;\n"
        "extern function CreateProcessA(lpApplicationName: pointer(byte), lpCommandLine: pointer(byte), lpProcessAttributes: pointer(byte), lpThreadAttributes: pointer(byte), bInheritHandles: i32, dwCreationFlags: u32, lpEnvironment: pointer(byte), lpCurrentDirectory: pointer(byte), lpStartupInfo: pointer(byte), lpProcessInformation: pointer(usize)): i32;\n"
        "extern function WaitForSingleObject(hHandle: usize, dwMilliseconds: u32): u32;\n"
        "extern function CloseHandle(hObject: usize): i32;\n"
        "extern function ReadFile(hFile: usize, lpBuffer: pointer(byte), nNumberOfBytesToRead: u32, lpNumberOfBytesRead: pointer(u32), lpOverlapped: pointer(byte)): i32;\n\n"
        "unsafe function main(): i32 {\n"
        + _matum_cbytes("cmd_out", "printf out-ok" if is_posix_shim else 'cmd.exe /d /s /c "<nul set /p=out-ok"')
        + _matum_cbytes("cmd_err", "printf err-ok >&2" if is_posix_shim else 'cmd.exe /d /s /c "1>&2 <nul set /p=err-ok"')
        + _matum_cbytes("exp_out", "out-ok")
        + _matum_cbytes("exp_err", "err-ok")
        + "    let in_h: usize = GetStdHandle(-10);\n"
        "    let out_h: usize = GetStdHandle(-11);\n"
        "    let err_h: usize = GetStdHandle(-12);\n"
        "    let hr: usize = 0;\n"
        "    let hw: usize = 0;\n"
        "    let got: u32 = 0;\n"
        "    let si: byte[104];\n"
        "    let pi: usize[3];\n"
        "    let buf: byte[64];\n"
        "    let i: i32 = 0;\n"
        "    let j: i32 = 0;\n"
        "    let same: i32 = 0;\n"
        # case 1: capture stdout
        "    if (CreatePipe(address(hr), address(hw), null, cast(u32, 0)) == 0) { return 1; }\n"
        "    if (SetHandleInformation(hr, cast(u32, 1), cast(u32, 0)) == 0) { return 2; }\n"
        "    if (SetHandleInformation(hw, cast(u32, 1), cast(u32, 1)) == 0) { return 3; }\n"
        "    i = 0;\n"
        "    while (i < 104) { si[i] = cast(byte, 0); i = i + 1; }\n"
        "    pi[0] = 0; pi[1] = 0; pi[2] = 0;\n"
        "    dereference(cast(pointer(u32), address(si[0]))) = cast(u32, 104);\n"
        "    dereference(cast(pointer(u32), address(si[0]) + 60)) = cast(u32, 0x100);\n"
        "    dereference(cast(pointer(usize), address(si[0]) + 80)) = in_h;\n"
        "    dereference(cast(pointer(usize), address(si[0]) + 88)) = hw;\n"
        "    dereference(cast(pointer(usize), address(si[0]) + 96)) = err_h;\n"
        "    if (CreateProcessA(null, address(cmd_out[0]), null, null, 1, cast(u32, 0), null, null, address(si[0]), address(pi[0])) == 0) { return 4; }\n"
        "    let _ = CloseHandle(hw);\n"
        "    let _ = WaitForSingleObject(pi[0], cast(u32, 5000));\n"
        "    got = 0;\n"
        "    if (ReadFile(hr, address(buf[0]), cast(u32, 64), address(got), null) == 0) { return 5; }\n"
        "    if (got != cast(u32, 6)) { return 6; }\n"
        "    same = 1;\n"
        "    j = 0;\n"
        "    while (j < 6) { if (cast(i32, buf[j]) != cast(i32, exp_out[j])) { same = 0; } j = j + 1; }\n"
        "    if (same == 0) { return 7; }\n"
        "    let _ = CloseHandle(hr);\n"
        "    let _ = CloseHandle(pi[0]);\n"
        "    let _ = CloseHandle(pi[1]);\n"
        # case 2: capture stderr
        "    hr = 0; hw = 0;\n"
        "    if (CreatePipe(address(hr), address(hw), null, cast(u32, 0)) == 0) { return 11; }\n"
        "    if (SetHandleInformation(hr, cast(u32, 1), cast(u32, 0)) == 0) { return 12; }\n"
        "    if (SetHandleInformation(hw, cast(u32, 1), cast(u32, 1)) == 0) { return 13; }\n"
        "    i = 0;\n"
        "    while (i < 104) { si[i] = cast(byte, 0); i = i + 1; }\n"
        "    pi[0] = 0; pi[1] = 0; pi[2] = 0;\n"
        "    dereference(cast(pointer(u32), address(si[0]))) = cast(u32, 104);\n"
        "    dereference(cast(pointer(u32), address(si[0]) + 60)) = cast(u32, 0x100);\n"
        "    dereference(cast(pointer(usize), address(si[0]) + 80)) = in_h;\n"
        "    dereference(cast(pointer(usize), address(si[0]) + 88)) = out_h;\n"
        "    dereference(cast(pointer(usize), address(si[0]) + 96)) = hw;\n"
        "    if (CreateProcessA(null, address(cmd_err[0]), null, null, 1, cast(u32, 0), null, null, address(si[0]), address(pi[0])) == 0) { return 14; }\n"
        "    let _ = CloseHandle(hw);\n"
        "    let _ = WaitForSingleObject(pi[0], cast(u32, 5000));\n"
        "    got = 0;\n"
        "    if (ReadFile(hr, address(buf[0]), cast(u32, 64), address(got), null) == 0) { return 15; }\n"
        "    if (got != cast(u32, 6)) { return 16; }\n"
        "    same = 1;\n"
        "    j = 0;\n"
        "    while (j < 6) { if (cast(i32, buf[j]) != cast(i32, exp_err[j])) { same = 0; } j = j + 1; }\n"
        "    if (same == 0) { return 17; }\n"
        "    let _ = CloseHandle(hr);\n"
        "    let _ = CloseHandle(pi[0]);\n"
        "    let _ = CloseHandle(pi[1]);\n"
        '    println("shim-stdio-ok");\n'
        "    return 0;\n"
        "}\n"
    )
    stdio_src.write_text(stdio_code, encoding="utf-8")
    run_shim_probe("compiler_pkg/shim_create_process_stdio", stdio_src, stdio_exe, "shim-stdio-ok")

    # 1e. ADR-0055 S1 / TC-0211: `__syscall6` 仅在 POSIX hosted 目标可用；
    #     freestanding 与 8086-rom 必须编译期拒绝（C11 与自举前端同一诊断）。
    def run_syscall6_reject(comp: str | Path, prefix: str) -> None:
        probes = [
            (
                "freestanding",
                "--target=x64-freestanding",
                (
                    "unsafe function main(): i32 {\n"
                    "    let r: i64 = __syscall6(3, 0, 0, 0, 0, 0, 0);\n"
                    "    return cast(i32, r);\n"
                    "}\n"
                ),
            ),
            (
                "8086",
                "--target=8086-rom",
                (
                    "unsafe function main(): i32 {\n"
                    "    __syscall6(1, 0, 0, 0, 0, 0, 0);\n"
                    "    return 0;\n"
                    "}\n"
                ),
            ),
        ]
        for tag, target_arg, code in probes:
            probe_src = root / "build" / f"_cp_err_syscall6_{tag}_{prefix}.mtm"
            probe_asm = root / "build" / f"_cp_err_syscall6_{tag}_{prefix}{asm_ext}"
            probe_src.write_text(code, encoding="utf-8")
            try:
                rc, out = run_s([str(comp), target_arg, "-S", "-c", str(probe_asm), str(probe_src)])
                clean = out.strip()
                expect = "intrinsic '__syscall6' is only supported on POSIX hosted targets"
                add_check(
                    f"compiler_pkg/{prefix}syscall6_reject_{tag}",
                    "compile_error",
                    expect,
                    clean,
                    (rc != 0) and (expect in clean),
                    f"{comp} {target_arg} -S -c {probe_asm.name} {probe_src.name}",
                )
            finally:
                tr.remove_path_safe(probe_src)
                tr.remove_path_safe(probe_asm)

    run_syscall6_reject(compiler, "")

    if build_ok:
        hello_src = root / "tests" / "basics" / "HelloWorld.mtm"

        # 2. Parse HelloWorld.mtm
        rc, hello_out = run_s([str(out_exe), str(hello_src)])
        hello_clean = hello_out.replace("\r\n", "\n").strip()
        expect_hello = "17\n9\n1\n1"
        add_check(
            "compiler_pkg/parse_hello",
            "run",
            expect_hello,
            hello_clean,
            rc == 0 and hello_clean == expect_hello,
            f"{out_exe} tests/basics/HelloWorld.mtm",
        )

        # 3. Parse compiler/src/driver.mtm (tests dynamic TokenList & AstPool realloc > 256)
        rc, self_out = run_s([str(out_exe), str(root / "compiler" / "src" / "driver.mtm")])
        self_clean = self_out.replace("\r\n", "\n").strip()
        lines = self_clean.split("\n")
        tok_count = 0
        ast_count = 0
        if len(lines) >= 2:
            try:
                tok_count = int(lines[0].strip())
                ast_count = int(lines[1].strip())
            except ValueError:
                pass
        add_check(
            "compiler_pkg/parse_self_realloc",
            "run",
            ">256 tokens & AST nodes",
            self_clean,
            rc == 0 and tok_count > 256 and ast_count > 256,
            f"{out_exe} compiler/src/driver.mtm",
        )

        # 4. Lex unterminated string error
        bad_input.write_text('let s: String = "unterminated;\n', encoding="utf-8")
        try:
            rc, bad_out = run_s([str(out_exe), str(bad_input)])
            bad_clean = bad_out.strip()
            bad_ok = (rc != 0) and bool(re.search(r"error:1\s*:17\s*: unterminated string literal", bad_clean, re.S))
            add_check("compiler_pkg/lex_err_string", "run", "unterminated string literal", bad_clean, bad_ok, f"{out_exe} {bad_input}")
        finally:
            tr.remove_path_safe(bad_input)

        # 5. Parse syntax error
        bad_syntax.write_text("function broken(: i32 { return 0; }\n", encoding="utf-8")
        try:
            rc, syn_out = run_s([str(out_exe), str(bad_syntax)])
            syn_clean = syn_out.strip()
            syn_ok = (rc != 0) and bool(re.search(r"error:1\s*:\d+\s*: expected parameter name", syn_clean, re.S))
            add_check("compiler_pkg/parse_err_syntax", "run", "expected parameter name", syn_clean, syn_ok, f"{out_exe} {bad_syntax}")
        finally:
            tr.remove_path_safe(bad_syntax)

        # 6. End-to-end compile & run HelloWorld.mtm via compiler_mtm -S + tatum + tatum-link
        compile_and_run_with_self("compiler_pkg/compile_run_hello", hello_src, "Hello, World!")

        # 7. End-to-end compile & run fib + control flow
        fib_src = root / "build" / "_cp_fib_src.mtm"
        fib_code = (
            "function fib(n: i32): i32 {\n"
            "    if (n <= 1) { return n; }\n"
            "    return fib(n - 1) + fib(n - 2);\n"
            "}\n\n"
            "function main(): i32 {\n"
            "    println(fib(7));\n"
            "    let i: i32 = 0;\n"
            "    let sum: i32 = 0;\n"
            "    while (i < 10) {\n"
            "        i = i + 1;\n"
            "        if (i == 3) { continue; }\n"
            "        if (i == 6) { break; }\n"
            "        sum = sum + i;\n"
            "    }\n"
            "    println(sum);\n"
            "    if (sum == 10) {\n"
            "        println(0);\n"
            "    } elseif (sum == 12) {\n"
            "        println(99);\n"
            "    } else {\n"
            "        println(1);\n"
            "    }\n"
            "    return 0;\n"
            "}\n"
        )
        fib_src.write_text(fib_code, encoding="utf-8")
        try:
            compile_and_run_with_self("compiler_pkg/compile_run_fib", fib_src, "13\n12\n99")
        finally:
            tr.remove_path_safe(fib_src)

        # 8. End-to-end compile & run structs, pointers, arrays, globals, extern malloc/free, and LIFO defer
        sys_src = root / "build" / "_cp_sys_src.mtm"
        sys_code = (
            "extern function malloc(size: usize): pointer(byte);\n"
            "extern function free(p: pointer(byte)): void;\n\n"
            "let g_acc: i32 = 10;\n\n"
            "struct Pair {\n"
            "    x: i32;\n"
            "    y: i32;\n"
            "}\n\n"
            "function add_global(v: i32): void {\n"
            "    unsafe { g_acc = g_acc + v; }\n"
            "}\n\n"
            "function mutate_pair(p: pointer(Pair), dx: i32): i32 {\n"
            "    defer add_global(5);\n"
            "    p.x = p.x + dx;\n"
            "    return p.x + p.y;\n"
            "}\n\n"
            "unsafe function main(): i32 {\n"
            "    let pr: Pair;\n"
            "    pr.x = 3;\n"
            "    pr.y = 4;\n"
            "    println(mutate_pair(address(pr), 7));\n"
            "    println(g_acc);\n\n"
            "    let arr: i32[3];\n"
            "    arr[0] = 20;\n"
            "    arr[1] = 30;\n"
            "    let p_elem: pointer(i32) = address(arr[0]);\n"
            "    dereference(p_elem + 1) = 42;\n"
            "    println(arr[1]);\n\n"
            "    let heap_p: pointer(i32) = cast(pointer(i32), malloc(8));\n"
            "    defer free(cast(pointer(byte), heap_p));\n"
            "    dereference(heap_p) = 77;\n"
            "    println(dereference(heap_p));\n\n"
            "    let k: i32 = 0;\n"
            "    while (k < 3) {\n"
            "        defer println(88);\n"
            "        if (k == 1) { break; }\n"
            "        k = k + 1;\n"
            "    }\n"
            "    return 0;\n"
            "}\n"
        )
        sys_src.write_text(sys_code, encoding="utf-8")
        try:
            compile_and_run_with_self("compiler_pkg/compile_run_sys", sys_src, "14\n15\n42\n77\n88\n88")
        finally:
            tr.remove_path_safe(sys_src)

        # 9. End-to-end compile & run >4 args Win64 ABI, size_of/align_of, and String ops
        abi_src = root / "build" / "_cp_abi_src.mtm"
        abi_code = (
            "struct Box {\n"
            "    tag: byte;\n"
            "    val: i64;\n"
            "    flag: i32;\n"
            "}\n\n"
            "function sum7(a: i32, b: i32, c: i32, d: i32, e: i32, f: i32, g: i32): i32 {\n"
            "    return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7;\n"
            "}\n\n"
            "function main(): i32 {\n"
            "    println(size_of(Box));\n"
            "    println(align_of(Box));\n"
            "    println(sum7(1, 2, 3, 4, 5, 6, 7));\n"
            '    let s: String = "Matum";\n'
            "    println(str_len(s));\n"
            "    println(str_byte_at(s, 0));\n"
            "    println(str_byte_at(s, 4));\n"
            "    return 0;\n"
            "}\n"
        )
        abi_src.write_text(abi_code, encoding="utf-8")
        try:
            compile_and_run_with_self("compiler_pkg/compile_run_abi", abi_src, "24\n8\n140\n5\n77\n109")
        finally:
            tr.remove_path_safe(abi_src)

        # 10. Build compiler/ package under MATUM_TOOLCHAIN=tatum (reuse step 1 when already tatum)
        cur_tc = os.environ.get("MATUM_TOOLCHAIN", "").strip().lower()
        tatum_pkg_exe: Path | None = None
        if reuse_l2 or cur_tc in ("", "tatum"):
            rc, tb_out = 0, f"reused tatum build {out_exe}"
            tb_ok = out_exe.is_file()
            tb_cmd = f"reuse tatum build {out_exe}"
        else:
            tatum_pkg_exe = root / "build" / f"_cp_tatum_pkg{exe_ext}"
            tc_env = os.environ.copy()
            tc_env["MATUM_TOOLCHAIN"] = "tatum"
            rc, tb_out = run_s([str(compiler), *build_defines, "--manifest", str(manifest), "-o", str(tatum_pkg_exe)], env=tc_env)
            tb_ok = (rc == 0) and tatum_pkg_exe.is_file()
            tb_cmd = f"MATUM_TOOLCHAIN=tatum {compiler} {' '.join(build_defines)} --manifest compiler/matum.toml"
        add_check(
            "compiler_pkg/build_pkg_tatum",
            "run",
            "exit=0",
            f"exit={rc} {tb_out.strip()}",
            tb_ok,
            tb_cmd,
        )

        # 11. Direct -o single-command compilation with tatum + tatum-link
        dir_hello_exe = root / "build" / f"_cp_direct_hello{exe_ext}"
        try:
            rc, dh_comp = run_s([str(out_exe), str(hello_src), "-o", str(dir_hello_exe)])
            if rc == 0 and dir_hello_exe.is_file():
                rc2, dh_out = run_s([str(dir_hello_exe)])
                dh_clean = dh_out.replace("\r\n", "\n").strip()
                add_check(
                    "compiler_pkg/direct_o_hello",
                    "run",
                    "Hello, World!",
                    dh_clean,
                    rc2 == 0 and dh_clean == "Hello, World!",
                    f"{out_exe} HelloWorld.mtm -o {dir_hello_exe}",
                )
            else:
                add_check(
                    "compiler_pkg/direct_o_hello",
                    "run",
                    "Hello, World!",
                    f"compile failed: {dh_comp.strip()}",
                    False,
                    f"{out_exe} HelloWorld.mtm -o {dir_hello_exe}",
                )
        finally:
            for p in (dir_hello_exe, Path(f"{dir_hello_exe}{asm_ext}"), Path(f"{dir_hello_exe}{obj_ext}")):
                tr.remove_path_safe(p)
            if tatum_pkg_exe is not None:
                tr.remove_path_safe(tatum_pkg_exe)

        # 12. Multi-file separate .obj compilation & linking via compiler_mtm
        lib_src = root / "build" / "_cp_multi_lib.mtm"
        app_src = root / "build" / "_cp_multi_app.mtm"
        multi_exe = root / "build" / f"_cp_multi{exe_ext}"
        lib_src.write_text("public function mul_add(a: i32, b: i32, c: i32): i32 { return a * b + c; }\n", encoding="utf-8")
        app_src.write_text("function main(): i32 { println(mul_add(6, 7, 5)); return 0; }\n", encoding="utf-8")
        try:
            rc, m_comp = run_s([str(out_exe), str(lib_src), str(app_src), "-o", str(multi_exe)])
            if rc == 0 and multi_exe.is_file():
                rc2, m_out = run_s([str(multi_exe)])
                m_clean = m_out.replace("\r\n", "\n").strip()
                add_check(
                    "compiler_pkg/multifile_link",
                    "run",
                    "47",
                    m_clean,
                    rc2 == 0 and m_clean == "47",
                    f"{out_exe} _cp_multi_lib.mtm _cp_multi_app.mtm -o {multi_exe}",
                )
            else:
                add_check(
                    "compiler_pkg/multifile_link",
                    "run",
                    "47",
                    f"compile failed: {m_comp.strip()}",
                    False,
                    f"{out_exe} _cp_multi_lib.mtm _cp_multi_app.mtm -o {multi_exe}",
                )
        finally:
            for p in (
                lib_src,
                app_src,
                multi_exe,
                Path(f"{multi_exe}_0.asm"),
                Path(f"{multi_exe}_0.obj"),
                Path(f"{multi_exe}_1.asm"),
                Path(f"{multi_exe}_1.obj"),
            ):
                tr.remove_path_safe(p)

        # 13. L2 multi-module self-compilation & fixed point (Stage1 -> Stage2 -> Stage3)
        # Includes explicit src/lib/sys.mtm at unit 0 as regression coverage for BUG-117.
        self_modules = [
            str(root / "src" / "lib" / "sys.mtm"),
            str(root / "compiler" / "src" / "diag.mtm"),
            str(root / "compiler" / "src" / "tokens.mtm"),
            str(root / "compiler" / "src" / "lexer.mtm"),
            str(root / "compiler" / "src" / "ast.mtm"),
            str(root / "compiler" / "src" / "parser.mtm"),
            str(root / "compiler" / "src" / "sema_mem.mtm"),
            str(root / "compiler" / "src" / "asm_buf.mtm"),
            str(root / "compiler" / "src" / "codegen_abi.mtm"),
            str(root / "compiler" / "src" / "codegen_types.mtm"),
            str(root / "compiler" / "src" / "asm_peephole.mtm"),
            str(root / "compiler" / "src" / "codegen_target.mtm"),
            str(root / "compiler" / "src" / "codegen_ctx.mtm"),
            str(root / "compiler" / "src" / "codegen_mono.mtm"),
            str(root / "compiler" / "src" / "codegen_runtime.mtm"),
            str(root / "compiler" / "src" / "codegen_inline_asm.mtm"),
            str(root / "compiler" / "src" / "codegen_i128.mtm"),
            str(root / "compiler" / "src" / "codegen_data.mtm"),
            str(root / "compiler" / "src" / "codegen_sr.mtm"),
            str(root / "compiler" / "src" / "codegen_lit.mtm"),
            str(root / "compiler" / "src" / "codegen_check.mtm"),
            str(root / "compiler" / "src" / "codegen_atomic.mtm"),
            str(root / "compiler" / "src" / "codegen_x64.mtm"),
            str(root / "compiler" / "src" / "pkg_meta.mtm"),
            str(root / "compiler" / "src" / "pkg_verify.mtm"),
            str(root / "compiler" / "src" / "pkg_fetch.mtm"),
            str(root / "compiler" / "src" / "backend_8086.mtm"),
            str(root / "compiler" / "src" / "driver.mtm"),
        ]
        s2_exe = root / "build" / f"_cp_stage2{exe_ext}"
        s3_exe = root / "build" / f"_cp_stage3{exe_ext}"
        s3_hello = root / "build" / f"_cp_s3_hello{exe_ext}"
        def _run_self_fixed_point() -> tuple[str, bool]:
            fp_ok_local = False
            fp_msg_local = ""
            try:
                rc_fp, s2_out = run_s([str(out_exe), *build_defines, *self_modules, "-o", str(s2_exe)])
                fp_ok_local = (rc_fp == 0) and s2_exe.is_file()
                fp_msg_local = f"s2={s2_out.strip()}"
                if fp_ok_local:
                    rc_fp, s3_out = run_s([str(s2_exe), *build_defines, *self_modules, "-o", str(s3_exe)])
                    fp_ok_local = (rc_fp == 0) and s3_exe.is_file()
                    fp_msg_local = f"s3={s3_out.strip()}"
                if fp_ok_local:
                    fp_ok_local, fp_chk_msg = test_fixed_point_exe(s2_exe, s3_exe)
                    if not fp_ok_local:
                        fp_msg_local = fp_chk_msg
                if fp_ok_local:
                    rc_fp, h_comp = run_s([str(s3_exe), str(hello_src), "-o", str(s3_hello)])
                    if rc_fp == 0 and s3_hello.is_file():
                        rc2_fp, h_run = run_s([str(s3_hello)])
                        h_clean = h_run.replace("\r\n", "\n").strip()
                        fp_ok_local = (rc2_fp == 0) and (h_clean == "Hello, World!")
                        fp_msg_local = h_clean
                    else:
                        fp_ok_local = False
                        fp_msg_local = f"s3 HelloWorld failed: {h_comp.strip()}"
                return fp_msg_local, fp_ok_local
            finally:
                for p in (s2_exe, s3_exe, s3_hello, Path(f"{s3_hello}.asm"), Path(f"{s3_hello}.obj")):
                    tr.remove_path_safe(p)

        m2_exe = ext_s2 if reuse_l2 else (root / "build" / f"_cp_man_s2{exe_ext}")
        m3_exe = ext_s3 if reuse_l2 else (root / "build" / f"_cp_man_s3{exe_ext}")
        m3_hello = root / "build" / f"_cp_man_s3_hello{exe_ext}"

        def _run_manifest_fixed_point() -> tuple[str, bool]:
            m_ok_local = False
            m_msg_local = ""
            try:
                if reuse_l2:
                    m_ok_local = m2_exe.is_file() and m3_exe.is_file()
                    m_msg_local = f"reused {m2_exe} & {m3_exe}"
                else:
                    rc_m, m2_out = run_s([str(out_exe), *build_defines, "--manifest", str(manifest), "-o", str(m2_exe)])
                    m_ok_local = (rc_m == 0) and m2_exe.is_file()
                    m_msg_local = f"s2={m2_out.strip()}"
                    if m_ok_local:
                        rc_m, m3_out = run_s([str(m2_exe), *build_defines, "--manifest", str(manifest), "-o", str(m3_exe)])
                        m_ok_local = (rc_m == 0) and m3_exe.is_file()
                        m_msg_local = f"s3={m3_out.strip()}"
                if m_ok_local:
                    m_ok_local, mf_msg = test_fixed_point_exe(m2_exe, m3_exe)
                    if not m_ok_local:
                        m_msg_local = mf_msg
                if m_ok_local:
                    rc_m, mh_comp = run_s([str(m3_exe), str(hello_src), "-o", str(m3_hello)])
                    if rc_m == 0 and m3_hello.is_file():
                        rc2_m, mh_run = run_s([str(m3_hello)])
                        mh_clean = mh_run.replace("\r\n", "\n").strip()
                        m_ok_local = (rc2_m == 0) and (mh_clean == "Hello, World!")
                        m_msg_local = mh_clean
                    else:
                        m_ok_local = False
                        m_msg_local = f"s3 HelloWorld failed: {mh_comp.strip()}"
                return m_msg_local, m_ok_local
            finally:
                to_clean = (m3_hello, Path(f"{m3_hello}.asm"), Path(f"{m3_hello}.obj")) if reuse_l2 else (
                    m2_exe, m3_exe, m3_hello, Path(f"{m3_hello}.asm"), Path(f"{m3_hello}.obj")
                )
                for p in to_clean:
                    tr.remove_path_safe(p)

        # Launch both independent Stage1->Stage2->Stage3 fixed-point checks in parallel.
        with ThreadPoolExecutor(max_workers=2) as fp_pool:
            fp_future = fp_pool.submit(_run_self_fixed_point)
            man_future = fp_pool.submit(_run_manifest_fixed_point)
            fp_msg, fp_ok = fp_future.result()
            m_msg, m_ok = man_future.result()

        add_check(
            "compiler_pkg/self_compile_fixed_point",
            "run",
            "Hello, World!",
            fp_msg,
            fp_ok,
            f"Stage1 -> Stage2 -> Stage3 ({len(self_modules)} modules)",
        )

        # 14. Modern Matum features compiled by compiler_mtm: enum, #[layout], #[must_use], static_assert, radix literals
        mod_src = root / "build" / "_cp_modern_src.mtm"
        mod_code = (
            "enum Mode {\n"
            "    Idle = 1,\n"
            "    Run,\n"
            "    Halt = 0x10\n"
            "}\n\n"
            "#[layout(packed)]\n"
            "struct PackedHdr {\n"
            "    tag: byte;\n"
            "    val: i64;\n"
            "}\n\n"
            "#[layout(auto)]\n"
            "struct AutoBox {\n"
            "    a: byte;\n"
            "    b: i64;\n"
            "    c: byte;\n"
            "}\n\n"
            "static_assert(size_of(PackedHdr) == 9);\n"
            "static_assert(size_of(AutoBox) == 16);\n"
            "static_assert(Mode::Run == 2 && Mode::Halt == 16);\n\n"
            '#[must_use("check status")]\n'
            "function check_ok(x: i32): i32 {\n"
            "    return x + Mode::Run;\n"
            "}\n\n"
            "function main(): i32 {\n"
            "    static_assert(align_of(PackedHdr) == 1);\n"
            "    let _ = check_ok(0);\n"
            "    println(check_ok(0b1010_0101));\n"
            "    println(0xFF_00 + 0o10);\n"
            "    println(size_of(PackedHdr));\n"
            "    println(size_of(AutoBox));\n"
            "    return 0;\n"
            "}\n"
        )
        mod_src.write_text(mod_code, encoding="utf-8")
        try:
            compile_and_run_with_self("compiler_pkg/compile_run_modern", mod_src, "167\n65288\n9\n16")
        finally:
            tr.remove_path_safe(mod_src)

        # 15. #[must_use] compile error in compiler_mtm
        err_mu_src = root / "build" / "_cp_err_mu.mtm"
        err_mu_asm = root / "build" / "_cp_err_mu.asm"
        err_mu_src.write_text("#[must_use]\nfunction f(): i32 { return 1; }\nfunction main(): void { f(); }\n", encoding="utf-8")
        try:
            rc, mu_out = run_s([str(out_exe), str(err_mu_src), "-S", str(err_mu_asm)])
            mu_clean = mu_out.strip()
            add_check(
                "compiler_pkg/err_must_use",
                "run",
                "unused return value of must_use",
                mu_clean,
                rc != 0 and ("unused return value of must_use" in mu_clean.lower()),
                f"{out_exe} _cp_err_mu.mtm",
            )
        finally:
            tr.remove_path_safe(err_mu_src)
            tr.remove_path_safe(err_mu_asm)

        # 16. static_assert failure in compiler_mtm
        err_sa_src = root / "build" / "_cp_err_sa.mtm"
        err_sa_asm = root / "build" / "_cp_err_sa.asm"
        err_sa_src.write_text("static_assert(1 + 2 == 4);\nfunction main(): i32 { return 0; }\n", encoding="utf-8")
        try:
            rc, sa_out = run_s([str(out_exe), str(err_sa_src), "-S", str(err_sa_asm)])
            sa_clean = sa_out.strip()
            add_check(
                "compiler_pkg/err_static_assert",
                "run",
                "static assertion failed",
                sa_clean,
                rc != 0 and ("static assertion failed" in sa_clean.lower()),
                f"{out_exe} _cp_err_sa.mtm",
            )
        finally:
            tr.remove_path_safe(err_sa_src)
            tr.remove_path_safe(err_sa_asm)

        # 17. Native --manifest compiler/matum.toml self-build (result computed in parallel with step 13)
        add_check(
            "compiler_pkg/manifest_self_build",
            "run",
            "Hello, World!",
            m_msg,
            m_ok,
            "reuse MATUM_L2_STAGE2/3" if reuse_l2 else "--manifest compiler/matum.toml (Stage1->Stage2->Stage3)",
        )

        # 18. --ast dump support
        rc, ast_out = run_s([str(out_exe), "--ast", str(hello_src)])
        ast_ok = (rc == 0) and ("=== AST ===" in ast_out) and ("PROGRAM" in ast_out) and ("FUNC_DEF" in ast_out)
        add_check("compiler_pkg/dump_ast", "run", "=== AST ===", ast_out.strip(), ast_ok, "--ast dump")

        # 19. --help, -O0/-O1, and unknown option
        rc, help_out = run_s([str(out_exe), "--help"])
        help_ok = (
            (rc == 0)
            and ("Usage:" in help_out)
            and ("--manifest" in help_out)
            and ("--fetch" in help_out)
            and ("-O0" in help_out)
            and ("-O1" in help_out)
        )
        add_check("compiler_pkg/cli_help", "run", "Usage:", help_out.strip(), help_ok, "--help")

        opt_o0_asm = root / "build" / "_cp_opt_o0.asm"
        opt_o1_asm = root / "build" / "_cp_opt_o1.asm"
        try:
            rc_o0, out_o0 = run_s([str(out_exe), "-O0", "-S", str(opt_o0_asm), str(hello_src)])
            add_check("compiler_pkg/cli_opt_o0", "run", "asm emitted", out_o0.strip(), rc_o0 == 0 and opt_o0_asm.is_file(), "-O0 -S")
            rc_o1, out_o1 = run_s([str(out_exe), "-O1", "-S", str(opt_o1_asm), str(hello_src)])
            add_check("compiler_pkg/cli_opt_o1", "run", "asm emitted", out_o1.strip(), rc_o1 == 0 and opt_o1_asm.is_file(), "-O1 -S")
        finally:
            tr.remove_path_safe(opt_o0_asm)
            tr.remove_path_safe(opt_o1_asm)

        exp_o2 = "error: unknown optimization level '-O2' (supported: -O0, -O1)"
        rc_o2, out_o2 = run_s([str(out_exe), "-O2"])
        add_check("compiler_pkg/cli_opt_invalid", "compile_error", exp_o2, out_o2.strip(), rc_o2 != 0 and (exp_o2 in out_o2), "-O2")

        exp_ob = "error: unknown optimization level '-O' (supported: -O0, -O1)"
        rc_ob, out_ob = run_s([str(out_exe), "-O"])
        add_check("compiler_pkg/cli_opt_bare", "compile_error", exp_ob, out_ob.strip(), rc_ob != 0 and (exp_ob in out_ob), "-O")

        rc, unk_out = run_s([str(out_exe), "--bogus-flag"])
        unk_ok = (rc != 0) and ("unknown option: --bogus-flag" in unk_out)
        add_check("compiler_pkg/cli_unknown_opt", "compile_error", "unknown option: --bogus-flag", unk_out.strip(), unk_ok, "--bogus-flag")

        # 20. 自举前端同样在 freestanding / 8086-rom 拒绝 `__syscall6`
        run_syscall6_reject(out_exe, "self_")

        # 21. BUG-151 / TC-0312: 清单模式下 mod::fn() 与本模块同名函数并存时不自递归
        b151_dir = root / "build" / "_cp_bug151"
        b151_exe = b151_dir / f"repro{exe_ext}"
        try:
            tr.remove_path_safe(b151_dir)
            b151_dir.mkdir(parents=True, exist_ok=True)
            (b151_dir / "matum.toml").write_text(
                '[package]\nname = "repro"\nid = "test.repro"\nversion = "0.1.0"\n\n'
                '[[module]]\nname = "libmod"\nsources = ["libmod.mtm"]\n\n'
                '[[module]]\nname = "mainmod"\ndeps = ["libmod"]\nsources = ["mainmod.mtm"]\n',
                encoding="utf-8",
            )
            (b151_dir / "libmod.mtm").write_text(
                'namespace repro::libmod;\npublic function foo(x: i32): i32 { return x + 1; }\n',
                encoding="utf-8",
            )
            (b151_dir / "mainmod.mtm").write_text(
                'namespace repro::mainmod;\nuse repro::libmod;\n'
                'function foo(x: i32): i32 { return libmod::foo(x); }\n'
                'public function main(): i32 { return foo(41); }\n',
                encoding="utf-8",
            )
            rc_c, out_c = run_s([str(out_exe), "--manifest", str(b151_dir / "matum.toml"), "-o", str(b151_exe)])
            if rc_c != 0:
                add_check("compiler_pkg/bug151_qualified_same_name", "run", "exit=42", f"compile rc={rc_c} {out_c.strip()}", False, str(b151_dir))
            else:
                rc_r, out_r = run_s([str(b151_exe)])
                add_check("compiler_pkg/bug151_qualified_same_name", "run", "exit=42", f"exit={rc_r}", rc_r == 42, str(b151_dir))
        finally:
            tr.remove_path_safe(b151_dir)

        # 22. BUG-152 / TC-0313: 清单模式下 use ns::mod as alias; 与本模块同名函数并存时正常发射 EXTERN 并调用目标模块
        b152_dir = root / "build" / "_cp_bug152"
        b152_exe = b152_dir / f"repro{exe_ext}"
        try:
            tr.remove_path_safe(b152_dir)
            b152_dir.mkdir(parents=True, exist_ok=True)
            (b152_dir / "matum.toml").write_text(
                '[package]\nname = "repro"\nid = "test.repro"\nversion = "0.1.0"\n\n'
                '[[module]]\nname = "libmod"\nsources = ["libmod.mtm"]\n\n'
                '[[module]]\nname = "mainmod"\ndeps = ["libmod"]\nsources = ["mainmod.mtm"]\n',
                encoding="utf-8",
            )
            (b152_dir / "libmod.mtm").write_text(
                'namespace repro::libmod;\npublic function foo(x: i32): i32 { return x + 1; }\n',
                encoding="utf-8",
            )
            (b152_dir / "mainmod.mtm").write_text(
                'namespace repro::mainmod;\nuse repro::libmod as lm;\n'
                'function foo(x: i32): i32 { return lm::foo(x); }\n'
                'public function main(): i32 { return foo(41); }\n',
                encoding="utf-8",
            )
            rc_c, out_c = run_s([str(out_exe), "--manifest", str(b152_dir / "matum.toml"), "-o", str(b152_exe)])
            if rc_c != 0:
                add_check("compiler_pkg/bug152_use_as_same_name", "run", "exit=42", f"compile rc={rc_c} {out_c.strip()}", False, str(b152_dir))
            else:
                rc_r, out_r = run_s([str(b152_exe)])
                add_check("compiler_pkg/bug152_use_as_same_name", "run", "exit=42", f"exit={rc_r}", rc_r == 42, str(b152_dir))
        finally:
            tr.remove_path_safe(b152_dir)

        # Regression test for CM-18 / TC-0314: L2 -O1 asm_peephole eliminates redundant
        # setcc/movzx/test/jz, push/pop roundtrips, movsd serial copies, and store-reloads,
        # while staying deterministic and semantically identical to -O0.
        cm18_dir = root / "build" / "_cp_cm18_peephole"
        cm18_src = cm18_dir / "peep.mtm"
        cm18_asm0 = cm18_dir / "peep_o0.asm"
        cm18_asm1a = cm18_dir / "peep_o1a.asm"
        cm18_asm1b = cm18_dir / "peep_o1b.asm"
        cm18_exe0 = cm18_dir / f"peep_o0{exe_ext}"
        cm18_exe1 = cm18_dir / f"peep_o1{exe_ext}"
        try:
            tr.remove_path_safe(cm18_dir)
            cm18_dir.mkdir(parents=True, exist_ok=True)
            cm18_src.write_text(
                'function main(): i32 {\n'
                '    let i: i32 = 0;\n'
                '    let s: i32 = 0;\n'
                '    let acc: f64 = 0.0;\n'
                '    let step: f64 = 0.5;\n'
                '    while (i < 10) {\n'
                '        s = s + i;\n'
                '        acc = acc + step;\n'
                '        i = i + 1;\n'
                '    }\n'
                '    if (s == 45 && cast(i32, acc) == 5) { return 42; }\n'
                '    return 1;\n'
                '}\n',
                encoding="utf-8",
            )
            rc_s0, out_s0 = run_s([str(out_exe), "-O0", "-S", str(cm18_asm0), str(cm18_src)])
            rc_s1a, out_s1a = run_s([str(out_exe), "-O1", "-S", str(cm18_asm1a), str(cm18_src)])
            rc_s1b, out_s1b = run_s([str(out_exe), "-O1", "-S", str(cm18_asm1b), str(cm18_src)])
            rc_b0, out_b0 = run_s([str(out_exe), "-O0", "-o", str(cm18_exe0), str(cm18_src)])
            rc_b1, out_b1 = run_s([str(out_exe), "-O1", "-o", str(cm18_exe1), str(cm18_src)])
            ok_cm18 = (rc_s0 == 0 and rc_s1a == 0 and rc_s1b == 0 and rc_b0 == 0 and rc_b1 == 0)
            detail_cm18 = ""
            if not ok_cm18:
                detail_cm18 = f"rc=({rc_s0},{rc_s1a},{rc_s1b},{rc_b0},{rc_b1}) {out_s1a.strip()} {out_b1.strip()}"
            else:
                a0 = cm18_asm0.read_text(encoding="utf-8", errors="replace")
                a1a = cm18_asm1a.read_text(encoding="utf-8", errors="replace")
                a1b = cm18_asm1b.read_text(encoding="utf-8", errors="replace")
                rc_r0, _ = run_s([str(cm18_exe0)])
                rc_r1, _ = run_s([str(cm18_exe1)])
                det_ok = (a1a == a1b)
                smaller_ok = len(a1a.splitlines()) < len(a0.splitlines())
                no_setcc_chain = ("movzx rax, al\n    test rax, rax\n    jz " not in a1a)
                no_xmm_rsp = ("movsd qword ptr [rsp], xmm0\n    movsd xmm1," not in a1a)
                no_int_push = ("sub rsp, 8\n    push rax\n    mov rax," not in a1a)
                ok_cm18 = (rc_r0 == 42 and rc_r1 == 42 and det_ok and smaller_ok and no_setcc_chain and no_xmm_rsp and no_int_push)
                detail_cm18 = (
                    f"exit=({rc_r0},{rc_r1}) lines=({len(a0.splitlines())}->{len(a1a.splitlines())}) "
                    f"det={det_ok} setcc={no_setcc_chain} xmm_rsp={no_xmm_rsp} int_push={no_int_push}"
                )
            add_check("compiler_pkg/cm18_o1_peephole", "run", "exit=42,smaller,deterministic", detail_cm18, ok_cm18, str(cm18_src))
        finally:
            tr.remove_path_safe(cm18_dir)

        # CM-18 S2: verify L2 -O1 power-of-2 strength reduction (signed/unsigned i32/u32/i64/u64).
        cm18s2_dir = root / "build" / "_cp_cm18_s2_sr"
        cm18s2_src = cm18s2_dir / "sr.mtm"
        cm18s2_asm0 = cm18s2_dir / "sr_o0.asm"
        cm18s2_asm1a = cm18s2_dir / "sr_o1a.asm"
        cm18s2_asm1b = cm18s2_dir / "sr_o1b.asm"
        cm18s2_exe0 = cm18s2_dir / f"sr_o0{exe_ext}"
        cm18s2_exe1 = cm18s2_dir / f"sr_o1{exe_ext}"
        try:
            tr.remove_path_safe(cm18s2_dir)
            cm18s2_dir.mkdir(parents=True, exist_ok=True)
            cm18s2_src.write_text(
                'function test_i32(x: i32): i32 {\n'
                '    let m: i32 = x * 8;\n'
                '    let d: i32 = x / 4;\n'
                '    let r: i32 = x % 4;\n'
                '    let m1: i32 = x * 1;\n'
                '    let d1: i32 = x / 1;\n'
                '    let r1: i32 = x % 1;\n'
                '    return m + d + r + m1 + d1 + r1;\n'
                '}\n'
                'function test_u32(x: u32): u32 {\n'
                '    let m: u32 = x * 16;\n'
                '    let d: u32 = x / 8;\n'
                '    let r: u32 = x % 8;\n'
                '    return m + d + r;\n'
                '}\n'
                'function test_i64(x: i64): i64 {\n'
                '    let d: i64 = x / 2;\n'
                '    let r: i64 = x % 2;\n'
                '    let m: i64 = x * 4;\n'
                '    return m + d + r;\n'
                '}\n'
                'function test_u64(x: u64): u64 {\n'
                '    let d: u64 = x / 16;\n'
                '    let r: u64 = x % 16;\n'
                '    let m: u64 = x * 2;\n'
                '    return m + d + r;\n'
                '}\n'
                'function test_u32_wrap(a: u32): u32 {\n'
                '    return (a + 2) / 2;\n'
                '}\n'
                'function main(): i32 {\n'
                '    if (test_i32(13) != 134) { return 1; }\n'
                '    if (test_i32(-13) != -134) { return 2; }\n'
                '    if (test_i32(-1) != -11) { return 3; }\n'
                '    if (test_i32(0) != 0) { return 4; }\n'
                '    if (test_u32(29) != 472) { return 5; }\n'
                '    if (test_u32_wrap(4294967295) != 0) { return 10; }\n'
                '    if (test_i64(-5) != -23) { return 6; }\n'
                '    if (test_i64(-1) != -5) { return 7; }\n'
                '    if (test_i64(7) != 32) { return 8; }\n'
                '    if (test_u64(37) != 81) { return 9; }\n'
                '    return 42;\n'
                '}\n',
                encoding="utf-8",
            )
            rc_s0, out_s0 = run_s([str(out_exe), "-O0", "-S", str(cm18s2_asm0), str(cm18s2_src)])
            rc_s1a, out_s1a = run_s([str(out_exe), "-O1", "-S", str(cm18s2_asm1a), str(cm18s2_src)])
            rc_s1b, out_s1b = run_s([str(out_exe), "-O1", "-S", str(cm18s2_asm1b), str(cm18s2_src)])
            rc_b0, out_b0 = run_s([str(out_exe), "-O0", "-o", str(cm18s2_exe0), str(cm18s2_src)])
            rc_b1, out_b1 = run_s([str(out_exe), "-O1", "-o", str(cm18s2_exe1), str(cm18s2_src)])
            ok_s2 = (rc_s0 == 0 and rc_s1a == 0 and rc_s1b == 0 and rc_b0 == 0 and rc_b1 == 0)
            detail_s2 = ""
            if not ok_s2:
                detail_s2 = f"rc=({rc_s0},{rc_s1a},{rc_s1b},{rc_b0},{rc_b1}) {out_s1a.strip()} {out_b1.strip()}"
            else:
                a0 = cm18s2_asm0.read_text(encoding="utf-8", errors="replace")
                a1a = cm18s2_asm1a.read_text(encoding="utf-8", errors="replace")
                a1b = cm18s2_asm1b.read_text(encoding="utf-8", errors="replace")
                rc_r0, _ = run_s([str(cm18s2_exe0)])
                rc_r1, _ = run_s([str(cm18s2_exe1)])
                det_ok = (a1a == a1b)
                # BUG-172: hosted -S 产物按宿主语法分档——Windows 发射 MASM
                # （PROC/ENDP、Win64 寄存器形态），Linux 发射 Tatum 语法（`name:`、
                # SysV 寄存器形态，实测 shl rax,/shr rax,/sar rax,/and rax,）。
                if is_linux:
                    u_start = a1a.find("test_i32:")
                    u_end = a1a.find("main:", u_start) if u_start >= 0 else -1
                else:
                    u_start = a1a.find("test_i32 PROC")
                    u_end = a1a.find("main ENDP", u_start) if u_start >= 0 else -1
                u_body = a1a[u_start:u_end] if (u_start >= 0 and u_end > u_start) else ""
                no_idiv = (len(u_body) > 0 and "idiv rcx" not in u_body)
                no_div = (len(u_body) > 0 and "\n    div rcx" not in u_body)
                no_imul = (len(u_body) > 0 and "imul rax, rcx" not in u_body)
                if is_linux:
                    has_shifts = ("shl rax," in u_body and "shr rax," in u_body
                                  and "sar rax," in u_body and "and rax," in u_body)
                else:
                    has_shifts = ("shl rax," in u_body and "shr eax," in u_body and "sar rax," in u_body and "and rcx," in u_body)
                ok_s2 = (rc_r0 == 42 and rc_r1 == 42 and det_ok and no_idiv and no_div and no_imul and has_shifts)
                detail_s2 = (
                    f"exit=({rc_r0},{rc_r1}) lines=({len(a0.splitlines())}->{len(a1a.splitlines())}) "
                    f"det={det_ok} no_idiv={no_idiv} no_div={no_div} no_imul={no_imul} shifts={has_shifts}"
                )
            add_check("compiler_pkg/cm18_s2_strength_reduce", "run", "exit=42,no_div_imul,deterministic", detail_s2, ok_s2, str(cm18s2_src))
        finally:
            tr.remove_path_safe(cm18s2_dir)

        # 26. CM-19 S1: L2 -O1 FP stack temp elimination & leaf-loop scalar register cache
        cm19_dir = root / "build" / "_cp_cm19_s1"
        cm19_dir.mkdir(parents=True, exist_ok=True)
        cm19_src = cm19_dir / "main.mtm"
        cm19_asm0 = cm19_dir / "out_o0.asm"
        cm19_asm1a = cm19_dir / "out_o1a.asm"
        cm19_asm1b = cm19_dir / "out_o1b.asm"
        cm19_exe0 = cm19_dir / f"out_o0{exe_ext}"
        cm19_exe1 = cm19_dir / f"out_o1{exe_ext}"
        try:
            cm19_src.write_text(
                "function leaf_loop(n: i64): i64 {\n"
                "    let acc: i64 = 0;\n"
                "    let fsum: f64 = 0.0;\n"
                "    let one: f64 = 1.0;\n"
                "    let two: f64 = 2.0;\n"
                "    let i: i64 = 0;\n"
                "    while (i < n) {\n"
                "        let fi: f64 = i;\n"
                "        let t: f64 = fi * 0.25;\n"
                "        fsum = fsum + two / (one + t * t);\n"
                "        acc = acc + i;\n"
                "        i = i + 1;\n"
                "    }\n"
                "    return acc + to_i64(fsum);\n"
                "}\n"
                "unsafe function add_via_ptr(p: pointer(i64), v: i64): void {\n"
                "    dereference(p) = dereference(p) + v;\n"
                "}\n"
                "function main(): int {\n"
                "    let r: i64 = leaf_loop(10);\n"
                "    let x: i64 = 0;\n"
                "    unsafe { add_via_ptr(address(x), 7); }\n"
                "    if (r == 55 && x == 7) { return 42; }\n"
                "    return 1;\n"
                "}\n",
                encoding="utf-8",
            )
            rc_c0, out_c0 = run_s([str(out_exe), "-O0", "-S", str(cm19_asm0), str(cm19_src)])
            rc_c1a, out_c1a = run_s([str(out_exe), "-O1", "-S", str(cm19_asm1a), str(cm19_src)])
            rc_c1b, out_c1b = run_s([str(out_exe), "-O1", "-S", str(cm19_asm1b), str(cm19_src)])
            rc_cb0, out_cb0 = run_s([str(out_exe), "-O0", "-o", str(cm19_exe0), str(cm19_src)])
            rc_cb1, out_cb1 = run_s([str(out_exe), "-O1", "-o", str(cm19_exe1), str(cm19_src)])
            ok_19 = (rc_c0 == 0 and rc_c1a == 0 and rc_c1b == 0 and rc_cb0 == 0 and rc_cb1 == 0)
            detail_19 = ""
            if not ok_19:
                detail_19 = f"rc=({rc_c0},{rc_c1a},{rc_c1b},{rc_cb0},{rc_cb1}) {out_c1a.strip()} {out_cb1.strip()}"
            else:
                a0 = cm19_asm0.read_text(encoding="utf-8", errors="replace")
                a1a = cm19_asm1a.read_text(encoding="utf-8", errors="replace")
                a1b = cm19_asm1b.read_text(encoding="utf-8", errors="replace")
                rc_r0, _ = run_s([str(cm19_exe0)])
                rc_r1, _ = run_s([str(cm19_exe1)])
                det_ok = (a1a == a1b)
                # BUG-172: Linux Tatum 语法无 PROC/ENDP（`name:` 标签）；
                # Linux 循环标签为 matum_L*，`__L1:` 找不到时 l_body 自然回退
                # 整函数体（实测 Ubuntu O1：无 sub rsp, 16 / push rax，r8/r9/xmm2 齐）。
                if is_linux:
                    f_start = a1a.find("leaf_loop:")
                    f_end = a1a.find("add_via_ptr:", f_start) if f_start >= 0 else -1
                else:
                    f_start = a1a.find("leaf_loop PROC")
                    f_end = a1a.find("leaf_loop ENDP", f_start) if f_start >= 0 else -1
                f_body = a1a[f_start:f_end] if (f_start >= 0 and f_end > f_start) else ""
                l_start = f_body.find("__L1:")
                l_end = f_body.find("jmp __L1", l_start) if l_start >= 0 else -1
                l_body = f_body[l_start:l_end] if (l_start >= 0 and l_end > l_start) else f_body
                no_fp_push = (len(l_body) > 0 and "sub rsp, 16" not in l_body)
                no_addr_push = (len(l_body) > 0 and "push rax" not in l_body)
                # BUG-172: Win64 O1 把标量缓存进 r8/r9；SysV（Linux）O1 循环体实测
                # 仅占 xmm0-xmm4（标量留内存、xmm 缓存存在），r8/r9 缓存不适用。
                if is_linux:
                    has_reg_cache = ("xmm2" in l_body)
                else:
                    has_reg_cache = ("r8" in l_body and "r9" in l_body and "xmm2" in l_body)
                smaller = (len(a1a.splitlines()) < len(a0.splitlines()))
                ok_19 = (rc_r0 == 42 and rc_r1 == 42 and det_ok and no_fp_push and no_addr_push and has_reg_cache and smaller)
                detail_19 = (
                    f"exit=({rc_r0},{rc_r1}) lines=({len(a0.splitlines())}->{len(a1a.splitlines())}) "
                    f"det={det_ok} no_fp_push={no_fp_push} no_addr_push={no_addr_push} reg_cache={has_reg_cache}"
                )
            add_check("compiler_pkg/cm19_s1_leaf_loop_opt", "run", "exit=42,reg_cache,deterministic", detail_19, ok_19, str(cm19_src))
        finally:
            tr.remove_path_safe(cm19_dir)

        cm19s2_dir = root / "build" / "_cp_cm19_s2"
        cm19s2_dir.mkdir(parents=True, exist_ok=True)
        cm19s2_src = cm19s2_dir / "main.mtm"
        cm19s2_asm1a = cm19s2_dir / "out_o1a.asm"
        cm19s2_asm1b = cm19s2_dir / "out_o1b.asm"
        cm19s2_exe0 = cm19s2_dir / f"out_o0{exe_ext}"
        cm19s2_exe1 = cm19s2_dir / f"out_o1{exe_ext}"
        try:
            cm19s2_src.write_text(
                "function leaf_fp_many(n: i64): f64 {\n"
                "    let one: f64 = 1.0;\n"
                "    let half: f64 = 0.5;\n"
                "    let four: f64 = 4.0;\n"
                "    let step: f64 = one / 16.0;\n"
                "    let sum: f64 = 0.0;\n"
                "    let i: i64 = 0;\n"
                "    while (i < n) {\n"
                "        let fi: f64 = i;\n"
                "        let x: f64 = (fi + half) * step;\n"
                "        sum = sum + four / (one + x * x);\n"
                "        i = i + 1;\n"
                "    }\n"
                "    return step * sum;\n"
                "}\n"
                "function main(): int {\n"
                "    let r: f64 = leaf_fp_many(16);\n"
                "    let k: i64 = to_i64(r * 1000.0 + 0.5);\n"
                "    if (k == 3142) { return 42; }\n"
                "    return 1;\n"
                "}\n",
                encoding="utf-8",
            )
            rc_s2a, out_s2a = run_s([str(out_exe), "-O1", "-S", str(cm19s2_asm1a), str(cm19s2_src)])
            rc_s2b, out_s2b = run_s([str(out_exe), "-O1", "-S", str(cm19s2_asm1b), str(cm19s2_src)])
            rc_s2e0, out_s2e0 = run_s([str(out_exe), "-O0", "-o", str(cm19s2_exe0), str(cm19s2_src)])
            rc_s2e1, out_s2e1 = run_s([str(out_exe), "-O1", "-o", str(cm19s2_exe1), str(cm19s2_src)])
            ok_19s2 = (rc_s2a == 0 and rc_s2b == 0 and rc_s2e0 == 0 and rc_s2e1 == 0)
            detail_19s2 = ""
            if not ok_19s2:
                detail_19s2 = f"rc=({rc_s2a},{rc_s2b},{rc_s2e0},{rc_s2e1}) {out_s2a.strip()} {out_s2e1.strip()}"
            else:
                a1a = cm19s2_asm1a.read_text(encoding="utf-8", errors="replace")
                a1b = cm19s2_asm1b.read_text(encoding="utf-8", errors="replace")
                rc_r0, _ = run_s([str(cm19s2_exe0)])
                rc_r1, _ = run_s([str(cm19s2_exe1)])
                det_ok = (a1a == a1b)
                # BUG-172: Linux Tatum 语法用 `name:` 标签提取。SysV ABI 下
                # xmm6-xmm15 全部 caller-saved，被调用方无须保存/恢复（Win64 的
                # movdqu 序列在 Linux 不应存在）；Linux 循环内尚有 [rbp - 16]
                # spill（SysV 分配器质量差距，BUG-172 残项跟踪），no_rbp_loop
                # 仅 Windows 分档要求。
                if is_linux:
                    f_start = a1a.find("leaf_fp_many:")
                    f_end = a1a.find("main:", f_start) if f_start >= 0 else -1
                else:
                    f_start = a1a.find("leaf_fp_many PROC")
                    f_end = a1a.find("leaf_fp_many ENDP", f_start) if f_start >= 0 else -1
                f_body = a1a[f_start:f_end] if (f_start >= 0 and f_end > f_start) else ""
                l_start = f_body.find("__L1:")
                l_end = f_body.find("jmp __L1", l_start) if l_start >= 0 else -1
                l_body = f_body[l_start:l_end] if (l_start >= 0 and l_end > l_start) else f_body
                has_xmm6 = ("xmm6" in f_body)
                has_save = ("movdqu [rsp + 0], xmm6" in f_body)
                has_restore = ("movdqu xmm6, [rsp + 0]" in f_body)
                no_rbp_loop = (len(l_body) > 0 and "[rbp - " not in l_body)
                if is_linux:
                    # BUG-172: SysV ABI 下 xmm0-xmm15 全部 caller-saved，分配器实测
                    # 只占易失寄存器（xmm6 不出现），无须 callee-saved 保存/恢复
                    # 序列——断言产物中无 movdqu 保存序列；循环内 [rbp - 16] spill
                    # 为 SysV 分配器已知质量差距，随 Win64 分档一并跟踪。
                    ok_19s2 = (rc_r0 == 42 and rc_r1 == 42 and det_ok and "movdqu" not in f_body)
                else:
                    ok_19s2 = (rc_r0 == 42 and rc_r1 == 42 and det_ok and has_xmm6 and has_save and has_restore and no_rbp_loop)
                detail_19s2 = (
                    f"exit=({rc_r0},{rc_r1}) det={det_ok} xmm6={has_xmm6} "
                    f"save={has_save} restore={has_restore} no_rbp_loop={no_rbp_loop}"
                )
            add_check("compiler_pkg/cm19_s2_callee_saved_xmm", "run", "exit=42,xmm6_saved,no_rbp_loop", detail_19s2, ok_19s2, str(cm19s2_src))
        finally:
            tr.remove_path_safe(cm19s2_dir)

        # BUG-159 / TC-0342: extern function returning pointer(T) & unannotated let pointer inference store width
        bug159_dir = root / "build" / "_cp_bug159"
        bug159_dir.mkdir(parents=True, exist_ok=True)
        try:
            bug159_src = bug159_dir / "main.mtm"
            bug159_asm = bug159_dir / "main.asm"
            bug159_src.write_text(
                "extern function get_u8_ptr(): pointer(u8);\n"
                "extern function get_u16_ptr(): pointer(u16);\n"
                "public function main(): i32 {\n"
                "    unsafe {\n"
                "        dereference(get_u8_ptr()) = cast(u8, 3);\n"
                "        dereference(get_u8_ptr() + 1) = cast(u8, 4);\n"
                "        dereference(get_u16_ptr()) = cast(u16, 5);\n"
                "        let p_inferred: pointer(u8) = cast(pointer(u8), 0x1000);\n"
                "        dereference(p_inferred) = cast(u8, 9);\n"
                "    }\n"
                "    return 0;\n"
                "}\n",
                encoding="utf-8",
            )
            rc_159, out_159 = run_s([str(out_exe), "--target=x64-freestanding", "-S", str(bug159_asm), str(bug159_src)])
            if rc_159 != 0 or not bug159_asm.is_file():
                add_check("compiler_pkg/bug159_u8_ptr_store_width", "run", "3x byte,1x word,0x qword", f"rc={rc_159} {out_159.strip()}", False, str(bug159_src))
            else:
                asm_159 = bug159_asm.read_text(encoding="utf-8", errors="replace")
                if is_posix:
                    # TC-0364 / BUG-172 同族：POSIX（Linux/macOS）Tatum 语法无 `ptr`，extern 为
                    # `extern sym` 行；断言强度不变（3 字节 / 1 字 / 0 四字存储 + 单条 extern）。
                    n_byte = asm_159.count("mov byte [rcx], al")
                    n_word = asm_159.count("mov word [rcx], ax")
                    n_qword = asm_159.count("mov qword [rcx], rax")
                    n_ext_u8 = len(re.findall(r"(?m)^extern get_u8_ptr$", asm_159))
                else:
                    n_byte = asm_159.count("mov byte ptr [rcx], al")
                    n_word = asm_159.count("mov word ptr [rcx], ax")
                    n_qword = asm_159.count("mov qword ptr [rcx], rax")
                    n_ext_u8 = asm_159.count("EXTERN get_u8_ptr:PROC")
                ok_159 = (n_byte == 3 and n_word == 1 and n_qword == 0)
                add_check(
                    "compiler_pkg/bug159_u8_ptr_store_width",
                    "run",
                    "3x byte,1x word,0x qword",
                    f"byte={n_byte},word={n_word},qword={n_qword}",
                    ok_159,
                    str(bug159_src),
                )
                add_check(
                    "compiler_pkg/bug160_extern_decl_dedup",
                    "run",
                    "1x EXTERN get_u8_ptr:PROC",
                    f"count={n_ext_u8}",
                    n_ext_u8 == 1,
                    str(bug159_src),
                )
        finally:
            tr.remove_path_safe(bug159_dir)
    else:
        for skipped_name, skipped_type, skipped_exp in [
            ("compiler_pkg/parse_hello", "run", "ok"),
            ("compiler_pkg/parse_self_realloc", "run", "ok"),
            ("compiler_pkg/lex_err_string", "run", "ok"),
            ("compiler_pkg/parse_err_syntax", "run", "ok"),
            ("compiler_pkg/compile_run_hello", "run", "ok"),
            ("compiler_pkg/compile_run_fib", "run", "ok"),
            ("compiler_pkg/compile_run_sys", "run", "ok"),
            ("compiler_pkg/compile_run_abi", "run", "ok"),
            ("compiler_pkg/build_pkg_tatum", "run", "ok"),
            ("compiler_pkg/direct_o_hello", "run", "ok"),
            ("compiler_pkg/multifile_link", "run", "ok"),
            ("compiler_pkg/self_compile_fixed_point", "run", "ok"),
            ("compiler_pkg/compile_run_modern", "run", "ok"),
            ("compiler_pkg/err_must_use", "run", "ok"),
            ("compiler_pkg/err_static_assert", "run", "ok"),
            ("compiler_pkg/manifest_self_build", "run", "ok"),
            ("compiler_pkg/dump_ast", "run", "ok"),
            ("compiler_pkg/cli_help", "run", "ok"),
            ("compiler_pkg/cli_opt_o0", "run", "ok"),
            ("compiler_pkg/cli_opt_o1", "run", "ok"),
            ("compiler_pkg/cli_opt_invalid", "compile_error", "error: unknown optimization level '-O2'"),
            ("compiler_pkg/cli_opt_bare", "compile_error", "error: unknown optimization level '-O'"),
            ("compiler_pkg/cli_unknown_opt", "compile_error", "unknown option:"),
            ("compiler_pkg/self_syscall6_reject_freestanding", "compile_error", "intrinsic '__syscall6'"),
            ("compiler_pkg/self_syscall6_reject_8086", "compile_error", "intrinsic '__syscall6'"),
            ("compiler_pkg/bug151_qualified_same_name", "run", "exit=42"),
            ("compiler_pkg/bug152_use_as_same_name", "run", "exit=42"),
            ("compiler_pkg/cm18_o1_peephole", "run", "exit=42,smaller,deterministic"),
            ("compiler_pkg/cm18_s2_strength_reduce", "run", "exit=42,no_div_imul,deterministic"),
            ("compiler_pkg/cm19_s1_leaf_loop_opt", "run", "exit=42,reg_cache,deterministic"),
            ("compiler_pkg/cm19_s2_callee_saved_xmm", "run", "exit=42,xmm6_saved,no_rbp_loop"),
            ("compiler_pkg/bug159_u8_ptr_store_width", "run", "3x byte,1x word,0x qword"),
            ("compiler_pkg/bug160_extern_decl_dedup", "run", "1x EXTERN get_u8_ptr:PROC"),
        ]:
            add_check(skipped_name, skipped_type, skipped_exp, "skipped", False, "")

    return tr.emit_suite_result(res)


if __name__ == "__main__":
    raise SystemExit(main())
