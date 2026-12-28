---
card_id: TC-0218
title: L2 StructReg 定长表改为 realloc 动态倍增扩容并消除静默截断
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [NFR-03]
related_adr: [ADR-0055]
related_task: [T-08, T-16]
---

## 目标

消除 `compiler/src/codegen_x64.mtm` 中 `StructReg` 剩余 7 组定长表的硬编码上限与静默截断风险（`BUG-111` 的治本后续卡）：

| 表组 | 数组数 | 初始容量 | 新容量字段 |
| --- | --- | --- | --- |
| `m_*`（方法/函数签名与 sret 元数据） | 13 | 2048 | `m_cap` |
| `ed_*`（跨单元 extern 声明） | 4 | 512 | `ed_cap` |
| `imp_*`（导入别名与边） | 6 | 256 | `imp_cap` |
| `en_*`（枚举注册） | 3 | 256 | `en_cap` |
| `ev_*`（枚举成员） | 4 | 1024 | `ev_cap` |
| `str_fn_*`（返回 String 函数） | 2 | 512 | `str_fn_cap` |
| `exp_sym_*`（export_name 去重表） | 2 | 512 | `exp_sym_cap` |

全部改为沿用既有 `sr_ensure_fld_cap` 模式的 `realloc` 倍增扩容；若 `realloc` 返回 `null`（OOM），走 `diag::diag_error` 显式报错（禁止静默丢弃或继续写入）。

## 依据（原文引用）

- `TC-0217` / `BUG-111`：硬编码 `512` 导致 `compiler/matum.toml` 1,074 个函数中 `sys::write_file` 被静默丢弃，引发 `0xC0000005`。
- `compiler/src/codegen_x64.mtm:857`：已有 `sr_ensure_fld_cap` 动态倍增扩容先例。
- `AGENTS.md` §4：分配失败必须走诊断路径，不许静默返回继续跑。

## 变更级别与理由

L2：修改自举前端 `compiler/src/codegen_x64.mtm`（影响 L2 固定点），无公开 API/IR/CLI 变更。

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`
- `.ai/task-cards/TC-0218-structreg-dynamic-growth.md`
- `.ai/sessions/SESSION-20261229-07.md`

## 明确禁止

- 不修改 `src/`、`src/lib/`、`tests/` 既有断言。
- 不触碰 `st_*` / `sym_*`（容量已 8192 / 16384，留待按需扩容卡）。

## 设计方案（五要素）

1. **改动点与文件**：仅改 `compiler/src/codegen_x64.mtm`：为 `StructReg` 增加 7 个 `*_cap: i32` 字段并在 `struct_reg_init` 初始化；在 `sr_ensure_fld_cap` 后新增 7 个 `sr_ensure_*_cap(sr, extra)` 辅助（`realloc` 倍增 + 失败 `diag::diag_error` 返回 `-1`）；替换全部 9 处硬编码写入守卫。
2. **技术取向**：严格跟随既有 `sr_ensure_fld_cap` 风格，不引入新依赖或泛化宏。
3. **兼容性与影响面**：初始容量与 `TC-0217` 后完全一致，零额外内存开销；只有超过初始容量时才触发 `realloc` 倍增；OOM 时走诊断路径终止。
4. **被否决方案及理由**：
   - 否决仅把数字统一改成 `16384`：仍属定长硬上限，未来大型项目（如 `atalanta`）还会撞线且浪费小项目内存。
   - 否决超限静默 `return`：正是 `BUG-111` 的根源。
5. **验证方式与期望值来源**：
   - `python tools/bootstrap.py --mode l2 --no-build` 12 模块固定点一致；
   - `python tools/verify.py --bootstrap` 全绿（C11 全量 + L2 固定点 + L2 全量 0 FAIL）；
   - 通过临时把 `m_cap`/`en_cap`/`ev_cap`/`imp_cap` 初始值压小验证真实触发 `realloc` 扩容路径（验证后恢复初始值再跑收口）。

## 验收

- [x] `StructReg` 的 7 组表全部改为 `*_cap` 动态倍增扩容，代码中不再有 `sr.m_count < 2048` / `sr.ed_count < 512` / `sr.imp_count < 256` / `sr.en_count < 256` / `sr.ev_count < 1024` / `sr.str_fn_count >= 512` / `sr.exp_sym_count < 512` 硬编码截断。
- [x] `realloc` 扩容路径经低初始值探针实跑验证（7 组表全压至初始容量 `4`，`python tools/bootstrap.py --mode l2 --no-build` 一次通过固定点 `EE99177EB53CE11479A1B7E0493EF59B33FAA447D731B26FF69D65A83F6D461C`）。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 **887/887**、Wall 150.3s；L2 12 模块固定点 `CC44E784E3EBCD4199B4660F28FA953AFD43D71B4AD1849DE85809A1004A3886`；L2 **693/693**、Wall 166.4s → `VERIFY OK`）。
- [x] `.ai/sessions/SESSION-20261229-07.md` 记录完成情况。
