#!/usr/bin/env python3
"""tests/std_sys/test.py — ADR-0055 S1 / TC-0211 + TC-0212 std.sys contract suite.

生成夹具副本（把 @WORKDIR@ 替换为本进程独占的相对临时目录）后通过
test_runner 逐条编译并运行；同一套断言在 C11 与 L2 双前端下均执行
（由 tools/test.py 的 --compiler 决定）。

TC-0212 增补：先编译辅助子进程夹具 sys_child.mtm，把其路径替换进
父夹具（@CHILD@ / @CHILDQ@），覆盖进程参数、spawn/pipeline/wait/
terminate/pipe/std_handle/cwd/env 继承与入口校验错误路径；sys_proc_args
由本脚本直接传入固定 argv 运行。运行结束额外在宿主侧校验 UTF-8 文件
字节、目录清理结果与子夹具编译结果。
"""
from __future__ import annotations

import os
import sys
from pathlib import Path

SUITE_DIR = Path(__file__).resolve().parent
ROOT = SUITE_DIR.parent.parent
SCRIPTS_DIR = ROOT / "tests" / "scripts"
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

import test_runner as tr  # noqa: E402

PID = os.getpid()
WORK_REL = f"tests/_test_tmp/std_sys-{PID}/data"
GEN_REL = f"tests/_test_tmp/std_sys-{PID}/src"
WORK_DIR = ROOT / WORK_REL
GEN_DIR = ROOT / GEN_REL

CAPS = tr.get_host_caps()
EXE_EXT = str(CAPS["exe_ext"])

# 长路径/长变量名占位：1100 字节，超过 std.sys 1024 字节文本缓冲上限
LONG_TOKEN = "x" * 1100

# TC-0212：sys_proc_args 的固定 argv（含中文、空格、引号、反斜杠）
PROC_ARGS = ["你好", "a b", 'q"uote', "back\\slash"]

FIXTURES: list[tuple[str, str, list[str]]] = [
    (
        "sys_errno",
        "sys_errno.mtm",
        [
            "0", "1", "2", "3", "4", "5", "6", "7", "8",
            "0", "1", "2", "3",
            "101", "0", "1", "1", "1",
            "105", "105", "105", "5", "101", "1",
        ],
    ),
    (
        "sys_file_utf8",
        "sys_file_utf8.mtm",
        [
            "1", "13", "0", "1",
            "13", "228", "44", "33", "1577", "0", "0",
            "3", "0",
            "3", "97", "99", "0",
            "1", "3", "98", "0",
        ],
    ),
    (
        "sys_dirs",
        "sys_dirs.mtm",
        [
            "0", "1", "2", "1",
            "2", "0", "4",
            "0", "0", "1",
            "2", "1145", "0",
            "0", "0", "0", "0",
            "0", "0", "0", "1", "0",
            "1", "1",
        ],
    ),
    (
        "sys_env",
        "sys_env.mtm",
        [
            "0", "9", "104", "45", "229", "128", "188",
            "9", "105", "105", "101",
            "0", "3", "12122",
            "6", "6", "106", "5",
        ],
    ),
    (
        "sys_time",
        "sys_time.mtm",
        ["1", "1", "0", "1", "1", "0", "5", "5"],
    ),
    (
        "sys_bad_utf8",
        "sys_bad_utf8.mtm",
        ["106", "106", "6", "6", "6", "6", "106", "6", "105", "105", "5"],
    ),
    (
        # TC-0215：旧 Win32 兼容面垫片化（argv 缓冲不足由截断改为 -1）
        "sys_legacy_shim",
        "sys_legacy_shim.mtm",
        [
            "1", "1", "1", "-1", "-1",
            "1", "1", "6", "1", "6", "108", "121",
            "-1", "1", "-1",
        ],
    ),
    (
        # TC-0223：process_id 与 path_kind / *_cstr 边界
        "sys_meta",
        "sys_meta.mtm",
        ["1", "2", "0", "0", "0", "1", "0", "0", "106", "-6", "-6"],
    ),
    (
        # TC-0226：目录枚举原语（含 UTF-8 文件名与子目录、跳过 . 与 ..、边界）
        "sys_dir_enum",
        "sys_dir_enum.mtm",
        ["0", "0", "0", "0", "1", "3", "2", "1", "0", "-2", "-6", "-6", "-6", "0", "0", "0", "0"],
    ),
    (
        # TC-0227：file_copy_cstr 与 spawn_cmdline_cstr 边界测试
        "sys_copy_spawn",
        "sys_copy_spawn.mtm",
        ["0", "6", "6", "6", "1", "-2", "-6", "5", "5"],
    ),
]


def byte_lines(text: str) -> list[str]:
    """dump_bytes 的期望：UTF-8 字节长度 + 逐字节十进制值。"""
    data = text.encode("utf-8")
    return [str(len(data))] + [str(b) for b in data]


def expected_spawn_lines() -> list[str]:
    """sys_proc_spawn.mtm 的期望输出（按夹具各 section 顺序手工推导）。"""
    lines: list[str] = []
    # A. spawn_argv + echo：子进程把 4 个参数逐行回显到文件
    lines += ["0", "0", "0"]
    lines += byte_lines("你好\na b\nq\"uote\nback\\slash\n")
    # B. child exit 42
    lines += ["0", "42", "0"]
    # C. spawn_shell echo
    lines += ["0", "0", "0"]
    lines += byte_lines("shell-out\n")
    # D. spawn_shell exit 7
    lines += ["0", "7", "0"]
    # E. pipe_create + 子进程 stdout -> 管道写端
    lines += ["0", "0", "0", "0", "0"]
    lines += byte_lines("pipe-ok\n")
    # F. terminate_process；POSIX 为 SIGKILL -> 128+9，Windows 为 TerminateProcess(..., 1) -> 1
    term_code = "1" if CAPS["host_os"] == "windows" else "137"
    lines += ["0", "0", term_code, "0"]
    # G. env_set 后子进程继承
    lines += ["0", "0", "0", "0"]
    lines += byte_lines("子进程-env\n")
    # H. stdin 重定向：子进程输出字节数 7 与字节和 670
    lines += ["0", "0", "0", "0"]
    lines += byte_lines("7\n670\n")
    # I. stdout/stderr 分离 + IO_NULL 丢弃
    lines += ["0", "0", "0"]
    lines += byte_lines("child-out\n")
    lines += byte_lines("child-err\n")
    lines += ["0", "0", "0"]
    # J. cwd 指定（marker 存在 -> 1）与 null 继承（ROOT 下无 marker -> 0）
    lines += ["0", "0", "0", "0"]
    lines += byte_lines("1\n")
    lines += ["0", "0", "0"]
    lines += byte_lines("0\n")
    # K. 入口校验：INVALID_ARGUMENT=5 / INVALID_ENCODING=6
    lines += ["5", "5", "5", "5", "5", "5", "6", "6", "6", "6", "5", "6"]
    # L. std_handle(OUT) 原始写出 "std-handle\n"（11 字节）后打印 1
    lines += ["std-handle", "1"]
    return lines


def expected_args_lines() -> list[str]:
    """sys_proc_args.mtm 的期望输出。"""
    lines: list[str] = []
    lines.append(str(1 + len(PROC_ARGS)))  # arg_count 含 argv[0]
    lines.append("1")                      # argv[0] 非空
    lines.append("1")                      # argv[0] 两次读取一致
    for a in PROC_ARGS:
        lines += byte_lines(a)
    # 错误路径（rcode_present = -1 - SysError 序号）：-6=INVALID_ARGUMENT
    lines += ["-6", "-6", "-6", "-6", "6", "-6", "-6"]
    return lines


def prepare_fixture(src_name: str, extra: dict[str, str] | None = None) -> Path:
    text = (SUITE_DIR / src_name).read_text(encoding="utf-8")
    text = text.replace("@WORKDIR@", WORK_REL)
    text = text.replace("@LONGPATH@", LONG_TOKEN)
    for key, value in (extra or {}).items():
        text = text.replace(key, value)
    dst = GEN_DIR / src_name
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    return dst


def compile_child(comp: str) -> tuple[Path, bool, str]:
    child_src = SUITE_DIR / "sys_child.mtm"
    child_exe = GEN_DIR / f"sys_child{EXE_EXT}"
    cmd = [comp, "-o", str(child_exe), str(child_src)]
    rc, out, err, timed_out = tr.run_cmd(cmd, cwd=ROOT, timeout=180)
    ok = (rc == 0 and not timed_out and child_exe.is_file())
    detail = f"rc={rc} timed_out={timed_out} " + tr._norm_nl(out + err).strip()[:400]
    return child_exe, ok, detail


def run_argv_case(res: dict, name: str, src_path: Path, args: list[str],
                  expected_lines: list[str]) -> None:
    comp = tr.resolve_compiler("", ROOT)
    exe = GEN_DIR / f"{src_path.stem}{EXE_EXT}"
    cmd = [comp, "-o", str(exe), str(src_path)]
    rc, out, err, timed_out = tr.run_cmd(cmd, cwd=ROOT, timeout=180)
    if rc != 0 or timed_out or not exe.is_file():
        actual = f"compile failed rc={rc} timed_out={timed_out}: " + tr._norm_nl(out + err).strip()[:400]
        tr.add_custom_result(res, name, "run", "exit=0", actual, False,
                             command=" ".join(cmd), output=actual)
        return
    run_args = [str(exe.resolve()), *args]
    rc2, out2, err2, timed2 = tr.run_cmd(run_args, cwd=ROOT, timeout=60)
    actual = tr._norm_nl(out2).strip()
    expected = "\n".join(expected_lines)
    ok = (rc2 == 0 and not timed2 and actual == expected.strip())
    actual_desc = actual if ok else f"exit={rc2} timed_out={timed2} | {actual}"
    tr.add_custom_result(
        res,
        name,
        "run",
        expected.replace("\n", "\\n"),
        actual_desc.replace("\n", "\\n"),
        ok,
        command=" ".join(run_args),
        output=tr._norm_nl(err2).strip()[:400],
    )


def main() -> int:
    WORK_DIR.mkdir(parents=True, exist_ok=True)
    GEN_DIR.mkdir(parents=True, exist_ok=True)
    comp = tr.resolve_compiler("", ROOT)
    try:
        # 子进程夹具先行编译，供父夹具替换 @CHILD@ / @CHILDQ@
        child_exe, child_ok, child_detail = compile_child(comp)
        child_lit = child_exe.resolve().as_posix()
        child_q = '\\"' + child_lit + '\\"'

        cases: list[dict] = []
        for name, src_name, expect_lines in FIXTURES:
            gen_path = prepare_fixture(src_name)
            cases.append({
                "Name": f"std_sys/{name}",
                "Type": "run",
                "File": gen_path.relative_to(ROOT).as_posix(),
                "ExpectOutput": "\n".join(expect_lines),
            })

        spawn_path = prepare_fixture("sys_proc_spawn.mtm", {
            "@CHILD@": child_lit,
            "@CHILDQ@": child_q,
        })
        cases.append({
            "Name": "std_sys/sys_proc_spawn",
            "Type": "run",
            "File": spawn_path.relative_to(ROOT).as_posix(),
            "ExpectOutput": "\n".join(expected_spawn_lines()),
        })

        exit_path = prepare_fixture("sys_proc_exit.mtm")
        cases.append({
            "Name": "std_sys/sys_proc_exit",
            "Type": "run",
            "File": exit_path.relative_to(ROOT).as_posix(),
            "ExpectOutput": "exit-before",
            "ExpectExit": 42,
        })

        term_code = "1" if CAPS["host_os"] == "windows" else "137"
        timeout_path = prepare_fixture("sys_timeout.mtm", {
            "@CHILD@": child_lit,
        })
        timeout_expect = [
            "-105", "-105", "-105",
            "0", "-109", "-109",
            "2", "2", "111", "107",
            "0", "0", "0",
            "5", "5",
            "0", "9", "0", "0", term_code, "0",
            "0", "0", "23", "0",
        ]
        cases.append({
            "Name": "std_sys/sys_timeout",
            "Type": "run",
            "File": timeout_path.relative_to(ROOT).as_posix(),
            "ExpectOutput": "\n".join(timeout_expect),
        })

        args_path = prepare_fixture("sys_proc_args.mtm")

        res = tr.invoke_test_cases(
            cases,
            category="std.sys 平台原语（ADR-0055 S1）",
        )

        # 宿主侧校验 0：子进程夹具编译结果
        tr.add_custom_result(
            res,
            "std_sys/verify_child_compiled",
            "run",
            "exit=0",
            "exit=0" if child_ok else child_detail,
            child_ok,
            command=f"{comp} -o {child_exe.relative_to(ROOT).as_posix()} tests/std_sys/sys_child.mtm",
            output="" if child_ok else child_detail,
        )

        # 进程参数：需固定 argv，单独编译运行
        run_argv_case(res, "std_sys/sys_proc_args", args_path, PROC_ARGS,
                      expected_args_lines())

        # 宿主侧校验 1：中文路径文件最终内容为截断重写后的 "abc"（3 字节）
        utf8_file = WORK_DIR / "数据_中文.txt"
        try:
            got = utf8_file.read_bytes()
            expect = b"abc"
            ok = got == expect
            actual = f"bytes={got.hex()} expecting={expect.hex()}"
        except OSError as exc:
            ok = False
            actual = f"read failed: {exc}"
        tr.add_custom_result(
            res,
            "std_sys/verify_utf8_file_bytes",
            "run",
            "bytes=616263",
            actual,
            ok,
            command=f"read {utf8_file.relative_to(ROOT).as_posix()}",
        )

        # 宿主侧校验 2：目录用例清理干净（临时目录/中文目录均不残留）
        leftovers = [
            rel
            for rel in ("d1", "d1/b.txt", "目录甲", "目录乙", "no_parent")
            if (WORK_DIR / rel).exists()
        ]
        tr.add_custom_result(
            res,
            "std_sys/verify_dirs_cleaned",
            "run",
            "no leftovers",
            "leftovers=" + (",".join(leftovers) if leftovers else "none"),
            not leftovers,
            command=f"check {WORK_DIR.relative_to(ROOT).as_posix()}",
        )

        return tr.emit_suite_result(res)
    finally:
        tr.remove_path_safe(ROOT / f"tests/_test_tmp/std_sys-{PID}", recurse=True)


if __name__ == "__main__":
    raise SystemExit(main())
