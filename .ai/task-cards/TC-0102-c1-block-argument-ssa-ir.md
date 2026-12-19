---
card_id: TC-0102
title: C1 第一切片——Block-Argument SSA IR 数据结构与 --ssa 观察器
level: L3
status: Done
owner: funnyddq
created: 2026-12-19
related_fr: [FR-22, FR-23]
related_adr: [ADR-0029]
related_task: [C1]
---

# TC-0102 C1 第一切片——Block-Argument SSA IR 数据结构与 `--ssa` 观察器

## 1. 目标

为 ADR-0029 的 Block-Argument SSA 中间表示落地**第一片受控切片**：引入块参数 SSA 的 IR 数据模型（基本块、块参数、带实参的跳转终结符、SSA 指令），并新增 `--ssa` 观察器使其可被测试框架采集与断言。本切片**纯新增**，不重写 `irgen` 直出 SSA、不改任何后端、不退役现有线性 IR、不做优化 pass，固定点零影响。

后续切片（本卡之外，各另开卡）：C11 `irgen` 直出 SSA（决策 2）→ 后端从 SSA 基本块 lower（决策 3）→ L2 自举前端同步 → 退役线性 IR（决策 4）→ 8086 目标对齐；优化 pass 按决策 5 各另开 ADR。

## 2. 依据（原文引用）

- ADR-0029（Accepted）决策 1：「采用 Block-Argument SSA：基本块通过参数传递「跨块的活跃值」，跳转处显式传实参，替代 phi 指令。」
- ADR-0029 决策 2：「`irgen` 直接生成 SSA（而非「先生成线性 IR 再转 SSA」），SSA 构造与类型检查同阶段完成（I-03）。」
- ADR-0029 决策 3：「SSA IR 作为目标汇编前的唯一中间表示；目标汇编 lower（`src/backend/**`）以 SSA 基本块 + 跳转为基础。」
- ADR-0029 决策 4：「现有线性 IR 结构在 SSA 落地后退役，迁移期间以受控切片推进（逐前端、逐目标）。」
- ADR-0029 决策 5：「优化 pass（CSE、DCE、别名/逃逸分析）在 SSA 上新增，但各自另开 ADR/任务卡，不在本 ADR 展开。」
- 约束 I-02：「IR 不得出现汇编方言文本、寄存器名、段名或 ABI 常量；SSA 化后仍须以 IR 指令表达。」
- 约束 I-03：「类型推断/重载在 irgen 完成；SSA 构造亦在 irgen 完成，发射阶段不做数据流重建。」
- FR-22 需求：「调试输出：`--tokens`、`--ast`、`--ir`，只输出输入文件产生的函数与全局变量」；验收：「三者可同时启用且互不干扰；测试运行器据此生成三份中间表示快照」。
- FR-23 需求：「自举与固定点：`matumc.mtm` 可被 stage0 编译；stage1 与 stage2 汇编 SHA256 一致」。
- 设计章节：`documents/06-low-level-design.md`（现行线性 TAC IR 契约）、`documents/design/next-gen-architecture.md`（Block-Argument SSA 蓝图）。

## 3. 变更级别与理由

L3：引入平台无关 IR 的新表示层（I-02 约束对象），是编译器中间端的架构性变更；依 I-10，L3 变更须 ADR 先行——ADR-0029 已 `Accepted`，授权充分。本切片自身不改变语言可观察行为（纯新增数据结构 + 观察器），但作为 SSA 落地的授权边界，整卡按 L3 定级。

## 4. 加载的上下文

- [x] `documents/adr/0029-block-argument-ssa-ir.md`
- [x] `documents/design/next-gen-architecture.md`
- [x] `documents/plan/os-language-plan.md` §3 C1
- [x] `documents/06-low-level-design.md`
- [x] `documents/03-requirements.md`（FR-22、FR-23、NFR-01）
- [x] `documents/01-charter.md`（I-02/I-03/I-05/I-06/I-10）
- [x] `src/ir/ir.h`（现行线性 IR 结构）
- [x] `documents/process/task-card.md`（模板）
- [x] `.ai/task-cards/TC-0101-*.md`（格式参考）
- [x] `documents/process/ai-workflow.md`
- [x] `AGENTS.md`

## 5. 允许改动的文件（白名单）

- `src/ir/ssa.h`（新增：块参数 SSA 数据结构定义）
- `src/ir/ssa.c`（新增：SSA 程序构造/释放、打印 `ssa_print_program`、结构化探针）
- `src/ir/ir.h` / `src/ir/ir.c`（仅新增 SSA 打印的声明接入，不改动现有线性 IR 结构语义）
- `src/main.c`（新增 `--ssa` CLI 选项，与 `--tokens/--ast/--ir` 并存）
- `src/codegen.c` / `src/codegen.h`（新增 SSA dump 开关编排，不改现有发射路径）
- `tests/scripts/test_runner.ps1`（采集 `--ssa` dump 写入 results.json）
- `tests/ir_ssa/`（新增套件与用例）
- `tests/scripts/gen_html.js`（报告新增 SSA 折叠区，参照 IR 区块）
- 受控文档与记录：`documents/07-traceability.md`、`documents/plan/status.md`、`documents/06-low-level-design.md`

## 6. 明确禁止

- **不引入 phi 指令**（决策 1，块参数替代 phi）。
- **不重写 `src/ir/irgen.c` 直出 SSA**（决策 2 属后续切片）。
- **不改动任何后端**（`src/backend/**`，含 `x64_ir.c`、`backend_8086.c`、`backend_gas.c`、`backend_masm.c`）与调用约定。
- **不退役/删除现有线性 IR 结构**（决策 4 最终态属后续切片；本切片期间线性 IR 语义与 `--ir` 输出保持不变）。
- **不做优化 pass**（CSE/DCE/别名/逃逸，决策 5，另开 ADR）。
- **不改 L2 自举前端**（`compiler/src/**`）。
- **不修改 `tests/` 既有用例的期望输出**；本切片固定点汇编逐字节不变。
- 通用禁止项：不越界改语言语义、不改 x64 ABI、不写内核应用层代码（`atalanta` 范畴）。

## 7. 实现要点

1. `src/ir/ssa.h`：定义块参数 SSA 数据模型，全部为平台无关 IR（I-02，无寄存器名/段名/ABI 常量）：
   - `SsaBlock`：基本块，含编号、块参数列表 `SsaBlockArg`（参数名 + `VarType`）、指令序列、终结符。
   - `SsaTerminator`：`JUMP(目标块, 实参列表)` / `BRANCH(条件值, then 块, else 块, 两侧实参)` / `RETURN(可选返回值)` / `ASM`（内联汇编原文，延续线性 IR 的 `IR_ASM` 承载）/ `UNREACHABLE`。
   - `SsaValue`：SSA 值引用（块参数或某条指令结果，用 `(block_id, def_index)` 或唯一 `value_id` 表达；本切片只需唯一编号 + 类型）。
   - `SsaInstr`：SSA 版指令（每条至多一个运算符、若干值源、一个值结果），复用现行 `IrOp` 语义动作但操作数改为 `SsaValue`；`SsaFunc` / `SsaProgram` 聚合。
2. `src/ir/ssa.c`：
   - 构造/释放 API；`ssa_print_program`（`--ssa` 观察器用，稳定文本格式，供测试断言）。
   - 结构化探针 `ssa_probe_structured()`：对一个受控的 if/else 控制流形态构建最小 SSA（两个后继块各带块参数，`BRANCH` 终结符两侧显式传实参），作为本切片 TDD 的可观察锚点。
3. `src/main.c` / `src/codegen.c`：新增 `--ssa` 选项，走「线性 IR → 结构化探针 → `ssa_print_program`」的最小可观察路径输出 SSA dump；`--ssa` 与 `--tokens/--ast/--ir` 可同时启用且互不干扰（FR-22 精神）。
4. `tests/scripts/test_runner.ps1`：仿 `--ir` 采集，新增 `--ssa` dump 字段；`tests/ir_ssa/` 新增 `test.ps1` 与探针用例，断言 `--ssa` 输出含「块参数 + 跳转实参」形态（如 `block`, `br`, `%arg` 等稳定 token）。

## 8. 测试计划（先于实现填写）

- 新增用例：`tests/ir_ssa/test_ssa_probe.mtm`（if/else 结构化探针），`tests/ir_ssa/test.ps1` 登记断言「`--ssa` dump 含块参数与跳转实参形态」。
- 红阶段命令与预期失败：`.\test.ps1 -Category ir_ssa -NoReport` —— `--ssa` 选项不存在 / 无输出，用例 FAIL（预期 0/1 或编译报未知选项）。

## 9. 验收

- [x] 红阶段：先写用例并看到失败（`.\test.ps1 -Category ir_ssa -NoReport`：`ir_ssa/test_ssa_probe` **0/1**，`--ssa` 未实现→编译退出非 0，`ssa_expect` 报 `compile failed`）
- [x] 绿阶段：实现后 `.\test.ps1 -Category ir_ssa -NoReport` **1/1**；`.\test.ps1 -NoReport` 全量 **408/408**（原 407 + `ir_ssa` 1）
- [x] `.\verify.ps1` **VERIFY OK**（文档门禁 0/0/0 + 全量 408/408）
- [x] `bootstrap` 固定点一致且 `--ssa` 引入后 stage1/stage2 汇编 SHA256 不变（`14553AE1…8DD047`，与无 SSA 改动一致，切片零影响）
- [x] 受控文档已 `--bump` 且本卡只升一轮（`07-traceability.md` 0.39→0.40、`06-low-level-design.md` 0.27→0.28、`plan/status.md` 0.114→0.115）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 10. 需要同步的文档

- [x] `documents/07-traceability.md`（FR-22 观察器扩展 / C1 首片状态）
- [x] `documents/plan/status.md`（C1 切片进度、新测试数字）
- [x] `documents/06-low-level-design.md`（登记 SSA 数据模型章节，标注「切片 1：数据结构」）

## 11. 实际改动 / 偏离项（完成后填写）

**改动文件**：
- `src/ir/ssa.h`（新增）：块参数 SSA 数据结构（`SsaProgram`/`SsaFunc`/`SsaBlock`/`SsaBlockArg`/`SsaValue`/`SsaInstr`/`SsaTerminator`/`SsaTermKind`），复用 `IrOp`/`VarType`，纯平台无关 IR（I-02：无寄存器名/段名/ABI 常量）。
- `src/ir/ssa.c`（新增）：`ssa_new_program`/`ssa_free_program`、结构化探针 `ssa_probe_structured()`（entry/then/else/merge 四块：BRANCH 两侧显式传实参、JUMP 传实参、RETURN）、`ssa_print_program()`（稳定文本格式）。
- `src/main.c`：新增 `--ssa` CLI 选项（与 `--tokens/--ast/--ir` 并存）；`codegen_set_ssa_dump(dump_ssa)` 接入。
- `src/codegen.c` / `src/codegen.h`：`g_dump_ssa` 开关 + `codegen_dump_ssa()` 首行 `if (!g_dump_ssa) return;` 早退（默认关闭零影响）；x64/8086 两条发射路径统一在 IR dump 之后调用；标题 `=== IR (SSA) ===` 在此打印。
- `CMakeLists.txt`：`src/ir/ssa.c` 加入编译列表。
- `tests/scripts/test_runner.ps1`：新增 `ssa_expect` 用例分支；`--ssa` dump 采集写入 `Ssa` 字段。
- `tests/scripts/gen_html.js`：测试报告新增「块参数 SSA」折叠区。
- `tests/ir_ssa/`（新增）：`test_ssa_probe.mtm`（if/else 探针输入）、`test.ps1`（`ssa_expect` 断言 `block`/`br`/`jump`/`%arg`/`ret`）、`meta.json`。
- 受控文档：`documents/06-low-level-design.md`（§2.1 新增 SSA 数据模型 + §7 选项行 `--ssa` + §9 报告行）、`documents/07-traceability.md`（FR-22 行）、`documents/plan/status.md`（§1/§7）。
- 顺手修复（BUG-020，非本卡白名单，经用户「顺手修复」授权）：`matumc.mtm` 15 处 `type` 参数名/引用 → `ty`（`add_token` → `tok_type`），函数名/数组名不动，恢复 bootstrap 固定点验证。

**证据**：
- 红阶段：`.\test.ps1 -Category ir_ssa -NoReport` → `ir_ssa/test_ssa_probe` **0/1**（`--ssa` 未知选项、编译退出非 0、`ssa_expect` 报 `compile failed`）。
- 绿阶段：`.\test.ps1 -Category ir_ssa -NoReport` **1/1**；`.\test.ps1 -NoReport` 全量 **408/408**。
- 固定点：`.\bootstrap.ps1 -NoClean` `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047`）；git stash 对照实验确认 SSA 改动对 stage1/stage2 汇编零影响。
- 全量：`.\verify.ps1` → **VERIFY OK**（文档门禁 0/0/0 + 全量 408/408）。

**偏离 / 限制**：
1. 本切片只落「数据结构 + 观察器 + 结构化探针」，`--ssa` 观察器走 `ssa_probe_structured()` 输出的固定探针 SSA，**不接真实 `irgen` 直出**（决策 2 属后续切片 C11）；该探针在 irgen 直出落地后由真实降级路径取代。
2. `--ssa` 输出与输入源文件实际控制流无关（探针为固定 if/else 形态），仅作为本切片最小可观察锚点；`ssa_expect` 断言的是稳定 token。
3. 未改任何后端（`src/backend/**`）、未退役线性 IR（`--ir` 输出不变）、未做优化 pass、未动 L2 自举前端（`compiler/src/**`）。
4. BUG-020（`matumc.mtm` `type` 参数名冲突）属 TC-0099 遗留回归，非本卡白名单内改动，已登记 `bug-log.md`。
5. **未执行 `git commit`**（待用户授权）。提示音：done。

---

## 已确认的切片边界（2026-12-19）

owner 确认：本卡为 C1 的**第一片**，只落「数据结构 + 观察器 + 结构化探针」，**不引入临时桥梁**。SSA 构造与真实 `irgen` 直出按决策 2 留在后续切片，本片观察器以「结构化探针」为最小可观察锚点（`ssa_probe_structured()` 对受控 if/else 形态构建最小 SSA），不接真实 `irgen` 降级。该探针在 `irgen` 直出 SSA 落地后由真实降级路径取代。
