---
title: Matum 低层设计（契约索引）
doc_id: LLD
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: true
---

# 低层设计（契约索引）

本文件是**跨模块契约的索引**：把散落在 `design/`、`implementation/` 中的细节收在一处，并钉住几条"改了就破坏兼容"的约定。详细算法与数据结构在这些文档里，本文件不重复正文，只做权威摘要与指针。

> 冲突裁决：契约条款以本文件为准；实现细节以代码与 `design/architecture.md` 为准；语言行为以 `design/keywords.md`、`design/design.md` 为准。

## 1. 编译单元与阶段契约

| 阶段 | 输入 | 输出 | 失败表现 |
| --- | --- | --- | --- |
| 词法 | 源文本（UTF-8） | `Token[]`（类型、字面值、行号；`asm` 块整体一个 token） | 未闭合字符串/`asm`、非法字符 → 诊断并退出 1 |
| 语法 | `Token[]` | `ASTNode*` 根程序 | 语法错误 → 诊断 + 行号，退出 1 |
| 模块 | 根 AST + `import` 列表 | 合并后的根 AST（非根模块符号已改名） | 模块名冲突、循环导入、私有访问、别名冲突 → 诊断，退出 1 |
| 降级 | 合并后的 AST | `IrProgram`（`IrFunc[]`、`IrGlobal[]`、字面量池） | 未知符号、类型不匹配、重载歧义 → 诊断，退出 1 |
| 发射 | `IrProgram` + `Backend` | 汇编文本（`CodeBuf`） | 内部不变量失败 → 终止并报错（视为 bug） |
| 平台 | 汇编文本 | `.asm` 文件或可执行文件 | 汇编器/链接器失败 → 透传其 stderr，退出 1 |

**契约**：每个阶段只能通过上表的数据结构通信；不允许阶段间共享"隐藏状态"（如发射阶段回头查 AST）。

## 2. IR 契约

| 项 | 约定 |
| --- | --- |
| 指令形态 | 每条至多一个运算符、两个源操作数（`a`、`b`）、一个目标（`dst`） |
| 操作数种类 | `IRV_TEMP`（临时）、`IRV_LOCAL`（局部）、`IRV_GLOBAL`（全局）、立即数、字符串/浮点字面量索引、函数符号、标签 |
| 指令集 | 搬运 `MOVE/LOAD/STORE/LOAD_IND/STORE_IND`；数组与地址 `LOAD_ARR/STORE_ARR/ELEM_ADDR/LEA/ADD_IMM`；指针算术 `PTR_ADD/PTR_SUB/PTR_DIFF`；运算 `BINOP/UNOP/CAST/TOBOOL`；聚合 `STRUCT_COPY/ZERO_MEM/NEW/DELETE`；控制流 `LABEL/JMP/JZ/RET`；调用 `CALL/INTRINSIC`；帧与原文 `LOCAL_DECL/ASM/NOP` |
| 降级拆分规则 | 字段访问 = `ADD_IMM` + `LOAD_IND`；数组访问 = `ELEM_ADDR` + 间接载入；结构体按值 = 地址 + `STRUCT_COPY` |
| 平台无关性 | 指令中**不得**出现寄存器名、段名、方言符号；`mangle_*` 推迟到发射阶段（I-02） |
| 调试输出 | `--ir` 只打印 `from_input` 标记的函数/全局（预置库不混入） |

机器可读定义见 `src/ir/ir.h`。

## 3. 调用约定契约（x86-64）

| 项 | MASM（Windows x64） | GAS（当前实现） |
| --- | --- | --- |
| 整数/指针参数寄存器 | `RCX, RDX, R8, R9` | 序言按 SysV 读取 `RDI, RSI, RDX, RCX, R8, R9` |
| 浮点参数 | `XMM0..XMM3`（与 GP 槽独立计数） | 同左（由 `Backend` 数据表描述） |
| 第 5+ 参数 | 调用者写入 `[RSP+32]` 起，被调者从 `[RBP+48]` 读 | 由 `Backend.stack_param_base` 描述 |
| 影子空间 | 32 字节（必须预留） | 无 |
| `String` 实参 | 占 2 个整数槽（ptr、len），**逆序落位**避免 `RDX` 被覆盖 | 同左 |
| 结构体按值参数 | 占 1 槽，存实参地址，被调者入口复制到自己的栈槽 | 同左 |
| 结构体按值返回 | 隐藏 sret 指针作为第 0 个整数参数，返回时 `RAX` = 该地址 | 同左 |
| 方法调用 | `self` 为第 1 个参数；sret 在 `self` 之前 | 同左 |

已知限制：GAS 的 `call` 落位仍按 Microsoft x64 约定，完整 SysV 调用约定未实现（`plan/risks.md` RISK-02）。

## 4. 类型与布局契约

| 类型 | 大小 | 对齐 | 说明 |
| --- | --- | --- | --- |
| `i8`/`u8`/`bool`/`byte`/`char` | 1 | 1 | 窄类型在运算中提升到 `i32` |
| `i16`/`u16` | 2 | 2 | 同上 |
| `i32`/`u32` | 4 | 4 | `int` 是 `i32` 的别名 |
| `i64`/`u64`/`usize`/`isize`/指针 | 8 | 8 | `usize` 宽度随目标平台（x86-64 为 64 位） |
| `f32`/`f64` | 4 / 8 | 4 / 8 | IEEE 754 binary32/binary64 |
| `String` | 16 | 8 | `{ptr, len}` 胖指针，非 NUL 结尾（ADR-0008） |
| 数组 `T[N]` | `N × size(T)` | 按元素对齐 | 下标从 0 起，无运行期边界检查 |
| `struct` | 字段顺序累加 | 按最大字段对齐 | 值类型，无方法、无继承 |
| `class` | 同 struct + 单继承前缀布局 | 同上 | 值类型语义；`new` 返回 `pointer(Class)` |
| `enum` | 4 | 4 | 有符号整数，`to_number` 转 `int` |

**契约**：`size(T)` 与字段偏移在降级阶段一次算定并写入 IR，发射阶段不得重算（I-03）。

## 5. 命名与符号契约

| 场景 | 规则 | 示例 |
| --- | --- | --- |
| 模块顶层符号 | `<规范化模块名>__<原名>`；模块名中 `.`/`-` 等替换为 `_` | `math.mtm` 的 `add` → `math__add` |
| 根模块 | 不改名（保证 `main`、`print` 稳定） | `main` |
| 用户函数与重载 | `mangle_func(name, is_user, overloaded, index, is_plain_extern)` 决定；重载按参数模式区分 | 由 `Backend.mangle_func` 实现 |
| 全局变量 | `mangle_global` | 由 `Backend.mangle_global` 实现 |
| 字符串/浮点字面量 | 独立标签 `matum_strN` / `matum_fltN` | 不与数组扩容耦合（避免指针失效） |
| 标签 | `matum_L<N>`，函数内全局递增 | `matum_L42` |

## 6. 诊断契约

| 项 | 约定 |
| --- | --- |
| 通道 | 错误写 stderr，正常输出写 stdout（自举前端的诊断仍走 stdout，差异见 `05-high-level-design.md` §3） |
| 格式 | `<文件>:<行>[:<列>]: error: <原因>`。一级一级降级：无列号时 `<文件>:<行>: error: …`；无源位置时 `error: …` |
| 最小字段 | 文件路径、行号、原因描述（中文为主，可含英文标识符）；只有确实没有源位置的工具链/命令行错误才允许省略前两项 |
| 出口 | 统一经 `src/utils.c` 的 `diag_error(file, line, col, fmt, ...)`；一处拼前缀，避免各阶段各写一套 |
| 退出码 | 成功 0；任何编译失败 1；`--help` 0 |
| 变体 | 词法/语法/语义（符号、类型、重载、模块可见性）四类，文案片段被 `compile_error` 用例断言；行号可用时断言里带上 `文件名:行:` |
| 禁止 | 裸数字错误码；"error" 之后无定位信息；把警告当错误静默降级 |

样例行：

```
tests/basics/test_invalid_literal.mtm:3:11: error: invalid binary literal '0b102'
C://src//app//cycle_a.mtm: error: circular import
error: cannot read config file 'matum.json'
```

语义层的现状与缺口：`ast.c` / `irgen.c` 的错误（`new on unknown class`、结构体实参类型不匹配、重载歧义）暂时只有 `error: <原因>`，因为 `ASTNode` 不带行号；补齐位置需要先给 AST 节点加行号字段（见 `07-traceability.md` GAP-04 剩余项）。

## 7. 命令行与库搜索契约

```
matumc [options] <input.mtm>
  -o <file>            产物名（默认由输入名推导）
  -S                   只产汇编
  -c <file>            汇编输出路径
  -L, --lib-path <dir> 追加库搜索目录（可重复；值内可用 ; / : 分隔）
  --config <file>      从 JSON 读 lib_paths / lib_path
  --tokens|--ast|--ir  打印中间表示（只针对输入文件）
  --verbose            详细输出
  --help               帮助
```

搜索顺序（先匹配先赢）：`-L` > `MATUM_LIB_PATH` > `--config` > 内置默认（`src/lib`、`../src/lib`、`../../src/lib`、可执行文件旁 `src/lib`/`../src/lib`/`lib`）。显式 `MATUM_RUNTIME` 优先于搜索路径。

## 8. 预置库契约

| 项 | 约定 |
| --- | --- |
| 注入方式 | 根模块前拼接 `stdio.mtm`（及平台实现 `stdio_win.mtm` / `stdio_linux.mtm`）、`memory.mtm`、`buffer.mtm` 等预置源 |
| 符号归属 | 预置库进根模块，不改名，因此 `print`/`println` 等入口稳定 |
| 扩展方式 | 新库放 `src/lib/*.mtm`，按库名导入；不得修改根模块的命名规则 |
| 内存约定 | 拥有型容器必须 `init`/`deinit` 配对，禁止按值拷贝（`design/memory.md` §7.2） |

## 9. 测试契约

| 项 | 约定 |
| --- | --- |
| 用例声明 | 每个套件 `tests/<suite>/test.ps1` 内 `$TestCases` 数组；`Name`/`File`/`Type` 必填 |
| 用例类型 | `run`、`run_input`、`compile_error`（见 `02-glossary.md` §4） |
| 期望值来源 | 手工推导的 `ExpectOutput` / `ExpectErrors`；不得用被测实现输出反向生成 |
| 隔离 | 每个套件一个 `tests/_test_tmp/<suite>-<pid>/` 工作目录 |
| 报告 | `tests/test_reports/results.json` + `report.html`（含 Token/AST/IR 快照） |
| 固定点 | 根 `bootstrap.ps1`：stage2 用 stage1 汇编产物链接后编译 `matumc.mtm`，`Get-FileHash` 比对 `stage1.asm` 与 `stage2.asm` 的 SHA256 |

## 10. 变更触发

改动以下任一项都属于 L2（需 ADR）：IR 指令集、调用约定、类型布局、命名规则、诊断最小字段、命令行语义、库搜索顺序、预置库注入方式、测试用例契约。
