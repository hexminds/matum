---
title: Matum 当前状态
doc_id: STATUS
version: 0.187
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-29
source_of_truth: true
---

# 当前状态

本文件是**最新运行数字的唯一出处**（`01-charter.md` §6、RISK-07），体积上限 24 KB。历史实测与变更流水已归档至 [development-log.md](./development-log.md)（append-only）。

## 1. 最近一次实测（2026-12-29）

- **TC-0211 / ADR-0055 S1（上）：`std.sys` 契约 + `__syscall6` 内建 + 三平台实现 + `tests/std_sys`**（2026-12-29，L2，用户批准启动；同步 `docs/06-low-level-design.md` 0.65→0.66、`docs/07-traceability.md` 0.105→0.106、`docs/03-requirements.md` 0.42→0.43、`docs/05-high-level-design.md` 0.17→0.18、`docs/plan/risks.md` 0.22→0.23；记账 `BUG-093`（Open）、`BUG-094`/`BUG-095`/`BUG-096`/`BUG-098`（Fixed）、`BUG-097`/`BUG-099`（Open））：C11 新增 `IRI_SYSCALL6`/`__syscall6`（7 参、unsafe、`i64`；非 POSIX hosted 目标报 `intrinsic '__syscall6' is only supported on POSIX hosted targets`）与 `platform_sys_file()`（预置库 hosted 8 文件、8086-rom 7 文件）；`src/lib/sys.mtm` 新增 `SysError`/`SysOpenMode` 与 `env_get/env_set/open_file/read_file/write_file/close_file/path_exists/path_remove/dir_create/dir_remove/path_rename/time_ms/sleep_ms`，新增 `sys_darwin.mtm`/`sys_linux.mtm`/`sys_win.mtm`；L2 同步 `__syscall6` 内建与 `__matum_syscall6` 助手、8086 拒绝、清单/导入解析补平台单元与 `core` 模板可见性边、`is_extern_decl` 区分前向声明与 extern（BUG-094）；新增 `tests/std_sys/`（6 夹具 + 2 宿主侧校验 = 8 用例，C11 与 L2 同一套断言）与 `compiler_pkg` 4 条 `__syscall6` 拒绝探针。绿：`std_sys` 8/8、`compiler_pkg` 31/31（C11 debug 与 L2），`sys_exec`（L2）1/1；`python3 tools/verify.py --bootstrap` → 文档/协作门禁全过、Release 构建 OK、C11 全量 **804 PASS / 0 FAIL**（Wall 144.2s）、L2 12 模块固定点 OK（Stage2==Stage3 SHA-256 `6380B3EF4C8D7240FB5EC95C8E98B9B94857AF03352C4146567DBDEE6D8600E2`）、L2 全量复验 **628 PASS / 0 FAIL**（Wall 135.4s）→ **VERIFY OK**。未验证面：`sys_linux`/`sys_win` 分支本机未实跑，见 §2。

- **ADR-0055 接受：OS 原语抽象层与 UTF-8 单一文本契约**（2026-12-29，用户批准；`docs/adr/0055-…md` 0.1→0.2 `Proposed→Accepted`，同批同步 `03-requirements` FR-21/NFR-03、`05-high-level-design`、`06-low-level-design` §8 `std.sys` 契约、`09-operations` 编码坑、`07-traceability`、`adr/README`、`00-index` 与 `plan/risks` RISK-31）。按决策 6 切片 S1–S4 逐卡实施：S1（`std.sys` 原语面 + `sys_win`/`sys_linux`/`sys_darwin` 平台实现 + 平台探针）由 `TC-0211` 承接；S2 `compiler/src` 迁移、S3 POSIX trailer 垫片移除与 L2 固定点一次性重算、S4 Windows `*A→*W` 全量切换与 Windows 实机验证另行开卡。**过渡态（P-04）**：`src/lib/sys.mtm` 旧 `sys_*` Win32 面与后端 trailer 旧垫片仍为现状，未迁移调用方不变。

- **TC-0201 / BUG-083 余 15 条 L2 宿主缺口清零 → MAC-14 终态 `VERIFY OK`**（2026-12-28，同步 `docs/07-traceability.md` 0.102；`BUG-083` 置 `Fixed`）：改 `compiler/src/codegen_x64.mtm`（`convert_masm_to_darwin` 数据标签独占行 + `nobits` 节 `times N db 0`→`resb N`；L2 显式 `extern "win64"/"efiapi"` 取址/强转函数指针按 Darwin 宿主非默认 ABI 报既有诊断；`emit_inline_asm` 对 `add/sub/and/or/xor [sym], imm` 用 `push r11; lea r11, [rel sym]; op [r11]; pop r11` 规避 Tatum Mach-O RIP 相对位移偏差；`emit_darwin_win64_shims` 新增 `__mtm_denv_*` 进程环境覆写表（`__mtm_denv_n`/`__mtm_denv_names`/`__mtm_denv_vals`），`SetEnvironmentVariableA`/`GetEnvironmentVariableA`/`CreateProcessA` 合并 envp）、`compiler/src/main.mtm`（新增 `--object-format=win64` 且 Darwin `assemble_freestanding_one` 按其选 `-f win64`/`-f macho64`）、`tests/abi/test.py` 与 `tests/os_primitives/test.py`（`L2_COMPILER` 按平台取 `bootstrap/l2_s3/l2_stage3`，`IS_L2` 随之正确）、`tests/defer/test.py` 与 `tests/stack_phase/test.py`（探针副本按编译器前端 ABI 判定，L2 固定 Win64 `rcx`）；未改 `src/**`、`tools/**`、`compiler/matum.toml`、兄弟仓 `tatum`，无新增 skip。红（基线 HEAD `3c5780e`）：7 套件 `python3 tools/test.py --compiler bootstrap/l2_s3/l2_stage3 -c abi,os_primitives,asm,compiler_pkg,defer,stack_phase,x64_os` → **99 PASS / 15 FAIL**（114 例）；绿：同命令 **119 PASS / 0 FAIL**（abi 48/48、asm 12/12、compiler_pkg 21/21、defer 5/5、os_primitives 24/24、stack_phase 1/1、x64_os 8/8，Wall 55.1s）。`python3 tools/bootstrap.py --mode l2` → `L2 BOOTSTRAP FIXED-POINT OK`（Stage2==Stage3 Mach-O SHA-256 `98781A6509AD7AEF6905B249695814DF7A016FFCA983EFD2FAA73B13E63EE17C`，两次运行一致）。`python3 tools/verify.py --bootstrap` → 文档/协作门禁全过、Release 构建通过、C11 全量 **760 PASS / 0 FAIL**、L2 固定点 OK、L2 编译器全量复验 **607 PASS / 0 FAIL** → **VERIFY OK**（MAC-14 终态达成；`BUG-083` 60 条宿主缺口全部清零）。
- **MAC-14 / TC-0199 收口复验记录（路线 A：保持 ADR-0054 决策 6 与 `--bootstrap` 门禁不变，L2 宿主缺口另开卡清零）**（2026-12-28，用户裁定；同步 `docs/07-traceability.md` 0.100，登记 `BUG-083`）：`python3 tools/verify.py --bootstrap` → 文档/协作门禁全过、Release 构建通过、C11 全量 47 套件 **760 PASS / 0 FAIL**（Wall 162.5s）、L2 12 模块固定点 `L2 BOOTSTRAP FIXED-POINT OK`（Stage2==Stage3 SHA-256 `180C905B08800332B7898101942A69932793247B4BBF84D00A201CD8F27ADCF8`）、L2 编译器全量复验 **542 PASS / 60 FAIL**（602 例，Wall 111.6s）→ `VERIFY FAILED：L2 编译器全量复验失败`。60 条与 MAC-11 基线 539/60 失败数一致（总数 +3 为 MAC-12 新增 `hosted_smoke` 3/3 全通过），按套件：registry 8、abi 8、rom8086 9、git 7、extern_let 6、fetch 5、checksum 4、l2_tmp_isolation 3、freestanding 2、os_primitives 2、asm 1、compiler_pkg 1、defer 1、multimod 1、stack_phase 1、x64_os 1；根因均为 L2 编译器自身宿主差异（Win64 MASM 模型、`cmd`/`\`、`.exe`、Win32 垫片空桩、部分 C11 特性未覆盖），非 C11 回归。**两平台口径**：macOS 终态判据 `VERIFY OK` 待 L2 宿主缺口清零卡完成后复验；Windows 全量基线本机不可实跑（MAC-01～MAC-13 未改 Windows 源码分支），待 Windows `python tools/verify.py --bootstrap` 复核。
- **MAC-13 / TC-0198 CI 增加 macOS x86_64 job 与文档同步**（2026-12-28，改 `.github/workflows/ci.yml` 与 6 篇受控文档各 +0.1，记账 `BUG-082`）：`build-macos` 用 `macos-15-intel`，只读 checkout `hexminds/tatum` 到兄弟目录并 `python tools/build.py -c release`，以 `MATUM_TATUM`/`MATUM_TATUM_LINK` 显式注入，经 `brew install ninja nasm bochs` 安装外部工具（令 `rom8086`/`x64_os` 在 CI 真实执行而非缺工具跳过），最后 `python tools/build.py -c both` 与 `python tools/verify.py`；既有 3 个 job 字节不变。红（CI 结构断言 `ruby -ryaml` 取 `jobs.build-macos`）：`KeyError: "build-macos"`（exit 1）；绿：解析通过（4 个 job、7 个 macOS 步骤）；本机 `python3 tools/verify.py` → **VERIFY OK**（47 套件 760/0，Release Wall 134.3s，docs 门禁 0 error、上下文预算 ok、docs_site 0 error），与 MAC-12 基线逐项一致。**未验证面**：GitHub 托管 `macos-15-intel` runner 上的真实执行需 push 后由远端 CI 验证（见 §2）。
- **MAC-12 / TC-0197 新增宿主冒烟套件 `tests/hosted_smoke/`**（2026-12-28，新增 `tests/hosted_smoke/meta.json`、`test.py`、`hello.mtm`、`args_exit.mtm`、`smoke_lib.mtm`、`mod_main.mtm`；同步 `docs/07-traceability.md` 0.97→0.98）：按 `test_runner.get_host_caps()["object_format"]` 与格式规范校验可执行文件头（Mach-O `0xfeedfacf`/`0x01000007`/`MH_EXECUTE`、PE32+ `MZ`+`PE\0\0`+`0x8664`、ELF64 `\x7fELF`/CLASS=2/`e_machine=62`/`ET_EXEC`），并真实运行断言 stdout 与退出码；3 条用例覆盖头校验+HelloWorld、带参 `sys_argc`/`sys_argv` 与退出码 7、多模块 `smoke_lib::smoke_value()==42`，三平台同步可用、无 skip。红（魔数变异 `0xfeedface`）：`python3 tools/test.py --compiler build/debug/matumc -c hosted_smoke` → **2 PASS / 1 FAIL**（仅头校验用例失败，证明断言生效）；绿（恢复 `0xfeedfacf`）：**3/3**；全量 47 套件 **760 PASS / 0 FAIL**（760 例，Wall 174.1s；47/47 全绿，较 MAC-11 基线 757/0 +3，其余 46 套件逐项一致）。**未验证面**：Windows PE32+ 与 Linux ELF64 头分支在本机未实跑（按格式规范实现，待对应宿主 `python tools/verify.py` 复核）；L2 全量复验宿主缺口同 MAC-11。
- *平台化切片快照（`MAC-03`/`MAC-04`/`MAC-04b`/`MAC-05`/`MAC-10`/`MAC-11`）按 24 KB 预算已归档至 [development-log.md](./development-log.md)。*

- *更早轮次（TC-0179 及以前）实测快照已归档至 [development-log.md](./development-log.md)。*

## 2. 未验证面

- Linux 全量语言套件尚未在 CI 上自动化跑通（见 [toolchain-capabilities.md](../reference/toolchain-capabilities.md)）；`TC-0164` 的 C11 SysV `i128`/`u128` 参数/返回路径已按 `LLD` §3 契约实现，但本机 Windows 宿主仅实跑 Win64 MASM 路径，SysV 路径待 Linux 宿主复验。
- macOS x86_64 hosted 目标已按 ADR-0054（2026-12-27 接受）立项、实施中（见 [macos-hosted-target-plan.md](./macos-hosted-target-plan.md)），未落地前不得宣称可用；当前实测基线见 §2.1。
- `TC-0187`（MAC-07）与 `TC-0188`（MAC-08）的 macOS Darwin 代码生成、运行时与垫片仅在本机实跑；Windows/Linux 未在本机构建/运行（Windows 汇编仅代码审查确认 `op.struct_name` 字段的消费点在 SysV 路径；Linux 发射文本以「临时强制 `CODEGEN_GAS` 开关 + 7 份样例 `-S` 与改前逐字节一致」替代，临时开关已回滚未入库；Linux `gas_file_trailer` 的 `SetEnvironmentVariableA`/`GetTickCount`/`Sleep`/`GetLastError` 与 `CreateProcessA` 合并 envp 改动未实跑，待 Linux CI 复验）。Darwin `CreateProcessA` 经 libSystem `_posix_spawn` 动态导入实现（仅 `call CreateProcessA` 出现时动态化，其余静态 Mach-O）；`sys_exec/exec_and_io` 夹具写死 `cmd /c` 的 macOS 失败已由 `TC-0193` 转绿；剩余 Win32 垫片空桩见 BUG-077 / RISK-29；`tatum-link` 含 `.bss` 时的 `__LINKEDIT` 重叠缺陷仍以 BSS 并入 `.data` 临时规避（已发 `tatum/.ai/inbox/` 交接单，RISK-28）；`MAC-03`/`MAC-05`/`MAC-09` 已收口（见 §1）；夹具平台化（`MAC-04`/`MAC-04b`）已收口（见 §2.1）；L2 前端 Darwin 目标（`MAC-10`）已收口（见 §1），`MAC-11`（`tools/bootstrap.py` Darwin 分支、`compiler_pkg`/`l2_tmp_isolation` 夹具平台化）仍待后续切片。
- `TC-0189`（MAC-09）的内联汇编 Tatum 渲染、路径上限诊断与 `outpath` 后缀长度已在本机实跑；Windows/Linux 未在本机构建/运行（MASM 分支与 `src/main.c` 变参修正按代码审查，Linux GAS 与 Darwin 共用 `is_tatum_target` 判定）。`asm {}` 的 `push r11` 规避与后端自身 5 处 `[rel ..., imm]` 依赖 tatum 修复（BUG-080 / RISK-30，交接单已发）；`freestanding/naked_and_port_io` 的夹具 MASM 立即数后缀（BUG-081）已由 `TC-0192` 收口；本机 `python3 tools/verify.py` 因已知宿主缺口失败（现为 11 条，见 §2.1）。
- `TC-0190`（MAC-03）的宿主能力表与 `meta.json` 覆写约定仅在本机 macOS 实跑；Windows/Linux 宿主上的 `detect_host_caps()` 取值以合成平台表核对与代码审查替代，未在真实宿主实跑（待对应宿主复验）；套件断言迁移已由 `TC-0192`/`TC-0193` 完成（见 §2.1）。
- `TC-0191`（MAC-05）的 POSIX `platform_run_capture()` 错误管道改动在同一份源码镜像应用于 macOS 与 Linux，本机仅实跑 macOS；Bochs 方言与 `-rc` 探测在本机 Bochs 2.7（Homebrew 调试器构建）实跑，Bochs 3.1（Windows）分支未实跑，其首个候选取值与原配置逐字节一致。
- `TC-0192`（MAC-04）的 `freestanding`/`extern_let`/`x64_os` 平台化仅在本机 macOS 实跑；Windows 分支保留原 MASM/COFF64/`link.exe` 命令与断言字面（按代码审查，待 Windows `python tools/verify.py` 复核）；Linux 宿主 `extern_let` 的 Tatum/ELF64 分支与 `x64_os` 的 `--object-format=win64` 条件分支未实跑（同构登记）；`x64_os_l2` 仍因 `bootstrap/l2_stage3.exe` 缺失跳过（归 `MAC-11`）。
- `TC-0193`（MAC-04b）的六套件平台化仅在本机 macOS 实跑；Windows 分支保留原夹具/命令/断言字面（`abi` 节名 `.data.ro_after_init`、`err/*` 用 `sysv64`、`sys_exec` 走 `cmd /c` 原用例、`defer`/`stack_phase` 直跑原夹具、`multimod` 用 `.asm`），待 Windows `python tools/verify.py` 复核；Linux 宿主 `sys_exec` 非 Windows 分支、`defer`/`stack_phase` 副本生成、`abi` 的 SysV 夹具（`sysv64_win64_preserve` 的 `r12/r13` 快照）未在 Linux 实跑（与 macOS 同构登记）；`abi/extern_abi/linux_interop_fixture` 既有 Linux 跳过条件未动。
- `TC-0194`（MAC-10）的 L2 Darwin 目标仅在本机 macOS 实跑（HelloWorld/多文件自举运行 + Stage1→2→3 固定点 + 全量 746/11 无新增失败）；Windows/Linux 宿主的默认目标选择、`assemble_one`/`run_tatum_link`/`cleanup_tmp_work_dir` 新分支未实跑（非 Darwin 路径字面未改，`path_sep_byte()` 在 Windows/Linux 返回 `\`，按代码审查待对应宿主复核）；L2 Darwin 垫片的 `SetEnvironmentVariableA` 为返回 1 的桩（子进程 env 不注入），`CreateProcessA` 仅走 `_posix_spawn` `/bin/sh -c`；`tools/bootstrap.py --mode l2` 的 Darwin 分支、`compiler_pkg` 9 条与 `l2_tmp_isolation` 2 条夹具平台化、`assemble_freestanding_one` 的 `cmd /c` macOS 适配均归 `MAC-11`（另卡）。
- `tools/bootstrap.py` 的 Linux 分支需在 Linux 宿主环境复验。
- `TC-0168` 的 `#[linker_symbol]` 地址差值用例在本机通过外部汇编相邻 `PUBLIC` 符号模拟链接脚本边界符号；真实 GNU ld ELF 链接脚本场景待 Linux 宿主复验。
- `TC-0172` 的 Linux 目标 `panic` 默认输出与终止序列（C11 GAS 分支、L2 的 MASM→Linux 转换与 `ExitProcess` / `GetStdHandle` / `WriteFile` shim）已按 `LLD` §2 / §3 实现，但本机为 Windows 宿主，仅实跑 MASM 路径，Linux 路径待 Linux 宿主复验；Atalanta 静态用户程序的 `sys_exit(101)` 终止序列只做了汇编断言，未在内核上实跑。
- `TC-0174` 的 Linux 后端 `platform_build_from_asm` 实现（`src/platform/linux/linux_asm.c` 的 `linux_build_from_asm` 与 `src/platform/linux/platform_linux.c` 的分派，覆盖 EXE / OBJ / OBJ_WIN64 / KEX 与 ROM 共用的 `rom8086_build_from_asm`）已按 `ADR-0052` 落地，但本机为 Windows 宿主，未在 Linux 宿主构建与实跑，待 Linux 复验（RISK-02）；Windows 侧实测见 §1 首条。
- `TC-0177`（`ADR-0053` S1）自定义节发射采用 Tatum `section NAME(...)` 语法，`MATUM_TOOLCHAIN=msvc`（ml64 回退路径）不支持；节名内部点号（如 `.text.boot`）已随 Tatum `TC-454` 由 `TC-0180` 放宽并双前端实测通过；`extern "<abi>"` C11 与 L2 已分别由 `TC-0178`（S2）与 `TC-0179`（S3）落地（未验证面见下条）。
- `TC-0178`（`ADR-0053` S2）Linux/GCC 互操作夹具（`tests/abi/linux_fixtures/`，`extern "C"`/`"sysv64"` 与 C 侧互调）只在 Linux 宿主执行，本机 Windows 宿主显式跳过，待 Linux 宿主复验；C11 的 SysV 跨 ABI 调用仅在 Win64 默认函数调用 `extern "sysv64"` 定义的内语言路径实跑，Linux 目标默认 SysV 路径与反向 SysV→Win64 调用未在宿主实跑；L2 前端 S2 用例已由 S3 解除跳过（L2 43/43）。
- `TC-0179`（`ADR-0053` S3）L2 自举前端沿用既有 Win64 代码生成模型（`--target=linux-x64` 经 `convert_masm_to_linux` + 垫片），其目标默认 ABI 为显式单一配置 `g_default_abi` 且本轮取 Win64（ADR-0053 决策 11，2026-12-27 用户裁定模型 C）：L2 的 `--target=linux-x64` 下 `"C"`/`DEFAULT` 仍解析为 Win64，与 C11 `--target=linux-x64` 的 SysV 默认不同；L2 对 Linux/GCC 互操作不宣称；L2 Linux 原生 SysV 运行时与默认切换另立切片（先 ADR 获批）。
- `TC-0198`（MAC-13）`.github/workflows/ci.yml` 的 `build-macos` job（`macos-15-intel`）仅在本机完成 YAML 结构解析与既有入口的本地复验；GitHub 托管 runner 上的实跑（Python 3.13 Intel 环境、Homebrew `ninja`/`nasm`/`bochs` 3.1、Tatum 源码构建与 Mach-O 运行策略）需 push 后由远端 CI 验证，待 MAC-14 收口复验。
- `TC-0211`（ADR-0055 S1（上））的 `std.sys` 探针与三平台实现仅在本机 macOS 实跑（`sys_darwin`：`__syscall6` 与 libSystem `_nanosleep`/`_getenv`/`_setenv` 路径）；`sys_linux.mtm` 与 `sys_win.mtm` 仅编译期接线与代码审查，未在 Linux/Windows 宿主实跑（`sys_win` 的 `*W` 与严格 `UTF-8 ↔ UTF-16LE`、Windows argv/env 与路径分隔符分支待 S4 实机验证；`tests/std_sys` 宿主侧校验按 POSIX 路径语义编写）；L2 库模块同名导出冲突（`BUG-099`）以 API 改名（`open_file` 等）规避，L2 侧修复另卡。
- `TC-0200`（`BUG-083` 第一类 27 条清零）仅在本机 macOS 11.7.11 实跑；Windows/Linux 宿主 `g_host_darwin=0` 下的 `path_sep_byte()`、`assemble_freestanding_one`、`b86_run_nasm`、module `.asm` 后缀与 Win32 `FindFirstFileA` 调用字面未改（按代码审查，待对应宿主 `python tools/verify.py --bootstrap` 复核）；Darwin 垫片 `FindFirstFileA` 固定 16 个 `DIR*` 槽（超出时返回 `-1`），`CreatePipe`/`CreateProcessA` 以 fd 作句柄并依赖 `_posix_spawn_file_actions_*`（macOS 11 libSystem 实测），其它 macOS 版本未实跑。

### 2.1 macOS 测试基线（MAC-12 后，2026-12-28 实测）

- **环境**：macOS 11.7.11（Darwin 20.6.0, x86_64）；`build/debug/matumc` 与 `build/release/matumc` 均为 Mach-O（`macho64` 链接）；`tatum` / `tatum-link` 由兄弟仓自动探测；Bochs 2.7（`/usr/local/bin/bochs`，调试器构建）；本机全量须用 Python 3.10（`/usr/bin/python3` 为 3.7.3，不支持 `write_text(newline=)`/`X | None`，会致 `resolve`/`git`/`lockwrite`/`outpath` 误报）；6 workers。
- **命令**：`python3 tools/test.py --compiler build/debug/matumc`（全量 47 套件）。
- **实测**：47 套件，**760 PASS / 0 FAIL**（计 760 例；Wall 174.1s；全部 47 套件全绿，含新增 `hosted_smoke` 3/3、`compiler_pkg` 21/21、`l2_tmp_isolation` 11/11、`bootstrap` 10/10；较 MAC-11 基线 757/0 +3，其余 46 套件逐项一致）。
- **对照**：后一基线轮次见 §1（MAC-12 快照）；Windows 对照基线命令不变：`python tools/verify.py --bootstrap`。

## 3. 复现命令

```sh
python tools/doctor.py               # 环境体检与上游 tatum 能力探针
python tools/verify.py --docs-only   # T0：文档与协作门禁
python tools/verify.py --fast        # T2：快速回归
python tools/verify.py               # T3：C11 全量并发验证
python tools/verify.py --bootstrap   # T4：C11 全量 + L2 12 模块固定点 + L2 0-Fail 复验
```

## 4. 维护规则

1. 本文件只保留最近 1~3 轮有效实测快照（≤ 24 KB）；旧记录归档至 [development-log.md](./development-log.md)。
2. 所有运行数字必须来自真实命令实测并注明日期，禁止凭记忆填写。