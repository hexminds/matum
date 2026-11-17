---
card_id: TC-0019
title: S2 指令覆盖：宽度细分、ROM 只读全局数组/指针、算术与位运算全通，测试脚本迁 Python
level: L2
status: Done
owner: funnyddq
created: 2026-11-18
related_fr: [FR-28]
related_adr: [ADR-0014]
related_task: [T-15]
related_bug: [BUG-012]
---

# TC-0019 S2 指令覆盖

## 目标

S1 只证明了「matum 产的 ROM 能在 Bochs 里跑起来」。S2 要让这个目标**能写真实代码**：

1. **宽度细分**：`i8/u8/byte/char/bool` 占 1 字节，`i16/u16/i32/u32/int/usize/isize/enum` 占 2 字节；
   不再一律按 2 字节处理。1 字节槽只写 `AL`，载入按符号/零扩展。
2. **ROM 内的只读全局数据**：顶层全局变量与顶层数组落在 ROM 段，可读；写它们编译期拒绝。
3. **数组与指针**：`IR_LOAD_ARR` / `IR_STORE_ARR` / `IR_ELEM_ADDR` / `IR_PTR_ADD` / `IR_PTR_SUB` /
   `IR_PTR_DIFF` / `IR_LEA` / `IR_LOAD_IND` 全部落地，步长按元素真实宽度（1 或 2）。
4. **算术与位运算全覆盖**：`+ - * / % & | ^ << >>`、一元 `-`/`~`、六种比较、符号与非符号两条路径。
5. **测试脚本迁 Python**：`tests/rom8086/test.ps1` 改为薄壳，判定逻辑在 `test.py`（只用标准库）。

## 前置

- ADR-0014 已 Accepted；S1 已入库（`027f62e` / `0e010f3`）。
- ADR-0014「起步范围限定为 S1」条目明确：指令集覆盖属后续里程碑，**至少要有任务卡**。本卡即该卡。

## 范围边界

**做**：8086 后端的宽度模型、数组/指针只读访问、算术位运算、AST 能力门禁、`tests/rom8086` 扩展。

**不做**（留给 S3）：IVT、`INT 10h/13h/16h/19h`、`0F000h` 布局与 ROM 校验和、clean-room BIOS 源码、
可写 RAM 数据段（需要跨段指针或段内 RAM 区，属于新的段模型决策）。

## 验收

- [x] `i8` 负数参与运算时做符号扩展（`-5 + 5 == 0`，若被零扩展成 251 会得 256）
- [x] 全局 `i8`/`i16`/`int` 初值可读回（`1234` / `-5` / `300`）
- [x] 顶层数组按元素宽度寻址（`i8` 步长 1、`i16` 步长 2）
- [x] `address()` + `dereference()` + 指针加减可遍历全局数组
- [x] 算术/位运算 23 项逐项检查全为 `1`（有符号与无符号两条路径各有覆盖）
- [x] 负向：`i64`、越界字面量、局部数组、写全局、`dereference(p)=x`、`f64` 六类诊断带行号且不产 `.bin`
- [x] 全量测试不低于 S1 基线（152/152，16 套件）

## 允许改动的文件（白名单）

- `src/backend/backend_8086.c` / `.h`
- `tests/rom8086/**`（含 `test.py`）
- `src/ir/irgen.c`（仅限 BUG-012 的负数全局初值修复）
- `documents/06-low-level-design.md` §11、`documents/adr/0014-*.md`（负面后果补一条）
- `documents/plan/roadmap.md`、`documents/plan/status.md`、`.ai/**`

## 明确禁止

- 不得改 `src/ir/` 的契约（I-02）：IR 指令集、字段、语义一律不动；只允许修 irgen 的实现缺陷。
- 不得为了让 8086 目标编过而改语言层语义（`int` 必须仍是 `i32` 的别名）。
- 不得削弱既有用例断言；不得把「跳过」写成「通过」。

## 测试计划（先于实现）

1. **正向**：`s2_tables.mtm` —— 符号扩展、全局常量读回、按宽度寻址、指针遍历，全对才打 `S2`。
2. **正向**：`s2_arith.mtm` —— 23 项逐项检查，每项输出一个字符，**整行比对** `1`×23。
3. **负向**：`reject_i64.mtm`、`reject_literal_range.mtm`、`reject_local_array.mtm`、
   `reject_write_global.mtm`、`reject_deref_write.mtm`、`reject_f64.mtm`，断言 `<文件>:<行>: error: …` 且无 `.bin`。

## 实际改动 / 偏离项

### 落地清单

| 文件 | 改动 |
| --- | --- |
| `src/backend/backend_8086.c` | `width8086()` 重写（1 字节 / 2 字节 / 拒绝三档）；`slot_width()` 按真实宽度分配栈槽；`signed8086()` 决定载入扩展方式；新增 `IR_LEA`/`IR_LOAD_IND`/`IR_STORE_IND`/`IR_LOAD_ARR`/`IR_STORE_ARR`/`IR_ELEM_ADDR`/`IR_PTR_*`；`IR_BINOP` 补 `* / % & \| ^ << >>` 与有/无符号分支；门禁新增「写全局 / 写数组元素 / 写指针目标 / 取局部地址 / 字面量超 16 位」五类诊断 |
| `src/ir/irgen.c` | 全局变量初值支持一元负号（BUG-012），否则 `let g: i8 = -5` 静默变成 0 |
| `tests/rom8086/test.py`（新增） | 套件判定逻辑；只用标准库；NASM/Bochs 缺失时显式跳过并说明原因 |
| `tests/rom8086/test.ps1` | 退化为薄壳：转发参数、解析 `MATUM_TEST_JSON:` 行，交给根编排器 |
| `tests/rom8086/s2_tables.mtm` / `s2_arith.mtm`（新增） | 正向用例 |
| `tests/rom8086/reject_*.mtm`（新增 5 条，`reject_i32` 改名为 `reject_i64`） | 负向用例 |
| `documents/06-low-level-design.md` §11 | 宽度模型、字面量范围、无符号语义、全局只读、数组指针五行契约；`test.ps1` 引用改 `test.py` |
| `documents/adr/0014-*.md` | 负面后果补「`u8/u16` 提升陷阱」一条（0.1 → 0.2） |

### 偏离项与过程记录

1. **先走错了一步并已回退（记录以免重犯）**：为了让 `int` 在 8086 上成为 16 位，一度把 `parser.c` 的
   `TOK_INT` 从 `TYPE_I32` 改成独立的 `TYPE_INT`。这让 `datatypes/test_type_aliases` 直接红
   （`int` 与 `i32` 的指针类型不再相等），**印证「`int` 是 `i32` 别名」是语言契约，不能为目标改语义**。
   回退后改由后端 `width8086()` 把 `i32/u32/int/usize/isize` 一律落成 16 位，语言层零改动。
2. **`i32/u32` 在 8086 上允许但只有 16 位**：与 ADR-0014 决策 4「整数 `i8`–`u32`、`usize` 视为 16 位」一致。
   为避免静默截断，新增**字面量 16 位范围门禁**（`-32768..65535`，越界报错）。
3. **`u8/u16` 提升陷阱（未修，登记风险）**：语言的整数提升规则把 `u8/u16` 提升为有符号 `int`，
   而本目标的 `int` 只有 16 位，于是 `u16(60000) / 7`、`u16(60000) > 1000` 会按有符号算。
   无符号语义必须写 `u32`/`usize`。修根因需要前端知道目标 `int` 宽度，与 I-02 冲突，故只写进 `06` §11 与 ADR 负面后果。
4. **测试脚本迁 Python**：`test.py` 不走系统 `%TEMP%`——宿主沙箱拒绝工作区外写文件，`matumc` 会报
   `cannot write file`；工作目录固定在 `tests/_test_tmp/`。
5. **`s2_arith` 用整行比对而非子串**：Bochs 自己的 stdout 会混进 `libpng warning: …` 之类警告，
   取「最后一行」不可靠；改为「存在一整行恰好等于期望串」。
6. **允许改 `src/ir/irgen.c`**：只修 BUG-012 的实现缺陷（负数全局初值），不动 IR 契约。
   该修复同时纠正了 x64 上的同一错误（`let g: i32 = -5` 之前是 0，现在是 -5）。
7. **编排壳实测踩到一次「结果被清理吃掉」**：全量跑到 `rom8086` 时 10 条用例逐条 PASS，套件却被判成 `0/1 FAIL`，
   原因行是 `[fail] test.py 没有输出结果（exit=1）`。根因是 `shutil.rmtree(workdir, ignore_errors=True)`
   排在打印结果之前，而宿主的删除配额钩子拦下清理时抛的不是 `OSError`（`ignore_errors` 兜不住），
   进程在打印那行之前就退出了（stdout 在解释器退出时刷出，所以用例行都在，结果行永远不会出现）。
   修法：**先打印结果再清理**，并给 `main()` 与顶层入口加兜底——用例抛异常时也要交出一条 `rom8086/harness` 失败记录；
   `test.ps1` 侧把 `2>&1` 合并出来的 `ErrorRecord` 转成文本，今后 python 侧 traceback 不会再被静默丢掉。

### 验证

| 项 | 结果 |
| --- | --- |
| 全量测试 | **152 / 152**，16 套件（S1 基线 145，新增 `s2_arith` + 4 条负向 + 1 条改名后拆分） |
| `tests/rom8086` | **10 / 10** |
| 正向证据 | `s2_tables` 输出 `S2`；`s2_arith` 输出 23 个 `1` |
| 负向证据 | 六条 `reject_*` 全部带 `文件:行:` 前缀，退出码非 0，无 `.bin` |
| 自举固定点 | `bootstrap.ps1 -NoClean`：stage1.asm == stage2.asm，SHA256 `058009400DCCC2C0720AC4F21C93ABDA0F087544EB7F64F20C0E1685FB3F02CD`（与 S1 基线一致，`irgen.c` 的修复未改变自举产物） |
| x86-64 回归 | `datatypes` 34/34、`bootstrap` 23/23 全绿，说明 `irgen.c` 的修复没有破坏既有语义 |
