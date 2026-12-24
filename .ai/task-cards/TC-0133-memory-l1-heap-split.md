---
card_id: TC-0133
title: memory.mtm L1 堆原语拆分至 alloc.heap 预置模块
level: L2
status: Done
owner: funnyddq
created: 2026-12-24
related_fr: [FR-33, FR-29]
related_adr: [ADR-0030, ADR-0034, ADR-0027]
related_task: [TC-0132, TC-0116, TC-0125]
---

# TC-0133 memory.mtm L1 堆原语拆分至 alloc.heap 预置模块

## 目标

把 `src/lib/memory.mtm`（`module core.memory;`）中的 L1 堆分配原语（`extern malloc/realloc/free` 与 `export unsafe function alloc/dealloc`）拆到新模块 `src/lib/alloc_heap.mtm`（`module alloc.heap;`），使 `core.memory` 只保留 L2 字节操作、L3 借用视图与 usize 溢出助手，符合三层标准库的「core 无堆」边界；双前端预置同步加载，保持既有 L1/L2 固定点与全量套件一致。

## 依据（原文引用）

- FR-33 验收标准：「`alloc` 层容器带显式 `Allocator` 参数，`core` 层保持无堆」
- ADR-0030 约束：「`core` 层不得产生堆分配或 OS 依赖；`alloc` 层经堆钩子（ADR-0027）访问分配器；`std` 层依赖 OS 服务」（`docs/adr/0030-three-tier-stdlib.md:24`）
- ADR-0030 决策 1：「标准库分三层：`core`（无堆、无 OS、纯语言原语与类型）、`alloc`（依赖堆钩子，含 `List`/`Vec`/`HashMap` 等）、`std`（依赖 OS 服务）」
- TC-0132 偏离项 D2 收口结论：切片 4 未纳入 TC-0132，作为可选遗留独立开卡评审

## 变更级别与理由

L2：新增标准库模块、调整预置清单与公开符号归属，触及跨模块契约与 I-05 双前端一致性；不新增语言语义、不改 IR/后端接口、不改不变量本身，ADR-0030 已 Accepted 冻结三层结构，本卡是其在 L1 堆边界上的落地。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/01-charter.md（I-05 / I-06 / I-07 / I-08 / I-10 / I-11）
- [x] docs/03-requirements.md（FR-29 / FR-33）
- [x] docs/adr/0030-three-tier-stdlib.md
- [x] docs/design/memory.md、docs/implementation/memory-implementation.md
- [x] src/lib/memory.mtm、src/lib/buffer.mtm、src/main.c、src/module.c、compiler/src/main.mtm
- [x] tests/modules/test.ps1、tests/memory/test_alloc.mtm、tests/freestanding/test.py

## 允许改动的文件（白名单）

- src/lib/alloc_heap.mtm（新增，`module alloc.heap;`）
- src/lib/memory.mtm
- src/lib/buffer.mtm
- src/main.c（C11 预置清单 6→7）
- src/module.c（`symbol_accessible` 放行 ADR-0027 堆钩子 extern）
- compiler/src/main.mtm（L2 `maybe_add_prelude` 增 `alloc_heap`）
- tests/modules/test.ps1（模块声明断言 13→14 + 分层纯净断言）
- tests/memory/test_alloc.mtm（仅当显式依赖声明需要时）
- tests/freestanding/test.py（纯 core 无堆负例，可选）
- docs/design/memory.md、docs/implementation/memory-implementation.md、docs/plan/status.md（各 +0.1，一轮 `doc_version.py --bump`）
- .ai/task-cards/TC-0133-memory-l1-heap-split.md、.ai/sessions/

## 明确禁止

- 不修改 `compiler/src/ast.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/backend_8086.mtm` 自带的 `extern malloc/realloc/free`（自举编译器独立 extern，不在本次拆分范围）。
- 不改变 `alloc` / `dealloc` / `realloc` 的平台中立签名与语义（`alloc` 失败返回 null；`dealloc(null)` 为 no-op；`realloc(null, n)` 等价 `alloc(n)`）。
- 不削弱或删除既有测试；不把 `core.memory` 的 L2/L3/溢出助手迁走；不引入 `matum::` 命名空间。
- 不改动 ADR-0030 / ADR-0034 正文；显式 `Allocator` trait 重构 `buffer.mtm` 属后续独立任务。
- 遵守 AGENTS.md 红区（不伪造结果、不削弱测试、不跳过门禁、不越权提交）。

## 实现要点

1. 新建 `src/lib/alloc_heap.mtm`：声明 `module alloc.heap;`，承接 `extern malloc/realloc/free` 与 `export unsafe function alloc/dealloc`，并保留头注释说明 L1 归属 `alloc` 层（ADR-0030）。
2. `src/lib/memory.mtm`：删除上述 5 个声明与 L1 段注释，保留 `memcpy` 等字节 `extern`、usize 溢出助手、L2 `memory_*` 包装、L3 `Slice`/`Str`/`CStr`；头注释改为「core 层无堆，L1 堆原语见 alloc_heap.mtm」。
3. `src/lib/buffer.mtm`：`module alloc.buffer;`，新增 `import "alloc_heap";` 显式声明对 alloc.heap 的模块依赖；6 处 `dealloc` / `realloc` 调用保持裸名。原因：parser 不支持 `export extern`，`realloc` 作为 ADR-0027 堆钩子须保持未修饰裸名；裸名调用在 prelude（免修饰）与用户模块图（extern 堆钩子）两条路径下 ABI 一致。相应在 `src/module.c` 的 `symbol_accessible` 对 `is_external && is_heap_hook_name` 放行可见性门禁，仅影响 malloc/realloc/free 三个堆钩子。
4. `src/main.c`：`PRELUDE_MAX_FILES` 6→7，`read_stdio_pair` 增 `alloc_heap.mtm` 并按原顺序插入预置列表；`src/module.c` 无需改动（`is_prelude` 免修饰机制已支持新增预置单元）。
5. `compiler/src/main.mtm`：`maybe_add_prelude` 增 `"alloc_heap"`，与 C11 前端同步（I-05）。
6. 文档门禁前 `python tools/doc_version.py --bump <3 份受控文档>`，只升一轮 +0.1。

## 测试计划（先于实现填写）

- 新增 / 修改的用例：
  - `tests/modules/test.ps1`：扩展 `modules/stdlib_module_declarations` 至 14 文件（含 `alloc_heap.mtm = alloc.heap`）；新增 `modules/core_memory_no_heap`：断言 `src/lib/memory.mtm` 无 `extern function malloc/realloc/free` 与 `alloc/dealloc` 定义，且 `src/lib/alloc_heap.mtm` 含之。
  - 保留 `tests/memory/test_alloc.mtm` 全量断言（裸名兼容）；新增 `tests/freestanding/test.py` 用例 `freestanding/core_memory_no_heap_refs`：仅 `import "memory"` + `Slice` 的 freestanding 产物含 `EXTERN memcpy:PROC`、`PUBLIC kernel_main`，且零 `malloc`/`realloc`/`free` 引用（探测对照：`import "alloc_heap"` + `alloc` 会产生 `EXTERN malloc/realloc/free`，断言具判别力）。
- 红阶段命令与预期失败：先加两条 modules 断言 → `.\test.ps1 -Category modules -NoReport`，预期 `modules/stdlib_module_declarations`（13≠14）与 `modules/core_memory_no_heap` 失败。
- 绿阶段命令：`.\test.ps1 -NoReport` 全绿（≥ 501/501，含新增断言）；`.\bootstrap.ps1 -NoClean -Mode all` L1/L2 固定点一致。

## 验收

- [x] 红阶段：`.\test.ps1 -Category modules -NoReport` → 22/24（2 failed：`stdlib_module_declarations`、`core_memory_no_heap`）
- [x] 绿阶段：`.\test.ps1 -NoReport` → **503/503**（含 `modules/core_memory_no_heap` 与 `freestanding/core_memory_no_heap_refs`）
- [x] `.\bootstrap.ps1 -NoClean -Mode all`：L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047`，与基线逐字节一致）、L2 12 模块固定点一致
- [x] `python tools/check_docs.py`、`python tools/doc_version.py --check`、`python tools/gen_docs_site.py --check` 全 0 error
- [x] 受控文档已升版：`docs/design/memory.md` 0.3、`docs/implementation/memory-implementation.md` 0.3、`docs/plan/status.md` 0.133→0.134（补强用例单独一批）
- [x] 提示音：done（2026-12-24T14:07:20+08:00 收口）

## 实际改动 / 偏离项

- 与「实现要点 3」的偏差：`buffer.mtm` 未采用 `use alloc.heap as heap;` / `heap::` 限定调用。原因：parser 不支持 `export extern`，而 `realloc` 是 ADR-0027 未修饰堆钩子，跨模块限定引用与裸名引用均触发 `symbol 'realloc' is private`。最终采用 `import "alloc_heap";` 显式声明依赖 + 保持裸名调用，并在 `src/module.c` 的 `symbol_accessible` 对 `is_external && is_heap_hook_name` 放行门禁（仅 malloc/realloc/free 三个符号），双路径 ABI 一致。
- `src/main.c` 预置清单 6→7；`compiler/src/main.mtm` 增 `maybe_add_prelude("alloc_heap")`。
- `tests/modules/test.ps1`：`stdlib_module_declarations` 13→14 文件；新增 `core_memory_no_heap` 锁定 core.memory 无堆与 alloc.heap 归属。
- 补强批（提交 `65e3367` 之后）：`tests/freestanding/test.py` 新增 `freestanding/core_memory_no_heap_refs` 产物级断言，`docs/plan/status.md` 升 0.134，全量 503/503。
