"""Bochs 能力探测（ADR-0054 / MAC-05）。

不同 Bochs 版本/构建的配置方言与启动行为不同：
- Bochs 3.1 接受 `port_e9_hack: enabled=1, all_rings=1`；Bochs 2.7（Homebrew）只接受
  `port_e9_hack: enabled=1`，带 `all_rings` 会报 `wrong # args` 并直接退出。
- 调试器构建（`bochs --help` 列出 `-rc <file>`）在 `-q -f <cfg>` 下仍停在 `<bochs:N>`
  提示符，不喂继续命令就因 stdin EOF 退出，客户机代码根本不执行；非调试构建不接受 `-rc`。

本模块在运行时探测上述能力（不按版本号硬编码），供 `tests/rom8086` 与 `tests/x64_os`
生成最小可解析配置并决定是否追加 `-rc` 继续脚本。
"""
from __future__ import annotations

import os
import re
import subprocess
import tempfile

E9_CANDIDATES = (
    ("all_rings", "port_e9_hack: enabled=1, all_rings=1"),
    ("minimal", "port_e9_hack: enabled=1"),
)

# Windows 版 Bochs 3.1 的 ask/fatal/warn 三种日志动作都会弹模态对话框
# （ask=询问框、fatal=PANIC 框、warn=默认消息框），CREATE_NO_WINDOW/SW_HIDE
# 管不到 MessageBox；测试配置统一只用 report/ignore（BUG-089）。
# Bochs 2.7（macOS/Linux Homebrew）不认识 `warn:` 指令（报 directive 'warn'
# not understood 并 exit 1，BUG-092），故非 Windows 端不写该行；Windows 端配置
# 保持与 TC-0207 逐字节一致。
if os.name == "nt":
    SAFE_LOG_LINES = (
        "panic: action=report",
        "error: action=report",
        "warn: action=ignore",
        "info: action=ignore",
        "debug: action=ignore",
    )
else:
    SAFE_LOG_LINES = (
        "panic: action=report",
        "error: action=report",
        "info: action=ignore",
        "debug: action=ignore",
    )

PROBE_STOP_DIRECTIVE = "matum_bochs_probe_stop: 1"

_CACHE: dict[str, dict] = {}


def build_probe_bochsrc(e9_line: str) -> str:
    """生成能力探测配置：候选行后放非法指令让配置解析期立即退出，不触发 panic 弹窗。"""
    return (
        "\n".join(SAFE_LOG_LINES)
        + "\n"
        + "memory: guest=16, host=32\n"
        + f"{e9_line}\n"
        + f"{PROBE_STOP_DIRECTIVE}\n"
        + "display_library: nogui\n"
    )


def _no_window_kwargs() -> dict:
    """Prevent Bochs from flashing console/GUI windows or stealing focus on Windows."""
    if os.name != "nt":
        return {}
    si = subprocess.STARTUPINFO()
    si.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    si.wShowWindow = subprocess.SW_HIDE
    return {
        "startupinfo": si,
        "creationflags": getattr(subprocess, "CREATE_NO_WINDOW", 0x08000000),
    }


def _run_capture(cmd: list[str], timeout: float,
                 cwd: str | None = None) -> tuple[int | None, str]:
    """Run `cmd`; rc is None when the process could not be started at all."""
    try:
        proc = subprocess.run(
            cmd,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=timeout,
            cwd=cwd,
            **_no_window_kwargs(),
        )
        out = proc.stdout or b""
        return proc.returncode, out.decode("utf-8", "replace")
    except subprocess.TimeoutExpired as exc:
        out = exc.stdout or b""
        if isinstance(out, bytes):
            out = out.decode("utf-8", "replace")
        return -9, out
    except OSError as exc:
        return None, str(exc)


def _probe_e9_dialect(bochs: str) -> tuple[str | None, str]:
    """Return (e9_line or None, dialect name) accepted by this Bochs config parser.

    不能用不存在的 ROM 制造 panic 来让 Bochs 提前退出：Windows 版 Bochs 的
    `panic: action=ask`（默认）与 `action=fatal` 都会弹模态 PANIC 对话框并
    阻塞，`CREATE_NO_WINDOW`/`SW_HIDE` 管不到 MessageBox（BUG-085 回归）。
    这里改为：在候选 `port_e9_hack` 行之后放一条故意非法的指令，让配置解析
    期直接报错退出（实测 rc=1、约 0.08 秒、无任何窗口），再用输出里是否出现
    `port_e9_hack directive` 判断候选方言是否被接受。
    """
    with tempfile.TemporaryDirectory(prefix="matum_bochs_probe_") as tmp:
        cfg = os.path.join(tmp, "probe.bochsrc")
        for name, line in E9_CANDIDATES:
            with open(cfg, "w", encoding="ascii", newline="\n") as f:
                f.write(build_probe_bochsrc(line))
            rc, out = _run_capture([bochs, "-q", "-f", cfg], timeout=8.0, cwd=tmp)
            if rc is None:
                return None, "unavailable"
            if "port_e9_hack directive" not in out:
                return line, name
    return None, "none"


def _probe_needs_continue_rc(bochs: str) -> bool:
    """Debugger builds list `-rc filename` in --help and stop at the debugger prompt."""
    rc, out = _run_capture([bochs, "--help"], timeout=8.0)
    if rc is None:
        return False
    return re.search(r"(?m)^\s*-rc\s+\S+", out) is not None


def get_bochs_rom_dir(bochs: str) -> str:
    """Locate the directory holding Bochs BIOS/VGA ROMs.

    Windows installs keep ROMs next to bochs.exe (`dirname(bochs)` first, unchanged
    priority); Homebrew/macOS installs keep them under `<prefix>/share/bochs`.
    Falls back to `dirname(bochs)` when none of the candidates has the BIOS file.
    """
    if not bochs:
        return ""
    base = os.path.dirname(bochs)
    abspath = os.path.abspath(bochs)
    prefix = os.path.dirname(os.path.dirname(abspath))
    candidates = [
        base,
        os.path.join(prefix, "share", "bochs"),
        "/usr/local/share/bochs",
        "/opt/homebrew/share/bochs",
    ]
    for cand in candidates:
        if os.path.isfile(os.path.join(cand, "BIOS-bochs-latest")):
            return cand
    return base


def get_bochs_caps(bochs: str) -> dict:
    """Probe and cache Bochs capabilities for `bochs` executable path.

    Returns {"e9_line": str|None, "e9_dialect": str, "needs_continue_rc": bool}.
    """
    if not bochs:
        return {"e9_line": None, "e9_dialect": "none", "needs_continue_rc": False}
    key = os.path.realpath(bochs)
    cached = _CACHE.get(key)
    if cached is not None:
        return dict(cached)
    e9_line, dialect = _probe_e9_dialect(bochs)
    caps = {
        "e9_line": e9_line,
        "e9_dialect": dialect,
        "needs_continue_rc": _probe_needs_continue_rc(bochs),
    }
    _CACHE[key] = caps
    return dict(caps)
