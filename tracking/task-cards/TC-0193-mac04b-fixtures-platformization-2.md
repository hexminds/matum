---
card_id: TC-0193
title: MAC-04b abi/os_primitives/defer/stack_phase/sys_exec/multimod 夹具按宿主目标平台化（二组）
level: L2
status: Done
owner: funnyddq
created: 2026-12-28
related_fr: [FR-13, FR-20, FR-30]
related_adr: [ADR-0054, ADR-0053, ADR-0040, ADR-0022]
related_task: [TC-0190, TC-0192]
---

# TC-0193 MAC-04b 夹具平台化二组（abi / os_primitives / defer / stack_phase / sys_exec / multimod）

## 目标

在 **Windows 行为逐字节不变** 的前提下，把 `MAC-04` 三套件之外、同属「夹具按 Windows 宿主/目标写死」的 6 个套件、**25 条** macOS 失败按宿主能力（`tests/scripts/test_runner.py` 的 `get_host_caps()` 与 `asm_*` 助手，MAC-03）平台化，使六套件在 macOS 与 Windows 均全绿：

| 套件 | macOS 现状 | 失败根因（2026-12-28 实测） |
| --- | --- | --- |
| `abi` | 31/48（17 失败） | 12 条符号/操作数形态断言只认 MASM（`PUBLIC`/`PROC`/`qword ptr`）；`section/dotted_data_init` 节名 `.data.ro_after_init`（19 字节）超 Taste Mach-O 节名 15 字节上限报 `OB003`；2 条 `err/*_nondefault_abi` 把 `extern "sysv64"` 当非默认 ABI（macOS 默认即 SysV）；`extern_abi/sysv64_win64_preserve` 夹具把 `rcx`/`rdx` 当裸函数参数寄存器且假设 Win64 默认 ABI |
| `os_primitives` | 22/26（4 失败） | 2 条 asm 审计用 `matum_fn_probe PROC..ENDP` 截取函数体、要求 `word ptr`；2 条 freestanding 断言 `PUBLIC kernel_main` |
| `defer` | 4/5（1 失败） | `stack_align.mtm` 的 `#[naked] probe_rsp` 写死 Win64 首参寄存器 `rcx`（macOS SysV 为 `rdi`，实际退出 `-11`） |
| `stack_phase` | 0/1（1 失败） | `stack_phase.mtm` 同上写死 `rcx`（实际退出 `-10`） |
| `sys_exec` | 0/1（1 失败） | 夹具写死 `cmd /c exit 0` / `cmd /c exit 7` / 不存在程序期望 `-1`；Darwin `CreateProcessA` 垫片走 `/bin/sh -c`，实测输出 `127\n127\n127\n1\n1\n8\n109\n115`（文件 I/O 三行 8/109/115 已正确） |
| `multimod` | 7/8（1 失败） | `mtmi_emit` 断言每模块中间汇编名 `core_mod.asm`/`app.asm`；macOS 宿主 `asm_ext=.s`，实际产出 `core_mod.s`/`app.s`（`coreMtmi=True appMtmi=True coreAsm=False appAsm=False`） |

> 授权依据：用户 2026-12-28「同意另开TC-193」（回应上一轮「其余约 22 条…建议另开 `TC-0193`」）；同日「继续开发」确认按本卡五要素开工；`TC-0190`（MAC-03）与 `TC-0191`（MAC-05）、`TC-0192`（MAC-04）已提交（`9868cee`、`5eb5a20`）。本卡状态 `Done`。上一轮口头的「约 22 条」为估算，逐条核对后精确为 **25 条**。

## 依据（原文引用）

- `docs/plan/macos-hosted-target-plan.md` §4 表 `MAC-04` 只列 `tests/freestanding/`、`tests/extern_let/`、`tests/x64_os/`（`TC-0192`）；本卡为同表新增的 `MAC-04b` 行（本次同步）。
- 同文件 §4 表 `MAC-11`：「`compiler_pkg` 全绿…；`tests/l2_tmp_isolation/`、`tests/bootstrap/` 等 L2 执行类套件在 macOS 全绿」——因此 `l2_tmp_isolation`（2 条）与 `compiler_pkg`（9 条）仍在 `MAC-11` 范围外，本卡不碰。
- 同文件 §5 P1：「为每个平台保留强度等价的断言（魔数/符号风格/链接参数由宿主决定），禁止用 `skip` 绕过」；§7 风险表同理。
- `docs/plan/status.md` §2.1 基线（2026-12-28，全量 46 套件 699 PASS / 51 FAIL）：本卡覆盖其中 25 条（`abi` 17、`os_primitives` 4、`defer` 1、`stack_phase` 1、`sys_exec` 1、`multimod` 1）；`TC-0192` 覆盖 15 条（`freestanding` 8、`extern_let` 6、`x64_os` 1）；余 11 条归 `MAC-11`。
- 本机探针（2026-12-28，macOS 11.7.11 x86_64 / Tatum release / `build/debug/matumc`，`MATUM_LIB_PATH=src/lib`；逐条原始输出见 `SESSION-20261228-05.md`）：
  - `abi`：`-S` 为 Tatum 形态 `matum_public(<sym>)`/`<sym>:`/`    call <sym>`，`sysv64_stack_args` 读 `qword [rbp + 16]`/`[rbp + 24]`（无 `ptr`）；`extern "sysv64"` 改 `extern "win64"` 后 `matumc -o` 退出 1 并报 `cannot use function 'f_addr' with non-default ABI 'win64' as a function pointer`。
  - `section/dotted_data_init`：`-S` 成功，汇编报 `tatum: error[OB003]: section name '__data.ro_after_init' is longer than 15 characters in Mach-O`；换 `.data.ro_init`（13 字节）后编译运行输出 `88` 退出 0。
  - `os_primitives`：`tr.asm_func_body(asm, "probe")` 取到 Tatum 函数体，含 `mov word [r11], ax`/`mov word [rbp - 24], ax`（`tr.asm_mem("word", "")` 命中）与 `lock xchg`/`lock xadd`/`lock cmpxchg`/`mfence`/`sete` 且无 `call `；`--target=x64-freestanding -S` 输出 `matum_public(kernel_main)`。
  - `defer`/`stack_phase`：探针 `mov dword [rcx], eax` 换 `[rdi]` 后两夹具输出与各自 `ExpectOutput` 逐值一致（退出 0）。
  - `abi/extern_abi/sysv64_win64_preserve`（SysV 侧）：`extern "win64"` + 裸函数 `snapshot()` 写 `mov qword [out1], r12`/`[out2], r13`，`main` 置 `r12=111`/`r13=222` 后调用 `win_clobber(5, 6)` 与 `snapshot()`，实测 `-S` 成功（`mov qword [rel out1], r12`、`    call win_clobber`）、运行输出 `11\n111\n222` 退出 0；`r12/r13` 未被编译器临时破坏，契约方向成立。
  - `sys_exec`：原夹具 stdout `127\n127\n127\n1\n1\n8\n109\n115`（后三行文件读写正确）；非 Windows 无 `cmd /c`，`/bin/sh -c` 缺命令退出码 127、诊断写 stderr。
  - `multimod/mtmi_emit`：`pkg_ok` 退出 0、`.mtmi` 断言通过，仅每模块中间汇编为 `core_mod.s`/`app.s`。

## 变更级别与理由

**L2**：跨 6 个套件的断言契约、夹具生成方式与编译错误期望按宿主能力参数化，触及测试公共约定；不改生产代码、不改公开契约/CLI/IR。按 `AGENTS.md` §6.2 跨模块取 L2。要求：每平台保留原语义强度的断言、不得新增 `skip`、不得删用例；红→绿证据入卡。

## 加载的上下文

- [x] `AGENTS.md`、`docs/plan/macos-hosted-target-plan.md` §2.2、§4、§5、§7
- [x] `tests/scripts/test_runner.py`（`get_host_caps` / `asm_has_public` / `asm_has_extern` / `asm_has_extern_fn` / `asm_func_label` / `asm_func_body` / `asm_mem`）
- [x] `tests/abi/test.py`（自带的 `has_func_label`/`has_public_sym`/`find_func_def`/`has_data_label`/`find_global_def`/`call_sym` 与 `run_positive`/`run_compile_error`）
- [x] `tests/os_primitives/test.py`、`tests/defer/test.py` + `stack_align.mtm`、`tests/stack_phase/test.py` + `stack_phase.mtm`、`tests/sys_exec/test.py` + `exec_and_io.mtm`、`tests/multimod/test.py`
- [x] `src/backend/backend_gas.c`（Darwin `CreateProcessA` 的 `/bin/sh -c` 垫片）、`src/lib/sys.mtm`（`sys_exec` 失败语义）、`docs/plan/status.md`

## 允许改动的文件（白名单）

- `tests/abi/test.py`（本地助手改调 `test_runner.asm_*`；`dotted_data_init` 与 `err/*_nondefault_abi`、`sysv64_win64_preserve` 夹具按宿主能力参数化）
- `tests/os_primitives/test.py`（函数体截取与内存操作数形态改助手；`PUBLIC kernel_main` 断言改助手）
- `tests/defer/test.py`、`tests/defer/stack_align.mtm`（仅探针寄存器记号注释）
- `tests/stack_phase/test.py`、`tests/stack_phase/stack_phase.mtm`（同上）
- `tests/sys_exec/test.py`（按宿主生成临时夹具副本与期望；原 `tests/sys_exec/exec_and_io.mtm` 只读不改）
- `tests/multimod/test.py`（`core_asm`/`app_asm` 文件名按 `asm_ext` 构造）
- `docs/09-operations.md`、`docs/plan/status.md`（实测与坑表；各自升版）
- `.ai/task-cards/TC-0193-mac04b-fixtures-platformization-2.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-05.md`、`.ai/sessions/INDEX.md`
- `.ai/handoff-practices.md`、`.ai/bug-log.md`（BUG-076、BUG-081 之外本次新结项如有）
- `docs/site/`（生成物）

## 明确禁止

- 不改 `src/**`、`compiler/**`、`tools/**`、`tests/scripts/test_runner.py`（只消费 MAC-03 能力层；若探针暴露生产代码缺口——例如 Darwin 跨 ABI 调用真破坏调用方寄存器——**停手记账并回报**，不扩权）。
- 不改 `tests/l2_tmp_isolation/**`、`tests/compiler_pkg/**`、`tests/freestanding/**`、`tests/extern_let/**`、`tests/x64_os/**`（分别归 `MAC-11`/`TC-0192`）。
- 不新增任何 `skip`（含平台条件跳过）；不删用例；不放宽任何断言。按宿主替换的期望值必须与原值语义等价且逐字节精确（见五要素 1）。
- 不改 `tests/abi/linux_fixtures/**` 与既有 `extern_abi/linux_interop_fixture` 的 `skip` 条件（保持原样）。
- 不改兄弟仓 `tatum`；未获授权不执行 `git add` / `git commit` / `git push`。

## 设计方案（五要素）

1. **改动点与文件**
   - `tests/abi/test.py`
     - 顶部 `sys.path.insert(0, os.path.join(root, "tests", "scripts"))` + `import test_runner as tr`，`CAPS = tr.get_host_caps()`。
     - 本地助手改为委托：`has_public_sym(asm, sym) → tr.asm_has_public(asm, sym)`；`has_func_label(asm, sym) → tr.asm_func_label(asm, sym)`；`call_sym(asm, sym)` 保留（Tatum 输出 `    call <sym>` 与 MASM 同形，实测命中）；`has_data_label` 增加 `\n{sym}:\n`（已有）与 `matum_public` 无关；`find_global_def` 已含 `{sym}:\n` 无需改。这样覆盖 12 条符号/操作数断言（`export_name/function`、`export_name/global`、`section/export_combined`、`sysv64_i64_args`、`sysv64_floats`、`sysv64_i128`、`sysv64_struct_direct`、`sysv64_struct_sret`、`sysv64_naked`、`efiapi_c_win64_defs`、`c_export_module`、`decl_only_sysv64`），其中 `c_export_module` 的 `EXTERN c_mod_add:PROC` 分支改 `tr.asm_has_extern_fn(asm, "c_mod_add")`（或保留与原逻辑等价的 `has_func_label && has_public_sym` 命中即可）。
     - `extern_abi/sysv64_stack_args`：`"qword ptr [rbp + 16]"`/`"qword ptr [rbp + 24]"` 改 `tr.asm_mem("qword", "[rbp + 16]")` / `tr.asm_mem("qword", "[rbp + 24]")`（MASM 还原 `qword ptr [rbp + 16]`，Tatum 为 `qword [rbp + 16]`）。
     - `section/dotted_data_init`：按宿主选节名 `sec = ".data.ro_after_init" if CAPS["object_format"] == "coff64" else ".data.ro_init"`，夹具源码用 `#[section("{sec}")]`，断言 `f"section {sec}(write, alloc)\n"` 且 `find_global_def(asm, "cfg_val")` 在其之后；Windows 字面不变，macOS 用 13 字节节名规避 Tatum Mach-O `OB003`（期望值仍 `88`、`rc=0`），并在用例 desc 中保留「dotted data init section before cfg_val」语义。`section/dotted_code`/`dotted_bss`/`dotted_num_segment` 均为 ≤15 字节节名，实测已通过，不动。
     - `err/address_nondefault_abi`、`err/cast_nondefault_abi`：`foreign = "win64" if CAPS["default_abi"] == "sysv64" else "sysv64"`；夹具代码 `extern "{foreign}" function f_...`，期望诊断 `f"cannot use function 'f_...' with non-default ABI '{foreign}'"`。Windows 落到原 `sysv64` 与原文案；macOS 落到 `win64`（实测诊断已含）。
     - `extern_abi/sysv64_win64_preserve`：按 `CAPS["default_abi"]` 生成夹具与断言。
       - `win64`（Windows）：现有夹具与断言逐字节保留（`extern "sysv64"`、裸函数参数 `rcx`/`rdx`、断言 `call sysv_clobber` + `movdqu` + `xmm6` + `xmm15`、期望 `11\n111\n222`）。
       - `sysv64`（macOS/Linux）：对称契约——默认 ABI 调用方在调用**非默认**（`extern "win64"`）函数前后，自己的被调者保存寄存器 `rbx/rbp/r12-r15` 不被破坏；夹具改为 `extern "win64" function win_clobber(a: i64, b: i64): i64 { return a + b; }`，裸快照 `snapshot()` 用 `mov qword [out1], r12` / `mov qword [out2], r13`（实测 `mov qword [out1], <reg>` 内联汇编可编译运行），`main` 内联汇编设 `mov r12, 111` / `mov r13, 222` 后调用 `win_clobber(5, 6)`、`snapshot()`，打印 `r/out1/out2`，期望仍 `11\n111\n222`；汇编断言为 `call_sym(asm, "win_clobber")` 且生成汇编中不存在以 `r12`/`r13` 作为调用后临时破坏的迹象——更准确的可判定断言：`call win_clobber` 存在 + 夹具自身 `mov r12, 111`/`mov qword [out1], r12` 原文保留在 `-S` 输出 + 运行结果三值正确（若实现阶段探针显示编译器会占用 `r12/r13` 作为临时寄存器而破坏之，则停手按「明确禁止」条款记账回报，不擅自修 `src/`）。本项是本卡唯一需要实现阶段再探针确认的断言候选，其余 24 条事实已定。
     - `run_positive`/`run_compile_error` 的 `out.asm`/`out.exe` 为显式 `-c`/`-o` 路径名，跨宿主可用，不改。
   - `tests/os_primitives/test.py`
     - 顶部使用 `tr`；`asm_single_mov_no_call`：函数体改 `body = tr.asm_func_body(asm_txt, "probe").lower()`（覆盖 `matum_fn_probe PROC..ENDP` 与 Tatum `probe:` 两种；去掉手写 `fn_open/fn_close` 分支），`has_mov` 改 `tr.asm_mem("word", "") in body`（MASM 得 `word ptr `，Tatum 得 `word `），`"call " not in body` 不变。
     - `asm_atomic_seq`：同样用 `tr.asm_func_body(asm_txt, "probe").lower()`；`need = ["lock xchg", "lock xadd", "lock cmpxchg", "mfence", "sete"]` 与 `"call " not in body` 不变（Tatum 实测全部命中）。
     - `freestanding_compile` / `freestanding_atomic`：`"PUBLIC kernel_main" in txt` 改 `tr.asm_has_public(txt, "kernel_main")`；`ExitProcess`/`matum_start` 负向断言、`lock xadd`/`mfence`、`has_kernel_main` 实际串展示保持；用例 desc 不变。
   - `tests/defer/test.py` 与 `tests/stack_phase/test.py`
     - 在运行 `stack_align` / `stack_phase` 用例前，若 `CAPS["arg_regs_int"][0] != "rcx"`（如 POSIX `rdi`），读夹具源码把 `mov dword [rcx], eax` 替换为 `mov dword [<arg0>], eax` 写入 `tests/_test_tmp/<suite>/...` 临时 `.mtm`，用该临时文件跑同一 `TEST_CASES` 条目（`File` 指向副本，`Name`/`ExpectOutput` 不变）；Windows 直接跑原夹具，零改动。夹具文件注释更新为「`probe_rsp` 首参寄存器按宿主默认 ABI（Win64 `rcx` / SysV `rdi`），由 test.py 生成宿主副本」。
     - 其余 4 条 `defer` 用例不经过替换，照旧。
   - `tests/sys_exec/test.py`
     - `CAPS = tr.get_host_caps()`；Windows 分支使用现有 `TEST_CASES`（`cmd /c exit 0` 等与期望 `0\n7\n-1\n1\n1\n8\n109\n115` 逐字节不变）。
     - 非 Windows 分支：读 `tests/sys_exec/exec_and_io.mtm`，把 `sys_exec("cmd /c exit 0")` → `sys_exec("exit 0")`、`sys_exec("cmd /c exit 7")` → `sys_exec("exit 7")`、`sys_exec("non_existent_matum_tool_12345.exe")` → `sys_exec("non_existent_matum_tool_12345.exe 2>/dev/null")`（重定向该命令的 shell 诊断到 `/dev/null`，保持 stdout 通道纯），写临时 `.mtm`；期望输出改为 `0\n7\n127\n1\n1\n8\n109\n115`（POSIX shell 对不存在命令的约定退出码 127，精确值而非模糊匹配；前两条 0/7 与后三行 8/109/115 不变）。Windows 行为不变；Linux 宿主同样按 `shell_argv` 走此分支（仅代码审查 + 同构登记）。
   - `tests/multimod/test.py`
     - `mtmi_emit`：`core_asm = mtmi_dir / f"core_mod{CAPS['asm_ext']}"`、`app_asm = mtmi_dir / f"app{CAPS['asm_ext']}"`；desc/actual 中的 `.asm` 文案按实际后缀展示；`-c pkg_ok.asm` 显式输出名与 `pkg_ok{tr.EXE_EXT}` 已由能力表派生；内容断言（`core_compute`/`Pair`/`main`、`helper_add`/`secret_bias` 不泄漏）不变。
   - 文档：`docs/09-operations.md` §4 坑表补「Tatum Mach-O 节名 ≤15 字节（`OB003`）→ 夹具用短节名」「Tatum 内联汇编 `[sym]` 写全局」「POSIX 下 `sys_exec`/`CreateProcessA` 走 `/bin/sh -c`，缺命令返回 127」；`.ai/bug-log.md` 记 BUG-076（naked 探针寄存器）与 `tests/**` 平台化结项，若 `sys_exec` 第三项是夹具契约而非实现缺口则不改实现只记说明；`status.md` 记红/绿与全量口径。

2. **技术取向**：全部消费 MAC-03 的 `get_host_caps()` 与 `asm_*` 助手；Windows 分支落到改前完全相同的字面夹具/断言/命令（不靠改期望输出换绿），macOS 分支以宿主默认 ABI、对象格式、节名上限与 `shell_argv` 派生等价夹具与精确期望。工具链/生产代码零改动；不改 `tatum`。

3. **兼容性与影响面**
   - Windows：六套件全部命令、夹具源码、断言字面值与用例数不变（`tr.asm_has_public` 对 `PUBLIC <sym>\n` 等价；`tr.asm_mem("qword", "[rbp + 16]")` 对 `qword ptr [rbp + 16]` 等价；`dotted_data_init` 节名取 `.data.ro_after_init`；`err/*` 用 `sysv64`；`sys_exec` 走 Windows 分支；`multimod` 用 `.asm`）。需 Windows 侧 `python tools/verify.py` 复核。
   - macOS：`abi` 17、`os_primitives` 4、`defer` 1、`stack_phase` 1、`sys_exec` 1、`multimod` 1 转绿；`abi/extern_abi/linux_interop_fixture` 既有 skip 不动。
   - 未验证面：Linux 宿主上 `sys_exec` 非 Windows 分支与 `defer`/`stack_phase` 副本生成（与 macOS 同构，登记 `status.md` §2）；Windows 复核记入 `status.md`。
   - 风险：`sysv64_win64_preserve` 的 SysV 侧快照夹具依赖 `r12/r13` 不被编译器当临时寄存器；若被破坏属实现缺口，按禁止条款停下回报。
4. **被否决方案与理由**
   - **否决 A：给 6 套件 `meta.json` 加 `host_caps` 覆写成 `windows` 以便断言原样通过。** 那是让 macOS 模拟 Windows 工具链，而无 `link.exe`/COFF 链接器与 MASM；且要求按宿主目标真跑（计划 §5 P1）。
   - **否决 B：`abi` 的 `dotted_data_init` 在 macOS 跳过或把节名改掉后不查节指令只查运行输出。** 丢语义强度；选 `.data.ro_init` 仍断言 `section <name>(write, alloc)` 位于数据标签前，保留要点。
   - **否决 C：`sys_exec` 在 POSIX 只断言前三行非零/不精确比对，或把第三条期望改成 `127` 却不改命令（stderr 污染 stdout）。** 期望必须精确值；用 `2>/dev/null` 保持 stdout 干净。
   - **否决 D：`defer`/`stack_phase` 直接把夹具寄存器改成 `rdi`。** 会破 Windows；按 `arg_regs_int[0]` 生成宿主副本、原夹具保留 Win64 形态。
   - **否决 E：`abi` 的 `err/*_nondefault_abi` 删除或换成 `extern "win64"` 固定写死。** 固定 `win64` 会破 Windows（Windows 默认即 Win64，`extern "win64"` 变默认不报错）；必须按 `default_abi` 反选。
   - **否决 F：`multimod/mtmi_emit` 不再检查模块 `.asm`/`.s` 存在。** 保留每模块中间汇编存在的检查，仅按 `asm_ext` 命名。
5. **验证方式与期望值来源**
   - 红阶段（改前）：`PATH=<tatum>/bin:$PATH MATUM_LIB_PATH=$PWD/src/lib python3 tools/test.py --compiler build/debug/matumc -c abi,os_primitives,defer,stack_phase,sys_exec,multimod` → `abi` 31/48、`os_primitives` 22/26、`defer` 4/5、`stack_phase` 0/1、`sys_exec` 0/1、`multimod` 7/8（与 `status.md` §2.1 及 `/tmp/full_after_mac05.out` 一致）。
   - 绿阶段（改后）：同命令 → `abi` **48/48**、`os_primitives` **26/26**、`defer` **5/5**、`stack_phase` **1/1**、`sys_exec` **1/1**、`multimod` **8/8**；全量 `python3 tools/test.py --compiler build/debug/matumc` 口径入 `status.md`（对照 699 PASS / 51 FAIL，预期 +17+4+1+1+1+1 = +25 → 724 PASS / 26 FAIL；余 15 条由 `TC-0192` 收口，11 条归 `MAC-11`）。
   - 期望值来源：断言与夹具原文取自现有测试文件；Tatum 输出形态与诊断、`OB003`、SysV 相位输出、`/bin/sh` 127 均取自本机探针（见「依据」）。复核：`python3 tools/build.py`、`python3 tools/build.py -c release` 通过；五项文档门禁全绿；Windows 由用户侧复核登记未验证面。

## 测试计划（先于实现填写）

- 修改的用例：6 套件既有 25 条失败点（断言/夹具平台化），不删用例、不新增 `skip`；`abi` 用例总数 48（含 1 条既有 skip）保持不变。
- 红命令：`PATH=/Users/funnyddq/src/hexminds/tatum/build/release/bin:$PATH MATUM_LIB_PATH=$PWD/src/lib python3 tools/test.py --compiler build/debug/matumc -c abi,os_primitives,defer,stack_phase,sys_exec,multimod`；红预期：31/48、22/26、4/5、0/1、0/1、7/8。
- 绿命令：同红命令；绿预期：48/48、26/26、5/5、1/1、1/1、8/8；另跑全量。
- 不可本机验证：Windows 六套件（命令/断言字面未变，需 Windows 机复核）；Linux 分发分支（同构登记）。

## 验收

- [x] 红阶段证据记录（六套件改前计数）
- [x] 六套件 macOS 全绿：`abi` 48/48、`os_primitives` 26/26、`defer` 5/5、`stack_phase` 1/1、`sys_exec` 1/1、`multimod` 8/8
- [x] 无新增 `skip`、无删用例、无放宽断言；Windows 分支字面值与改前逐字节一致（对照 diff 核对）
- [x] 全量回归：既有全绿套件无回归；全量口径入 `docs/plan/status.md`
- [x] Debug/Release 构建通过
- [x] 文档同步（`docs/09-operations.md` 升版、`status.md`、`handoff-practices.md`、`bug-log.md`、本卡、会话、索引）
- [x] 五项文档门禁全绿

## 需要同步的文档

- [x] `docs/09-operations.md`
- [x] `docs/plan/status.md`
- [x] `.ai/handoff-practices.md`
- [x] `.ai/bug-log.md`
- [x] `.ai/task-cards/TC-0193-mac04b-fixtures-platformization-2.md`、`.ai/task-cards/INDEX.md`
- [x] `.ai/sessions/SESSION-20261228-05.md`、`.ai/sessions/INDEX.md`
- [x] `docs/site/`

## 实际改动 / 偏离项（完成后填写）

- `tests/abi/test.py`：接入 `tr.get_host_caps()`；`has_func_label`/`has_public_sym` 委托 `tr.asm_func_label`/`tr.asm_has_public`；`EXTERN sym:PROC` 字面改 `tr.asm_has_extern_fn`；`sysv64_stack_args` 改 `tr.asm_mem("qword", ...)`；`dotted_data_init` 用 `DOTTED_DATA_SEC`（coff64 原长名 / 其余 `.data.ro_init`）；`err/*_nondefault_abi` 用 `NON_DEFAULT_ABI` 反选并生成期望；`sysv64_win64_preserve` 按 `default_abi` 分支（Win64 原夹具不动；SysV 侧 `extern "win64"` + 裸快照 `r12/r13`，断言 `call win_clobber` + `mov r12, 111`/`mov r13, 222` + `mov qword \[(?:rel )?out1\], r12`/`out2, r13`）。
- `tests/os_primitives/test.py`：`tr.asm_func_body` 替代手写 `fn_open/fn_close`（C11 与 L2 段皆然）；`has_mov` 用 `tr.asm_mem("word", "")`；4 处 `PUBLIC kernel_main` 改 `tr.asm_has_public`。
- `tests/defer/test.py`、`tests/stack_phase/test.py`：`arg_regs_int[0] != rcx` 时生成同文副本到 `tests/_test_tmp/<suite>/`（仅替换探针存储寄存器），用例名与 `ExpectOutput` 不变；两夹具文件仅补注释。
- `tests/sys_exec/test.py`：非 Windows 生成 `tests/_test_tmp/sys_exec/exec_and_io.mtm`（去 `cmd /c`、第三条加 `2>/dev/null`），期望精确值 `0\n7\n127\n1\n1\n8\n109\n115`；Windows 原用例不动。
- `tests/multimod/test.py`：`ASM_EXT = CAPS["asm_ext"]` 构造 `core_mod{ASM_EXT}`/`app{ASM_EXT}` 与 desc。
- 文档：`docs/09-operations.md` 0.22→0.23；`docs/plan/status.md` 0.178→0.179（MAC-09/MAC-08 归档至 `development-log.md` 0.7→0.8）；`.ai/handoff-practices.md` 5 行；`.ai/bug-log.md`（BUG-076→Fixed）；本卡 Done；`SESSION-20261228-05.md`；索引与站点。
- 实测：红 64/89（31/48、22/26、4/5、0/1、0/1、7/8）；绿 **89/89**（48/48、26/26、5/5、1/1、1/1、8/8）；全量 46 套件 **746/11**（757 例，Wall 109.1s；较当前基线 721/36 +25），剩 11 条均归 `MAC-11`；Debug/Release 构建通过。
- 偏离项：① §5 写卡预期「724 PASS / 26 FAIL（余 15 条由 TC-0192 收口）」是当时基线 699/51 的估算口径；`TC-0192` 已先落地，实际基线 721/36，故实测 **746 PASS / 11 FAIL**（+25 一致）。② 探针原始明细从本卡「依据」压缩为摘要，逐条原文移入 `SESSION-20261228-05.md` 以守 24 KB 预算；五要素方案未改。③ `os_primitives` 的 L2 段同步改用助手（Windows 行为等价）。

## 范围外

- `tests/l2_tmp_isolation/` 2 条（`manifest_mtmi_contract_preserved`、`explicit_S_default_asm_preserved` 把中间汇编/可执行名写死 `.asm`/`.exe`）与 `tests/compiler_pkg/` 9 条：计划 §4 归 `MAC-11`，本卡不碰。
- `tests/freestanding/**`（8）、`tests/extern_let/**`（6）、`tests/x64_os/**`（1）：归 `TC-0192`（`MAC-04`）。
- `tests/abi/extern_abi/linux_interop_fixture` 既有 `skip`（Linux/GCC 互操作仅 Linux 宿主）保留，登记未验证面。
