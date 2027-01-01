---
card_id: TC-0342
title: 修复 BUG-159：L2 extern 返回 pointer(T) 与无注解 let 指针推导的写宽误发射（8 字节→元素宽度）
level: L2
status: Done
owner: funnyddq
created: 2027-01-01T00:18:33+08:00
related_fr: []
related_adr: []
related_task: [BUG-159, CM-22]
---

# TC-0342 — 修复 BUG-159：L2 `extern function` 返回 `pointer(u8)` 与无注解 `let` 指针推导误发射 8 字节写

## 目标

修复 `BUG-159`：在 L2 自举后端（`compiler/src/codegen_ctx.mtm`、`compiler/src/codegen_x64.mtm`）中：

1. 对 `extern function` 返回 `pointer(T)`（包括跨单元登记到 `StructReg.ed_*` 的外部声明），在 `expr_ptr_depth` 与 `expr_pointee_base_size` 的 `AST_CALL` 分支补查声明的返回指针深度与元素宽度，消除 `dereference(get_u8_ptr()) = ...` 及 `dereference(get_u8_ptr() + 1) = ...` 误发射 `mov qword ptr [rcx], rax`（应为 `mov byte ptr [rcx], al`）。
2. 对无类型注解 `let x = init;`（`np.type_tok < 0 && np.elem_tok < 0`），若初值 `np.a >= 0` 且 `expr_ptr_depth(cg, np.a) > 0`，从初值推导并登记 `ptr_depth` 与 `elem_sz`，消除 `let p = cast(pointer(u8), 0x1000); dereference(p) = ...` 误发射 `mov qword ptr [rcx], rax`（应为 `mov byte ptr [rcx], al`）。

> 副现象（多次调用 `extern function get_u8_ptr()` 时汇编顶部重复输出 `EXTERN get_u8_ptr:PROC`）记为独立观察，不在本卡扩大范围处理（若顺手确认是 1 行去重缺陷再单独报告或另开卡）。

## 依据（原文引用）

- `.ai/bug-log.md` `BUG-159`：
  - 「`dereference(get_u8_ptr()) = cast(u8, 3)` 与 `dereference(get_u8_ptr() + 1) = cast(u8, 4)`（`extern function get_u8_ptr(): pointer(u8)`）**误发射 `mov qword ptr [rcx], rax`**（8 字节）；」
  - 「`let p_inferred = cast(pointer(u8), 0x1000); dereference(p_inferred) = cast(u8, 9)` **误发射 `mov qword ptr [rcx], rax`**（8 字节）；」
- `docs/06-low-level-design.md` §12（L2 自举前端额外护栏，遵循 `AGENTS.md` §4）。

## 变更级别与理由

- **L2**：修改 L2 自举编译器核心上下文结构 `CodegenCtx` / `StructReg` 与代码生成语义推导路径，改动 `compiler/src/*.mtm` 后收口须跑 `python tools/verify.py --bootstrap`（含 28 模块固定点复验与 L2 全量复验）。
- 本卡为既有契约缺陷修复（不改语言语法、不改 IR 契约、不改不变量），无需新增 ADR。

## 加载的上下文

- [x] `AGENTS.md`
- [x] `.local/AGENTS.local.md`
- [x] `.ai/bug-log.md`（`BUG-159`）
- [x] `docs/process/task-card.md`
- [x] `compiler/src/codegen_ctx.mtm`（`StructReg.ed_*`、`CodegenCtx.ext_decl_*`）
- [x] `compiler/src/codegen_x64.mtm`（`extern_decl_index`、`expr_ptr_depth`、`expr_pointee_base_size`、`AST_VAR_DECL`、`AST_EXTERN_DECL`）

## 允许改动的文件（白名单）

- `compiler/src/codegen_ctx.mtm`
- `compiler/src/codegen_x64.mtm`
- `tests/` 下对应回归用例（新增 `.mtm` 夹具及更新对应 `test.py`；实施时先确认归属套件如 `tests/pointers/` 或 `tests/x64_os/`）
- `.ai/bug-log.md`（验收通过后将 `BUG-159` 标为 `Fixed` 并附任务卡）
- `.ai/task-cards/TC-0342-fix-bug159-l2-u8-ptr-store-width.md`
- `.ai/sessions/` 本次交接记录及由 `python tools/gen_ai_index.py` 生成的索引

## 明确禁止

- 不修改 C11 前端（`src/`）——`BUG-159` 为 L2 专属缺陷。
- 不在本卡扩大范围修改 `EXTERN` 重复输出副现象。
- 不修改无关的 `dereference` / `expr_type_tag` 逻辑，不削弱现有断言。
- 未经用户明确许可不执行 `git commit` / `git push`。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `compiler/src/codegen_ctx.mtm`：在 `CodegenCtx` 增设 `ext_decl_ret_ptr_depth`、`ext_decl_ret_elem_size` 两个 `pointer(i32)` 字段；在 `StructReg` 增设 `ed_ret_ptr_depth`、`ed_ret_elem_size` 字段并在初始化/释放/`sr_ensure_ed_cap` 扩容路径同步维护。
   - `compiler/src/codegen_x64.mtm`：
     - 在 `ext_decl_*` 的 `malloc`/`defer free` 及 `AST_EXTERN_DECL` 登记处（约 `L10057-10063`、`L10192-10197`、`L10345-10356`）同步记录 `cp.ptr_depth` 与 `node_base_elem_size(address(cg), cp)`；
     - 在跨单元 `sr.ed_*` 登记处（约 `L1130-1138`）同步记录 `cp.ptr_depth` 与 `node_base_elem_size(address(cg), cp)`；
     - 在 `expr_ptr_depth`（约 `L2694-2697`）与 `expr_pointee_base_size`（约 `L2751-2754`）的 `AST_CALL` 分支中，当 `resolve_func_call(cg, idx, 0) < 0` 时，补查 `extern_decl_index(cg, cname_off, cname_len)` 及 `sr_extern_decl_index(cg.sr, cg.src, cname_off, cname_len)` 并返回对应深度/元素宽度；
     - 在局部 `let` 声明处理处（约 `L8708-8723`），当 `np.type_tok < 0 && np.elem_tok < 0 && np.a >= 0` 且 `expr_ptr_depth(cg, np.a) > 0` 时，同步推导 `ptr_depth = expr_ptr_depth(cg, np.a)` 与 `elem_sz = expr_pointee_base_size(cg, np.a)`（`total_sz` 保持 `8` 指针宽度）并传入 `add_local_ex`。
   - `tests/`：新增 L2 回归用例，断言 `extern function get_u8_ptr(): pointer(u8)` 的 `dereference(get_u8_ptr()) = ...`、`dereference(get_u8_ptr() + 1) = ...` 与无注解 `let p = cast(pointer(u8), ...); dereference(p) = ...` 在 `--target=x64-freestanding -S -c` 汇编输出中均发射 `mov byte ptr [rcx], al`，且不含误写的 `mov qword ptr [rcx], rax`。
2. **技术取向**：
   - 最小侵入，复用既有 `ext_decl_*` / `sr.ed_*` 并行数组与 `extern_decl_index` / `sr_extern_decl_index` 查询函数（与 `TC-0208` 在 `expr_type_tag` L4197-4208 的修法完全同构）。
   - 无注解 `let` 仅在明确无类型/元素注解且初值为指针表达式时覆盖 `ptr_depth`/`elem_sz`，不改变已有显式注解或非指针局部变量的布局。
3. **兼容性与影响面**：
   - 仅修正先前错误回退到默认 `8` 字节宽度的 `extern` 指针返回值与无注解指针局部变量的解引用写宽（同时修正其 `expr_ptr_depth` 推导，使 `+ 1` 等指针算术也按正确元素宽度缩放）。
   - 涉及 `compiler/src/*.mtm`，需通过 L2 自举固定点验证以确认自编译产物稳定。
   - 不影响 C11 前端、IR/SSA 格式、调用约定或公开 CLI。
4. **被否决方案与理由**：
   - **仅修改 `ext_decl_*` 而不同步 `StructReg.ed_*`**：跨单元 `extern function` 声明走 `sr.ed_*` 表（见 `L1130-1138`、`L4203`），若漏同步则跨模块导入的 `extern` 声明仍会回退到 `8` 字节写。
   - **在 `dereference` 赋值处单独特判 `cast(u8, rhs)` 的 RHS 宽度而不修指针元数据**：无法修复 `dereference(get_u8_ptr() + 1)` 的指针算术缩放错误，也违背“语义信息从声明/表达式源头推导”的一致性原则。
   - **在本卡顺手修复 `EXTERN` 重复输出副现象**：超出 `BUG-159` 核心写宽缺陷的最小修改面，违反 `AGENTS.md` §0 红线 4（不扩大范围）。
5. **验证方式与期望值来源**：
   - 期望值来源：`BUG-159` 实测现象与 `atalanta/kernel/kernel.mtm` 写宽核查口径——`pointer(u8)` 解引用赋值在 x64 汇编下必须发射 1 字节写 `mov byte ptr [rcx], al`，而非 8 字节写 `mov qword ptr [rcx], rax`。
   - 红阶段：在修复前运行新增汇编断言用例，确认 `get_u8_ptr()` 与无注解 `p_inferred` 两条路径均出现 `mov qword ptr [rcx], rax` 导致失败。
   - 绿阶段：修复后运行 `python tools/verify.py --bootstrap`（含文档门禁、C11 构建与全量、L2 固定点、L2 全量含 `compiler_pkg` 与新增回归用例）。

## 测试计划（先于实现填写）

- 新增用例：覆盖以下 3 条 `pointer(u8)` 写宽场景（外加 `pointer(u16)`/`pointer(u32)` 或 `extern` 跨宽度边界对照，避免硬编码为 `1`）：
  1. `dereference(get_u8_ptr()) = cast(u8, 3);` → `mov byte ptr [rcx], al`
  2. `dereference(get_u8_ptr() + 1) = cast(u8, 4);` → `mov byte ptr [rcx], al`
  3. `let p_inferred = cast(pointer(u8), 0x1000); dereference(p_inferred) = cast(u8, 9);` → `mov byte ptr [rcx], al`
- 红阶段命令与预期失败：修复前用 `bootstrap/l2_stage3.exe --target=x64-freestanding -S -c` 编译该夹具，断言失败（输出 `mov qword ptr [rcx], rax`）。

## 验收

- [x] 任务卡与五要素设计方案获用户确认
- [x] 红阶段：先写用例并看到失败（`RED: byte=0, word=0, qword=4`）
- [x] 绿阶段：实现后新增回归用例通过（`compiler_pkg 42/42`，含 `compiler_pkg/bug159_u8_ptr_store_width`）
- [x] `python tools/verify.py --bootstrap` 已执行：文档门禁全过、L2 28 模块固定点一致（`SHA256: 3D3809D66913F9FE9B4DA1E56619B5585E1B5C3EBF23D13ACAB54F49E7E93B2C`）、59/60 套件通过（`1134/1141`，唯一失败 `git 1/8` 为既有 MSYS2 环境限制）
- [x] `python tools/gen_ai_index.py` 已更新索引
- [x] `.ai/bug-log.md` 中 `BUG-159` 已标为 `Fixed`
- [x] `.ai/sessions/SESSION-20270101-02.md` 已记录交接

## 需要同步的文档

- [x] `.ai/bug-log.md`（`BUG-159` 状态更新为 `Fixed`）
- [x] `.ai/sessions/SESSION-20270101-02.md` 新增交接记录
- [x] `.ai/task-cards/INDEX.md` 与 `.ai/STATUS.md`（经 `python tools/gen_ai_index.py` 生成）

## 实际改动 / 偏离项（完成后填写）

- 改动文件：
  - `compiler/src/codegen_ctx.mtm`：为 `StructReg` 新增 `ed_ret_ptr_depth` / `ed_ret_elem_size`（初始化、释放、`ctx_sr_ensure_ed_cap` 同步维护）；为 `CodegenCtx` 新增 `ext_decl_ret_ptr_depth` / `ext_decl_ret_elem_size`。
  - `compiler/src/codegen_x64.mtm`：在 `struct_reg_collect_mod`（`sr.ed_*`）与 `AST_EXTERN_DECL`（`cg.ext_decl_*`）同步登记 `cp.ptr_depth` 与 `node_base_elem_size(address(cg), cp)`；在 `expr_ptr_depth` 与 `expr_pointee_base_size` 的 `AST_CALL` 分支补查 `extern_decl_index` / `sr_extern_decl_index`；在局部 `let` 处理处为无注解指针初值推导 `var_ptr_depth` 与 `elem_sz`（`total_sz = 8`）。
  - `tests/compiler_pkg/test.py`：新增 `compiler_pkg/bug159_u8_ptr_store_width`（覆盖 `get_u8_ptr()`、`get_u8_ptr() + 1`、`get_u16_ptr()` 与无注解 `let p_inferred = cast(pointer(u8), 0x1000)`，期望 `3x byte, 1x word, 0x qword`）。
- 红/绿证据：
  - 红阶段：`./bootstrap/l2_stage3.exe --target=x64-freestanding -S build/_cp_bug159_red/main.asm build/_cp_bug159_red/main.mtm` → `RED: byte=0, word=0, qword=4`。
  - 绿阶段：`python tools/verify.py --bootstrap` → 门禁全过、L2 28 模块固定点一致（`SHA256: 3D3809D66913F9FE9B4DA1E56619B5585E1B5C3EBF23D13ACAB54F49E7E93B2C`）、`compiler_pkg 42/42`、总计 `59/60` 套件 `1134/1141`（`git 1/8` 为既有 MSYS2 环境限制）。
- 偏离项：无。副现象（重复输出 `EXTERN`）按设计未纳入本卡范围。
