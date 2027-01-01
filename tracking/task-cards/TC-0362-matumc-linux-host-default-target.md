---
doc_id: TC-0362
title: matumc Linux 宿主默认目标与工具链接线（修复 BUG-171）
level: L2
status: Confirmed
owner: funnyddq
created: 2027-01-01
depends_on: TC-0360, BUG-171
related: ADR-0081, CM-03, CM-12
---

# TC-0362 — matumc Linux 宿主默认目标与工具链接线（修复 BUG-171）

## 0. 一句话

matumc 在 Linux 宿主上未接入宿主探测与默认目标：无显式 `--target=` 时默认发射 Win64/MASM
形态且工具链调用走 `cmd /c`，导致 Linux 宿主 20 例 stage0 失败（BUG-171）。本卡把 Linux
宿主接入既有的目标分派与工具链分支（全部已存在，只缺接线），不改任何代码生成逻辑。

## 1. 改动面与文件

- `compiler/src/driver.mtm`：
  - 新增 `g_host_linux` 与 `host_is_linux()`（探测 `/etc/os-release`、`/proc/version`）；
  - `path_sep_byte()`：Linux 宿主返回 `'/'`（对齐 Darwin）；
  - 临时清理：Linux 宿主走已知名删除分支（追加 `u<N>.s/.o` 变体），不进 Windows 枚举分支；
  - `assemble_freestanding`：新增 Linux 宿主分支（`tatum --syntax=tatum -f elf64`，`.bin` 保持 bin 格式，含相对路径回退）；
  - `run_tatum_link` 的 efi 变体：`g_host_darwin` 条件扩为含 `g_host_linux`（直接调 tatum-link）；
  - manifest 多模块中间产物命名：Linux 宿主用 `.s`（对齐 Darwin 分支）；
  - 宿主初始化：`target_explicit == 0 && g_host_linux != 0` 时默认 `g_target_linux = 1`
    并调 `codegen_x64::set_linux_x64(1)`（镜像 Darwin 默认 `darwin-x64` 的既有模式）。
- `compiler/src/backend_8086.mtm`：
  - 新增 `g_b86_host_linux` 与 `set_host_linux()`；`b86_run_nasm` Linux 宿主直接调 nasm（无 `cmd /c`）；
  - driver 宿主初始化处调用 `backend_8086::set_host_linux(1)`。
- 文档：`docs/development-status.md`（+0.1，实测记录）、`tracking/bug-log.md`（BUG-171 置 Fixed、措辞现代化）、
  `docs/plan/compiler-maturity-plan.md` 视门禁结果更新；定点哈希按实测重记。

## 2. 技术方案

宿主判定镜像 `host_is_darwin()` 既有模式（`sys::path_kind_cstr` 探测固有路径）。
工具链分派不动：`assemble_one`/`run_tatum_link` 的 `g_target_linux` 分支已存在且无 `cmd /c`
（直接调 `tatum --syntax=tatum -f elf64` / `tatum-link -e _start`），默认目标置为 linux-x64 后
自动生效；`_start` 入口由 `emit_linux_win64_shims` 在 is_lib==0 时发射（`global _start` → `jmp matum_start`）。
`EXTERN sym:TYPE` → `extern sym` 的方言问题由既有 `convert_masm_to_linux` 处理（AS156 根因消除）。
运行时助手（malloc/print/panic）的 Win32 调用经 `emit_linux_win64_shims` 的 syscall 垫片落地，
无需改动 `codegen_runtime.mtm`。

## 3. 兼容性与影响

- Windows 宿主：所有新增分支以 `g_host_linux` 为条件，Windows 宿主该值恒 0，行为逐字节不变。
- macOS 宿主：不触碰 `g_host_darwin` 分支，行为不变。
- 自举定点：matumc 源变更，定点哈希必然改变；门禁验证 stage1==stage2 的确定性而非与旧值相等，
  新哈希按实测写入 development-status。
- 显式目标不受影响：`--target=x64-freestanding`/`uefi`/`8086-rom`/`darwin-x64`/`linux-x64`
  在 Linux 宿主均按既有 target 分派；UEFI 目标在 Linux 仍被 tatum LK009（`efi_application` 子系统）
  阻塞，属跨仓交接单范围，不在本卡。
- `--asm-dialect=` 仍要求显式 `--target=linux-x64`（检查点在宿主判定之前），行为不变。

## 4. 被否方案

1. **测试侧显式传 `--target=linux-x64`**：否。宿主默认目标是编译器能力而非测试责任，
   C11 编译器（matumc-stage0）已按宿主默认（macOS → darwin-x64），matumc 缺失即为缺陷本体；
   且默认路径不被测试覆盖则永远无人守卫。
2. **先建目标抽象层再修**：否。目标抽象层（把 `src/ir`/`x64_ir` 的共享 IR + 薄平台发射器模式
   移植到 matumc）是架构级变更，需独立 ADR 评估返工面；本卡只接线既有分支，改动面最小、
   可独立验证，为后续抽象层重构提供正确端到端基线。

## 5. 验证方法与预期值来源

1. Linux（ubuntu）：`python3 tools/verify.py --bootstrap --force` → compiler_pkg 15 例、
   os_primitives_l2 5 例全部转绿；stage0 失败 27 → 7（剩余 7 例为 tatum 侧缺口，交接单待修）。
2. Windows：`python tools/verify.py --bootstrap --force` → VERIFY OK，stage0 1196/1196、
   self-hosted 927/927，新定点哈希记录在案。
3. 确定性：同一 patch 下 Linux 双次 bootstrap 定点一致（stage1==stage2 由门禁强制）。
4. 手工冒烟：Linux 宿主 `matumc -o app HelloWorld.mtm`（无 --target）可产出可运行 ELF。

## 6. 实际改动 / 偏差

- 实施与 §1/§2 计划一致，无白名单外改动：`compiler/src/driver.mtm`（+`g_host_linux`/`host_is_linux()`/
  `path_sep_byte`/临时清理/`assemble_freestanding_one` Linux 分支/UEFI 链接分支/manifest `.s` 命名/宿主默认目标）
  与 `compiler/src/backend_8086.mtm`（+`set_host_linux()`/`b86_run_nasm` 直调分支），合计 +79/-9。
- 偏差 1（新发现，登记 `BUG-172`，已随本卡追加修复）：compiler_pkg 余 3 例（cm18_s2_strength_reduce、
  cm19_s1_leaf_loop_opt、cm19_s2_callee_saved_xmm）——优化在 SysV 路径生效（exit 42/42、确定性通过、
  O1 行数 1733→1541），但断言按 Win64/MASM 文本标记匹配。修复：三处提取/断言按 `is_linux` 分档
  （Linux 用 `name:` 标签提取 + 实测 Tatum 语法模式：`shl rax,`/`shr rax,`/`sar rax,`/`and rax,`；
  cm19_s1 reg_cache 改测 `xmm2`；cm19_s2 改断言无 `movdqu` 保存序列——SysV xmm 全 caller-saved）。
  残项：SysV 循环内 `[rbp - 16]` spill（Win64 无），属分配器质量差距，随 CM-19 后续跟踪。
- Windows 验证时 git 套件复现 msys `0xC0000022` 间歇 flake（本日 22:20 曾 8/8 全绿、代码未动；
  22:52 全量 1/8、22:57 单套 2/8 后续崩）。与 BUG-170/171 同族环境问题的间歇形态，已录
  build-environment-requirements §3 的已知问题面，最终验证以复跑为准。
- 自举定点：Windows `03DAFD27F00FDEF91CBC29A25F0DC4C33974BBA174390343064ECB027B605A29`、
  Linux `C568A638FBE1FF28D2F3E01E06DB3EEB1AD0011CD0CAEFBCABD1FDF106E2DFC2`（各自 stage2==stage3）。
- Linux 实测（ubuntu，`PATH=/usr/local/nasm/bin:$PATH`）：gates + build (stage0) + bootstrap 全 PASS，
  stage0 失败 28 → **7**（BUG-172 三例追加修复后 compiler_pkg 43/43、os_primitives_l2 5→0；
  余 7 例全部为 tatum 跨仓缺口：abi 4 + uefi 3，交接单待回执）。
