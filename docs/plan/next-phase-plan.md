---
title: Matum 下一阶段开发计划（AI 接手执行手册）
doc_id: NEXT_PHASE_PLAN
version: 0.18
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-29
source_of_truth: false
---

# Matum 下一阶段开发计划（AI 接手执行手册）

本文件面向后续接手开发的 AI 与人类协作者，将 Matum 在 `master` 基线 `645a193`（2026-12-26）之后的研发工作拆解为 **4 个波次、15 个可执行切片（`NP-01`～`NP-15`）**，并给出前置条件、改动范围、可判定验收标准与交接 SOP。

> 定位：`source_of_truth: false`（派生执行计划）。阶段与门禁唯一权威出处为 [plan/roadmap.md](./roadmap.md)，实测运行数字以 [plan/status.md](./status.md) 为准，缺陷以 [.ai/bug-log.md](../../.ai/bug-log.md) 为准。本文**不写**会过期的用例数快照。

---

## 1. 接手必读红线（违反即任务失败）

开工前必须先读 [AGENTS.md](../../AGENTS.md) 与 [01-charter.md](../01-charter.md)，严格遵守以下约束：

1. **红线与不变量（`I-01`～`I-12`）**：
   - `src/ir/` 严禁出现任何平台寄存器名、汇编助记符或目标文件格式（`I-02`）；
   - 语义解析与类型检查只在前端/IR 生成阶段完成一次（`I-03`）；
   - **双前端一致（`I-05`）**：凡涉及语言语法、语义、类型布局、内建原语或 `--target=x64-freestanding` 行为的切片，C11 前端（`src/`）与 L2 自举前端（`compiler/src/`）必须同步实现，且 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致；
   - **L2 自举护栏**（[06-low-level-design.md](../06-low-level-design.md) §12）：写入全局状态（如 `diag`）的字节切片必须值拷贝；共享表新增枚举值/标志位必须全仓 `grep` 全部读取点并显式过滤；跨模块模板查找必须带可见性谓词；改 `compiler/src/*.mtm` 后必跑 L2 自举与全量 L2 测试。
2. **ADR 先行（`I-10`）**：凡标注「需先开 ADR」或属 L2/L3 契约变更的切片，必须先写 ADR 并获用户批准（`Accepted`）后再改源码；已 `Accepted` 的 ADR 可直接按切片开卡实施。
3. **不扩大范围**：每次只做一个切片，开独立任务卡 `.ai/task-cards/TC-XXXX-*.md` 并严格遵守卡内白名单；顺手发现的旧问题只登记到 `.ai/bug-log.md`，不当场顺手改。
4. **TDD 与真实取证**：先写会红的用例，再实现转绿；禁止删用例、弱化断言、伪造数字；未运行的平台或用例必须显式声明为未验证面。
5. **版本控制与跨仓边界**：未经用户明确许可不得执行 `git commit` / `git push` / 建分支；外部仓库（`tatum`、`atalanta` 等）只读，跨仓需求只在对方 `.ai/inbox/` 新建交接单。

---

## 2. 接手起点状态（截至 2026-12-26，`master` @ `645a193`）

### 2.1 已就绪基线
- **OS / 裸机核心能力**：`--target=x64-freestanding`、`--no-runtime`、`#[naked]`/`#[interrupt]`、`volatile_*`、原子与屏障内建、受限函数指针、`#[packed]`/`#[align(N)]` 与存储地址对齐（`ADR-0049` / `TC-0161`）、`extern let` S1+S4 双前端（`ADR-0047` / `TC-0162`）。
- **类型、泛型与三层标准库**：单态化泛型、`Allocator` trait、`core`/`alloc`/`std` 三层与 freestanding 分层门禁、`Result(T,E)` + `match` + `?`（含聚合负载 `ADR-0048` / `TC-0153`）、`core::Option(T)` + 泛型 `Slice(T)`（`TC-0160`）。
- **UTF-8 与 C 字符串生态**：`core.memory` 零堆 UTF-8 原语集与 `str_slice_checked`（`TC-0152`/`TC-0154`）、零堆 `CStr` 双向转换与 `alloc.buffer` `CString`（`TC-0155`）。
- **包管理与路径安全**：`matum.toml`/`matum.lock`、`--resolve`/`--fetch`/`--verify-lock`/`--update-lock`/`--locked`/`--frozen` 全链闭环；`SL-01`～`SL-07`、`SL-09`～`SL-12` 已落地（`TC-0142`～`TC-0144`）；路径静默截断（`BUG-046`～`051`）已治理（`TC-0145`～`TC-0151`）。
- **缺陷台账**：`.ai/bug-log.md` 当前 `Open` 为 0（全部已修复：`BUG-073` 已由 `TC-0176` 修复；`BUG-072` 已由 `TC-0175` 修复；`BUG-071` 已由 `TC-0174` 修复；`BUG-070` 已由 `TC-0173` 修复；最新已收口至 `BUG-073`）。

### 2.2 当前在途与待清账项
1. **`TC-0164`（`i128`/`u128`）已闭环（2026-12-26，`SESSION-20261226-40`）**：`ADR-0050` 已 `Accepted`；slice 1（关键字与类型注册）、**S2 最小闭环**（`SESSION-20261226-39`）与 **S3 全切片**（S3a 算术/位运算/移位/一元负；S3b 全局、数组与指针解引用；S3c Win64/SysV 函数传参返回）已在 C11（`src/` + IR + x64）与 L2 自举前端（`compiler/src/`）双前端锁步落地；8086-rom 显式拒绝；`tests/datatypes/integer/test_i128_s2*.mtm`、`test_i128_s3_arith.mtm`、`test_i128_s3_mem.mtm`、`test_i128_s3_abi.mtm` 与 `tests/rom8086/reject_i128.mtm` 双前端通过。验证：C11 全量 **716/716 PASS**、L2 全量 **528/528 PASS**、L2 12 模块固定点一致（`VERIFY OK`）。**注**：本机 Windows 宿主仅运行 Win64 MASM 路径；C11 SysV `i128`/`u128` 传参返回代码已按 §3 契约实现，但未在 Linux 宿主运行验证。工作区改动待提交。
2. **待消费跨仓回执**：`.ai/inbox/TATUM-BUG064-coff64-long-symbol-name-fixed.md` 通知 `tatum@6522c142` 已修复 COFF64 长符号名编码，`tests/extern_let/` 需切回 `tatum` 路径复验并清理回执。
3. **L2 唯一非驱动层失败**：L2 全量测试中除驱动层 CLI 缺口外，仍存在 1 条既有失败 `allocator/test_alloc_layer_vec`。
4. **2 处小文档状态不同步**：`docs/adr/README.md` 与 `docs/00-index.md` 中 `ADR-0050` 仍标 `Proposed`（正文已 `Accepted`）；`docs/plan/semver-lock-improvement-plan.md` §5 仍列 `BUG-046 Open`（已由 `TC-0145` 修复）。
5. **NP-04 已闭环（2026-12-26，TC-0168）**：`extern let immut` 与 `#[linker_symbol]` 双前端落地，C11 与 L2 `extern_let` 均 23/23，L2 12 模块固定点一致；真实 ELF 链接脚本场景仍待 Linux 宿主复验。
6. **NP-05 已闭环（2026-12-27，TC-0172）**：`panic` 内建与 `#[panic_handler]` 双前端落地，`tests/panic` 双前端全绿，L2 12 模块固定点一致（实测数字见 [plan/status.md](./status.md)）；Linux 目标路径与 Atalanta 终止序列待对应宿主复验。遗留的 `BUG-070`（C11 manifest 多单元包下跨单元的处理器不可见）已由 `TC-0173` 修复。
7. **`BUG-071` 已闭环（2026-12-27，TC-0174，`ADR-0052`）**：中间汇编改由平台层写入本次构建的临时工作目录并在任何退出路径清理，默认编译与 `-o` 均不再在源文件旁留下 `<输入>.asm`（实测见 [plan/status.md](./status.md)）。实测新发现 `BUG-073`：L2 驱动在 `--target=x64-freestanding` / `--target=8086-rom` 的 `-o` 模式下仍从输入路径派生并写出过渡 `.asm`，与 `ADR-0052` 决策 5「两前端一致」不符；本卡禁止改 L2 前端，只登记待开卡。
8. **`BUG-072` 已闭环（2026-12-27，TC-0175）**：`tests/compiler_pkg/test.ps1` 两处固定点检查不再对已不存在的 `<exe>_<i>.asm` 取哈希，改为比较 stage2 / stage3 可执行文件的 SHA-256，先判文件存在再判哈希非空与相等；失败注入（不同文件、缺失文件）均判失败，`compiler_pkg` 20/20 与 `verify.py --bootstrap` 全绿。
9. **`BUG-073` 已闭环（2026-12-27，TC-0176，`ADR-0052`）**：L2 驱动 `compiler/src/main.mtm` 的 `target_8086` 与 `g_target_freestanding` 在 `-o` 且无显式 `-c` 时把过渡汇编写入既有进程私有工作目录 `g_tmp_work_dir`（`cleanup_tmp_work_dir` 退出即删），源目录不再出现 `prog.asm`；`l2_tmp_isolation` 两条用例放开为双前端（C11 11/11、L2 8/8），L2 固定点一致与全量 562/562 通过。

---

## 3. 波次总览与依赖关系

```mermaid
flowchart TD
    subgraph W1["Wave 1: 清账与在途收口"]
        NP01["NP-01: BUG-064 回执与文档同步"]
        NP02["NP-02: 完成 TC-0164 i128/u128"]
        NP03["NP-03: 修复 L2 test_alloc_layer_vec"]
    end

    subgraph W2["Wave 2: Atalanta 内核与系统编程实用化"]
        NP04["NP-04: extern let S2 只读/链接脚本符号"]
        NP05["NP-05: panic 与 panic_handler"]
        NP06["NP-06: ABI 与 section/export_name"]
        NP07["NP-07: --target=uefi 落地"]
        NP08["NP-08: SL-08 预发布作用域对齐"]
    end

    subgraph W3["Wave 3: 突破编译器架构天花板"]
        NP09["NP-09: TypeId 类型表重构 (T3a)"]
        NP10["NP-10: 零堆 str 与独立 rune (T3b)"]
        NP11["NP-11: SSA lowering + 优化 + 寄存器分配"]
        NP12["NP-12: C4 局部逃逸分析"]
    end

    subgraph W4["Wave 4: 跨平台全量验证与自举收口"]
        NP13["NP-13: Linux 全量语言测试套件"]
        NP14["NP-14: T4 语言完整度收尾"]
        NP15["NP-15: L2 驱动层边界与 Bootstrap 全绿"]
    end

    NP01 --> NP04
    NP02 --> NP09
    NP03 --> NP15
    NP06 --> NP07
    NP09 --> NP10
    NP09 --> NP14
    NP11 --> NP13
```

---

## 4. 详细可执行切片清单

### Wave 1：清账与在途收口（最高优先级，立即执行）

> 目标：在开启新特性前，把已开未闭环的工作、跨仓回执和唯一语言侧 L2 失败全部清零。

| 切片 | 主题 | 级别与 ADR 前置 | 范围与核心实现要点 | 可判定验收标准 |
| --- | --- | --- | --- | --- |
| **NP-01** | 消费 `BUG-064` 回执 + 修正文档状态漂移 | **L1**（无新 ADR，直接开工） | ① 确认本地 `tatum` 已更新到含 `6522c142` 的版本；将 `tests/extern_let/` 的汇编步骤从临时 `ml64` 切回 `tatum --syntax=masm -f win64` 并跑通链接与运行；② 删除 `.ai/inbox/TATUM-BUG064-coff64-long-symbol-name-fixed.md`；③ 同步修正 `docs/adr/README.md`、`docs/00-index.md`（`ADR-0050` → `Accepted`）与 `docs/plan/semver-lock-improvement-plan.md` §5（`BUG-046` → `Fixed`）并按版本锁升版。 | ① `.\test.ps1 -Category extern_let -NoReport` C11 与 L2 双前端全绿且日志确认经 `tatum` 汇编；② inbox 回执已删除；③ `.\verify.ps1` 全绿（`doc_version`/`check_docs`/`docs_site` 0 error）。 |
| **NP-02** | 完成 `TC-0164`（`i128` / `u128` 剩余切片）——**已完成（2026-12-26，C11 716/716；L2 528/528；固定点一致）** | **L3**（`ADR-0050` 已 `Accepted`，续接 `.ai/task-cards/TC-0164-i128-u128.md`） | 按子切片增量推进，每步保持可编译：<br>• **S2（C11 前端 + IR）**：字面量 `i128`/`u128` 后缀、类型检查、隐式/显式 `cast`、IR 双 64 位（low/high）表示与运算/比较/位运算降级（`src/ir/` 禁泄漏寄存器名）；<br>• **S3（x86-64 后端 + ABI）**：`adc`/`sbb`/128 位乘除余/移位发射、Win64 与 SysV ABI 传参/返回、8086-rom 显式拒绝诊断；<br>• **S4（L2 锁步对齐）**：`compiler/src/` 同步支持 `i128`/`u128` 解析、布局、代码生成与 8086-rom 拒绝。 | ① `tests/datatypes/` 新增双前端 `i128`/`u128` 正/边/负用例（覆盖极值、加减乘除余、位移、有/无符号比较、与 `i64`/`u64` 转换、函数传参/返回、8086 拒绝）；② `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode all` L1/L2 固定点一致；③ `.\verify.ps1` 全绿、L2 全量无新增失败。 |
| **NP-03** | 清零 L2 唯一非驱动层失败 `allocator/test_alloc_layer_vec` | **L1/L2**（无新 ADR，直接开工） | 定位 `bootstrap\l2_stage3.exe` 编译运行 `tests/allocator/test_alloc_layer_vec.mtm` 的根因（重点核查泛型单态化、结构体布局/方法调用、指针步长与对齐）；修复 `compiler/src/` 缺陷并按 `LLD` §12 核查全仓同类模式，不弱化用例断言。 | ① `.\test.ps1 -Category allocator -Compiler bootstrap\l2_stage3.exe -NoReport` 全绿；② L2 12 模块固定点一致；③ L2 全量失败集合较基线减少该条且新增 0；④ `.\verify.ps1` 全绿。 |

---

### Wave 2：Atalanta 内核与系统编程实用化

> 目标：直接消除 Atalanta OS 内核与现代启动（UEFI）在语言、ABI 与链接脚本边界上的阻塞。

| 切片 | 主题 | 级别与 ADR 前置 | 范围与核心实现要点 | 可判定验收标准 |
| --- | --- | --- | --- | --- |
| **NP-04** | `extern let` S2：只读外部符号与链接脚本纯地址符号 —— **已完成（2026-12-26，TC-0168，C11/L2 双前端 `extern_let` 23/23；实测数字见 `plan/status.md`）** | **L2**（[ADR-0047](../adr/0047-extern-data-and-linker-symbols.md) 已 `Accepted`） | 落地 ADR-0047 S2（2026-12-26 用户裁定语法）：`extern let immut name: Type;`（只读，静态禁止写入含经 `address()` 别名写透）与 `#[linker_symbol] extern let name: Type;`（纯地址符号，静态禁止直接读写符号值，只允许 `address()`）；C11 与 L2 双前端同步。 | `tests/extern_let/` 新增只读写入报错负例、纯地址符号真实链接与地址差值断言正例；双前端一致，L2 固定点一致，`python tools/verify.py --bootstrap` 全绿。 |
| **NP-05** | `panic` 与 `#[panic_handler]`（B1 收口）—— **已完成（2026-12-27，TC-0172；实测数字见 `plan/status.md`）** | **L2**（[ADR-0051](../adr/0051-panic-and-panic-handler.md) 已 `Accepted`，2026-12-26 用户批准） | 落地 ADR-0051：`panic(msg: String)` 编译器内建与 `#[panic_handler] unsafe function <name>(msg: String): void` 契约（全程序至多一个）；hosted 默认向 stderr 打印 `panic: <msg>` 并以退出码 101 终止，用户处理器优先；freestanding 下用到 `panic` 时必须有且仅有一个处理器（缺失或重复报编译期诊断）；8086-rom 显式拒绝；C11 与 L2 双前端同步。 | `tests/panic/` 覆盖 hosted 默认行为、用户处理器优先、跨模块处理器、属性与签名负例、freestanding 缺处理器与终止序列、8086-rom 拒绝（双前端）；L2 固定点一致，`python tools/verify.py --bootstrap` 全绿。遗留的 `BUG-070`（manifest 多单元包跨单元处理器可见性）已由 `TC-0173` 修复。 |
| **NP-06** | ABI 与节区控制：`#[section]`、`#[export_name]`、`extern "<abi>"`（B2）—— **已完成（2026-12-27）：S1 TC-0177、S2 TC-0178（C11）、S3 TC-0179（L2 同步）；实测数字见 `plan/status.md`** | **L2/L3**（[ADR-0053](../adr/0053-abi-boundary-and-section-control.md) 已 `Accepted`，2026-12-27 用户批准；决策 11 登记 L2 默认 ABI=Win64 偏差） | S1（TC-0177 已落地双前端）：`#[section("NAME")]` 与 `#[export_name("SYM")]` 及全部语义校验与 8086-rom 拒绝；S2（TC-0178 已落地 C11）：`extern "C"` / `"win64"` / `"sysv64"` / `"efiapi"` 声明/定义、`BackendAbi` 方言与调用约定两维拆分、跨 ABI 直接调用与寄存器保护、非默认 ABI 取址拒绝、冲突 ABI 与 8086 拒绝；S3（TC-0179 已落地 L2 同步）：L2 语法/语义/双 ABI 代码生成/取址拒绝，放开 S2 用例的 L2 跳过；L2 Linux 原生 SysV 默认（含运行时）另立切片。 | `tests/abi/` 双前端 **43/43**（S1 24/24 保持；S3 后 C11 与 L2 均 43/43，`python tools/verify.py --bootstrap` 全绿；Linux/GCC 互操作夹具写入并在 Windows 宿主跳过登记未验证面）；L2 全量 **605/605**、L2 12 模块固定点一致；L2 默认 ABI=Win64 偏差登记于 ADR-0053 决策 11。 |
| **NP-07** | `--target=uefi` 目标落地（C3） | **L2/L3**（[ADR-0031](../adr/0031-uefi-target.md) 已 `Accepted`，依赖 `NP-06` 的 `efiapi` 或先对齐 Microsoft x64 约定） | 实现 `--target=uefi` 编译与链接流水线：采用 Microsoft x64 ABI、无宿主 CRT/kernel32、入口 `EfiMain(handle, system_table)`、经 `tatum` + 链接器产出 PE32+ `.efi`（Subsystem = EFI_APPLICATION）；若 `tatum-link` 缺 UEFI 子系统标志则先发跨仓交接单到 `tatum/.ai/inbox/`。 | 新增 `tests/uefi/`：校验产出 `.efi` 的 PE32+ 头（Machine=AMD64、Subsystem=10、入口符号、无 kernel32 导入）与非法的宿主库导入拒绝；`.\verify.ps1` 全绿。 |
| **NP-08** | `SL-08`：SemVer 预发布匹配作用域对齐 npm/cargo（可并行）—— **已完成（2026-12-29，TC-0235；ADR-0042 0.4 D2.1，`resolve`/`depspec`/`depverify` 107/107）** | **L2**（须先修订 [ADR-0042](../adr/0042-version-solving-semver-range.md) 并获用户批准） | 按 [semver-lock-improvement-plan.md](./semver-lock-improvement-plan.md) §3 精确规则修改 `src/semver.c` 的 `semver_range_matches`：预发布候选仅在同分句存在同 `(M, m, p)` 预发布比较符时匹配；同步更新文档与测试。 | `>=1.2.3-alpha.1,<2.0.0` 匹配 `1.2.3-alpha.2`/`1.2.3-beta.1`/`1.2.3`，拒绝 `1.2.4-alpha.1`/`1.9.0-beta.1`；多 `||` 分句按分句独立判定；`.\verify.ps1` 全绿。 |

---

### Wave 3：突破编译器架构天花板（核心专项）

> 目标：解决制约大型内核工程与长期演进的三大底层瓶颈——32 位类型位掩码、无优化栈槽后端、引用逃逸检查。

| 切片 | 主题 | 级别与 ADR 前置 | 范围与核心实现要点 | 可判定验收标准 |
| --- | --- | --- | --- | --- |
| **NP-09** | 类型系统重构：interned `TypeId` + `TypeDesc`（T3a） | **L3**（需先开 ADR 并获用户批准） | 将 `src/ast.h` 的 32 位位掩码 `VarType` 与旁路 `char *struct_name` 替换为类型池 `TypeTable` + `TypeId`（支持任意嵌套指针、引用、数组、结构体/枚举身份与无上限函数指针签名）；严格保持对外语言语义与现有 ABI 零回归。 | ① 全量 `.\verify.ps1` 零回归通过；② 新增 `tests/limits/` 覆盖 >256 种不同函数指针签名与深层嵌套复合类型；③ L1/L2 固定点一致。 |
| **NP-10** | 零堆不可变 `str` 与独立 Unicode 标量 `rune`（T3b） | **L3**（依赖 `NP-09`，需先开 ADR 并获用户批准） | 在 `TypeId` 基础上拆分零堆不可变 UTF-8 切片 `str` 与拥有型 `String`（保留 ADR-0008 过渡兼容），引入 4 字节 Unicode 标量 `rune`（脱离 `i8`/`char`），允许字符串字面量在 `--target=x64-freestanding` 中零堆作为 `str` 使用；双前端同步。 | 新增 `str`/`rune` 类型、字面量、与 `core.memory` 互操作、非法隐式转换（`rune`↔`i8`、`str`↔`CStr`）负例与 freestanding 零堆守卫；L2 固定点一致，`.\verify.ps1` 全绿。 |
| **NP-11** | SSA IR 实用化与优化管线（C1） | **L3**（[ADR-0029](../adr/0029-block-argument-ssa-ir.md) 已 `Accepted`，须按 3 个子卡推进） | • **S1（SSA 校验器 + Lowering）**：补齐剩余语句 SSA 发射、结构合法性校验器、SSA → 线性 IR/后端 lowering，双轨对比全量用例等价；<br>• **S2（基础优化遍）**：常量折叠、死代码消除（DCE）、轻量函数内联（受控开关 `-O0`/`-O1`），严格遵守 `volatile`/`atomic`/`asm` 副作用屏障；<br>• **S3（寄存器分配）**：基于活跃区间的线性扫描寄存器分配，替代纯栈槽落位。 | ① 每个子切片下全量测试 0 回归、确定性逐字节一致；② 新增优化正确性与 `volatile`/`atomic` 不被误删守卫用例；③ 记录优化前后的栈帧大小/指令数实测对比进 `status.md`。 |
| **NP-12** | `C4` 局部逃逸分析 —— **已完成（2026-12-27，TC-0181；实测数字见 `plan/status.md`）** | **L2**（[ADR-0032](../adr/0032-unsafe-boundary.md) 已 `Accepted`） | 在语义检查阶段识别并拒绝「返回局部栈变量的 `ref(T)`/`mut ref(T)` 或非 unsafe 逃逸」等明显悬空引用模式，不引入复杂生命周期标注；双前端同步。 | `tests/refs/` 新增返回局部引用、经条件分支/结构体字段返回局部引用等 `compile_error` 负例与合法参数/全局借用正例；L2 固定点一致，`.\verify.ps1` 全绿。 |

---

### Wave 4：跨平台全量验证、语言完整度与自举分界

> 目标：补齐 Linux 全量验证面、收尾核心语言类型，并确立 L2 自举编译器的长期演进边界。

| 切片 | 主题 | 级别与 ADR 前置 | 范围与核心实现要点 | 可判定验收标准 |
| --- | --- | --- | --- | --- |
| **NP-13** | Linux 全量语言测试套件打通（关闭 `RISK-02`） | **L2**（无新 ADR，直接开工） | 在 Linux 环境（如远端 Ubuntu）提供跨平台测试执行入口（Python 驱动或跨平台 runner），跑通所有非 Windows 专属语言/模块/泛型/freestanding 套件，修复暴露出的 SysV ABI 或路径差异，并把实测基线写入 `docs/plan/status.md`。 | Linux 上全量可运行套件退出码 0，Windows 专属用例显式标记跳过理由；更新 `docs/plan/risks.md` 中 `RISK-02` 状态。 |
| **NP-14** | `T4` 语言完整度收尾 | **L2/L3**（每项独立开 ADR 获批后推进） | 按需逐项落地 [type-system-and-utf8-plan.md](./type-system-and-utf8-plan.md) `T4`：单元 `()`、元组 `(A, B)`、`never` `!`、原生非标签 `union`、`#[cfg(target_arch/target_env)]`、`Range(T)`。 | 每项独立 ADR + 任务卡 + 正/边/负用例 + 双前端一致 + 固定点不变。  **进展（2026-12-29）**：其中条件编译子项已由 ADR-0056（Accepted）单独立项并落地（路线图 `T-23`、实施卡 `TC-0214` 完成，v1 仅顶层声明与导入静态剔除），谓词集合以 ADR-0056 决策 2 为准。 |
| **NP-15** | L2 驱动层边界定案与 `verify.ps1 -Bootstrap` 全绿 | **L2**（需架构决策 ADR 获批） | 明确二选一架构边界：① L2 补齐 `outpath`/`libpath`/`manifest`/`lockfile`/`registry`/`freestanding` 驱动层选项；或 ② 将包管理拆分为独立 CLI 工具，L2 专注编译器核心并调整套件归属。落地后消除剩余 41 条 L2 驱动层失败。 | `.\verify.ps1 -Bootstrap` 退出码 0，无既有失败豁免列表，确立放弃 C11 stage0、独立演进 L2 的客观达标条件。 |

---

## 5. AI 协作者标准执行 SOP

接手任一切片时，必须按以下 8 步闭环执行：

1. **选片与读上下文**：从 Wave 1 起按依赖顺序选取一个未完成切片；阅读对应 ADR、[06-low-level-design.md](../06-low-level-design.md) 与目标模块源码。
2. **核查 ADR 状态**：若切片标注「需先开 ADR」或属 L2/L3 未批契约，**先写 ADR 并停下来请用户批准**，禁止跳过审批直接改代码。
3. **建任务卡（L2/L3 必需）**：按 [process/task-card.md](../process/task-card.md) 新建 `.ai/task-cards/TC-XXXX-<slug>.md`，明确白名单文件与可判定验收标准。
4. **确认改前基线**：先跑目标套件，记录改前通过/失败基线。
5. **TDD 红 → 绿实现**：先写会失败的测试用例（覆盖正常、边界、错误三路径），确认红阶段失败原因符合预期，再实现代码转绿；双前端切片须同步改 `src/` 与 `compiler/src/`。
6. **分层验证与一键收口**（详见 [process/dev-test-playbook.md](../process/dev-test-playbook.md)）：
   ```powershell
   # 迭代中快速反馈（二选一）：
   .\test.ps1 -Category <suite> -NoReport
   .\verify.ps1 -Fast

   # 任务收口（单卡只需跑一次，冷环境自动探测 MSVC/tatum/matumc，勿重复全量跑）：
   .\verify.ps1              # 仅改 C11 / 工具链 / 测试脚本
   .\verify.ps1 -Bootstrap   # 改动 compiler/src/ 或双前端语言特性（含 L2 固定点 + L2 全量 0 Failed）
   .\verify.ps1 -DocsOnly    # 仅改文档
   ```
   - 必须以退出码 `0`（0 Failed）为准，不以「看到 PASS」替代判定。
7. **文档与台账同步**：
   - 更新受控文档正文时同步 `version` +0.1（`python tools/doc_version.py --bump <files>`）；
   - 将本次实测数字与时间记入 [plan/status.md](./status.md)；
   - 顺手发现但未修的旧问题记入 `.ai/bug-log.md`；
   - 在 `.ai/sessions/SESSION-YYYYMMDD-XX.md` 写明本次改动、实测证据与下一步接手点。
8. **汇报并等待提交授权**：发提示音（`python tools/notify.py --type done`），向用户提供改动清单、实测命令输出、剩余风险与未验证面，**获用户明确许可后再执行 `git commit`**。

---

## 6. 关联文档

- 上位路线图与状态：[plan/roadmap.md](./roadmap.md)、[plan/status.md](./status.md)、[plan/risks.md](./risks.md)
- 专项计划：[plan/type-system-and-utf8-plan.md](./type-system-and-utf8-plan.md)、[plan/semver-lock-improvement-plan.md](./semver-lock-improvement-plan.md)、[plan/os-language-plan.md](./os-language-plan.md)、[plan/os-kernel-plan.md](./os-kernel-plan.md)
- 关键 ADR：[ADR-0029](../adr/0029-block-argument-ssa-ir.md)、[ADR-0031](../adr/0031-uefi-target.md)、[ADR-0032](../adr/0032-unsafe-boundary.md)、[ADR-0042](../adr/0042-version-solving-semver-range.md)、[ADR-0047](../adr/0047-extern-data-and-linker-symbols.md)、[ADR-0049](../adr/0049-packed-align-and-default-layout.md)、[ADR-0050](../adr/0050-i128-u128.md)
