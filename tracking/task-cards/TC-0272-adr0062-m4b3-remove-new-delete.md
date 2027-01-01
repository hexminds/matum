---
card_id: TC-0272
title: ADR-0062 M4b-3：D-A 淘汰 new/delete（双前端报错）并迁移标准库与存量测试
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T09:56:00+08:00
adr: ADR-0062
---

# TC-0272 ADR-0062 M4b-3：D-A 淘汰 `new` / `delete`

## 1. 五要素设计方案

1. **改动点与文件**：
   - 双前端拒绝 `new` / `delete`：
     - C11：`src/parser.c`（`TOK_NEW` 与 `TOK_DELETE`）
     - L2：`compiler/src/parser.mtm`（`"new"` 与 `"delete"`）
   - 标准库迁移：
     - `src/lib/buffer.mtm`（`ByteBuffer.clone`、`StrBuf.clone`）
     - `src/lib/jsonc.mtm`（`import "alloc_heap";`、节点分配/释放 helper、`JsonParser` 改栈上局部）
   - 测试迁移与负例：
     - `tests/class/`（迁移 `test_class_new*.mtm` 与负例断言）
     - `tests/memory/`（迁移 `test_bytebuffer.mtm`、`test_strbuf.mtm`、`test_vec.mtm`）
     - `tests/modules/`（迁移 `test_compat_exit_new_type.mtm`、`test_namespace_types.mtm`、`test_scope_types.mtm`）
     - `tests/must_use/must_use_ok.mtm`、`tests/stack_phase/stack_phase.mtm`
     - `tests/ir_ssa/test_ssa_new_delete.mtm` 与 `tests/ir_ssa/test.py`
     - `tests/freestanding/test.py`（`heap_hook_*` 用例迁移至显式 `malloc`/`realloc`/`free` 调用与 D-A 负例）
2. **技术取向**：
   - **单一拒绝点（前端 parser 层）**：在 C11 `src/parser.c`（`TOK_NEW` / `TOK_DELETE`）和 L2 `compiler/src/parser.mtm`（`"new"` / `"delete"`）直接报 `compile_error`：
     `new/delete are removed; use explicit Allocator (alloc_raw/free_raw or Arena)`
     覆盖全部目标平台（x64 / Darwin / 8086-rom / freestanding）且带精确文件与行列号，无需改动后端。
   - **标准库显式分配**：
     - `src/lib/buffer.mtm` 已导入 `alloc_heap`，`ByteBuffer.clone` / `StrBuf.clone` 直接改用 `alloc(size_of(...))`（判空）与 `dealloc(cast(pointer(byte), copy))`。
     - `src/lib/jsonc.mtm` 导入 `alloc_heap` 与 `memory`，新增 `jsonc_alloc_node()`（`alloc` + `memory_set` 零初始化，避免未初始化字段脏指针）与 `jsonc_free_node()`，`JsonParser` 改为栈上局部变量 `let p: JsonParser; p.init(text);`。
   - **存量测试迁移（遵守 `AGENTS.md` §5）**：
     - 正例保留原测试意图（类构造/默认值/继承、容器深拷贝、模块限定名、栈相位、freestanding unmangled `malloc`/`realloc`/`free` 符号），改用显式 `alloc`/`dealloc` 或栈上变量；
     - `tests/class/` 的原 `new`/`delete` 负例与新增 D-A 负例断言新诊断文案 `new/delete are removed; use explicit Allocator (alloc_raw/free_raw or Arena)`。
3. **兼容性与影响面**：
   - 这是 `ADR-0062` 已批准的破坏性语言变更（D-A）：任何仍使用 `new` / `delete` 的代码将立即编译失败并指向替代方案。
   - 不改动 `src/ir/` 或后端 `x64_ir.c` / `backend_8086.c`（保留历史 `AST_NEW`/`AST_DELETE` 节点定义与代码生成分支以便最小改动面；若后续单独清理死代码可另开 L2 卡）。
   - `malloc`/`realloc`/`free` 仍保持 unmangled 保留符号契约（`ADR-0027`）。
4. **至少一条被否决方案及理由**：
   - **保留 `unsafe { new ... / delete ... }`（方案 D-B）**：否决，`ADR-0062` 用户已拍板选 D-A，彻底移除隐式全局堆入口。
   - **在 `src/ir/irgen.c` + `backend_8086.c` + `codegen_x64.mtm` 多处分别拦截**：否决，在双前端 `parser` 单点拦截更集中、覆盖所有目标且不会漏掉 `8086-rom` 或 `--ast`/`--ir` 路径。
5. **验证方式与期望值来源**：
   - 快测：`python tools/test.py -c class`、`memory`、`jsonc`、`modules`、`must_use`、`stack_phase`、`freestanding`、`ir_ssa`；
   - 收口：`python tools/verify.py --bootstrap` 退出码 0（C11 全量 + L2 13 模块固定点 + L2 全量 0 Failed）。

## 2. 验收标准

- [x] 双前端对 `new` 与 `delete` 均报 `new/delete are removed; use explicit Allocator (alloc_raw/free_raw or Arena)`；
- [x] `src/lib/buffer.mtm` 与 `src/lib/jsonc.mtm` 不再使用 `new` / `delete`，`memory` / `jsonc` 套件全绿；
- [x] 全部受影响存量测试按 `AGENTS.md` §5 完成最小面迁移或负例断言更新，无静默删测；
- [x] `python tools/verify.py --bootstrap` 退出码 0，L2 13 模块固定点 SHA256 一致（`407BAC2EE00BA8184EA7FE5D5F6FCD777E5FE4B6345113EA5B7DCBF884BDD613`）。
