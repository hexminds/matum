#!/usr/bin/env python3
"""tests/std_sys/test.py — ADR-0055 S1 / TC-0211 std.sys contract suite.

生成夹具副本（把 @WORKDIR@ 替换为本进程独占的相对临时目录）后通过
test_runner 逐条编译并运行；同一套断言在 C11 与 L2 双前端下均执行
（由 tools/test.py 的 --compiler 决定）。运行结束额外在宿主侧校验
UTF-8 文件字节与目录清理结果。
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

# 长路径/长变量名占位：1100 字节，超过 std.sys 1024 字节文本缓冲上限
LONG_TOKEN = "x" * 1100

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
]


def prepare_fixture(src_name: str) -> Path:
    text = (SUITE_DIR / src_name).read_text(encoding="utf-8")
    text = text.replace("@WORKDIR@", WORK_REL)
    text = text.replace("@LONGPATH@", LONG_TOKEN)
    dst = GEN_DIR / src_name
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    return dst


def main() -> int:
    WORK_DIR.mkdir(parents=True, exist_ok=True)
    GEN_DIR.mkdir(parents=True, exist_ok=True)
    try:
        cases: list[dict] = []
        for name, src_name, expect_lines in FIXTURES:
            gen_path = prepare_fixture(src_name)
            cases.append({
                "Name": f"std_sys/{name}",
                "Type": "run",
                "File": gen_path.relative_to(ROOT).as_posix(),
                "ExpectOutput": "\n".join(expect_lines),
            })

        res = tr.invoke_test_cases(
            cases,
            category="std.sys 平台原语（ADR-0055 S1）",
        )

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
