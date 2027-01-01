---
card_id: TC-0176
title: 修复 BUG-073：L2 驱动在 -o 模式下把过渡汇编写在输入源文件旁
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-21, FR-26]
related_adr: [ADR-0052, ADR-0006]
related_bug: [BUG-073]
---

# TC-0176 修复 BUG-073：L2 驱动过渡汇编残留

> **授权记录**：2026-12-27 用户「提交 继续」——在 TC-0175 收口后授权处理 BUG-073 开卡实施。

## 目标

L2 自举前端（`compiler/src/main.mtm`）在 `--target=8086-rom` 与 `--target=x64-freestanding` 目标、`-o` 模式
（无显式 `-c`）下仍用 `derive_ext_path(..., ".asm", ...)` 把过渡汇编写在输入源文件旁且不清理；
与 C11 驱动经 TC-0174 修复后的行为以及 ADR-0052 决策 2、决策 5「两个前端留下的文件一致」不符。
本卡让这两条分支把中间汇编放进 `g_tmp_work_dir`（`ensure_tmp_work_dir` 建立的进程私有工作目录），
由既有 `cleanup_tmp_work_dir` 在任何退出路径清理；显式 `-c` / `-S` 产物契约不变。

## 依据（原文引用）

- ADR-0052 决策 2：「**中间汇编不写入源目录，并在任何退出路径清理。**」
- ADR-0052 决策 5：「两个前端留下的文件一致」
- ADR-0006 后果：「汇编中间文件必须在任何退出路径清理」
- FR-21：「平台抽象：汇编+链接、默认产物名、源文件后缀、路径列表分隔符、`stdio` 实现文件选择」；验收：
  「全部用例经 `platform_assemble_link` 产出可执行文件；`-S` 只产汇编不调用链接」
- FR-26：「命令行接口：`-o`、`-c`、`-S`、`-L/--lib-path`、`--config`、`--verbose`、`--help`」
- `.ai/bug-log.md` BUG-073：现象（`compiler/src/main.mtm:2390` / `:2409`）与实测。

## 变更级别与理由

**L2**：改 L2 驱动 `compiler/src/main.mtm` 的中间产物落点与 CLI 可见副产物（两个目标的 `-o` 模式不再在源目录
留下 `<输入>.asm`）；不改语言语法、IR 契约、平台接口与不变量。ADR-0052 已 `Accepted`，作为本卡授权依据。

## 加载的上下文

- [x] `AGENTS.md`、`.ai/bug-log.md`（BUG-073）、`docs/plan/status.md`
- [x] `docs/adr/0052-platform-owned-intermediate-asm.md`、`docs/adr/0006-external-assembler-linker.md`
- [x] `.ai/task-cards/TC-0169-bug067-l2-temp-isolation.md`（L2 侧 `g_tmp_work_dir` 契约与实现先例）
- [x] `compiler/src/main.mtm`（`ensure_tmp_work_dir` / `cleanup_tmp_work_dir` / `target_8086` / `g_target_freestanding` / `main`）
- [x] `compiler/src/backend_8086.mtm`（`rom8086_build` 写出 `asm_path` 的行为）
- [x] `tests/l2_tmp_isolation/test.py`（现有用例与 `is_l2` 跳过结构）
- [x] `tests/rom8086/test.py`、`tests/compiler_pkg/test.ps1`（既有 L2 消费者已核对，不读取默认源旁 `.asm`）

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `compiler/src/main.mtm`：`target_8086` 与 `g_target_freestanding` 分支在 `mode == 2 && clen == 0` 时
     先调 `ensure_tmp_work_dir(out_dir_ptr, out_dir_len)`，把过渡汇编路径构造到 `g_tmp_work_dir` 下；
     其余情况（显式 `-c`、`-S` / mode 1、mode 0）保持原路径派生规则。freestanding 分支把工作目录创建
     提前到 `compile_one_unit_mod` 之前（原实现写在生成汇编之后，晚于过渡汇编落盘）。
   - `tests/l2_tmp_isolation/test.py`：把 `freestanding_no_asm_left` 与 `rom8086_no_asm_left` 从「仅 C11」
     移为双前端共用（L2 由 6 条增至 8 条）；`default_build_no_asm_left`、`explicit_S_default_asm_preserved`、
     `kex_no_asm_left` 仍为 C11 专属并保留跳过说明。
   - 文档（受控）：`docs/plan/status.md`、`docs/07-traceability.md`、`docs/plan/next-phase-plan.md`、
     `docs/adr/0052-platform-owned-intermediate-asm.md` 各 +0.1。
   - 记录：`.ai/bug-log.md`、`.ai/task-cards/TC-0176-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、
     `docs/site/`。
2. **技术取向**：复用 TC-0169 已有的进程级 `g_tmp_work_dir`（`ensure_tmp_work_dir` / `cleanup_tmp_work_dir`
   在 `main` 收尾调用）。过渡汇编放进工作目录后由既有清理逻辑按退出路径统一删除，不新增第二套清理；
   显式产物（`-c`、`-S`）仍走调用方给定路径并保留。
3. **兼容性与影响面**：
   - 不变：`-S`（含默认派生）、`-S -c <asm>`、显式 `-c <asm>` 在 8086-rom 与 freestanding 的使用方式、
     `-o` 最终产物路径与字节内容、hosted 路径与 manifest 契约、C11 前端与平台层。
   - 改变：L2 在 8086-rom / freestanding 的 `-o` 模式（无 `-c`）不再在输入源目录留下 `<输入>.asm`；
     输出目录也不留（临时工作目录随 `cleanup_tmp_work_dir` 删除）。
   - 回归面：L2 全量（含编译固定点）、`l2_tmp_isolation` 双前端、`rom8086`、`compiler_pkg`。
4. **被否决方案与理由**：
   - **否决 A：汇编后立即 `DeleteFileA(asm_path)`，仍写在源文件旁。** 失败路径会残留、并发写同一路径、
     且要求源目录可写，违背「任何退出路径清理」与「不写源目录」（与 TC-0174 否决 B 同因）。
   - **否决 B：改由平台层承接汇编文本（像 C11 TC-0174 新接口）。** L2 侧没有跨进程平台接口层，
     `main.mtm` 自身即驱动+生成器，复用既有 `g_tmp_work_dir` 即可，无需为 L2 虚构第二套接口。
   - **否决 C：把 `compile_8086_rom` 改成不落盘直接内存工具链。** 超出本卡范围且不解决过渡文件落点问题。
5. **验证方式与期望值来源**：
   - 红阶段：先改 `tests/l2_tmp_isolation/test.py` 让两条用例在 L2 下执行，用当前（未改驱动的）
     `bootstrap/l2_stage3.exe` 运行 → 两条失败（源目录多出 `prog.asm`）。
   - 绿阶段：改 `compiler/src/main.mtm` 后 `python tools/bootstrap.py --mode l2` 重建 L2 阶段并确认固定点，
     `python tools/test.py -c l2_tmp_isolation --compiler bootstrap/l2_stage3.exe` 8/8，
     `python tools/test.py -c l2_tmp_isolation`（C11）11/11；`python tools/verify.py --bootstrap` 全绿。
   - 期望值来源：ADR-0052 决策 2/5、ADR-0006 后果、TC-0169 的 L2 工作目录契约。

## 测试计划（先于实现填写）

| 用例 | 前端 | 断言 |
| --- | --- | --- |
| `tmp_isolation/freestanding_no_asm_left` | C11 与 L2 | `--target=x64-freestanding -o prog.obj` 后源目录不变、输出目录只有 `prog.obj` 且非空 |
| `tmp_isolation/rom8086_no_asm_left` | C11 与 L2 | `--target=8086-rom -o prog.bin` 后源目录不变、输出目录只有 `prog.bin` 且恰 65536 字节 |
| `tmp_isolation/default_build_no_asm_left` | C11 | 保持 C11 专属（L2 默认模式不产出可执行文件） |
| `tmp_isolation/explicit_S_default_asm_preserved` | C11 | 保持 C11 专属（L2 `-S` 无 `-c` 行为不同，非本卡范围） |
| `tmp_isolation/kex_no_asm_left` | C11 | 保持 C11 专属（L2 不支持 `--format=kex`） |

- 红阶段命令：`python tools/test.py --compiler bootstrap/l2_stage3.exe -c l2_tmp_isolation`。
- 绿阶段命令：`python tools/test.py -c l2_tmp_isolation` 与
  `python tools/test.py --compiler bootstrap/l2_stage3.exe -c l2_tmp_isolation`。

## 允许改动的文件（白名单）

- `compiler/src/main.mtm`
- `tests/l2_tmp_isolation/test.py`
- `docs/07-traceability.md`、`docs/plan/status.md`、`docs/plan/next-phase-plan.md`、`docs/adr/0052-platform-owned-intermediate-asm.md`（各 +0.1）
- `.ai/bug-log.md`、`.ai/task-cards/TC-0176-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`

## 明确禁止

- 不改 C11 驱动/平台层代码与 `src/platform/**`。
- 不改语言语义、ABI、IR 契约或 `-S` / `-c` 的显式产物契约。
- 不弱化或删除既有断言（含 `tests/l2_tmp_isolation/test.py` 既有 11 条、`tests/rom8086`）。
- 不执行 `git add/commit/push`（除非用户另行授权）。

## 验收标准

- [x] 红阶段：L2 下 `freestanding_no_asm_left`、`rom8086_no_asm_left` 失败并记录。
- [x] 绿阶段：`l2_tmp_isolation` C11 11/11 与 L2 8/8；`bootstrap.py --mode l2` 固定点一致。
- [x] `python tools/verify.py --bootstrap` 通过。
- [x] `python tools/gen_ai_index.py` 已更新索引。
- [x] 受控文档已 `--bump` 且本卡每份只升一轮。
- [x] `.ai/bug-log.md` BUG-073 置 `Fixed` 并附实测证据。
- [x] 提示音：done / attention

## 需要同步的文档

- [x] `docs/plan/status.md`（本轮 bump，含 TC-0176 实测）
- [x] `docs/plan/next-phase-plan.md` §2.1 `Open` 计数与 §2.2 闭环记录
- [x] `docs/07-traceability.md` FR-21 / FR-26 行补 L2 证据
- [x] `docs/adr/0052-platform-owned-intermediate-asm.md` 实施记录补 TC-0176

## 实际改动 / 偏离项（完成后填写）

- **实际改动**：
  - `compiler/src/main.mtm`：`target_8086` 分支在 `mode == 2 && clen == 0` 时调 `ensure_tmp_work_dir(out_dir_ptr, out_dir_len)`，把 `asm_p` 指向 `<g_tmp_work_dir>\rom8086.asm`（`asm86` 缓冲由 `char[512]` 扩为 `char[1600]`）；`g_target_freestanding` 分支同样在 `mode == 2 && clen == 0` 时提前建工作目录并把 `asm_fp` 指向 `<g_tmp_work_dir>\freestanding.asm`（`asm_fs` 同理扩为 `char[1600]`），原位于 `compile_one_unit_mod` 之后的 `ensure_tmp_work_dir` 保留（已建时直接返回 1），其余 `-c` / `-S` / mode 0 路径不变。清理复用 `main()` 收尾的 `cleanup_tmp_work_dir`。
  - `tests/l2_tmp_isolation/test.py`：docstring 增 TC-0176 / BUG-073；`is_l2` 跳过块缩到 7/8/11 三条 C11 专属用例（跳过提示同步）；`freestanding_no_asm_left`（用例 9）与 `rom8086_no_asm_left`（用例 10）移出 `else` 改为双前端共用。
  - `.ai/bug-log.md`：BUG-073 → `Fixed` 附实测；汇总表 `Open` 为（无）、`Fixed` 加入 BUG-073。
  - `docs/plan/status.md`、`docs/plan/next-phase-plan.md`（§2.1 `Open` 0、§2.2 第 9 条）、`docs/07-traceability.md`（FR-21 / FR-26）、`docs/adr/0052-platform-owned-intermediate-asm.md`（「后续补齐（TC-0176，2026-12-27）」）各 +0.1。
  - `.ai/sessions/SESSION-20261227-04.md`（新建）、`.ai/task-cards/INDEX.md`、`docs/site/` 重建。
- **偏离项**：无（白名单内）。未新增接口，复用 `g_tmp_work_dir`。
- **实测记录**：
  - 红：`python tools/test.py --compiler bootstrap/l2_stage3.exe -c l2_tmp_isolation` → **6/8**（`freestanding_no_asm_left` 源目录 `['prog.asm','prog.mtm']`、`rom8086_no_asm_left` 源目录 `['prog.asm','prog.mtm']` 两条 FAIL）。
  - 绿：改后 `python tools/bootstrap.py --mode l2 --no-build` → `native L2 bootstrap OK`（12 模块固定点，`l2_stage2.exe == l2_stage3.exe` SHA-256 `48CEEBA479D4CA0445658336B61850DD1BAD92F7EF1DE1910EE3695DDD5563E3`）；`python tools/test.py -c l2_tmp_isolation` C11 **11/11**；`python tools/test.py --compiler bootstrap/l2_stage3.exe -c l2_tmp_isolation` L2 **8/8**。
  - 手工探测：L2 `--target=x64-freestanding -c keep.asm -o prog.obj` → 源目录仅 `prog.mtm`、输出目录 `keep.asm`（242 B）+ `prog.obj`；L2 `--target=8086-rom -c keep86.asm -o prog.bin` → 源目录仅 `prog.mtm`、输出目录 `keep86.asm`（705 B）+ `prog.bin`（65536 B）。
  - 收口：`python tools/verify.py --bootstrap` → `VERIFY OK`（C11 754/754，L2 562/562；Wall 80.5s / 82.6s）。注：首次 `verify.py --bootstrap` 的 L2 全量曾报 8 Failed（未留存失败明细）；随后单独 L2 全量 562/562 与再次 `verify.py --bootstrap` 均全绿，记录为偶发未复现。
- **未提交**：按红线未执行 `git add/commit/push`，变动保留在工作区待用户决定。
