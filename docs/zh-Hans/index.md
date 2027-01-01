---
title: Matum 文档索引
doc_id: INDEX
version: 0.96
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# 文档索引

> 本文件为 [`docs/index.md`](../index.md) 的中文镜像；英文为唯一事实源，改本镜像免升版。

这里是**文档地图**，不承载事实，只指引「去哪找事实」（事实源清单见 `charter.md` §6）。

> 由 `tools/check_docs.py` 强校验：`docs/` 下每个 `.md` 须在此链接，漏一个即报错。

## 1. 最短阅读路径

| 你是谁 / 要做什么 | 按顺序读 |
| --- | --- |
| **第一次接手项目** | [getting-started.md](../getting-started.md) → [reference/tri-repo-overview.md](../reference/tri-repo-overview.md) → `charter.md` → `development-status.md` |
| **改编译器代码** | `charter.md` §5 不变量 → `low-level-design.md` → 对应 `adr/` → 目标模块源码与测试 |
| **改语言行为** | `design/keywords.md` → `design/design.md` → `requirements.md` → `traceability.md` |
| **加/改测试** | `process/tdd-policy.md` → `tests/<suite>/meta.json` → `traceability.md` |
| **只跑起来看看** | `operations.md` §2 常用命令 |
| **接手上一轮的活** | `.ai/sessions/` 最新一篇 → `process/session-handoff.md` → `development-status.md` |
| **AI 代理首次进场** | 根 `AGENTS.md`（协议）→ 本页 → 任务对应的受控文档 |

## 2. 编号文档（主干，按序读）

| 编号 | 文件 | 内容 | 状态 |
| --- | --- | --- | --- |
| 01 | [项目宪章](./charter.md) | 愿景、范围与 Non-goals、工程原则 P-01～P-06、架构不变量 I-01～I-12、单一事实源表 | Accepted |
| 02 | [术语表](./glossary.md) | 编译链路 / 表示与数据 / 自举 / 测试 / 流程 五组术语，含「禁止用法」 | Accepted |
| 03 | [需求规格](../requirements.md) | 角色与场景 UC-01～UC-07、功能需求 FR-01～FR-34（FR-29 为目标态未实现，FR-33/FR-34 为部分实现）、非功能需求 NFR-01～NFR-08 | Accepted |
| 04 | [技术选型](../technology-selection.md) | 选型原则、评估矩阵、依赖版本表、暂不引入清单 | Accepted |
| 05 | [概要设计](../high-level-design.md) | 系统上下文、分层与依赖方向、**双前端能力对照**、数据流、进程模型、可替换点 | Accepted |
| 06 | [详细设计](../low-level-design.md) | 阶段契约、IR 契约、调用约定、类型布局、命名改编、诊断、CLI、预置库、测试契约 | Accepted |
| 07 | [需求追踪矩阵](../traceability.md) | FR/NFR ↔ 设计 ↔ ADR ↔ 实现 ↔ 测试 的映射，及已知覆盖缺口 | Accepted |
| 08 | [安全与隐私](./security-privacy.md) | 资产与威胁模型、无网络声明、**已知安全边界**、供应链、事件响应 | Accepted |
| 09 | [运维手册](../operations.md) | 环境要求、常用命令、首次配置、**已知坑表**、发布与回滚 | Accepted |

编号含义固定：`01`～`09` 是主干，新增主干文档只能占用空缺编号（当前 `07` 已用，无其他空缺）。

## 3. 专题文档

### 3.1 架构决策记录（ADR）

| 文件 | 内容 |
| --- | --- |
| [adr/README.md](../adr/README.md) | ADR 规则、状态机、**全部条目索引**、编写规则 |
| [adr/0000-template.md](../adr/0000-template.md) | 新 ADR 模板（复制后改编号，不要直接编辑本文件） |
| [ADR-0001](../adr/0001-adopt-lucia-doc-framework.md) | 采用 lucia 风格文档治理框架（为什么不是「只写代码」或「照搬 lucia 全文」） |
| [ADR-0002](../adr/0002-host-frontend-c11-cmake.md) | 宿主前端用 C11 + CMake |
| [ADR-0003](../adr/0003-ast-ir-asm-three-layers.md) | AST → TAC IR → 汇编三层降级 |
| [ADR-0004](../adr/0004-bootstrap-stdin-stdout-fixed-point.md) | 自举走 stdin/stdout，以固定点判等价 |
| [ADR-0005](../adr/0005-file-level-modules-mangling.md) | 文件级模块与 `<模块>__<原名>` 名字改编（Superseded，目标由 ADR-0016 取代；仍是当前实现） |
| [ADR-0006](../adr/0006-external-assembler-linker.md) | 复用外部汇编器与链接器，不自研 |
| [ADR-0007](../adr/0007-backend-vtable.md) | 后端以 vtable 抽象，新增目标只加文件 |
| [ADR-0008](../adr/0008-string-fat-pointer.md) | `String` 为 `{ptr,len}` 胖指针（含多形参逆序落位教训） |
| [ADR-0009](../adr/0009-powershell-test-suites.md) | 用 PowerShell 套件 + `meta.json` 做测试发现 |
| [ADR-0010](../adr/0010-doc-gates-python-precommit.md) | 文档门禁用 Python 脚本 + pre-commit |
| [ADR-0011](../adr/0011-markdown-single-source.md) | Markdown 单一事实源，HTML 降级为历史副本 |
| [ADR-0012](../adr/0012-keep-documents-dir.md) | 保留 `documents/` 目录名与既有文件名（Superseded，目录已更名为 `docs/`） |
| [ADR-0013](../adr/0013-inline-asm-tatum-subset.md) | 内联汇编改用 tatum 语法的受限子集（Proposed） |
| [ADR-0014](../adr/0014-8086-real-mode-target.md) | 新增 16 位 8086 实模式目标（NASM flat ROM），以 Bochs 判定 |
| [ADR-0015](../adr/0015-8086-writable-ram-data-segment.md) | 8086 ROM 引入可写 RAM 数据段（DS = SS = 0x1000），全局对象可写 |
| [ADR-0016](../adr/0016-four-layer-package-architecture.md) | 四层代码组织模型（Package / Module / Namespace / Symbol）（Accepted，目标模型；实现待 T-16） |
| [ADR-0017](../adr/0017-namespace-and-member-separators.md) | 分隔符定案：`::` 限定命名空间、`.` 访问成员（Accepted，T-16 ③ 已实现） |
| [ADR-0018](../adr/0018-package-manifest-format-and-parse-boundary.md) | Package 清单格式与零依赖解析边界（Accepted，L3；T-16 ① 前置） |
| [ADR-0019](../adr/0019-dependency-spec-and-lock-format.md) | 依赖 spec 语法与 `matum.lock` 格式（Accepted，TC-0030～0033） |
| [ADR-0020](../adr/0020-dependency-fetch-boundary-and-cache.md) | 依赖获取边界与缓存布局（Accepted，TC-0034～0036） |
| [ADR-0021](../adr/0021-win64-crt-free-and-tatum-bootstrap.md) | Windows x64 剥离 CRT 静态库依赖并接入 Tatum 工具链（Accepted，阶段 1 实施中） |
| [ADR-0022](../adr/0022-x64-freestanding-target.md) | x64 裸机目标（`--target=x64-freestanding`）与无运行时契约（Accepted，T-18a 实施中） |
| [ADR-0023](../adr/0023-os-interrupt-and-mmio-primitives.md) | x64 裸机中断帧保存与 MMIO / 端口原语契约（Accepted，T-18a/T-18b 实施中） |
| [ADR-0024](../adr/0024-volatile-memory-access-builtins.md) | volatile 读写内建（`volatile_read` / `volatile_write`）（Accepted，已落地 TC-0092） |
| [ADR-0025](../adr/0025-atomic-operations-and-memory-barrier-builtins.md) | 原子操作与内存屏障内建（seq_cst 最小集）（Accepted，T-19 实施中） |
| [ADR-0026](../adr/0026-restricted-function-pointers.md) | 受限函数指针（`function` 类型与间接调用）（Accepted，T-19c 待实现） |
| [ADR-0027](../adr/0027-heap-hook-contract.md) | x64 裸机堆钩子契约（Superseded，由 ADR-0034 替代） |
| [ADR-0028](../adr/0028-monomorphized-generics.md) | 单态化泛型（参数化类型与函数）（Accepted，T-19 已实现） |
| [ADR-0029](../adr/0029-block-argument-ssa-ir.md) | Block-Argument SSA 中间表示（IR 重构）（Accepted） |
| [ADR-0030](../adr/0030-three-tier-stdlib.md) | 三层标准库（`core` / `alloc` / `std`）（Accepted） |
| [ADR-0031](../adr/0031-uefi-target.md) | UEFI 目标（`--target=uefi`）（Accepted） |
| [ADR-0032](../adr/0032-unsafe-boundary.md) | `unsafe` 边界（MMIO / 原子 / 内联汇编 / 裸指针解引用）（Accepted） |
| [ADR-0033](../adr/0033-reference-types.md) | 引用类型 `ref(T)` / `mut ref(T)`、只读原始指针 `pointer(immut T)` 与 `const` 限定符（Proposed） |
| [ADR-0034](../adr/0034-explicit-allocator-trait.md) | 显式分配器契约（`Allocator` trait 与静态分派）（Accepted） |
| [ADR-0035](../adr/0035-allocator-trait-v1-slice1.md) | 显式分配器 v1 第一刀：trait 与静态分派（Accepted，TC-0116） |
| [ADR-0036](../adr/0036-result-t-e-promotion.md) | Result(T,E) 推广：带负载枚举、模式匹配与 `?` 错误传播（Accepted） |
| [ADR-0037](../adr/0037-result-s1-payload-enum.md) | Result 推广 S1：带负载枚举（Accepted，TC-0126） |
| [ADR-0038](../adr/0038-result-s2-match.md) | Result 推广 S2：match 模式匹配（Accepted，TC-0127） |
| [ADR-0039](../adr/0039-result-s3-question-mark.md) | Result 推广 S3：`?` 错误传播（Accepted，TC-0128） |
| [ADR-0040](../adr/0040-linux-x64-freestanding.md) | Linux C11 前端支持 x64-freestanding ELF64 目标（Accepted，TC-0129 已完成 SysV AMD64 定向验证） |
| [ADR-0041](../adr/0041-linux-tatum-native-bootstrap.md) | Linux L1/L2 自举采用 Tatum 原生语法（Accepted，TC-0130） |
| [ADR-0042](../adr/0042-version-solving-semver-range.md) | 依赖版本求解与 SemVer 范围语义（Accepted，TC-0136/0137/0235） |
| [ADR-0043](../adr/0043-dependency-tree-recursion.md) | 依赖树递归与逐层贪心求解（Accepted） |
| [ADR-0044](../adr/0044-atalanta-static-user-code.md) | Atalanta 静态用户程序代码生成（Accepted） |
| [ADR-0045](../adr/0045-lock-writing-and-locked-frozen.md) | 锁文件写入与 `--locked` / `--frozen`（Accepted） |
| [ADR-0046](../adr/0046-lock-leaf-identity-validation.md) | `matum.lock` v1 无清单叶子校验口径（Accepted） |
| [ADR-0047](../adr/0047-extern-data-and-linker-symbols.md) | 外部数据符号（`extern let`）声明（Accepted，TC-0162） |
| [ADR-0048](../adr/0048-aggregate-payload-match-and-question-mark.md) | Result 推广扩展：聚合负载的绑定、聚合臂结果与 `?` 传播（Accepted，L2，TC-0153） |
| [ADR-0049](../adr/0049-packed-align-and-default-layout.md) | `#[packed]`、`#[align(N)]` 与默认布局统一（Accepted，TC-0161） |
| [ADR-0050](../adr/0050-i128-u128.md) | i128 / u128 整数类型支持（Accepted，L3；实施中，见 TC-0164） |
| [ADR-0051](../adr/0051-panic-and-panic-handler.md) | panic 与 `#[panic_handler]`（Accepted，L2，2026-12-26 用户批准；实施见 TC-0172） |
| [ADR-0052](../adr/0052-platform-owned-intermediate-asm.md) | 汇编中间文件由平台层统一管理（Accepted，L2，2026-12-27 用户批准；实施见 TC-0174） |
| [ADR-0053](../adr/0053-abi-boundary-and-section-control.md) | ABI 边界与节区控制（Accepted，TC-0177） |
| [ADR-0054](../adr/0054-macos-x86-64-hosted-target.md) | macOS hosted 目标（x86_64 已交付；2027-01-01 v0.3 纳入 arm64 / Apple Silicon，待分切片实施） |
| [ADR-0055](../adr/0055-os-primitive-abstraction-and-utf8-contract.md) | OS 原语抽象层与 UTF-8 单一文本契约（Accepted，2026-12-29） |
| [ADR-0056](../adr/0056-cfg-conditional-compilation.md) | 条件编译属性 `#[cfg]`（Accepted，2026-12-29，`TC-0214` / `FR-37`） |
| [ADR-0057](../adr/0057-typeid-type-table.md) | interned `TypeId` 与 `TypeTable` 类型池（Accepted，2026-12-29，`TC-0236`） |
| [ADR-0058](../adr/0058-definite-init-and-errdefer.md) | 确定性初始化与 `errdefer`（Accepted，2026-12-30，`TC-0260`） |
| [ADR-0059](../adr/0059-linear-resources.md) | `linear` 线性资源与三态消费检查（Accepted，2026-12-30，`TC-0261`） |
| [ADR-0060](../adr/0060-borrow-exclusivity-and-global-isolation.md) | 借用独占、非逃逸视图与全局可变隔离（Accepted，2026-12-30） |
| [ADR-0061](../adr/0061-maybe-uninit-and-init-tightening.md) | `MaybeUninit(T)` 与初始化收紧（Accepted，2026-12-30） |
| [ADR-0062](../adr/0062-nonblocking-allocator-arena-and-new-delete.md) | `NonBlockingAllocator`、`Arena-1/2` 与 `new`/`delete` 淘汰（Accepted，2026-12-30） |
| [ADR-0063](../adr/0063-atomic-orderings-and-slice-bounds-check.md) | 五档原子内存序与切片边界检查（Accepted，2026-12-30） |
| [ADR-0064](../adr/0064-ssa-noalias-and-bounds-check-elim.md) | SSA `noalias` 与边界检查消除（Accepted，2026-12-30） |
| [ADR-0065](../adr/0065-zero-heap-str-and-rune.md) | 零堆 `str` 与 `rune`（NP-10，Accepted，2026-12-30） |
| [ADR-0066](../adr/0066-unit-and-tuple-types.md) | 单元 `()` 与元组 `(A, B)`（NP-14，Accepted，2026-12-30） |
| [ADR-0067](../adr/0067-never-type.md) | 永不返回类型 `never`（NP-14，Accepted，2026-12-31，`TC-0285`） |
| [ADR-0068](../adr/0068-untagged-union-type.md) | 原生非标签 `union` 类型（NP-14，Accepted，2026-12-31，`TC-0286`） |
| [ADR-0069](../adr/0069-range-type.md) | 范围类型 `Range(T)` 与范围字面量（NP-14，Accepted，2026-12-31，`TC-0287`） |
| [ADR-0070](../adr/0070-full-source-bootstrap-strategy.md) | 全源码可信自举策略（先路线 A `stage0-posix`/TinyCC，远期演进至路线 B，Accepted，2026-12-31） |
| [ADR-0071](../adr/0071-minimal-dwarf-debug-line.md) | 最小 DWARF `.debug_line` 契约（CM-10，Accepted） |
| [ADR-0072](../adr/0072-l2-driver-boundary-and-sysv-path.md) | L2 驱动边界（NP-15）与移除 `convert_masm_to_linux`（CM-12，Accepted） |
| [ADR-0073](../adr/0073-l2-ir-and-ssa-strategy.md) | L2 IR/SSA 策略（CM-20，Accepted） |
| [ADR-0074](../adr/0074-charter-sync-implemented-capabilities.md) | 宪章范围与非目标同步（CM-04，Accepted） |
| [ADR-0075](../adr/0075-restricted-comptime-and-static-assert.md) | 受限 `comptime` 求值与增强 `static_assert`（CM-13，Accepted） |
| [ADR-0076](../adr/0076-packed-struct-bitfields.md) | 硬件打包位域（`packed struct` bitfields，CM-14，Accepted） |
| [ADR-0077](../adr/0077-zero-heap-dyn-trait.md) | 零堆动态 trait 对象（`dynamic(Trait)`，CM-15，Accepted） |
| [ADR-0078](../adr/0078-apache2-license-and-spdx.md) | 许可迁移：MIT → Apache-2.0 与英文 SPDX 头治理（D-02，Accepted，`TC-0348`） |
| [ADR-0079](../adr/0079-contextual-literal-typing-and-extern-str-interop.md) | 上下文字面量类型推导与名义 `CStr`/`c"..."`（CM-21，Accepted） |

### 3.2 计划与状态

| 文件 | 内容 |
| --- | --- |
| [plan/roadmap.md](../plan/roadmap.md) | 阶段 M0～M7、任务组 T-01～T-25（T-09 废弃、T-16 四层模型已闭环、T-17 完整自举、T-18～T-22 裸机与 OS、T-23/T-24 已完成、T-25 内存模型演进），执行顺序、门禁 G1/G2 |
| [plan/next-phase-plan.md](../plan/next-phase-plan.md) | 下一阶段开发计划（AI 接手执行手册：Wave 1～4、15 个可执行切片 `NP-01`～`NP-15`、前置 ADR、可判定验收与 SOP） |
| [plan/compiler-maturity-plan.md](../plan/compiler-maturity-plan.md) | 编译器成熟度补强开发计划（P0～P3、`CM-01`～`CM-15` 跨会话续接看板、`irgen.c` 39 处 SSA 回退分类与验收标准） |
| [plan/tri-repo-governance-baseline.md](../plan/tri-repo-governance-baseline.md) | 三仓统一架构、开发模式与工程治理基线（`tatum` / `matum` / `atalanta` 八项拍板策略、Wave A～D 路线图与跨仓 inbox 交接单草稿） |
| [plan/os-kernel-plan.md](../plan/os-kernel-plan.md) | M6（`T-18`～`T-22`）x64 OS 内核与 Shell 完整开发计划（AI 接手指南：基线资产、切片拆解、验收标准、跨仓协同与执行 SOP） |
| [plan/os-language-plan.md](../plan/os-language-plan.md) | M6 语言/编译器层 OS/Shell 支撑能力开发计划（缺口分层 A/B/C、分阶段推进、依赖与验收；os-kernel-plan.md 的姊妹篇） |
| [plan/semver-lock-improvement-plan.md](../plan/semver-lock-improvement-plan.md) | SemVer 与 `matum.lock` 改进计划（SL-01～SL-12，含预发布匹配作用域对齐 npm/cargo 与分阶段路线） |
| [plan/macos-hosted-target-plan.md](../plan/macos-hosted-target-plan.md) | macOS 一等宿主目标开发计划（路线 A：Tatum Mach-O + Darwin 运行时；P0～P4 波次与 `MAC-01`～`MAC-14` 切片、可判定验收与风险） |
| [plan/type-system-and-utf8-plan.md](../plan/type-system-and-utf8-plan.md) | Matum 类型系统演进与 UTF-8 / C 字符串支持计划（原生类型不足、Atalanta 零堆 UTF-8 模型、`CStr`/`CString` 兼容与 T0～T4 路线） |
| [plan/memory-model-plan.md](../plan/memory-model-plan.md) | Matum 内存管理、访问与分配模型演进计划与可行性评估（「带着镣铐跳舞」理念、C1/XOR/B1/V1/R1/G1～G3/A1/Arena/N1 全套定案、结合双前端代码的四维评估与三大暗礁、M1～M4 路线图，Draft） |
| [development-status.md](./development-status.md) | 当前实测状态快照与运行数字（**唯一允许写运行数字的地方**，≤24 KB） |
| [plan/milestones.md](../plan/milestones.md) | 项目关键里程碑记录（突破摘要、证据链接与阶段复盘评价） |
| [development-log.md](../development-log.md) | 历史实测与演进归档日志（append-only，从 `status.md` 移出历史记录） |
| [plan/risks.md](../plan/risks.md) | 风险登记册 RISK-01～RISK-18，含可观测触发信号与缓解 |

### 3.3 流程（怎么做）

| 文件 | 内容 |
| --- | --- |
| [process/ai-workflow.md](../process/ai-workflow.md) | 主工作流：权限分级、L0–L3、8 步生命周期、上下文加载矩阵、7 道漂移防线 |
| [process/dev-test-playbook.md](../process/dev-test-playbook.md) | 设计、评审、开发与测试一体化流程手册：四档验证策略、并发测试架构、冷环境自动探测与 PS 5.1/7 兼容红线 |
| [process/environment-reproducibility.md](../process/environment-reproducibility.md) | 跨开发者环境可复现与分发规范：五层防线、`.gitattributes`、`.matum.local.json`、`tools/doctor.py` 与确定性工具优先级 |
| [process/build-environment-requirements.md](../process/build-environment-requirements.md) | **各平台编译环境最低版本要求**（平台×组件矩阵；本次填实 Python ≥3.10，其余行先沿用 09-operations） |
| [process/definition-of-ready.md](../process/definition-of-ready.md) | DoR 九项与分级裁剪，不达标退回 |
| [process/definition-of-done.md](../process/definition-of-done.md) | 任务 / 迭代 / 里程碑三层 DoD 与同步检查表 |
| [process/tdd-policy.md](../process/tdd-policy.md) | 测试先行、断言规则、命令表、豁免判定、失败排查顺序 |
| [process/task-card.md](../process/task-card.md) | 任务卡制度与模板（授权白名单） |
| [process/change-control.md](../process/change-control.md) | 变更来源、决策树、ADR 触发清单、影响面检查、同步顺序 |
| [process/document-versioning.md](../process/document-versioning.md) | 版本规则、状态机、升版 SOP、报错 → 修法对照 |
| [process/session-handoff.md](../process/session-handoff.md) | 会话交接：何时写、模板、开场协议、保留策略 |
| [process/notification-protocol.md](../process/notification-protocol.md) | 提示音信号 N-1～N-6 与平台降级 |
| [process/branching-strategy.md](../process/branching-strategy.md) | 分支命名、单人维护例外、提交粒度、hotfix |

### 3.4 参考与历史设计

| 文件 | 内容 | 地位 |
| --- | --- | --- |
| [getting-started.md](./getting-started.md) | 15 分钟快速上手与 L1/L2 源码地图（镜像：`docs/zh-Hans/getting-started.md`） | 指南 |
| [reference/tri-repo-overview.md](./reference/tri-repo-overview.md) | `tatum → matum → atalanta` 三仓全景与联调顺序（镜像：`docs/zh-Hans/reference/tri-repo-overview.md`） | 参考 |
| [reference/sources.md](../reference/sources.md) | 外部资料出处 S-01～S-08 | 参考 |
| [reference/bootstrap-guide.md](../reference/bootstrap-guide.md) | Matum 自举指南：环境准备、一键自举、手工三阶段步骤与常见问题 | 指南 |
| [reference/toolchain-capabilities.md](../reference/toolchain-capabilities.md) | 工具链与自举能力现状盘点：各工具链/自举路径的保留状态、默认链路与已关闭的 GAS 路径 | 参考 |
| [reference/string_design/README.md](../reference/string_design/README.md) | 系统字符串与 UTF-8 C11 参考原型说明（原 `src/string/string_design/`，仅作参考草图） | 参考 |
| [design/keywords.md](../design/keywords.md) | 语言关键字、字面量、类型与运算符规范 | **语言行为事实源** |
| [design/design.md](../design/design.md) | 语言设计：类型系统、表达式、语句、转换 | **语言行为事实源** |
| [design/philosophy-and-evolution.md](../design/philosophy-and-evolution.md) | Matum 语言设计思想与演进脉络（「带着镣铐跳舞」理念、六大支柱原则、五阶段演进脉络与长期红线，Draft） | 思想与演进 |
| [design/special-syntax.md](../design/special-syntax.md) | 特殊语法速查：属性、标点、字面量、泛型括号、引用/指针类型、内建伪函数、上下文关键字、`extern`、语句级语法，每条绑定 `tests/` 正/负用例 | 速查（派生自源码，以源码为准） |
| [design/architecture.md](../design/architecture.md) | 模块系统、库搜索路径、内部结构与算法 | **模块与内部结构事实源** |
| [design/next-gen-architecture.md](../design/next-gen-architecture.md) | 面向 OS/BIOS/UEFI 的下一代架构选型蓝图（四层正交、`.o/.mtmi`、Block-Argument SSA、显式 ABI） | **Draft（2026-12-15，架构选型蓝图，未替代当前实现）** |
| [design/memory.md](../design/memory.md) | 内存模型与分配策略 | 设计 |
| [design/pointer-and-reference-design.md](./design/pointer-and-reference-design.md) | Pointer/reference draft (dual-track, slices, `unsafe`; mirror: `docs/zh-Hans/design/`) | **Draft** |
| [design/module-design-deprecated.md](../design/module-design-deprecated.md) | Legacy module draft (`require`, superseded by ADR-0016) | **Deprecated** |
| [implementation/compiler-internals.md](../implementation/compiler-internals.md) | Compiler internals (split from `design/architecture.md`) | 实现 |
| [implementation/tac-ir-codegen.md](../implementation/tac-ir-codegen.md) | TAC IR 与代码生成实现说明 | 实现 |
| [implementation/memory-implementation.md](../implementation/memory-implementation.md) | 内存实现细节 | 实现 |

`design/*.html`、`implementation/*.html` 为 ADR-0011 降级的历史副本（`Deprecated`），**不再更新**。[index.html](../index.html) 仅作导航。

## 4. Frontmatter 规范

`docs/**/*.md` 与根 `AGENTS.md` 必须以此开头（`tools/check_docs.py` 强制）：

```yaml
---
title: 文档标题              # 必填，人类可读
doc_id: REQ                  # 必填，全局唯一；ADR 用 adr_id: ADR-0001
version: 0.1                 # 必填，major.minor；实质修改恰好 +0.1
status: Accepted             # 必填；Draft | Accepted | Deprecated（ADR 另有 Proposed | Superseded | Rejected）
owner: funnyddq              # 必填，责任人
last_reviewed: 2026-11-17    # 必填，YYYY-MM-DD，升版时同步更新
source_of_truth: true        # 必填；true = 该类事实的权威出处，false = 派生/参考
---
```

约定：

- `doc_id` 用大写短名且不复用：`CHARTER` `GLOSSARY` `REQ` `TECHSEL` `HLD` `LLD` `TRACE` `SEC` `OPS` `ROADMAP` `STATUS` `RISKS` `SOURCES` `INDEX`，专题文档按文件名取。
- `source_of_truth: true` 的文档才能被 `charter.md` §6 列为事实源；新增这类文档属 L2 变更。
- 版本规则与状态机见 `process/document-versioning.md`；门禁实现在 `tools/doc_version.py`。

## 5. 新增文档的登记流程

1. 判断归属：主干（占空缺编号）/ `adr/` / `plan/` / `process/` / `design/` / `implementation/` / `reference/`。
2. 加 frontmatter，`version: 0.1`，`last_reviewed` 写当天；**所有新增文档默认使用英文作为唯一事实源**（如需中文镜像，置于 `docs/zh-Hans/` 对应相对路径且免升版）。
3. 在**本文件对应表格**里加一行链接（漏了 `check_docs.py` 会报「未登记」）。
4. 若引入新的 ID 类别（如 `GAP-xx`），同步 `tools/check_docs.py` 的校验规则并跑 `--selftest`。
5. 跑 `python tools/check_docs.py` 与 `python tools/doc_version.py --check` 双绿。
6. 在 `.ai/sessions/` 当次交接里写明新增了哪份文档、为什么。

## 6. 未登记区

`docs/requirements/` 为空目录（历史遗留，当前需求全部在 `requirements.md`）。不要往里放文档；若将来启用，先在本文件登记规则。
