---
title: Matum 编译器成熟度补强开发计划（P0～P3）
doc_id: COMPILER_MATURITY_PLAN
version: 0.37
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum 编译器成熟度补强开发计划（P0～P3）

本文件面向跨会话持续开发，记录 `matum` 从「语义完整、可自举的等价降级器」演进为「高质量、可调试、易维护、三平台一致的系统编译器」的分阶段执行计划与进度清单。

> 定位：`source_of_truth: false`（派生执行计划）。阶段与门禁以 [plan/roadmap.md](./roadmap.md) 为准，最新运行数字与实测基线以 [plan/status.md](./status.md) 为准，缺陷以 [.ai/bug-log.md](../../.ai/bug-log.md) 为准。

---

## 1. 进度总览（跨会话续接看板）

| 阶段 | 切片 ID | 主题 | 前置 | 状态 | 对应任务卡 / ADR |
| --- | --- | --- | --- | --- | --- |
| P0 | **CM-01** | Windows 本机全量基线复核 + 同步 `status.md` | — | **Done**（2026-12-31） | 见 [plan/status.md](./status.md) |
| P0 | **CM-02** | 消费 `tatum` `TC-503` 回执，Ubuntu `tcc 0.9.28rc` 复验 109/109 零告警 | `tatum` 提交 `TC-503` | Pending | 跨仓回执 `.ai/inbox/2026-12-31-tatum-to-matum-tinycc-s2-receipt.md` |
| P0 | **CM-03** | `NP-13` Linux 全量语言套件打通（关闭 `RISK-02`） | — | Pending | 待开卡 |
| P0 | **CM-04** | 同步过期受控文档（`01-charter.md` §3.2、`next-phase-plan.md`） | — | **Done**（2026-12-31，`ADR-0074` Accepted，不变量 `I-01`～`I-12` 不变） | [ADR-0074](../adr/0074-charter-sync-implemented-capabilities.md) |
| P1 | **CM-05** | P1-a 第 1 批：清零 `irgen.c` 指针/函数 `lea` 相关 `incomplete = 1`（`L2365`/`L3422`/`L3446`） | CM-01 | **Done**（2026-12-31） | [TC-0290](../../.ai/task-cards/TC-0290-cm05-ssa-ptr-sub-diff-fnptr.md) |
| P1 | **CM-06** | P1-a 第 2 批：清零 `irgen.c` 一元/二元/下标/字段/结构体赋值剩余 `incomplete = 1` | CM-05 | **Done**（2026-12-31，注：`TYPE_STR .len` 暂留兜底） | [TC-0291](../../.ai/task-cards/TC-0291-cm06-ssa-tuple-range.md) |
| P1 | **CM-07** | P1-a 第 3 批：清零 `irgen.c` 枚举/`match`/`?`/方法调用/边界检查/`sret`/`return` 剩余 `incomplete = 1` | CM-06 | **Done**（2026-12-31，已完成 19 处审计与全部可表达路径双发射：`get_unchecked`/`set_unchecked`、`lower_panic`、枚举构造与负载写入、`sret` 入口参数与常规 `return`、`?` 错误传播、枚举 `match`；仅留 `emit_bounds_panic` 防御兜底与 `AST_ASM` 不可表达边界） | [TC-0292](../../.ai/task-cards/TC-0292-cm07-ssa-arr-unchecked.md)、[TC-0293](../../.ai/task-cards/TC-0293-cm07-ssa-panic.md)、[TC-0329](../../.ai/task-cards/TC-0329-cm07-ssa-enum-construct.md)、[TC-0330](../../.ai/task-cards/TC-0330-cm07-ssa-sret-return.md)、[TC-0331](../../.ai/task-cards/TC-0331-cm07-ssa-question.md)、[TC-0332](../../.ai/task-cards/TC-0332-cm07-ssa-match.md) |
| P1 | **CM-08** | P1-b：将 `ssa_regalloc`（`src/ir/ssa.c`）接入 `src/backend/x64_ir.c`（受控开关） | CM-05 | **Done**（2026-12-31，受控开关 `--ssa-regalloc-codegen`，含整数标量与 `f32`/`f64` 浮点 XMM） | [TC-0294](../../.ai/task-cards/TC-0294-cm08-ssa-regalloc-backend.md)、[TC-0295](../../.ai/task-cards/TC-0295-cm08-ssa-regalloc-float.md) |
| P1 | **CM-08b** | P1-b 补强：`x64_ssa.c` 并行拷贝（parallel copy）消除与寄存器 coalesce | CM-08 | **Done**（2026-12-31，并行拷贝调度 + 同宽浮点 `cast` 直传；`flt_neg_and_cmp` 568→169，含 Win64 混合参数 ABI 对齐修复） | [TC-0296](../../.ai/task-cards/TC-0296-cm08b-parallel-copy.md) |
| P1 | **CM-09** | P1-c：稳定并切换默认优化档位（`-O0`/`-O1`），承载常量折叠/DCE/内联/`noalias`/边界消除 | CM-07, CM-08b | **Done**（2026-12-31，C11 默认已切至 `-O1` 并保留显式 `-O0`；修复 11 条默认 `-O1` 回归并登记 `BUG-158`） | [TC-0298](../../.ai/task-cards/TC-0298-cm09-opt-level-o0-o1.md)、[TC-0299](../../.ai/task-cards/TC-0299-fix-ssa-enum-bind-and-binop-stale.md)、[TC-0300](../../.ai/task-cards/TC-0300-cm09-s3-manifest-opt-level.md)、[TC-0333](../../.ai/task-cards/TC-0333-cm09-fix-ssa-struct-copy-size-and-enum-bind.md)、[TC-0334](../../.ai/task-cards/TC-0334-cm09-default-opt-o1.md)，遵循 [ADR-0029](../adr/0029-block-argument-ssa-ir.md)、[ADR-0064](../adr/0064-ssa-noalias-and-bounds-check-elim.md) |
| P1 | **CM-09b** | P1-d：后端窥孔/强度削减与宽拷贝优化（消除小定长与 L2 `rep movsb`/`rep stosb`） | CM-09 | **Done**（2026-12-31，C11 `x64_peephole_optimize` + `x64_ssa.c` 常量移位/2 的幂乘除模强度削减/`cmp rax, 0`→`test` + `emit_struct_copy_regs`/`emit_zero_mem` 偏移寻址；L2 `asm_peephole.mtm` 与宽拷贝已在 `CM-18` 完成） | [TC-0335](../../.ai/task-cards/TC-0335-cm09b-backend-peephole-sr-wide-copy.md) |
| P2 | **CM-10** | P2-a：最小 DWARF `.debug_line` 协同 `tatum`（先起草 ADR） | ADR 批准 | In Progress（`ADR-0071` Accepted；S1 `TC-0336` + S2 `TC-0337` C11 `-O0`/`-O1 -g` 完成；待 Linux GDB 断点/栈帧实测） | [ADR-0071](../adr/0071-minimal-dwarf-debug-line.md)、[TC-0336](../../.ai/task-cards/TC-0336-cm10-s1-debug-info-line-markers.md)、[TC-0337](../../.ai/task-cards/TC-0337-cm10-s2-ssa-debug-line.md) |
| P2 | **CM-11** | P2-b：拆分 L2 `compiler/src/codegen_x64.mtm`（目标转换 / 缓冲 / 单态化 / 内建 ABI / 发射） | — | **Done**（2026-12-31，S1～S12 无环拆出 14 个子模块：`asm_buf`、`codegen_target`、`codegen_abi`、`codegen_types`、`codegen_ctx`、`codegen_mono`、`codegen_runtime`、`codegen_inline_asm`、`codegen_i128`、`codegen_data`、`codegen_sr`、`codegen_lit`、`codegen_check`、`codegen_atomic`，共 28 模块，`18,356→10,815` 行；剩余互递归发射核心留待 `CM-20` IR 决策） | [TC-0311](../../.ai/task-cards/TC-0311-cm11-extract-asm-buf-and-target.md)、[TC-0318](../../.ai/task-cards/TC-0318-cm11-extract-codegen-abi-and-types.md)～[TC-0328](../../.ai/task-cards/TC-0328-cm11-extract-codegen-atomic.md)，延续 `TC-0263` |
| P2 | **CM-12** | P2-c：消除 L2 `--target=linux-x64` 的 `convert_masm_to_linux` 垫片 & 定案 `NP-15` 边界 | ADR 批准 | In Progress（`ADR-0072` Accepted；S1 `TC-0338` + S1b `TC-0339` + S1c `TC-0340` Done；S2→S3 待 Linux 宿主验证后推进） | [ADR-0072](../adr/0072-l2-driver-boundary-and-sysv-path.md)、[TC-0338](../../.ai/task-cards/TC-0338-cm12-s1-dialect-emitter-hooks.md)、[TC-0339](../../.ai/task-cards/TC-0339-cm12-s1b-data-dialect-emitters.md)、[TC-0340](../../.ai/task-cards/TC-0340-cm12-s1c-lea-dialect-emitters.md) |
| P2 | **CM-17** | L2-opt-a：L2 接入 `-O0`/`-O1` 优化档位开关与基准护栏（`benchmarks/pi` 等） | CM-09 | **Done**（2026-12-31） | [TC-0308](../../.ai/task-cards/TC-0308-cm17-l2-opt-level-o0-o1.md) |
| P2 | **CM-18** | L2-opt-b：L2 局部窥孔与强度削减（冗余栈搬运/自拷贝、`cmp x, 0`→`test x, x`、2 的幂乘除改移位、宽拷贝） | CM-17, CM-11 | **Done**（2026-12-31，S1 + S2：`asm_peephole.mtm` 基本块窥孔 + 2 的幂乘除模强度削减 + `BUG-153` 32 位零扩展修复 + `codegen_target.mtm` `HeapReAlloc`/`FindNextFileA` 宽拷贝） | [TC-0314](../../.ai/task-cards/TC-0314-cm18-l2-asm-peephole.md)、[TC-0315](../../.ai/task-cards/TC-0315-cm18-s2-strength-reduction-wide-copy.md) |
| P2 | **CM-19** | L2-opt-c：L2 标量寄存器缓存与热循环优化（消除 `push/pop` 与冗余 `[rbp - N]` 往返） | CM-18 | **Done**（2026-12-31，S1 + S2：基本块栈暂存/嵌套 FP 栈消除 + 纯叶子函数 `r8`～`r11`/`xmm2`～`xmm13` 按需保存恢复 + `Rule 14` 冗余 `movsd` 折叠；`benchmarks/pi` 确认热循环零栈槽访问后已受串行 `divsd`→`addsd` 延迟链限制，`l2_stage3 -O1` `959.98ms` vs `-O0` `1384.42ms`，进一步追平 C/Rust 需多累加器/展开或 `CM-16` SIMD） | [TC-0316](../../.ai/task-cards/TC-0316-cm19-s1-l2-fp-stack-and-loop-opt.md)、[TC-0317](../../.ai/task-cards/TC-0317-cm19-s2-callee-saved-xmm-leaf-regs.md) |
| P2 | **CM-20** | L2-opt-d：评估 L2 是否引入独立轻量 IR / SSA 层（与 C11 `src/ir/ssa.c` 能力对齐决策） | CM-11, CM-12, ADR 批准 | **Done**（2026-12-31，`ADR-0073` Accepted：现行 Option A AST 直降 + `asm_peephole.mtm`，Option B 轻量 TAC/SSA 触发式延后；已同步 `05-high-level-design.md` §3） | [ADR-0073](../adr/0073-l2-ir-and-ssa-strategy.md) |
| P3 | **CM-13** | 受限 `comptime` 与增强 `static_assert` | ADR 批准 | In Progress（`ADR-0075` Accepted；S1 `TC-0341` Done；S2→S3 待开卡） | [ADR-0075](../adr/0075-restricted-comptime-and-static-assert.md)、[TC-0341](../../.ai/task-cards/TC-0341-cm13-s1-const-eval-and-static-assert.md) |
| P3 | **CM-14** | 硬件打包位域（`packed struct` bitfields） | ADR 批准 | Pending | 待起草 ADR |
| P3 | **CM-15** | 零堆 `dyn Trait`（`{ data_ptr, vtable_ptr }`） | ADR-0028/0034 复审 | Pending | 待起草 ADR |
| P3 | **CM-16** | CPU 特性门控（`-march` / target feature）、现代标量指令（`cmov*`/`popcnt`/`tzcnt`/`lzcnt`）与显式 SIMD/AVX2-FMA | CM-09b、ADR 批准 | Pending | 待起草 ADR（后续再评估 SSA 自动向量化） |

---

## 2. 分阶段详情与可判定验收标准

### P0：稳固基线与消除漂移

- **CM-01（已完成）**：Windows 本机 `python tools/verify.py --bootstrap` 全绿（退出码 `0`），实测数字与 L2 固定点 SHA256 已写入 [plan/status.md](./status.md)。
- **CM-02**：在 `tatum` 提交 `TC-503` 并同步至 Linux 宿主后，执行 `tcc 0.9.28rc` + `-DTATUM_STATIC_LINK=OFF` 构建 `tatum` 与 `tatum-link`。
  - **验收**：109/109 0 报错 0 告警；删除 `.ai/inbox/2026-12-31-tatum-to-matum-tinycc-s2-receipt.md`。
- **CM-03（`NP-13`）**：在 Linux 宿主跑通全量非 Windows 专属测试套件，修复暴露出的 SysV ABI 或路径差异，更新 [plan/risks.md](./risks.md) 中的 `RISK-02` 与 [plan/status.md](./status.md)。
  - **验收**：Linux 宿主 `python3 tools/verify.py --bootstrap` 退出码 `0`（Windows 专属项显式标注跳过原因）。
- **CM-04**：对齐 [01-charter.md](../01-charter.md) §3.2 与 [plan/next-phase-plan.md](./next-phase-plan.md) 中已落地的能力标注（`NP-07`、`ADR-0067`～`0070` 等）。
  - **验收**：`python tools/verify.py --gates-only` 通过；涉及宪章正文语义调整的项须先获用户批准并走 L3 ADR。

### P1：SSA 后端默认化与寄存器分配（头号技术优先级）

当前 `src/ir/irgen.c` 存在 **39 处** `cx->ssa_func->incomplete = 1` 回退标志，且 `src/backend/x64_ir.c` 对 `ssa_regalloc` / `SsaReg` 引用为 **0**（线性扫描底座已落在 `src/ir/ssa.c`，尚未驱动代码发射）。

39 处 `incomplete = 1` 分类清单（基线 `f1d0392`）：

| 批次 | 类别 | 行号（`src/ir/irgen.c`） | 数量 |
| --- | --- | --- | --- |
| **CM-05** | `ssa_emit_lea`（`IRV_FUNC`）、`IR_PTR_SUB`、`IR_PTR_DIFF` | `L2365`、`L3422`、`L3446` | 3 |
| **CM-06** | `IR_PTR_ADD`/一元取址/结构体/字段/数组访问与赋值 | `L2715`、`L2737`、`L2790`、`L3399`、`L3664`、`L3733`、`L3766`、`L4843`、`L4899`、`L4936`、`L6141`、`L6244`、`L6291`、`L6310`、`L6376`、`L6417`、`L6450` | 17 |
| **CM-07** | 枚举/`match`/`?`/方法调用/边界检查/`lower_call`/`panic`/`sret`/`return`/`asm`/参数 | `L2602`、`L2641`、`L3044`、`L4266`、`L4408`、`L4577`、`L4598`、`L4647`、`L4662`、`L4680`、`L5278`、`L5351`、`L5708`、`L5991`、`L6023`、`L6853`、`L7118`、`L9614`、`L9641` | 19 |

- **CM-05 验收**：补齐 `ssa_place_value` 对 `IRV_FUNC` 的保留、允许 `ssa_emit_lea` 发射函数符号 `IR_LEA`，补齐 `IR_PTR_SUB` / `IR_PTR_DIFF` 的 SSA 双发射；新增 `tests/ir_ssa/test_ssa_ptr_sub_diff_fnptr.mtm` 并通过 `--ssa` 与 `--ssa-codegen` 端到端校验；`python tools/verify.py` 退出码 `0`。
- **CM-06 / CM-07 验收**：逐批消除对应 `incomplete = 1` 并补充 `--ssa-codegen` 差分用例；仅允许确属不可表达的极少数边界（如原文 `asm` 块）保留回退。
- **CM-08 验收**：在 `src/backend/x64_ir.c`（或新建 `src/backend/x64_ssa.c`）中以受控开关接入 `ssa_regalloc` 物理寄存器分配与溢出槽映射；覆盖参数传递、循环、跨调用保存与浮点运算；给出栈帧大小与指令数前后实测对比。
- **CM-08b 验收**：将 `x64_ssa.c` 块参数与入口参数的多趟栈槽快照改为标准并行拷贝调度（无冲突直传物理寄存器，仅环路/自覆盖使用临时槽或 `xchg`）并做基础寄存器 coalesce；以 `SESSION-20261231-11` 的 `matum_fn_flt_neg_and_cmp`（302 → 568 instrs）为回归基线，优化后指令数不得高于旧栈槽路径；全量 `ir_ssa` 与 C11 测试 0 回归。
- **CM-09 验收**：`-O1` 稳定开启 SSA 常量折叠、DCE、叶子内联、GVN/CSE（视稳定性分批推进）、`noalias` 与保守边界检查消除，严格保留 `volatile` / `atomic` / `asm` 屏障；全量测试 0 回归且输出确定性逐字节一致。
- **CM-09b 验收**：补齐后端局部窥孔与强度削减（乘除 2 的幂改移位、冗余 `mov`/`lea` 消除、`cmp x, 0` → `test x, x`），并将小定长结构体/数组及 L2 `codegen_x64.mtm` 中的逐字节 `rep movsb`/`rep stosb` 改为展开 `mov` 或宽拷贝（按 qword 处理尾字节）；给出优化前后指令数实测对比，改动 `compiler/src/` 时 `python tools/verify.py --bootstrap` 退出码 `0`。

### P2：最小调试信息与 L2 架构瘦身

- **CM-10（P2-a）**：先起草 ADR 定案 `matum` ↔ `tatum` 的最小 DWARF `.debug_line` 契约；验收为 ELF64 程序可在 GDB 按源码行号断下并查看栈帧。
- **CM-11（P2-b）**：继 `TC-0263` 拆出 `sema_mem.mtm` 后，继续从 `compiler/src/codegen_x64.mtm` 拆出单态化 pass、内建/ABI 辅助、汇编发射三个子模块；验收为 L2 固定点一致且 `python tools/verify.py --bootstrap` 退出码 `0`。
- **CM-12（P2-c）**：先起草 ADR 定案 `NP-15`（L2 专注编译器核心 vs 全功能包管理驱动）及 L2 原生 SysV ABI 路径，逐步移除 `convert_masm_to_linux` 垫片。

### P2-L2：L2 自举编译器自身的代码生成优化（独立于 C11 `src/ir/`）

> **背景**：`CM-05`～`CM-09` 的 SSA 降级、寄存器分配与 `-O1` 优化均落在 **C11 宿主前端（`src/ir/`、`src/backend/`）**；`compiler/`（12 模块 L2 自举编译器）目前仍采用 AST 直接降级到 x64 汇编，**不共享** C11 的 SSA IR 与 `-O1` 管线。经 `benchmarks/pi`（FP64 中点黎曼和）实测：C11 `-O1` 已快于当前 `bootstrap/l2_stage3.exe`（且优于 C11 默认/`-O0` 路径），而 `l2_stage3` 的热循环仍大量使用 `[rbp - offset]` 栈槽与 `sub rsp, 16` / `push/pop` 临时中转。为避免自举完成后出现「用 L2 编译的程序反而慢于 C11 `-O1`」，将 L2 自身优化单列为以下切片：

- **CM-17（L2-opt-a：优化档位开关与基准护栏）**：在 `compiler/src/driver.mtm` 接入 `-O0` / `-O1` CLI 开关（默认保持 `-O0` 以维持现有固定点基线与向后兼容），非法 `-O*` 报错语义与 C11 `TC-0298` 对齐；在 `benchmarks/pi/run.py` 中纳入 `l2_stage3 -O1` 对比行。
  - **验收**：`l2_stage3 -O0` / `-O1` 开关解析与报错单测通过；`python benchmarks/pi/run.py` 可正常采集 `l2_stage3` 基线；改动 `compiler/src/` 时 `python tools/verify.py --bootstrap` 退出码 `0`。
- **CM-18（L2-opt-b：局部窥孔、强度削减与宽拷贝）**：在 L2 `-O1` 下（建议在 `CM-11` 拆出独立发射模块后推进，降低 `codegen_x64.mtm` 冲突面）实施低风险局部优化：
  1. 消除相邻冗余 `mov [rbp-x], rax; mov rax, [rbp-x]` 与自拷贝；
  2. `cmp reg, 0` → `test reg, reg`、常量 `0` 赋值改 `xor`、2 的幂整数乘除改移位；
  3. 逐字节 `rep movsb` / `rep stosb` 改为小定长展开 `mov` 或 qword 宽拷贝（与 `CM-09b` 对齐）。
  - **验收**：输出汇编指令数与 `benchmarks/pi` / 整数基准耗时较 `l2_stage3 -O0` 实测下降；确定性逐字节一致；`python tools/verify.py --bootstrap` 退出码 `0`。
- **CM-19（L2-opt-c：标量寄存器缓存与热循环优化）**：在 L2 `-O1` 下针对热循环与叶子函数消除 `sub rsp, 16` / `push` / `pop` 临时操作数传递，将高频整数/FP64 局部变量与循环计数缓存在非易失/临时寄存器（严格遵守 Win64/SysV ABI 与 `volatile`/`atomic`/`asm` 屏障）。
  - **验收**：`benchmarks/pi` 下 `l2_stage3 -O1` 相对 `l2_stage3 -O0` 明显提速（目标逼近或追平 C11 `-O1`），全部数值与 ABI 套件 0 回归；`python tools/verify.py --bootstrap` 退出码 `0`。
- **CM-20（L2-opt-d：L2 轻量 IR / SSA 架构决策）**：完成 `CM-11` 拆分与 `CM-12` 边界定案后，先起草 ADR 评估两条路线：
  - 路线 A：保持 AST 直降 + 增强窥孔/寄存器缓存（低成本、低固定点风险）；
  - 路线 B：在 `compiler/src/` 引入轻量三地址码/SSA 层（移植 C11 `TC-0290`～`TC-0306` 已验证的设计，支撑常量折叠、DCE、内联、边界消除与 `noalias`）。
  - **验收**：产出 `Accepted` ADR 并在 `docs/05-high-level-design.md` §3 同步双前端能力矩阵。

### P3：底层表达原语（按实战需求逐项立项）

- **CM-13**：受限 `comptime` 与增强 `static_assert`（硬件布局断言与编译期常量表）。
- **CM-14**：硬件打包位域（`packed struct` bitfields，服务页表/GDT/PCIe 寄存器）。
- **CM-15**：零堆 `dyn Trait`（`{ data_ptr, vtable_ptr }`，服务内核驱动抽象）。
- **CM-16**：CPU 特性门控与现代 x86-64 指令集利用（默认保持通用 x86-64/SSE2 兼容基线；新增 `-march` / target feature 开关后分步接入 `cmov*`、`popcnt`/`tzcnt`/`lzcnt`、显式 SIMD/AVX2-FMA intrinsics；SSA 循环自动向量化列为后续独立阶段）。

---

## 3. 跨会话接手 SOP

1. 每次新开对话先读本文件 §1 看板，找到第一个 `Next` 或 `Pending` 且前置已满足的切片。
2. 开工前按 [AGENTS.md](../../AGENTS.md) §2 与 [process/task-card.md](../process/task-card.md) 建对应 `.ai/task-cards/TC-XXXX-*.md` 任务卡（写明五要素设计方案与白名单文件）。
3. 改完代码严格执行收口验证（只改 C11 跑 `python tools/verify.py`；改 `compiler/src/` 或双前端跑 `python tools/verify.py --bootstrap`）。
4. 收口时同步更新本文件 §1 状态列、`docs/plan/status.md`（若产生新的全量基线数字）与 `.ai/sessions/SESSION-*.md`，并升版本文件（`python tools/doc_version.py --bump docs/plan/compiler-maturity-plan.md`）。
