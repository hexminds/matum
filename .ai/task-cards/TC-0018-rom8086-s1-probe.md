---
card_id: TC-0018
title: S1 探针：matum 产出可启动 16 位 ROM，并在 Bochs 里留下可比对证据
level: L3
status: Done
owner: funnyddq
created: 2026-11-18
related_fr: [FR-28]
related_adr: [ADR-0014]
related_task: [T-15]
---

# TC-0018 S1 探针：可启动 16 位 ROM

## 目标

用最小的代价回答一个问题：**matum 能不能产出一块真正的、能在模拟器里执行的 16 位 ROM？**

只做这一件事。8086 指令集全覆盖、BIOS 中断实现、clean-room BIOS 源码都不在本卡范围内。

## 前置

- **ADR-0014 已 Accepted（2026-11-18，使用者批准）**，宪章 §3.1/§3.2/§8 平台条款同步修订（0.2 → 0.3）。本卡据此转入 `Confirmed`。
- Roadmap 已登记 T-15。

## 开工前的事实（2026-11-18T01:15–01:30 实测）

| 项 | 结论 | 证据 |
| --- | --- | --- |
| NASM 能否出 16 位 flat 镜像 | **能** | `NASM 3.02`；`BITS 16` + `ORG 0F000h` + `-f bin` → 32 字节镜像，opcode `B8 00 B8 / 8E D8 / C6 06 00 00 4D / EB F4` 与源一一对应 |
| 是否需要链接器 | **不需要** | `-f bin` 直出 flat 二进制；ROM 校验和与长度填充由汇编期 `times` + 一个字节修正完成 |
| 16 位 MASM（`ml.exe`） | **没有** | `command -v ml` 为空；MASM 侧只有 64 位 `ml64` |
| Bochs | **已安装，但执行链未打通** | `C:\Program Files\Bochs-3.1`（另有 `C:\Users\marcv\src\bochs-3.1` 一份）。两种装法都在 POST 后停在同一句 `prefetch: EIP [00010000] > CS.limit [0000ffff]`，既无 `0xE9` 输出也无后续日志 |
| 已排除的 Bochs 假设 | ①`romimage` 缺 `address=` / 镜像不是 64KB 整（报 `System BIOS must end at 0xfffff`，已修）②选项 ROM 校验和不为 0（主板 BIOS 会跳过，已修）③复位向量写成 2 字节近跳导致跳到 `FFF3`（已改 `EA` 远跳） | 三次都是真实错误并已改正，但都没换来执行证据 |

### 追加判定（2026-11-18T01:32，决定性）

用「原厂 BIOS + 标准引导扇区」做对照，把"是不是我们镜像的问题"彻底排除：

| 对照实验 | 结果 |
| --- | --- |
| `BIOS-bochs-latest`（SeaBIOS 128KB @E0000）+ 软盘引导扇区（`mov al,'B'; out 0xE9,al` … `55AA`） | 无 `BOOT!` 输出；日志同样停在 `prefetch: EIP [00010000] > CS.limit [0000ffff]` |
| `BIOS-bochs-legacy`（64KB @F0000）+ 同一引导扇区 | 同上，**连报错的 tick 都相同（229368）** |
| 自有 64KB BIOS（复位向量在 `FFF0`、`EA` 远跳、`ORG 0F000h`）+ 同一套件 | 同上 |
| `cpu: model=pentium` / 默认模型 | 无差异 |

两种完全不同的 BIOS 镜像、CPU 模型、启动介质都停在同一处、同一 tick —— 说明失败发生在 **Bochs 自己的启动路径**上，我们产的镜像连"被执行的机会"都还没有。

**当时的结论：Bochs 这一关是本卡的主要未知，且已确认与 matum、与我们的镜像都无关。** 先把 Bochs 跑通（或换模拟器），再加 matum 的发射，否则会把两边的失败混在一起。

### 真正的根因（2026-11-18T01:36，用 Bochs 自带的内部调试器定位）

源码树 `C:\Users\marcv\src\bochs-3.1` 里那份 `bochs.exe` 是**带调试器**的构建（`config.h` 有 `BX_DEBUGGER 1`），
用 `-dbg` 进去单步，第 0 步就露馅：

```
Next at t=0
(0) [0x0000fffffff0] f000:fff0 (unk. ctxt): (invalid)                 ; ffff
```

复位向量处读回来是 `0xFF`。再用 `xp /16xb 0xffff0` 读物理内存：

| 探测 | 结果 |
| --- | --- |
| 我们自己的 64KB 镜像（`jmp $` 复位向量） | `0xF0000` 起全 `0xFF` —— 镜像不在内存里 |
| 原厂 `BIOS-bochs-latest` 128KB @ `0xE0000` | `0xE0000` 与 `0xFFFF0` 同样全 `0xFF` |
| 物理 `0x00000` | 全 `0x00`（RAM），CPU 从这里开始执行零字节 |

于是"229368 tick 后 `prefetch: EIP [00010000]`"完全解释得通：复位取指失败 -> `0xFF` 是非法指令 -> `#UD` ->
IVT 全零 -> 跳到 `0000:0000` -> 一路执行 `00 00`（`add [bx+si],al`）到 `0xFFFF` -> `EIP` 越过 64K 段界限。
**与镜像内容、BIOS 版本、CPU 模型全都无关，所以 tick 数一模一样。**

根因在 `memory/misc_mem.cc` 的 `load_BIOS()`：它按 `offset = romaddress & BIOS_MASK` 往 4MB 缓冲写，
而读路径 `memory/memory.cc` 用 `BIOS_MAP_LAST128K(a20addr)` 把 `0xE0000-0xFFFFF` 映到缓冲**最后** 128KB。
只要显式写 `romimage: ..., address=0xE0000/0xF0000`，两边就错位；**省略 `address=`** 时
`romaddress = ~(size-1)`，写入偏移与读取偏移才对上。

验证（同一个调试器，配置只改一行）：

```
Next at t=0
(0) [0x0000fffffff0] f000:fff0 (unk. ctxt): jmpf 0xf000:e05b          ; ea5be000f0
```

复位向量回来了，SeaBIOS 正常引导，软盘引导扇区的 `out 0xE9` 打出 `BOOT!`。

**结论修正：不是 Bochs 坏在启动路径，而是我们的 `bochsrc` 用了 `address=`。** 这条坑写进了
`06-low-level-design.md` §11 与 `tests/rom8086/test.ps1` 的注释，避免后来人重走一遍。

探针产物（临时目录，可复现）：`%TEMP%\rom8086\`，含 `optrom.asm`（选项 ROM）、`bios64k.asm`（自有 BIOS）、
`bootsect.asm`（引导扇区）、`probe_bios.asm`（能打出 `MATUM-ROM-OK` 的 64KB BIOS）、`bochsrc*.txt` 若干。

## 验收（S1 的口径）

- [x] `bochs` 能以我们产的镜像启动，并在**不改配置**的前提下稳定复现"执行到我们自己的代码"的证据：
  端口 `0xE9` 输出出现 `MATUM`，或 `B8000` 显存首字符变成预期值
  —— 手写对照 BIOS 打 `MATUM-SMOKE`；matum 产的镜像打 `OK`（循环 + 函数调用 + 分支都算对才打得出 `O`）
- [x] 证据可从日志/内存 dump 自动比对，不依赖人眼看屏幕（NFR-05 同源：判定必须是可复现的机器结论）
  —— `tests/rom8086/test.ps1` 用 `Start-Process` 抓 Bochs 标准输出做 `-match`，不落任何人工判断
- [x] 同一个 `.mtm` 源经 `matumc --target=8086-rom` 走到 `nasm -f bin`，中间产物（`.asm`）与最终 `.bin` 都可复现
  —— 断言链：`.asm` 含 `bits 16`/`org 0`、`.bin` 恰好 65536 字节、偏移 `0xFFF0` 首字节是 `0xEA`
- [x] 新增用例进测试套件，且失败时有明确诊断（不是"ROM 没反应"这种无法定位的输出）
  —— 失败信息区分"asm 缺 bits 16 / org 0"、"ROM 长度 N != 65536"、"复位向量首字节 0xNN != 0xEA"、"Bochs 输出里没有 OK"

## 允许改动的文件（白名单，S1 阶段）

- `src/backend/inline_asm.c` / `.h`（新增 `nasm` 方言渲染；16 位操作数形状）
- `src/backend/backend_8086.c` / `.h`（新增，指令选择的最小骨架）
- `src/platform/rom8086/`（新增：写 `.asm`、调 `nasm -f bin`、长度填充与校验和）
- `src/main.c`（新增 `--target=8086-rom` 选项与分派）
- `tests/rom8086/`（新增套件 + `test.ps1` + `bochsrc` 模板）
- `documents/06-low-level-design.md`（新增目标契约）、`documents/04-tech-selection.md`（NASM/Bochs 进工具链表）
- `documents/plan/roadmap.md`、`status.md`、`.ai/**`

## 明确禁止

- 不得改 `src/ir/`（I-02）；需要改 IR 才能完成 16 位发射，说明 ADR-0014 应作废，而不是绕过。
- 不得引入自研汇编器/链接器（宪章 §3.2、ADR-0006）。
- 不得把 IBM 5150 BIOS 原始列表写入仓库（版权）。
- 不得为了让用例过而放宽断言或跳过执行证据。
- 通用禁止项见 `AGENTS.md` 红区。

## 测试计划（先于实现填写）

1. **环境用例**：`tests/rom8086/bochs_smoke` —— 用手写的 `.asm` 产 ROM，断言 Bochs 日志里出现标记字符。**它先红**，
   证明判定通道本身可用；这条不依赖 matum。
2. **发射用例**：`tests/rom8086/emit_hello` —— 同一个源文件由 `matumc --target=8086-rom` 发射，断言 `.asm` 含
   预期指令、`.bin` 长度与校验和正确、Bochs 里出现同一标记。
3. **负向用例**：源里用 `f64` / `String` 时，编译期报 `<文件>:<行>: error: <特性> is not supported on target 8086-rom`
   并以非零退出，**不产出 `.bin`**。

## 实际改动 / 偏离项（完成后填写）

### 落地清单

| 文件 | 改动 |
| --- | --- |
| `src/backend/backend_8086.c` / `.h`（新增） | 8086 发射器 + AST 能力门禁。发射器不做寄存器分配：每条 IR 都是"操作数进 AX/BX -> 算 -> 写回栈槽"；覆盖 `MOVE/LOAD/STORE/CAST/BINOP/UNOP/TOBOOL/JZ/JMP/LABEL/RET/CALL/LOCAL_DECL/ASM`，其余一律报错 |
| `src/platform/rom8086/rom8086.c` / `.h`（新增） | 调外部 `nasm -f bin`。`MATUM_NASM` 优先，其次 PATH。Windows 上把整条命令再包一层引号，绕开 `cmd /c` 吃掉首尾引号的坑 |
| `src/main.c` | `--target=8086-rom` 解析与分派；默认产物名改 `.bin`；`-S` 时只留 `.asm` |
| `src/codegen.c` / `.h` | 新增 `codegen_generate_8086()`：门禁 -> IR -> 8086 发射 |
| `src/backend/backend.h` | `CodegenTarget` 增加 `CODEGEN_NASM16` |
| `src/backend/inline_asm.c` | `format_operand()` 增加 NASM 分支：内存操作数 `word [sym]`，无 `ptr`、无 `rip` |
| `CMakeLists.txt` | 两个新源文件进 `SOURCES` |
| `tests/rom8086/`（新增） | `smoke_bios.asm`（手写对照 BIOS）、`emit_loop.mtm`、`reject_f64.mtm`、`test.ps1`、`meta.json` |
| `.gitignore` | `*.asm` 是全仓忽略规则，给 `tests/rom8086/*.asm` 开例外；`tests/rom8086/*.bin` 不入库 |
| `documents/06-low-level-design.md` | §7 加 CLI 行、§9 加 `rom` 用例形态、新增 §11「16 位 8086 ROM 目标契约」含 Bochs 坑 |
| `documents/04-tech-selection.md` | §4 登记 nasm / bochs 为外部工具（不打包） |
| `documents/plan/roadmap.md` | T-15 改为「S1 达成」 |
| `documents/plan/status.md` | 回填 145 用例、新套件、§7 记录 |

### 偏离项

1. **白名单外的新增文件**：`src/codegen.c`/`.h`、`src/backend/backend.h`、`CMakeLists.txt`、`.gitignore`、`documents/04-tech-selection.md` 不在卡的白名单里。
   这几处是**目标必须挂上去的接缝**（新 `CodegenTarget` 枚举、发射入口、构建清单、全仓 `*.asm` 忽略规则的例外、依赖登记），
   没有它们新代码进不了构建。没有改 `src/ir/`，也没有碰 x86-64 后端的任何行为。
2. **整数宽度按 16 位处理**：`i32`/`i16`/`i8` 在 8086 上一律 2 字节，`i64` 与指针直接拒绝。这是 S1 的取舍，写进了 `06` §11。
3. **不分配寄存器**：每条指令都经栈槽中转，代码慢且长。S1 只求可执行与可判定，寄存器分配留给 S2。
4. **`call` 只支持用户函数**：`print` 等预置库函数一律 `error: external function 'print' is not available on target 8086-rom`。
   S1 的输出通道是内联汇编的 `out 0xE9`，不是 `print`。
5. **没有做 ROM 校验和**：系统 BIOS 镜像由 Bochs 直接装载，不走"选项 ROM 校验和为 0"那条路，故未实现校验和修正。
   S2 若要做可插拔 BIOS/选项 ROM，需要补。
6. **受控文档一次只升 0.1**：`06` 0.7→0.8、`04` 0.1→0.2、`roadmap` 0.13→0.14，均在同一笔提交里。

### 验证

| 项 | 结果 |
| --- | --- |
| 全量测试 | **145 / 145**（142 -> 145，新增 `rom8086` 三条） |
| `tests/rom8086` | 3/3：`smoke`、`emit_loop`、`reject_f64` |
| 手写对照 BIOS | Bochs 标准输出含 `MATUM-SMOKE` |
| matum 产的镜像 | Bochs 标准输出含 `OK`（`while` + 函数调用 + `==` 比较全部走对才可能输出 `O`） |
| 负向 | `reject_f64.mtm:3: error: floating point is not supported on target 8086-rom`，退出码 1，无 `.bin` |
