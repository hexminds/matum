---
card_id: TC-0258
title: NP-11 / ADR-0029 S4g：将 --ssa-codegen 差分扩展至 allocator/layout/must_use/panic/io/unsafe/abi 7 个套件并修复 3 处根因缺陷
level: L2
status: Done
owner: funnyddq
created: 2026-12-30T04:42:00+08:00
related_fr: [FR-04]
related_adr: [ADR-0029]
related_task: [NP-11]
---

# TC-0258 NP-11 / ADR-0029 S4g：其余 7 套件 `--ssa-codegen` 差分与 3 处根因修复

## 目标
将 `--ssa-codegen` 差分测试扩展至 `allocator` / `layout` / `must_use` / `panic` / `io` / `unsafe` / `abi` 7 个套件。基于最新 `build/debug/matumc.exe` 实测基线：
- `allocator`：8/9 match（`test_alloc_layer_vec` 报 `ssa: alloc__vec_push__Tae642de1/block5: branch condition is invalid`）
- `layout`：3/3 match
- `must_use`：1/1 match
- `panic`：3/4 match（`panic_default` 默认退出 101 + stderr `panic: boom`，SSA 退出 0 无输出）
- `io`：3/3 match
- `unsafe`：2/2 match
- `abi`：42/48 PASS（6 项 `extern_abi/*` 失败：`sysv64_i64_args`、`sysv64_stack_args`、`sysv64_floats`、`sysv64_win64_preserve`、`c_export_module`、`decl_only_sysv64`，均表现为 `call` 目标乱码或丢失 `call_abi` / `export_name`）

修复全部 3 处根因，使 7 套件 100% 对齐并在 `tests/ir_ssa/test.py` 补齐回归用例。

## 变更级别与理由
**L2**：涉及 `src/ir/irgen.c`、`src/ir/ssa.c` 与 `tests/ir_ssa/test.py`，不改变公开 CLI、语言语义、IR 方言无关性或 L2 自举前端。

## 允许改动的文件（白名单）
- `.ai/task-cards/TC-0258-np11-s4g-ssa-remaining-suites.md`
- `src/ir/irgen.c`
- `src/ir/ssa.c`
- `tests/ir_ssa/test.py`
- `.ai/sessions/`（新增交接记录）
- `.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`、`.ai/STATUS.md`（经 `gen_ai_index.py`）

## 设计方案（五要素）
1. **改动点与文件**：
   - `src/ir/irgen.c`：
     - `lower_panic()` 发射未双发射的 `IR_INTRINSIC`（`IRI_PANIC_DEFAULT` / `IRI_TRAP`），置 `if (cx->ssa_on && cx->ssa_func) cx->ssa_func->incomplete = 1;`。
     - `lower_call()` 对显式非默认调用约定（`in->call_abi != CALL_ABI_DEFAULT`）、声明-only 外部函数（`in->sym_plain_extern`）或带 `export_name`（`in->sym_export_name`）的调用置 `cx->ssa_func->incomplete = 1`，避免 `ssa_lower_to_ir_with_meta()` 因找不到 `meta->funcs` 定义而丢失 ABI/导出名属性。
   - `src/ir/ssa.c`：
     - `ssa_validate_program()` 跳过已标记 `f->incomplete` 的函数（与 `ssa_lower` 回退到线性 IR 的契约一致），修复 `allocator/test_alloc_layer_vec` 因 `match` 后 `incomplete` 函数被错误校验阻断。
     - `ssa_lower_to_ir_with_meta()` 中将 `in->sym_name = si->text;` 改为 `in->sym_name = in->text;`（已 `safe_strdup`），将 `in->sym_export_name = callee_mf->export_name;` 改为 `in->sym_export_name = callee_mf->export_name ? safe_strdup(callee_mf->export_name) : NULL;`，修复释放 `meta`/`SsaProgram` 后的悬垂指针乱码（`error[LX004]: unexpected character`）。
   - `tests/ir_ssa/test.py`：补充 `allocator/test_alloc_layer_vec` 与 `panic/panic_default` 的 `--ssa-codegen` 端到端回归断言。
2. **技术取向**：最小精确修复；复用已有 `incomplete` 回退契约与 `safe_strdup` 所有权语义，不扩大 `SsaInstr` 结构体。
3. **兼容性与影响面**：仅影响 `--ssa*` 路径；默认线性 IR 编译路径零变化；不涉及平台方言（I-02）。
4. **被否决方案与理由**：
   - 在 `SsaInstr` 中复制 `call_abi` / `sym_plain_extern` / `sym_export_name`：为了少数 FFI/ABI 调用点给所有 `SsaInstr` 增加 3 个字段且仍需处理 `meta` 生命周期，收益低于直接复用 `incomplete` 回退。
   - 在 `ssa_validate_program()` 中完全关闭分支条件检查：会削弱完整 SSA 函数的结构校验，必须仅跳过 `f->incomplete` 函数。
5. **验证方式与期望值来源**：
   - 6 套件差分（`allocator` / `layout` / `must_use` / `panic` / `io` / `unsafe`）：目标 **22/22 match**（基线 20/22）。
   - `tests/abi/test.py` 注入 `--ssa-codegen`（`build/debug/matumc.exe`）：目标 **48/48 PASS**（基线 42/48，linux_interop_fixture 按宿主跳过）。
   - `python tools/verify.py`（全量门禁 + 构建 + 全量并发测试，含新增 `ir_ssa` 用例）。

## 验收
- [x] `src/ir/irgen.c` 补齐 `lower_panic()` 与 `lower_call()`（non-default ABI / plain_extern / export_name）的 `incomplete = 1` 守卫
- [x] `src/ir/ssa.c` 在 `ssa_validate_program()` 跳过 `f->incomplete` 函数，并修复 `ssa_lower_to_ir_with_meta()` 中 `sym_name` / `sym_export_name` 悬垂指针
- [x] 6 套件差分（`allocator` / `layout` / `must_use` / `panic` / `io` / `unsafe`）达到 **22/22 match**
- [x] `tests/abi/test.py` `--ssa-codegen` 达到 **48/48 PASS**
- [x] `tests/ir_ssa/test.py` 新增回归用例通过且 `python tools/verify.py` 全绿

## 实际改动 / 实测证据
- `src/ir/irgen.c`：
  - `lower_panic()` 在发射 `IRI_PANIC_DEFAULT` / `IRI_TRAP` 后置 `cx->ssa_func->incomplete = 1`。
  - `lower_call()` 对 `in->sym_plain_extern || in->sym_export_name || in->call_abi != CALL_ABI_DEFAULT` 的调用置 `cx->ssa_func->incomplete = 1`。
- `src/ir/ssa.c`：
  - `ssa_validate_program()` 跳过 `f->incomplete` 函数。
  - `ssa_lower_to_ir_with_meta()` 中 `in->sym_name` 指向已拷贝的 `in->text`，`in->sym_export_name` 使用 `safe_strdup(callee_mf->export_name)`。
- `tests/ir_ssa/test.py`：新增 `allocator/test_alloc_layer_vec` 与 `panic/panic_default` 的 `--ssa-codegen` 端到端回归断言。
- 验证：
  - 6 套件差分（`build/debug/matumc.exe` 默认 vs `--ssa-codegen`）：**22/22 match**（`allocator` 9/9、`layout` 3/3、`must_use` 1/1、`panic` 4/4、`io` 3/3、`unsafe` 2/2）。
  - `tests/abi/test.py`（`build/debug/matumc.exe` 注入 `--ssa-codegen`）：**48/48 PASS**（`extern_abi/linux_interop_fixture` 按 win32 宿主跳过）。
  - `python tools/verify.py`：`Total: 933 | Passed: 933 | Failed: 0 | Wall: 139.8s | VERIFY OK`（`ir_ssa` **38/38**）。
