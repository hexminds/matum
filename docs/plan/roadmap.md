---
title: Matum 路线图
doc_id: ROADMAP
version: 0.70
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: true
---

# 路线图

本文件是**阶段、任务组与门禁**的唯一出处。运行数字（用例数、通过率）在 `plan/status.md`，不在此重复。

## 1. 阶段划分

| 阶段 | 主题 | 目标 | 状态 |
| --- | --- | --- | --- |
| M0 | 语言内核与自举 | 宿主前端可编译完整语言子集；自举前端可用；固定点一致 | 完成（截至 `b156b2a`） |
| M1 | 代码生成提纯 | AST → TAC → 汇编三层；后端 vtable；IR 可 dump | 基本完成，收口项见 T-05 |
| M2 | 治理与文档框架 | 受控文档、ADR、流程、运行时记录、门禁全链路可用 | 本批（T-01～T-04） |
| M3 | 可移植性与健壮性 | Linux C11/Tatum 目标验证；诊断质量；规模上限；环境自检 | 完成：旧 GAS 路径曾按范围收缩关闭；TC-0129 重新启用 Linux C11/Tatum 目标并验证 SysV ABI 互操作；诊断、limits 与自举前端上限见既有 TC-0013/0014/0017/0011/0016。Linux 全量语言套件与 macOS 仍未验证 |
| M4 | 语言扩展与四层组织模型 | T-16 四层模型（Package/Module/Namespace/Symbol，ADR-0016 已 Accepted）+ `i128/u128` + 浮点显式转换 + IR 优化遍 | 进行中（T-16 四层模型 ①–⑤ 已闭环；`i128/u128`、浮点显式转换与 IR 优化遍见各自任务卡/规划） |
| M5 | 完整自举（L2 多文件 Matum 编译器） | T-17：用现代 Matum（`[[module]]` + `tatum`/`tatum-link` + 无 CRT）重写并自举取代 C 版 `matumc`，四阶段推进（Phase 1 OS/容器基建 → Phase 2 `compiler/` 多文件移植 → Phase 3 多模块固定点与核心套件对齐 → Phase 4 全量收口） | 核心自举闭环达成（TC-0059：`bootstrap.ps1 -Mode l2` 8 模块固定点一致） |
| M6 | 裸机与 OS 开发支持 | T-18～T-22：支持 `--target=x64-freestanding`，联合 `tatum` 引导器在 Bochs 下运行 x64 内核与 Shell，并逐步演进至实用级内核（原语补齐、PMM/VMM、调度/用户态、存储/FS） | 原型闭环达成（`TC-0088`/`TC-0089` 通过 Bochs Shell 验收；T-18 收口与 T-19～T-22 规划已立项） |

## 2. 任务组

| ID | 任务 | 范围 | 依赖 | 状态 |
| --- | --- | --- | --- | --- |
| T-01 | 建立文档框架骨架 | `docs/00-index`～`09`、`adr/`、`plan/`、`process/`、`reference/` | — | 本批完成 |
| T-02 | 改造既有设计文档 | 补 frontmatter、索引登记、HTML 降级为历史副本 | T-01 | 本批完成 |
| T-03 | 建立运行时记录 | `.ai/`（任务卡、会话交接、缺陷台账） | T-01 | 本批完成 |
| T-04 | 门禁与验证入口 | `tools/check_docs.py`、`doc_version.py`、`gen_docs_site.py`、`notify.py`、`verify.ps1`、`.githooks/pre-commit` | T-01 | 本批完成 |
| T-05 | M1 收口：IR/后端改造入库 | 提交 `src/ir/`、`src/backend/x64_ir.*` 与文档同步 | — | 完成（`dac17c6`，2026-11-15） |
| T-06 | Linux 后端运行时验证 | 在 Linux 或 WSL/MinGW 跑通 `bootstrap` 之外的套件，或明确降级声明 | T-05 | **已完成（TC-0129）**：Linux C11/Tatum 原生路径已覆盖普通目标、freestanding ELF64 与 SysV C ABI 互操作；这不是 Linux 全量语言套件或 macOS 支持声明。旧 GNU as 语法探针仅作为历史记录保留 |
| T-07 | 诊断质量提升 | 统一错误格式（文件:行: 原因），补齐缺失的行号定位 | — | 完成（TC-0013 统一格式、TC-0014 补齐语义层行号，2026-11-17；GAP-04 关闭） |
| T-08 | 规模上限与内存审计 | `limits` 套件扩容；自举前端固定数组上限登记 | T-05 | 完成（TC-0016，2026-11-17）：上限表进 `06-low-level-design.md` §1.2，自举前端全部写入点加容量检查、超限报 `error: too many … (limit N)` 并 exit 1（此前是静默写穿到相邻表），`bootstrap/stage1_limit_*` 3 条用例锁住 `tok_*`/`loc_*`/`glob_*`。**未做**：扩容量本身（硬编码上限不随输入增长，需另议 `.bss` 体积与固定点） |
| T-09 | 模块系统 `require` / 按符号 import | 原 `design/模块设计.md` 草案方案 | T-05 | **废弃（2026-12-10）**：ADR-0016 采纳四层模型，`require` 草案收敛并随该文件标 Deprecated；由 T-16 承接。编号保留不复用 |
| T-16 | 四层代码组织模型落地（ADR-0016） | 按切片实施：① Package 清单/锁/版本/依赖图（解禁项；清单格式与解析边界由 ADR-0018 冻结、读取已由 TC-0029 落地；锁格式由 ADR-0019 冻结、只读解析已由 TC-0030 落地、spec 语法校验已由 TC-0031 落地、源树摘要已由 TC-0032 落地、清单/锁一致性已由 TC-0033 落地，**① 的只读部分闭环**；获取面边界由 ADR-0020 冻结（Accepted），`path:` 获取已由 TC-0034 落地、`registry:` 本地镜像获取与缓存骨架已由 TC-0035 落地、`git:` 获取分支已由 TC-0036 落地，版本求解已落地（TC-0136/TC-0137，预发布作用域修订 TC-0235），传递依赖的 `--resolve` 已由 TC-0138 落地，`--fetch` / `--verify-lock` 已由 TC-0139 落地，锁写入与 `--locked` / `--frozen` 已由 TC-0141 落地（ADR-0045 / ADR-0046））；② Module 多源文件 + DAG + 三层可见性（`[[module]]` 聚合、DAG 环路/重复源文件校验、`private`/`package`/`public` 关键字与兼容 `export` 已由 TC-0042 落地；独立 `.asm`/`.obj` 编译、`.mtmi` 接口发射与 `tatum`/`tatum-link` 多目标链接已由 TC-0043 落地）；③ Namespace 逻辑层与分隔符规则（ADR-0017 已 Accepted：`::` 限定名、`.` 成员访问，别名限定全改 `::`——分隔符部分已由 TC-0024～0028 落地；逻辑 `namespace a::b;` 与上下文 `use` 导入及跨模块标量全局变量已由 TC-0044 落地）；④ 标准库 `matum::*` 与 Runtime 分离（三层 `core`/`alloc`/`std` 结构已由 ADR-0030 冻结 Accepted）；⑤ 双前端一致性与固定点复验。链接仍用 MSVC `link.exe`，不引入 tatum-link、不写目标文件、不做稳定 ABI | T-05、ADR-0016 | **已闭环（2026-12-30 收口）**：① 只读/获取/求解/闭包/锁写入（TC-0029～0036、TC-0136～0139、TC-0141、TC-0235）、② 多文件模块/独立 `.obj`/`.mtmi` 与三层可见性（TC-0042/0043）、③ 分隔符与逻辑 `namespace`/`use`（TC-0024～0028、TC-0044）、④ 三层标准库命名/L1 拆层/freestanding 分层门禁（TC-0132/0133/0134）、⑤ 双前端固定点复验已落地，`BUG-043` 已于 2026-12-24 随 `TC-0135` 修复（包管理/求解/锁写入 CLI 归 C11 驱动层） |
| T-10 | CI 与远端 | 已启用 GitHub Actions（`.github/workflows/ci.yml`，`9053079`）；macOS x86_64 job 由 ADR-0054 决策 7 授权（TC-0198 / MAC-13） | ADR-0054 | 三平台 job 已就位；云端 macOS 实跑与 `verify.py --bootstrap` 复验待 MAC-14 |
| T-11 | 文档站点与索引增强 | 生成站点导航/搜索（当前仅目录） | T-04 | 待办（非阻塞） |
| T-12 | 里程碑文档审计 | 按 `process/ai-workflow.md` §9 逐项核对 | 每阶段末 | 周期任务 |
| T-13 | 栈槽复用（治理帧膨胀） | `src/backend/x64_ir.c` 的槽位布局改为活跃区间分配；不改 IR 指令集、`Backend` 契约与语言行为；关闭 RISK-16 剩余部分 | T-05 | 完成（TC-0012，2026-11-16） |
| T-15 | 16 位 8086 实模式目标（S1 探针起步） | `src/backend/backend_8086.*` + `src/platform/rom8086/`：NASM `-f bin` 产 flat ROM，Bochs 判定；只做整数子集，`f64`/`String`/堆显式拒绝；8086 全覆盖与 BIOS 能力另开卡 | T-05 | **S3b 达成**（2026-11-18，TC-0021）：`asm {}` 支持段超越（`[es:di]` / `[es:0x40]`）与远立即数（`call 0C000h:0003h`），x64 目标按目标拒绝；用例调 VGA ROM 的 POST 入口装 IVT，再用 `INT 10h` 与 `B8000` 文本显存三方互证（BIOS 写我们读、我们写 BIOS 读、语言循环写整行 BIOS 逐字符读），`tests/rom8086` 12 条、`tests/asm` 12 条。**下一步 S3c**：自己实现中断服务——需要「裸函数」形态（`iret` 结尾、不走函数序言），之后才是 `INT 10h/13h/16h/19h` 的 clean-room 实现与 `0F000h` 布局细化 |
| T-14 | 内联汇编语法改用 tatum 语法 | 现状是 MASM 原文透传（FR-15）；改为 tatum 的汇编语法需要重新定义 FR-15、`asm {}` 的捕获形态与两端（MASM/GAS）方言映射 | T-05 | 完成（TC-0015，2026-11-17）：ADR-0013 转 Accepted，`asm {}` 按 tatum 语法子集解析并由 `src/backend/inline_asm.c` 按方言渲染；子集外写法报 `文件:行: error: inline asm: …` |
| T-17 | 完整自举（L2 多文件 Matum 编译器取代 C 前端） | 四阶段路线图：① Phase 1 OS 原语（命令行 `argv`/按路径文件 I/O/子进程执行）与动态容器；② Phase 2 基于 `[[module]]` + `.mtmi` 搭建 `compiler/` 多文件 Matum 编译器（`diag`/`lexer`/`ast`/`parser`/`module`/`ir`/`irgen`/`backend_x64`/`driver`）；③ Phase 3 `stage2.asm == stage3.asm` 多模块固定点并跑通核心测试套件；④ Phase 4 补齐外围模块并切换 `bootstrap.ps1` 默认自举链路 | M0、T-16 ②③ | **全面自举达成**（TC-0049～0086：`bootstrap.ps1 -Mode l2` 12 模块固定点一致、`l2_stage3` 全量 30 套件含 x64 与 8086-rom 全部通过；独立 TAC IR 层暂未拆分） |
| T-18 | x64 裸机目标与 Bochs 命令行 OS（`TC-0087`） | ① ADR-0022/0023 契约冻结；② T-18a `--target=x64-freestanding` 与 `--no-runtime`（C11 与 `compiler/` 双前端 + `tests/freestanding/`）；③ T-18b `tatum` 16→32→64 引导器与 Matum x64 内核（GDT/IDT、PIC、VGA、COM1、PS/2 键盘）；④ T-18c 零宿主依赖 Shell（`help`/`clear`/`echo`/`mem`/`halt`）；⑤ T-18d Bochs 无头串口验收与门禁收口 | T-17、ADR-0022、ADR-0023 | **达成**（`TC-0088`/`TC-0089` 完成 C11 前端与 Bochs Shell 验收；`TC-0090` 收口双前端：内核字符串改用 `pointer(u8)` + NUL 扫描，`x64_os` 套件同时以 C11 与 `l2_stage3.exe` 各跑一组 Bochs 验收、6/6 通过，自举固定点未变）。`TC-0091` 收口最后一项：依 `tatum` `TC-378`（提交 `73d92c4`）对话回执，将 `isr.asm` 两处 `db 0x48,0xCF` 替换为原生 `iretq`，`tatum --syntax=nasm -f win64` 汇编产物 598 字节逐字节相同，Bochs 双前端 6/6 |
| T-19 | OS 编译器与工具链基础能力补齐 | ① 语言原语（需 ADR）：`volatile_read`/`volatile_write`、原子操作与内存屏障内建、函数指针评估、`freestanding` 下自定义 `malloc`/`free` 堆钩子契约、单态化泛型（ADR-0028，L3 解禁）；② 跨仓交接 `tatum/.ai/inbox/`：推动 `tatum-link` 支持高半核/裸机基址、VMA/LMA 分离或轻量链接脚本及标准 `elf64` 内核链接 | T-18、ADR-0022、ADR-0023、ADR-0024、ADR-0025、ADR-0026、ADR-0027 | **达成**：① 的 `volatile_read`/`volatile_write` 已落地（`ADR-0024` / `TC-0092`）：C11 `irgen` 与自举 `codegen_x64.mtm` 同步识别，IR 复用 `IR_LOAD_IND`/`IR_STORE_IND` 加 `IRF_VOLATILE` 并 dump 为 `.volatile`，x64 单条 `mov` 无 helper；① 的原子/屏障内建已落地（`ADR-0025` / `TC-0093`）：六个按名内建（`atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier`），读写复用 `IR_LOAD_IND`/`IR_STORE_IND` 加 `IRF_ATOMIC` 并 dump 为 `.atomic`，其余走新增 `ATOMIC_FETCH_ADD`/`ATOMIC_EXCHANGE`/`ATOMIC_CMPXCHG`/`FENCE`，x64 发射 `mov`/`lock xchg`/`lock xadd`/`lock cmpxchg` + `sete al; movzx eax, al`/`mfence` 无 helper，`8086-rom` 对 `IRF_ATOMIC` 显式报错拒绝；`tests/os_primitives/` 49/49（C11 26 + L2 23，含 16 条诊断与宽度/IR/汇编/freestanding 用例）。① 的受限函数指针已落地（`ADR-0026` / `TC-0097`）：C11 前端与 L2 自举前端同步支持 `function(...): R`、`address(fn)`、间接调用/struct 字段回调、重载 cast 消歧、结构式签名诊断与 8086-rom 显式拒绝；IR 新增 `IRF_INDIRECT` + 函数符号 `IR_LEA`，`--ir` 可观察；`tests/functions/` 14/14（新增 3 正例 + 3 负例），L2 固定点 12 模块一致。① 的堆钩子契约已落地（`ADR-0027` / `TC-0098`）：`malloc`/`realloc`/`free` 冻结为未 mangled 保留分配器符号（不参与 `<模块>__<原名>` 名字改编、可 PUBLIC），`new`/`delete`/堆 `String` 接线到 `call malloc`/`call realloc`/`call free`，freestanding 下未定义/未 `extern` 声明对应分配器时报 `compile_error`（文案含 `freestanding target requires custom allocator (malloc/free) or avoid heap allocation`），C11 与 L2 双前端同步；`tests/freestanding/` 新增 3 条（`heap_hook_unmangled_symbols` 正例 + `heap_hook_missing_malloc`/`heap_hook_missing_free` 负例）；② 跨仓交接已交付（`T-19e` 收口：`tatum` P28 已提供高半核基址/VMA-LMA 分离/`elf64` 裸机镜像输出，见 `os-kernel-plan.md` §4）；**追加**：单态化泛型（ADR-0028，2026-12-18 批准解禁宪章 §3.2）已落地（`TC-0099`）：`type Name[T] = struct { ... }` 参数化类型别名与 `function id[T](x: T): T` 泛型函数，方括号类型实参仅限类型位置、值位置无 turbofish；C11 侧在 `irgen` 单态化展开、L2 自举侧在 `codegen_x64.mtm` 发射前新增单态化 pass，双前端共用规范串（基础类型归一 `int→i32`/`byte→u8`/`string→String`，`usize`/`i64` 等原样）+ FNV-1a 32 位 `__T<8hex>` 实例符号名，确定、无路径、无时间戳；`tests/generics/` 9 条（3 正例 + 4 负例 + 2 汇编符号断言）双前端各 9/9，全量 407/407，L2 固定点 12 模块 SHA256 一致；TC-0101 补齐直接覆盖：L2 泛型函数单态化对齐（`__T<8hex>` 实例符号与调用点改写）、`err_infer_type_arg`（`cannot infer type arguments for generic function`）、跨编译单元 `id__Tcaa7f4a5` 汇编符号两次编译断言，TC-0099 §11 偏离项 1/2 消除 |
| T-20 | 内核异常体系与内存管理子系统 | ① 0～31 号异常统一跳板（区分有/无 Error Code）与 `#PF`/`#GP`/`#DF` 寄存器/CR2 转储；② 基于 E820 的物理页帧分配器（PMM）；③ 4 级页表动态映射/解映射（VMM、`invlpg`）、高半核迁移与内核堆（`kmalloc`/`kfree`） | T-18、T-19 | 进行中（①② 已达成；③ VMM 动态映射/解映射已达成（TC-0096），内核堆已放弃（TC-0100）；高半核迁移转atalanta（待建仓）） |
| T-21 | 定时器、多任务调度与 Ring 3 用户态 | ① PIT / Local APIC 定时器与 IOAPIC 迁移；② 内核线程 TCB、寄存器上下文切换与抢占式轮转调度；③ TSS（`IST`/`RSP0`）、用户态 GDT 段、`syscall`/`sysret` 与首个 Ring 3 用户态进程 | T-20 | 转atalanta（待建仓） |
| T-22 | 存储驱动、文件系统与用户程序加载 | ① PCI 配置空间枚举与 ATA PIO / AHCI 块设备驱动（Bochs/QEMU 挂载磁盘镜像）；② 基础文件系统（FAT32 或简化读写 FS）；③ ELF64/PE64 用户态加载器，Shell 支持从磁盘加载运行用户程序 | T-21 | 转atalanta（待建仓） |
| T-23 | 条件编译属性 `#[cfg]`（`NP-14` 条件编译子项，`FR-37`） | v1 顶层声明与 `import`/`use` 的编译期静态剔除、封闭谓词集合、双前端 parser 同步与新增 `tests/cfg/` 套件；语句/字段级 `#[cfg]` 与自定义 `--cfg` 不在 v1（细节以 ADR-0056 为准） | ADR-0056、T-17 | 已完成（ADR-0056 Accepted；`TC-0214` C11+L2 双前端落地，`tests/cfg/` 45 用例，2026-12-29） |
| T-24 | `std.sys` 子进程捕获真超时控制（低优先级） | 将 `pkg_fetch.mtm::pf_run_capture` 补齐为「读管道 + 等待进程」全链路超时（Windows 非阻塞读/`WaitForSingleObject`，POSIX `poll` + `SIGKILL`），用于无人值守 CI 或不稳定外网 `git:` 依赖场景 | ADR-0055、TC-0227 | 已完成（`TC-0239`：新增 `SysError::TIMEOUT=9`、`read_pipe_timeout`、`wait_process_timeout` 及三平台实现；`silverfox` macOS 11 双前端全量与固定点通过，Windows/Linux 待对应宿主复验） |

## 3. 执行顺序与范围边界

```
M2（T-01 → T-02 → T-03 → T-04）──▶ Gate G1
        │
        ▼
M1 收口（T-05）──▶ M3（T-06 / T-07 / T-08）──▶ Gate G2 ──▶ M4（T-16 切片 …）
```

- **T-01～T-04 不改任何编译器代码**：只新增文档与工具；`build.ps1`/`test.ps1` 的可用性不得变化（`-Clean` 的目录保护属安全性修复，单独登记缺陷）。
- **T-05 只做"入库与文档同步"**：不顺手改语义。IR 改造的等价性由既有全量用例（数字见 `plan/status.md` §3）+ 固定点保证。
- **平台支持声明按已验证边界限定**：Windows 既有回归与 Linux C11/Tatum 目标由各自任务卡和测试覆盖；Linux 全量语言套件与 macOS/Mach-O 未验证，不得据此扩大支持声明（RISK-02）。
- **T-16 各切片落地前不得在文档里把四层模型写成可用**：`design/模块设计.md` 已标 Deprecated，`require` 草案被 ADR-0016 收敛替代；ADR-0005 是 `Superseded` 但仍描述当前实现。现状态与目标的边界见 `01-charter.md` §3.3。
- **32 位 x86（IA-32 保护模式）内核可选分支**：目前 `01-charter.md` §3.2 将 32 位 x86 列为未实现项；若后续需要支持 32 位 x86 内核，须先走 L3 ADR 解禁并在双前端新增 `x86-freestanding` 目标（`tatum` 侧已原生支持 `bits 32` 与 `elf32`）。

## 4. 门禁

### G1：治理框架可用（M2）

- [x] `python tools/check_docs.py` 0 error，且 `--selftest` 通过（2026-11-15）
- [x] `python tools/doc_version.py --check` 无"未升版/连升两级"（2026-11-15；新增文件只校验初始 0.1，真实周期待首次提交后生效）
- [x] `.\verify.ps1 -DocsOnly` 通过（2026-11-16T02:07，提交 `a6362ce` 后的干净工作区）：输出 `VERIFY OK（docs-only）`、四条门禁 0/0/0、退出码 0。注：该入口在无代码改动时先打印「未检测到改动（按全量验证处理）」，随后按纯文档改动跳过构建与测试
- [x] 全量测试全绿（`.\test.ps1`，最近一次数字见 `plan/status.md` §3——用例数只在该文件写，避免过期）
- [x] 固定点一致（根 `bootstrap.ps1`，stage1/stage2 汇编 SHA256 相等，2026-11-15T14:25:11+08:00）
- [x] 所有既有文档已在 `00-index.md` 登记，无未登记文件
- [x] `AGENTS.md` 与 `process/` 无相互矛盾条目

### G2：可移植性与健壮性（M3）

- [x] GAS 路径：**走「明确写下不支持」分支**（2026-11-17）——FR-20 改为只承诺 MASM，T-06 关闭为不做，RISK-02 关闭。理由与保留代码的处置见 `plan/risks.md` RISK-02
- [x] `compile_error` 用例全部带行号断言（TC-0017，2026-11-17）：`modules` / `libpath` / `bootstrap` 三个套件共 17 条断言由纯文案收紧为 `文件名:行[:列]:`，红阶段 7 条真红、绿阶段 142/142
- [x] `limits` 套件覆盖到 5000 符号 / 5000 字面量（TC-0011，2026-11-16）：5000 结构体 / 枚举常量 / 全局变量 / 函数与 5000+5000 字面量成为常驻用例，由 `tests/limits/gen_scale.py` 生成；做规模探针时先撞上的是 BUG-011（大栈帧 AV），已由 TC-0010 修复
- [x] 诊断格式统一（文件:行: 原因）（TC-0017，2026-11-17）：模块阶段 19 处诊断为 0 行号的位置补齐（`AST_PROGRAM.module_line` + `AST_IMPORT.line` + 引用处行号透传），循环导入改为在发起导入侧报告；剩余无位置的只有程序级错误（配置/命令行/库搜索路径）

## 5. 风险与后续

风险登记见 `plan/risks.md`。任何新增任务必须先在本文件登记（含依赖与范围边界），再开任务卡；**未登记的任务不进入实现**（`process/ai-workflow.md` §3）。
