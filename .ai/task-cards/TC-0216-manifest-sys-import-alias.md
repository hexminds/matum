---
card_id: TC-0216
title: 修复清单模式下 import "sys" 未登记别名导致跨模块枚举误编（BUG-110）
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

根治 `BUG-110`：L2 驱动在 manifest（`--manifest`）模式下检测到源单元含 `import "sys"` 并自动追加 `src/lib/sys.mtm` 时，未向 `StructReg` 登记 `"sys"` 导入别名（仅登记了 `sys -> core` 的隐式边），导致 `compiler/src/main.mtm` 中 `sys::StdStream::OUT` / `sys::StdStream::ERR` 无法被 `resolve_import_alias` 解析，落入空指针解引用 `mov rax, qword ptr [rax]`（运行时 `0xC0000005`），阻塞 `TC-0215`。

修复后：
- 清单模式下每个含 `import "sys"` 的源单元均登记 `"sys" -> (dst_mod=g_manifest_sys_unit, dst_mmod=-1)` 别名；
- `bootstrap/driver.asm` 的 `out_bytes` / `err_bytes` 在调用 `std_handle` 前正确发射 `mov rax, 1` / `mov rax, 2`；
- `os_primitives_l2`（16 条）与 `unsafe_l2`（7 条）全部转绿，`python tools/verify.py --bootstrap` 全绿，解除 `TC-0215` 阻塞。

## 依据（原文引用）

- `.ai/bug-log.md` `BUG-110`：已复现 `bootstrap/l2_stage3.exe --compile` 与 `bootstrap/l2_stage3.exe -S -c out.asm tests/unsafe/err_deref_not_unsafe.mtm` 均以 `0xC0000005` 崩溃；`bootstrap/driver.asm` 的 `out_bytes PROC` / `err_bytes PROC` 均发射 `mov rax, qword ptr [rax]`。
- `compiler/src/codegen_x64.mtm:959`：`ALIAS_NONE()` 为 `-2`，`-1` 是 `src/lib` 库单元的合法 `mod_idx`。
- `compiler/src/main.mtm:2730-2737`：manifest 模式下跳过 `resolve_all_imports`，只为 `sys -> core` 调用了 `sr_register_import_edge`，未登记 `"sys"` 导入别名。

## 变更级别与理由

L2：修改自举编译器驱动 `compiler/src/main.mtm`（影响 L2 12 模块固定点产物），无公开 API/IR/CLI 变更。

## 允许改动的文件（白名单）

- `compiler/src/main.mtm`
- `.ai/bug-log.md`（修复后将 `BUG-110` 置 `Fixed`）
- `.ai/task-cards/TC-0215-sys-legacy-shim.md`（解除阻塞后同步收口）
- `.ai/task-cards/TC-0216-manifest-sys-import-alias.md`
- `.ai/sessions/SESSION-20261229-06.md`（或新 session）
- `docs/plan/status.md`（仅在里程碑需要时；本卡以 `.ai/STATUS.md` 自动生成）

## 明确禁止

- 不修改 `src/lib/sys.mtm`、`compiler/src/codegen_x64.mtm`、`src/ir/`、`src/platform/`。
- 不修改或放宽 `tests/os_primitives/`、`tests/unsafe/`、`tests/std_sys/` 断言。
- 不顺手改 `BUG-109` 涉及的跨模块 `Result` `match` 逻辑（若本次修复未顺带解决，保留 `BUG-109 Open`）。

## 设计方案（五要素）

1. **改动点与文件**：仅改 `compiler/src/main.mtm`。在 `g_manifest_sys_unit` / `g_manifest_core_unit` 旁新增 `g_manifest_sys_imp_units: i32[64]` 与 `g_manifest_sys_imp_count: i32 = 0`；在 `parse_manifest_inputs` 中每处理一个含 `import "sys"` 的 manifest 源单元，将其单元索引 `prev_c2` 记入数组；在 `driver_main` line 2730（`sr_register_import_edge` 同位置）遍历该数组调用 `codegen_x64::sr_register_import_alias(address(sr), imp_ui, "sys", 0, 3, g_manifest_sys_unit, in_mods[imp_ui], -1)`。
2. **技术取向**：复用既有 `sr_register_import_alias` 机制（与非 manifest 模式 `resolve_all_imports` 同构），不引入新符号表或硬编码特例；使用 64 槽固定数组（与 `in_mods` / 单元上限一致）为后续 S2 迁移多文件同时 `import "sys"` 预留。
3. **兼容性与影响面**：仅对 manifest 模式下实际含 `import "sys"` 的源单元生效，不影响无 `import "sys"` 的包或非 manifest 编译路径；`dst_mmod = -1` 匹配 `src/lib/sys.mtm` 注册在 `sr.en_mod` 的模块索引。
4. **被否决方案及理由**：
   - 否决修改 `compiler/src/codegen_x64.mtm` 增加回退查找：会引入「按名兜底猜测跨模块枚举」的隐患，违反模块可见性与确定性原则（`BUG-043` 护栏）。
   - 否决把 `main.mtm` 的 `out_bytes`/`err_bytes` 退回 `GetStdHandle`/`WriteFile`：只是掩盖 `BUG-110`，后续 S2 迁移仍会再次踩中。
5. **验证方式与期望值来源**：
   - 红阶段（已取证）：`python tools/verify.py --bootstrap` 报 864/887 PASS、23 FAIL（`os_primitives_l2` 16 + `unsafe_l2` 7 全部 `0xC0000005`）；`bootstrap/driver.asm` 含 `mov rax, qword ptr [rax]`。
   - 绿阶段：先跑 `python tools/bootstrap.py --mode l2` 确认 `bootstrap/driver.asm` 的 `out_bytes`/`err_bytes` 发射 `mov rax, 1` / `mov rax, 2` 且固定点一致；再跑 `python tools/test.py -c os_primitives,unsafe,std_sys` 期望全绿；最后跑 `python tools/verify.py --bootstrap` 期望 0 FAIL。

## 验收

- [x] `bootstrap/driver.asm` 中 `out_bytes PROC` / `err_bytes PROC` 正确发射 `mov rax, 1` / `mov rax, 2`，不再出现空指针解引用。（2026-12-29 实测确认；L2 12 模块固定点 `D5F3EA13544062D0E0DEDBE1391EBCD1C6D1780A7BFE53F982CD8A507CFAB4D4`）
- [x] `bootstrap/l2_stage3.exe -S -c <tmp>.asm tests/unsafe/err_deref_not_unsafe.mtm` 非 0 退出并输出诊断文案（无崩溃，随 `TC-0217` 修复 `BUG-111` 后 `unsafe` 18/18 通过）。
- [x] `python tools/test.py -c os_primitives,unsafe,std_sys` 全绿（实测 80/80 PASS）。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 887/887、L2 固定点 `D8666D5611F8B9CC211C933ED6459D02DE5AFF80B3095D1E8F438C5931EE5CE6`、L2 693/693 → `VERIFY OK`）。
- [x] `.ai/bug-log.md` 中 `BUG-110` 标 `Fixed`；`BUG-111` 已独立登记。
