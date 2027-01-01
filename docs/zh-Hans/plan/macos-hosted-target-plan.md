---
title: macOS 一等宿主目标开发计划（路线 A）
doc_id: MACOS_HOSTED_PLAN
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# macOS 一等宿主目标开发计划（路线 A）

本文件把 2026-12-27 对 macOS 宿主实测失败的归因与「路线 A：macOS 成为一等 hosted 目标（Tatum Mach-O + Darwin 运行时）」落成可执行计划，供后续逐切片开卡（任务卡编号自 `TC-0183` 起顺延，前置决策为 `ADR-0054`）。

> 定位：`source_of_truth: false`（派生执行计划）。阶段与门禁权威出处为 [plan/roadmap.md](./roadmap.md)，平台支持矩阵以 [operations.md](../../operations.md) 与 [charter.md](../../charter.md) 为准，实测数字以 [development-status.md](../../development-status.md) 为准，缺陷以 [tracking/bug-log.md](../../../tracking/bug-log.md) 为准。本文不写会过期的用例通过数。
>
> 本文获批为路线 A 的执行计划；但「macOS 纳入正式支持平台」「新增 Darwin 后端目标/目标文件格式」属于 L2/L3 范围与公开契约变更，**必须先有 `Accepted` 状态的 `ADR-0054` 才能改实现代码**（`I-10`）。

---

## 1. 目标、范围与非目标

### 1.1 目标

1. **宿主可用**：在 macOS x86_64（Darwin）上，`matumc` 作为 hosted 编译器能把 Matum 源程序编译、汇编、链接为 **Mach-O 可执行文件**，并在本机**真实运行**（stdio、参数、退出码、文件与进程原语可用）。
2. **测试全绿**：在同一台 Mac 上，`python3 tools/test.py --compiler build/debug/matumc` **全部套件真实通过、0 失败**，且**不靠新增跳过/放宽断言**。
3. **双前端一致**：C11 前端（`src/`）与 L2 自举前端（`compiler/src/`）同步支持 macOS 宿主目标；`tools/bootstrap.py` 的 L2 固定点与 `tools/verify.py --bootstrap` 在 macOS 上全绿（`I-05`）。
4. **零回归**：Windows 全量基线不下降；Linux 平台路径不因抽公共层而行为变化。

### 1.2 范围

- 宿主目标：macOS x86_64 hosted（`-f macho64` 对象 + `tatum-link` 可执行产物）。
- 编译器平台层新增 `src/platform/macos/`；构建系统识别 `APPLE`；测试框架/夹具识别宿主能力。
- Darwin 运行时：入口、退出、内存与 I/O 系统调用，以及 `compiler/` 包依赖的 Win32 surface 垫片。
- 工具链调用参数、可执行后缀/汇编中间文件后缀、路径上限与错误映射按宿主收敛。

### 1.3 非目标

- **arm64 / Apple Silicon** 原生目标（首期只做 x86_64；Tatum 的 arm64 Mach-O 能力另立 ADR）。
- Mach-O 动态链接、`.dylib`、Framework、应用包（`.app`）。
- 公证 / Developer ID 签名；若本机策略要求代码签名，只做**本机 ad-hoc 签名**（`codesign --force --sign -`）或走 Tatum 能力，不引入凭据。
- macOS 下的 `x64-freestanding` / UEFI 目标与内核场景（后续另立计划）。
- 修改 `tatum` / `tatum-link` / `atalanta` 等兄弟仓（只读；缺口按红线 11 在对方 `.ai/inbox/` 下新建交接单）。
- 不引入任何第三方依赖（`docs/technology-selection.md` 约束不变）。

### 1.4 不可违反的约束

- 架构不变量 `I-01`～`I-12`：`src/ir/` 不得出现寄存器/汇编方言/目标格式（`I-02`）；语义只在 AST/IR 前完成（`I-03`）；复用外部汇编器与链接器（`I-04`）；双前端一致（`I-05`）；平台差异只留在 `src/platform/`（`I-12`）。
- 每个切片独立任务卡、先写红用例再实现，禁止削弱断言、禁止新增 `skip` 换绿。
- 受控文档改正文必须 `version` +0.1 并与提交同批（单次提交不连升两级）；文档改动的门禁双绿为 `tools/check_docs.py` 与 `tools/doc_version.py --check`。
- 版本控制写操作（`git commit` / `git push` / 建分支）须用户明确许可。

---

## 2. 基线现状与差距（2026-12-27）

### 2.1 已核实的可行性与事实

- 构建：`cmake --build build` 与 `build.py` 在本机可用（`CMakePresets.json` 已统一为 `version: 3` / 最低 3.21，`CMakeLists.txt` 已为 3.21）。
- 测试框架已纯 Python 化，本机 46 个套件全部可被调度执行；依赖/锁/清单/IR SSA/校验和 8 个套件已全绿。
- 兄弟仓 `tatum` / `tatum-link` 在本机为 Mach-O 原生可执行；`tatum --syntax=tatum -f macho64` + `tatum-link -e _start` 生成的最小 Mach-O 可执行文件可**在本机直接运行**并返回预期退出码。
- `HelloWorld.mtm` 已能被当前编译器编成 Mach-O 可执行文件，但运行即被系统信号终止——因为生成的入口/运行时仍是 Linux syscall 约定（`eax=60` 等）。这证明缺口在**平台层与运行时**，不在汇编器/链接器能力。

### 2.2 失败归因表

| 类别 | 现象（套件示例） | 根因 | 归属切片 |
| --- | --- | --- | --- |
| 非 Windows 复用 Linux 平台层 | `basics`/`arrays`/`abi`/`bootstrap`/`limits` 等约 30 个「编译后执行」套件 | `CMakeLists.txt` 的 `else()` 分支把 `src/platform/linux/` 编进 macOS 产物；`platform_codegen_target()` 返回 `CODEGEN_GAS`，入口与 I/O 全是 Linux syscall，产物为 ELF64，macOS 报 `Exec format error` | MAC-06、MAC-07 |
| 包构建缺少 POSIX 垫片 | `compiler_pkg` 首条构建失败并连带后续用例 | `--manifest compiler/matum.toml` 链接报 `tatum-link: error[LK005]: undefined symbol 'SetEnvironmentVariableA'`：`backend_gas.c` 的 Win32 兼容垫片表缺少该符号，且整组垫片按 Linux 实现 | MAC-08 |
| 夹具按 Windows 目标写死 | `freestanding`、`extern_let`、`x64_os`；`abi`、`os_primitives`、`defer`、`stack_phase`、`sys_exec`、`multimod` | 断言期望 COFF64 魔数 `0x8664` 与 `PUBLIC` 符号；`extern_let` 固定 `tatum --syntax=masm -f win64`；`x64_os` 的 `isr.obj` 固定 COFF，与宿主产出的对象混链报 `LK013 cannot mix COFF, ELF, Mach-O`；其余六套件断言 MASM 形态/写死 Win64 首参寄存器/`cmd /c`/`.asm` 中间名或超 Mach-O 节名上限（`OB003`） | MAC-03、MAC-04、MAC-04b |
| 外部仿真器配置方言 | `rom8086` 的 8 条 Bochs 执行用例 | 本机 Bochs 2.7 不识别 `port_e9_hack: enabled=1, all_rings=1`（`wrong # args`），配置生成不探测能力 | MAC-05 |
| 真实实现缺陷（跨平台） | `asm` 的 2 条内联汇编用例 | Tatum 语法输出下内联汇编报 `error[AS012]: undefined symbol 'rip'` 与 `error[AS103]: operand 2 of 'lea' must be a memory operand`（Windows MASM 路径不触发） | MAC-09 |
| 真实实现缺陷（诊断） | `outpath` 的 3 条 | 包接口 `-c/-o` 超长路径诊断打印错误上限值；默认 `.asm` 路径长度用例按 Windows 后缀长度构造输入，POSIX 后缀更短 | MAC-09 |
| 工具发现错误语义漂移 | `git` 的 1 条 | `MATUM_GIT` 指向不存在路径时实际报 `git command failed`，期望 `git is not available` | MAC-05 |
| L2 自举前端无 Darwin 目标 | `compiler_pkg` 固定点、`tools/bootstrap.py`、`l2_tmp_isolation` 等 | `compiler/src/main.mtm` 仅识别 `8086-rom`/`x64-freestanding`/`linux-x64`，默认汇编与链接写死 `tatum ... win64`/Linux 垫片 | MAC-10、MAC-11 |

### 2.3 结论

失败集中在两层：**平台层/运行时能力缺失**（主线）与**夹具/少量跨平台缺陷**。路线 A 不复用 Linux 产物打补丁，而是把 macOS 作为一等宿主目标补齐平台层、Darwin 运行时与 L2 驱动，同时让测试按宿主能力断言（不降强度）。

---

## 3. 目标架构（路线 A）

### 3.1 平台层（`src/platform/macos/`）

- 新增 `src/platform/macos/platform_macos.c`、`macos_asm.c`、`macos_asm.h`，实现 `src/platform/platform.h` 全部契约；`CMakeLists.txt` 增加 `elseif(APPLE)` 分支（Linux 保持 `elseif(UNIX)` 或 `else()` 不变行为）。
- 汇编/链接：`tatum --syntax=tatum -f macho64 -o <obj>` → `tatum-link -e <entry> -o <exe> <objs...>`；中间对象沿用「本次构建私有临时目录 + 任意退出路径清理」（`ADR-0052`）的规则，不在 `/tmp` 留固定名残留。
- 无扩展名可执行产物（`platform_default_exe_name()` 与既有 `EXE_EXT` 约定一致），`platform_asm_ext()` 返回 `.s`；`platform_asm_ext()` 同时驱动路径上限诊断的长度计算（`MAC-09` 收口）。
- 路径能力、文件系统、`platform_run_capture()`、`platform_find_git()` 等以 Darwin POSIX 实现并复用现有 Linux 实现中可共享的逻辑（若抽公共文件，需保证 Linux/Windows 行为逐字节不变，纳入回归对照）。

### 3.2 代码生成与运行时边界

- **入口与退出**：Mach-O 符号下划线约定（`_start` / `_main` 或 Tatum 自动前缀，以 `MAC-06` 实测为准）；入口解析 `argc/argv/envp`；退出改为 Darwin `syscall`（`rax=0x2000001`，`rdi=status`）；保持 16 字节栈对齐与 SysV 调用约定。
- **系统调用**：Darwin 系统调用号 = `0x2000000 + 类号`，错误时进位标志置位且 `rax` 为 errno（而非 Linux 的负 errno）。`backend_gas.c` 与 `x64_ir.c` 中硬编码的 Linux syscall 序列（`write/read/close/exit/mmap/...`）与 Win32 兼容垫片不得把 Darwin 分支散落回 IR：差异通过**平台层提供的目标描述**选择（`platform_codegen_target()` 扩展 `CodegenTarget` 或等价目标参数，`MAC-07` 方案里定稿；`src/ir/` 保持零平台符号）。
- **stdio 运行时**：新增 `src/lib/stdio_darwin.mtm`（`platform_stdio_file()` 返回它），结构与 `stdio_linux.mtm` 同形（转发 `stdio_intrinsics` 内建）；底层内建调用 Darwin `write/read`。
- **Win32 surface 垫片**：`compiler/` 包依赖的 `GetCommandLineA`/`GetStdHandle`/`GetEnvironmentVariableA`/`SetEnvironmentVariableA`/文件与目录 API/`Sleep`/`GetLastError` 等在 Darwin 上用系统调用实现，使 `--manifest compiler/matum.toml` 在 macOS 生成可运行 Mach-O；同时补齐 `SetEnvironmentVariableA` 在 POSIX 路径的缺口（Linux 同步受益，需回归）。

### 3.3 双前端与测试平台化

- L2 前端（`compiler/src/main.mtm`、`codegen_x64.mtm`）增加宿主 Darwin 目标：默认输出 Mach-O、Darwin 系统调用与入口、stdio、`tatum-link` 参数；目标名与 `--target` 拼写由 `ADR-0054` 定稿（避免未授权的 CLI 契约漂移）。
- 测试夹具引入宿主能力描述（`tests/scripts/` 下统一入口）：`host_os`、`object_format`、`asm_syntax`、`obj_ext`、`exe_ext`、入口符号、Bochs 配置方言。各套件按宿主选择参数与断言，Windows 分支原样保留。

---

## 4. 切片总表（`MAC-01`～`MAC-14`）

| 切片 | 波次 | 级别 | 前置 | 主要改动面 | 验收判据（可判定） |
| --- | --- | --- | --- | --- | --- |
| MAC-01 | P0 | L2 | — | `ADR-0054`；`charter.md` 平台范围、`operations.md` 支持矩阵、`development-status.md`、`plan/risks.md`、`index.md` | ADR-0054 `Accepted`；文档门禁双绿；charter 与 operations 对「macOS 是否支持」不再自相矛盾 |
| MAC-02 | P0 | L0/L1 | — | 测试基线固化脚本/说明（不弱化用例）：本机执行全量并把失败清单按套件归类；建立 Windows 对照基线记录 | 未改任何用例；产出可复现的 macOS 失败清单与 Windows 基线命令说明（写入 `status.md`） |
| MAC-03 | P1 | L2 | MAC-01 | `tests/scripts/test_runner.py`（宿主能力查询）、套件 `meta.json` 约定 | 宿主能力字段可被套件查询；Windows 全量结果与改前逐条一致；macOS 侧参数不再硬编码 `.exe`/`win64` |
| MAC-04 | P1 | L2 | MAC-03 | `tests/freestanding/`、`tests/extern_let/`、`tests/x64_os/` 夹具（`TC-0192`） | 三套件按宿主目标断言（Windows 分支保留 COFF64/MASM 断言；macOS 分支断言 Mach-O 魔数 `0xfeedfacf`/节名/符号等价项），三者在 macOS 与 Windows 均全绿 |
| MAC-04b | P1 | L2 | MAC-03 | `tests/abi/`、`tests/os_primitives/`、`tests/defer/`、`tests/stack_phase/`、`tests/sys_exec/`、`tests/multimod/` 夹具（`TC-0193`） | 六套件按宿主默认 ABI/对象格式/汇编方言/节名上限/`shell_argv` 参数化断言与夹具（Windows 字面不变，不增 `skip`）；Windows 保留原断言，macOS 分支用等价形态与精确宿主期望，六者在 macOS 与 Windows 均全绿 |
| MAC-05 | P1 | L1 | MAC-03 | `tests/rom8086/` Bochs 配置生成与能力探测；`git` 工具发现错误映射实现 + `tests/git/` | Bochs 配置探测失败时回退到本机可解析的最小配置（禁用 `port_e9_hack` 的等价路径或跳过仅该项而用例仍有真实执行验证）；`MATUM_GIT` 不存在时错误文案与断言一致，两平台同判 |
| MAC-06 | P2 | L2 | MAC-01 | `src/platform/macos/{platform_macos.c,macos_asm.c,macos_asm.h}` 骨架、`CMakeLists.txt` `APPLE` 分支、`tools/build.py` 产物路径 | macOS 构建产出 `build/debug/matumc`（Mach-O）；`platform_*` 全部符号链接通过；`--help` 可用；Windows/Linux 构建不回归；已定稿 Mach-O 符号前缀/入口/链接参数 |
| MAC-07 | P2 | L2 | MAC-06 | `src/backend/` 目标描述与 `x64_ir.c`/`backend_gas.c` 的 Darwin 系统调用与入口退出；`src/lib/stdio_darwin.mtm` | `HelloWorld.mtm` 在 macOS 编出 Mach-O、运行输出正确文本且退出码正确；`asm` 以外的执行类套件逐个从 `Exec format error` 转为真实比对通过；`src/ir/` 平台名词检查（`tools/check_docs.py` 规则）无违规；Windows 生成汇编字节级对照不变 |
| MAC-08 | P2 | L2 | MAC-07 | `backend_gas.c`/`x64_ir.c` Win32 兼容垫片的 Darwin 实现（含 `SetEnvironmentVariableA`） | `matumc --manifest compiler/matum.toml` 在 macOS 构建成功并生成可运行 Mach-O；`compiler_pkg` 构建前提在 macOS 满足；Linux 同路径不回归 |
| MAC-09 | P2 | L1/L2 | MAC-01 | `src/backend/inline_asm.c`（Tatum 语法下 `rip`/`lea` 渲染）；`src/main.c` 包接口/输出路径上限诊断传递；`tests/asm/`、`tests/outpath/` | `asm` 套件 macOS 全绿且 Windows 全绿；`outpath` 3 条按宿主角落后缀计算长度后全绿，超长诊断中上限值真实正确；新增负向/边界断言保留原判定强度 |
| MAC-10 | P3 | L2 | MAC-01、MAC-07 | `compiler/src/main.mtm`、`compiler/src/codegen_x64.mtm`：Darwin 宿主目标、系统调用、入口、stdio、链接参数、默认目标按宿主选择 | L2 编译器在 macOS 产出可运行 Mach-O；`--target=linux-x64`（或既有 Linux 目标）行为不变；`tools/bootstrap.py --mode l2` 在 macOS 跑通 12 模块固定点一致。**已完成（`TC-0194`，2026-12-28）**：前两条判据达成（未显式 `--target` 且 macOS 宿主默认 Darwin，L2 产出可运行 Mach-O 并实跑正确；Stage1→Stage2→Stage3 sha256 固定点一致；Linux/Windows 既有路径字面未改）；本条末项（`tools/bootstrap.py --mode l2` 12 模块固定点）与 `compiler_pkg`/`l2_tmp_isolation` 夹具转绿归 `MAC-11` |
| MAC-11 | P3 | L2 | MAC-10 | `tools/build.py`、`tools/test.py`、`tools/bootstrap.py`、`tests/compiler_pkg/` 等驱动与夹具对 macOS 后缀/产物名的识别 | `compiler_pkg` 全绿（含 Stage1→Stage2→Stage3 固定点）；`tests/l2_tmp_isolation/`、`tests/bootstrap/` 等 L2 执行类套件在 macOS 全绿 |
| MAC-12 | P4 | L1 | MAC-04～MAC-11 | 新增本机冒烟用例（Mach-O 产物头校验 + 运行输出/退出码；非 Windows 跳过等价无效） | 冒烟用例在 macOS 与 Windows 均真实运行通过；新行为均有红→绿证据 |
| MAC-13 | P4 | L1 | MAC-12 | `.github/workflows/ci.yml` 增加 macOS x86_64 job（准备 Ninja/Tatum/构建/全量）；文档同步（`04-tech-selection`、`06-low-level-design`、`09-operations`、`07-traceability`、`plan/status`、`plan/roadmap` 引用） | CI 配置可被解析；文档门禁双绿；所有新增/变更 ID 可追踪、无悬空引用 |
| MAC-14 | P4 | L1 | MAC-12、MAC-13 | 收口复验与交接记录（`.ai/sessions/`、`development-status.md` 实测数字） | `python3 tools/verify.py --bootstrap` 在 macOS 输出 `VERIFY OK`；Windows 全量基线不下降；`development-status.md` 记录两平台实测口径 |

### 4.1 依赖关系

```mermaid
flowchart TD
    M01["MAC-01 ADR-0054 与文档范围"] --> M03["MAC-03 测试宿主能力层"]
    M01 --> M06["MAC-06 macOS 平台层骨架"]
    M01 --> M09["MAC-09 跨平台真实缺陷"]
    M02["MAC-02 基线固化"] --> M03
    M03 --> M04["MAC-04 夹具平台化（一组）"]
    M03 --> M04B["MAC-04b 夹具平台化（二组）"]
    M03 --> M05["MAC-05 Bochs / git 诊断"]
    M06 --> M07["MAC-07 Darwin 运行时与代码生成"]
    M07 --> M08["MAC-08 Win32 垫片 Darwin 化"]
    M07 --> M10["MAC-10 L2 前端 Darwin 目标"]
    M08 --> M11["MAC-11 L2 驱动与固定点"]
    M10 --> M11
    M04 --> M12["MAC-12 冒烟与回归守卫"]
    M04B --> M12
    M05 --> M12
    M09 --> M12
    M11 --> M12
    M12 --> M13["MAC-13 CI 与文档同步"]
    M13 --> M14["MAC-14 收口复验"]
```

说明：`MAC-01`/`MAC-02` 与平台层实现可并行；`MAC-04`/`MAC-05`/`MAC-09` 不依赖平台层落地，可先收复非核心失败；`MAC-06` 之后才进入核心链路。每个切片开卡时按 `docs/process/task-card.md` 写齐五要素方案（改动点与文件、技术取向、兼容性与影响面、被否决方案及理由、验证方式与期望值来源），缺项不得写实现代码。

---

## 5. 各波次要点与实施顺序

### P0 立项与基线（先做，不改实现）

1. **MAC-01**：起草并批准 `ADR-0054`，至少冻结：macOS x86_64 hosted 为目标平台；对象格式 `macho64`、可执行由 `tatum-link` 产出；Darwin 系统调用与入口约定；是否新增 `CODEGEN_DARWIN`（或目标描述对象）与 `--target` 拼写；测试宿主能力层口径。同步 `charter.md` 范围/Non-goals、`operations.md` 支持矩阵与已知坑、`development-status.md` 与 `plan/risks.md` 的风险条目。
2. **MAC-02**：固化可复现基线：Windows 侧记录全量通过口径；macOS 侧记录当前失败套件归类（只记录、不改断言），后续每个切片对照不倒退。

### P1 测试平台化与外围失败（可与 P0/P2 并行）

- **MAC-03** 只做宿主能力探测与参数传递，不改任何断言；Windows 行为零变化。
- **MAC-04** 处理 `freestanding`/`extern_let`/`x64_os`：为每个平台保留强度等价的断言（魔数/符号风格/链接参数由宿主决定），禁止用 `skip` 绕过。
- **MAC-04b** 处理 `abi`/`os_primitives`/`defer`/`stack_phase`/`sys_exec`/`multimod`：同样按宿主默认 ABI/对象格式/汇编方言/节名上限与 `shell_argv` 参数化夹具与断言，Windows 字面不变，禁止用 `skip` 绕过（`TC-0193`）。
- **MAC-05** 处理 `rom8086` 的 Bochs 配置方言与 `git` 错误映射；`git` 的错误文案映射若属实现缺口，修实现并补两平台共用断言。

### P2 macOS 平台层与运行时（核心）

- **MAC-06**：先让 `CMakeLists.txt` 在 `APPLE` 下编出可启动的 `matumc`（内部可先用临时桥接），完成平台层文件落位与全部 `platform_*` 符号。
- **MAC-07**：打通 `HelloWorld` 端到端（编→汇编→链接→运行→退出码）。要点：入口寄存器/栈布局、`argc/argv/envp`、16 字节对齐、Mach-O 符号下划线、`[rel ...]` 与节名、Darwin syscall 号与进位错误约定、`write/read/close/mmap/munmap` 等原语；把硬编码的 Linux syscall 序列收敛到可切换目标描述，且保证 Windows/Linux 产物不变（用抽样汇编哈希对照）。
- **MAC-08**：补齐 `compiler/` 包所需 Win32 surface 垫片的 Darwin 实现（`SetEnvironmentVariableA` 等），使 `--manifest compiler/matum.toml` 构建成功；顺带核对 Linux 同路径不回归。
- **MAC-09**：两个真实缺陷：内联汇编在 Tatum 语法下的 `rip` 相对寻址与 `lea` 操作数渲染；包接口路径上限诊断的错误变量与后缀长度依赖。两处都要能用“红→绿”用例证明，且不削弱既有断言。

### P3 L2 自举前端与固定点

- **MAC-10**：`compiler/src` 增加 Darwin 宿主目标与运行时选择（系统调用、入口、stdio、`tatum`/`tatum-link` 参数）；默认目标按宿主选择，既有 Linux/8086/裸机目标行为不变。
- **MAC-11**：驱动与夹具识别 macOS 产物后缀/名称；`compiler_pkg` 的 Stage1→2→3 固定点、`tools/bootstrap.py --mode l2` 12 模块固定点、`l2_tmp_isolation` 等全绿。

### P4 CI、文档与收口

- **MAC-12**：新增 Mach-O 冒烟用例（产物头部 + 运行输出 + 退出码），Windows 同步可用；每条新行为附红→绿证据。
- **MAC-13**：CI 加 `macos` x86_64 job；按 `docs/process/change-control.md` 同步文档：`technology-selection.md`、`low-level-design.md`（平台契约/系统调用抽象/入口）、`operations.md`（macOS 命令、工具链、已知坑）、`traceability.md`（新增/变更行为 ↔ 用例）、`development-status.md`、`plan/roadmap.md` 索引引用；逐篇按版本规则升版，确保 `check_docs.py` 与 `doc_version.py --check` 双绿。
- **MAC-14**：macOS 执行 `python3 tools/verify.py --bootstrap` 达 `VERIFY OK`；记录两平台实测口径与仍未验证面（如有）于 `development-status.md` 与 `.ai/sessions/`。

---

## 6. 验收标准（终态）

1. macOS：`python3 tools/test.py --compiler build/debug/matumc` 全部套件通过、0 失败，且用例总数不因本次工作减少（不新增 skip）。
2. macOS：`python3 tools/verify.py --bootstrap` 输出 `VERIFY OK`（文档/协作门禁 + C11 全量 + L2 12 模块固定点 + L2 全量 0 Failed 复验）。
3. macOS：`HelloWorld` 与至少一个多模块/文件 I/O 用例编出 Mach-O 并在本机运行得到预期 stdout 与退出码（冒烟用例固化）。
4. Windows：全量基线不下降；Linux 平台路径构建与抽样行为不回归（至少编译通过 + 关键套件可运行）。
5. 文档：`check_docs.py` 与 `doc_version.py --check` 双绿；全部新 ID/切片/风险可追踪；`development-status.md` 记录实测。

---

## 7. 风险与缓解

| 风险 | 影响 | 缓解 |
| --- | --- | --- |
| 范围/治理：macOS 纳入支持面触及 charter 与 L2/L3 决策 | 未批 ADR 前改代码即违规 | `MAC-01` 先落 `ADR-0054` 并获 `Accepted`；每个切片独立任务卡与白名单 |
| Darwin syscall 约定差异（进位错误标志、调用号、`mmap` 标志、`fork/exec` 语义） | 运行时静默错误或被系统终止 | `MAC-07` 以红用例逐原语验证；错误路径同样断言；汇编抽样与 Linux 对照 |
| Mach-O 符号前缀/重定位/节名与 Tatum 能力不匹配 | 链接失败或运行异常 | `MAC-06` 先做最小探针固化参数；缺口按红线 11 向 `tatum/.ai/inbox/` 发交接单而非改兄弟仓 |
| 缩短平台层共用代码时波及 Linux/Windows | 回归 | 抽公共层前后对 Windows/Linux 关键产物做哈希或结果对照；每个切片跑对应平台回归 |
| `compiler/` 的 Win32 surface 面较宽 | `compiler_pkg` 长尾失败 | `MAC-08` 按“编译→运行”最小闭包逐个符号补；每补一类补一条断言 |
| 测试夹具平台化被滑向“弱化断言换绿” | 失去回归价值 | 每平台保留原语义强度；`MAC-04` 的验收要求两平台同时真跑通过；评审时对照 diff 禁止 `skip` |
| L2 自举前端改动面大 | 固定点漂移、双前端不一致 | `MAC-10`/`MAC-11` 独立成卡，只动驱动与目标选择；每步跑 L2 固定点与 `verify.py --bootstrap` |
| 代码签名/系统策略变化（不同 macOS 版本） | 产物无法启动 | `MAC-06` 实测是否需 ad-hoc 签名；必要时平台层调用本机 `codesign --force --sign -`，不引入凭据 |
| Bochs 版本差异（`rom8086`） | 用例误失败 | `MAC-05` 能力探测 + 最小化回退配置，保留真实执行验证 |

---

## 8. 登记与维护

- 本文件由 `docs/index.md` §3.2 登记；新增/调整切片须同步本表与 `development-status.md`。
- 本文为计划文档，不承载实测运行数字；数字只写入 `development-status.md`。
- 状态机按 `docs/process/document-versioning.md`：正文实质修改 `version` +0.1 并更新 `last_reviewed`。