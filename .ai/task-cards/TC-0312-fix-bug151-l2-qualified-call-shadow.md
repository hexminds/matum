---
id: TC-0312
title: 修复 BUG-151：L2 清单模式登记 [[module]].deps 模块别名并防止限定调用回退至本地同名函数
level: L2
status: Done
owner: funnyddq
created: 2026-12-31T17:50:00+08:00
related: [BUG-151, TC-0311]
---

# TC-0312 — 修复 BUG-151：L2 限定调用同名遮蔽栈溢出

## 1. 背景与根因

在 `TC-0311` 拆分 `asm_buf.mtm` 时发现并登记 `BUG-151`：当清单模式（`--manifest`）下的模块 `mainmod` 定义了本地函数 `foo`，同时通过 `libmod::foo(x)` 调用被依赖模块 `libmod` 的同名公开函数时：

- C11 `matumc` 正确调用 `libmod::foo` 并返回 `42`；
- L2 `l2_stage3.exe` 却生成了 `call mtm_m1__foo`（自递归，无 `EXTERN foo:PROC`），运行即触发栈溢出（`0xC00000FD`）。

**根因定位（两处耦合）**：

1. `compiler/src/driver.mtm` 在 `--manifest` 模式下（L2829–2862）仅给硬编码的 `"sys"` 调用了 `sr_register_import_alias`，**从未**为 `[[module]].deps` 登记模块名别名；导致 `resolve_import_alias(cg, "libmod")` 返回 `ALIAS_NONE()`。
2. `compiler/src/codegen_x64.mtm` 的 `resolve_func_call`（L5909）在 `qm == ALIAS_NONE()` 时直接剥离限定符并回退到按裸名匹配本地函数表 `0 .. fn_local_count`，静默命中本模块同名函数 `foo`。
3. 附加：`emit_call`（L9497）在 `dst_mod == 0` 时因 `fn_ext_mod == -1` 与 `add_extern_unique_mod` 的 `mod_idx < 0 && is_defined_func` 哨兵碰撞，导致同名时漏发 `EXTERN foo:PROC`。

## 2. 五要素设计方案

### 2.1 改动点与文件白名单

- `compiler/src/driver.mtm`：
  - 新增模块级数组 `g_man_dep_src[128]` / `g_man_dep_dst[128]` / `g_man_dep_cnt`；
  - 在 `load_manifest_sources` 验证依赖边处（`mono_imp_add_dep` 旁）记录 `(dep_src_mod[d], found)`；
  - 在 `main` 初始化 `sr` 后（`has_manifest != 0` 分支），按 `g_man_dep_*` 调用 `codegen_x64::sr_register_import_alias` 登记 `[[module]]` 依赖模块名别名。
- `compiler/src/codegen_x64.mtm`：
  - `resolve_func_call`（L5909）：当 `callee.kind == AST_FIELD()` 且 `callee.flags != 0`（显式 `::` 限定）而 `qm == ALIAS_NONE()` 时不再回退至本地裸名函数；
  - `emit_call`（L9497）：当 `em_e < 0 && cal_mod >= 0` 时向 `add_extern_unique_mod` 传入 `cal_mod`（避免 `mod_idx == 0` 哨兵碰撞漏发 `EXTERN`）。
- `tests/compiler_pkg/test.py`：
  - 新增回归用例：双模块 `matum.toml`，`mainmod` 定义本地 `foo` 并通过 `libmod::foo(x)` 调用 `libmod` 的同名 `foo`，断言 L2 编译运行退出码为 `42`（修复前为 `0xC00000FD`）。

### 2.2 技术取向

- 最小改动、根因修复：在清单解析阶段把已验证的 `[[module]].deps` 同步进 `StructReg` 的 `imp_*` 别名表，复用既有 `resolve_import_alias` / `sr_find_sym_in_mod` / `resolve_func_call` 路径。
- 不改变任何现有 `import "xxx" as yyy;` 单文件/库导入语义。

### 2.3 兼容性与影响面

- 仅修正 L2 `--manifest` 模式下 `mod::fn(...)` 的作用域解析；
- C11 前端零改动。

### 2.4 被否决方案及理由

- **仅在 `resolve_func_call` 中对 `callee.flags != 0` 返回 `-1`，不在 `driver.mtm` 注册 `deps` 别名**：
  理由：虽然能避免自递归，但 `emit_call` 仍不知道 `libmod::foo` 的所属模块（`sym_owner_mod` 在同名时仍可能误选本模块），无法真正修复跨模块同名调用。

### 2.5 验证方式与期望值来源

- `tests/compiler_pkg/test.py` 新增回归用例通过（修复前复现 `0xC00000FD`，修复后期望退出码 `42`）；
- `python tools/verify.py --bootstrap` 退出码 `0`（含文档/协作门禁、C11 全量、L2 15 模块二进制固定点、L2 全量 0 Failed）。

## 3. 验收标准

- [x] `mainmod` 定义本地 `foo` 并调用 `libmod::foo(x)` 在 `libmod` 为 `mod_idx == 0` 及 `mod_idx > 0` 两种情况下均返回 `42`；
- [x] `tests/compiler_pkg/test.py` 新增回归用例通过；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`。

## 4. 实测验证

- `python tools/verify.py --bootstrap`：**`VERIFY OK`**（`194.92s`）
  - L2 15 模块二进制固定点：`l2_stage2.exe == l2_stage3.exe`（SHA256: `B759FC7FE822605FB0CA31AAAB6175F92E45FB8F8A732B9FDECF1BFAF731BD32`）
  - `test (release)`：`60 suites | 1122/1122 passed | 0 failed`（含 `compiler_pkg 36/36`）
  - `test (L2)`：`60 suites | 862/862 passed | 0 failed`（含 `compiler_pkg 36/36`）
