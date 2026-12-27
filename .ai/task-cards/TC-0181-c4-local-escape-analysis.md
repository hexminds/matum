---
card_id: TC-0181
title: C4 局部逃逸分析：拒绝返回指向局部栈变量的引用（双前端）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-27
related_fr: [FR-30, FR-32]
related_adr: [ADR-0032, ADR-0033]
related_task: [T-19]
---

# TC-0181 C4 局部逃逸分析（双前端）

> **授权与来源**：2026-12-27 用户从 NP-07 / NP-08 / NP-12 中选定 **NP-12**；`docs/plan/next-phase-plan.md` §4 NP-12
> 与 `docs/plan/os-language-plan.md` §3 C4 明确「局部逃逸分析待开卡」，前置 `ADR-0032` / `ADR-0033` 均已 `Accepted`。

## 目标

在语义检查阶段静态识别并拒绝「函数返回指向本函数局部栈变量的 `ref(T)` / `mut ref(T)` 引用」这类明显悬空引用模式，
覆盖直接返回、经条件分支返回、经局部绑定与结构体字段传播后返回；合法的参数借用与全局借用不受影响。
C11 前端（`src/`）与 L2 自举前端（`compiler/src/`）同步实现，诊断文案与行号一致。

## 依据（原文引用）

- FR-32 验收标准：「立即强制（纯类型检查，无需借用检查器）：`ref(T)` 与 `pointer(immut T)` 禁止写透（`dereference(...) = x` 编译期报错）、`mut ref(T)` 与 `pointer(T)` 允许写透、`const` 绑定重赋值报错；cast 纪律：`pointer(T)` → `pointer(immut T)` 免费宽化、反向需显式 `cast`；暂不强制（留给后续借用检查器）：`mut ref(T)` 独占性；术语：写透 = `dereference(r) = x`、重绑定 = `r = other`；冲突/重复形式（`const const T`、`immut i32`、`mut ref(immut T)`、`pointer(immut immut T)`）编译报错。引用创建：内建 `borrow(x)` → `ref(T)`、`borrow_mut(x)` → `mut ref(T)`（安全操作，要求左值，`borrow_mut` 要求非 `const` 绑定，与 `address` 语义分家）；解引用：显式 `dereference(r)`，作用于 `ref(T)`/`mut ref(T)` 为安全操作，作用于 `pointer(...)` 仍须 `unsafe`；重绑定：默认可重赋值，`const` 禁止」
- FR-30 验收标准：「`tests/x64_os/` 与 `tests/os_primitives/` 覆盖既有 Windows/L2 裸机能力」（C4 局部逃逸分析挂载裸机/unsafe 边界）
- `docs/plan/os-language-plan.md` §3 C4：「`unsafe` 边界 + 局部逃逸分析 | 显式区隔指针解引用/整数转指针/FFI/asm；防返回局部栈引用」
- `docs/plan/next-phase-plan.md` §4 NP-12：「在语义检查阶段识别并拒绝『返回局部栈变量的 `ref(T)`/`mut ref(T)` 或非 unsafe 逃逸』等明显悬空引用模式，不引入复杂生命周期标注；双前端同步。」
- `ADR-0032`（Accepted）决策 4：「不引入 borrow checker / 生命周期检查；`unsafe` 是『人工审计边界』而非自动安全证明」
- `ADR-0033`（Accepted）约束：「不引入借用检查器（与 ADR-0032 一致，next-gen 远期项）；独占性留给后续借用检查器」

## 变更级别与理由

**L2**：跨 `src/ir/irgen.c` 与 `compiler/src/codegen_x64.mtm` 双前端新增引用逃逸语义诊断（不改 IR 指令集、ABI、CLI、类型布局），
须同步 LLD 与追踪矩阵并过 `python tools/verify.py --bootstrap`。本卡是 ADR-0032 / ADR-0033 划定的有限静态检查，
**不**引入 borrow checker、生命周期注解或独占性检查，不修订 ADR 决策。

## 加载的上下文

- [x] `AGENTS.md`
- [x] `docs/00-index.md`（索引速查）、`docs/01-charter.md` 不变量 I-02/I-03/I-05/I-06
- [x] `docs/03-requirements.md` FR-30 / FR-32
- [x] `docs/06-low-level-design.md`、`docs/07-traceability.md`
- [x] `docs/adr/0032-unsafe-boundary.md`、`docs/adr/0033-reference-types.md`
- [x] `docs/plan/os-language-plan.md` §3 C4、`docs/plan/next-phase-plan.md` §4 NP-12
- [x] `docs/process/task-card.md`、`tests/refs/`、`src/ir/irgen.c`、`src/ast.h`、`compiler/src/codegen_x64.mtm`、`compiler/src/ast.mtm`

## 允许改动的文件（白名单）

- `src/ir/irgen.c`
- `compiler/src/codegen_x64.mtm`
- `tests/refs/test.ps1`、`tests/refs/*.mtm`（新增用例）
- `docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/plan/next-phase-plan.md`、`docs/plan/status.md`、`docs/plan/os-language-plan.md`（各 +0.1）
- `.ai/task-cards/TC-0181-c4-local-escape-analysis.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`

## 明确禁止

- 不改 `src/ir/` 的 IR 指令集与平台无关契约（I-02）；不改调用约定、类型布局、CLI 与既有代码生成产物。
- 不引入 borrow checker、借用独占性或生命周期标注；不拦截裸指针 `address(local)` 的返回（仍归 ADR-0032/0033 `unsafe` 边界）。
- 不弱化既有测试断言；不使用新检查的既有无标签程序 `-S` 输出必须逐字节不变。
- 未获授权不执行 `git commit` / `git push` / 建分支。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `src/ir/irgen.c`：新增函数级静态 pass `check_local_escape(ASTNode *decl)`，在 `lower_function` 初始化 `GenCtx` 之前调用；遍历函数体的语句树，收集本函数局部栈变量（含局部数组）与「已承载局部引用的局部绑定/结构体」集合，在每个 `AST_RETURN` 的返回表达式上判定局部借用是否逃逸，违者 `irgen_error_at(node, "cannot return a reference to a local variable")`。
   - `compiler/src/codegen_x64.mtm`：新增同构函数 `check_local_escape(cg, fn_idx)`，在 `emit_func` 开头调用；按 L2 AST 字段映射（`tok_idx` 变量名、`np.a/np.b/np.c` 子节点、`np.child_head` 语句链）实现相同局部性传播与诊断 `diag::diag_error(np.line, np.col, "cannot return a reference to a local variable")`。
   - `tests/refs/test.ps1` 与新增 `.mtm`：补充负例（直接返回局部 `borrow`/`borrow_mut`、条件分支返回、经局部绑定/结构体字段传播、局部数组元素返回）与正例（返回参数借用、返回全局借用、局部借用仅在函数内使用）。
   - 文档同步：`docs/06-low-level-design.md`（+0.1）、`docs/07-traceability.md`（+0.1）、`docs/plan/next-phase-plan.md`（+0.1）、`docs/plan/status.md`（+0.1）。
2. **技术取向**：纯 AST 层的保守局部性传播（may-escape）：`local_origin(borrow/borrow_mut(operand))` 判 operand 是否为本函数局部变量/数组元素/结构体字段；`AST_VAR_DECL` / `AST_ASSIGN` / `AST_FIELD_ASSIGN` 把局部引用来源传播到绑定名与结构体值；`AST_RETURN` 命中即报编译期诊断。不做跨函数/堆别名分析，函数调用结果视为非本函数局部（显式记录为已知边界）。诊断挂在 `return` 节点，双前端共用同一文案片段。
3. **兼容性与影响面**：只拒绝「局部栈引用从函数返回」的悬空模式；参数借用、全局借用、局部借用函数内使用、裸指针 `address()` 逃逸、所有既有代码生成产物零变化。不改变 IR、ABI、CLI 与固定点语义，仅新增编译期拒绝。
4. **被否决方案与理由**：
   - 方案 A（引入完整 borrow checker / 生命周期标注）：违反 ADR-0032 决策 4 与 ADR-0033 约束，复杂度远超 NP-12 范围，否决。
   - 方案 B（在 IR/后端通过栈槽地址比较检测）：违反 I-03「语义解析与类型检查只在前端/IR 生成阶段完成一次」，且丢失准确源码行号，否决。
   - 方案 C（连 `address(local)` 返回一起拒绝）：扩大到 `unsafe` 裸指针边界，与 ADR-0033「创建/传递裸指针是安全的值操作」冲突，且可能误伤既有 unsafe 代码，否决。
5. **验证方式与期望值来源**：红阶段先在 `tests/refs/` 新增负例与正例，确认双前端新负例失败（预期诊断 `cannot return a reference to a local variable`）；绿阶段 `python tools/test.py -c refs` C11 与 L2 全绿、既有无标签程序 `-S` 逐字节不变、L2 12 模块固定点一致、`python tools/verify.py --bootstrap` 全绿。期望值来源：`docs/plan/os-language-plan.md` §3 C4 与 `docs/plan/next-phase-plan.md` §4 NP-12 验收条款。

## 测试计划（先于实现填写）

- 新增用例（`tests/refs/`）：
  - 负例：`err_escape_return_local`（直接 `return borrow(x)`）、`err_escape_return_local_mut`（`return borrow_mut(x)`）、`err_escape_return_branch`（条件分支返回局部借用）、`err_escape_return_via_binding`（经局部 `let r = borrow(x)` 返回）、`err_escape_return_via_field`（经局部结构体字段携带局部引用后返回）、`err_escape_return_local_array`（返回局部数组元素 `borrow(arr[1])`）
  - 正例：`test_escape_param_and_global`（返回参数借用与全局借用）、`test_escape_local_no_return`（局部借用仅在函数内使用并读值）
- 红阶段命令与预期失败：`python tools/test.py -c refs` 与 `python tools/test.py -c refs --compiler bootstrap/l2_stage3.exe`，新增 6 条负例应失败（C11 15/23、L2 15/23，实际以运行输出为准）。

## 验收

- [x] 红阶段：`python tools/test.py -c refs` C11 **17/23（6 failed）**、L2 **17/23（6 failed）**
- [x] 绿阶段：`python tools/test.py -c refs` C11 **23/23 PASS**、L2 **23/23 PASS**
- [x] `python tools/verify.py --bootstrap` 全绿（L2 全量 **618/618 PASS, 0 Failed** Wall 97.6s；L2 12 模块固定点一致 SHA-256 `88CE8633E99FD21BA5BC9AFB47A307FCE9B6CB27EFDC1E7AACB4076BB856CD35`）
- [x] `python tools/gen_ai_index.py` 已更新索引
- [x] 受控文档已 `--bump` 且本卡只升一轮
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `docs/07-traceability.md` FR-32 行追加 TC-0181 用例与实现文件
- [x] `docs/06-low-level-design.md` 补局部逃逸分析诊断条款
- [x] `docs/plan/next-phase-plan.md` NP-12 标记完成
- [x] `docs/plan/status.md` 记录本次实测数字与未验证面
- [x] `docs/plan/os-language-plan.md` C4 行标记 TC-0181 落地（白名单已按实现同步需求补充）
- [x] 本轮 bump 的全部受控文档

## 实际改动 / 偏离项（完成后填写）

- `src/ir/irgen.c`：`check_local_escape` 及辅助函数，在 `lower_function` 入口调用；按标识符名 `strcmp` 匹配。
- `compiler/src/codegen_x64.mtm`：同构 `check_local_escape` 及辅助函数，在 `emit_func` 入口调用；按 `span_eq` 比较标识符文本。
- `tests/refs/`：新增 2 正例 + 6 负例，`test.ps1` 总计 23 条双前端共用。
- 文档升版：`docs/06-low-level-design.md` 0.64、`docs/07-traceability.md` 0.95、`docs/plan/next-phase-plan.md` 0.16、
  `docs/plan/status.md` 0.170、`docs/plan/os-language-plan.md` 0.10（均 +0.1）。
- 与方案偏离：白名单增补 `docs/plan/os-language-plan.md`（原文 C4 行写「局部逃逸分析待开卡」，须同步避免文档漂移）；
  L2 实现调试中发现按源码位置比较会导致同名标识符漏匹配，改为按 `span_eq` 文本比较（与 `find_local_idx` 一致）。
- 已知边界：不做跨函数/堆别名分析；裸指针 `address(local)` 返回仍归 `unsafe` 边界；未执行 `git commit`。
