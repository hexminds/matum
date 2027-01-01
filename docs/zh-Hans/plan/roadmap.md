---
title: Matum 路线图
doc_id: ROADMAP
version: 0.76
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# 路线图

本文件是**阶段、任务组与门禁**的唯一出处。运行数字（用例数、通过率）在 `development-status.md`，不在此重复。

## 1. 阶段划分

| 阶段 | 主题 | 目标 | 状态 |
| --- | --- | --- | --- |
| M0 | 语言内核与自举 | 宿主前端可编译完整语言子集；自举前端可用；固定点一致 | 完成（截至 `b156b2a`） |
| M1 | 代码生成提纯 | AST → TAC → 汇编三层；后端 vtable；IR 可 dump | 基本完成，收口项见 T-05 |
| M2 | 治理与文档框架 | 受控文档、ADR、流程、运行时记录、门禁全链路可用 | 完成（T-01～T-04，门禁 G1 通过） |
| M3 | 可移植性与健壮性 | Linux C11/Tatum 目标验证；诊断质量；规模上限；环境自检 | 完成：TC-0129 验证 Linux C11/Tatum 与 SysV ABI 互操作；诊断、limits 与自举前端上限见 TC-0013/0014/0017/0011/0016；macOS x86_64 hosted 已在 M7（ADR-0054）实测落地，仅 Linux 全量语言套件待 CI/宿主补齐 |
| M4 | 语言扩展与四层组织模型 | T-16 四层模型（Package/Module/Namespace/Symbol，ADR-0016）+ `i128/u128`（ADR-0050）+ `#[cfg]`（ADR-0056）+ IR 优化遍（ADR-0029） | 主体完成（T-16 ①–⑤、`i128/u128` TC-0164、`#[cfg]` TC-0214 已闭环；Block-Argument SSA 优化遍转入 M7 协同推进） |
| M5 | 完整自举（L2 多文件 Matum 编译器） | T-17：用现代 Matum（`[[module]]` + `tatum`/`tatum-link` + 无 CRT）重写并自举取代 C 版 `matumc` | 全面自举达成（`python tools/bootstrap.py --mode l2` 12 模块固定点一致，全量套件 0 Failed 复验已纳入 `verify.py --bootstrap`） |
| M6 | 裸机与 OS 开发支持 | T-18～T-22：支持 `--target=x64-freestanding`，联合 `tatum` 引导器运行 x64 内核与 Shell；内核演进转独立仓 `atalanta`（三仓协同 `tatum → matum → atalanta`） | 语言与原型闭环达成（T-18/T-19 达成；T-20 ①②③ VMM 达成，高半核/调度/用户态/FS 转 `atalanta` 仓持续推进；UEFI 目标 `--target=uefi` 待 `NP-07`） |
| M7 | 跨平台宿主、类型池、内存安全模型与下一代 SSA | 一等 macOS hosted（ADR-0054）+ `std.sys` OS 原语抽象（ADR-0055）+ `TypeId`/`TypeTable`（ADR-0057）+ **T-25 内存管理/访问/分配模型（M1～M4，`memory-model-plan.md`）** + `str`/`rune`（NP-10）+ Block-Argument SSA 优化（ADR-0029） | **进行中**（ADR-0054/0055/0056/0057 已落地；T-25 选型定案、前置 `ADR-0058` 已起草为 `Proposed`；SSA/UEFI/`str`/`rune` 待切片推进） |

## 2. 任务组

| ID | 任务 | 范围 | 依赖 | 状态 |
| --- | --- | --- | --- | --- |
| T-01 | 建立文档框架骨架 | `docs/00-index`～`09`、`adr/`、`plan/`、`process/`、`reference/` | — | 本批完成 |
| T-02 | 改造既有设计文档 | 补 frontmatter、索引登记、HTML 降级为历史副本 | T-01 | 本批完成 |
| T-03 | 建立运行时记录 | `.ai/`（任务卡、会话交接、缺陷台账） | T-01 | 本批完成 |
| T-04 | 门禁与验证入口 | `tools/check_docs.py`、`doc_version.py`、`gen_docs_site.py`、`notify.py`、`verify.py`、`.githooks/pre-commit` | T-01 | 本批完成（原 `verify.ps1` 已于 `TC-0182` 迁至 `tools/verify.py`） |
| T-05 | M1 收口：IR/后端改造入库 | 提交 `src/ir/`、`src/backend/x64_ir.*` 与文档同步 | — | 完成（`dac17c6`，2026-11-15） |
| T-06 | Linux 后端运行时验证 | 在 Linux 或 WSL/MinGW 跑通 `bootstrap` 之外的套件，或明确降级声明 | T-05 | **已完成（TC-0129）**：Linux C11/Tatum 原生路径已覆盖普通目标、freestanding ELF64 与 SysV C ABI 互操作；这不是 Linux 全量语言套件或 macOS 支持声明。旧 GNU as 语法探针仅作为历史记录保留 |
| T-07 | 诊断质量提升 | 统一错误格式（文件:行: 原因），补齐缺失的行号定位 | — | 完成（TC-0013 统一格式、TC-0014 补齐语义层行号，2026-11-17；GAP-04 关闭） |
| T-08 | 规模上限与内存审计 | `limits` 套件扩容；自举前端固定数组上限登记 | T-05 | 完成（TC-0016，2026-11-17）：上限表进 `low-level-design.md` §1.2，自举前端全部写入点加容量检查、超限报 `error: too many … (limit N)` 并 exit 1（此前是静默写穿到相邻表），`bootstrap/stage1_limit_*` 3 条用例锁住 `tok_*`/`loc_*`/`glob_*`。**未做**：扩容量本身（硬编码上限不随输入增长，需另议 `.bss` 体积与固定点） |
| T-09 | 模块系统 `require` / 按符号 import | 原 `design/module-design-deprecated.md` 草案方案 | T-05 | **废弃（2026-12-10）**：ADR-0016 采纳四层模型，`require` 草案收敛并随该文件标 Deprecated；由 T-16 承接。编号保留不复用 |
| T-16 | 四层代码组织模型落地（ADR-0016） | 按切片实施：① Package 清单/锁/版本/依赖图（ADR-0018/0019/0020/0042/0045/0046）；② Module 多源文件 + DAG + 三层可见性 + 独立 `.obj`/`.mtmi`；③ Namespace 逻辑层与 `::`/`.` 分隔符（ADR-0017）；④ 三层标准库 `core`/`alloc`/`std` 与 Runtime 分离（ADR-0030）；⑤ 双前端一致性与固定点复验 | T-05、ADR-0016 | **已闭环（2026-12-30 收口）**：① 只读/获取/求解/闭包/锁写入（TC-0029～0036、TC-0136～0139、TC-0141、TC-0235）、② 多文件模块/独立 `.obj`/`.mtmi` 与三层可见性（TC-0042/0043）、③ 分隔符与逻辑 `namespace`/`use`（TC-0024～0028、TC-0044）、④ 三层标准库命名/L1 拆层/freestanding 分层门禁（TC-0132/0133/0134）、⑤ 双前端固定点复验已落地，`BUG-043` 已于 `TC-0135` 修复（包管理 CLI 归 C11 驱动层） |
| T-10 | CI 与远端 | 已启用 GitHub Actions（`.github/workflows/ci.yml`）；三平台（Windows / Linux / macOS x86_64）job 已就位（ADR-0054 / MAC-13） | ADR-0054 | macOS 本地 MAC-14 与 `TC-0231`～`TC-0240` 全量验证通过；云端 runner 与 Linux 全量套件持续补齐（`NP-13`） |
| T-11 | 文档站点与索引增强 | 生成站点导航/搜索（当前仅目录） | T-04 | 待办（非阻塞） |
| T-12 | 里程碑文档审计 | 按 `process/ai-workflow.md` §9 逐项核对 | 每阶段末 | 周期任务 |
| T-13 | 栈槽复用（治理帧膨胀） | `src/backend/x64_ir.c` 的槽位布局改为活跃区间分配；不改 IR 指令集、`Backend` 契约与语言行为；关闭 RISK-16 剩余部分 | T-05 | 完成（TC-0012，2026-11-16） |
| T-15 | 16 位 8086 实模式目标（S1 探针起步） | `src/backend/backend_8086.*` + `src/platform/rom8086/`：NASM `-f bin` 产 flat ROM，Bochs 判定；只做整数子集，`f64`/`String`/堆显式拒绝；8086 全覆盖与 BIOS 能力另开卡 | T-05 | **S3b 达成**（2026-11-18，TC-0021）：`asm {}` 支持段超越（`[es:di]` / `[es:0x40]`）与远立即数（`call 0C000h:0003h`），x64 目标按目标拒绝；用例调 VGA ROM 的 POST 入口装 IVT，再用 `INT 10h` 与 `B8000` 文本显存三方互证（BIOS 写我们读、我们写 BIOS 读、语言循环写整行 BIOS 逐字符读），`tests/rom8086` 12 条、`tests/asm` 12 条。**下一步 S3c**：自己实现中断服务——需要「裸函数」形态（`iret` 结尾、不走函数序言），之后才是 `INT 10h/13h/16h/19h` 的 clean-room 实现与 `0F000h` 布局细化 |
| T-14 | 内联汇编语法改用 tatum 语法 | 现状是 MASM 原文透传（FR-15）；改为 tatum 的汇编语法需要重新定义 FR-15、`asm {}` 的捕获形态与两端（MASM/GAS）方言映射 | T-05 | 完成（TC-0015，2026-11-17）：ADR-0013 转 Accepted，`asm {}` 按 tatum 语法子集解析并由 `src/backend/inline_asm.c` 按方言渲染；子集外写法报 `文件:行: error: inline asm: …` |
| T-17 | 完整自举（L2 多文件 Matum 编译器取代 C 前端） | 四阶段路线图：① Phase 1 OS 原语（命令行 `argv`/按路径文件 I/O/子进程执行）与动态容器；② Phase 2 基于 `[[module]]` + `.mtmi` 搭建 `compiler/` 多文件 Matum 编译器（`diag`/`lexer`/`ast`/`parser`/`module`/`ir`/`irgen`/`backend_x64`/`driver`）；③ Phase 3 `stage2.asm == stage3.asm` 多模块固定点并跑通核心测试套件；④ Phase 4 补齐外围模块并切换 `python tools/bootstrap.py` 默认自举链路 | M0、T-16 ②③ | **全面自举达成**（`python tools/bootstrap.py --mode l2` 12 模块固定点一致、`l2_stage3` 全量套件含 x64 与 8086-rom 全部通过；独立 TAC IR 层暂未拆分） |
| T-18 | x64 裸机目标与 Bochs 命令行 OS（`TC-0087`） | ① ADR-0022/0023 契约冻结；② T-18a `--target=x64-freestanding` 与 `--no-runtime`（C11 与 `compiler/` 双前端 + `tests/freestanding/`）；③ T-18b `tatum` 16→32→64 引导器与 Matum x64 内核（GDT/IDT、PIC、VGA、COM1、PS/2 键盘）；④ T-18c 零宿主依赖 Shell（`help`/`clear`/`echo`/`mem`/`halt`）；⑤ T-18d Bochs 无头串口验收与门禁收口 | T-17、ADR-0022、ADR-0023 | **达成**（`TC-0088`/`TC-0089` 完成 C11 前端与 Bochs Shell 验收；`TC-0090` 收口双前端：内核字符串改用 `pointer(u8)` + NUL 扫描，`x64_os` 套件同时以 C11 与 `l2_stage3.exe` 各跑一组 Bochs 验收、6/6 通过，自举固定点未变）。`TC-0091` 收口最后一项：依 `tatum` `TC-378`（提交 `73d92c4`）对话回执，将 `isr.asm` 两处 `db 0x48,0xCF` 替换为原生 `iretq`，`tatum --syntax=nasm -f win64` 汇编产物 598 字节逐字节相同，Bochs 双前端 6/6 |
| T-19 | OS 编译器与工具链基础能力补齐 | ① 语言原语（需 ADR）：`volatile_read`/`volatile_write`、原子操作与内存屏障内建、函数指针评估、`freestanding` 下自定义 `malloc`/`free` 堆钩子契约、单态化泛型（ADR-0028，L3 解禁）；② 跨仓交接 `tatum/.ai/inbox/`：推动 `tatum-link` 支持高半核/裸机基址、VMA/LMA 分离或轻量链接脚本及标准 `elf64` 内核链接 | T-18、ADR-0022、ADR-0023、ADR-0024、ADR-0025、ADR-0026、ADR-0027 | **达成**：① 的 `volatile_read`/`volatile_write` 已落地（`ADR-0024` / `TC-0092`）：C11 `irgen` 与自举 `codegen_x64.mtm` 同步识别，IR 复用 `IR_LOAD_IND`/`IR_STORE_IND` 加 `IRF_VOLATILE` 并 dump 为 `.volatile`，x64 单条 `mov` 无 helper；① 的原子/屏障内建已落地（`ADR-0025` / `TC-0093`）：六个按名内建（`atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier`），读写复用 `IR_LOAD_IND`/`IR_STORE_IND` 加 `IRF_ATOMIC` 并 dump 为 `.atomic`，其余走新增 `ATOMIC_FETCH_ADD`/`ATOMIC_EXCHANGE`/`ATOMIC_CMPXCHG`/`FENCE`，x64 发射 `mov`/`lock xchg`/`lock xadd`/`lock cmpxchg` + `sete al; movzx eax, al`/`mfence` 无 helper，`8086-rom` 对 `IRF_ATOMIC` 显式报错拒绝；`tests/os_primitives/` 49/49（C11 26 + L2 23，含 16 条诊断与宽度/IR/汇编/freestanding 用例）。① 的受限函数指针已落地（`ADR-0026` / `TC-0097`）：C11 前端与 L2 自举前端同步支持 `function(...): R`、`address(fn)`、间接调用/struct 字段回调、重载 cast 消歧、结构式签名诊断与 8086-rom 显式拒绝；IR 新增 `IRF_INDIRECT` + 函数符号 `IR_LEA`，`--ir` 可观察；`tests/functions/` 14/14（新增 3 正例 + 3 负例），L2 固定点 12 模块一致。① 的堆钩子契约已落地（`ADR-0027` / `TC-0098`）：`malloc`/`realloc`/`free` 冻结为未 mangled 保留分配器符号（不参与 `<模块>__<原名>` 名字改编、可 PUBLIC），`new`/`delete`/堆 `String` 接线到 `call malloc`/`call realloc`/`call free`，freestanding 下未定义/未 `extern` 声明对应分配器时报 `compile_error`（文案含 `freestanding target requires custom allocator (malloc/free) or avoid heap allocation`），C11 与 L2 双前端同步；`tests/freestanding/` 新增 3 条（`heap_hook_unmangled_symbols` 正例 + `heap_hook_missing_malloc`/`heap_hook_missing_free` 负例）；② 跨仓交接已交付（`T-19e` 收口：`tatum` P28 已提供高半核基址/VMA-LMA 分离/`elf64` 裸机镜像输出，见 `os-kernel-plan.md` §4）；**追加**：单态化泛型（ADR-0028，2026-12-18 批准解禁宪章 §3.2）已落地（`TC-0099`）：`type Name[T] = struct { ... }` 参数化类型别名与 `function id[T](x: T): T` 泛型函数，方括号类型实参仅限类型位置、值位置无 turbofish；C11 侧在 `irgen` 单态化展开、L2 自举侧在 `codegen_x64.mtm` 发射前新增单态化 pass，双前端共用规范串（基础类型归一 `int→i32`/`byte→u8`/`string→String`，`usize`/`i64` 等原样）+ FNV-1a 32 位 `__T<8hex>` 实例符号名，确定、无路径、无时间戳；`tests/generics/` 9 条（3 正例 + 4 负例 + 2 汇编符号断言）双前端各 9/9，全量 407/407，L2 固定点 12 模块 SHA256 一致；TC-0101 补齐直接覆盖：L2 泛型函数单态化对齐（`__T<8hex>` 实例符号与调用点改写）、`err_infer_type_arg`（`cannot infer type arguments for generic function`）、跨编译单元 `id__Tcaa7f4a5` 汇编符号两次编译断言，TC-0099 §11 偏离项 1/2 消除 |
| T-20 | 内核异常体系与内存管理子系统 | ① 0～31 号异常统一跳板与 `#PF`/`#GP`/`#DF` 寄存器/CR2 转储；② 基于 E820 的 PMM；③ 4 级页表动态映射/解映射（VMM、`invlpg`）与高半核迁移 | T-18、T-19 | ①②③ VMM 已在 matum 验证达成（TC-0096）；内核堆已放弃（TC-0100）；高半核与后续内核演进已转独立仓 `atalanta` |
| T-21 | 定时器、多任务调度与 Ring 3 用户态 | PIT/Local APIC、TCB/抢占式调度、TSS、`syscall`/`sysret` 与用户态进程 | T-20 | 已转独立仓 `atalanta`（matum 侧提供静态用户程序代码生成，ADR-0044） |
| T-22 | 存储驱动、文件系统与用户程序加载 | PCI/ATA/AHCI 块设备、基础文件系统、ELF64/PE64 加载器 | T-21 | 已转独立仓 `atalanta` |
| T-23 | 条件编译属性 `#[cfg]`（`NP-14` 条件编译子项，`FR-37`） | v1 顶层声明与 `import`/`use` 的编译期静态剔除、封闭谓词集合、双前端 parser 同步与新增 `tests/cfg/` 套件（ADR-0056） | ADR-0056、T-17 | **已完成**（ADR-0056 Accepted；`TC-0214` C11+L2 双前端落地，`tests/cfg/` 45 用例，2026-12-29） |
| T-24 | `std.sys` 子进程捕获真超时控制 | `pkg_fetch.mtm::pf_run_capture` 全链路超时（`read_pipe_timeout` / `wait_process_timeout` 三平台实现） | ADR-0055、TC-0227 | **已完成**（`TC-0239`，macOS 双前端全量与固定点通过，Windows/Linux 待对应宿主复验） |
| T-25 | 内存管理、访问与分配模型演进（M1～M4 + 远期 M5+） | 落实「带着镣铐跳舞」完整内存模型（`docs/plan/memory-model-plan.md`）：M1 确定性初始化 + `errdefer`（ADR-0058）；M2 C1 `linear` 线性销毁（ADR-0059）；M3 XOR 独占（函数内精简版 Polonius）+ B1 非逃逸引用 + V1 内置视图 + R1 返回借用 + G1～G3 全局隔离（ADR-0060）；M4 A1 显式分配 + Arena-1/2 + N1 `NonBlockingAllocator` + `MaybeUninit`/五档原子序/SSA `noalias` 衔接；远期 M5+ `tatum+matum` 高低级协同 | ADR-0057、ADR-0032/0033/0034/0039、ADR-0029（优化项） | **进行中（2026-12-30）**：M1 [ADR-0058](../../adr/0058-definite-init-and-errdefer.md)（`TC-0260`）、M2 [ADR-0059](../../adr/0059-linear-resources.md)（`TC-0261`）及 L2 `sema_mem.mtm` 拆模（`TC-0263`）已落地；M3 [ADR-0060](../../adr/0060-borrow-exclusivity-and-global-isolation.md) 已批准为 `Accepted`（按 M3a → M3b → M3c 逐卡实施） |

## 3. 执行顺序与范围边界

```
M0–M6（已完成基线：自举 + T-16 四层组织 + 裸机/OS 原语 + 跨平台 macOS/std.sys/TypeTable）
        │
        ▼
M7 执行主线（严格按「性能 > 安全性 > 掌控力 > 简洁」排期）：
  P1 性能：NP-11 Block-Argument SSA（ADR-0029）Lowering → 优化遍 → 线性扫描寄存器分配
  P2 安全：T-25 内存模型（M1 ADR-0058 → M2 linear → L2 拆模 → M3 XOR/B1/V1/R1 → M4 分配/SSA noalias）
  P3 掌控：NP-07（--target=uefi）、NP-10（str/rune）、NP-14（T4 剩余类型）、§7.2 硬件/调试盲区
  P4 稳固：Windows 2 回归清零、NP-13（Linux 全量套件）、NP-15（L2 驱动边界）、远期 M5+（tatum+matum 协同）
```

- **T-01～T-05、T-16 已全部完成**：详见上表与各自 ADR；`design/module-design-deprecated.md` 仍保持 `Deprecated`。
- **平台支持声明按已验证边界限定**：Windows x64 与 macOS x86_64 hosted 均有双前端全量与固定点实测基线（见 `development-status.md`）；Linux 侧已验证 C11/Tatum 普通目标与 freestanding ELF64（TC-0129），但 Linux 全量语言套件尚未补齐（RISK-02 / `NP-13`）。
- **T-25 与 M7 规划项未落地前不得写成既有能力（I-07）**：`ADR-0058` 目前为 `Proposed`，须批准后再开卡实施；M2～M4 及远期 M5+ 均须逐切片开 ADR 获批。
- **32 位 x86（IA-32 保护模式）内核可选分支**：目前 `charter.md` §3.2 将 32 位 x86 列为未实现项；若后续需要支持 32 位 x86 内核，须先走 L3 ADR 解禁并在双前端新增 `x86-freestanding` 目标（`tatum` 侧已原生支持 `bits 32` 与 `elf32`）。

## 4. 门禁

### G1：治理框架可用（M2）

- [x] `python tools/check_docs.py` 0 error，且 `--selftest` 通过（2026-11-15）
- [x] `python tools/doc_version.py --check` 无"未升版/连升两级"（2026-11-15；新增文件只校验初始 0.1，真实周期待首次提交后生效）
- [x] `python tools/verify.py --docs-only` 通过（历史上 2026-11-16 由原 `.\verify.ps1 -DocsOnly` 达成，现行入口为 `python tools/verify.py --docs-only`）
- [x] 全量测试全绿（`python tools/test.py`，最近一次数字见 `development-status.md` §3——用例数只在该文件写，避免过期）
- [x] 固定点一致（`python tools/bootstrap.py --mode all`，历史上 2026-11-15 由原 `bootstrap.ps1` 达成）
- [x] 所有既有文档已在 `index.md` 登记，无未登记文件
- [x] `AGENTS.md` 与 `process/` 无相互矛盾条目

### G2：可移植性与健壮性（M3）

- [x] GAS 路径：**走「明确写下不支持」分支**（2026-11-17）——FR-20 改为只承诺 MASM，T-06 关闭为不做，RISK-02 关闭。理由与保留代码的处置见 `plan/risks.md` RISK-02
- [x] `compile_error` 用例全部带行号断言（TC-0017，2026-11-17）：`modules` / `libpath` / `bootstrap` 三个套件共 17 条断言由纯文案收紧为 `文件名:行[:列]:`，红阶段 7 条真红、绿阶段 142/142
- [x] `limits` 套件覆盖到 5000 符号 / 5000 字面量（TC-0011，2026-11-16）：5000 结构体 / 枚举常量 / 全局变量 / 函数与 5000+5000 字面量成为常驻用例，由 `tests/limits/gen_scale.py` 生成；做规模探针时先撞上的是 BUG-011（大栈帧 AV），已由 TC-0010 修复
- [x] 诊断格式统一（文件:行: 原因）（TC-0017，2026-11-17）：模块阶段 19 处诊断为 0 行号的位置补齐（`AST_PROGRAM.module_line` + `AST_IMPORT.line` + 引用处行号透传），循环导入改为在发起导入侧报告；剩余无位置的只有程序级错误（配置/命令行/库搜索路径）

## 5. 风险与后续

风险登记见 `plan/risks.md`。对比主流系统语言识别的现状短板与中远期候选盲区（受限 `comptime`/`static_assert`、硬件打包位域、零堆 `dyn Trait`、最小 DWARF 调试信息）已登记于 [plan/next-phase-plan.md](./next-phase-plan.md) §7。任何新增任务必须先在本文件登记（含依赖与范围边界），再开任务卡；**未登记的任务不进入实现**（`process/ai-workflow.md` §3）。
