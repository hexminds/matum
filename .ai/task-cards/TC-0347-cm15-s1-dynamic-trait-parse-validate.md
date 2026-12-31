---
card_id: TC-0347
title: CM-15 S1：零堆 dynamic(Trait) 动态 trait 对象语法解析、对象安全校验与一致性检查（ADR-0077）
level: L2
status: Confirmed
owner: funnyddq
created: 2027-01-01T02:06:00+08:00
adr: ADR-0077
requirements: [FR-33]
---

# TC-0347 — CM-15 S1：零堆 `dynamic(Trait)` 解析、对象安全校验与一致性检查

## 1. 任务目标

依据已批准的 [ADR-0077](../../docs/adr/0077-zero-heap-dyn-trait.md)（`Accepted`）与 [04-tech-selection.md](../../docs/04-tech-selection.md) §4.10，在 **C11 宿主前端**与 **L2 自举前端**同步落地 `dynamic(Trait)` / `as_dynamic(Trait, ptr_or_ref)` 的 **S1 切片**（语法解析、类型表示、对象安全校验、一致性检查与 `8086-rom` 拒绝）。

> 本卡不包含 vtable 数据段发射、值接收者 thunk 跳板及 `dev.method(...)` 间接调用降级（归 **S2**）。

## 2. 五要素设计方案

### 2.1 改动点与白名单文件

- **C11 前端**：
  - `src/tokens.h` / `src/tokens.c` / `src/lexer.c`：新增 `TOK_DYNAMIC`（关键字 `dynamic`）。
  - `src/types.h` / `src/types.c` / `src/ast.h` / `src/ast.c`：新增 `TYPE_DYN_TRAIT`（或 `TYK_DYN_TRAIT`）携带 trait 名，尺寸 16 字节、对齐 8 字节（x64）。
  - `src/parser.c`：解析类型位置的 `dynamic(Trait)` / `dynamic(ns::Trait)`；保持裸 `Trait` 仍报错。
  - `src/ir/irgen.c`：对象安全校验（拒绝泛型方法、空标记 trait）、`as_dynamic(Trait, ptr_or_ref)` 一致性检查（含父 trait 递归校验）、`size_of(dynamic(T)) == 16`、`8086-rom` 目标拒绝。
  - `src/backend/backend_8086.c`：显式拒绝 `dynamic(Trait)`（`"dynamic trait objects are not supported on 8086-rom"`）。
- **L2 自举前端**：
  - `compiler/src/tokens.mtm` / `compiler/src/lexer.mtm`：新增 `TK_DYNAMIC()`。
  - `compiler/src/parser.mtm`：解析类型位置的 `dynamic(Trait)` / `dynamic(ns::Trait)`。
  - `compiler/src/codegen_types.mtm` / `compiler/src/codegen_mono.mtm` / `compiler/src/codegen_x64.mtm`：同步 `TY_DYN()`（16B / align 8）、对象安全校验、`as_dynamic(Trait, ptr_or_ref)` 一致性检查与 `8086-rom` 拒绝。
- **测试**：
  - 新增 `tests/dynamic_trait/` 套件（`test.py` + `meta.json` + 正/负用例，覆盖 `size_of(dynamic(T)) == 16`、裸 `Trait` 拒绝、空标记 trait 拒绝、泛型方法 trait 拒绝、未实现 trait 拒绝、`8086-rom` 拒绝）。

### 2.2 技术取向

- 采纳全称 **`dynamic(Trait)`** 与显式构造 **`as_dynamic(Trait, ptr_or_ref)`**（与 `pointer`/`dereference`/`address`/`function` 一致）。
- 复用既有 `AST_TRAIT_DECL` 注册表与 `ADR-0035`/`ADR-0062` 签名校验逻辑，不另起一套 trait 表。

### 2.3 兼容性与影响面

- 存量 `A: TraitName` 静态单态化泛型完全不受影响。
- `dynamic` 仅作为新关键字保留；当前仓库无冲突标识符（开写前 `git grep` 复核）。

### 2.4 被否决方案及理由

- 否决 `dyn(Trait)` 缩写与裸 `dyn Trait`：违背 Matum 全称关键字风格并增加语法歧义。
- 否决 v1 隐式转型：需要同时改造双前端全部期望类型推导路径；保留后续无痛追加可能。

### 2.5 验证方式与期望值来源

- TDD：先写 `tests/dynamic_trait/` 用例确认红阶段。
- C11 单套件：`python tools/test.py -c dynamic_trait`。
- L2 单套件：`python tools/test.py -c dynamic_trait --compiler bootstrap/l2_stage3.exe`。
- 收口全量：`python tools/verify.py --bootstrap` 退出码 `0`（L2 固定点一致）。

## 3. 验收标准

- [ ] `size_of(dynamic(Writer))` 在双前端均返回 `16`。
- [ ] 裸 trait 名 `w: Writer` 仍报 `trait 'Writer' cannot be used as a type`。
- [ ] 空标记 trait 报 `trait '<T>' is not object-safe: empty marker trait`。
- [ ] 含泛型方法的 trait 报 `trait '<T>' is not object-safe: generic method '<m>'`。
- [ ] 未实现 trait 的具体类型调用 `as_dynamic(Trait, ptr)` 报 `does not implement trait`。
- [ ] `8086-rom` 目标拒绝 `dynamic(Trait)` 报 `dynamic trait objects are not supported on 8086-rom`。
- [ ] `python tools/verify.py --bootstrap` 退出码 `0`。
