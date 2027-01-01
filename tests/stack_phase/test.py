"""tests/stack_phase/test.py — migrated from tests/stack_phase/test.ps1 (TC-0181)."""
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '2\n8\n8\n16\n8\n8\n8\n1\n8\n1\n8\n1\n8\n42\n8\n1\n8\n6\n8\n1\n2\n8',
  'Name': 'stack_phase/stack_phase',
  'File': 'tests/stack_phase/stack_phase.mtm',
  'Type': 'run'}]


def _host_stack_phase_case():
    """probe_rsp 的首参寄存器按宿主默认 ABI（Win64 `rcx` / SysV `rdi`）。

    夹具原文保持 Win64 形态；非 Win64 宿主把探针存储指令的寄存器替换为
    `arg_regs_int[0]`，生成同文副本到 tests/_test_tmp/stack_phase/ 后运行；
    用例名与 ExpectOutput 不变。"""
    # TC-0365 / CM-12 S2：linux-x64 上 L2 默认 ABI 已翻转为 SysV（rdi），与 C11 一致；
    # Windows 宿主两侧仍为 Win64（rcx）；macOS 的 L2 翻转在 S2b 后续卡，仍为 Win64。
    compiler = os.environ.get("MATUM_COMPILER", "")
    is_l2 = tr.is_self_hosted_compiler(compiler)
    caps = tr.get_host_caps()
    arg0 = "rcx" if (is_l2 and caps["host_os"] != "linux") else caps["arg_regs_int"][0]
    if arg0 == "rcx":
        return
    src = ROOT / "tests" / "stack_phase" / "stack_phase.mtm"
    text = src.read_text(encoding="utf-8")
    needle = "mov dword [rcx], eax"
    if needle not in text:
        raise SystemExit(f"stack_phase.mtm 缺少探针指令 {needle!r}，无法生成宿主副本")
    dst_dir = ROOT / "tests" / "_test_tmp" / "stack_phase"
    dst_dir.mkdir(parents=True, exist_ok=True)
    dst = dst_dir / "stack_phase.mtm"
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(text.replace(needle, f"mov dword [{arg0}], eax"))
    for case in TEST_CASES:
        if case["Name"] == "stack_phase/stack_phase":
            case["File"] = str(dst)


_host_stack_phase_case()

if __name__ == "__main__":
    tr.emit_suite_result(tr.invoke_test_cases(TEST_CASES, category='Stack Phase'))
