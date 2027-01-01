---
card_id: TC-0197
title: MAC-12 新增宿主冒烟套件（可执行文件头校验 + 运行输出/退出码，三平台同步可用）
level: L1
status: Done
owner: funnyddq
created: 2026-12-28
related_fr: [FR-20, FR-25]
related_adr: [ADR-0054]
related_task: [MAC-12]
---

# TC-0197 MAC-12 新增宿主冒烟套件

## 目标

MAC-01～MAC-11 已把 macOS x86_64 hosted 的平台层、Darwin 运行时、Win32 垫片、L2 前端与测试夹具全部收口（macOS 46 套件 757 PASS / 0 FAIL）。但尚无一条**独立冒烟用例**直接锁住「编译产物是本机原生可执行文件头 + 真实运行得到预期 stdout 与退出码」这一终态事实。本卡按 `docs/plan/macos-hosted-target-plan.md` §4 `MAC-12` 与 §6 验收标准 3，新增 `tests/hosted_smoke/` 套件，在 macOS 校验 Mach-O 64 头并真实运行，同时 Windows（PE32+）与 Linux（ELF64）同步可用，不使用 skip 换绿。

## 依据（原文引用）

- FR-20 验收标准：「Windows MASM 回归；`tests/freestanding/test_linux.py` 验证 Linux 普通目标、无宿主胶水 ELF64、确定性及 GCC C 调用方/被调方互操作；macOS 验收随 `MAC` 切片补齐（当前未实现）」（FR-20 正文另注 macOS 按 ADR-0054 立项、未落地前不宣称可用）
- FR-25 验收标准：「`.\test.ps1` 一条命令跑全部套件并产出报告；失败时退出码非 0」
- 计划判据：`docs/plan/macos-hosted-target-plan.md` §4 `MAC-12`：「新增本机冒烟用例（Mach-O 产物头校验 + 运行输出/退出码；非 Windows 跳过等价无效）」；验收「冒烟用例在 macOS 与 Windows 均真实运行通过；新行为均有红→绿证据」；§6 第 3 条「`HelloWorld` 与至少一个多模块/文件 I/O 用例编出 Mach-O 并在本机运行得到预期 stdout 与退出码（冒烟用例固化）」
- ADR：`ADR-0054`（Accepted，2026-12-27 用户批准，macOS x86_64 一等 hosted 目标）

## 变更级别与理由

**L1**：只新增独立测试套件与对应实测/追踪文档同步，不改编译器实现、不改公开契约/CLI/IR、不改语言行为、不改不变量；`macos-hosted-target-plan.md` §4 `MAC-12` 已登记为 L1，前置 MAC-04～MAC-11 全部完成。

## 加载的上下文

- [x] `AGENTS.md`
- [x] `docs/00-index.md`
- [x] `docs/03-requirements.md`（FR-20 / FR-25 原文）
- [x] `docs/plan/macos-hosted-target-plan.md`（§4 MAC-12、§6 验收标准）
- [x] `docs/process/task-card.md` 与 `docs/process/tdd-policy.md`
- [x] `.ai/sessions/SESSION-20261228-08.md` 与 `docs/plan/status.md`（最新实测基线）

## 允许改动的文件（白名单）

- `tests/hosted_smoke/meta.json`（新增套件元数据）
- `tests/hosted_smoke/test.py`（新增冒烟用例驱动）
- `tests/hosted_smoke/*.mtm`（新增最小冒烟源，含 HelloWorld、带参非零退出码、多模块入口两文件）
- `docs/plan/status.md`（登记本轮实测数字，version +0.1）
- `docs/07-traceability.md`（FR-20 行补齐 `tests/hosted_smoke` 覆盖映射，version +0.1）
- `.ai/task-cards/TC-0197-mac12-hosted-smoke-suite.md`（本卡，确认后转 Confirmed / Done）
- `.ai/sessions/SESSION-20261228-09.md` + 重跑 `python tools/gen_ai_index.py` 更新 `.ai/task-cards/INDEX.md` 与 `.ai/sessions/INDEX.md`

## 明确禁止

- 不改 `src/`、`compiler/`、`tools/`、`CMakeLists.txt` 与任何既有测试套件断言。
- 不新增 `skip`、不放宽断言、不用编译产物反填期望值（TDD Policy §3）。
- 不改 FR/ADR 状态，不把 macOS 写成「正式支持平台」（FR-20 口径仍为按 MAC 切片实施中）。
- 不动兄弟仓（`tatum`/`atalanta` 等）；不做 `git add/commit/push`/建分支（AGENTS.md 红线 9、11）。
- 不修改白名单外任何文件；一轮卡只做一次 `+0.1` 升版。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `tests/hosted_smoke/meta.json`：登记中英文名、说明与排序，供 `tools/test.py` 自动发现与报告展示。
   - `tests/hosted_smoke/test.py`：按 `test_runner.get_host_caps()["object_format"]` 选择期望头规范，调用 `matumc` 编译最小源、读取产物头校验、真实运行并断言 stdout 与退出码，最后 `emit_suite_result()`。
   - `tests/hosted_smoke/hello.mtm`：最小 HelloWorld 源，期望 stdout `Hello, World!`、退出码 0。
   - `tests/hosted_smoke/args_exit.mtm`：打印传入参数并以固定非零码（7）退出的源，覆盖错误路径与命令行参数。
   - `tests/hosted_smoke/mod_main.mtm` + `tests/hosted_smoke/mod_lib.mtm`：多模块/跨单元调用源，期望精确 stdout 与退出码 0（对应 §6 第 3 条）。
   - `docs/plan/status.md`：记录本轮红/绿实测数字与新基线。
   - `docs/07-traceability.md`：FR-20 覆盖列补 `tests/hosted_smoke`。
2. **技术取向**：沿用 `tests/freestanding/test.py` 的手写自定义用例风格，复用 `tests/scripts/test_runner.py` 的 `get_host_caps()` / `resolve_compiler()` / `run_cmd()` / `add_custom_result()` / `emit_suite_result()`；产物头校验用 Python `struct` 按格式规范解析（不依赖外部工具，跨平台一致）；编译与运行全部真实执行，`subprocess` 传 `MATUM_HOST_CAPS` 与 `MATUM_LIB_PATH` 由 `tools/test.py` 注入。
   - 期望头规范（手工推导，非编译器反填）：
     - `macho64`：`MH_MAGIC_64 = 0xfeedfacf`、`cputype = 0x01000007`（`CPU_TYPE_X86_64`）、`filetype = 2`（`MH_EXECUTE`）；
     - `coff64`（PE32+ 可执行）：`MZ` 开头、`e_lfanew` 处 `PE\0\0`、COFF `Machine = 0x8664`；
     - `elf64`：`\x7fELF`、`EI_CLASS = 2`、`EI_DATA = 1`、`e_machine = 62`（`EM_X86_64`）、`e_type = 2`（`ET_EXEC`）。
3. **兼容性与影响面**：纯新增套件，既有 46 套件的源码/断言/计数零变化；全量自动发现套件数 46→47，用例数 +3；Windows 与 Linux 分支同样真实编译并校验各自格式头（不是 macOS 专用 skip 套件）；固定点不受影响（不碰 `src/`/`compiler/src/` 与代码生成）；`FR-20` 支持口径不变。
4. **被否决方案与理由**：
   - ① 把头部断言塞进 `tests/freestanding/test.py`：否决——该套件语义是 `--target=x64-freestanding` 无宿主胶水，混入 hosted 可执行头会污染职责且无法覆盖「运行输出/退出码」。
   - ② 在 `meta.json` 用 `host_caps` 覆写让非 macOS 跳过，或仅 macOS 跑：否决——直接违反 MAC-12「非 Windows 跳过等价无效」与 `AGENTS.md`「禁止新增 skip 换绿」。
   - ③ 从被测编译器输出提取期望头字节：否决——违反 TDD Policy §3「期望值必须来自规范或手工推导」。
5. **验证方式与期望值来源**：期望头来自 Mach-O / PE32+ / ELF64 格式规范；stdout 与退出码来自冒烟源程序手工推导。红阶段用「变异验证」证明断言有效：先写入套件与用例，临时把 `hello_executable_header_and_run` 的期望魔数改错（例如 Mach-O 期望 `0xfeedface`），跑 `python3 tools/test.py -c hosted_smoke` 应看到 1 条 FAIL；再恢复规范期望跑绿。绿阶段 `python3 tools/test.py --compiler build/debug/matumc -c hosted_smoke` 期望 3/3，随后全量 `python3 tools/test.py --compiler build/debug/matumc` 期望 47 套件全绿、无回归；文档改动跑 `python3 tools/check_docs.py` 与 `python3 tools/doc_version.py --check`。

## 测试计划（先于实现填写）

- 新增 / 修改的用例：`hosted_smoke/hello_executable_header_and_run`、`hosted_smoke/argv_and_exit_code`、`hosted_smoke/multifile_run`
- 红阶段命令与预期失败：`python3 tools/test.py --compiler build/debug/matumc -c hosted_smoke`（带错误魔数变异）→ 1 FAIL / 2 PASS；证明头校验断言真实生效
- 绿阶段命令与预期通过：`python3 tools/test.py --compiler build/debug/matumc -c hosted_smoke` → 3 PASS / 0 FAIL；全量 → 47 套件 0 FAIL

## 验收

- [x] 红阶段：先写用例并看到失败（记录命令 + 失败数）
- [x] 绿阶段：实现后 `python3 tools/test.py` 全绿（记录命令 + 通过数）
- [x] `python3 tools/check_docs.py` 与 `python3 tools/doc_version.py --check` 双绿；`python3 tools/verify.py` 通过（VERIFY OK，Release 编译器 47 套件 760/0）
- [x] `python3 tools/gen_ai_index.py` 已更新索引
- [x] 受控文档已 `--bump` 且本卡只升一轮
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `docs/07-traceability.md` FR-20 行（0.97→0.98）
- [x] `docs/plan/status.md` 实测快照（0.181→0.182）
- [x] `.ai/sessions/SESSION-20261228-09.md` 交接记录

## 实际改动 / 偏离项（完成后填写）

- 新增：`tests/hosted_smoke/{meta.json,test.py,hello.mtm,args_exit.mtm,smoke_lib.mtm,mod_main.mtm}`。
- 红证据：`python3 tools/test.py --compiler build/debug/matumc -c hosted_smoke`（Mach-O 魔数变异 `0xfeedface`）→ 2 PASS / 1 FAIL，仅 `hello_executable_header_and_run` 失败。
- 绿证据：`python3 tools/test.py --compiler build/debug/matumc -c hosted_smoke` → 3/3；全量 `python3 tools/test.py --compiler build/debug/matumc` → 47 套件 760 PASS / 0 FAIL（Wall 174.1s，较 MAC-11 +3，零回归）。
- 偏离项：`args_exit.mtm` 按 `tests/unsafe/unsafe_block_deref.mtm` 的语句块形态调用 `sys::sys_argc()`/`sys::sys_argv(1, ...)`（本语言 `unsafe { }` 是语句块而非表达式），打印参数个数 `2` 与参数存在标记 `smoke-arg`，而非直接打印参数字符串本身；其余断言（stdout 精确匹配、退出码 7、头校验规范）与方案一致。
- 未验证面：Windows PE32+ 与 Linux ELF64 头分支待对应宿主复核；macOS 支持口径仍为实施中（FR-20）。
