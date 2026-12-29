---
task_id: TC-0230
title: 清理剩余 Open 缺陷 BUG-107 / BUG-108（双前端无参结构体类型别名与 #[align] 诊断列号对齐）
level: L2
status: Done
created: 2026-12-29T18:05:00+08:00
owner: funnyddq
related: BUG-107, BUG-108, FR-37, ADR-0028, ADR-0049
---

# TC-0230 — 清理剩余 Open 缺陷 BUG-107 / BUG-108

## 1. 背景与目标

用户要求清理 `.ai/bug-log.md` 中剩余 Open 缺陷 `BUG-107` 与 `BUG-108`：

1. **BUG-107**：`type Alias = struct { ... };` 的 `size_of` 与字段访问双前端不一致。
   - **C11 根因**：`src/parser.c` `parse_type_decl` 解析无参 `type Alias = struct { ... };` 时只填充 `decl->type_body`，未调用 `struct_registry_register(body, p->path)`，也未设置 `decl->alias_target_type = TYPE_STRUCT` / `decl->alias_target_struct = strdup(body->struct_name)`；导致 `alias_target_type` 保持默认值 `0`（即 `TYPE_INT`），`size_of(Alias)` 返回 `4`，字段赋值报 `unknown field in field assignment`。
   - **L2 根因**：`compiler/src/parser.mtm` `parse_type_decl` 将无参 `type Alias = struct { ... };` 也标记为 `gen_role = 1`（参数化模板），未作为普通 `AST_STRUCT_DECL` 注册；探针实测 `type ActiveT3 = struct { a: i64; b: i64; };` 的 `size_of(ActiveT3)` 返回 `8`（而非 `16`），`let at: ActiveT2; at.x = 5; at.y = 7; println(at.x + at.y);` 输出 `14`（而非 `12`，两字段重叠在偏移 0）。
2. **BUG-108**：既有 `#[align(3)]` 诊断列号双前端不一致。
   - C11 `src/parser.c:3248` 传 `col = 0`（输出 `file.mtm:2: error: ...`）；全文件 109 处 `diag_error` 中 96 处传 `0`。
   - L2 `compiler/src/parser.mtm:2178` 传 `cl`（输出 `file.mtm:2:1: error: ...`）；全文件 89 处 `diag::diag_error` 中 44 处传 `0`（含 TC-0214 全部 `#[cfg]` 诊断）。

## 2. 五要素设计方案

### 2.1 改动点与文件白名单

- `src/parser.c`：`parse_type_decl` 在 `current(p)->type == TOK_STRUCT && decl->type_param_count == 0` 时调用 `struct_registry_register(body, p->path)` 并设置 `decl->alias_target_type = TYPE_STRUCT`、`decl->alias_target_struct = strdup(body->struct_name)`。
- `compiler/src/parser.mtm`：
  1. `parse_type_decl` 在 `tp_count == 0` 且体为 `struct` 时消费 `;`、弹栈 `tp_pop(saved)` 并直接返回 `st`（`sp.tok_idx = name` 的 `AST_STRUCT_DECL` 节点）。
  2. `align attribute requires N to be a power of two between 1 and 16` 诊断调用将列号 `cl` 改为 `0`。
- `tests/cfg/test.py`：
  1. 移除 `err_active_other_attr` 的 `is_l2` `:1:` 特判分支，双端统一精确断言 `file.mtm:line: error: ...`。
  2. 新增 `type_alias_struct` 双前端回归用例，覆盖单字段/双 `i32` 字段/双 `i64` 字段的 `size_of`（期望手工推导：8 / 8 / 16）与 `at.x = 5; at.y = 7; at.x + at.y == 12`（排除偏移重叠）。
- `.ai/bug-log.md`：将 `BUG-107` / `BUG-108` 标记为 `Fixed` 并更新汇总表。
- `.ai/task-cards/TC-0230-fix-bug107-bug108.md`、`.ai/sessions/SESSION-20261229-19.md`、自动生成的 `INDEX.md` / `STATUS.md`。

### 2.2 技术取向

- **BUG-107**：最小对称修法——无参 `type Alias = struct { ... };` 在解析期即注册为普通结构体类型，不改动 IR、后端、泛型模板表（`gen_role=1` 仍专用于 `tp_count > 0` 的参数化模板）。
- **BUG-108**：L2 诊断列号对齐为 `0`，与 C11 `src/parser.c`（96/109 处 `col=0`）及 L2 近期 `#[cfg]` 诊断（44/89 处 `col=0`）保持一致，避免改写 C11 已有 `col=0` 口径。

### 2.3 兼容性与影响面

- 仅影响无参 `type Alias = struct { ... };` 与 `#[align(invalid)]` 错误诊断格式；不影响参数化 `type Box(T) = struct { ... };`、普通 `struct S { ... }`、普通标量/指针别名 `type Alias = i32;`。
- `tests/layout/test.py` 仅断言诊断消息片段，保持兼容。
- `tests/cfg/test.py` 的 `noncfg_baseline_*` SHA-256 不受影响。

### 2.4 被否决方案及理由

- **否决方案 A（BUG-107）**：仅在 `parse_type_decl` 里设置 `alias_target_type = TYPE_STRUCT` 而不注册 `struct_registry_register`。理由：后续 `size_of` 与字段解析查的是 `struct_registry_lookup`，不注册仍会失败或回退到错误大小。
- **否决方案 B（BUG-107）**：在 L2 `mono_expand_type_use` 中为 `tp_count == 0` 的 `gen_role=1` 模板做特殊实例化。理由：需要改 `codegen_x64.mtm` 且仍会导致未使用但需注册的类型在符号表缺失，复杂度远高于直接返回 `AST_STRUCT_DECL`。
- **否决方案 C（BUG-108）**：把 C11 `src/parser.c:3248` 改为传 `ntok->col`。理由：C11 `src/parser.c` 绝大部分诊断（96/109）使用 `col = 0`，单独为一条属性诊断开启列号会破坏 C11 内部一致性。

### 2.5 验证方式与期望值来源

- `python tools/verify.py --bootstrap`（T4：文档门禁 + C11 构建与全量测试 + L2 12 模块固定点 + L2 全量 0 Failed）。
- 期望值来源：
  - `type ActiveT1 = struct { x: i32; };` → `size_of == 8`（裸 struct 默认 8 字节布局，见 ADR-0049 / `BUG-107` 实测 `struct PlainS1 { x: i32; }` = 8）。
  - `type ActiveT2 = struct { x: i32; y: i32; };` → `size_of == 8`；`at.x = 5; at.y = 7; at.x + at.y == 12`。
  - `type ActiveT3 = struct { a: i64; b: i64; };` → `size_of == 16`（两 `i64` 字段共 16 字节）。
  - `err_active_other_attr` → 双前端统一包含 `err_active_other_attr.mtm:2: error: align attribute requires N to be a power of two between 1 and 16`。

## 3. 验收结果

`python tools/verify.py --bootstrap` 全绿（退出码 `0`，`VERIFY OK`）：

- `check_docs`: 0 error / 0 warning
- `doc_version`: 0 error（比对 108 份）
- `gen_ai_index`: OK
- `check_context_budget`: ok
- `docs_site`: 0 error
- C11 全量：49 套件，**891/891 PASS**（0 Failed，99.1s）；其中 `cfg` **46/46 PASS**
- L2 自举固定点：`l2_stage2.exe == l2_stage3.exe`（12 modules），SHA256 `05D7CBF57E404DD3E1C581D7EBE7772C6EB5C72362513CBE1B5CDFCDED122EEE`
- L2 全量复验：49 套件，**697/697 PASS**（0 Failed，115.5s）；其中 `cfg` **46/46 PASS**
