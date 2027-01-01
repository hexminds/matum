---
card_id: TC-0196
title: MAC-11 L2 驱动与夹具按宿主平台化（bootstrap.py Darwin 分支 + compiler_pkg/l2_tmp_isolation 夹具平台化）
level: L2
status: Done
owner: funnyddq
created: 2026-12-28
related_fr: [FR-13, FR-20, FR-30]
related_adr: [ADR-0054, ADR-0052]
related_task: [TC-0194, TC-0195]
---

# TC-0196 MAC-11 L2 驱动与夹具按宿主平台化

## 目标

在 macOS x86_64 宿主上把 MAC-11 剩余 11 条失败用例清零（`compiler_pkg` 9 条 + `l2_tmp_isolation` 2 条），并让 `tools/bootstrap.py --mode l2` 在 macOS 上跑通 12 模块 L2 自举固定点：

- `tools/bootstrap.py` 新增 Darwin 分支：macOS 下 `matumc --manifest compiler/matum.toml` → `l2_stage1` → `l2_s2/l2_stage2` → `l2_s3/l2_stage3`，以最终 Mach-O 二进制 SHA-256 固定点校验；`--mode l1` 在 macOS 显式 `_fail`（L1 无 macOS 切片），`--mode all` 跳过 L1 只跑 L2。
- `tests/compiler_pkg/test.py` 与 `tests/l2_tmp_isolation/test.py` 的驱动/夹具按宿主能力平台化：macOS 分支走 `tatum --syntax=tatum -f macho64` + `tatum-link -e _start -l system`，产物后缀按宿主（Darwin `.s`/`.o`、无 `.exe`；Windows 原字面不变）。
- 基准：MAC-10 收口后全量 46 套件 **746 PASS / 11 FAIL**（757 例）；本卡验收为三套件全绿、`bootstrap.py --mode l2` 固定点一致、C11 全量 0 新增失败。

> 授权依据：用户 2026-12-28「继续」（接 MAC-10 收口汇报，下一步按 `macos-hosted-target-plan.md` §4 表 `MAC-11` 开卡）。`TC-0194`（MAC-10）已提交 `287afb2`；`TC-0195` 已提交 `17702e3`。

## 依据（原文引用）

- `docs/plan/macos-hosted-target-plan.md` §4 表 `MAC-11`：「`tools/build.py`、`tools/test.py`、`tools/bootstrap.py`、`tests/compiler_pkg/` 等驱动与夹具对 macOS 后缀/产物名的识别」；验收「`compiler_pkg` 全绿（含 Stage1→Stage2→Stage3 固定点）；`tests/l2_tmp_isolation/`、`tests/bootstrap/` 等 L2 执行类套件在 macOS 全绿」。
- 同文件 §3.3：「测试夹具引入宿主能力描述……`host_os`、`object_format`、`asm_syntax`、`obj_ext`、`exe_ext`、入口符号」；`MAC-11` 前置：`MAC-10`（已完成提交 `287afb2`）。
- `docs/plan/status.md` §2.1：`compiler_pkg` 9 条（`compile_run_hello`/`compile_run_fib`/`compile_run_sys`/`compile_run_abi`/`direct_o_hello`/`multifile_link`/`self_compile_fixed_point`/`compile_run_modern`/`manifest_self_build`）、`l2_tmp_isolation` 2 条（`manifest_mtmi_contract_preserved`、`explicit_S_default_asm_preserved`）。
- `docs/plan/status.md` §1 MAC-10 条目「未验证面」：`tools/bootstrap.py` Darwin 分支与 `compiler_pkg` 9 条、`l2_tmp_isolation` 2 条夹具平台化归 `MAC-11`。

## 变更级别与理由

**L2**：涉及 `tools/bootstrap.py`（新增 macOS 分支）与两个 L2 套件夹具的平台化改造，属计划切片 `MAC-11`，乘数 ≥ 2 文件且以「红→绿」用例证明；不改公开 CLI 契约（`--mode`/`--target` 既有语义不变），不改断言强度（只按宿主平台化期望文件名/链接参数，禁止新增 `skip`）。`ADR-0054` 已 Accepted（macOS hosted 目标），本卡是其 L2 驱动侧收口。

## 加载的上下文

- [x] `AGENTS.md`、`docs/plan/macos-hosted-target-plan.md` §3.3/§4、`docs/plan/status.md` §1 MAC-10 条目与 §2.1
- [x] `tools/bootstrap.py`（现 Windows/Linux 分支、`_run_linux` 非 Windows 一律走 `--target=linux-x64` 的现状）
- [x] `tests/compiler_pkg/test.py`（`compile_and_run_with_self` 硬编码 Win64 汇编/链接参数，9 条失败根因）
- [x] `tests/l2_tmp_isolation/test.py`（硬编码 `.exe`/`.asm` 期望文件名，2 条失败根因；与 C11 驱动默认后缀由 `platform_asm_ext()`（macOS `.s`）决定的对应关系）
- [x] `tests/scripts/test_runner.py`（宿主能力层 `get_host_caps`，可复用 `EXE_EXT`/`ASM_EXT` 派生）

## 允许改动的文件（白名单）

- `tools/bootstrap.py`（新增 `IS_DARWIN` 平台检测、`_run_darwin()`、`main()` 分流）
- `tests/compiler_pkg/test.py`（平台变量 `is_darwin`/`asm_ext`/`obj_ext`/`asm_args`、`compile_and_run_with_self` Darwin 分支、清理路径后缀平台化）
- `tests/l2_tmp_isolation/test.py`（平台变量 `EXE_EXT`/`ASM_EXT`、期望文件名列表平台化、期望列表 `sorted()` 兼容字典序）
- `docs/plan/status.md`（实测登记，version +0.1：0.180 → 0.181）
- `.ai/task-cards/TC-0196-mac11-l2-drivers-fixtures-platformization.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-08.md`、`.ai/sessions/INDEX.md`
- `.ai/handoff-practices.md`（本次新结项如有）
- `docs/site/`（生成物；如门禁要求重建）

## 明确禁止

- 不改 `src/**`（C11 编译器/平台层）、不改 `compiler/src/**`（L2 编译器，属 MAC-10 已收口）、不改 `tests/**` 除白名单两文件、不改 `compiler/matum.toml`、不改兄弟仓 `tatum`。
- 不新增任何 `skip`、不削弱既有断言、不为过测试改既有期望输出值；Windows 分支命令与文件名字面保持不变（非 Darwin 路径字面不改）。
- 未获用户明确授权不执行 `git push`（`git commit` 为本次收口流程内步骤，按用户「继续」指令执行）。

## 设计方案（五要素）

1. **改动点与文件**（一句话一个文件）
   - `tools/bootstrap.py`：模块级新增 `IS_DARWIN = sys.platform == "darwin"`；新增 `_run_darwin(matumc, boot_dir, mode, local_cfg, env)`（macOS 原生 L2 自举，Stage1→Stage2→Stage3，最终 Mach-O 二进制 SHA-256 固定点校验；`mode == "l1"` 显式 `_fail`，`mode == "all"` 打印 SKIP 后只跑 L2）；`main()` 的 `elif IS_DARWIN:` 分流（原非 Windows 一律进 `_run_linux` 的路径切断）。
   - `tests/compiler_pkg/test.py`：新增 `is_darwin = sys.platform == "darwin"`、`asm_ext`（Darwin `.s` / 其它 `.asm`）、`obj_ext`（Darwin `.o` / 其它 `.obj`）、`asm_args`（Darwin `["--syntax=tatum", "-f", "macho64"]` / 其它 `["--syntax=masm", "-f", "win64"]`）；`compile_and_run_with_self` 的汇编/链接分支平台化（Darwin 走 `tatum-link -e _start -l system`，无 `--image-base`/`--subsystem`/`LIB` 路径；Windows 保持 `0x400000 -e matum_start --subsystem console -lkernel32`）；`multifile_link` 清理路径按 `asm_ext`/`obj_ext` 替换。
   - `tests/l2_tmp_isolation/test.py`：新增 `EXE_EXT`（Darwin 空串 / Windows `.exe`）与 `ASM_EXT`（Darwin `.s` / Windows `.asm`）；默认编译器路径改为 `build/matumc`（Windows `build/matumc.exe`，原非 Windows 硬编码 `.exe` 导致缺省时找不到编译器）；用例 1/2/4/5/8 的期望文件名按平台变量构造；用例 4（`expect4`）与用例 8（`src_after8`）期望列表用 `sorted(...)` 兼容字典序。
   - `docs/plan/status.md`：§1 顶部插入 MAC-11 实测快照（红/绿数字、固定点 sha256、未验证面），version 0.180 → 0.181。

2. **技术取向**
   - 复用既有宿主能力派生约定：`EXE_EXT`/`ASM_EXT` 语义与 `tests/scripts/test_runner.py` 能力表一致（macOS `EXE_EXT=""`、`ASM_EXT=".s"`），两句柄与 C11 `platform_asm_ext()` 对齐；Windows 分支字面不出现 `EXE_EXT`/`ASM_EXT` 之外的行为差异。
   - L2 自举固定点沿用 TC-0169/BUG-067 的「最终二进制 SHA-256」口径（内部 .asm/.obj 已进程隔离清理），Darwin 分支校验 Mach-O 二进制 `sha256(l2_stage2)==sha256(l2_stage3)`，与 MAC-10 登记值一致。
   - macOS L2 汇编/链接链路复用 MAC-10 定稿：`tatum --syntax=tatum -f macho64` + `tatum-link -e _start -l system`。

3. **兼容性与影响面**
   - Windows/Linux 分支命令与文件名字面不变：`compiler_pkg` 的 Win64 `--syntax=masm -f win64`/`-lkernel32` 参数、`l2_tmp_isolation` 的 `.asm`/`.exe` 期望、`bootstrap.py` 的 `_run_l2_windows`/`_run_l1_windows`/`_run_linux` 均逐字节保留；非 Darwin 平台 `IS_DARWIN=False` 判定不进入新分支。
   - 影响面：仅 macOS 宿主的测试与自举驱动路径；C11 编译器/平台层、L2 编译器均零改动。

4. **被否决方案及理由**（至少一条）
   - **否决 A：给 `l2_tmp_isolation` 加 `host_caps` 覆写 `ASM_EXT=".asm"` 在 macOS 上也期望 `.asm`。** 与 C11 驱动实际产出 `.s`（`platform_asm_ext()`）不符，等同撒谎改期望，违反「不削弱断言」。
   - **否决 B：在 macOS 上让 `bootstrap.py --mode l2` 继续走 Linux 分支（`--target=linux-x64`）。** MAC-10 前即此现状，产出 ELF64 无法原生链接/运行，无意义；且 L1 在 macOS 亦无切片，须显式 _fail 而非假运行。
   - **否决 C：`l2_tmp_isolation` 沿用非 `sorted()` 字面期望列表。** 实际 `-S` 产出目录枚举顺序与夹具声明顺序不同（字典序），不改期望则用例 4/8 在 macOS 稳定红；`sorted()` 兼容字典序且两平台语义一致。

5. **验证方式与期望值来源**
   - 红（macOS 改前，本机如实记录）：全量 46 套件 **746 PASS / 11 FAIL**（757 例），11 条全部集中在本卡两夹具与自举驱动（`compiler_pkg` 9、`l2_tmp_isolation` 2）；`tools/bootstrap.py --mode l2` 在 macOS 无 Darwin 分支走 Linux 路径失败。
   - 绿（改后，本机实测）：`tools/test.py --compiler build/debug/matumc -c compiler_pkg,l2_tmp_isolation,bootstrap` → **`bootstrap` 10/10、`l2_tmp_isolation` 11/11、`compiler_pkg` 21/21（42/42）**；`tools/bootstrap.py --mode l2` → **L2 BOOTSTRAP FIXED-POINT OK**（Stage1→Stage2→Stage3，SHA-256 `180C905B08800332B7898101942A69932793247B4BBF84D00A201CD8F27ADCF8`，与 MAC-10 登记一致）；全量 46 套件 **757 PASS / 0 FAIL**（757 例，Wall 134.0s，46/46 全绿；较 MAC-10 基线 746/11 +11，其余 44 套件逐项一致）。
   - 期望值来源：`compiler_pkg/test.py` 与 `l2_tmp_isolation/test.py` 原文期望输出不变（仅文件名/参数按宿主平台化）；固定点 sha256 与 MAC-10 登记值一致。

## 测试计划（先于实现填写）

- 修改的用例：`compiler_pkg` 9 条（`compile_run_hello`/`compile_run_fib`/`compile_run_sys`/`compile_run_abi`/`direct_o_hello`/`multifile_link`/`self_compile_fixed_point`/`compile_run_modern`/`manifest_self_build`）、`l2_tmp_isolation` 2 条（`manifest_mtmi_contract_preserved`/`explicit_S_default_asm_preserved`）、`bootstrap.py --mode l2`。
- 红命令：`PATH=...:$PATH MATUM_LIB_PATH=$PWD/src/lib python3 tools/test.py --compiler build/debug/matumc -c compiler_pkg,l2_tmp_isolation,bootstrap`（预期 `compiler_pkg` 12/21、`l2_tmp_isolation` 9/11、`bootstrap` 10/10）；`python3 tools/bootstrap.py --mode l2 --no-build`（预期失败）。
- 绿命令：同上三套件命令（预期 42/42 全绿）；`python3 tools/bootstrap.py --mode l2 --no-build`（预期 `L2 BOOTSTRAP FIXED-POINT OK`）；全量 `tools/test.py --compiler build/debug/matumc`（预期 757/757 全绿）。

## 验收

- [x] 红阶段证据记录（改前 746/11 与 11 条失败清单、`bootstrap.py --mode l2` 走 Linux 失败）
- [x] `compiler_pkg` 21/21 全绿（含 Stage1→Stage2→Stage3 固定点）
- [x] `l2_tmp_isolation` 11/11、`bootstrap` 10/10 全绿
- [x] `tools/bootstrap.py --mode l2` 在 macOS 输出 `L2 BOOTSTRAP FIXED-POINT OK`，sha256 与 MAC-10 一致
- [x] C11 全量 757/757、0 FAIL，较 MAC-10 基线无新增回归（其余 44 套件逐项一致）
- [x] Debug/Release 构建通过；Windows/Linux 分支字面未被改动（diff 核对）
- [x] 文档同步（`status.md` 0.181、本卡、会话、索引）；五项文档门禁全绿

## 需要同步的文档

- [x] `docs/plan/status.md`
- [x] `.ai/handoff-practices.md`（如需）
- [x] `.ai/task-cards/TC-0196-mac11-l2-drivers-fixtures-platformization.md`、`.ai/task-cards/INDEX.md`
- [x] `.ai/sessions/SESSION-20261228-08.md`、`.ai/sessions/INDEX.md`
- [x] `docs/site/`（如需重建）

## 实际改动 / 偏离项（完成后填写）

**2026-12-28 完成填写**（实现后如实补记）：

- **改动量**：`tools/bootstrap.py`（`IS_DARWIN` + `_run_darwin` + `main` 分流，净增约 61 行）；`tests/compiler_pkg/test.py`（+53/-36 中 9 条转绿改动）；`tests/l2_tmp_isolation/test.py`（+32/-28 中 2 条转绿改动）；`docs/plan/status.md`（0.180→0.181）。未改 `src/**`、`compiler/src/**`；未新增任何 skip。
- **实现要点**：`_run_darwin` 对 `mode=="l1"` 显式 `_fail`、`mode=="all"` SKIP L1 只跑 L2；固定点校验最终 Mach-O 二进制 `sha256`；`compiler_pkg` 的 `compile_and_run_with_self` 按 `is_darwin` 走 Tatum/macho64 + `_start -l system`（Windows 原 Win64 MASM/kernel32 命令保留）；`l2_tmp_isolation` 默认编译器路径修正为 `build/matumc`（非 Windows 无 `.exe`），期望文件名按 `EXE_EXT`/`ASM_EXT` 构造并将用例 4/8 期望列表改 `sorted()` 兼容字典序。
- **偏离项**：无（实现与方案一致）。
- **验证证据（macOS 2026-12-28 重核）**：三套件 **42/42**（`bootstrap` 10/10、`l2_tmp_isolation` 11/11、`compiler_pkg` 21/21）；全量 46 套件 **757 PASS / 0 FAIL**（757 例，Wall 134.0s）；`bootstrap.py --mode l2` → `L2 BOOTSTRAP FIXED-POINT OK`（sha256 `180C905B08800332B7898101942A69932793247B4BBF84D00A201CD8F27ADCF8`）。
- **未验证面**：Windows/Linux 分支未在本机实跑（非 Darwin 路径字面未改，待 Windows `python tools/verify.py` 复核）；L2 全量复验（以 `bootstrap/l2_s3/l2_stage3` 为编译器）本机 **539 PASS / 60 FAIL**（599 例，`tests/test_reports/results.json` 留存）全部为 L2 编译器自身宿主差异（`cmd`/`nul` 硬编码、Win32 垫片空桩、Bochs/rom8086 探针、`git`/`fetch`/`registry` 的 L2 端工具行为等），非本卡引入的 C11 回归，且 MAC-10 前 macOS 从未能跑到 L2 全量复验，无改前基线可比，登记为「L2 宿主缺口」统一未验证面（不构成 MAC-11 验收阻碍）；`assemble_freestanding_one` 的 `cmd /c` 在 macOS 未适配（范围外登记）。

## 范围外

- 新增 Mach-O 冒烟用例（产物头校验 + 运行输出/退出码；Windows 同步可用）→ `MAC-12`（新开卡）。
- `.github/workflows/ci.yml` 增加 macOS job 与文档同步 → `MAC-13`。
- `python tools/verify.py --bootstrap` 在 macOS 达 `VERIFY OK`（含 L2 全量 0-Fail 复验）→ `MAC-14`（依赖 MAC-12/MAC-13 与 L2 宿主缺口收口）。
- L2 全量复验 60 条宿主差异（`cmd`/`nul`、Win32 垫片空桩、git/fetch/registry 的 L2 端工具行为等）→ 独立课题（L2 宿主缺口），另一计划线程。
- `assemble_freestanding_one` 的 `cmd /c` 在 macOS 适配 → 范围外登记。