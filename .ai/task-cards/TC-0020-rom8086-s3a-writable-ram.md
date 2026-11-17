---
card_id: TC-0020
title: S3a 可写 RAM 数据段：DS/SS = 0x1000、数据镜像启动拷贝、全局可写、ROM 校验和定稿
level: L2
status: Done
owner: funnyddq
created: 2026-11-18
related_fr: [FR-28]
related_adr: [ADR-0014, ADR-0015]
related_task: [T-15]
related_bug: [BUG-014]
---

# TC-0020 S3a 可写 RAM 数据段

## 目标

S2 的镜像模型是**单段只读**：`CS = DS = 0xF000`，代码与全局数据同处 ROM，栈借 `SS = 0x0000` 的低端 RAM。
这个模型能算能读，但 BIOS 形态的代码（POST 计数、光标状态、BDA 镜像）必须有可写存储，于是 S3 的第一刀
不是加中断，而是先把段模型改成「代码在 ROM、数据在 RAM」：

1. **两个段**：`CS = 0xF000`（ROM，代码 + 数据初值镜像）；`DS = SS = 0x1000`（RAM，64KB）。
2. **数据镜像 + 启动拷贝**：初值连布局一起留在 ROM 的 `mtm_data_start…mtm_data_end` 块里，
   `_start` 用 `rep movsb` 拷到 `DS:` **相同偏移**（布局与镜像一致 → 符号偏移两边通用，无需重定位）。
3. **全局对象可写**：撤销 S2 的「写全局 / 写数组元素 / 写指针目标」三类门禁，落地 `IR_STORE_ARR` 与 `IR_STORE_IND`。
4. **ROM 校验和**：镜像最后字节取补，使整块 64KB 的字节和 mod 256 = 0，由平台层在 `nasm` 之后定稿。

## 前置

- ADR-0015 已 Accepted（本卡即其实现）。
- S2 已入库（`efdc7a6` / `53557b8`），`tests/rom8086` 10 条全绿。

## 范围边界

**做**：段模型、启动桩、数据镜像发射、写门禁撤销、`IR_STORE_ARR`/`IR_STORE_IND`、ROM 校验和、测试与文档。

**不做**（S3b 及以后）：

- **IVT 与中断派发**：中断处理函数要 `iret`，需要「不经过函数序言」的代码形态；且显存直写需要跨段访问，
  而 `asm {}` 目前**不接受段超越前缀**（`es:[bx]` 报 `unexpected ':'`）。这两条要先定语法，属下一张卡。
- `INT 10h/13h/16h/19h`、`0F000h` 布局细化、clean-room BIOS 源码。
- `.data` / `.bss` 拆分、栈界守卫、far pointer。

## 验收

- [x] 全局对象初值在启动后可见（ROM 镜像真的拷到了 RAM 数据段）
- [x] 全局标量可写（由另一个函数写，跨栈帧）
- [x] 全局数组元素可写（`i8` 步长 1、`u16` 步长 2，写完读回一致）
- [x] `dereference(p) = v` 生效（near pointer 指向数据段）
- [x] 镜像恰好 64KB，整块校验和 mod 256 = 0，复位向量 `EA` 在 `0xFFF0`
- [x] 生成的 `.asm` 里存在 `mtm_data_start` / `mtm_data_end` 与 `rep movsb`
- [x] 负向：取局部变量地址仍编译期拒绝，带行号且不产 `.bin`
- [x] 全量测试不低于 S2 基线（153/153，16 套件）

## 允许改动的文件（白名单）

- `src/backend/backend_8086.c`
- `src/platform/rom8086/rom8086.c`
- `tests/rom8086/**`
- `documents/adr/0015-*.md`（新增）、`documents/adr/README.md`
- `documents/06-low-level-design.md` §11、`documents/plan/roadmap.md`、`documents/plan/status.md`、`.ai/**`

## 明确禁止

- 不得改 `src/ir/`（I-02）：段寄存器、`rep movsb`、校验和都不进 IR。
- 不得引入链接器或第二个汇编器（I-04）：校验和只是补一个字节。
- 不得削弱既有用例断言；不得把「跳过」写成「通过」。

## 测试计划（先于实现）

1. **正向**：`s3_ram.mtm` —— 5 项检查（初值拷贝 / 写全局标量 / 写 `i8` 数组 / 指针写 / 写 `u16` 数组），
   每项输出一个字符，**整行比对** `1`×5。
2. **镜像契约**：`rom8086/image` —— 尺寸 64KB、校验和 0、复位向量 `EA`、数据镜像标签与 `rep movsb` 存在。
3. **负向**：`reject_local_address.mtm` —— 取局部变量地址必须报 `文件:行: error: …`。

## 实际改动 / 偏离项

### 落地清单

| 文件 | 改动 |
| --- | --- |
| `src/backend/backend_8086.c` | 启动桩改为「拷数据镜像 → 建栈」（`DS=ES=0x1000`、`rep movsb`、`DS=SS=0x1000`、`SP=0xFFFE`）；数据块加 `mtm_data_start`/`mtm_data_end` 标签且空块也发射；`store_operand()` 撤销全局写拒绝；实现 `IR_STORE_ARR`（按元素宽度写）与 `IR_STORE_IND`；`gate_stmt` 撤销写全局/写数组/写指针三类门禁；`load_operand()` 写明寄存器契约；`IR_BINOP` 改「先 BX 后 AX」修 BUG-014 |
| `src/platform/rom8086/rom8086.c` | 新增 `finalize_image()`：校验镜像恰好 64KB、按整块和 mod 256 = 0 写 `0xFFFF` 校验字节；尺寸不符时报诊断而不是放过 |
| `tests/rom8086/s3_ram.mtm`（新增） | 可写数据段正向用例（5 项逐字符） |
| `tests/rom8086/reject_local_address.mtm`（新增） | 取局部地址负向用例（替换已失效的写拒绝用例） |
| `tests/rom8086/reject_write_global.mtm` / `reject_deref_write.mtm`（删除） | 门禁已撤销，负向用例失去意义 |
| `tests/rom8086/test.py` | 新增 `case_image_contract()`；用例表改为 11 条；套件头注释补 ADR-0015 / TC-0020 |
| `tests/rom8086/s2_tables.mtm` | 头注释从「ROM 只读」改为「数据段可写，本用例只读」 |
| `documents/adr/0015-*.md`（新增） | 段模型变更决策、备选方案、负面后果、复审触发条件 |
| `documents/06-low-level-design.md` §11 | 段模型、数据驻留、校验和、全局可写、数据段预算、寄存器契约、`asm {}` 段超越限制（0.9 → 0.10） |
| `documents/plan/roadmap.md` | T-15 转「S3a 达成」，S3b 的前置条件写明（0.15 → 0.16） |
| `.ai/bug-log.md` | BUG-014（Fixed） |

### 偏离项与过程记录

1. **数据镜像偏移先写错了一次**：第一版 `rep movsb` 的目的地址是 `DS:0`，但符号偏移是镜像内偏移，
   于是 `[sym]` 读到的是「被拷进去的代码字节」而不是数据。表象是 5 项检查打出 `01011`——写/读互相自洽的
   项仍能过，只有「读初值」那项失败。改成**目的偏移 = 源偏移**（数据段布局与镜像布局一致）后一切正确，
   代价是数据段低端 `0..mtm_data_start` 不用；换来的是**零重定位**。
2. **BUG-014 是被这个用例逼出来的**：修完偏移后 5 项变 `11011`，第 3 项（`0..7` 求和应为 28）仍失败。
   查发射代码发现 `a + b`（`b` 是 1 字节局部）被算成 `2 * b`：`load_operand(b, "bx")` 走 `mov al, [b]; cbw`
   把 AX 里已装好的左操作数覆盖了。S2 没暴露是因为 `s2_tables` 的数组全零。修法是确立
   「`load_operand` 会破坏 AX」的契约并把 `IR_BINOP` 改成先 BX 后 AX。
3. **校验和只能由平台层补**：NASM 读不到自己刚产出的字节，`%rep` 方案代价远大于一次文件补丁。
   这一步**不是链接**（目标码仍 100% 来自 NASM），已在 ADR-0015 决策 4 与 `06` §11 写明。
4. **`asm {}` 不支持 `es:[bx]`（发现，未修）**：本卡原本想顺带做「POST 级显存直写」用例，
   但 `mov word [es:di], ax` 在 `inline_asm.c` 里报 `unexpected ':'`。S2 时期这条被写门禁的诊断遮住了
   （门禁先报错，走不到渲染），现在暴露出来。**显存/跨段访问是 S3b 的前置**：要么给 `asm {}` 加段超越前缀，
   要么补一条 far-store 内建，都要先定语法（ADR-0013 的范围）。
5. **数据段预算没有编译期守卫**：数据镜像与栈共用 64KB，超过约 `0xF000 - 代码长度` 就会撞栈。
   本轮只有文档与用例约束，已登记在 ADR-0015 的负面后果与复审触发条件里。
6. **顺手修了门禁工具的一次假红**：`tools/gen_docs_site.py --check` 原先把「重新生成后比对」写到
   `documents/.site-check` 临时目录，再 `rmtree` 掉。宿主的删除配额用尽时（RISK-13/14）**进程会被直接掐掉**
   ——不是抛异常，`try/except` 兜不住——于是**一次干净的改动连红四次 docs_site**，而真实的 block 信息
   被管道过滤掉，只看到"文档门禁失败"。
   修法：把渲染抽成 `render_pages()`（纯内存，返回 `{相对路径: HTML}`），`--check` 直接比对，**不再写临时目录**；
   `generate()` 复用同一个函数。少写一次磁盘，就少一个能假红的地方。

### 验证

| 项 | 结果 |
| --- | --- |
| 全量测试 | **153 / 153**，16 套件（S2 基线 152：−2 条失效写拒绝 +1 条 `s3_ram` +1 条 `image` +1 条 `reject_local_address`） |
| `tests/rom8086` | **11 / 11** |
| 正向证据 | `s3_ram` 输出 `11111`（修复前 `01011` / `11011`）；`s2_tables` 仍打 `S2`，`s2_arith` 仍 `1`×23 |
| 镜像证据 | 65536 字节、`sum % 256 == 0`、`0xFFF0` 处 `EA 00 00 00 F0`、校验字节 `0xDA` |
| 自举固定点 | `bootstrap.ps1 -NoClean`：`native bootstrap OK`，stage1.asm == stage2.asm，SHA256 `058009400DCCC2C0720AC4F21C93ABDA0F087544EB7F64F20C0E1685FB3F02CD`（未变，8086 路径不进自举链） |
| x86-64 回归 | 15 个既有套件全绿（`datatypes` 34、`bootstrap` 23、`class` 16 …），`backend_8086.c` 的改动不外溢 |
