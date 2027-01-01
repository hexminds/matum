---
card_id: TC-0132
title: T-16 ④：三层标准库命名空间分离（core/alloc/std）
level: L2
status: Done
owner: funnyddq
created: 2026-12-24
related_fr: [FR-34]
related_adr: [ADR-0030, ADR-0016, ADR-0017, ADR-0005]
related_task: [TC-0042, TC-0043, TC-0044, TC-0125, TC-0131]
---

# TC-0132 T-16 ④：三层标准库命名空间分离（core/alloc/std）

## 目标

按 ADR-0030 冻结的三层结构，把 src/lib/*.mtm 的模块声明统一为 core/alloc/std 三层前缀，消除「匿名模块」「错层前缀」与「matumc.mtm 占位冲突」三类不一致，并复验双前端固定点（I-05）与全量套件。

## 变更级别与理由

L2：ADR-0030（L3）已 Accepted 冻结三层结构与裁剪规则；本卡是其在 T-16 ④ 的落地切片，不改语言语义，只改模块名（mangling 前缀）与 import 落点。触及 I-05 固定点，须双前端同步后复验。

## 基线（现状盘点）

模块名按 . 分段（ADR-0017 D2 未改 module 名称格式）；import "裸名" 按库搜索路径解析为 <dir>/裸名.mtm（design/keywords.md §3），即 import 按文件名解析，与文件内 module 声明解耦；module 声明只决定符号 <模块名>__<原名> 的 mangling 前缀与 :: 限定名解析。

| 文件 | 现状 module | 现状 import | 三层归类 |
| --- | --- | --- | --- |
| core.mtm | module core; | — | core（无堆/无 OS） |
| memory.mtm | 匿名 | — | core（L2 字节操作 + L3 视图 + L4 错误模型；L1 为堆原语，见切片 4） |
| ByteBuffer.mtm | 匿名 | — | core（纯字节数组辅助，无堆/无 OS） |
| alloc.mtm | module alloc; | import "core"; | alloc（堆钩子） |
| buffer.mtm | 匿名 | import "core"; | alloc（拥有型容器 ByteBuffer/StrBuf/Vec，堆增长） |
| jsonc.mtm | module core.jsonc; | — | alloc（解析树经 new 分配） |
| sys.mtm | module core.sys; | — | std（Windows CRT-free API） |
| stdio_intrinsics.mtm | module core.stdio_intrinsics; | — | std（OS I/O 内建） |
| stdio.mtm | 匿名 | import "stdio_intrinsics"; | std（平台无关 stdio API） |
| stdio_linux.mtm | 匿名 | import "stdio_intrinsics"; | std（Linux 后端） |
| stdio_win.mtm | 匿名 | import "stdio_intrinsics"; | std（Windows 后端） |
| fileio_intrinsics.mtm | 匿名 | — | std（OS 文件内建） |
| fileio.mtm | module core.fileio; | import "fileio_intrinsics"; | std（OS 文件 I/O） |

另有占位冲突（ADR-0030 状态段已登记）：matumc.mtm 与 matumc_linux.mtm（自举编译器入口）声明 module core;，与标准库 core 层同名；按 design/keywords.md §3「模块名须在模块图中唯一」，两者不得同图加载，须在落地时改名。

## 目标设计（module 声明）

| 文件 | 目标 module | 说明 |
| --- | --- | --- |
| core.mtm | module core; | 不变 |
| memory.mtm | module core.memory; | 补声明（切片 1） |
| ByteBuffer.mtm | module core.bytebuffer; | 补声明（切片 1） |
| alloc.mtm | module alloc; | 不变 |
| buffer.mtm | module alloc.buffer; | 补声明（切片 1） |
| jsonc.mtm | module alloc.jsonc; | 纠错层（切片 2，见偏离项 D1） |
| sys.mtm | module std.sys; | 纠错层（切片 2） |
| stdio_intrinsics.mtm | module std.stdio_intrinsics; | 纠错层（切片 2） |
| stdio.mtm | module std.stdio; | 补声明（切片 1） |
| stdio_linux.mtm | module std.stdio_linux; | 补声明（切片 1） |
| stdio_win.mtm | module std.stdio_win; | 补声明（切片 1） |
| fileio_intrinsics.mtm | module std.fileio_intrinsics; | 补声明（切片 1） |
| fileio.mtm | module std.fileio; | 纠错层（切片 2） |
| matumc.mtm / matumc_linux.mtm | module matumc;（或等价非 core 名） | 解除占位冲突（切片 3） |

命名取裸层名前缀 + . 分段子模块（core.memory / std.sys / alloc.buffer），与 ADR-0030 的 core/alloc/std 及 ADR-0017 D2（module 名仍用 .）一致；:: 仅用于源码限定名（如 core::AllocError），不进入 module 声明。

## 允许改动的文件

- src/lib/*.mtm（13 个标准库文件）
- matumc.mtm、matumc_linux.mtm
- compiler/src/*.mtm（import/限定名随 mangling 变更）
- tests/（涉及模块名/限定名的用例）
- docs/（keywords、architecture、adr/0030、requirements、traceability、roadmap、status）
- .ai/task-cards/README.md、.ai/task-cards/TC-0132-t16-4-stdlib-namespace-separation.md
- .ai/sessions/

## 明确禁止

- 不引入 matum:: 根命名空间前缀（ADR-0016 D4 的 matum::* 愿景由 ADR-0030 的三层结构细化为裸层名，不在此卡另起冲突命名；如需 matum:: 须另开 ADR）。
- 不改变语言语义、类型系统、后端指令集或链接方式（仍用 host 工具链）。
- 不实现版本求解/传递依赖/锁写入（属 T-16 ① 包层，另开卡）。
- 不削弱或删除既有测试。
- 不引入隐式注入标准库符号（一律显式 import，ADR-0030 决策 2）。

## 任务分解（切片）

1. 切片 1 — 补匿名模块声明：给 memory/ByteBuffer/buffer/stdio/stdio_linux/stdio_win/fileio_intrinsics 补上按层归类的 module 声明。
2. 切片 2 — 纠错层前缀：core.sys→std.sys、core.stdio_intrinsics→std.stdio_intrinsics、core.fileio→std.fileio、core.jsonc→alloc.jsonc；同步 compiler/src 与 tests 中对这些模块的 import/限定名。
3. 切片 3 — 解除占位冲突：matumc.mtm / matumc_linux.mtm 的 module core; 改名，自举入口符号（main 等）保持原名。
4. 切片 4（可选，评审决定）— memory.mtm L1 堆原语拆分：alloc/realloc/dealloc 与 malloc/realloc/free extern 是否迁到 alloc 层（ADR-0030「core 不得堆分配」）。若纳入，core.memory 只保留 L2/L3 字节操作与视图。
5. 切片 5 — 双前端同步 + 固定点 + 全量复验（T-16 ⑤）：C11 与 L2 前端对同一模块命名一致；L1/L2 自举固定点 SHA256 复验；test.ps1 -NoReport 全量通过（现基线 500/500）。

## 测试计划

- 每个切片落地后先跑 test.ps1 -NoReport（全量）与 bootstrap 固定点，红绿对照。
- 新增/调整模块名相关用例（匿名模块补名、错层前缀纠正后限定名解析、std::sys 等跨模块引用）。
- 负例：core 层文件不得 extern OS 符号或产生堆分配（分层能力正例 + 越层使用负例，I-06）。

## 验收

- [x] 13 个 src/lib/*.mtm 均有按层归类的 module 声明，无匿名模块。
- [x] core/alloc/std 三层前缀与 ADR-0030 一致；无 core.sys/core.fileio/core.stdio_intrinsics/core.jsonc 等错层名残留。
- [x] matumc.mtm / matumc_linux.mtm 不再声明 module core;，自举入口保持原名。
- [x] C11 与 L2 双前端对同一标准库模块命名一致（I-05/I-12）。
- [x] L1/L2 自举固定点 SHA256 复验一致。
- [x] test.ps1 -NoReport 全量通过（≥ 现基线 500/500）。
- [x] 文档门禁 check_docs.py 与版本锁 doc_version.py --check 通过。

## 偏离项 / 风险

- D1（jsonc 层归属）：jsonc 解析树经 new 分配，按 ADR-0030「core 不得堆分配」应归 alloc；但若后续判定其为「语言层纯解析 + 调用方提供分配器」亦可归 core。本卡默认归 alloc.jsonc，实现时以实测与评审结论为准。
- D2（memory.mtm L1 拆分，收口结论：未纳入本卡）：切片 4 经收口评审列为可选遗留，后续独立开卡评审；core.memory 暂保留 L1 堆原语（alloc/realloc/dealloc 与 malloc/realloc/free extern），待后续 alloc 层容器化时拆分。
- D3（import 按文件名解耦）：import "stdio_intrinsics" 仍按文件名解析，mangling 前缀变化不影响 import 串；但自举前端 compiler/src 若用限定名引用 core.sys/core.stdio_intrinsics 等，须同步改 :: 限定名。

- D4（切片 1 阻塞：C11 预置源码级串联约束，已解除）：原 C11 前端 read_stdio_pair()（src/main.c）在源码层把 6 个匿名文件（stdio.mtm + ByteBuffer.mtm + memory.mtm + buffer.mtm + fileio_intrinsics.mtm + 平台 stdio_linux/stdio_win）拼接为单一源码缓冲再解析，而 parser 每条缓冲仅容一条 module 声明（parser.c:2557）。已按候选 B 实施：read_stdio_pair 改为返回 6 个独立文件路径，main() 逐文件 parse_source_to_ast + pre_register_imported_enums，再经新接口 module_load_program_with_prelude()（src/module.c）按文件加载为独立预置模块；预置单元标记 `is_prelude`，与普通库模块一样不施加跨模块符号修饰和可见性门禁，且按原串联顺序合并（emit_order 稳定排序），从而与 L2 maybe_add_prelude 对齐（I-05）并保持既有预置符号 ABI 与生成汇编逐字节不变。候选 A（剥离 module 声明）未采用，因其会破坏双前端命名一致性。

## 实际改动 / 偏离项

- 切片 2（纠错层前缀，已完成）：sys.mtm `core.sys;`→`std.sys;`、stdio_intrinsics.mtm `core.stdio_intrinsics;`→`std.stdio_intrinsics;`、fileio.mtm `core.fileio;`→`std.fileio;`、jsonc.mtm `core.jsonc;`→`alloc.jsonc;`。import 均按文件名解析，mangling 前缀变化不影响 import 串；全库无 `core::sys`/`core::fileio`/`core::stdio_intrinsics`/`core::jsonc` 残留限定名。
- 切片 3（解除占位冲突，已完成）：matumc.mtm / matumc_linux.mtm `module core;`→`module matumc;`。L1 自举入口经 emit_runtime 硬编码名，不受影响；C11 前端对 matumc.mtm 的 mangling 前缀由 `core__` 改为 `matumc__`，消除与 core.mtm 同名冲突。
- 切片 1（补匿名声明，已完成）：7 个匿名文件补齐 `module` 声明——memory.mtm `core.memory`、ByteBuffer.mtm `core.bytebuffer`、buffer.mtm `alloc.buffer`、stdio.mtm `std.stdio`、stdio_linux.mtm `std.stdio_linux`、stdio_win.mtm `std.stdio_win`、fileio_intrinsics.mtm `std.fileio_intrinsics`；C11 预置按文件独立加载（D4 解除），13 个 src/lib/*.mtm 全部有分层 module 声明，tests/modules/test.ps1 新增 `modules/stdlib_module_declarations` 回归断言。
- 切片 4（可选，未纳入本卡）：memory.mtm L1 堆原语拆分列为遗留待评审（D2），后续独立开卡。
- 验证：`.\test.ps1 -NoReport` 501/501（含新增 `modules/stdlib_module_declarations`）；`.\bootstrap.ps1 -NoClean -Mode all` L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047`，与基线 stage1.asm 逐字节一致）、L2 12 模块 `l2_stage2.asm == l2_stage3.asm`；文档门禁 check_docs.py 与 doc_version.py --check 通过。
- 收口：2026-12-24T13:55:22+08:00，切片 1 提交 `0d6653e`，本卡 Done。
