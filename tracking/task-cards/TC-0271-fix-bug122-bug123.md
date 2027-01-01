---
id: TC-0271
title: 修复 BUG-122（L2 跨单元重载函数签名与 __ov 修饰）与 BUG-123（泛型约束 ns::Trait）
status: Done
level: L2
created: 2026-12-30T09:38:00+08:00
owner: antigravity
---

# TC-0271 — 修复 BUG-122 与 BUG-123

## 目标与范围

修复 `.ai/bug-log.md` 当前全部 2 个 `Open` 缺陷：
1. **BUG-122**：L2 自举编译器跨单元导入自由函数时未保存参数签名/重载后缀，导致 `ab_fn_name` 对跨单元重载函数发出裸符号名而非 `__ov_<tags>`，`resolve_extern_sr_func` 在多个同名跨单元候选时退回 `-1`。
2. **BUG-123**：泛型类型参数约束 `A: Trait` 仅接受单个标识符，拒绝命名空间/别名限定名 `A: ns::Trait`。

## 五要素设计方案

1. **改动点与文件**：
   - **BUG-123（双前端）**：
     - `src/parser.c`：解析 `: Trait` 约束时支持 `ident ('::' ident)*`，复用既有 `join_qualified_name` 归一化。
     - `src/module.c`：`AST_FUNC_DEF` / `AST_EXTERN_DECL` 改写 `func_type_bounds[b]` 时调用 `resolve_type_symbol`，使其解析导入模块别名/命名空间中的 trait。
     - `compiler/src/parser.mtm`：解析 `: Trait` 约束时消费 `('::' ident)*`。
     - `compiler/src/codegen_x64.mtm`：`mono_tp_name_tok` 与 `mono_tp_bound_tok` 均跳过 `::` 段，`mono_tp_bound_tok` 返回最末段 trait 标识符 token。
   - **BUG-122（L2）**：
     - `compiler/src/codegen_x64.mtm`：`StructReg` 新增 `m_ov_off` / `m_ov_len` 并行数组（同步 init/free/realloc）；在 `collect_structs_from_file_mod`（方法置空 `-1/0`，自由函数用 `ab_ty_tag` 生成 `__ov_<tags>` 写入 `sr.names`）；导入 `use_sr.m_*` 到 `cg.fn_*` 时，若同 `m_sidx` 下存在同名其他自由函数则置 `fn_is_overloaded = 1`；`ab_fn_name` 在 `fo < 0 && fn_is_overloaded != 0` 时追加 `sr.m_ov_*` 后缀；`resolve_func_call` 在跨单元同名候选 `hits > 1` 时按实参类型标签匹配候选（先精确匹配，再允许整数宽度差异）。
   - **测试**：
     - `tests/allocator/test_qualified_trait_bound.mtm`：验证 `function on_irq[A: alloc::NonBlockingAllocator](a: A)` 双前端编译运行通过。
     - `tests/modules/`：新增跨单元自由函数重载回归用例（库模块导出同名重载，主模块分别调用两种签名）。
2. **技术取向**：复用既有 `join_qualified_name`、`resolve_type_symbol` 与 `ab_ty_tag`，零新增依赖，最小面改动。
3. **兼容性与影响面**：
   - 仅放宽原来直接报错的 `A: ns::Trait` 语法，不影响既有 `A: Trait` 用法；
   - 非重载跨单元函数 `fn_is_overloaded` 仍为 `0`，输出符号名逐字节不变；
   - 不触及 IR 或不变量 I-01～I-12。
4. **被否决方案及理由**：
   - 方案 B：在 `StructReg` 为每个函数复制完整 AST 参数节点列表。否决理由：内存与维护开销大，且与 `ab_fn_name` 已有 `ab_ty_tag` 规则重复，易产生双份实现漂移。
   - 方案 C：在 `src/parser.c` 中把 `A: ns::Trait` 存为 `::` 字符串并在 `src/module.c` 增加第二套拆分逻辑。否决理由：与 `parser.c` 全仓 `join_qualified_name`（`.` 归一化）及 `resolve_type_symbol` 不一致。
5. **验证方式与期望值来源**：
   - 新增正例/回归用例先复现旧行为失败，修复后 `python tools/verify.py --bootstrap` 全绿（C11 全量、L2 固定点、L2 全量 0 Failed）。
