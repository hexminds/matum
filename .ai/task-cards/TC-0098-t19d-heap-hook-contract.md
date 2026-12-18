---
card_id: TC-0098
title: T-19d 堆钩子契约（malloc/realloc/free 保留符号 + new/delete/String 接线 + 未提供分配器诊断，双前端同步）
level: L2
status: Done
owner: funnyddq
created: 2026-12-18
related_fr: [FR-11, FR-13, FR-28, FR-30]
related_adr: [ADR-0027]
related_task: [T-19]
---

# TC-0098 T-19d 堆钩子契约

## 目标

按 ADR-0027 的可执行边界，在 C11 前端（`src/`）与 L2 自举前端（`compiler/src/`）同步落地 x64 裸机堆钩子契约：

1. `malloc`/`realloc`/`free` 冻结为未 mangled 的运行时分配器保留符号，不参与 `<模块>__<原名>` 名字改编（与 `memcpy`/`memmove` 同族）。
2. 签名冻结（Win64 ABI）：`malloc(size: u64): pointer(byte)`；`realloc(ptr: pointer(byte), new_size: u64): pointer(byte)`（`realloc(null, n)` ≡ `malloc(n)`）；`free(ptr: pointer(byte))`（`free(null)` no-op）。
3. 接线：`new T` → `malloc(size_of(T))`；`delete p` → `free(p)`；`String` 扩容 → `realloc(p, new_cap)`。均以 IR 调用符号表达，不新增汇编方言/寄存器名（I-02）。
4. 链接规则（`x64-freestanding`）：不发射宿主桩、不引用 `GetProcessHeap`/`HeapAlloc`/`HeapReAlloc`/`HeapFree`，改为发射对未 mangled `malloc`/`realloc`/`free` 的引用；用户二选一提供——Matum 源顶层定义同名函数（识别为分配器定义，发射为未 mangled PUBLIC）或 `extern` 声明 + 外部汇编/对象提供。
5. 诊断（`x64-freestanding`）：使用 `new`/`delete`/堆 `String` 而当前编译单元既未定义也未 `extern` 声明对应分配器时，报 `compile_error`，文案含 `freestanding target requires custom allocator (malloc/free) or avoid heap allocation`；链接期未定义符号仅作兜底。
6. `win64` 宿主目标行为不变（仍发射宿主桩）。
7. `8086-rom`：维持 FR-28 既有拒绝，不新增 16 位堆钩子。
8. 双前端同步实现，`bootstrap.ps1` 固定点复验通过。

## 依据（原文引用）

- `documents/adr/0027-heap-hook-contract.md`（Accepted，2026-12-18 批准）决策第 1～8 条：「`malloc`、`realloc`、`free` 为语言运行期分配器 ABI 的保留名，不参与 `<模块>__<原名>` 名字改编」「`realloc(null, n)` 语义等价于 `malloc(n)`」「`free(null)` 为 no-op」「`new T` → `malloc(size_of(T))`…`String` 扩容 → `realloc(p, new_cap)`」「`x64-freestanding` 下后端不发射宿主桩…改为发射对未 mangled `malloc`/`realloc`/`free` 的引用」「报 `compile_error`，文案含 `freestanding target requires custom allocator (malloc/free) or avoid heap allocation`」「win64 宿主目标行为不变」「8086-rom 维持 FR-28 既有拒绝」。
- `documents/03-requirements.md` FR-11（`new`/`delete`）、FR-13（函数与调用约定，分配器签名 ABI）、FR-28（8086-rom 拒绝）、FR-30（x64 裸机目标与 OS 原语）。
- ADR-0027「不变量合规检查」：I-02 / I-03 / I-05 / I-06 / I-10 均受影响，实现须逐项满足。

## 变更级别与理由

L2（红区）：冻结语言运行期分配器 ABI 的保留符号与签名，触及语义检查（分配器符号存在性解析）、名字改编（保留名豁免）、IR 接线（`String` 扩容 → `realloc`）、x64 后端（freestanding 下宿主桩/引用发射切换）与自举前端（`codegen_x64.mtm`）。已有 Accepted ADR-0027 授权（I-10）。双前端同步（I-05）强制本卡不可拆分。

## 加载的上下文

- [x] AGENTS.md（含红区与不变量）
- [x] documents/adr/0027-heap-hook-contract.md（本卡授权边界）
- [x] documents/plan/status.md（v0.109，最近实测 388/395）
- [x] documents/plan/roadmap.md（T-19 行）
- [x] documents/03-requirements.md（FR-11、FR-13、FR-28、FR-30）
- [x] documents/06-low-level-design.md（名字改编与保留符号、调用约定）
- [x] documents/process/task-card.md（模板）
- [x] src/backend/x64_ir.c（`new`/`delete` lowering 与 freestanding 下宿主桩跳过发射）
- [x] src/backend/backend_masm.c（宿主堆桩 `malloc`/`realloc`/`free`）
- [x] src/ir/irgen.c（`new`/`delete` 调用 lowering）
- [x] compiler/src/codegen_x64.mtm（自举前端同步面）
- [x] tests/freestanding/、tests/os_primitives/（测试结构与 freestanding 编译）
- [x] .ai/task-cards/TC-0097-t19c-restricted-function-pointers.md（同级别 L2 任务卡格式参考）

## 允许改动的文件（白名单）

- `src/ir/irgen.c`（分配器符号存在性检查、`new`/`delete`/`String` 扩容接线、诊断）
- `src/backend/x64_ir.c`（freestanding 下分配器引用发射，宿主桩发射切换）
- `src/backend/backend_masm.c`（仅当宿主桩发射路径需要参数化时，默认不改）
- `compiler/src/codegen_x64.mtm`（自举前端同步：保留符号豁免、存在性检查、接线、诊断）
- `compiler/src/backend_8086.mtm`（8086-rom 维持拒绝，如需显式校验则补断言，不改语义）
- `tests/freestanding/` 或 `tests/os_primitives/`（正例 + `compile_error` 负例 + `test.ps1` 登记）
- `.ai/task-cards/TC-0098-*.md`（本卡）
- `.ai/sessions/SESSION-20261218-*.md`（交接记录，新建）
- 受控文档（各 `+0.1`）：`documents/03-requirements.md`（FR-11/FR-30 用例数）、`documents/07-traceability.md`、`documents/plan/roadmap.md`（T-19 状态）、`documents/plan/status.md`（数字）、`documents/06-low-level-design.md`（保留符号表 + 接线约定）

## 明确禁止

- 不得引入属性式全局分配器注册（`#[global_allocator]`）、`Allocator` trait 体系或函数指针接线——那是 next-gen 三层 stdlib 的长期项（ADR-0030）。
- 不得引入运行期晚绑定（函数指针/注册表）分配器。
- 不得在 IR 层引入汇编方言文本、寄存器名、段名或 ABI 常量（I-02）。
- 不得改动 `win64` 宿主目标的宿主桩行为（ADR-0027 决策第 6 条）。
- 不得为 `8086-rom` 新增堆钩子（FR-28 维持拒绝）。
- 不得实现泛型/SSA IR/三层 stdlib/UEFI/unsafe 等 L3 项。
- 不得自行 `git commit`（提交需用户另行授权）。

## 实现要点

1. **保留符号识别（`src/ir/irgen.c` / 名字改编路径）**：把 `malloc`/`realloc`/`free` 加入保留符号表；Matum 源顶层定义的这三个名字的函数/`extern` 声明发射为未 mangled 符号，豁免 `<模块>__<原名>` 改编。
2. **存在性检查（`src/ir/irgen.c`）**：`x64-freestanding` 下，`new T`/堆 `String` 检查 `malloc`（扩容另查 `realloc`）、`delete p` 检查 `free` 是否在当前编译单元「已定义或已 extern 声明」；缺失时报 `compile_error`（文案见 ADR-0027 决策第 5 条）。检查只在语义/`irgen` 阶段完成一次（I-03）。
3. **接线（`src/ir/irgen.c`）**：`new T` → `malloc(size_of(T))`；`delete p` → `free(p)`；`String` 扩容改走 `realloc(p, new_cap)`（若现状为 malloc+copy，则替换）。
4. **发射（`src/backend/x64_ir.c`）**：`x64-freestanding` 下不发射宿主桩，改为发射对未 mangled `malloc`/`realloc`/`free` 的引用；`win64` 宿主路径保持现状（仍发射宿主桩）。
5. **8086 拒绝**：维持 FR-28 既有拒绝，不新增 16 位堆钩子。
6. **自举同步（`compiler/src/codegen_x64.mtm`）**：保留符号豁免、存在性检查、接线与诊断同口径；固定点复验。
7. **测试（`tests/freestanding/` 或 `tests/os_primitives/`）**：正例（用户定义 `malloc`/`free` 后 `new`/`delete`/`String` 正常，`realloc` 扩容）、负例（用堆未提供分配器 → `compile_error` 断言诊断片段）；`test.ps1` 登记。

## 测试计划（先于实现填写）

- 新增用例：正例（自定义 `malloc`/`free` 后 `new`/`delete`/`String` 正常，`realloc` 扩容）与负例（freestanding 用 `new`/`delete`/堆 `String` 未提供分配器 → 断言诊断片段）。
- 红阶段：只落测试（`test.ps1` 登记 + 用例文件），预期新增用例 FAIL（当前 freestanding 下未定义符号或诊断缺失），原有 freestanding/os_primitives 用例保持 PASS。
- 绿阶段：实现后对应套件全绿。

## 验收

- [x] 红阶段：新增用例先失败且原有用例不回退
- [x] 绿阶段：`freestanding`/`os_primitives` 对应用例全绿
- [x] `.\test.ps1 -NoReport` 全量通过（或按实测数字如实记录，含宿主环境阻塞说明）
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点复验通过（12 模块 SHA256 一致）
- [x] `--ir` 可观察 `new`/`delete`/`String` 扩容的 `call malloc`/`call free`/`call realloc` 符号接线（I-02）
- [x] freestanding 未提供分配器时报 `compile_error`，文案含 `freestanding target requires custom allocator (malloc/free) or avoid heap allocation`（I-06）
- [x] 8086-rom 对 `new`/`delete`/`String` 维持显式拒绝（FR-28）
- [x] 受控文档已 `--bump` 且本卡只升一轮；`doc_version.py --check` 0 error、`check_docs.py` 0 error/0 warning
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/plan/roadmap.md` — T-19 状态推进（① 语言原语清单全部落地）
- [x] `documents/plan/status.md` — 实测数字 + TC-0098 摘要
- [x] `documents/03-requirements.md` — FR-11/FR-30 验收标准补充堆钩子用例
- [x] `documents/07-traceability.md` — FR-11/FR-30 行补充堆钩子用例（TC-0098）
- [x] `documents/06-low-level-design.md` — 登记保留符号表 + `new`/`delete`/`String` 接线约定

## 实际改动 / 偏离项（完成后填写）

实现与测试已分别在提交 `8e5069c`（实现）与 `0e12570`（红阶段测试）落地，ADR-0027 在 `ffe3c52` 已 Accepted。实际改动与任务卡实现要点一致，无偏离项：

- **保留符号（`src/ir/irgen.c` / 自举 `compiler/src/codegen_x64.mtm`）**：`malloc`/`realloc`/`free` 纳入保留符号表，顶层同名定义/`extern` 声明发射为未 mangled、可 PUBLIC 符号，豁免 `<模块>__<原名>` 改编（与 `memcpy`/`memmove` 同族）。
- **存在性检查**：`x64-freestanding` 下 `new`/`delete`/堆 `String` 检查 `malloc`/`realloc`/`free` 是否在当前编译单元「已定义或已 `extern` 声明」，缺失时报 `compile_error`，文案含 `freestanding target requires custom allocator (malloc/free) or avoid heap allocation`；检查在语义/irgen 阶段一次完成。
- **接线**：`new T` → `call malloc(size_of(T))`；`delete p` → `call free(p)`；`String` 扩容 → `call realloc(p, new_cap)`。
- **发射**：`x64-freestanding` 不发射宿主桩、不引用 `GetProcessHeap`/`HeapAlloc`/`HeapReAlloc`/`HeapFree`，改发射对未 mangled `malloc`/`realloc`/`free` 的引用；`win64` 宿主目标行为不变；`8086-rom` 维持 FR-28 显式拒绝，不新增 16 位分配器。
- **测试**：`tests/freestanding/` 新增 3 条——`heap_hook_unmangled_symbols`（正例，PUBLIC 未 mangled + `call` 接线）、`heap_hook_missing_malloc`/`heap_hook_missing_free`（负例，缺分配器 `compile_error` 诊断片段）。

实测：`.\test.ps1 -NoReport` 全量 **398/398 通过（0 失败）**，`freestanding` **9/9**；`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` **12 模块 SHA256 固定点一致**。
