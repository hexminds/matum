"""tests/outpath/test.py — build output path length diagnostics (TC-0149 / TC-0150 / TC-0151)."""
import os
import re
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    if re.search(r"l2_stage3", comp, re.IGNORECASE):
        print("  [SKIP] outpath (C11 driver-only: l2_stage3 skipped)")
        tr.emit_suite_result({"Passed": 0, "Failed": 0, "Total": 0, "Results": []})

    test_cases = [
        {"Name": "outpath/o_output_path_too_long", "File": "tests/basics/HelloWorld.mtm", "Type": "compile_error", "CompilerArgs": ["-S", "-o", "o" * 2048], "ExpectErrors": "-o: error: output file path is too long (2048 bytes, limit 2047 bytes)"},
        {"Name": "outpath/c_asm_path_too_long", "File": "tests/basics/HelloWorld.mtm", "Type": "compile_error", "CompilerArgs": ["-S", "-c", "c" * 2048], "ExpectErrors": "-c: error: assembly file path is too long (2048 bytes, limit 2047 bytes)"},
        {"Name": "outpath/c_asm_path_at_limit_write_fails", "File": "tests/basics/HelloWorld.mtm", "Type": "compile_error", "CompilerArgs": ["-S", "-c", "a" * 2047], "ExpectErrors": "error: failed to write assembly file"},
    ]
    res = tr.invoke_test_cases(test_cases, compiler=comp, category="Build Output Paths")

    def run_outpath_case(name: str, cli_args: list[str], expect_frags: list[str], reject_frags: list[str] | None = None) -> None:
        reject_frags = reject_frags or []
        t0 = time.perf_counter()
        rc, out, _, _ = tr.run_cmd([comp, *cli_args], cwd=ROOT)
        dur = int((time.perf_counter() - t0) * 1000)
        actual = out.replace("\r\n", "\n").strip()
        ok = rc != 0 and all(f in actual for f in expect_frags) and all(f not in actual for f in reject_frags)
        exp_txt = " + ".join(expect_frags)
        if reject_frags:
            exp_txt += f" (reject: {', '.join(reject_frags)})"
        tr.add_custom_result(res, name, "compile_error", exp_txt, f"exit={rc}; {actual}", ok,
                             command="matumc " + " ".join(cli_args), output=actual, duration_ms=dur)

    # 默认汇编产物后缀随宿主平台变化：Windows 为 .asm（4 字节），POSIX 为 .s（2 字节）。
    is_win = os.name == "nt"
    asm_ext_len = 4 if is_win else 2

    run_outpath_case("outpath/default_asm_path_too_long", ["-S", "x" * (2048 - asm_ext_len)],
                     ["error: assembly file path is too long (2048 bytes, limit 2047 bytes)"])
    run_outpath_case("outpath/default_asm_path_at_limit_not_too_long", ["-S", "y" * (2047 - asm_ext_len)],
                     ["error: cannot open file"], reject_frags=["is too long"])
    run_outpath_case("outpath/default_kex_path_too_long", ["--target=x64-freestanding", "--format=kex", ("k" * 2043) + ".mtm"],
                     ["error: KEX image path is too long (2051 bytes, limit 2047 bytes)"])

    pkg_manifest = str(ROOT / "tests/multimod/pkg_ok/matum.toml")
    dummy_out = str(ROOT / "build/_outpath_dummy.exe")
    run_outpath_case("outpath/package_interface_path_too_long", ["--manifest", pkg_manifest, "-c", ("d" * 2039) + "/out.asm", "-o", dummy_out],
                     ["-c: error: interface file path is too long (2048 bytes, limit 2047 bytes)"])
    run_outpath_case("outpath/package_output_path_too_long", ["--manifest", pkg_manifest, "-o", ("e" * 2039) + "/out.exe"],
                     ["-o: error: interface file path is too long (2048 bytes, limit 2047 bytes)"])
    # 边界：pkg_ok 最长单元名 core_mod（8 字节）的接口路径为 out_dir + 1 + 8 + 5；
    # out_dir 取 2033 时恰好 2047 字节（上限内），不得再报 too long，构建应进入写文件阶段失败。
    run_outpath_case("outpath/package_interface_path_at_limit_not_too_long",
                     ["--manifest", pkg_manifest, "-c", ("f" * 2033) + "/out.asm", "-o", dummy_out],
                     ["error: failed to write interface file"], reject_frags=["is too long"])

    exe_need = 2048 + (4 if is_win else 0)
    run_outpath_case("outpath/tc0150_default_exe_path_too_long", ["-c", "tc0150_no_write.asm", "x" * 2048],
                     [f"error: output file path is too long ({exe_need} bytes, limit 2047 bytes)"])

    hello = str(ROOT / "tests/basics/HelloWorld.mtm")
    if is_win:
        run_outpath_case("outpath/tc0150_masm_workdir_path_too_long",
                         ["-c", str(ROOT / "build/_outpath_tc0150_dummy.asm"), "-o", ("d" * 2038) + "/out.exe", hello],
                         ["error: temporary MASM working directory path is too long ("])

    short_asm = str(ROOT / "build/_outpath_tc0151_short.asm")
    long_dir300 = "w" * 300
    hint_tail = "; Windows cannot open paths over 260 characters unless long-path support is enabled (LongPathsEnabled); enable it or use a shorter path"

    run_outpath_case("outpath/tc0151_input_open_fail_hint", ["-S", "-c", short_asm, "p" * 300],
                     ["error: cannot open file", "hint: path is 300 bytes" + hint_tail])
    run_outpath_case("outpath/tc0151_assembly_write_fail_hint", ["-S", "-c", long_dir300 + "/out.asm", hello],
                     ["error: failed to write assembly file", "hint: path is 308 bytes" + hint_tail])
    run_outpath_case("outpath/tc0151_package_interface_write_fail_hint", ["--manifest", pkg_manifest, "-c", long_dir300 + "/out.asm", "-o", long_dir300 + "/out.exe"],
                     ["error: failed to write interface file", "hint: path is 309 bytes" + hint_tail])
    run_outpath_case("outpath/tc0151_config_read_fail_hint", ["--config", ("j" * 300) + ".json", "-S", "-c", short_asm, hello],
                     ["error: cannot read config file", "hint: path is 305 bytes" + hint_tail])
    run_outpath_case("outpath/tc0151_link_output_fail_hint", ["-c", str(ROOT / "build/_outpath_tc0151_dummy.asm"), "-o", long_dir300 + "/out.exe", hello],
                     ["error: compilation failed", "hint: path is 308 bytes" + hint_tail])
    run_outpath_case("outpath/tc0151_short_path_failure_no_hint", ["-S", "-c", "zz_no_such_dir_tc0151/out.asm", hello],
                     ["error: failed to write assembly file"], reject_frags=["hint:"])

    tr.emit_suite_result(res)
