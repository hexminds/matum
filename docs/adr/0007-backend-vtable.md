---
title: ADR-0007 后端以 Backend vtable 抽象方言与调用约定
adr_id: ADR-0007
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: false
---

# ADR-0007 后端以 Backend vtable 抽象方言与调用约定

## 状态

Accepted（回溯自提交 `b156b2a`「提取目标后端层，与平台无关的代码生成分离」）

## 背景

同时支持 MASM 与 GAS 意味着至少差异在：参数寄存器名、寄存器槽数、影子空间、栈上溢出参数基址、I/O intrinsic 的栈帧布局、符号命名、全局符号寻址、程序头尾、数据段指令、方言语法（`.data?` vs `.bss`、`PROC/ENDP` vs 标签、`DWORD PTR` vs `dword ptr`）。

第一版实现把这些差异写成 `if (target == CODEGEN_MASM) ... else ...` 散布在发射代码里；加一个平台或改一处约定要 grep 全文。

## 约束

- `x64_ir.c` 必须与方言无关（I-02），差异只能经数据表与钩子表达。
- ABI 数据必须能表达"两种约定"的差异：Microsoft x64（RCX/RDX/R8/R9 + 32 字节影子空间）与 SysV（RDI/RSI/RDX/RCX/R8/R9）。
- 不允许为每个后端复制整份发射代码（否则修一个 IR 指令要改 N 份）。
- 后端选择必须在启动时一次决定，运行期不变（确定性）。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A `Backend` 结构体（数据表 + 函数指针钩子） | 差异集中、可测试、加后端只加文件 | 结构体字段多（约 25 项），新增字段要同时改两个后端 | **采纳** |
| B `#ifdef`/枚举分支散布在发射代码 | 实现最快 | 差异不可枚举、易漏改、无法同时支持两后端 | 否决 |
| C 每个后端一份 `x64_ir.c` 副本 | 各自自由 | 修一个 bug 要改两份，必然漂移 | 否决 |
| D 用 IR 层再抽一层"抽象汇编" | 理论最干净 | 多一层映射且无法表达方言细节（如 `.data?`、`PROC`） | 否决 |

## 决策

`src/backend/backend.h` 定义 `Backend` 结构：

- **ABI 数据**：`param_regs32/64`、`max_param_slots`、`stack_param_base`、`read_stack_params`、`call_gp_regs`、`call_xmm_regs`、`call_max_gp/xmm`、`call_shadow_space`、`call_spill_base`、`io_buf_offset`、`io_frame_size`、`io_len_reg32`；
- **文本钩子**：`mangle_func`、`mangle_global`、全局符号寻址、OS I/O 原语、程序头/尾、函数标签/结束、数据段指令；
- **内建 extern**：`builtin_externs`（每个程序隐式声明的符号）。

`backend_select()` 在启动时选定后端；`x64_ir.c` 只读这些字段与钩子，不判断方言名。共享的类型谓词与寄存器级片段放 `x64_common.c`。

## 理由

- 把"差异"变成**可枚举的数据**，是让"加后端不改前端"从口号变成结构事实的唯一办法。
- 数据表可以逐项核对：新增后端时缺哪个字段，编译期就能发现（结构体初始化不完整 → 警告/错误），而不是运行到某个分支才崩。
- `x64_common.c` 承担"两种方言确实相同"的部分（类型大小、结构体拷贝片段），避免为了抽象而重复。

## 后果

- **正面**：新增后端 = 新增 `backend_<name>.c` + 在 `backend_select()` 登记；ABI 差异单点可见；`grep CODEGEN_MASM` 能快速定位残余分支。
- **负面**：`Backend` 结构体偏大，字段语义需要文档（`06-low-level-design.md` §3）；新增一个 ABI 维度要同时改两个后端；GAS 的 `call` 落位仍沿用 Microsoft 约定，说明抽象没有覆盖"完整 SysV 调用"（RISK-02）。
- **中性 / 后续义务**：每次 ABI 变化需同步 `06-low-level-design.md` §3 与两个后端实现；纯 MASM/GAS 文本差异不计入 ABI 契约。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-02 IR 平台无关 | 是 | 方言知识全部收敛到 `backend/` |
| I-12 平台隔离 | 是 | 后端属于平台层的一部分，`ir/` 不可 include `backend.h` |
| I-04 不自行写目标文件 | 是 | 后端只产文本 |
| 其他 | 否 | — |

## 复审触发条件

- `Backend` 字段超过 35 项（说明抽象在膨胀，可能需要拆成"ABI 描述 + 文本发射器"两个接口）；
- 出现第三个目标架构（ARM64），届时"x86-64 共享"的假设失效；
- GAS 路径开始在 Linux 上跑测试，并需要完整 SysV 调用约定。

## 关联

- 需求：FR-13、FR-16、FR-20
- 文档：`05-high-level-design.md` §2 §6、`06-low-level-design.md` §3、`design/architecture.md` §7.0
- 追踪矩阵：FR-13、FR-20 行
