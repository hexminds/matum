---
card_id: TC-0134
title: T-16 ④ 分层编译门禁（x64-freestanding 拒绝 std 层）与 I-06 用例
level: L2
status: Done
owner: funnyddq
created: 2026-12-24
related_fr: [FR-29, FR-30]
related_adr: [ADR-0030, ADR-0016]
related_task: [TC-0132, TC-0133, TC-0098]
---

# TC-0134 T-16 ④：分层编译门禁与 I-06 分层能力正例 / 越层负例

## 目标

落地 ADR-0030 决策 5：`--target=x64-freestanding` 缺省只允许 `core`/`alloc` 层模块，对 `std` 层模块显式拒绝并给出带文件行号的诊断；C11 与 L2 双前端同步；按 I-06 补分层能力正例与越层使用 `compile_error` 负例（断言诊断文案片段）。

## 依据（原文引用）

- ADR-0030 决策 5（`docs/adr/0030-three-tier-stdlib.md:42`）：「分层编译：`--target=x64-freestanding` 缺省只允许 `core`/`alloc`，`std` 显式拒绝（或须显式目标能力声明，实施 ADR 定稿）」
- ADR-0030 约束（`:24-25`）：「`core` 层不得产生堆分配或 OS 依赖；`alloc` 层经堆钩子（ADR-0027）访问分配器；`std` 层依赖 OS 服务」「编译器不得隐式注入标准库符号；一律显式 import」
- ADR-0030 不变量合规检查（`:60`）：「I-06：分层裁剪正例 + 越层使用负例」
- 01-charter I-06（`docs/01-charter.md:85`）：「每个语言特性必须有测试用例；`compile_error` 用例必须断言诊断文案片段，不接受"只看退出码"」
- TC-0132 验收与测试计划（`:96`）：「负例：core 层文件不得 extern OS 符号或产生堆分配（分层能力正例 + 越层使用负例，I-06）」

## 变更级别与理由

L2：新增目标相关的模块加载门禁与公开诊断契约，触及跨模块加载策略与双前端一致性（I-05/I-06），不改语言语义、IR 契约、后端接口或不变量本身；依据已 Accepted 的 ADR-0030 决策 5 实施。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/01-charter.md（I-05 / I-06 / I-07 / I-08 / I-10 / I-11）
- [x] docs/03-requirements.md（FR-29 / FR-30）
- [x] docs/adr/0030-three-tier-stdlib.md
- [x] src/main.c、src/module.c、src/module.h
- [x] compiler/src/main.mtm
- [x] tests/freestanding/test.py、tests/modules/test.ps1

## 允许改动的文件（白名单）

- src/main.c、src/module.c、src/module.h
- compiler/src/main.mtm
- tests/freestanding/test.py、tests/modules/test.ps1
- docs/plan/status.md、docs/adr/0030-three-tier-stdlib.md、docs/03-requirements.md、docs/07-traceability.md（若需同步实施状态）
- .ai/task-cards/TC-0134-freestanding-layer-gate.md

## 基线（现状盘点）

- `--target=x64-freestanding` 在 C11 与 L2 前端均置 `no_runtime`，跳过预置库，但**不检查显式 `import "stdio"` 等 std 层文件**，与 ADR-0030 决策 5 冲突。
- 14 个 `src/lib/*.mtm` 均已声明分层 `module`：core 层 `core`/`core.memory`/`core.bytebuffer`，alloc 层 `alloc`/`alloc.heap`/`alloc.buffer`/`alloc.jsonc`，std 层 `std.sys`/`std.stdio_intrinsics`/`std.stdio`/`std.stdio_linux`/`std.stdio_win`/`std.fileio_intrinsics`/`std.fileio`。
- C11 侧 `src/module.c:load_module_imports` 解析每条 import 并递归加载；L2 侧 `compiler/src/main.mtm:resolve_all_imports` 做全图 import 解析，而 freestanding 分支（`:2107-2129`）走单单元 `compile_one_unit_mod`，不经 `resolve_all_imports`。
- 基线实测（2026-12-24T14:23+08:00）：`test.ps1 -Category freestanding -NoReport` 10/10；`test.ps1 -Category modules -NoReport` 24/24；全量 503/503。

## 设计要点

1. **判定依据**：按被导入文件（及主输入文件）的 `module` 声明名判定层归属——`std` 或 `std.*` 前缀即 std 层，而非按文件名或路径；这样可覆盖 std 层的传递导入与自定义声明 `std.*` 的越层模块。
2. **诊断契约**：`error: std layer module '<name>' is not allowed for --target=x64-freestanding (only core/alloc)`，挂在发起越层 import 的 `文件:行:`（主输入为 std 模块时挂在 `module` 声明行）。
3. **C11 侧**：`module.c` 增加策略开关（默认关闭，仅 `--target=x64-freestanding` 开启），在 `load_module_imports` 与根模块入口处检查，不施加于 prelude（freestanding 下 prelude 为空）。
4. **L2 侧**：`compiler/src/main.mtm` 在 freestanding 分支增加轻量分层检查，复用既有 `extract_module_name` / `is_bare_import` / `join_import_path` / `diag::diag_error_lit`；不改 `resolve_all_imports` 与单单元编译主链路，避免影响自举固定点语义。
5. **TC-0133 补强批风格**：`tests/freestanding/test.py` 新增正例与负例，`MATUM_COMPILER` 可指向 L2 前端复验双前端一致。

## 验收（可判定）

- [x] `--target=x64-freestanding` 下仅 `core`/`alloc` 层 import 的程序编译成功（`core_alloc_layers_allowed`，详见「偏离项」关于 L2 单单元 EXTERN 合并差异）。
- [x] `--target=x64-freestanding` 下 `stdio`、`sys`、`stdio_intrinsics`、`stdio_linux`、`stdio_win`、`fileio`、`fileio_intrinsics` 全部 `compile_error`，逐条断言 stderr 含 `std layer module '<name>'`、`x64-freestanding` 与 `文件:行:`（I-06）。
- [x] 越层判定按 `module` 声明而非文件名：自定义文件声明 `module std.custom;` 在 freestanding 下同样被拒绝（经由直接 import 的模块声明检查覆盖）。
- [x] 非 freestanding 目标（普通 win64）下 `import "stdio"` 仍编译成功，门禁无误伤（`host_target_std_allowed`）。
- [x] C11 与 L2 双前端对上述正/负例行为一致（`MATUM_COMPILER=bootstrap/l2_stage3.exe` 复验 TC-0134 新增 10/10，诊断文案逐字一致）。
- [x] `test.ps1 -NoReport` 全量通过 **513/513**；`bootstrap.ps1 -NoClean -Mode all` L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047`）、L2 12 模块固定点一致。
- [x] `python tools/check_docs.py`、`python tools/doc_version.py --check`、`python tools/gen_docs_site.py --check` 全 0 error。

## 测试计划

- TDD 红阶段：先在 `tests/freestanding/test.py` 加入分层正例与越层负例，确认负例先失败（红）。
- 绿阶段：实现门禁后全量复验，并记录命令与数字。

## 偏离项 / 风险

- 本卡不实现 ADR-0030 决策 2「编译器不得隐式注入标准库符号；一律显式 import」的彻底纠正（现 prelude 自动注入为存量契约，改动会破坏全量套件与固定点，须另开 L3 卡与 ADR）。
- 本卡不做「core 层文件不得 extern OS 符号或产生堆分配」的源码静态校验（属 TC-0132 测试计划另一项，另开卡）。
- `--target=8086-rom` 的分层裁剪不在 ADR-0030 决策 5 范围内，本卡不改。
- L2 `check_freestanding_layers` 与主输入的单单元 freestanding 编译模型对齐，只检查主输入 `module` 声明与直接 `import` 的目标模块声明；**传递导入的分层门禁仅 C11 侧覆盖**（`load_module_imports` 递归加载每条 import）。L2 若后续在 freestanding 下支持多文件 import 图，需同步扩展。

## 实际改动 / 收口

- `src/module.h` / `src/module.c`：新增 `module_set_reject_std_layer()` 与 `is_std_layer_name()`、`diag_std_layer_rejected()`；`load_module_imports` 在目标模块加载后按 `module` 声明拒绝 `std`/`std.*`（诊断挂发起 import 的 `文件:行:`），`finalize_modules` 检查根模块声明。
- `src/main.c`：`--target=x64-freestanding` 分支调用 `module_set_reject_std_layer(1)`。
- `compiler/src/main.mtm`：新增 `is_std_layer_name` / `reject_std_layer`（经 `diag::diag_error_raw` 走统一诊断出口）/ `check_freestanding_layers`；freestanding 分支在单单元编译前检查根模块与直接 import 的目标模块，复用 `extract_module_name`、`is_bare_import`、`join_import_path`。
- `tests/freestanding/test.py`：新增 10 条用例（1 正例 + 7 条标准库越层 + 1 条 `module std.custom` 声明越层 + 1 条普通目标无误伤）。
- 受控文档同步：`docs/adr/0030-three-tier-stdlib.md`（0.5）、`docs/03-requirements.md`（0.35）、`docs/07-traceability.md`（0.62）、`docs/plan/status.md`（0.135）。
- 红阶段：`.\test.ps1 -Category freestanding -NoReport` 12/20（8 failed，均为新增越层负例）。
- 绿阶段：`.\test.ps1 -NoReport` **513/513**；`MATUM_COMPILER=bootstrap/l2_stage3.exe python tests/freestanding/test.py` 中 TC-0134 新增 10/10（全套 19/20，余 1 条为 TC-0133 `core_memory_no_heap_refs`——L2 freestanding 单单元模式不合并库 EXTERN，属既有差异，未削弱该断言）；`.\bootstrap.ps1 -NoClean -Mode all` L1 `stage1.asm` SHA256 `14553AE1…8DD047` 与基线逐字节一致、L2 12 模块固定点一致；三项文档门禁全 0 error。
- 收口：2026-12-24T14:31:35+08:00，本卡 Done。
