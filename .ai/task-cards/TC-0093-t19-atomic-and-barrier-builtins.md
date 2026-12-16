---
card_id: TC-0093
title: T-19 ① 原子操作与内存屏障内建（seq_cst 最小集）
level: L2
status: In Progress
owner: funnyddq
created: 2026-12-17
related_fr: [FR-30, M6, T-19]
related_adr: [ADR-0025]
related_task: [T-19]
---

# TC-0093 原子操作与内存屏障内建（seq_cst 最小集）

## 目标

按 `ADR-0025`（Accepted）在 C11 前端、x64 后端与自举前端同步实现六个语言内建：
`atomic_load(p): T`、`atomic_store(p, v): void`、`atomic_fetch_add(p, delta): T`、
`atomic_exchange(p, v): T`、`atomic_compare_exchange(p, expected, desired): bool`、
`memory_barrier(): void`。`p` 须为 `pointer(T)` 且 `T` 为 1/2/4/8 字节整数标量；
全部为 seq_cst 语义，x64 内联发射 `mov` / `lock xchg` / `lock xadd` / `lock cmpxchg` /
`mfence`，不引入 helper 调用，freestanding 与 `--no-runtime` 可用。

## 依据

- `documents/adr/0025-atomic-operations-and-memory-barrier-builtins.md`（Accepted，2026-12-17 用户批准）。
- 现状：`src/` 与 `compiler/src/` 无任何原子/屏障内建；`asm { ... }` 可写 `lock`
  前缀但不能作表达式、无类型/宽度检查与 IR 标记。
- tatum 实测（`build/bin/Debug/tatum.exe --syntax=masm -f win64`）：`lock xadd`、
  `lock cmpxchg`、`lock xchg`、`xchg`、`mfence`/`lfence`/`sfence` 的 1/2/4/8 字节形式均可汇编。
- 先例：`ADR-0024` / `TC-0092` 的 volatile 读写内建（同名特判 + 指针元素类型推导宽度 +
  `IR_LOAD_IND`/`IR_STORE_IND` 标志 + 双前端同步）。

## 变更级别

L2：新增语言内建与 IR 契约（`IRF_ATOMIC` 与 4 条新 IR 指令），有 ADR-0025；
双前端同步并配套测试。

## 允许改动的文件

- `src/ir/ir.h`（新增 `IRF_ATOMIC = 128`、`IR_ATOMIC_FETCH_ADD`、`IR_ATOMIC_EXCHANGE`、
  `IR_ATOMIC_CMPXCHG`、`IR_FENCE`）
- `src/ir/ir.c`（`--ir` dump：`load_ind.atomic` / `store_ind.atomic` 与四条新指令名）
- `src/ir/irgen.c`（识别六个内建、类型/参数校验、降级为新 IR 指令或带标志的间接读写）
- `src/backend/x64_ir.c`（按 `in->type` 内联发射 `mov` / `lock xchg` / `lock xadd` /
  `lock cmpxchg` + `sete/movzx` / `mfence`）
- `src/backend/backend_8086.c`（仅在 `IRF_ATOMIC` 的间接读写上显式拒绝，不为 8086 实现原子语义）
- `compiler/src/codegen_x64.mtm`（自举前端同步实现，固定点收敛）
- `tests/os_primitives/`（扩展用例：语义、宽度、IR、汇编、`compile_error`、freestanding、双前端）
- `.ai/task-cards/TC-0093-*.md`（新建）
- `.ai/sessions/SESSION-2026*.md`（新建）
- `documents/adr/0025-*.md`、`documents/00-index.md`、`documents/adr/README.md`
- `documents/06-low-level-design.md`、`03-requirements.md`、`07-traceability.md`、
  `plan/roadmap.md`、`plan/status.md`（version 各 +0.1）

## 明确禁止

- 不引入 `Atomic(T)` 类型、关键字、内存序参数或 `unsafe` 块；不把内建做成运行库函数 /
  `IR_INTRINSIC` helper 调用；不用 `mov` + `mfence` 替代 `atomic_store` 的 `lock xchg`。
- 不改 `IR_LOAD_IND`/`IR_STORE_IND` 无标志与 `IRF_VOLATILE` 的既有发射路径。
- 不为 `8086-rom` 实现原子语义（其 IR 分派走既有不支持诊断）；不碰 tatum 或其他仓。
- 不新增第三方依赖；不先提交（提交需用户另行授权）。

## 验收标准（可判定）

1. C11 `irgen.c`：`is_intrinsic` 识别六个内建名；`expr_type_cx` 的 `AST_FUNC_CALL`
   返回正确类型（`atomic_load`/`atomic_fetch_add`/`atomic_exchange` 为 `T`，
   `atomic_compare_exchange` 为 `bool`，`atomic_store`/`memory_barrier` 为 `void`）；
   降级为带 `IRF_ATOMIC` 的 `IR_LOAD_IND`/`IR_STORE_IND` 或四条新 IR 指令。诊断文案固定：
   - `<name>() requires a pointer`（`atomic_load`/`atomic_store`/`atomic_fetch_add`/
     `atomic_exchange`/`atomic_compare_exchange`）
   - `<name>() requires an integer pointer`（同上，非 1/2/4/8 字节整数指针）
   - `atomic_load() requires 1 argument`、`atomic_store() requires 2 arguments`、
     `atomic_fetch_add() requires 2 arguments`、`atomic_exchange() requires 2 arguments`、
     `atomic_compare_exchange() requires 3 arguments`、`memory_barrier() requires 0 arguments`
2. `src/backend/x64_ir.c`：`atomic_load` 单条 `mov`（窄宽度按 `T` 符号性扩展）；
   `atomic_store`/`atomic_exchange` `lock xchg`；`atomic_fetch_add` `lock xadd`；
   `atomic_compare_exchange` `lock cmpxchg` + `sete`/`movzx`；`memory_barrier` `mfence`；
   全部内联、函数体内无 `call`。
3. `--ir` dump 含 `load_ind.atomic`、`store_ind.atomic`、`atomic_fetch_add`、
   `atomic_exchange`、`atomic_compare_exchange`、`fence`。
4. `compiler/src/codegen_x64.mtm` 同步实现同一语义、同一 x64 指令与同一诊断文案。
5. `.\test.ps1 -Category os_primitives -NoReport` 全绿：新增语义/宽度/IR/汇编/编译错误/
   freestanding 用例，C11 与 L2 双前端各跑一组；原有 volatile 20 条不回退。
6. `.\test.ps1 -Category x64_os -NoReport` **6/6** 不回退；
   `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块自举固定点一致。
7. `.\verify.ps1` 全量通过（预计原 349 + 新增用例数）、三道文档门禁 0 error。

## 实现要点

- 红阶段：先落测试文件与 `test.py` 用例并运行，预期全部因
  `call to undeclared function 'atomic_*'` / `'memory_barrier'` 失败。
- C11：`lower_atomic_*` 复用 volatile 的指针校验 helper（泛化出带内建名的版本）；
  读写走 `IR_LOAD_IND`/`IR_STORE_IND` + `IRF_ATOMIC`；RMW 走新指令，`type = T`；
  `IR_ATOMIC_CMPXCHG` 的 `c = desired`，`dst` 为 `TYPE_BOOL` 临时。
- 后端：参考 `IR_STORE_IND` 用 `r11` 保存地址；`lock xadd` 的旧值从同一寄存器读回并
  按 `T` 扩展；`lock cmpxchg` 前把 desired 存入 `rcx`（宽度对应 `cl/cx/ecx/rcx`）、
  expected 存入 `rax`，比较后 `sete al; movzx eax, al`，结果按 `TYPE_BOOL` 存回。
- 自举：在 `expr_type_tag` 与 `emit_expr` 的 `AST_CALL` 分支拦截六个名字；用
  `expr_base_type_tag`/`expr_pointee_size` 做同款校验；按宽度与符号标签发射相同指令。
- 测试：沿用 `tests/os_primitives/`（`order: 31`），C11 组扩展 + L2 组扩展（缺
  `l2_stage3.exe` 时打印 `[skip]`）。

## 实测结果（2026-12-17T05:01:14+08:00）

- 红阶段：`os_primitives` 20/49（仅原 volatile 组通过）；29 条 atomic 用例因
  `call to undeclared function 'atomic_load'` / `undefined symbol 'atomic_load'` 失败。
- 绿阶段双前端：`os_primitives` 49/49（C11 组 26 + L2 组 23）；全量 378/378（`TEST_EXIT=0`）；
  `x64_os` 6/6、`rom8086` 15/15 不回退。
- L2 固定点：`native L2 bootstrap OK (12 modules)`，12 个模块 SHA256 逐字节相等。
- 8086-rom 拒绝：`--target=8086-rom` 编译含 `atomic_store` 的源码退出码 1，
  stderr 含 `error: IR operation 5 is not supported on target 8086-rom (atomic access; function 'main', S2 subset)`。
- 残留：L2 单文件模式强制注入运行时，atomic 运行组只在 C11 组跑，L2 侧以 `-S`
  汇编审计（`asm_atomic_seq`）与 `freestanding_atomic` 覆盖。

## 风险与剩余项

- T-19 其余两项（函数指针评估、`freestanding` 堆钩子契约）与跨仓 ② 尚未开工，各自需先过 ADR。
- `8086-rom` 不承诺原子语义（ADR-0025），以显式诊断拒绝而非静默降级。
- 尚未提交；提交需用户另行授权。
