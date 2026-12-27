---
title: Matum 当前状态
doc_id: STATUS
version: 0.179
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-28
source_of_truth: true
---

# 当前状态

本文件是**最新运行数字的唯一出处**（`01-charter.md` §6、RISK-07），体积上限 24 KB。历史实测与变更流水已归档至 [development-log.md](./development-log.md)（append-only）。

## 1. 最近一次实测（2026-12-28）

- **MAC-04b / TC-0193 abi / os_primitives / defer / stack_phase / sys_exec / multimod 夹具按宿主目标平台化**（2026-12-28，改上述六套件 `test.py` 与 `tests/defer/stack_align.mtm`、`tests/stack_phase/stack_phase.mtm` 注释）：① `abi` 本地助手改调 `tr.asm_has_public`/`asm_func_label`/`asm_has_extern_fn`，`sysv64_stack_args` 用 `tr.asm_mem`，`section/dotted_data_init` 按 `object_format` 取节名（coff64 `.data.ro_after_init` / 其余 `.data.ro_init` 13 字节规避 Tatum Mach-O `OB003`），`err/*_nondefault_abi` 按 `default_abi` 反选（Win64 宿主 `sysv64` / SysV 宿主 `win64`），`sysv64_win64_preserve` 按宿主 ABI 分支（Win64 夹具不动；SysV 侧 `extern "win64"` + 裸函数快照 `r12/r13`，期望仍 `11\n111\n222`）。② `os_primitives` 函数体截取/`word` 内存操作数/`PUBLIC kernel_main` 改用 MAC-03 助手（含 L2 段）。③ `defer`/`stack_phase` 在 `arg_regs_int[0] != rcx` 宿主生成替换 `mov dword [rcx], eax`→`[rdi], eax` 的同文副本运行，夹具原文保留 Win64（BUG-076 结案）。④ `sys_exec` 非 Windows 宿主生成去 `cmd /c`、对不存在程序加 `2>/dev/null` 的副本，期望精确值 `0\n7\n127\n1\n1\n8\n109\n115`。⑤ `multimod/mtmi_emit` 中间汇编名按 `asm_ext`。红（macOS）：`abi` 31/48、`os_primitives` 22/26、`defer` 4/5、`stack_phase` 0/1、`sys_exec` 0/1、`multimod` 7/8（64/89）；绿：同命令 **89/89**（48/48、26/26、5/5、1/1、1/1、8/8）；全量 46 套件 **746 PASS / 11 FAIL**（757 例，Wall 109.1s；较 MAC-04 基线 721/36 +25，全绿套件 38→44；余 11 条 `compiler_pkg` 9 + `l2_tmp_isolation` 2 归 `MAC-11`）。Debug/Release 构建通过；`docs/09-operations.md` 0.22→0.23。**未验证面**：Windows/Linux 分支未在本机实跑（Windows 字面夹具/命令未变，待 Windows `python tools/verify.py` 复核）；`sys_exec` Linux 分支与 `defer`/`stack_phase` 副本生成同构登记。
- **MAC-04 / TC-0192 freestanding / extern_let / x64_os 夹具按宿主目标平台化**（2026-12-28，改 `tests/freestanding/test.py`、`tests/extern_let/test.py`、`tests/x64_os/test.py`、`tests/scripts/bochs_caps.py`，新增 `get_bochs_rom_dir`）：① `freestanding` 的 `PUBLIC`/`EXTERN memcpy:PROC` 断言改用 MAC-03 助手 `asm_has_public`/`asm_has_extern_fn`（覆盖 `matum_public(...)`/`extern`）；`tatum_coff64_obj` 按 `object_format` 分支（COFF64 保持 `0x8664`；macOS 断言 Mach-O 64 `0xfeedfacf` + cputype `0x01000007` + filetype 1）；`naked_and_port_io` 夹具 `20h`→十进制 `32`（两方言均合法，BUG-081 结案）。② `extern_let` 按 `asm_syntax` 分支：Windows 保留 `EXT_ASM` MASM 原文与 `link.exe` 命令逐字节不变；Tatum 宿主新增同值 `EXT_ASM_TATUM`（`global`+`db/dw/dd/dq`）、`tatum --syntax=tatum -f <object_format>`、`tatum-link -e kernel_main`，后缀取能力表；`EXTERN/PUBLIC` 契约映射为等价 `asm_has_extern`/`asm_has_public`。③ `x64_os` 非 COFF 宿主内核编译追加 `--object-format=win64`（产出 COFF64 + Win64 ABI 与 `isr.obj` 链接出 PE32+，引导器零改动）；`bochs_caps.get_bochs_rom_dir()` 探测 Homebrew `share/bochs` ROM 目录（Windows 仍首选 `dirname(bochs)`）。红（macOS）：`freestanding` 20/28、`extern_let` 17/23、`x64_os` 0/1；绿：`tools/test.py --compiler build/debug/matumc -c freestanding,extern_let,x64_os` → **`freestanding` 28/28、`extern_let` 23/23、`x64_os` 8/8**；全量 46 套件 **721 PASS / 36 FAIL**（757 例，Wall 106.5s；较 MAC-05 基线 699/51 +22 通过：`freestanding` +8、`extern_let` +6、`x64_os` 0/1→8/8 即 +8（1 条转绿 + 7 条 boot 用例随构建通过展开，用例数 +7）；全绿套件 35→38；其余 43 套件逐项一致）；Debug/Release 构建通过；`docs/09-operations.md` 0.21→0.22。**未验证面**：Windows/Linux 三套件未实跑（Windows 分支命令与断言字面保持）；`x64_os_l2` 仍既有 skip（归 `MAC-11`）；`l2_tmp_isolation` 2、`compiler_pkg` 9 归 `MAC-11`；余 25 条夹具失败归另开的 `TC-0193`（`MAC-04b`，Draft）。
- **MAC-05 / TC-0191 Bochs 配置方言探测与 git 工具缺失错误映射**（2026-12-28，新增 `tests/scripts/bochs_caps.py`，改 `tests/rom8086/test.py`、`tests/x64_os/test.py`、`src/platform/macos/platform_macos.c`、`src/platform/linux/platform_linux.c`）：① `get_bochs_caps()` 运行时探测 `port_e9_hack` 方言（依次试 `enabled=1, all_rings=1` 与 `enabled=1`，输出含 `port_e9_hack directive` 判拒；Bochs 2.7 对 `all_rings` 报 `wrong # args` 后 SIGSEGV）与 `--help` 是否列 `-rc`（调试器构建）；不可启动时 `e9_line=None` 不误判；`rom8086`/`x64_os` 按探测结果生成配置并在需要时每用例/每 boot_dir 写独立 `continue rc`（内容 `c\n`）追加 `-rc`。② 两 POSIX 平台层 `platform_run_capture()` 增 `FD_CLOEXEC` 错误管道：`execvp`/`chdir` 失败写标记，父进程读满 `int` 即收割子进程返回 `-1`（原折叠为 `_exit(127)` 被 `git_err` 误报 `git command failed`）；`fetch.c` 未改，两平台同构。红：`rom8086` 8/16、`git` 7/8；`bochs_caps.get_bochs_caps('/opt/homebrew/bin/bochs')` 曾因探针把启动失败当接受而误报 `all_rings`（已修：`_run_capture` 以 `rc=None` 区分启动失败）。绿（macOS，Bochs 2.7，`/usr/local/bin/bochs`）：探针返回 `{'e9_line': 'port_e9_hack: enabled=1', 'e9_dialect': 'minimal', 'needs_continue_rc': True}`；`tools/test.py --compiler build/debug/matumc -c git,rom8086` → `git` **8/8 PASS**、`rom8086` **16/16 PASS**（24/24，Wall 2.2s）；`x64_os` 仍 `0/1`（构建第 5 步 `tatum-link` 失败，归 `MAC-04`）；Debug/Release 构建成功（唯一告警为既有 `src/utils.h:22` `-Wcomment`）。全量 46 套件 **699 PASS / 51 FAIL**（750 例，Wall 126.9s；较 MAC-09 基线 690/60 仅 `rom8086` +8、`git` +1，其余 44 套件逐项一致）。**未验证面**：Linux 平台层改动未在本机实跑（与 macOS 同构，代码审查）；Bochs 3.1（Windows）分支未在本机实跑，首个候选取值与改前逐字节一致，由 Windows 基线回归保证。
- **MAC-03 / TC-0190 测试宿主能力查询层与 `meta.json` 覆写约定**（2026-12-28，`tests/scripts/test_runner.py`、`tools/test.py`、`docs/process/dev-test-playbook.md` 0.5）：新增 `HOST_CAPS_ENV`/`HOST_CAPS_FIELDS`、`detect_host_caps(platform_name=None)`（Windows 取值与改造前硬编码逐项一致）、`apply_host_caps_override`、`get_host_caps`（读 `MATUM_HOST_CAPS` JSON，非法回退、未知键忽略）；`tools/test.py` 向每个套件子进程下发最终能力表并按套件 `meta.json` 的可选 `host_caps` 对象覆写；新增等价形态断言助手 `asm_has_public`/`asm_has_extern`/`asm_has_extern_fn`/`asm_func_label`/`asm_func_body`/`asm_mem`，`EXE_EXT` 由能力表派生（值不变）。红：`hasattr(tr,'get_host_caps'), hasattr(tr,'detect_host_caps')` → `False False`，`grep -c MATUM_HOST_CAPS tests/scripts/test_runner.py tools/test.py` → `0`。绿：同命令 `True True`；本机 `get_host_caps()` → `darwin/macho64/tatum/.o/.s//sysv64/[rdi,rsi,rdx,rcx,r8,r9]/_start/:/['/bin/sh','-c']`；合成 `win32`/`linux` 表与旧硬编码一致；覆写、非法 JSON 回退、未知键忽略、真实 Tatum `-S` 输出与 MASM 样本上的助手判定均通过；回归 `basics` 11/11、`outpath` 16/16。**未验证面**：Windows/Linux 宿主未实跑（合成表 + 代码审查，待对应宿主复验）；本卡只提供能力查询与助手，套件迁移归 `MAC-04`。

- *更早轮次（TC-0179 及以前）实测快照已归档至 [development-log.md](./development-log.md)。*

## 2. 未验证面

- Linux 全量语言套件尚未在 CI 上自动化跑通（见 [toolchain-capabilities.md](../reference/toolchain-capabilities.md)）；`TC-0164` 的 C11 SysV `i128`/`u128` 参数/返回路径已按 `LLD` §3 契约实现，但本机 Windows 宿主仅实跑 Win64 MASM 路径，SysV 路径待 Linux 宿主复验。
- macOS x86_64 hosted 目标已按 ADR-0054（2026-12-27 接受）立项、实施中（见 [macos-hosted-target-plan.md](./macos-hosted-target-plan.md)），未落地前不得宣称可用；当前实测基线见 §2.1。
- `TC-0187`（MAC-07）与 `TC-0188`（MAC-08）的 macOS Darwin 代码生成、运行时与垫片仅在本机实跑；Windows/Linux 未在本机构建/运行（Windows 汇编仅代码审查确认 `op.struct_name` 字段的消费点在 SysV 路径；Linux 发射文本以「临时强制 `CODEGEN_GAS` 开关 + 7 份样例 `-S` 与改前逐字节一致」替代，临时开关已回滚未入库；Linux `gas_file_trailer` 的 `SetEnvironmentVariableA`/`GetTickCount`/`Sleep`/`GetLastError` 与 `CreateProcessA` 合并 envp 改动未实跑，待 Linux CI 复验）。Darwin `CreateProcessA` 经 libSystem `_posix_spawn` 动态导入实现（仅 `call CreateProcessA` 出现时动态化，其余静态 Mach-O）；`sys_exec/exec_and_io` 夹具写死 `cmd /c` 的 macOS 失败已由 `TC-0193` 转绿；剩余 Win32 垫片空桩见 BUG-077 / RISK-29；`tatum-link` 含 `.bss` 时的 `__LINKEDIT` 重叠缺陷仍以 BSS 并入 `.data` 临时规避（已发 `tatum/.ai/inbox/` 交接单，RISK-28）；`MAC-03`/`MAC-05`/`MAC-09` 已收口（见 §1）；夹具平台化（`MAC-04`/`MAC-04b`）已收口（见 §2.1），L2 前端（`MAC-10`/`MAC-11`）仍待后续切片。
- `TC-0189`（MAC-09）的内联汇编 Tatum 渲染、路径上限诊断与 `outpath` 后缀长度已在本机实跑；Windows/Linux 未在本机构建/运行（MASM 分支与 `src/main.c` 变参修正按代码审查，Linux GAS 与 Darwin 共用 `is_tatum_target` 判定）。`asm {}` 的 `push r11` 规避与后端自身 5 处 `[rel ..., imm]` 依赖 tatum 修复（BUG-080 / RISK-30，交接单已发）；`freestanding/naked_and_port_io` 的夹具 MASM 立即数后缀（BUG-081）已由 `TC-0192` 收口；本机 `python3 tools/verify.py` 因已知宿主缺口失败（现为 11 条，见 §2.1）。
- `TC-0190`（MAC-03）的宿主能力表与 `meta.json` 覆写约定仅在本机 macOS 实跑；Windows/Linux 宿主上的 `detect_host_caps()` 取值以合成平台表核对与代码审查替代，未在真实宿主实跑（待对应宿主复验）；套件断言迁移已由 `TC-0192`/`TC-0193` 完成（见 §2.1）。
- `TC-0191`（MAC-05）的 POSIX `platform_run_capture()` 错误管道改动在同一份源码镜像应用于 macOS 与 Linux，本机仅实跑 macOS；Bochs 方言与 `-rc` 探测在本机 Bochs 2.7（Homebrew 调试器构建）实跑，Bochs 3.1（Windows）分支未实跑，其首个候选取值与原配置逐字节一致。
- `TC-0192`（MAC-04）的 `freestanding`/`extern_let`/`x64_os` 平台化仅在本机 macOS 实跑；Windows 分支保留原 MASM/COFF64/`link.exe` 命令与断言字面（按代码审查，待 Windows `python tools/verify.py` 复核）；Linux 宿主 `extern_let` 的 Tatum/ELF64 分支与 `x64_os` 的 `--object-format=win64` 条件分支未实跑（同构登记）；`x64_os_l2` 仍因 `bootstrap/l2_stage3.exe` 缺失跳过（归 `MAC-11`）。
- `TC-0193`（MAC-04b）的六套件平台化仅在本机 macOS 实跑；Windows 分支保留原夹具/命令/断言字面（`abi` 节名 `.data.ro_after_init`、`err/*` 用 `sysv64`、`sys_exec` 走 `cmd /c` 原用例、`defer`/`stack_phase` 直跑原夹具、`multimod` 用 `.asm`），待 Windows `python tools/verify.py` 复核；Linux 宿主 `sys_exec` 非 Windows 分支、`defer`/`stack_phase` 副本生成、`abi` 的 SysV 夹具（`sysv64_win64_preserve` 的 `r12/r13` 快照）未在 Linux 实跑（与 macOS 同构登记）；`abi/extern_abi/linux_interop_fixture` 既有 Linux 跳过条件未动。
- `tools/bootstrap.py` 的 Linux 分支需在 Linux 宿主环境复验。
- `TC-0168` 的 `#[linker_symbol]` 地址差值用例在本机通过外部汇编相邻 `PUBLIC` 符号模拟链接脚本边界符号；真实 GNU ld ELF 链接脚本场景待 Linux 宿主复验。
- `TC-0172` 的 Linux 目标 `panic` 默认输出与终止序列（C11 GAS 分支、L2 的 MASM→Linux 转换与 `ExitProcess` / `GetStdHandle` / `WriteFile` shim）已按 `LLD` §2 / §3 实现，但本机为 Windows 宿主，仅实跑 MASM 路径，Linux 路径待 Linux 宿主复验；Atalanta 静态用户程序的 `sys_exit(101)` 终止序列只做了汇编断言，未在内核上实跑。
- `TC-0174` 的 Linux 后端 `platform_build_from_asm` 实现（`src/platform/linux/linux_asm.c` 的 `linux_build_from_asm` 与 `src/platform/linux/platform_linux.c` 的分派，覆盖 EXE / OBJ / OBJ_WIN64 / KEX 与 ROM 共用的 `rom8086_build_from_asm`）已按 `ADR-0052` 落地，但本机为 Windows 宿主，未在 Linux 宿主构建与实跑，待 Linux 复验（RISK-02）；Windows 侧实测见 §1 首条。
- `TC-0177`（`ADR-0053` S1）自定义节发射采用 Tatum `section NAME(...)` 语法，`MATUM_TOOLCHAIN=msvc`（ml64 回退路径）不支持；节名内部点号（如 `.text.boot`）已随 Tatum `TC-454` 由 `TC-0180` 放宽并双前端实测通过；`extern "<abi>"` C11 与 L2 已分别由 `TC-0178`（S2）与 `TC-0179`（S3）落地（未验证面见下条）。
- `TC-0178`（`ADR-0053` S2）Linux/GCC 互操作夹具（`tests/abi/linux_fixtures/`，`extern "C"`/`"sysv64"` 与 C 侧互调）只在 Linux 宿主执行，本机 Windows 宿主显式跳过，待 Linux 宿主复验；C11 的 SysV 跨 ABI 调用仅在 Win64 默认函数调用 `extern "sysv64"` 定义的内语言路径实跑，Linux 目标默认 SysV 路径与反向 SysV→Win64 调用未在宿主实跑；L2 前端 S2 用例已由 S3 解除跳过（L2 43/43）。
- `TC-0179`（`ADR-0053` S3）L2 自举前端沿用既有 Win64 代码生成模型（`--target=linux-x64` 经 `convert_masm_to_linux` + 垫片），其目标默认 ABI 为显式单一配置 `g_default_abi` 且本轮取 Win64（ADR-0053 决策 11，2026-12-27 用户裁定模型 C）：L2 的 `--target=linux-x64` 下 `"C"`/`DEFAULT` 仍解析为 Win64，与 C11 `--target=linux-x64` 的 SysV 默认不同；L2 对 Linux/GCC 互操作不宣称；L2 Linux 原生 SysV 运行时与默认切换另立切片（先 ADR 获批）。

### 2.1 macOS 测试基线（MAC-04b 后，2026-12-28 实测）

- **环境**：macOS 11.7.11（Darwin 20.6.0, x86_64）；`build/debug/matumc` 与 `build/release/matumc` 均为 Mach-O（`macho64` 链接）；`tatum` / `tatum-link` 由兄弟仓自动探测；Bochs 2.7（`/usr/local/bin/bochs`，调试器构建）；6 workers。
- **命令**：`PATH=<tatum>/bin:$PATH MATUM_LIB_PATH=$PWD/src/lib python3 tools/test.py --compiler build/debug/matumc`（全量 46 套件）。
- **实测**：46 套件，**746 PASS / 11 FAIL**（计 757 例；Wall 109.1s）。
  - **全绿 44 套件**：`abi` 48/48、`allocator` 17/17、`arrays` 10/10、`asm` 12/12、`basics` 11/11、`bootstrap` 10/10、`checksum` 6/6、`class` 16/16、`control_flow` 1/1、`datatypes` 46/46、`defer` 5/5、`depspec` 44/44、`depverify` 17/17、`extern_let` 23/23、`fetch` 16/16、`freestanding` 28/28、`functions` 21/21、`generics` 51/51、`git` 8/8、`io` 3/3、`ir_ssa` 14/14、`jsonc` 6/6、`layout` 13/13、`libpath` 12/12、`limits` 7/7、`lockfile` 19/19、`lockwrite` 16/16、`manifest` 17/17、`memory` 15/15、`modules` 24/24、`multimod` 8/8、`must_use` 5/5、`os_primitives` 26/26、`outpath` 16/16、`panic` 16/16、`refs` 23/23、`registry` 19/19、`resolve` 39/39、`rom8086` 16/16、`stack_phase` 1/1、`strings` 2/2、`sys_exec` 1/1、`unsafe` 9/9、`x64_os` 8/8。
  - **部分通过 2 套件**：`compiler_pkg` 12/21、`l2_tmp_isolation` 9/11。
- **11 条失败归因（全部归 `MAC-11`）**：
  - `compiler_pkg` 9 条：`compile_run_hello`/`compile_run_fib`/`compile_run_sys`/`compile_run_abi`/`direct_o_hello`/`multifile_link`/`self_compile_fixed_point`/`compile_run_modern`/`manifest_self_build` 需 Win64 MASM/kernel32 工具链与自举固定点，归 `MAC-10`/`MAC-11`；
  - `l2_tmp_isolation` 2 条：`manifest_mtmi_contract_preserved`（期望 `app.asm`/`core_mod.asm`/`pkg_ok.exe`，macOS 产出 `app.s`/`core_mod.s`/`pkg_ok`）、`explicit_S_default_asm_preserved`（期望 `HelloWorld.asm`，实际 `HelloWorld.s`）——夹具写死 `.asm`/`.exe` 命名，按计划 §4 归 `MAC-11`。
- **对照**：MAC-04 基线 721 PASS / 36 FAIL（757 例）→ 本表 746/11（+25：`abi` +17、`os_primitives` +4、`defer` +1、`stack_phase` +1、`sys_exec` +1、`multimod` +1；全绿 38→44 套件；其余 40 套件逐项一致）。Windows 对照基线命令不变：`python tools/verify.py --bootstrap`。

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
