---
card_id: TC-0092
title: T-19 ① volatile 读写内建（volatile_read / volatile_write）
level: L2
status: In Progress
owner: funnyddq
created: 2026-12-17
related_fr: [FR-30, M6, T-19]
related_adr: [ADR-0024]
related_task: [T-19]
---

# TC-0092 volatile 读写内建（`volatile_read` / `volatile_write`）

## 目标

按 `ADR-0024`（Accepted）在 C11 前端与自举前端同步实现两个语言内建：
`volatile_read(p): T` 与 `volatile_write(p, v): void`，`p` 须为 `pointer(T)` 且 `T`
为 1/2/4/8 字节整数标量。IR 复用 `IR_LOAD_IND` / `IR_STORE_IND` 并加
`IRF_VOLATILE` 标志，x64 发射与普通 typed load/store 相同的单条指令、不引入 helper 调用。

## 依据

- `documents/adr/0024-volatile-memory-access-builtins.md`（Accepted，2026-12-17 用户批准）。
- 红阶段实测（实现前）：`tests/os_primitives/` 11 条 C11 用例 0/11，主因
  `error: call to undeclared function 'volatile_write'`，证实内建尚不存在。
- 先例：`address()` / `dereference()` 为 parser/irgen 特例；`IR_INTRINSIC` +
  `is_intrinsic(name)` 名称特判（9 个 `__*` 内建），调用处无需声明。

## 变更级别

L2：新增语言内建与 IR 指令标志（改 IR 契约），有 ADR-0024；双前端同步并配套测试。

## 允许改动的文件

- `src/ir/ir.h`（新增 `IRF_VOLATILE = 64`）
- `src/ir/ir.c`（`--ir` dump 输出 `load_ind.volatile` / `store_ind.volatile`）
- `src/ir/irgen.c`（识别两个内建、类型推导、参数校验与降级）
- `compiler/src/codegen_x64.mtm`（自举前端同步实现，固定点不变）
- `tests/os_primitives/`（新建套件：`meta.json`、`test.ps1`、`test.py`、10 个 `.mtm` 用例）
- `.ai/task-cards/TC-0092-*.md`（新建）
- `.ai/sessions/SESSION-2026*.md`（新建）
- `documents/06-low-level-design.md`、`03-requirements.md`、`07-traceability.md`、
  `plan/roadmap.md`、`plan/status.md`（version 各 +0.1）

## 明确禁止

- 不引入 `volatile` 关键字或类型限定符；不改 `IR_LOAD_IND` / `IR_STORE_IND` 既有发射序列。
- 不改 `bootstrap.ps1` 固定点（12 模块）与 `compiler/` 之外的自举链。
- 不新增第三方依赖；不碰本仓之外任何文件。

## 验收标准（可判定）

1. `src/ir/irgen.c`：`is_intrinsic` 识别 `volatile_read`/`volatile_write`；
   `expr_type_cx` 对 `volatile_read` 返回被指类型；降级发射带 `IRF_VOLATILE` 的
   `IR_LOAD_IND`/`IR_STORE_IND`。诊断文案固定为：
   - `volatile_read() requires a pointer` / `volatile_write() requires a pointer`
   - `volatile_read() requires 1 argument` / `volatile_write() requires 2 arguments`
   - `volatile_read() requires an integer pointer` / `volatile_write() requires an integer pointer`
2. `compiler/src/codegen_x64.mtm` 同步实现同一语义与同一诊断文案，`expr_type_tag`
   对 `volatile_read` 返回被指基础类型标签。
3. `.\test.ps1 -Category os_primitives -NoReport` **20/20**：C11 组 11 条
   （`volatile_basic`、`volatile_width`、`ir_volatile_flag`、`asm_single_mov_no_call`、
   6 条 `compile_error`、`freestanding_compile`）+ L2 组 9 条
   （`os_primitives_l2/` 2 run + 6 `compile_error` + `freestanding_compile`）。
4. `asm_single_mov_no_call`：`-S` 产物中 `matum_fn_probe PROC..ENDP` 函数体内有
   `word ptr` 直接 `mov`、且不含 `call `（检查范围限定在被测函数体，排除入口胶水与运行时调用）。
5. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块 SHA256 固定点一致。
6. `.\verify.ps1` 全量 **349/349** 通过（原 329 + 本套件 20）、三道文档门禁 0 error。

## 实现要点

- C11 `irgen.c`：`volatile_pointee_type` 统一校验（非指针 → pointer 文案；`T` 非
  1/2/4/8 字节整数 → integer pointer 文案）；`lower_volatile_read` 发射
  `IR_LOAD_IND` + `in->flags |= IRF_VOLATILE`；`lower_volatile_write` 用
  `emit_conv(..., IRC_ASSIGN)` 转换后发射 `IR_STORE_IND` + `IRF_VOLATILE`。
- 自举 `codegen_x64.mtm`：新增 `type_tok_tag` / `volatile_call_kind` / `tag_from_size` /
  `expr_base_type_tag` / `volatile_check_ptr` / `emit_volatile_call`；在 `expr_type_tag`
  的 `AST_CALL` 分支与 `emit_expr` 的 `AST_CALL` 分支最前拦截。
  自举前端指针局部只存元素大小，基础类型标签按 `address(变量)`/`cast` 精确取值，
  其余按元素大小回落（1/2/4/8 → `TY_I8/TY_I16/TY_I32/TY_I64`）。
- 测试套件 `tests/os_primitives/`：`order: 31`，Python 驱动输出 `MATUM_TEST_JSON:`；
  `test.py` 在 `bootstrap/l2_stage3.exe` 存在时追加 L2 组，缺失时打印 `[skip]`。

## 实测结果（2026-12-17T03:51:15+08:00）

- 红阶段：`os_primitives` 0/11（`call to undeclared function 'volatile_write'`）。
- 绿阶段 C11：11/11；双前端套件：20/20；全量：349/349（`TEST_EXIT=0`）。
- L2 固定点：`native L2 bootstrap OK (12 modules)`，12 个模块 SHA256 逐字节相等。
- 残留：`tests/x64_os/kernel/isr.asm` 仍被 `.gitignore:11 *.asm` 忽略（历史事实，不属于本卡）。

## 风险与剩余项

- T-19 其余三项（原子操作与内存屏障内建、函数指针评估、freestanding 堆钩子契约）尚未开工，各自需先过 ADR。
- 8086-rom 不承诺 volatile 语义（ADR-0024 决策 5），本轮未配测试。
- 尚未提交；提交需用户另行授权。
