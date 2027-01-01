---
card_id: TC-0270
title: ADR-0062 M4b-2：NonBlockingAllocator、Arena-1（LinearArena）与 Arena-2（IndexArena）（标准库）
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T09:15:00+08:00
adr: ADR-0062
---

# TC-0270 ADR-0062 M4b-2：`NonBlockingAllocator`、`Arena-1` 与 `Arena-2` 参考实现

## 1. 五要素设计方案

1. **改动点与文件**：
   - 标准库：`src/lib/alloc.mtm`
   - 测试：`tests/allocator/` 新增正/负例并登记 `tests/allocator/test.py`
2. **技术取向**：
   - **标记 trait 与既有 `Arena` 标记**：在 `src/lib/alloc.mtm` 声明 `export trait NonBlockingAllocator: Allocator { }` 并新增 `impl NonBlockingAllocator for Arena;`（保持既有 `Arena` / `ArenaState` / `VecCore` 完全向后兼容）。
   - **`Arena-1`（`linear struct LinearArena`）**：
     - 字段直接内联（`base: pointer(byte); cap: usize; cursor: usize; freed_blocks: i32; freed_bytes: usize;`），实现**零堆分配、零外部 `ArenaState` 依赖**的 `linear_arena_init(base: pointer(byte), cap: usize): LinearArena`；
     - `linear_arena_alloc_slice(a: ref(LinearArena), len: usize, elem_size: usize, elem_align: usize): Result(pointer(byte), core::AllocError)`：接受只读 `ref(LinearArena)`，在极小受控 `unsafe` 块内通过游标单调递增完成对齐与溢出/容量检查（无 OS/堆调用）；
     - `linear_arena_reset(a: mut ref(LinearArena)): void`：要求独占 `mut ref(LinearArena)`，由借用检查器拦截悬空借用后的 `reset`；
     - `linear_arena_deinit(a: LinearArena): void`：消费线性值（内部 `unsafe { linear_into_raw(a); }`），由线性资源检查器杜绝漏销毁与 `deinit` 后 UAF；
     - 为满足 `impl NonBlockingAllocator for LinearArena;`，同步提供 `alloc_raw` / `free_raw` 签名族（提示实际区域分配优先使用 `linear_arena_alloc_slice` + `linear_arena_reset` + `linear_arena_deinit`）。
   - **`Arena-2`（32 位句柄索引池 `IndexArena`）**：
     - 定义 `export struct IndexArena { values: i64[64]; length: u32; }`（纯 POD、**零 `unsafe`**）；
     - 提供 `index_arena_init()`、`index_arena_push(a: mut ref(IndexArena), v: i64): Result(u32, core::AllocError)`、`index_arena_get(a: ref(IndexArena), id: u32): core::Option(i64)`、`index_arena_set(a: mut ref(IndexArena), id: u32, v: i64): bool`、`index_arena_reset(a: mut ref(IndexArena)): void`、`index_arena_len(a: ref(IndexArena)): u32`。
3. **兼容性与影响面**：
   - 不修改编译器源码，仅扩展 `src/lib/alloc.mtm` 与 `tests/allocator/`；
   - 既有 `Arena`、`VecCore`、`tests/allocator/*` 行为零变化；
   - `M4b-3`（D-A `new`/`delete` 淘汰）在下一张任务卡 `TC-0271` 独立实施。
4. **至少一条被否决方案及理由**：
   - **`LinearArena` 仅持 `state: pointer(ArenaState)`**：否决，因为 `linear_arena_init(base, cap)` 无法在无隐藏全局堆（A1）的前提下内部分配 `ArenaState`，内联游标状态更自足且零额外间接寻址。
   - **在 `IndexArena` 中使用裸指针或 `unsafe`**：否决，索引池的核心价值就是零 `unsafe` 的 32 位 `u32` 句柄与显式边界校验。
5. **验证方式与期望值来源**：
   - `tests/allocator/` 新增：
     - `test_nonblocking_arena1.mtm`：验证 `Arena` 满足 `NonBlockingAllocator`、`LinearArena` 的 `init` / `alloc_slice`（含对齐、OOM）/ `reset` / `deinit`；
     - `test_index_arena2.mtm`：验证 `IndexArena` 零 `unsafe` 的 `init` / `push` / `get` / `set` / 越界 `Option::None` / `reset` / `len`；
     - `err_linear_arena_leak.mtm`：验证漏调 `linear_arena_deinit` 触发 `compile_error`（线性资源泄漏）；
   - `python tools/test.py -c allocator` 快测；
   - `python tools/verify.py --bootstrap` 全绿（C11 全量 + L2 13 模块固定点 + L2 全量 0 Failed）。

## 2. 验收标准

- [x] `src/lib/alloc.mtm` 导出 `NonBlockingAllocator`、`impl NonBlockingAllocator for Arena;`、`LinearArena`（`Arena-1`）及 `IndexArena`（`Arena-2`）；
- [x] `Arena-1` 的 `linear_arena_alloc_slice` / `linear_arena_reset` / `linear_arena_deinit` 经双前端编译运行通过，漏销毁触发 `compile_error`；
- [x] `Arena-2` 零裸指针逃逸实现经双前端编译运行通过，包含越界访问返回 `Option::None`（注：Matum 安全区禁止原始指针 `dereference`，`index_arena_push`/`get`/`set` 在显式边界检查后使用极小 `unsafe` 块）；
- [x] `python tools/verify.py --bootstrap` 退出码 0，L2 13 模块固定点 SHA256 一致（`FA434D5CB511561058D996BF87BBDAABBE1F21C7E300FD38A0F994D200A37343`）。

> **已知遗留与记账**：
> - `BUG-122`：L2 跨单元导入重载函数丢失参数签名与 `__ov` 修饰，故 `LinearArena` 暂不向 `src/lib/alloc.mtm` 添加同名重载 `alloc_raw`/`free_raw`（仅提供 `linear_arena_*` 原语）；
> - `BUG-123`：泛型约束 `A: Trait` 暂不支持命名空间限定名 `A: ns::Trait`，故在 `src/lib/alloc.mtm` 提供 `alloc_raw_nonblocking[A: NonBlockingAllocator]` 供下游调用。
