---
title: macOS hosted 目标（x86_64 已交付 + arm64 / Apple Silicon 纳入范围）
adr_id: ADR-0054
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0054：macOS hosted 目标（x86_64 已交付 + arm64 / Apple Silicon 纳入范围）

> 状态：`Accepted`（2026-12-27 用户批准 `x86_64`；2027-01-01 v0.3 修订，用户指令将 **macOS `arm64` / Apple Silicon** 纳入支持范围）。实施计划见 [plan/macos-hosted-target-plan.md](../plan/macos-hosted-target-plan.md)；`MAC-01`～`MAC-14`（`x86_64`）已交付；**`arm64` 原生后端目前处于待立项分切片实施状态（`I-07` / `P-04`）**，未落地前不得写成既有能力。

## 2027-01-01 v0.3 修订：纳入 macOS arm64 / Apple Silicon

1. **触发原因**：命中 v0.2 复审触发条件「需要支持 arm64 / Apple Silicon 原生目标」。Apple Silicon（`arm64`）是当前 macOS 主流架构，也是 GitHub Actions 托管 macOS runner（`macos-latest`）的默认架构；老款 Intel `x86_64`（`macos-15-intel`）已出现 Homebrew 警告及瓶包缺失导致的超长安装耗时（实测 run `53111714483` 单步 `brew install` 耗时 31 分 44 秒）。
2. **双架构口径（`I-07` 状态区分）**：
   - **`macOS arm64`（Apple Silicon）**：主流行版本目标，**已批准纳入 ADR 范围、待分切片实施**。在原生 `arm64` 代码生成后端落地前，CI 在 `macos-latest` 上通过 Rosetta 2 执行 `x86_64` Mach-O 产物作为过渡方案。
   - **`macOS x86_64`（Intel）**：**已交付**（`MAC-01`～`MAC-14`），继续保留作为兼容目标，日常验证由本地 Intel Mac 硬件兜底，远程 CI 不再每次 push 双跑 `macos-15-intel`。
3. **架构约束与边界**：
   - 严格保持 `I-02`（`src/ir/` 平台无关，不泄漏 AArch64 / x86_64 指令或寄存器细节）、`I-04`（目标码与链接仍经外部 `tatum` / `tatum-link` 产出；若上游缺少 `arm64` / Mach-O arm64 编码或链接能力，必须通过 `tatum/.ai/inbox/` 交接单协调）、`I-05`（C11 与 L2 双前端同步支持）、`I-06`/`I-08`/`I-10`/`I-12`。
   - `.dylib` 动态链接、`.app` 打包、公证与 Developer ID 签名仍不在本期范围，除非另有 ADR 授权。
4. **后续实施切片前置（待立项开卡）**：
   - 与 `tatum` / `tatum-link` 确认 AArch64（`arm64`）Mach-O 汇编、重定位与链接支持状态；
   - 新增/扩展平台无关后端接口与 Darwin AArch64 ABI（AAPCS64 + Darwin ARM64 系统调用约定 `svc #0x80`、`x16` 系统调用号与 `x0..x7` 传参）；
   - 扩展 `#[cfg(target_arch = "...")]` 谓词集合（纳入 `"aarch64"`）并同步 `docs/03-requirements.md`（FR-20 / FR-37 / NFR-03）、`docs/06-low-level-design.md` 与 `docs/07-traceability.md`；
   - 双前端（C11 与 L2）同步支持后，在 GitHub Actions `macos-latest` 上切为原生 `arm64` Mach-O 全量回归。

## 背景

1. 现有受控文档明确 macOS 不在支持范围：`03-requirements.md` FR-20 写「macOS/Mach-O 不在范围」，NFR-03 写「macOS/Mach-O 未实现」，`09-operations.md` 平台表中 macOS 为「不在 TC-0130 验收范围，尚未验证」。
2. 但开发主机中已有 macOS x86_64：`tools/build.py` / `cmake --build` 可编出 `matumc`，`tatum` / `tatum-link` 兄弟仓有 Mach-O 原生可执行文件，测试框架已迁移为纯 Python（`TC-0182`）并能在 macOS 调度全部套件。
3. 2026-12-27 在 macOS 上实测：依赖/锁/清单/IR SSA/校验和 8 个套件全绿；其余套件失败集中在两类——
   - `CMakeLists.txt` 的非 Windows 分支把 `src/platform/linux/` 编进 macOS 产物，`platform_codegen_target()` 返回 `CODEGEN_GAS`，入口、退出与 I/O 全为 Linux syscall 约定，产物是 ELF64，macOS 无法执行（`Exec format error`）；`compiler_pkg` 还因 `SetEnvironmentVariableA` 等 Win32 surface 垫片缺失在链接阶段失败；
   - 测试夹具按 Windows 写死（COFF64 魔数 `0x8664`、`PUBLIC` 符号、`tatum --syntax=masm -f win64`），另有 `rom8086` 的 Bochs 配置方言、`outpath` 路径诊断、`asm` 内联汇编 Tatum 渲染等真实跨平台缺陷。
4. 可行性已实测：`tatum --syntax=tatum -f macho64` + `tatum-link -e _start` 生成的最小 Mach-O 可执行文件在本机可直接运行并返回预期退出码；`HelloWorld.mtm` 已能编成 Mach-O，但运行被终止，原因是仍走 Linux syscall。
5. 结论：缺的是 matum 的 macOS 平台层、Darwin 运行时与双前端目标支持，不是汇编器/链接器能力（`I-04` 不需要被突破）。

## 约束

- `I-02`：`src/ir/` 保持平台无关；`I-12`：平台相关代码只允许出现在 `src/platform/**` 与 `src/backend/**`。
- `I-04`：目标代码继续经外部 `tatum` / `tatum-link` 生成，不自行写 Mach-O 目标文件。
- `I-05`：双前端一致——C11（`src/`）与 L2 自举前端（`compiler/src/`）必须同步支持，L2 12 模块固定点不能漂移。
- `I-06`/`I-08`/`I-10`：TDD、文档升版与 ADR 先行。
- 红线 11：`tatum` / `tatum-link` 仓库只读；能力缺口只能走对方 `.ai/inbox/` 交接单。
- 不引入第三方依赖（`docs/04-tech-selection.md`）；Windows 基线不得下降；不得以新增跳过或放宽断言换取 macOS 绿灯。
- 首期（v0.2）覆盖 macOS **x86_64**（Darwin，已交付）；**v0.3（2027-01-01）将 macOS arm64 / Apple Silicon 纳入主流行目标范围（待分切片实施）**。动态链接 `dylib`、`.app`、公证与 Developer ID 签名仍不在本期。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A：macOS x86_64 做一等 hosted 目标：新增 `src/platform/macos/`，Tatum 产 Mach-O，后端与运行时补 Darwin 系统调用，双前端与测试夹具按宿主适配 | 在 Mac 上真实开发、编译、运行与全量测试；复用 Tatum 既有 Mach-O 能力；零新依赖；与 Windows/Linux 同构 | 需要平台层、Darwin 运行时、L2 目标与夹具适配，改动面跨模块（L2/L3） | **采纳** |
| B：编译器继续只产 ELF，在 macOS 上通过 Linux 虚拟机/容器/qemu 运行产物 | 平台层改动小，执行类用例能借外部环境变绿 | 编译器仍不支持 macOS；引入外部虚拟化依赖与 CI 复杂度；`compiler_pkg`、`x64_os`、路径与诊断类缺陷仍要改；不能算「在 Mac 上可用」 | 否决：不满足目标，且引入新依赖 |
| C：在 matum 内自写 Mach-O 目标文件写出与链接器 | 不依赖外部工具链 | 直接违反 `I-04`；重复 Tatum 已有能力；范围与风险失控 | 否决：违反不变量且无必要 |
| D：维持现状，文档继续声明 macOS 不支持，Mac 上只做纯文档/依赖类测试 | 零改动、零风险 | 开发主机上约 30 个执行类套件与包构建永久失败，无法在 Mac 交付与回归 | 否决：与「Mac 测试必须全绿」的工程目标冲突 |

## 决策

采纳方案 A。具体边界：

1. **平台范围**：macOS x86_64 进入 hosted 支持平台列表（与 Windows x64、Linux x86_64 并列）；主机为 macOS 时，默认 hosted 目标为 Mach-O。
2. **产物与工具链**：汇编用 `tatum --syntax=tatum`，目标格式 `macho64`；链接用 `tatum-link`，入口沿用 `_start` 约定；可执行文件无扩展名；中间对象沿用构建私有临时目录并在任意退出路径清理（`ADR-0052`）。
3. **平台层**：新增 `src/platform/macos/{platform_macos.c,macos_asm.c,macos_asm.h}` 实现 `platform.h` 全部契约；`CMakeLists.txt` 增加 `elseif(APPLE)` 分支，Linux 路径保持不变。
4. **代码生成与运行时**：扩展 `CodegenTarget`（新增 Darwin 目标或等价的目标描述参数，具体类型由 `MAC-07` 任务卡五要素方案定稿），使入口退出、OS I/O 原语与 `compiler/` 所需 Win32 surface 兼容垫片按目标选择 Darwin 实现（Darwin 系统调用号 `0x2000000 + 类号`，出错进位标志与 errno 语义）；新增 `src/lib/stdio_darwin.mtm` 并由 `platform_stdio_file()` 返回；`src/ir/` 不感知任何平台差异；Windows `CODEGEN_MASM` 与 Linux `CODEGEN_GAS` 输出不变。
5. **CLI 与目标拼写**：首期不新增 CLI `--target` 值——hosted 目标由宿主构建决定（macOS 构建产出 Mach-O，Windows/Linux 维持既有产物）；L2 既有 `--target=linux-x64` 等显式目标拼写与语义不变；跨宿主交叉编译（如 macOS 上显式设 Linux 目标）留待后续 ADR。
6. **双前端**：`compiler/src/main.mtm` 与 `codegen_x64.mtm` 增加按宿主选择 Darwin 目标的分支；L2 12 模块固定点与 `tools/verify.py --bootstrap` 在 macOS 上必须全绿。
7. **测试契约**：测试运行器/夹具引入宿主能力描述（`host_os`、`object_format`、`asm_syntax`、`obj_ext`、`exe_ext`、入口符号、Bochs 配置方言），断言按宿主选目标格式但保持原判定强度；禁止新增 `skip`；新增 Mach-O 冒烟用例；CI 增加 macOS x86_64 job。
8. **文档**：`03-requirements.md`（FR-20 / NFR-03 增加 macOS x86_64 hosted 目标口径，移去「不在范围」）、`01-charter.md` 范围/Non-goals、`04-tech-selection.md`、`06-low-level-design.md`（平台契约、入口与系统调用抽象）、`09-operations.md` 支持矩阵与已知坑、`07-traceability.md`、`plan/status.md`、`plan/risks.md` 同步升版。

## 理由

- 方案 A 直接满足「在 macOS 上编译、运行、全量测试真实通过」的目标，且每一步都建立在现有能力上：`tatum` / `tatum-link` 已能产出可运行的 Mach-O（实测最小程序返回码正确），`HelloWorld` 已能生成可被 `tatum` 接受的汇编，缺口仅为平台层复用错误与 Linux syscall 约定。
- 方案 B 只是让「执行类失败」看起来消失，编译器本身仍不能生成 macOS 产物，且把依赖从「零第三方」推向外部虚拟化；`compiler_pkg` 的编译失败（`SetEnvironmentVariableA` 等垫片）也解决不了。
- 方案 C 违反 `I-04`，且把 Tatum 已有能力重写一遍，风险与工期都不成比例。
- 方案 D 与工程目标冲突：macOS 主机上约 30 个执行类套件与 `compiler_pkg` 永久红，无法承担日常回归。
- 结论可证伪：若完成 `MAC-01`～`MAC-14` 后 macOS 上 `python3 tools/test.py` 仍不能 0 失败，或 `tools/verify.py --bootstrap` 无法 `VERIFY OK`，则本决策需要复审（见下）。

## 后果

- **正面**：macOS 主机成为可验证、可交付的一等开发与测试平台；平台层新增一个与 Windows/Linux 同构的实现；测试夹具从「Windows 假设」升级为宿主能力驱动，为后续平台扩展铺路。
- **负面**：新增一套 Darwin 系统调用/入口/垫片实现需要长期维护；`backend_gas.c`/`x64_ir.c` 的 Linux 硬编码序列需要收敛，过程中有波及 Windows/Linux 产物的回归风险；L2 前端与固定点需同步改动，工期长于纯测试适配。
- **中性 / 后续义务**：macOS 支持面需写入 `01-charter.md` / `03-requirements.md`（FR-20、NFR-03）/ `09-operations.md`；新增风险条目入 `plan/risks.md`；`MAC-01`～`MAC-14`（计划见 `docs/plan/macos-hosted-target-plan.md`）逐一开任务卡实施并同步追踪矩阵；如 Tatum 在 Mach-O 上缺能力（如 ad-hoc 签名/重定位），只能走 `tatum/.ai/inbox/` 交接单。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 不改变管线方向，新增平台层只在末端 |
| I-02 | 是 | 必须守住：`src/ir/` 不出现寄存器名、汇编方言或目标格式；目标差异只放 `src/backend/**` 与 `src/platform/**` |
| I-03 | 否 | 语义仍只在 AST/IR 生成阶段完成 |
| I-04 | 是 | 仍由 `tatum` / `tatum-link` 生成目标码，不自行写 Mach-O |
| I-05 | 是 | 双前端同步实现，L2 固定点在 macOS 复验 |
| I-06 | 是 | 新行为需正/负/边界用例，不降断言强度、不加 skip |
| I-07 | 是 | 同步 FR-20/NFR-03 等文档，未实现项不得写成既有能力 |
| I-08 | 是 | 受控文档正文改动逐篇 +0.1 并同批提交 |
| I-09 | 否 | 不涉及生成物作为事实源 |
| I-10 | 是 | 本 ADR 即该 L2/L3 变更的授权记录，需 `Accepted` 后方可改实现 |
| I-11 | 是 | 追踪矩阵补齐 macOS 目标相关映射 |
| I-12 | 是 | 平台相关代码只落在 `src/platform/**` 与 `src/backend/**`，不扩散到驱动或 IR |

## 复审触发条件

- 首次在 macOS 上执行 `python3 tools/test.py --compiler build/debug/matumc` 出现任何失败且回归到 `MAC-07`/`MAC-11` 范围外无法归因；
- `tools/verify.py --bootstrap` 在 macOS 上连续两次固定点不一致（12 模块 SHA-256 漂移）；
- 需要新增动态链接 `.dylib`、`.app`、公证或 Developer ID 签名（`arm64 / Apple Silicon` 触发条件已由 2027-01-01 v0.3 修订受理）；
- Tatum 升级导致 `macho64` 目标、入口符号或链接参数行为变化，影响本 ADR 决策 2/4；
- 发现平台差异被迫泄漏进 `src/ir/` 或驱动层（`I-02`/`I-12` 不变量被破坏）。

## 关联

- 需求：FR-20、FR-21、FR-13、FR-25、NFR-03
- 文档：`docs/plan/macos-hosted-target-plan.md`（执行计划）、`03-requirements.md`、`04-tech-selection.md`、`05-high-level-design.md`、`06-low-level-design.md`、`07-traceability.md`、`09-operations.md`、`plan/status.md`、`plan/risks.md`
- 追踪矩阵：FR-20 / NFR-03 / FR-21 对应行已随 `MAC-01`（`TC-0184`）同步
