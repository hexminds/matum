---
card_id: TC-0174
title: 修复 BUG-071：C11 驱动在产出非汇编目标时把汇编中间文件留在源文件旁
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-21, FR-26]
related_adr: [ADR-0006, ADR-0052]
related_bug: [BUG-071]
---

# TC-0174 修复 BUG-071：汇编中间文件留在源文件旁

> **状态说明**：设计已由用户裁定（2026-12-27）：方案 A1、默认编译一并改、既有残留已删除，见「裁定记录」。
> ADR-0052 已于 2026-12-27 获用户批准转为 `Accepted`，本卡随之转 `Confirmed`，可按 DoR 开工。

## 目标

C11 驱动（`matumc`）在产出可执行文件（以及 `.obj` / KEX / 8086 `.bin`）时，把汇编中间文件
`<输入>.asm` 写在**输入源文件旁**并且从不清理。后果：用 `-o` 把产物指到别处，源目录仍被写入；
默认汇编路径不可写时，`-o` 到别处的编译也会失败；`tests/` 下每次 C11 全量后累积两百多个被忽略的
`.asm`；L2 驱动经 TC-0169 已不这样做，同一命令行在两个前端下留下的文件不同。
本卡按 ADR-0052 让汇编中间文件由平台层统一管理。

## 依据（原文引用）

- ADR-0052 决策 2：「**中间汇编不写入源目录，并在任何退出路径清理。** 驱动不再为中间汇编派生或写出任何路径，
  只把汇编文本与目标种类交给平台层。」（`Accepted`，2026-12-27 用户批准）
- ADR-0006 后果：「**中性 / 后续义务**：新增平台必须实现 `platform.h` 的 6 个函数；汇编中间文件必须在任何退出路径清理（`tests/scripts/test_runner.ps1` 会兜底清扫）。」
- FR-21：「平台抽象：汇编+链接、默认产物名、源文件后缀、路径列表分隔符、`stdio` 实现文件选择」；验收：「全部用例经 `platform_assemble_link` 产出可执行文件；`-S` 只产汇编不调用链接」
- FR-26：「命令行接口：`-o`、`-c`、`-S`、`-L/--lib-path`、`--config`、`--verbose`、`--help`」
- TC-0169（L2 侧既有契约）：「`mode == 2` 内部过渡用的 `asm_path`（`<out>.asm` / `<out>_<ui>.asm`）与 `obj_path` … **全部**写入 `g_tmp_work_dir`」
- `.ai/bug-log.md` BUG-071：现象、对照实验与位置。

## 变更级别与理由

**L2**：跨驱动与平台层，新增平台接口并改变 CLI 的用户可见副产物（非 `-S` 且无 `-c` 时不再留下
`<输入>.asm`）。不改语言语法、AST / IR 契约与不变量。平台接口的变更以 ADR-0052 为授权记录（I-10），
故 ADR-0052 为本卡的前置条件。

## 裁定记录（2026-12-27，用户）

1. **方案取 A1**：驱动把汇编文本交给平台层，由平台层写进自己的工作目录并清理。A2（驱动自管临时汇编）
   被否决：汇编与工作目录分属两个所有者、两套清理，驱动侧没有占用重试，还要新增一条单独做长度检查的路径。
2. **默认编译一并改**：不带 `-o` 的编译同样不再保留 `<输入>.asm`。
3. **既有残留**：已按显式清单一次性删除 `tests/` 下 234 个残留 `.asm`（98.8 MB；不含 `tests/_test_tmp/`，
   入库的 4 个手写汇编未动）。本卡完成前，每次 C11 全量都会再生成。

## 加载的上下文

- [x] AGENTS.md、`.ai/bug-log.md`（BUG-071）、`docs/plan/status.md`
- [x] `docs/adr/0052-platform-owned-intermediate-asm.md`、`docs/adr/0006-external-assembler-linker.md`、`docs/adr/README.md`
- [x] `.ai/task-cards/TC-0169-bug067-l2-temp-isolation.md`（L2 侧契约与套件先例）
- [x] `src/main.c`（单文件分支：`default_asm_file` 由输入派生、`write_file(output_asm, …)`、四种产出模式的调用点；manifest 分支的 `out_dir`）
- [x] `src/platform/platform.h`、`src/platform/windows/win_masm.c`（`make_work_dir` / `remove_work_dir` 为文件内 `static`，工作目录在汇编链接调用内部创建与清理）
- [x] `tests/l2_tmp_isolation/test.py`（用例 1 只断言输出目录，看不到源目录被写）
- [x] `tests/outpath/test.ps1`、`tests/compiler_pkg/test.ps1`、`tools/bootstrap.py`（排查对默认汇编路径与残留 `.asm` 的依赖）
- [x] `src/platform/linux/linux_asm.c`、`src/platform/rom8086/rom8086.c`
- [x] `docs/06-low-level-design.md` CLI 一节

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `src/platform/platform.h`：新增 `PlatformBuildKind` 与 `platform_build_from_asm`（形态见 ADR-0052 决策 3）。
   - `src/platform/windows/win_masm.c`（及 `win_masm.h`、`platform_win.c` 中承接分派的部分）：实现
     `platform_build_from_asm` 的四种目标——在输出目录建工作目录，把汇编文本写成工作目录内的文件，
     汇编链接，清理。
   - `src/platform/linux/linux_asm.c`、`platform_linux.c`：同上；汇编文本沿用该后端既有的临时命名并在结束后删除。
   - `src/platform/rom8086/rom8086.c`（及 `rom8086.h`）：ROM 镜像分支——汇编文本落临时文件、nasm、清理。
   - `src/main.c`：单文件分支里未给 `-S` 且未给 `-c` 的四种产出模式改为调用 `platform_build_from_asm`；
     `-S`、`-c`、`--manifest` 路径不变。
   - `tests/l2_tmp_isolation/test.py`：新增用例（见「测试计划」）。
   - `docs/06-low-level-design.md`（CLI 契约补一条，+0.1）、`docs/plan/status.md`（+0.1）、
     `docs/07-traceability.md`（+0.1）、`docs/adr/0052-*.md`（仅状态与偏离记录）、`.ai/bug-log.md`
     （BUG-071 → `Fixed`）、`.ai/task-cards/TC-0174-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`。
2. **技术取向**：把「调用方显式要的汇编」与「驱动自己过渡用的汇编」分开——前者是产物，走既有的文件接口；
   后者是中间文件，走新的文本接口，由平台层放进自己的工作目录。这与 TC-0169 在 L2 侧立的规则是同一条。
   汇编与 `.obj`、批处理、链接器临时文件同一个所有者、同一套带占用重试的清理；路径长度已被工作目录的
   现有检查覆盖。含 pid 的临时路径不得进入任何产物，只允许出现在 `--verbose` 日志里。
3. **兼容性与影响面**：
   - 不变：`-S`（含不带 `-c` 的默认派生，写出 `<输入>.asm`）、`-S -c <asm>`、与可执行输出同时给出的显式
     `-c <asm>`、`--manifest` 的模块 `.asm` / `.mtmi`、所有最终产物路径。
   - 改变：非 `-S` 且无 `-c` 时不再留下 `<输入>.asm`，带不带 `-o` 都一样。
   - 已排查的依赖（实现前须复核）：`tests/outpath` 里不带 `-S` / `-c` 的两条用例断言的是 KEX 镜像路径与
     清单接口路径，不是汇编路径；`tests/compiler_pkg` 对 `<out>_<i>.asm` 的读取已取不到文件，
     该比对现在是空断言（已另记 `BUG-072`）；`tools/bootstrap.py` 只经 `-o` 或显式汇编路径取产物；
     运行器不读取源目录下的 `.asm`。未发现依赖单文件残留 `.asm` 的消费者。
   - 回归面：hosted 可执行、裸机 `.obj`、KEX、8086-rom 四条产出路径，Windows 上 tatum 与 MSVC 两套工具链，
     以及 Linux 后端（本机无法运行）。
   - L2 前端不改。
4. **被否决方案与理由**：
   - **否决 A2：驱动自己把过渡汇编写到产物目录下的唯一临时名并清理。** 用户裁定否决：只改一个文件、
     本机可全量验证是它的优点，但汇编与工作目录分属两个所有者、两套清理，驱动侧没有占用重试，
     还要为新增的临时路径单独做长度检查。
   - **否决 B：仍写在源文件旁，链接成功后删除。** 失败路径仍会残留，违背「任何退出路径清理」；
     并发时写同一路径；源目录必须可写。
   - **否决 C：只补一个清理入口删除测试树下的 `*.asm`。** 不满足 ADR-0006 的义务；按扩展名通配删除有
     BUG-001 记录过的误删风险。
   - **否决 E：失败时保留中间汇编。** 违背「任何退出路径清理」；需要现场时用 `-S` / `-c` 复现。
5. **验证方式与期望值来源**：
   - TDD 红：`python tools/test.py -c l2_tmp_isolation`，新增的 `-o` 用例在 C11 下失败（源目录多出 `.asm`），
     L2 下通过。
   - 绿：改后双前端全绿；一次 C11 全量前后对比 `tests/` 的文件清单，没有新增 `.asm`；
     `python tools/verify.py --bootstrap` 全绿。
   - 期望值来源：ADR-0052 决策 1～4；TC-0169 的 L2 契约（输出目录只留最终产物）。

## 测试计划（先于实现填写）

新增用例都写在 `tests/l2_tmp_isolation/test.py`。源文件一律先复制到临时源目录再编译——`tests/` 下曾长期
留有历史残留，直接在原目录比较前后文件集合会漏掉「被重写」的情况。

| 用例 | 模式 | 断言 | 适用前端 |
| --- | --- | --- | --- |
| `tmp_isolation/single_no_asm_beside_source` | hosted，`-o` 到另一目录 | 编译退出 0、运行输出 `Hello, World!`；源目录文件集合编译前后相同；输出目录只有 exe | C11 与 L2 |
| `tmp_isolation/failed_build_no_asm_left` | 带编译错误的源，`-o` | 退出非 0；源目录与输出目录都没有 `.asm` | C11 与 L2 |
| `tmp_isolation/default_build_no_asm_left` | hosted，不带 `-o` | 目录里只有 exe，没有 `.asm` | 仅 C11 |
| `tmp_isolation/explicit_S_default_asm_preserved` | `-S`，不带 `-c` | 仍写出 `<名>.asm` 且非空 | 仅 C11 |
| `tmp_isolation/freestanding_no_asm_left` | `--target=x64-freestanding`，`-o` 到另一目录 | 得到 `.obj`；源目录文件集合不变；输出目录只有 `.obj` | C11；L2 先实测现状再定 |
| `tmp_isolation/rom8086_no_asm_left` | `--target=8086-rom`，`-o` 到另一目录 | 得到 `.bin`；源目录文件集合不变；输出目录只有 `.bin` | C11；L2 先实测现状再定 |

- 第三、四条只以 C11 为准：实测 L2 不带 `-o` 时不产出可执行文件，`-S` 不带 `-c` 报 `error: no input files`，
  两者都不是可比对照。L2 下这两条跳过并记录为跳过。
- KEX 路径在本机工具链可用时补同形用例，否则在卡内写明未运行的原因并登记到 `docs/plan/status.md` 的未验证面。
- Linux 后端的实现对应用例无法在本机运行：须在 `docs/plan/status.md` 的未验证面登记，待 Linux 宿主复验。
- 红阶段命令与预期失败：见设计方案第 5 点。绿阶段命令：同上，双前端全绿。

## 允许改动的文件（白名单）

- `src/platform/**`、`src/main.c`
- `tests/l2_tmp_isolation/**`
- `tests/outpath/**`（仅当排查确认有用例依赖缺陷行为，且先获用户确认）
- `docs/06-low-level-design.md`、`docs/plan/status.md`、`docs/07-traceability.md`（各 +0.1）、`docs/adr/0052-*.md`
- `.ai/bug-log.md`、`.ai/task-cards/TC-0174-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`

## 明确禁止

- 实现须遵循 ADR-0052；要偏离其决策时，先更新方案与本卡「偏离项」，涉及决策本身的回到 ADR。
- 不改 L2 前端（`compiler/src/**`）。
- 不改 `-S`、`-S -c`、显式 `-c` 与 `--manifest` 的输出契约。
- 平台相关的位置与命名只出现在 `src/platform/**`，不在 `src/main.c` 里做平台判断。
- 不改 `.gitignore` 来掩盖残留；不用通配删除。
- 不弱化或删除既有断言（包括 `tests/outpath`）；确需变更验收口径的，先获用户确认。
- 不执行 `git add/commit/push`（除非用户另行授权）。

## 验收标准

- [x] 前置：ADR-0052 为 `Accepted`（2026-12-27 用户批准）。
- [x] 红阶段：新增的 hosted `-o` 用例在 C11 下失败、在 L2 下通过（记录命令与实际输出）。
- [x] 绿阶段：`python tools/test.py -c l2_tmp_isolation` 双前端全绿（记录通过数）。
- [x] hosted、裸机、8086-rom 三条路径各有一条「构建后无中间汇编残留」的用例通过。
- [x] 一次 C11 全量前后对比，`tests/` 下没有新增的 `.asm`（以文件清单对比为证）。
- [x] `python tools/verify.py --bootstrap` 通过。
- [x] `python tools/gen_ai_index.py` 已更新索引。
- [x] 受控文档已 `--bump` 且本卡只升一轮。
- [x] `.ai/bug-log.md` BUG-071 置 `Fixed` 并附实测证据。
- [x] Linux 后端的实现在 `docs/plan/status.md` 未验证面登记。
- [x] 提示音：done / attention

## 需要同步的文档

- [x] `docs/06-low-level-design.md` CLI 一节：中间产物的存放与清理契约
- [x] `docs/07-traceability.md` FR-21 / FR-26 行：把后续任务列的 `TC-0174` 注记改为已落地
- [x] `docs/plan/status.md`（本轮 bump，含未验证面）
- [x] `docs/plan/next-phase-plan.md` §2.1 的 `Open` 计数

## 实际改动 / 偏离项（完成后填写）

- **实际改动**：
  - `src/platform/platform.h`：新增 `PlatformBuildKind`（`PLAT_BUILD_EXE` / `PLAT_BUILD_OBJ` / `PLAT_BUILD_OBJ_WIN64` / `PLAT_BUILD_KEX` / `PLAT_BUILD_ROM_BIN`）与 `platform_build_from_asm(asm_code, asm_len, kind, out_path)`。新增 `PLAT_BUILD_OBJ_WIN64` 的理由：`--object-format=win64` / `--user-program` 的 Tatum 语法 + Win64 ABI 裸机对象无法与 `PLAT_BUILD_OBJ` 共用（同一枚举需区分 MASM 与 Tatum 语法）。
  - `src/platform/windows/win_masm.c` / `win_masm.h`：抽出 `run_assemble_link`（工作目录内批处理、TMP/TEMP 覆盖与恢复），新增 `write_asm_text` 与 `masm_build_from_asm`：在输出目录下建 `.matum_masm_<pid>_<tick>` 工作目录，写 `unit_0.asm`，按 kind 调 `masm_assemble_freestanding` / `masm_assemble_win64_tatum` / `masm_link_static_kex` / `run_assemble_link`，退出前 `remove_work_dir`。
  - `src/platform/rom8086/rom8086.c` / `.h`：新增 `rom8086_build_from_asm`，汇编文本写到输出镜像旁 `%s.matum-%d-%lu.asm`，调用 `rom8086_assemble` 后无论成败 `remove`；打开/写入/关闭失败均走 `diag_error` 返回 -1。
  - `src/platform/linux/linux_asm.c` / `.h`：新增 `write_text_file` 与 `linux_build_from_asm`，沿用 `/tmp/matum_%d_0.s` 命名，按 kind 分派 `linux_assemble_link` / `linux_assemble_freestanding` / `tatum -f win64 -o` / `tatum` + `tatum-link --target=kex`，末尾 `unlink` 临时汇编（KEX 分支另删临时 `.o`）。
  - `src/platform/windows/platform_win.c`、`src/platform/linux/platform_linux.c`：导出 `platform_build_from_asm`，`PLAT_BUILD_ROM_BIN` 分派 `rom8086_build_from_asm`，其余分派对应汇编后端。
  - `src/main.c`：仅当 `asm_only && !output_asm` 时派生默认汇编路径；有显式 `output_asm`（`-S` 默认或 `-c`）仍 `write_file` 保留；无 `output_asm` 时四种产出改调 `platform_build_from_asm`（`target_8086` / `format_kex` / `target_freestanding` / 默认 EXE）。
  - `tests/l2_tmp_isolation/test.py`：新增 7 条用例（`single_no_asm_beside_source`、`failed_build_no_asm_left`、`default_build_no_asm_left`、`explicit_S_default_asm_preserved`、`freestanding_no_asm_left`、`rom8086_no_asm_left`、`kex_no_asm_left`）；后 3 条在 L2 驱动下 `[SKIP]`（L2 无 `--format=kex`、且 freestanding/rom8086 的 `-o` 模式仍残留 `.asm`，见偏离项 BUG-073）。
  - `docs/06-low-level-design.md`（0.58→0.59）：CLI 一节新增「产物与中间文件（ADR-0052）」契约段。
  - `docs/07-traceability.md`（0.88→0.89）：FR-21 / FR-26 行补测试证据并改注记。
  - `docs/plan/status.md`（0.162→0.163）：§1 新增 TC-0174 实测记录、§2 未验证面新增 Linux 后端未实跑条目。
  - `docs/plan/next-phase-plan.md`（0.9→0.10）：§2.1 缺陷台账 Open=2（BUG-072、BUG-073）、§2.2 第 7 条记 BUG-071 闭环与 BUG-073 发现。
  - `docs/adr/0052-*.md`（0.1→0.2）：新增「实施记录（TC-0174，2026-12-27）」。
  - `.ai/bug-log.md`：BUG-071 → `Fixed` 附实测；新增 BUG-073（`Open`）；汇总表同步。
- **偏离项 / 白名单扩展（均经用户批准）**：
  - `tests/rom8086/test.py` 纳入白名单并做最小改动：全量回归发现 `compile_rom` 原依赖默认编译留下的 `<stem>.asm`（两条失败），经用户批准改为显式 `-c <asm> -o <bin>`，原有断言（`bits 16` / `org 0` / `mtm_data_start:` / `mtm_data_end:` / `rep movsb` / 校验和 / `0xEA @0xFFF0`）全部保留；套件 16/16。
  - 按用户批准清单一次性删除 `tests/` 下 179 个修复前残留的未跟踪 `.asm`（保留 4 个已跟踪手写汇编 `tests/rom8086/smoke_bios.asm`、`tests/x64_os/boot/loader.asm`、`tests/x64_os/boot/mbr.asm`、`tests/x64_os/kernel/isr.asm`，排除 `tests/_test_tmp/`）。
- **验证记录**：
  - 红：`python tools/test.py -c l2_tmp_isolation` → C11 6/11（5 条新用例失败，源目录出现 `<名>.asm`），L2 6/6。
  - 绿：C11 11/11、L2 6/6；`rom8086` 16/16；`outpath` 15、`freestanding` 28、`basics` 11、`multimod` 8、`panic` 16（合计 78/78）。
  - 全量：C11 `Total: 754 | Passed: 754 | Failed: 0 | Wall: 128.3s`；L2（`bootstrap/l2_stage3.exe`）`Total: 560 | Passed: 560 | Failed: 0 | Wall: 78.8s`。
  - 残留对比：一次 C11 全量前后 `tests/`（不含 `_test_tmp/`）`.asm` 183 → 183（179 个残留 + 4 个已跟踪手写），新增 0；L2 全量后同样 183、新增 0。
  - 手工探测：`--object-format=win64`、`--user-program`、显式 `-c` 与 `-o` 并给时 `keep.asm` / `keep.exe` 同时保留；输出路径被目录占用导致链接失败后临时工作目录已清空。
  - 未验证：Linux 后端仅实现未实跑（本机 Windows 宿主），已在 `docs/plan/status.md` §2 登记。
  - 收口门禁：`python tools/verify.py --bootstrap` 见 `docs/plan/status.md` 与 `.ai/sessions/SESSION-20261227-02.md`。
- **未提交**：按红线未执行 `git add/commit/push`，变动保留在工作区待用户决定。
