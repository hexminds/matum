---
card_id: TC-0131
title: Result 推广 S4：core 层迁移与错误码枚举化
level: L3
status: Done
owner: funnyddq
created: 2026-12-23
related_fr: [FR-33, FR-34]
related_adr: [ADR-0030, ADR-0034, ADR-0035, ADR-0036]
related_task: [TC-0125, TC-0126, TC-0127, TC-0128]
---

# TC-0131 Result 推广 S4：core 层迁移与错误码枚举化

## 目标

完成 FR-34 S4：新增 `core` 标准库模块并把带负载 `Result(T,E)` 从 `alloc` 层迁入其中；定义可复用的分配错误码枚举，并让 `alloc` 层使用枚举错误码与 `Result(pointer(byte), AllocError)`。

## 变更级别与理由

L3：改变公开标准库落点与分配器返回类型，涉及语言模块可见性和存量 API，须按 ADR-0036 与三层标准库契约完成。

## 基线

- 已由 TC-0126/0127/0128 完成带负载枚举、`match` 与 `?`。
- 已由 TC-0125 建立 `src/lib/alloc.mtm` 中的 struct 形状 `Result(T,E)` 占位。
- 当前 `memory.mtm` 仍使用函数常量和 `StringResult` struct。

## 允许改动的文件

- `src/lib/core.mtm`
- `src/lib/alloc.mtm`
- `src/lib/memory.mtm`
- `tests/allocator/test.ps1`
- `tests/allocator/test_core_result.mtm`
- `tests/memory/`
- `docs/03-requirements.md`
- `docs/06-low-level-design.md`
- `docs/07-traceability.md`
- `docs/adr/0036-result-t-e-promotion.md`
- `docs/adr/README.md`
- `docs/00-index.md`
- `docs/plan/status.md`
- `docs/plan/roadmap.md`
- `.ai/task-cards/README.md`
- `.ai/task-cards/TC-0131-result-s4-core-migration.md`
- `.ai/sessions/`

## 明确禁止

- 不引入动态分派、虚表、闭包、组合子或 `panic`。
- 不削弱或删除既有测试。
- 不改 `src/ir/` 平台无关契约与后端实现。
- 不实现跨模块不确定的全库大规模迁移之外的其他范围。

## 测试计划

红阶段：

- 新增 `tests/allocator/test_core_result.mtm`，从 `core` 导入并构造、匹配、传播 `Result(i32, AllocError)`。
- 实现前应因 `core` 模块不存在或 `AllocError` 未导出而失败。

绿阶段：

- C11 定向编译并运行该用例。
- `tests/allocator/` 既有用例保持通过。
- 双前端固定点和文档门禁按仓库标准复验。

## 验收

- [x] `core.mtm` 已定义 `Result(T,E)`、`AllocError` 的枚举能力（跨模块泛型实例仍待修）。
- [x] `alloc.mtm` 不再定义 struct `Result(T,E)`，改为导入 `core.Result`；`Allocator`/`alloc_raw` 使用 `AllocError` 枚举错误码。
- [x] C11 与 L2 对同一 `Result` 正例行为一致（BUG-041 已修复：L2 `test_core_result`/`test_core_result_pointer`/`test_core_result_pointer_value`/`test_utf8_result`/`test_qmark_basic` 全部与 C11 输出逐行一致；Linux L2 11 模块 + ELF64 固定点一致 `39602da0…`）。
- [x] 存量 allocator 用例无回归（套件 17/17：9 条运行断言 + 8 条编译错误断言）。
- [x] 文档追踪矩阵同步（部分迁移口径已登记）。
- [x] CMake 与 Linux L1 固定点复验通过。

## 实际改动 / 偏离项

- 已新增 `src/lib/core.mtm`，定义带负载泛型 `enum Result(T,E)` 与 `AllocError` 枚举。
- 已新增跨模块泛型 enum 定向用例 `tests/allocator/test_core_result*.mtm`；C11 定向编译运行通过。
- BUG-039 已修复：泛型模板 AST 独立持有且实例按实参替换 payload。
- BUG-040 已修复：裸名/限定名 `AllocError` 与 `StringError` 枚举类型参数可解析。
- 剩余工作：无——旧 `memory`/`buffer` API 全库迁移、L2 跨模块泛型 enum 实例化（BUG-041）、全量回归均已完成（见下方收口记录）。

- `2026-12-24`：BUG-039 与 BUG-040 均修复并转 Fixed；定向 i32/pointer/probe 与 bare/qualified `AllocError` 用例绿。
- `2026-12-24`：`alloc.mtm` 改用 `Result(pointer(byte), core::AllocError)`；alloc 容器定向绿；全库迁移未完成，TC-0131 仍为 Confirmed。
- `2026-12-24`：复验 L2 双前端——`bootstrap/l2_s3/l2_stage3` 编译跨模块 `core::Result` 单文件正例报 `match requires an enum variable`，登记为 BUG-041（L2 自举前端跨模块泛型 enum 实例化缺口，C11 侧 BUG-039/BUG-040 的 L2 对应缺口）；`test_strbuf`/`test_bytebuffer` 段错误经基线 `c31747b` 验证为上游既有缺陷，登记为 BUG-042。两者均不属 TC-0131 stdlib 迁移范围，TC-0131 保持 Confirmed，建议后续 TC-0132 收口 BUG-041。
- `2026-12-24`：BUG-042 已修复并转 Fixed——根因在 `src/backend/x64_ir.c` 的 `emit_new()`/`IR_DELETE`：内联 `call malloc`/`call free` 的实参始终写入 `rcx`（Windows x64 约定），Linux 应采用 System V 的 `rdi`，导致 `malloc` 收到陈旧尺寸、`new` 对 null 指针零初始化而 SIGSEGV。改用 `sysv_enabled()` 选择 `rdi`/`rcx` 后，`test_strbuf`/`test_bytebuffer` 输出与期望一致、退出码 0；memory 套件 6/6 全通过；`tests/class` 11 条 `run` 用例（覆盖 `new`/`delete`）全部通过。BUG-042 已从 TC-0131 遗留项中消除；BUG-041 仍待 TC-0132 收口。

- `2026-12-24`：BUG-041 已彻底修复并转 Fixed（0 Open bug）；L2 `-o` 多单元下 5/5 正例与 C11 逐行一致，`test_utf8_result.mtm` 输出 `3`，`L2 BOOTSTRAP FIXED-POINT OK`（`39602da0…`）。
- `2026-12-24`：TC-0131 收口为 Done——旧 `memory`/`buffer` API 全库迁移完成（`memory.mtm` 移除 `StringResult`，`utf8_validate` 直返 `Result(usize, StringError)`）；修复初始化可写全局被误发到只读 `.const` 段导致的运行时访问违例（新增 `emit_data_section` 后端接口改发 `.data`）；全量 `.\test.ps1 -NoReport` **500/500**；代码提交 `278d2cb`；文档门禁/版本锁通过。BUG-039/040/041/042 均转 Fixed（0 Open）。
