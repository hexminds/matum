"""tests/sys_exec/test.py — migrated from tests/sys_exec/test.ps1 (TC-0181)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '0\n7\n-1\n1\n1\n8\n109\n115',
  'Name': 'sys_exec/exec_and_io',
  'File': 'tests/sys_exec/exec_and_io.mtm',
  'Type': 'run'}]


def _posix_exec_case():
    """非 Windows 宿主没有 `cmd /c`：CreateProcessA 垫片走宿主 shell
    （`shell_argv`，POSIX 为 `/bin/sh -c`），sys_exec 返回被调命令的退出码。

    夹具原文保持 Windows 形态；非 Windows 宿主生成同文副本：去掉 `cmd /c`
    前缀；对不存在程序的调用追加 `2>/dev/null`，把 shell 的 not found 诊断
    隔离出 stdout 通道；缺命令时 POSIX shell 约定的退出码为 127（精确值）。
    argc/argv 两行（1/1）与文件 I/O 三行（8/109/115）不变；用例名不变。"""
    if tr.get_host_caps()["host_os"] == "windows":
        return
    src = ROOT / "tests" / "sys_exec" / "exec_and_io.mtm"
    text = src.read_text(encoding="utf-8")
    repl = [
        ('sys_exec("cmd /c exit 0")', 'sys_exec("exit 0")'),
        ('sys_exec("cmd /c exit 7")', 'sys_exec("exit 7")'),
        ('sys_exec("non_existent_matum_tool_12345.exe")',
         'sys_exec("non_existent_matum_tool_12345.exe 2>/dev/null")'),
    ]
    for old, new in repl:
        if old not in text:
            raise SystemExit(f"exec_and_io.mtm 缺少夹具语句 {old!r}，无法生成宿主副本")
        text = text.replace(old, new)
    dst_dir = ROOT / "tests" / "_test_tmp" / "sys_exec"
    dst_dir.mkdir(parents=True, exist_ok=True)
    dst = dst_dir / "exec_and_io.mtm"
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    for case in TEST_CASES:
        if case["Name"] == "sys_exec/exec_and_io":
            case["File"] = str(dst)
            case["ExpectOutput"] = '0\n7\n127\n1\n1\n8\n109\n115'


def _windows_exec_case():
    """Windows 下 `sys_exec_ptr` 经 `__sys_spawn_shell`（`cmd.exe /d /s /c`）
    执行（docs/06-low-level-design.md §8 / TC-0215 / TC-0231）。

    夹具原文保持不带重定向的形态；Windows 宿主生成同文副本：对不存在程序
    的调用追加 `2>nul`，把 cmd.exe 的 not recognized 诊断隔离出 stderr/stdout
    通道；缺命令时 cmd.exe 的退出码为 1（精确值）。"""
    if tr.get_host_caps()["host_os"] != "windows":
        return
    src = ROOT / "tests" / "sys_exec" / "exec_and_io.mtm"
    text = src.read_text(encoding="utf-8")
    old = 'sys_exec("non_existent_matum_tool_12345.exe")'
    new = 'sys_exec("non_existent_matum_tool_12345.exe 2>nul")'
    if old not in text:
        raise SystemExit(f"exec_and_io.mtm 缺少夹具语句 {old!r}，无法生成宿主副本")
    text = text.replace(old, new)
    dst_dir = ROOT / "tests" / "_test_tmp" / "sys_exec"
    dst_dir.mkdir(parents=True, exist_ok=True)
    dst = dst_dir / "exec_and_io.mtm"
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    for case in TEST_CASES:
        if case["Name"] == "sys_exec/exec_and_io":
            case["File"] = str(dst)
            case["ExpectOutput"] = '0\n7\n1\n1\n1\n8\n109\n115'


_posix_exec_case()
_windows_exec_case()

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='System Primitives (CLI / File / Exec)'))
