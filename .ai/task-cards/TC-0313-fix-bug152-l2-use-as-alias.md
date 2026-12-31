---
id: TC-0313
title: 修复 BUG-152：L2 清单模式支持文件级 use ... as alias 模块别名解析
level: L2
status: Done
owner: funnyddq
created: 2026-12-31T17:56:00+08:00
related: [BUG-152, BUG-151, TC-0312]
---

# TC-0313 — 修复 BUG-152：L2 清单模式 `use ns::mod as alias;` 漏发 `EXTERN`

## 1. 背景与根因

`BUG-151` / `TC-0312` 为清单模式（`--manifest`）登记了 `[[module]].deps` 的模块原名别名（如 `libmod`），但复核覆盖面时发现：当源文件使用 `use repro::libmod as lm;` 重命名别名，且本模块定义同名函数 `foo` 并调用 `lm::foo(x)` 时：

- C11 `matumc` 正常运行并返回退出码 `42`；
- L2 `l2_stage3.exe` 生成 `call foo`（已无自递归），但因 `resolve_import_alias(cg, "lm")` 返回 `ALIAS_NONE()`，`emit_call` 传 `cal_mod = -1` 给 `add_extern_unique_mod`，命中本地同名函数守卫而漏发 `EXTERN foo:PROC`，报 `error: tatum assemble failed`。

**根因**：`compiler/src/codegen_x64.mtm` 在遍历顶层 `AST_USE` 时已经将 `alias -> target`（`lm -> libmod`）存入文件级表 `cg.use_alias_*` / `cg.use_target_*`，但 `resolve_import_alias()` 只查了 `cg.sr.imp_*`，未回退查 `cg.use_*` 映射后再查 `cg.sr.imp_*`。

## 2. 五要素设计方案

### 2.1 改动点与文件白名单

- `compiler/src/codegen_x64.mtm`：
  - 在 `resolve_import_alias()` 中，当 `cg.sr.imp_*` 直接按 `(off, len)` 未命中时，回退查找当前文件 `cg.use_count` 中的 `use_alias_*` 匹配项；命中且目标名与别名不同时，再用 `(use_target_offs, use_target_lens)` 查 `cg.sr.imp_*`（限定 `imp_src_mmod == cg.cur_mod_idx`）。
- `tests/compiler_pkg/test.py`：
  - 新增回归用例 `compiler_pkg/bug152_use_as_same_name`：双模块 `matum.toml`，`mainmod` 使用 `use repro::libmod as lm;`、定义本地 `foo` 并调用 `lm::foo(x)`，断言 L2 编译运行退出码为 `42`。

### 2.2 技术取向

- 最小改动、复用既有数据结构：直接复用 `codegen_x64.mtm` 已解析的 `cg.use_alias_*` / `cg.use_target_*` 文件级表，不在 `driver.mtm` 重复解析 `AST_USE`。
- 所有 7 个 `resolve_import_alias` 调用点（函数调用、符号解析、类型解析等）统一生效。

### 2.3 兼容性与影响面

- 仅在 `cg.sr.imp_*` 直接查找失败时才查 `cg.use_*`，不影响已命中的模块原名/导入别名路径；
- `use` 别名严格保持文件级作用域，不会污染同模块其他文件的 `sr.imp_*` 表；
- 当 `use foo::bar as b;` 中 `bar` 不是模块名时，回查 `sr.imp_*` 仍返回 `ALIAS_NONE()`，无误匹配；
- C11 前端零改动。

### 2.4 被否决方案及理由

- **在 `driver.mtm` 的 `collect_structs_from_file_mod` 中重复遍历 `AST_USE` 并调用 `sr_register_import_alias` 写入 `sr.imp_*`**：
  理由：1) 重复解析已存在于 `cg.use_*` 的信息；2) `sr_register_import_alias` 仅按模块级 `src_mod` 去重而非文件级，同模块内不同文件把同一别名 `x` 指向不同模块时会误报冲突；3) 需要额外改动 `driver.mtm`。

### 2.5 验证方式与期望值来源

- TDD 红灯复现：先添加 `compiler_pkg/bug152_use_as_same_name`，用未修复前的 L2 编译器复现 `tatum assemble failed`（漏发 `EXTERN`）；
- `python tools/verify.py --bootstrap` 退出码 `0`（含文档/协作门禁、C11 全量、L2 15 模块固定点、L2 全量含新增回归用例 0 Failed）。

## 3. 验收标准

- [x] 新增回归用例 `compiler_pkg/bug152_use_as_same_name` 修复前失败、修复后通过（退出码 `42`）；
- [x] `python tools/verify.py --bootstrap` 全绿（L2 15 模块固定点 `F51B7F0D8B8364A712C3A5C0BAA5915F5F62EB8F677AC94D980BE0DA35F8E994`、C11 `1123/1123`、L2 `863/863`）；
- [x] `.ai/bug-log.md` 更新 `BUG-152` 为 `Fixed`，`.ai/sessions/` 写入交接并刷新索引。
