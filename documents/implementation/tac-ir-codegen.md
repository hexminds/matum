---
title: TAC 中间表示与 x64 代码生成实现说明
doc_id: IMPL-TAC-IR
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: false
---

# TAC 中间表示与 x64 代码生成实现说明

> 任务：将 AST 转化为三地址码（TAC / IR），并在三地址码基础上生成平台相关的最终代码（x86-64 汇编）。
> 实现日期：2026-10-30。全量回归：129/129 通过。

## 1. 变更摘要

采用「全量替换（AST → TAC → 汇编）」方案：

- 新增 `src/ir/`：与平台无关的三地址码数据结构（`ir.c/h`）与 AST→IR 降级器（`irgen.c/h`）。
- 新增 `src/backend/x64_ir.c/h`：由 IR 发射 x86-64 汇编，MASM / GAS 两种方言共用。
- 重写 `src/codegen.c`：从 ~3530 行的 AST 直发后端改为 ~40 行编排层（AST→IR→汇编）。
- 删除原直接从 AST 发射的全部代码路径与 `codegen.c` 内部的符号表/类型推断逻辑（语义逻辑整体迁入 `irgen.c`）。
- `src/backend/x64_common.c/h`：新增 `emit_struct_copy_regs`（结构体按字节/字块复制），供序言与 `STRUCT_COPY` 指令共用。

## 2. 变更文件

| 文件 | 类型 | 说明 |
|---|---|---|
| `CMakeLists.txt` | 修改 | 加入 `src/ir/ir.c`、`src/ir/irgen.c`、`src/backend/x64_ir.c` |
| `src/codegen.c` | 重写 | 编排层：`irgen_build` → `x64_emit_program` |
| `src/ir/ir.h` / `src/ir/ir.c` | 新增 | IR 操作数/指令/函数/程序结构，构造与释放 |
| `src/ir/irgen.h` / `src/ir/irgen.c` | 新增 | AST→三地址码降级（符号、类型推断、重载/方法解析、字段偏移） |
| `src/backend/x64_ir.h` / `src/backend/x64_ir.c` | 新增 | IR→x86-64 汇编发射（栈槽、调用约定、intrinsic、数据段） |
| `src/backend/x64_common.h` / `src/backend/x64_common.c` | 修改 | 新增 `emit_struct_copy_regs` |
| `src/main.c` | 修改 | 新增 `--ir` 选项；记录输入文件起始语句下标并配置 IR dump |
| `src/codegen.h` / `src/codegen.c` | 修改 | 新增 `codegen_set_ir_dump`，编排层按需打印 TAC |
| `src/ir/ir.h` / `src/ir/ir.c` | 修改 | `IrFunc`/`IrGlobal` 增加 `from_input`；新增 `ir_print_program` |
| `src/ir/irgen.h` / `src/ir/irgen.c` | 修改 | `irgen_build` 增加 `user_stmt_start` 参数并标记来源 |
| `tests/scripts/test_runner.ps1` | 修改 | 每个用例采集 Tokens/AST/IR 并写入 results.json |
| `tests/scripts/gen_html.js` | 修改 | 详情页新增三个独立折叠区块分别展示中间表示 |
| `tests/bootstrap/test.ps1` | 修改 | stage1 附加结果补充空的 Tokens/Ast/Ir 字段 |
| `documents/design/architecture.md` | 修改 | §2.1 目录、§2.2 管线、§4.1.4 上下文结构、§7.0 分层说明、附录 A |
| `documents/design/architecture.html` | 修改 | 与 architecture.md 上述章节同步 |

## 3. 设计要点

### 3.1 流水线

```
AST --irgen_build--> IrProgram --x64_emit_program--> 汇编文本
```

- **irgen**：完成全部语义解析（符号收集、类型推断、重载打分、方法查找、结构体字段偏移、数组元素大小与指针算术缩放、调用实参模式 GP/XMM/STRUCT），输出与平台无关的 IR。符号只保存逻辑名，重载索引、用户函数、外部声明等标志随指令携带；`mangle_*` 推迟到发射阶段。
- **x64_ir**：三地址指令到汇编的一对多/一对一展开，栈槽分配（`Slot`，String 为 16 字节 ptr+len），参数序言与调用落位，按 `Backend` 的 ABI 数据与文本钩子发射 MASM/GAS 方言。

### 3.2 IR 指令集（`src/ir/ir.h`）

数据搬运：`MOVE / LOAD / STORE / LOAD_IND / STORE_IND`；
数组与地址：`LOAD_ARR / STORE_ARR / ELEM_ADDR / LEA / ADD_IMM`；
指针算术：`PTR_ADD / PTR_SUB / PTR_DIFF`；
运算转换：`BINOP / UNOP / CAST / TOBOOL`；
聚合：`STRUCT_COPY / ZERO_MEM / NEW / DELETE`；
控制流：`LABEL / JMP / JZ / RET`；
调用：`CALL / INTRINSIC`；
帧布局与原文：`LOCAL_DECL / ASM / NOP`。

每条指令至多一个运算符、两个源操作数和一个目标；复杂结构在降级阶段拆分为多条三地址指令（字段访问 = `ADD_IMM` + `LOAD_IND`，数组访问 = `ELEM_ADDR` + 间接载入，按值结构体 = 地址 + `STRUCT_COPY`）。

### 3.3 调用约定与栈帧

沿用原后端约定（未改变行为契约）：整数/指针在 rax，浮点在 xmm0，String 为 rax(ptr)+rdx(len)；结构体按值参数在序言中复制到栈槽；结构体返回值走隐藏 sret 指针。两种方言差异仍由 `Backend` 描述。

## 4. 构建与执行

- 环境：Windows，MSVC（VS 2022+ x64 工具链 `ml64/link`），CMake Debug。
- 命令：

```
.\build.ps1            # configure + build + 全量测试
.\test.ps1             # 仅运行测试
```

### 4.1 `--ir` 调试输出与测试报告中的中间表示

编译器新增 `--ir` 选项，把三地址码打印到 stdout（与既有 `--tokens`、`--ast` 并列）：

```
matumc --tokens --ast --ir -S -c out.asm program.mtm
```

- `--tokens`：词法分析得到的 token 序列（输入文件本身）。字面量中的
  `\n` / `\r` / `\t` / `\\` / `\'` 与其它控制字符会转义输出（`\xNN`），
  保证每条 token 占一行。
- `--ast`：语法分析得到的 AST（输入文件，语法分析成功时输出）。
- `--ir`：AST 降级后的三地址码；只输出**输入文件产生的函数/全局变量**，
  预置库（stdio/memory 等）的 IR 不混入。实现上由 `main.c` 记录输入文件
  在合并程序中的起始语句下标，`irgen` 据此标记 `IrFunc/IrGlobal.from_input`，
  `ir_print_program(p, input_only=1)` 过滤输出。

测试运行器（`tests/scripts/test_runner.ps1`）为每个用例额外执行一次
`-S -c <临时.asm> --tokens --ast --ir` 编译（不汇编/链接，不覆盖用例产物），
按行首标记 `=== Tokens (N) ===`、`=== AST ===`、`=== IR (TAC) ===`
切分并把文本写入 `results.json` 的 `Tokens` / `Ast` / `Ir` 字段（每段上限
20000 字符，超出截断）。`tests/scripts/gen_html.js` 在用例详情页用三个独立
可折叠区块分别展示「Token 序列」「AST」「三地址码（TAC）」；
`compile_error` 用例会在中止阶段后的区块显示未生成说明，stage1 自托管用例
由 `tests/bootstrap/test.ps1` 写入空字段并显示对应说明。

## 5. 测试报告

### 5.1 执行结果

| 套件 | 结果 |
|---|---|
| arrays | 4/4 |
| asm | 3/3 |
| basics | 10/10 |
| bootstrap | 20/20 |
| class | 16/16 |
| control_flow | 1/1 |
| datatypes | 34/34 |
| functions | 5/5 |
| io | 3/3 |
| jsonc | 6/6 |
| libpath | 5/5 |
| limits | 2/2 |
| memory | 5/5 |
| modules | 13/13 |
| strings | 2/2 |

**Total 129 | Passed 129 | Failed 0 | Skipped 0**（`tests/test_reports/results.json`）。

每个用例的 Token 序列 / AST / 三地址码随结果写入 `results.json`，并在
`report.html` 用例详情页以三个独立折叠区块展示。其中 88 个用例三个阶段
全部生成；其余为 `compile_error`（编译在词法/语法/语义检查阶段中止，只
保留已到达阶段的输出）或 stage1 自托管用例（由 `tests/bootstrap/test.ps1`
驱动，未经过 matumc，字段为空）。

### 5.2 构建/静态检查

- 构建：`cmake --build build --config Debug` 成功，无错误；本构建未配置独立静态分析工具（clang-tidy 等），未执行该项。
- 新增源码沿用项目现有命名与错误处理约定，无新增第三方依赖。

### 5.3 未执行的检查及原因

- **GAS 后端运行时验证**：测试套件在 Windows 上仅通过 MASM 后端汇编+链接执行；`backend_gas.c` 与 `x64_ir.c` 的 GAS 分支仅参与编译，未在 Linux/MinGW 环境下实际运行。
- **确定性输出（固定点）比对**：本轮未单独执行 stage2 汇编逐字节比较脚本；`bootstrap` 套件按既有断言通过。

### 5.4 调试中修复的代表性问题（均已纳入回归）

1. int32 比较误用 64 位寄存器 → 改为 `cmp ecx, eax`（修复 `~0` 打印为 4294967295）。
2. 非 wide 移位误用 64 位指令 → 改为 `shl/sar/shr eax, cl`（修复 `neg >> 1`）。
3. `&&` / `||` 短路标签方向错误 → 重写 `lower_logical`。
4. sret 调用结果误用当前函数 sret 槽 → 改用调用前压入的缓冲区地址。
5. 全局数组在 MASM 使用 `[rip + sym]` 非法 → 改走 `emit_symbol_lea`。
6. 数组实参被强转为元素类型（byte 截断指针）→ 数组→数组形参直接传地址。
7. **String 多形参时首个形参的 len 被后一个覆盖**：寄存器落位原为正序，第二个 String 实参的载入会写 `rdx`，覆盖已落位到 `rdx` 的第一个 String 长度 → 改为逆序落位，并修正栈溢出槽中 stale `rdx` 的取值。

## 6. 文档更新情况

- `documents/design/architecture.md`：重写 §7.0（三层结构与 IR 指令集）、更新 §2.1 目录树、§2.2 编译管线、§4.1.4 上下文结构、附录 A 文件索引。
- `documents/design/architecture.html`：同步上述 §2.1、§2.2、§7.0 与附录 A。
- `documents/design/模块设计.md`：本次变更不涉及模块系统与语言语义契约，无需修改。
- 本文档：实现说明 + 测试报告 + 变更记录。

## 7. 风险与后续事项

- GAS 路径未在 Linux/MinGW 实际执行；若后续在 Linux 构建，需补充 GAS 方言的运行时回归。
- IR 目前未做独立优化（常量折叠、公共子表达式等），保持与旧后端等价的一次性降级；后续可在 IR 层增加优化遍而不影响目标后端。
- `architecture.html` 为手工维护的展示版本，本次已同步关键章节；后续修改 `.md` 时需同步更新。
