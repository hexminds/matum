---
card_id: TC-0282
title: 预置标准库按可达性裁剪（消除 7 行源码产 830 KB 汇编与 tatum 重复汇编瓶颈）
level: L2
status: Done
owner: funnyddq
created: 2026-12-30T15:19:00+08:00
related_adrs: [ADR-0029, ADR-0030]
---

# TC-0282：预置标准库按可达性裁剪（DCE）

## 1. 背景与实测基线

2026-12-30 排查 `datatypes` 套件耗时偏高时定位到明确根因：
- `python tools/test.py -c datatypes`（1 路，49 条）：总耗时 **`21.2s`**（5 条 `compile_error` 平均 `35ms`，44 条 `run` 平均 **`462ms`**）。
- 对 7 行源码 `tests/unit_tuple/test_unit_basic.mtm` 分段计时：
  - `matumc -S`：**`52.5 ms`**，产出 **`829,529 B`（~830 KB）** 的 `.asm`；
  - `tatum`（汇编成 `.obj`）：**`293.3 ms`**（占单条 `run` 总耗时的 **~69%**）；
  - `tatum-link`：`12.1 ms`；
  - 首次运行新 `.exe`：`66.9 ms`（Windows 安全扫描；二次运行 `3.9 ms`）。

原因：`matumc` 对每个程序都全量注入预置标准库（`stdio` / `memory` / `sys` / `sys_win` / `fileio` / `jsonc` / `alloc` 等），且发射汇编前**未做函数级可达性裁剪**，导致每条小测试和用户程序都要反复编译并让 `tatum` 汇编数百 KB 死代码。

目标：在不改变语言语义与可见导出符号的前提下，按调用图可达性裁剪**未被引用的预置库私有/内部函数**，显著缩小 `.asm` 体积并压降 `tatum` 汇编耗时与全量测试耗时。

## 2. 五要素设计方案

1. **改动点与文件**：
   - 待新会话勘查预置库注入与发射入口后确定最小白名单（预期 C11：`src/ir/irgen.c` 或 `src/ir/ir.c` + `src/backend/x64_ir.c`；L2：`compiler/src/codegen_x64.mtm`）。
   - 保持 `extern`、`#[export_name]`、`#[panic_handler]`、`main`/`_start`/`matum_start`、用户显式 `public`/`export` 符号与取址（`address(fn)`）目标一律作为可达性根（GC roots），**不得误删**。
2. **技术取向**：
   - 在 IR 发射汇编前（平台无关层）做轻量级函数可达性 BFS/DFS：从根集合出发沿 `IR_CALL` / 函数符号 `IR_LEA` / 运行时 helper 引用标记 `reachable`；仅跳过未标记的**预置库函数**（保守策略：首版不裁用户定义函数或仅裁无副作用且未被 `export`/取址的预置库函数）。
   - 不引入新依赖，不改外部工具链（`tatum`）。
3. **兼容性与影响面**：
   - 对被调用函数、导出符号、`#[panic_handler]`、`#[naked]`/`#[interrupt]`、`asm {}` 涉及符号零影响；
   - 确定性（`P-01`）：可达性遍历按固定数组顺序执行，不依赖指针哈希或时间戳；
   - 若 L2 同步实现，需复验 13 模块二进制固定点（`I-05`）。
4. **被否决方案**：
   - 直接删除部分预置库文件或减少隐式注入：会破坏存量依赖 `println`/`memory_*`/`str_eq` 等预置符号的测试与用户程序。
   - 仅靠 `tatum-link` 段级 GC：无法消除 `matumc -S` 和 `tatum` 汇编 **830 KB** 文本的主要耗时（`293.3ms`）。
5. **验证方式与期望值来源**：
   - 对比 `tests/unit_tuple/test_unit_basic.mtm` 优化前后的 `.asm` 字节数（基线 `829,529 B`）、`tatum` 汇编耗时（基线 `293.3 ms`）及 `python tools/test.py -c datatypes` 总耗时（基线 `21.2 s`）；
   - 新增/校验负向保护：间接函数指针（`address(fn)`）、`#[export_name]`、`#[panic_handler]` 均不被误裁；
   - 全量收口：`python tools/verify.py --bootstrap` 退出码 `0`（若仅改 C11 则 `python tools/verify.py`）。

## 3. 验收标准

- [x] `test_unit_basic.mtm` 生成的 `.asm` 体积显著下降（基线 `829,529 B` → 实测 **`18,677 B`**，-97.7%，44.4× 缩小；`PROC` 数 `143` → `17`；`tatum --syntax masm` 汇编耗时 `293.3 ms` → **`58.6 ms`**，-80.0%；`matumc -S` `52.5 ms` → **`36.4 ms`**）；
- [x] `python tools/test.py -c datatypes --jobs 1` 总耗时显著下降（基线 `21.2s` → 实测 **`12.1s`**，-42.9%，49/49 PASS）；
- [x] `address(fn)` / `#[export_name]` / `#[panic_handler]` / 跨模块 `export` 函数不被误裁（`abi` 48/48、`panic` 16/16、`freestanding` 28/28、`multimod` 11/11、`asm` 13/13 全绿）；
- [x] 全量门禁退出码 `0`（首版仅改 C11：`python tools/verify.py` 56 suites / `1078/1078` passed / `0 failed` / `110.25s`，`VERIFY OK`）。

## 4. 实现与收口说明

- 仅修改 `src/backend/x64_ir.c`（新增 `mark_func_reachable`、`mark_link_name_reachable`、`compute_reachable_funcs`，并将 `reachable` 接入 `build_externs`、`emit_extern_data` 引用扫描及函数发射循环）。
- 仅在 `!g_is_library_unit && has_input_func` 时启用裁剪，且仅允许裁剪 `!fn->from_input` 的预置库函数。
- GC roots：`from_input`、`(g_emit_package_publics || g_freestanding) && is_exported`、`#[export_name]`、`#[panic_handler]`、`#[naked]`/`#[interrupt]`、`#[section]`、`main`/`_start`/`matum_start`、`g_freestanding_entry`、`g_emit_package_publics || g_freestanding` 时的堆钩子、`g_user_program` 时的 `sys_exit`。
- BFS 边覆盖：`IR_CALL`（非间接）、`IRV_FUNC`（`dst`/`a`/`b`/`c`/`args`）以及 `IR_ASM` 文本中出现的函数名/链接名。
- L2（`compiler/src/codegen_x64.mtm`）未在本卡同步改动，留待后续需要时单独立卡。
- 关键发现：预置库 `src/lib/*.mtm` 的 `public function` 均带 `is_exported == 1`，若在非包/非 freestanding 模式下无条件将其视作根，只能裁到 `366,539 B`（62 PROCs）；收窄为 `(g_emit_package_publics || g_freestanding) && fn->is_exported` 后降至 `18,677 B`（17 PROCs）。
- 追加优化（同轮用户确认）：
  1. `src/ir/irgen.c`：SSA 双发射门禁新增 `from_input && !decl->is_from_lib`，跳过预置库与标准库导入函数；`ir_ssa` 由 `39.1s` 降至 **`8.9s`**（4.4×），`--ssa test_ssa_ptr.mtm` 输出 `250,437 B / 6,266 行` → **`560 B / 27 行`**（`664.4ms` → `175.5ms`），`--ssa-opt test_ssa_constfold_dce.mtm` `246,584 B / 6,227 行` → **`760 B / 44 行`**（`1,072.8ms` → `176.6ms`）。
  2. `src/ast.h` / `src/ir/ir.h` / `src/module.c` / `src/backend/x64_ir.c`：增加 `is_from_lib` 标记覆盖经 `module_search_paths` 显式 `import` 的 `src/lib/*.mtm` 模块，`is_root` 改为 `(fn->from_input && !fn->is_from_lib)`；`tests/arrays/bounds_check_ok.mtm` `.asm` `336,651 B` → **`41,154 B`**，`tests/borrow_xor/ok_m3c_view_local_and_param.mtm` `319,349 B` → **`23,852 B`**，`tests/memory/test_cstr.mtm` `510,765 B` → **`391,904 B`**。
  3. `tools/test.py`：在 `HEAVY_SUITES_PRIORITY` 补齐 `ir_ssa`、`abi`、`std_sys`、`borrow_xor`。
  4. 追加全量复验：`python tools/verify.py` `56 suites | 1078/1078 passed | 0 failed | 98.9s`（总计 `107.77s`，`VERIFY OK`）。
