---
card_id: TC-0207
title: Eliminate Windows Bochs modal dialog popups in capability probe and test configs (BUG-089)
level: L1
status: Done
owner: funnyddq
created: 2026-12-28
completed: 2026-12-28
related_adr: []
related_task: [BUG-089]
---

# TC-0207 Windows Bochs 能力探测与测试配置彻底消除模态弹窗（BUG-089）

## Goal

修复用户反复反馈的「Bochs 反复弹窗」：Windows 版 Bochs 3.1 的 `ask`/`fatal`/`warn` 日志动作都会弹模态对话框，而 `tests/scripts/bochs_caps.py` 的能力探测故意用不存在的 ROM 触发 panic（BUG-085 把默认 `ask` 改成 `fatal` 后仍弹 `PANIC` 框并阻塞 8 秒），导致 `rom8086`/`x64_os` 每轮测试启动时各弹一个 `PANIC` 框；同时三处 bochsrc 均未配置 `warn: action=ignore`，x64_os 的日志动作还写在配置末尾，`mbr.asm`/`loader.asm` 的 `.halt` 仍保留 `cli; hlt`。

## 依据

- 实测窗口监控：`python tools/test.py -c rom8086,x64_os` 期间抓到 2 个 `bochs.exe` 可见窗口（class `#32770`，标题 `PANIC`，+2.09s/+2.19s），套件仍 32/32 PASS 但 Wall 10.1s。
- 手工复现：`panic: action=fatal` + 不存在 romimage 的探测配置会弹 `PANIC` 框并阻塞；`panic: action=report` 不弹框；`panic: action=ignore` 不支持（rc=1）。
- Bochs 3.1 文档 §4.3.26：`warn` 默认动作是 `warn`（弹消息框）。

## 变更级别与理由

L1：仅测试基础设施脚本与夹具（`tests/`），不改编译器、IR、CLI 或公开契约。

## 允许改动的文件

- `tests/scripts/bochs_caps.py`
- `tests/rom8086/test.py`
- `tests/x64_os/test.py`
- `tests/x64_os/boot/mbr.asm`
- `tests/x64_os/boot/loader.asm`
- `docs/09-operations.md`（0.26 → 0.27，§4 坑表补 BUG-089 行）
- `.ai/bug-log.md`（BUG-085 补注 + 新增 BUG-089）
- `.ai/handoff-practices.md`
- `.ai/task-cards/TC-0207-bug089-bochs-modal-popups.md`
- `.ai/sessions/SESSION-20261228-17.md`

## 设计方案（五要素）

1. **改动点与文件**：
   - `tests/scripts/bochs_caps.py`：新增 `SAFE_LOG_LINES` 常量与 `build_probe_bochsrc()`；探测配置不再引用 ROM，改为在候选 `port_e9_hack` 行后放非法指令让配置解析期报错退出。
   - `tests/rom8086/test.py`：抽出 `build_bochsrc_lines()` 并复用 `SAFE_LOG_LINES`；新增 `rom8086/bochs_guard` 回归守卫用例。
   - `tests/x64_os/test.py`：生成 bochsrc 时复用 `SAFE_LOG_LINES` 并把日志动作置于文件顶部。
   - `tests/x64_os/boot/mbr.asm`、`loader.asm`：`.halt`/`.halt64` 的 `cli; hlt` 按 BUG-018 先例用等长 `nop` 替换。
2. **技术取向**：共享常量统一三处配置的日志动作（`panic/error: report`、`warn/info/debug: ignore`），禁用 `action=fatal/ask/warn`；探测用配置解析期错误快速失败，不再制造 ROM panic。
3. **兼容性与影响面**：POSIX 行为不变（仍探测方言、返回 `all_rings`/`minimal`）；Windows 探测从 8 秒超时变为约 0.06 秒且不弹窗；`rom8086` 用例数 16 → 17；`mbr.asm`/`loader.asm` 仅 1 字节等长替换，布局不变。
4. **被否决方案与理由**：
   - 继续用 `panic: action=fatal`：Windows 上仍弹 `PANIC` 模态框并阻塞，等于没修。
   - 只靠 `CREATE_NO_WINDOW`/`SW_HIDE`：只能隐藏控制台与初始窗口，管不到 Bochs 自己创建的 MessageBox。
5. **验证方式与期望值来源**：`bochs_caps.get_bochs_caps` 耗时 < 3s 且返回非空方言；窗口监控无 Bochs `PANIC`/`WARNING` 窗口；`rom8086` 17/17、`x64_os` 16/16；全量 `python tools/verify.py` 全绿。

## 测试计划

- 新增 `tests/rom8086/test.py` 用例 `rom8086/bochs_guard`：断言探测配置与 rom8086 配置不含 `action=fatal/ask/warn`、探测配置不含 `romimage:`、含解析期退出哨兵、新鲜探测耗时 < 3s 且得到方言。
- 红阶段（改前）：窗口监控抓到 2 个 `PANIC` 框；探测超时 8s；配置含 `action=fatal` 且缺 `warn: action=ignore`。
- 绿阶段（改后）：探测 0.062s、无新窗口；`rom8086` 17/17、`x64_os` 16/16、合计 33/33 PASS，Wall 1.9s。

## 验收

- [x] 探测不再触发 ROM panic 且无模态框（0.062s）
- [x] 三处 bochsrc 统一 `SAFE_LOG_LINES`，无 `action=fatal/ask/warn`
- [x] `x64_os` `.halt` 的 `hlt` 等长替换为 `nop`
- [x] `rom8086/bochs_guard` 回归守卫通过
- [x] `python tools/verify.py` 全绿（T3：47 套件 820 PASS / 0 FAIL，`VERIFY OK`）
- [x] `BUG-089` 置 `Fixed`，文档、索引与会话交接更新

## 实际改动 / 偏离项

- 代码：`tests/scripts/bochs_caps.py`、`tests/rom8086/test.py`、`tests/x64_os/test.py`、`tests/x64_os/boot/mbr.asm`、`tests/x64_os/boot/loader.asm`。
- 文档/记录：`docs/09-operations.md`（0.26 → 0.27）、`.ai/bug-log.md`（BUG-085 补充 + BUG-089）、`.ai/handoff-practices.md`、本卡、`SESSION-20261228-17.md`、索引与 `.ai/STATUS.md`（`gen_ai_index.py` 生成）。
- 验证：见会话交接与下方补记。
- 全量验证：`python tools/verify.py` → 5/5 文档门禁通过、47 套件 **820 PASS / 0 FAIL**（`rom8086` 17/17、`x64_os` 16/16），`VERIFY OK`。
- 提示音：done。
