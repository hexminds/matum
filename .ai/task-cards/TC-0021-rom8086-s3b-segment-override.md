---
card_id: TC-0021
title: S3b 跨段访问与 ROM 例程调用：asm 段超越、远立即数、调 VGA POST 装 IVT、文本显存
level: L2
status: Done
owner: funnyddq
created: 2026-11-18
related_fr: [FR-28]
related_adr: [ADR-0013, ADR-0014]
related_task: [T-15]
related_bug: []
---

# TC-0021 S3b 跨段访问与 ROM 例程调用

## 目标

S3a 把段模型改成「代码在 ROM、数据在 RAM」，但仍**够不到别的段**：`asm {}` 拒绝冒号，
所以既写不进文本显存（`0xB800`）、也读不了中断向量表（`0x0000`），更调不了 ROM 里的例程。
S3b 补的就是这一层，它是后续 clean-room BIOS（要自己实现 POST、中断派发）的直接前置：

1. **段超越前缀**：`[es:di]`、`[es:bx + si + 4]`、`[es:160]`（段内直接偏移），仅 8086 目标。
2. **远立即数**：`call 0C000h:0003h`，用来调用 ROM 例程，仅 8086 目标。
3. **调 VGA ROM 的 POST 入口装 IVT**：这个目标没有系统 BIOS，复位时 IVT 是空的；
   真实 BIOS 的做法是扫描 ROM 空间、调用各 ROM 的 POST 入口，由 ROM 自己填向量表。
4. **用例证明三方互通**：BIOS 写显存 → 我们跨段读；我们跨段写 → BIOS 读回；
   语言层循环写整行 → BIOS 逐字符读回。

## 前置

- S3a 已入库（`9593c92` / `660dd40`），`tests/rom8086` 11 条全绿。
- ADR-0013 的复审触发条件 3 明确要求「子集外的形态先扩 ADR 再扩实现」，本卡同时把 ADR-0013 扩到 0.4。

## 范围边界

**做**：`inline_asm.c` 的段超越与远立即数解析、目标门禁、渲染；`s3b_seg.mtm` 用例；x64 拒绝用例；
ADR-0013 §5、`06` §11 的 asm 契约与 ROM 调用约定；bug-log 记账。

**不做**（S3c 及以后）：

- **中断处理函数本体**：要 `iret` 结尾、且不能走函数序言（`push bp`/`sub sp`/`pop bp`/`ret`），
  需要「裸函数」形态；当前 `asm {}` 是语句级插入，做不出整个 handler。
- 我们自己的 `INT 10h/13h/16h/19h` 实现（clean-room BIOS 正文）、`0F000h` 布局细化。
- **内联汇编里的符号不再做名字改写**：asm 块是原样文本，引用 matum 全局必须写 NASM 侧的修饰名
  （`mtm_g_<name>`，`06` §11「符号命名」已定）。让汇编器认识源码名要给 `inline_asm_render`
  一个符号解析入口，属独立改动，不在本卡范围。
- far pointer 类型、`段:符号` 形态的远操作数（只支持 `立即数:立即数`）。

## 验收

- [x] `[es:di]`、`[es:bx + si + 4]`、`word [es:di]`、`[es:160]` 能编译并经 NASM 出正确机器码
- [x] `call 0C000h:0003h` 能编译（`9A` 远调用）
- [x] 段超越与远立即数在 x64 目标上报错，且带 `.mtm` 行号、不产 `.bin`
- [x] 调 VGA POST 后 `IVT[0x10]` 非零（由 ROM 自己填，不是我们硬写的地址）
- [x] BIOS 写显存 → 我们跨段读回一致；我们跨段写 → BIOS `AH=08` 读回一致
- [x] `main` 正常返回 `_halt`，输出恰好一行（不因寄存器被 ROM 例程污染而重启）
- [x] `tests/rom8086` 12/12、`tests/asm` 12/12，全量不低于 S3a 基线

## 允许改动的文件（白名单）

- `src/backend/inline_asm.c`（段超越、远立即数、目标门禁）
- `tests/rom8086/**`、`tests/asm/**`
- `documents/adr/0013-inline-asm-tatum-subset.md`、`documents/06-low-level-design.md` §11
- `documents/plan/roadmap.md`、`documents/plan/status.md`、`.ai/**`

## 明确禁止

- 不得改 `src/ir/`（I-02）：段寄存器与远调用不进 IR，`IR_ASM` 仍只带文本与行号。
- 不得让 x64 目标「静默接受」段超越再交给 `ml64` 报错（NFR-05：不许静默降级）。
- 不得把「Bochs 超时」当成通过；不得削弱既有 153 条断言。

## 测试计划（先于实现）

1. **正向**：`s3b_seg.mtm` —— 4 项检查（IVT 非零 / BIOS 写我们读 / 我们写 BIOS 读 / 整行写逐字符读），
   每项输出一个字符，**整行比对** `1`×4。
2. **负向（x64）**：`inline_asm_seg_x64.mtm`、`inline_asm_far_x64.mtm` —— 必须报目标不支持的诊断。
3. **回归**：`inline_asm.mtm` 等 10 条既有 asm 用例不变绿变红。

## 实际改动 / 偏离项

### 落地清单

| 文件 | 改动 |
| --- | --- |
| `src/backend/inline_asm.c` | 新增 `k_segregs`（`es/cs/ss/ds`）；`AsmOperand` 加 `seg` 字段与 `OP_FAR`；`parse_memory()` 识别地址表达式首项的 `seg:` 前缀（含「段内直接偏移」`[es:0]`）；`parse_operand()` 识别 `立即数:立即数`；两处都按 `CODEGEN_NASM16` 门禁，x64 报目标不支持；删掉语句级「冒号一刀切」检查 |
| `tests/rom8086/s3b_seg.mtm`（新增） | 跨段访问正向用例（4 项逐字符），文件头写明三条契约 |
| `tests/rom8086/test.py` | 用例表 11 → 12，加 `s3b_seg`（整行 `1111`） |
| `tests/asm/inline_asm_seg_x64.mtm` / `inline_asm_far_x64.mtm`（新增） | x64 目标拒绝段超越与远立即数 |
| `tests/asm/test.ps1` | 用例表 10 → 12 |
| `documents/adr/0013-*.md` | 0.3 → 0.4，新增 §5「段超越与远立即数」及负面后果、复审触发条件 |
| `documents/06-low-level-design.md` §11 | 0.10 → 0.11，asm 语法表补两行；新增「调用 ROM 例程的约定」 |
| `documents/plan/roadmap.md` | 0.16 → 0.17，T-15 转「S3b 达成」 |

### 偏离项与过程记录

1. **`C000:0003` 不是 INT 10h 入口，而是 VGA ROM 的 POST 入口**（关键发现）。第一版探针把 IVT[0x10]
   硬填成 `C000:0003` 再 `int 0x10`，结果每次调用都会在屏幕左上角写一遍 "Bochs"——因为跑的是 POST 逻辑。
   正确做法是**只调一次 POST 入口，由 ROM 自己装 IVT**；这也解释了真实 BIOS 为什么要在 POST 阶段
   扫描 `C0000–E0000` 找 `55 AA` 签名。
2. **VGA POST 破坏 `BP`，导致 ROM 无限重启**。探针输出 `SRSRSR…`：`main` 返回后没有回到 `_halt`，
   而是整块 ROM 从复位向量重跑。定位过程：先确认 `SS:SP` 被完整恢复（call 前后都是 `1000:FFF8`），
   再单独测「POST → 直接 hlt」正常、「POST → 正常返回」异常，最后发现 `push bp`/`pop bp` 包住就正常。
   结论：**ROM 例程没有 ABI 保证**，调用前必须自己保护 `bp/bx/ds/es/si/di`。
3. **`hlt` 只有在「IVT 已装、且不开中断」时才停得住**。中途试过在 asm 块里 `sti`，结果未处理的
   硬件中断（IVT 对应项为空）把控制流带到 `0000:0000`，同样表现为无限重启。
4. **`[es:0]` 一度被「必须有寄存器或符号基址」的规则挡住**：那条规则是为 x64 的绝对地址准备的
   （`[0x1234]` 在 PE 下无意义），但 8086 的段内直接偏移是合法且必需的形态（IVT 就在低端）。
   修法是把例外限定为「8086 目标 + 有段前缀」，x64 的拒绝口径不变。
5. **asm 里的符号要写修饰名，且这条限制会伪装成别的问题**：第一版用例写 `mov di, [vid_off]`，
   报 `symbol 'vid_off' not defined`；NASM 因为找不到符号把指令长度算短，随后又报了一长串
   `label changed during code generation`，看起来像"标签冲突"，其实根因只有一个。
   改用 `mtm_g_vid_off` 后编译通过，但**运行时仍读不到值**——这次的原因不是符号，而是**没调 VGA POST**：
   显存未初始化时 `0xB800` 段不可用。两次失败现象相似、原因完全不同，已把两条都写进用例文件头。

### 验证

| 项 | 结果 |
| --- | --- |
| `tests/rom8086` | **12 / 12**（新增 `s3b_seg`） |
| `tests/asm` | **12 / 12**（新增 2 条 x64 拒绝） |
| 正向证据 | `s3b_seg` 输出恰好一行 `1111`（Bochs `port_e9_hack`）；`s3_ram` 仍 `11111`，`s2_arith` 仍 `1`×23 |
| 段超越机器码 | `mov al, [es:di]` → `26 8A 05`；`mov byte [es:bx+2], 65` → `26 C6 47 02 41` |
| 远调用机器码 | `call 0C000h:0003h` → `9A 03 00 00 C0` |
| 全量测试 | 见 `plan/status.md` |
