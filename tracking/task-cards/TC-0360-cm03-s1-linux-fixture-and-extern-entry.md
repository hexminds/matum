---
card_id: TC-0360
title: CM-03 S1 — Linux 宿主测试夹具平台化与 extern_let ELF 入口垫片（修复 38 例失败中的 A/B 簇）
level: L2
status: Confirmed
owner: funnyddq
created: 2027-01-01T22:20:00+08:00
related: [CM-03, NP-13, RISK-02, ADR-0054, ADR-0072, BUG-169, BUG-170, TC-0231, TC-0334]
---

# TC-0360 — CM-03 S1：Linux 宿主测试夹具平台化与 extern_let ELF 入口垫片

## 1. 需求复述

CM-03（`NP-13`，关闭 `RISK-02`）要求 Linux 宿主全量 63 套件通过。2027-01-01 首次在 ubuntu 宿主（`/home/neo/src/hexminds/matum` @ `89b4705`，gcc 15.2.0 / cmake 4.2.3 / Python 3.14.4）实跑 `python3 tools/verify.py --bootstrap --force`：docs/build/bootstrap 全 PASS（自举定点成功），stage0 测试 1116/1154、38 例失败集中于 8 套件。本卡处理其中两簇：

- **簇 A（测试夹具 Linux 平台分支缺失，20 例）**：部分套件自持 `is_darwin` 两档分支，Linux 落进 Windows 分支（masm/win64/`.asm`/`.obj`），或物件格式期望缺 ELF64 档，或 POSIX 基线仅含 macOS 实测值。
- **簇 B（extern_let ELF 入口垫片缺失，6 例 SIGSEGV）**：`--target=x64-freestanding` 程序经 `tatum-link -e kernel_main` 链成 Linux ELF 静态可执行后，入口即 `kernel_main`，正常返回 `ret` 弹出 argc 当返回地址（实测 RIP=0x1，argc=1）→ SIGSEGV。Windows PE 入口返回由 kernel32 启动包装器接管退出码故不触发；freestanding 契约（`tests/freestanding/test.py`、`tests/freestanding/test_linux.py`）明确禁止 freestanding 产物含 `matum_start`/`syscall` 胶水，故垫片必须由链接侧（测试模拟 OS 启动代码）提供。

另外收录一项 Linux 构建阻塞修复（已在工作树，随本卡提交）：

- **`src/ir/irgen.c` 缺 `#include <errno.h>`（BUG-169）**：`6b2fe32`（TC-0352）引入 `errno`/`ERANGE` 使用，MSVC 靠传递包含侥幸编译，glibc 直接报错，阻塞 Linux stage0 构建。

不在本卡范围（已分类、另行处理）：簇 C L2 驱动 `cmd /c`（CM-12 范畴，`compiler/src/driver.mtm`）、簇 D 跨仓 tatum（uefi `efi_application` 子系统、elf64 section 属性语法 AS153、elf64 jcc 分支放松 AS205）、簇 E 环境（nasm/bochs 未装）。

## 2. 五要素设计方案

1. **改动点与文件**（一行一文件）：
   - `src/ir/irgen.c`：新增 `#include <errno.h>`（BUG-169）。
   - `tests/compiler_pkg/test.py`：头部平台表 `is_darwin` 两档改三档（`is_linux` 分支：`asm_ext=".s"`、`obj_ext=".o"`、`asm_args=--syntax=tatum -f elf64`）；`compile_and_run_with_self` 链接分支增加 Linux 档（`tatum-link -e _start -o exe obj`，hosted 产物自带 `_start`）。
   - `tests/freestanding/test.py`：`tatum_coff64_obj` 物件格式校验增加 ELF64 档（magic `0x7f454c46`、EI_CLASS=2、EI_DATA=1、e_type=1 ET_REL、e_machine=62）。
   - `tests/l2_tmp_isolation/test.py`：`ASM_EXT` 由 darwin/其他两档改为 Windows/POSIX 两档（POSIX 为 `.s`）。
   - `tests/cfg/test.py`：C11 `noncfg_baseline_hw` 基线增加 Linux 档实测 SHA-256（`85A187013F74A32501108915993CF30FDEF28ECAD88284AC1A0CB5AE6BED74BE`，实测见 §5；multi 与 L2 两档实测与 macOS POSIX 值一致，不动）。
   - `tests/extern_let/test.py`：`build_and_link_run` Linux 宿主分支增加 `_start` 进程垫片（`xor ebp,ebp; call kernel_main; mov edi,eax; mov eax,60; syscall`），以 tatum elf64 汇编后参与链接（`-e _start`）；Windows/machO 路径不变。
2. **技术方案**：复用 `tests/scripts/test_runner.py::detect_host_caps()` 既有 Linux 能力表（elf64/tatum/`.s`/`.o`）作为语义基准；compiler_pkg 头部表与其对齐。extern_let 垫片模拟真实 freestanding 启动代码职责（进程退出属 OS 层，不属于 matum freestanding 契约），垫片对象只参与链接、不影响被测产物汇编内容断言。
3. **兼容性与影响**：全部改动对 Windows 宿主零行为变化（Windows 分支逻辑逐字保留）；macOS 宿主行为不变（darwin 分支逐字保留，extern_let 垫片仅 `sys.platform.startswith("linux")` 触发）。cfg 新增基线为新增平台档，不改动既有 windows/darwin 档值（BUG-115/BUG-116 先例）。无受控文档契约变化；`docs/development-status.md` 0.202→0.203 记录 Linux 实测结果。
4. **被否方案**：①在 matumc freestanding 代码生成中发射 `_start`+exit 包装——被否，违反 freestanding 契约（`test_linux.py:252` 明确禁止 freestanding 产物含 `syscall`/`matum_start`），且内核场景入口属内核所有；②改 tatum-link 为 ELF 可执行自动生成 `_start` 包装——被否，tatum 为只读仓（红线 11），属跨仓诉求，随簇 D 一并走 handoff note；③extern_let 改用 hosted 目标——被否，改变被测契约（extern_let 必须在无运行时环境下链接）。
5. **验证方法与期望值来源**：
   - Linux 宿主：`python3 tools/test.py -c compiler_pkg,freestanding,l2_tmp_isolation,cfg,extern_let -j 4` 五套件全 PASS（`l2_tmp_isolation` 的 `rom8086_no_asm_left` 除外——阻塞于宿主未装 nasm，登记为环境阻塞，不在本卡修复）。
   - Linux 宿主全量：`python3 tools/verify.py --bootstrap --force` exit 0，stage0 测试失败数从 38 降至 ≤7（剩余为簇 C/D/E 已分类项）。
   - Windows 宿主：`python tools/verify.py --bootstrap --force` exit 0（63 套件 1196/1196 + self-hosted 927/927 基线不变，证明零回归）。
   - 期望值来源：全部为实跑命令输出，无凭记忆数值。

## 3. 允许改动文件（白名单）

- `src/ir/irgen.c`
- `tests/compiler_pkg/test.py`
- `tests/freestanding/test.py`
- `tests/l2_tmp_isolation/test.py`
- `tests/cfg/test.py`
- `tests/extern_let/test.py`
- `tracking/task-cards/TC-0360-cm03-s1-linux-fixture-and-extern-entry.md`
- `tracking/bug-log.md`（BUG-169/BUG-170 登记）
- `docs/development-status.md`（0.202→0.203）
- `docs/plan/compiler-maturity-plan.md`（CM-03 行记录 S1）
- `docs/process/build-environment-requirements.md`（0.3→0.4；用户指令追加：Windows 默认 PowerShell 会话要求，见 §6 偏差 2）

## 4. 禁止事项

- 不修改 `compiler/src/*.mtm`（L2 驱动 Linux 分支属 CM-12，另行开卡）。
- 不修改 tatum 及任何外部仓库（红线 11）；簇 D 走 `.ai/inbox/` handoff。
- 不放宽任何断言；cfg 仅新增平台基线档，不改既有值。
- 遵守 AGENTS.md 全部红线；提交前须获用户明确授权。

## 5. 验收标准

- [x] 红阶段已记录：`python3 tools/verify.py --bootstrap --force`（远端 89b4705+errno patch）→ stage0 测试 `1116/1154, 38 failed`，8 套件失败清单已存档 `.workbuddy/memory/2027-01-01.md`（SESSION-20270101-26）；extern_let SIGSEGV 单例复现证据：`/tmp/extl` 手工复现 exit 139、gdb RIP=0x1、反汇编无 exit 路径。
- [ ] 绿阶段已记录：五套件 Linux 实跑 PASS 清单 + Windows `--bootstrap` 全绿。
- [ ] `python tools/verify.py --bootstrap`（Windows）exit 0。
- [ ] `python3 tools/verify.py --bootstrap --force`（Linux）gates/build/bootstrap 全 PASS，stage0 失败数降至 28 且全部归属簇 C/D/E 并逐条登记（BUG-171 20 例、tatum 7 例、nasm 环境 1 例；见偏差 1 的重分类）。
- [ ] 受控文档已按卡内计数 `+0.1`（development-status 0.203；maturity-plan 0.49→0.50；build-environment-requirements 0.3→0.4，见偏差 2）。
- [ ] 卡级 DoD 已核对。

## 6. 实际改动 / 偏差

- **偏差 1（簇 A 收窄 + 簇 C 扩类）**：compiler_pkg 的 15 例失败经实跑确认**不是夹具问题**——`out_exe` 为 L2 自举编译器（`compiler --manifest compiler/matum.toml -o build/compiler_pkg_test`），失败根因是 L2 编译器 Linux 宿主分支缺失（`driver.mtm` 硬编码 `cmd /c tatum` 8 例 + L2 方言 `extern sym:TYPE` 被 tatum elf64 拒绝 `AS156` 5 例），登记为 `BUG-171`（Open，归 CM-12 S2）。簇 A 实际修复 10 例（freestanding 1 + cfg 1 + l2_tmp_isolation 2 + extern_let 6），加 BUG-169 构建阻塞共 11 例；Linux stage0 失败 38→28。
- **偏差 2（用户指令，优先级链最高）**：Windows 宿主 Git Bash 会话下 git-for-windows `sh.exe` msys 共享内存冲突（`0xC0000022`）导致 `git` 套件伪失败（1/8；PowerShell 下 8/8 与全量 VERIFY OK 实证）。按用户指令在 `docs/process/build-environment-requirements.md` §3 新增「Windows 默认 PowerShell」要求（0.3→0.4），并在 `development-status.md` Windows 记录中注明启动 shell。
- **实际改动**：`src/ir/irgen.c`（+errno.h）、`tests/compiler_pkg/test.py`（三档宿主表 + Linux 链接分支）、`tests/freestanding/test.py`（ELF64 物件档）、`tests/l2_tmp_isolation/test.py`（ASM_EXT）、`tests/cfg/test.py`（C11 hw Linux 基线档）、`tests/extern_let/test.py`（Linux `_start` 垫片）、`tracking/bug-log.md`（BUG-169/170/171）、`tracking/task-cards/INDEX.md`、`.ai/STATUS.md`、三份受控文档（0.203 / 0.50 / 0.4）。
- **验证证据**：Linux（ubuntu，`89b4705`+patch）：`verify.py --bootstrap --force` gates+build+bootstrap 全 PASS，stage0 1126/1154（28 失败全部归类 BUG-171/tatum/nasm）；定点套件 freestanding 29/29、cfg 46/46、extern_let 23/23、l2_tmp_isolation 10/11（rom8086 例 nasm 环境阻塞）。Windows（PowerShell）：`VERIFY OK` 174.66s，stage0 1196/1196、self-hosted 927/927、28 模块定点 SHA-256 `053589E3E8849953527627BBFB8B68AA17193333EA801D318F89E6856B14A295`（与 TC-0359 基线一致，本卡未改编译器语义）。

## 附：cfg Linux 基线实测记录

- 命令：`build/release/matumc-stage0 -O0 -L src/lib -S -c hw_linux.s tests/basics/HelloWorld.mtm`（ubuntu，2027-01-01T22:15+08:00），`extract_user_procs` 同口径（`main:` 块）SHA-256 = `85A187013F74A32501108915993CF30FDEF28ECAD88284AC1A0CB5AE6BED74BE`。
- C11 `multi`、L2 `hw`/`multi` 在 Linux 实跑结果与既有 POSIX（macOS）档一致（cfg 套件 45/46 仅 hw 失败），不新增档。
