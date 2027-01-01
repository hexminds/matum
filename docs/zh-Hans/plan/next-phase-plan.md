---
title: Matum 下一阶段开发计划（AI 接手执行手册）
doc_id: NEXT_PHASE_PLAN
version: 0.22
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum 下一阶段开发计划（AI 接手执行手册）

本文件面向后续接手开发的 AI 与人类协作者，按实际代码基线（截至 **2026-12-30，`master` @ `8f6ba6e` / `TC-0240`**）梳理已完成项、当前在途与下一阶段可执行切片（`NP-01`～`NP-15` + 新增主线 `T-25` 内存模型 `M1`～`M4`），并给出前置条件、可判定验收标准与交接 SOP。

> **归档说明（2026-12-31，`CM-04` / `ADR-0074`）**：本文件记录 `2026-12-30`（`8f6ba6e` / `TC-0240`）阶段的切片规划（其中 `T-25` M1～M4、`NP-07`、`NP-10`、`NP-11`、`NP-14`、`NP-15` 等主体已落地）。**当前跨会话续接看板与最新状态请以 [compiler-maturity-plan.md](./compiler-maturity-plan.md) 为准。**

> 定位：`source_of_truth: false`（派生执行计划）。阶段与门禁唯一权威出处为 [plan/roadmap.md](./roadmap.md)，实测运行数字以 [development-status.md](../../development-status.md) 为准，缺陷以 [tracking/bug-log.md](../../../tracking/bug-log.md) 为准。本文**不写**会过期的用例数快照。

---

## 1. 接手必读红线（违反即任务失败）

开工前必须先读 [AGENTS.md](../../../AGENTS.md) 与 [charter.md](../../charter.md)，严格遵守以下约束：

1. **红线与不变量（`I-01`～`I-12`）**：
   - `src/ir/` 严禁出现任何平台寄存器名、汇编助记符或目标文件格式（`I-02`）；
   - 语义解析与类型检查只在前端/IR 生成阶段完成一次（`I-03`）；
   - **双前端一致（`I-05`）**：凡涉及语言语法、语义、类型布局、内建原语或 `--target=x64-freestanding` 行为的切片，C11 前端（`src/`）与 L2 自举前端（`compiler/src/`）必须同步实现，且 `python tools/bootstrap.py --mode l2` 12 模块固定点一致；
   - **L2 自举护栏**（[low-level-design.md](../../low-level-design.md) §12）：写入全局状态（如 `diag`）的字节切片必须值拷贝；共享表新增枚举值/标志位必须全仓 `grep` 全部读取点并显式过滤；跨模块模板查找必须带可见性谓词；改 `compiler/src/*.mtm` 后必跑 L2 自举与全量 L2 测试。
2. **ADR 先行（`I-10`）**：凡标注「需先开 ADR」或属 L2/L3 契约变更的切片，必须先写 ADR 并获用户批准（`Accepted`）后再改源码；已 `Accepted` 的 ADR 可直接按切片开卡实施。
3. **不扩大范围**：每次只做一个切片，开独立任务卡 `tracking/task-cards/TC-XXXX-*.md` 并严格遵守卡内白名单；顺手发现的旧问题只登记到 `tracking/bug-log.md`，不当场顺手改。
4. **TDD 与真实取证**：先写会红的用例，再实现转绿；禁止删用例、弱化断言、伪造数字；未运行的平台或用例必须显式声明为未验证面。
5. **版本控制与跨仓边界**：未经用户明确许可不得执行 `git commit` / `git push` / 建分支；外部仓库（`tatum`、`atalanta` 等）只读，跨仓需求只在对方 `.ai/inbox/` 新建交接单。

---

## 2. 接手起点状态（截至 2026-12-30，`master` @ `8f6ba6e` / `TC-0240`）

### 2.1 已完成基线（Wave 1 清零，Wave 2/3 主体落地）
- **Wave 1 全部清零**：`NP-01`（`BUG-064` 回执已消费清理）、`NP-02`（`i128`/`u128`，`ADR-0050` / `TC-0164`）、`NP-03`（L2 `allocator/test_alloc_layer_vec` 已清零，L2 全量复验 0 Failed）。
- **Wave 2 已完成 4/5**：`NP-04`（`extern let immut` + `#[linker_symbol]`，`TC-0168`）、`NP-05`（`panic` + `#[panic_handler]`，`ADR-0051` / `TC-0172`/`0173`）、`NP-06`（`#[section]`/`#[export_name]`/`extern "<abi>"`，`ADR-0053` / `TC-0177`～`0179`）、`NP-08`（`SL-08` SemVer 预发布作用域，`ADR-0042` 0.4 / `TC-0235`）。**Wave 2 仅剩 `NP-07`（`--target=uefi`）待落地**。
- **跨平台宿主与系统原语已落地**：macOS x86_64 一等 hosted 目标（`ADR-0054` / `MAC-01`～`14`、`TC-0231`/`0237`/`0238`）、`std.sys` OS 原语抽象与子进程超时（`ADR-0055` / `TC-0211`～`0227`、`TC-0239` / `T-24`）、条件编译 `#[cfg]`（`ADR-0056` / `TC-0214` / `T-23`）、`T-16` 四层代码组织模型全面闭环（`8f6ba6e`）。
- **Wave 3 已完成 2/4**：`NP-09`（`TypeId`/`TypeTable` 类型池重构，`ADR-0057` S1–S3 已由 `TC-0236`/`TC-0240` 在 C11 全面落地，消除了 32 位位掩码与旁路 `struct_name`）、`NP-12`（`C4` 局部逃逸分析，`TC-0181` 双前端落地）。
- **缺陷台账**：`tracking/bug-log.md` 当前 `Open` 为 **0**（`TC-0232`/`0233`/`0234` 已清零全部历史 Open 缺陷）。

### 2.2 当前待办与新确立主线
1. **新主线 `T-25`（内存管理、访问与分配模型演进，[memory-model-plan.md](./memory-model-plan.md)）**：选型已定案（[technology-selection.md](../../technology-selection.md) §7），前置切片 **M1（确定性初始化 + `errdefer`）** 已起草 [ADR-0058](../../adr/0058-definite-init-and-errdefer.md)（`Proposed`，待批准后开卡实施），随后按 `M2`（`linear`）→ `M3`（XOR/B1/V1/R1/G1～G3）→ `M4`（分配与硬件/SSA）递进。
2. **Wave 2/3/4 剩余切片**：`NP-07`（`--target=uefi`）、`NP-10`（零堆 `str` 与 `rune`）、`NP-11`（Block-Argument SSA IR + 优化遍 + 寄存器分配，ADR-0029）、`NP-13`（Linux 全量语言测试套件）、`NP-14`（`T4` 剩余类型：`()`/元组/`!`/`union`/`Range`）、`NP-15`（L2 驱动层边界定案）。
3. **Windows 宿主 2 条待查回归**：`TC-0240` 在 macOS 全量全绿（C11 873/873、L2 689/689），Windows 本地实跑存在 2 条待单开卡排查失败（`sys_exec/exec_and_io`、`compiler_pkg/self_compile_fixed_point`），见 [development-status.md](../../development-status.md)。

---

## 3. 新优先级波次总览与依赖关系（按「性能 > 安全性 > 掌控力 > 简洁」重排）

> 已完成波次（Wave 1 `NP-01`～`NP-03`、Wave 2 `NP-04`/`05`/`06`/`08`、Wave 3 `NP-09`/`12`、Wave 4 `NP-14(cfg)`）不再占用现行主线；现行未完成切片按 [design/philosophy-and-evolution.md](../../design/philosophy-and-evolution.md) §2.3 裁决排序重排为 **P1（性能）→ P2（安全性）→ P3（掌控力）→ P4（工程稳固与远期协同）**。

```mermaid
flowchart TD
    subgraph P1["P1 性能第一：SSA 优化与寄存器分配"]
        NP11["NP-11: Block-Argument SSA (ADR-0029)<br/>S1 Lowering → S2 常量折叠/DCE/内联 → S3 寄存器分配"]
    end

    subgraph P2["P2 安全性：T-25 内存模型 (memory-model-plan.md)"]
        M1["T-25 M1: Definite Init + errdefer (ADR-0058)"]
        M2["T-25 M2: C1 linear 线性资源与 defer/errdefer 联动"]
        L2SPLIT["前置拆模: L2 compiler/src/sema_mem.mtm"]
        M3["T-25 M3: XOR 独占 + B1 非逃逸 + V1 视图 + R1 + G1-G3"]
        M4["T-25 M4: A1/Arena/N1 + MaybeUninit + 5档原子 + SSA noalias"]
    end

    subgraph P3["P3 掌控力：OS/UEFI 目标与底层原语"]
        NP07["NP-07: --target=uefi (ADR-0031)"]
        NP10["NP-10: 零堆 str 与独立 rune (T3b)"]
        NP14["NP-14: T4 剩余类型 () / 元组 / ! / union / Range"]
        BLIND["中远期按需立项: static_assert / 硬件位域 / dyn Trait / 最小 DWARF"]
    end

    subgraph P4["P4 工程稳固与远期高低级协同"]
        WINFIX["Windows 2 条待查回归清零"]
        NP13["NP-13: Linux 全量语言套件 (关闭 RISK-02)"]
        NP15["NP-15: L2 驱动层长期架构边界"]
        M5["远期 M5+: tatum+matum 结构化内联汇编 / 轻量契约 / 机器级自检"]
    end

    NP11 --> M4
    M1 --> M2 --> L2SPLIT --> M3 --> M4
    M4 --> M5
    NP11 --> NP13
```

---

## 4. 详细可执行切片清单（按新优先级 P1 → P4）

### 已完成历史切片归档（保留编号追溯）

| 切片 | 主题 | 状态 | 备注 |
| --- | --- | --- | --- |
| **NP-01** | 消费 `BUG-064` 回执 + 修正文档状态漂移 | **已完成** | `.ai/inbox/` 回执已清理，`ADR-0050` 索引已同步 |
| **NP-02** | `i128` / `u128`（`ADR-0050` / `TC-0164`） | **已完成**（2026-12-26） | C11 + L2 双前端 S1～S3 锁步落地，8086-rom 显式拒绝；SysV 路径待 Linux 宿主复验 |
| **NP-03** | 清零 L2 `allocator/test_alloc_layer_vec` | **已完成** | L2 全量复验已达 0 Failed |
| **NP-04** | `extern let` S2：`immut` 与 `#[linker_symbol]`（`ADR-0047` / `TC-0168`） | **已完成**（2026-12-26） | 双前端 `extern_let` 23/23；真实 ELF 链接脚本待 Linux 复验 |
| **NP-05** | `panic` 与 `#[panic_handler]`（`ADR-0051` / `TC-0172`/`0173`） | **已完成**（2026-12-27） | 双前端全绿，`BUG-070` 已修复 |
| **NP-06** | `#[section]`、`#[export_name]`、`extern "<abi>"`（`ADR-0053` / `TC-0177`～`0179`） | **已完成**（2026-12-27） | S1～S3 双前端落地（`tests/abi/` 43/43）；L2 默认 ABI=Win64 偏差记于决策 11 |
| **NP-08** | `SL-08` SemVer 预发布匹配作用域对齐（`ADR-0042` 0.4 / `TC-0235`） | **已完成**（2026-12-29） | `resolve`/`depspec`/`depverify` 107/107 PASS |
| **NP-09** | interned `TypeId` + `TypeTable` 重构（`ADR-0057` / `TC-0236` + `TC-0240`） | **已完成（C11 S1～S3）**（2026-12-29） | 替换 32 位位掩码并收敛旁路 `struct_name`；可选后续：补 >256 签名压力用例与 L2 `TY_*` 对齐 |
| **NP-12** | `C4` 局部逃逸分析（`ADR-0032`/`0033` / `TC-0181`） | **已完成**（2026-12-27） | 双前端拒绝返回局部栈变量引用 |
| **NP-14(cfg)** | 条件编译 `#[cfg]`（`ADR-0056` / `T-23` / `TC-0214`） | **已完成**（2026-12-29） | 双前端 45/45，顶层声明与导入静态剔除 |

---

### P1：性能第一（最高优先级）

> 目标：突破当前“无优化栈槽式 TAC 降级”的头号性能瓶颈，为后续内存模型 `noalias` 与切片边界检查消除铺好 SSA 底座。

| 切片 | 主题 | 级别与 ADR 前置 | 范围与核心实现要点 | 可判定验收标准 |
| --- | --- | --- | --- | --- |
| **NP-11** | Block-Argument SSA IR 实用化、优化遍与寄存器分配（C1） | **L3**（[ADR-0029](../../adr/0029-block-argument-ssa-ir.md) 已 `Accepted`，按 3 个子卡推进） | • **S1（SSA 校验器 + Lowering）**：补齐剩余语句 SSA 发射、结构合法性校验器、SSA → 线性 IR/后端 lowering，双轨对比全量用例等价；<br>• **S2（基础优化遍）**：常量折叠、死代码消除（DCE）、轻量函数内联（受控开关 `-O0`/`-O1`），严格遵守 `volatile`/`atomic`/`asm` 副作用屏障；<br>• **S3（寄存器分配）**：基于活跃区间的线性扫描寄存器分配，替代纯栈槽落位。 | ① 每个子切片下全量测试 0 回归、确定性逐字节一致；② 新增优化正确性与 `volatile`/`atomic` 不被误删守卫用例；③ 将优化前后栈帧大小/指令数实测对比写入 `status.md`。 |

---

### P2：安全性（`T-25` 内存管理、访问与分配模型演进）

> 目标：落实「带着镣铐跳舞」完整内存模型（详见 [plan/memory-model-plan.md](./memory-model-plan.md)），从编译期消灭未初始化读、Double-Free、资源泄漏、扩容 UAF、切片悬空与并发竞争。

| 切片 | 主题 | 级别与 ADR 前置 | 范围与核心实现要点 | 可判定验收标准 |
| --- | --- | --- | --- | --- |
| **T-25 / M1** | 局部变量确定性初始化 + `errdefer` | **L3**（[ADR-0058](../../adr/0058-definite-init-and-errdefer.md) 已起草 `Proposed`，待批准） | 双前端 `check_definite_init`（标量严格 + 聚合过渡边界）与共享 `defer` LIFO 栈的 `errdefer`（`Ok` 路径 0 指令、零 Drop Flag）。 | 双前端诊断文案逐字一致，`python tools/verify.py --bootstrap` 全绿，12 模块固定点一致。 |
| **T-25 / M2** | C1 `linear` 线性资源销毁模型 | **L3**（待开独立 ADR，依赖 M1） | `linear` 类型标记（挂 `TypeTable`）、结构体传染性、use-after-move、分支汇合消费一致性、`defer`/`errdefer` 线性消费联动、`linear_into_raw`/`linear_from_raw`。 | 零 Drop Flag；漏消费/重复消费/条件单分支消费编译报错；双前端全绿。 |
| **T-25 / M3** | XOR 独占 + B1 非逃逸 + V1 视图 + R1 返回借用 + G1～G3 全局隔离 | **L3**（待开独立 ADR；前置拆分 L2 `compiler/src/sema_mem.mtm`） | 局部可变独占检查（含结构体非重叠字段拆分）、禁止自定义结构体/全局存 `ref`、内置非逃逸 `Slice`/`Str` 视图（含 `RawSlice`/`RawStr` 过渡）、返回借用隐式绑定、裸可变全局 `unsafe` 隔离。 | 扩容悬空与切片悬空均编译报错；合法拆分借用与返回借用全绿；12 模块固定点一致。 |
| **T-25 / M4** | 分配体系、硬件契约与 SSA `noalias` 衔接 | **L2/L3**（按子切片开 ADR，依赖 M3 与 `NP-11`） | `NonBlockingAllocator`（N1）、Arena-1/2 标准库参考实现、淘汰/降级 `new`/`delete`、`MaybeUninit(T)`（收紧 M1 过渡规则）、五档原子序、切片边界检查 + `get_unchecked`、向 SSA 传递 `noalias` 与边界消除。 | 中断误传阻塞分配器编译报错；Arena-1 连续分配与防 reset UAF 全绿；`noalias` 优化生效可观测。 |

---

### P3：掌控力（OS / UEFI 目标与底层原语补齐）

> 目标：补齐现代固件目标、零堆文本模型与底层硬件表达能力（可与 P1/P2 错峰推进）。

| 切片 | 主题 | 级别与 ADR 前置 | 范围与核心实现要点 | 可判定验收标准 |
| --- | --- | --- | --- | --- |
| **NP-07** | `--target=uefi` 目标落地（C3） | **L2/L3**（[ADR-0031](../../adr/0031-uefi-target.md) 已 `Accepted`） | 实现 `--target=uefi` 编译与链接流水线：Microsoft x64 ABI、无宿主 CRT/kernel32、入口 `EfiMain(handle, system_table)`、经 `tatum` + 链接器产出 PE32+ `.efi`（Subsystem = EFI_APPLICATION）；若 `tatum-link` 缺 UEFI 子系统标志先发跨仓交接单到 `tatum/.ai/inbox/`。 | 新增 `tests/uefi/`：校验产出 `.efi` 的 PE32+ 头（Machine=AMD64、Subsystem=10、入口符号、无 kernel32 导入）与非法宿主库导入拒绝；`python tools/verify.py` 全绿。 |
| **NP-10** | 零堆不可变 `str` 与独立 Unicode 标量 `rune`（T3b） | **L3**（依赖已完成之 `NP-09`，需先开 ADR 获批） | 在 `TypeId` 基础上拆分零堆不可变 UTF-8 切片 `str` 与拥有型 `String`（保留 ADR-0008 过渡兼容），引入 4 字节 Unicode 标量 `rune`，允许字符串字面量在 `--target=x64-freestanding` 中零堆作为 `str` 使用；双前端同步。 | 新增 `str`/`rune` 类型、字面量、与 `core.memory` 互操作、非法隐式转换负例与 freestanding 零堆守卫；L2 固定点一致，`python tools/verify.py --bootstrap` 全绿。 |
| **NP-14** | `T4` 剩余语言完整度收尾 | **L2/L3**（每项独立开 ADR 获批） | 落地 `T4` 剩余项（`#[cfg]` 已完成）：单元 `()`、元组 `(A, B)`、`never` `!`、原生非标签 `union`、`Range(T)`。 | 每项独立 ADR + 任务卡 + 正/边/负用例 + 双前端一致 + 固定点不变。 |
| **中远期候选（§7.2）** | 受限 `comptime`/`static_assert`、硬件打包位域、零堆 `dyn Trait`、最小 DWARF 行号调试 | **L2/L3**（按需独立立项 ADR） | 补齐对比 C/Rust/Zig 识别的 4 项 OS/UEFI 实战盲区，详见 §7.2。 | 按各自 ADR 独立验收。 |

---

### P4：工程稳固、跨平台闭环与远期协同

> 目标：稳固三平台全量回归基线，确立 L2 长期架构分界，并承接 `tatum + matum` 远期高低级协同。

| 切片 | 主题 | 级别与 ADR 前置 | 范围与核心实现要点 | 可判定验收标准 |
| --- | --- | --- | --- | --- |
| **Windows 回归收口** | 排查并清零 Windows 本机 2 条待查失败 | **L1/L2**（无新 ADR，直接开卡） | 排查 `TC-0240` 在 Windows 本地实测暴露的 `sys_exec/exec_and_io` 与 `compiler_pkg/self_compile_fixed_point`，以及复核 `TC-0239`（`T-24`）Windows 侧超时行为。 | Windows 本机 `python tools/verify.py --bootstrap` 退出码 0（0 Failed）。 |
| **NP-13** | Linux 全量语言测试套件打通（关闭 `RISK-02`） | **L2**（无新 ADR，直接开工） | 在 Linux 宿主/CI 跑通全部非 Windows 专属语言/模块/泛型/freestanding/`std.sys` 套件，修复暴露出的 SysV ABI 或路径差异，并把实测基线写入 `docs/development-status.md`。 | Linux 上全量可运行套件退出码 0，Windows 专属用例显式标记跳过理由；更新 `docs/plan/risks.md` 中 `RISK-02` 状态。 |
| **NP-15** | L2 驱动层长期架构边界定案 | **L2**（需架构决策 ADR 获批） | L2 全量复验已在 macOS 达成 0 Failed（`python tools/verify.py --bootstrap` 通过）；剩余为长期架构选型：① L2 补齐全部包管理驱动层选项；或 ② 将包管理拆分为独立 CLI 工具、L2 专注编译器核心。 | Windows 与 macOS 上 `python tools/verify.py --bootstrap` 均退出码 0，确立独立演进 L2 的长期分界。 |
| **远期 M5+** | `tatum + matum` 高低级协同 | **L3**（待 M4 与 ADR-0029 成熟后立项） | ① `matum↔tatum` 结构化内联汇编协同（ADR-0013 延伸）；② 轻量级 `requires`/`ensures` 契约 + SSA 边界消除；③ 基于 `tatum` 的轻量机器级 ABI/中断帧对称自检（明确不引入重型定理证明器）。 | 见 `memory-model-plan.md` §4 M5+。 |

---

## 5. AI 协作者标准执行 SOP

接手任一切片时，必须按以下 8 步闭环执行：

1. **选片与读上下文**：从 Wave 1 起按依赖顺序选取一个未完成切片；阅读对应 ADR、[low-level-design.md](../../low-level-design.md) 与目标模块源码。
2. **核查 ADR 状态**：若切片标注「需先开 ADR」或属 L2/L3 未批契约，**先写 ADR 并停下来请用户批准**，禁止跳过审批直接改代码。
3. **建任务卡（L2/L3 必需）**：按 [process/task-card.md](../../process/task-card.md) 新建 `tracking/task-cards/TC-XXXX-<slug>.md`，明确白名单文件与可判定验收标准。
4. **确认改前基线**：先跑目标套件，记录改前通过/失败基线。
5. **TDD 红 → 绿实现**：先写会失败的测试用例（覆盖正常、边界、错误三路径），确认红阶段失败原因符合预期，再实现代码转绿；双前端切片须同步改 `src/` 与 `compiler/src/`。
6. **分层验证与一键收口**（详见 [process/dev-test-playbook.md](../../process/dev-test-playbook.md)）：
   ```sh
   # 迭代中快速反馈（二选一）：
   python tools/test.py -c <suite>
   python tools/verify.py --fast

   # 任务收口（单卡只需跑一次，冷环境自动探测 MSVC/tatum/matumc，勿重复全量跑）：
   python tools/verify.py              # 仅改 C11 / 工具链 / 测试脚本
   python tools/verify.py --bootstrap  # 改动 compiler/src/ 或双前端语言特性（含 L2 固定点 + L2 全量 0 Failed）
   python tools/verify.py --docs-only  # 仅改文档
   ```
   - 必须以退出码 `0`（0 Failed）为准，不以「看到 PASS」替代判定。
7. **文档与台账同步**：
   - 更新受控文档正文时同步 `version` +0.1（`python tools/doc_version.py --bump <files>`）；
   - 将本次实测数字与时间记入 [development-status.md](../../development-status.md)；
   - 顺手发现但未修的旧问题记入 `tracking/bug-log.md`；
   - 在 `.ai/sessions/SESSION-YYYYMMDD-XX.md` 写明本次改动、实测证据与下一步接手点。
8. **汇报并等待提交授权**：发提示音（`python tools/notify.py --type done`），向用户提供改动清单、实测命令输出、剩余风险与未验证面，**获用户明确许可后再执行 `git commit`**。

---

## 6. 关联文档

- 上位路线图与状态：[plan/roadmap.md](./roadmap.md)、[development-status.md](../../development-status.md)、[plan/risks.md](./risks.md)
- 专项计划：[plan/memory-model-plan.md](./memory-model-plan.md)、[plan/type-system-and-utf8-plan.md](./type-system-and-utf8-plan.md)、[plan/semver-lock-improvement-plan.md](./semver-lock-improvement-plan.md)、[plan/os-language-plan.md](./os-language-plan.md)、[plan/os-kernel-plan.md](./os-kernel-plan.md)
- 关键 ADR：[ADR-0029](../../adr/0029-block-argument-ssa-ir.md)、[ADR-0031](../../adr/0031-uefi-target.md)、[ADR-0032](../../adr/0032-unsafe-boundary.md)、[ADR-0042](../../adr/0042-version-solving-semver-range.md)、[ADR-0047](../../adr/0047-extern-data-and-linker-symbols.md)、[ADR-0049](../../adr/0049-packed-align-and-default-layout.md)、[ADR-0050](../../adr/0050-i128-u128.md)、[ADR-0057](../../adr/0057-typeid-type-table.md)、[ADR-0058](../../adr/0058-definite-init-and-errdefer.md)

---

## 7. 现状短板与中远期盲区盘点（对比 C / C++ / Rust / Zig，2026-12-30）

对照「**性能 > 安全性 > 掌控力 > 简洁 > 人体工程学**」及 OS / BIOS / UEFI 实战目标，梳理代码现状（`8f6ba6e` / `TC-0240`）与预期蓝图（M1～M5+）仍存在的不足，作为后续排期依据。

### 7.1 当前代码现状的 6 大不足

| 维度 | 对比 C / Rust / Zig 的差距 | 承接状态 |
| --- | --- | --- |
| **1. 运行时性能（头号短板）** | 仍为无优化栈槽式 TAC 降级：无寄存器分配、无常量折叠/DCE、无函数内联、无循环优化，代码体积与速度明显落后于 LLVM/GCC `-O2` | 已有规划（`NP-11` / ADR-0029 Block-Argument SSA + 线性扫描寄存器分配），尚未开工 |
| **2. 编译期内存与并发安全** | 仅有 `unsafe`、`ref` 禁写透与局部栈逃逸；尚未拦截未初始化读取、容器按值拷贝 Double-Free、扩容悬空 UAF、切片越界、裸可变全局竞争 | 已有规划（`T-25` M1～M4，`plan/memory-model-plan.md`；M1 `ADR-0058` Proposed） |
| **3. 底层硬件表达原语缺口** | 缺少原生零堆 `str`/`rune`、非标签 `union`、打包位域（bitfield）、编译期常量求值与 `static_assert` | `NP-10` 承接 `str`/`rune`，`NP-14` 承接 `union`；`comptime`/`static_assert` 与位域待立项（见 §7.2） |
| **4. 调试信息缺失** | 尚不生成 DWARF / PDB 调试信息（含 `.debug_line` 行号映射），QEMU/Bochs + GDB 调试内核无法源码级单步与符号化栈回溯 | 中远期候选（见 §7.2） |
| **5. 双前端架构债** | L2 `compiler/src/codegen_x64.mtm` 达 1.6 万行单文件且语义与发射耦合；L2 尚未跟进 C11 `TypeTable`（ADR-0057）；L2 Linux 默认 ABI 仍为 Win64 垫片 | M3 前置拆分 `sema_mem.mtm`（已记入 `memory-model-plan.md` §3.2） |
| **6. 目标架构与跨平台验证面** | `--target=uefi` 未落地；Linux 全量 49 套件未打通；尚无 ARM64 / RISC-V 第二 64 位架构后端 | UEFI（`NP-07`）与 Linux（`NP-13`）已有切片；ARM64/RISC-V 属远期 |

### 7.2 预期实现（M1～M5+）落地后仍存在的 4 个真实盲区（中远期候选）

> 区分刻意取舍（无 GC、无隐式 Drop、无 `'a`、无 `async` 协程、无异常展开——均属主动“镣铐”，不列为缺陷）。以下 4 项为 OS / BIOS / UEFI 实战刚需，后续按需独立开 ADR 立项：

1. **受限 `comptime` 编译期求值与 `static_assert`**：编译期锁死硬件布局契约（如 `static_assert(sizeof(PageTable) == 4096)`、`offsetof`）与静态查找表生成，复杂度低、性价比极高。
2. **面向硬件寄存器的打包位域（`packed struct` bitfields）**：确定位序的类型安全位字段读写（如 x86-64 页表项 PTE、GDT、PCIe 寄存器），编译后与手写位掩码 1:1 等价，消除位运算手误。
3. **零堆动态分发（`dyn Trait` 胖指针 `{ data_ptr, vtable_ptr }`）**：服务 Atalanta 内核 VFS / 块设备 / 网卡等异构驱动表，零堆、无 RTTI、无继承（触发 ADR-0028 / ADR-0034 既有复审条件）。
4. **最小可用调试信息（DWARF `.debug_line` 协同 `tatum`）**：由 `matum` 发射 `.loc` 行号、`tatum` 生成最小 DWARF 行号段，打通 QEMU + GDB 源码级内核调试。

### 7.3 综合优先级建议

1. **第一紧迫（兑现“性能第一”）**：推进 `NP-11`（ADR-0029 Block-Argument SSA + 寄存器分配 + 基础优化）；
2. **第二紧迫（兑现“安全性”）**：按序推进 `T-25`（M1 `ADR-0058` → M2 `linear` → M3 XOR/B1/V1/R1，M3 前拆分 L2 静态分析模块）；
3. **第三紧迫（兑现“OS/UEFI 掌控力”）**：推进 `NP-07`（UEFI）、`NP-10`（`str`/`rune`），并按需立项 §7.2 四项盲区能力；
4. **工程稳固**：打通 `NP-13`（Linux 全量套件）并清零 Windows 本机 2 条待查回归。
