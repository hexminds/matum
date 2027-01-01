---
title: TC-0168 extern let S2：只读外部符号与链接脚本纯地址符号（ADR-0047 D7 S2）
doc_id: TC-0168
version: 0.2
status: Done
owner: funnyddq
---

# TC-0168 `extern let` S2：只读外部符号与链接脚本纯地址符号

- **级别**：L2（新增声明修饰符与属性、扩展 IR 只读语义与静态写检查；不触及 I-01～I-12）
- **依赖**：ADR-0047（`Accepted`）、ADR-0033（`Accepted`，`immut` 语义）、TC-0162（S1+S4 已交付）、`docs/plan/next-phase-plan.md` NP-04
- **授权**：2026-12-26 用户选定 NP-04，并明确裁定两项语法：只读用 `extern let immut name: Type;`、纯地址符号用 `#[linker_symbol] extern let name: Type;`。
- **实施状态**：**已完成（2026-12-26）**：C11（`src/ast.h`、`src/parser.c`、`src/ir/ir.h`、`src/ir/irgen.c`、`src/module.c`）与 L2（`compiler/src/ast.mtm`、`parser.mtm`、`codegen_x64.mtm`）双前端锁步落地；`tests/extern_let/` C11 与 L2 均 23/23 PASS，L2 12 模块固定点一致；收口验证数字见 `docs/plan/status.md`。工作区改动未提交（无提交授权）。

## 一句话需求

内核/Atalanta 开发者在 `x64-freestanding` 下声明外部数据符号时，能把「只读外部实体」（`extern let immut`）与「链接脚本纯地址符号」（`#[linker_symbol]`）在类型检查期静态区分，前者禁止任何写入，后者禁止读写值、只允许 `address()` 取址；C11 与 L2 双前端一致。

## 白名单（严格按此范围改动）

- C11：`src/tokens.h`、`src/lexer.c`（如属性名需登记）、`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/module.c`、`src/ir/ir.h`、`src/ir/irgen.c`、`src/backend/x64_ir.c`（仅当 `is_readonly` 需参与诊断/发射时）
- L2 自举前端：`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/backend_8086.mtm`
- 测试：`tests/extern_let/`（`.mtm` 用例、`test.py`、`test.ps1`、`meta.json` 描述同步）
- 文档（正文改动需 `version` +0.1）：`docs/adr/0047-extern-data-and-linker-symbols.md`（D7 S2 措辞定案）、`docs/03-requirements.md`（FR-35）、`docs/05-high-level-design.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/design/keywords.md`、`docs/plan/next-phase-plan.md`、`docs/plan/status.md`
- 记录：`.ai/bug-log.md`（仅新发现缺陷）、`.ai/sessions/SESSION-20261226-XX.md`、`python tools/gen_ai_index.py` 重建索引

## 语法与语义契约

1. **只读外部符号**：`extern let immut name: Type;`（`immut` 位于 `extern` 与 `let` 之间；与 ADR-0033 的 `immut`「只读、不可写透」一致，不与 `const`「绑定不可重赋值」混义）。
   - 允许在 `unsafe` 块/函数内读值、传给 `volatile_read`/`atomic_load` 类只读原语、`address()` 取址。
   - **禁止**任何写入目标（直接 `name = v`、`dereference(address(name)) = v`、`volatile_write`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`）、以及 `borrow_mut(name)`；在语义阶段报 `cannot write to immutable extern variable '<name>'`。
   - 同名重复声明须匹配只读性：`extern let immut x` 与 `extern let x` 冲突报 `conflicting types for extern variable 'x'`。
2. **链接脚本纯地址符号**：`#[linker_symbol] extern let name: Type;`（`Type` 仍须大小/对齐可计算，沿用 S1 的 `byte` 习惯写法）。
   - **只允许** `address(name)`（须在 `unsafe` 内），并允许对所得 `pointer(T)` 做指针运算与比较。
   - **禁止**直接读值、写值、传值给 `volatile_*`/`atomic_*`、`borrow`/`borrow_mut`；报 `linker symbol '<name>' is address-only and cannot be read or written`。取址后经 `pointer(T)` 访问所指向内存（如 BSS 边界清零）仍合法。
   - 后端发射与 S1 完全一致（按需 `EXTERN <name>:<width>`，原名不改名），不产生任何额外存储或重定位差异。
3. **组合**：`#[linker_symbol] extern let immut name: Type;` 合法（语义等价于纯地址符号，禁止读写）；`#[linker_symbol]` 挂非 `extern let` 声明报 `linker_symbol attribute must precede an extern let declaration`。
4. **目标**：`8086-rom` 继续沿用 S1 的显式拒绝；属性与 `immut` 不改变后端平台无关性（I-02）。

## 可判定验收标准

1. `tests/extern_let/` 双前端新增：
   - 正例：`extern let immut` 只读读取（含 `scalar`/`volatile_read` 类别）与 `#[linker_symbol]` 真实链接的 `address(__linker_a)` / `address(__linker_b)` 地址差值断言（差值符合外部汇编相邻符号定义）；
   - 负例：`extern let immut` 直接写、经 `dereference(address(...))` 写、`volatile_write` 写，均报 `cannot write to immutable extern variable '<name>'`；`#[linker_symbol]` 读值、写值均报 `linker symbol '<name>' is address-only and cannot be read or written`；只读性冲突重复声明报 `conflicting types for extern variable '<name>'`；属性误挂报 `linker_symbol attribute must precede an extern let declaration`；
   - 既有 14 条用例断言不弱化、全部保持通过。
2. `python tools/test.py -c extern_let -j 1`（C11）与 `python tools/test.py -c extern_let --compiler bootstrap/l2_stage3.exe -j 1`（L2）全绿。
3. `python tools/verify.py --bootstrap` → `VERIFY OK`：C11 全量 0 Failed、L2 12 模块固定点一致、L2 全量 0 Failed（相对基线无新增失败）。
4. 受控文档同步且 `python tools/verify.py --docs-only` 0 error / 0 未升版。

## 五要素设计方案

1. **改动点与文件**：
   - C11：`src/parser.c` 在 `parse_extern_let` 识别 `immut` 并解析 `#[linker_symbol]` 属性，写入 `ASTNode` 新增标志；`src/ir/irgen.c` 将只读性下传到 `IRGlobal.is_readonly`（S1 已预留字段），新增纯地址符号表并按写/读上下文静态诊断；`src/module.c` 跨模块传播只读性并参与同类型幂等/冲突判定；`src/backend/x64_ir.c` 仅核对 `is_readonly` 不产生新发射形式。
   - L2：`compiler/src/parser.mtm` 识别 `immut` 与 `#[linker_symbol]`，`compiler/src/codegen_x64.mtm` 在 `el_glob_*` 外置标志数组旁新增只读/纯地址标志，并在全局读/写、lvalue 地址、写内建路径上施加与 C11 同样的诊断；`compiler/src/backend_8086.mtm` 保持拒绝。
   - 测试：`tests/extern_let/` 增补正/边/负用例并注册进 `test.py`。
2. **技术取向**：复用 S1 已预留的 `IRGlobal.is_readonly` 与 L2 `el_glob_is_extern` 外置标志模式；语义判定集中在前端/IR 生成阶段（I-03），后端发射契约零变化；`#[linker_symbol]` 作为顶层 `extern let` 的声明属性，与现有 `#[must_use]`/`#[naked]` 的属性解析入口同构，不新增关键字。
3. **兼容性与影响面**：S1 全部既有 `extern let` 代码零变化；`immut` 仅扩展至 `extern let` 声明位置，不改变 ADR-0033 中 `immut` 在 `pointer(immut T)` 内的语义；`#[linker_symbol]` 仅对 `extern let` 生效。影响面限于全局符号表、unsafe 检查、重复声明冲突判定与 `tests/extern_let/`，不触及 12 模块固定点输入之外的语义（仅随编译器自身升级重跑固定点）。
4. **被否决方案**：
   - ① 用 `extern let const` 表达外部数据只读（NP-04 原措辞）：与 ADR-0033 已冻结的 `const` = 绑定不可重赋值语义冲突，需混义特化，否决（用户 2026-12-26 裁定改用 `immut`）。
   - ② 用 `extern let name: void;` 表达纯地址符号：需放宽 S1「类型大小可计算」约束，且 `void` 在全局引用/指针宽度推断上连锁影响大，否决（用户 2026-12-26 裁定用 `#[linker_symbol]`）。
   - ③ 在后端汇编层拦截写操作：违反 I-03（语义只解析一次）且 L2 与 C11 易漂移，否决。
5. **验证方式与期望值来源**：期望值来自 ADR-0047 D7 S2、ADR-0033 决策 6/7 与 NP-04 验收标准。先 TDD 红（新增用例在当前编译器上按预期失败），再 C11 与 L2 锁步实现转绿；收口必跑 `python tools/verify.py --bootstrap`（T4）。

## 剩余 / 风险

- `#[linker_symbol]` 的「真实链接脚本地址差值」用例在本机通过外部汇编相邻 `PUBLIC` 符号模拟链接脚本边界符号，不依赖 GNU ld 链接脚本；真实 ELF 链接脚本场景需在 Linux 宿主复验（记入 `docs/plan/status.md` §2 未验证面）。
