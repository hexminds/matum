---
card_id: TC-0151
title: 方案 A：main.c 的 OS 路径失败点追加 Windows MAX_PATH 提示（BUG-051）
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-21, FR-24, FR-26]
related_adr: [ADR-0006, ADR-0009]
related_task: [T-16]
---

# TC-0151 方案 A：main.c 的 OS 路径失败点追加 Windows MAX_PATH 提示（BUG-051）

## 目标

`MAIN_PATH_MAX 2048` 是防截断的内存安全上限，不是 Windows 可用路径长度承诺：
`src/platform/windows/` 走 ANSI 家族（`fopen` / `MoveFileExA` / `FindFirstFileA` /
`CreateProcessA` / `_access`），实际受 Win32 `MAX_PATH`（260 字符）约束。当前
260–2047 字节的路径能通过 `main.c` 检长，落到 OS 打开/写入/链接失败时只报
`cannot open file` / `failed to write ...` / `compilation failed`，用户看不出
是路径过长。本卡按方案 A：**不在调用前按 260 预拒绝**（Linux `PATH_MAX` 4096、
开启长路径的 Windows 260+ 合法），仅在 `main.c` 的 OS 失败点、路径长度 ≥ 260 时
追加一行可操作提示，提示开启长路径或换短路径；短路径行为与既有诊断不变。顺带
登记并按 Fixed 收口 BUG-051。

不做 >260 的端到端支持（方案 C 需改平台层全部文件 API 与外部工具链，另开卡）。

## 依据（原文引用）

- **FR-24**（`docs/03-requirements.md`）：「诊断：编译失败写 stderr，含文件、行号与原因；
  退出码非 0；成功时退出码 0」。
- **FR-21 / FR-26**：CLI 输入边界与 `-o` / `-c` / `--config` 选项覆盖。
- **用户 2026-12-25 指令**：「按方案 A 改，把失败点的诊断写进 main.c」。
- **方案 A 口径**（本轮回复）：260–2047 字节路径失败时附加
  `path exceeds Windows MAX_PATH (260); enable LongPathsEnabled or use a shorter path`；
  不在 `main.c` 预拒绝；`2048` 仅作防截断上限。
- **RISK-26**（`docs/plan/risks.md`）：Windows 本机无法构造 2048 字节真实目录，
  故 260–2047 区间只能靠失败路径回归（路径不存在时 OS 直接报错后走到提示分支）。

## 变更级别与理由

**L2**：改 `src/main.c` 的 CLI 失败诊断文本（stderr 追加提示行），不改 CLI 语义、
产物命名、代码生成、链接器行为与不变量；不改 `src/platform/**`（平台层仍保持
ANSI API 现状，按方案 A 明确接受 260 上限）。

## 加载的上下文

- [x] AGENTS.md、docs/01-charter.md、docs/03-requirements.md（FR-21 / FR-24 / FR-26）
- [x] .ai/bug-log.md（BUG-049 / BUG-050 口径）、TC-0149 / TC-0150 先例
- [x] src/main.c（`read_file` / `write_file` 调用点、`parse_lib_config`、
  `read_config_registry_root`、包构建与单文件产物分支、链接失败分支）
- [x] src/utils.c（`read_file` / `write_file` 的 stderr 报错文案）
- [x] src/platform/windows/platform_win.c、win_masm.c（确认 ANSI API 与 `PLAT_PATH_MAX`）
- [x] tests/outpath/test.ps1、tests/outpath/meta.json、tests/scripts/test_runner.ps1

## 允许改动的文件（白名单）

- `src/main.c`
- `tests/outpath/test.ps1`、`tests/outpath/meta.json`
- `.ai/task-cards/TC-0151-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、
  `.ai/bug-log.md`

## 明确禁止

- 不得改 `src/platform/**`（方案 C 的宽 API 改造本卡不做）；不得改 `src/utils.c`。
- 不得在 `main.c` 引入 `#ifdef _WIN32` 等平台条件编译（AGENTS.md §11）；提示为
  平台中立的长度判断，文案说明 Windows 约束。
- 不得在 OS 调用前按 260 预拒绝路径（不得把 2048 上限改小，不得改既有 2048 检长
  诊断与 CLI 语义）。
- 不得改 `tests/scripts/test_runner.ps1`；不得删改既有断言。
- 不得改受控文档（`docs/**`）；未获许可不得 `git commit` / `git push`。

## 实现要点

1. `src/main.c` 新增 `path_failure_hint(const char *path)`：`strlen(path) < 260` 直接
   返回；否则向 stderr 补一行
   `hint: path is <N> bytes; Windows cannot open paths over 260 characters unless
   long-path support is enabled (LongPathsEnabled); enable it or use a shorter path`。
   只在 OS 调用已经失败后调用，不改变返回码与既有错误行。
2. 失败点接线（均保持原错误行在前、提示在后）：
   - 读失败：`parse_lib_config` 的 `cannot read config file`；
     `read_config_registry_root` 的 `read_file` 失败；单文件 `read_file(input_file)`
     失败；prelude `cannot read prelude file`。
   - 写失败：包构建 `failed to write interface file` / `failed to write assembly file`；
     单文件 `failed to write assembly file`。
   - 外部工具失败：`rom8086_assemble`、KEX 汇编/链接、freestanding 汇编、普通
     `platform_assemble_link`、包构建 `platform_assemble_link_many` 的失败分支补
     各自产物路径的提示。
3. `tests/outpath/test.ps1`：`Invoke-OutpathCase` 支持多片段与拒绝片段；新增
   6 条脚本用例覆盖 260–2047 区间失败提示与短路径不提示（见测试计划）。
4. 记录：`.ai/bug-log.md` 新增 BUG-051（Fixed，TC-0151）；任务卡 README 登记；
   `.ai/sessions/` 交接。

## 测试计划（先于实现填写）

新增 `tests/outpath/test.ps1` 脚本断言（全部在 `tests/outpath/` 内）：

- `outpath/tc0151_input_open_fail_hint`：`-S -c <短路径> <300 字节无扩展名输入>` →
  `error: cannot open file` + 完整提示行 `hint: path is 300 bytes; Windows cannot open
  paths over 260 characters unless long-path support is enabled (LongPathsEnabled);
  enable it or use a shorter path`（红：旧实现无 `hint:` 行）。
- `outpath/tc0151_assembly_write_fail_hint`：`-S -c <300 字节目录>/out.asm
  tests/basics/HelloWorld.mtm` → `error: failed to write assembly file` +
  `hint: path is 308 bytes;`（`-o` 在 `-S` 下仍指 exe，不是汇编写出口，故用 `-c`）。
- `outpath/tc0151_package_interface_write_fail_hint`：`--manifest pkg_ok/matum.toml
  -c <300 字节目录>/out.asm -o <dummy>` → `error: failed to write interface file` +
  `hint: path is 309 bytes;`（首个单元 `app`：300+1+3+5）。
- `outpath/tc0151_config_read_fail_hint`：`--config <300 字节>.json -S -c <短路径>
  tests/basics/HelloWorld.mtm` → `error: cannot read config file` +
  `hint: path is 305 bytes;`。
- `outpath/tc0151_link_output_fail_hint`：`-c <build 下短 asm> -o <300 字节目录>/out.exe
  tests/basics/HelloWorld.mtm` → `error: compilation failed` +
  `hint: path is 308 bytes;`。
- `outpath/tc0151_short_path_failure_no_hint`：`-S -c zz_no_such_dir_tc0151/out.asm
  tests/basics/HelloWorld.mtm` → 命中 `error: failed to write assembly file`，且
  stderr 不含 `hint:`（拒绝片段）。

红阶段命令：`.\test.ps1 -Category outpath -NoReport`。预期旧实现失败 5 条：5 条正例
因缺少 `hint:` 行 FAIL；反例 `tc0151_short_path_failure_no_hint` 在旧实现上即 PASS
（短路径本来就不提示），作为防"提示条件写宽"锁。实测红阶段 **10/15（5 failed）**。

## 验收

- [x] 红阶段：先写用例并看到失败（`.\test.ps1 -Category outpath -NoReport` → **10/15，5 failed**）
- [x] 绿阶段：实现后 `.\test.ps1 -Category outpath -NoReport` **15/15** 全绿
- [x] `.\verify.ps1` 通过（**VERIFY OK，643/643**）
- [x] 受影响套件（basics / multimod / libpath / freestanding / outpath）复跑全绿
- [x] 受控文档未改（无需 `--bump`）
- [x] 提示音：done（完成后触发）

## 实际改动 / 偏离项（完成后填写）

**实际改动**（均在本卡白名单内）：

- `src/main.c`：
  - 新增 `MAIN_WIN_MAX_PATH 260` 与 `path_failure_hint(path)`：纯长度判断
    （`strlen(path) < 260` 直接返回），向 stderr 追加
    `hint: path is N bytes; Windows cannot open paths over 260 characters unless
    long-path support is enabled (LongPathsEnabled); enable it or use a shorter path`；
    无平台 `#ifdef`、不在 OS 调用前预拒绝、不改返回码与前序错误行。
  - 接线 12 处：`parse_lib_config`（`cannot read config file`）、
    `read_config_registry_root`（`read_file` 失败）、单文件输入读取失败、
    prelude 读取失败、包构建 `.mtmi` 写失败、包构建汇编写失败、单文件汇编写失败、
    包构建 `platform_assemble_link_many` 失败、`rom8086_assemble` 失败、KEX 汇编与
    链接失败、freestanding 汇编失败、普通 `platform_assemble_link` 失败。
- `tests/outpath/test.ps1`：`Invoke-OutpathCase` 支持 `ExpectFragment` 多片段与
  `RejectFragment`；新增 6 条（输入打开失败、汇编写失败、包接口写失败、配置读失败、
  链接输出失败、短路径失败不提示），既有 9 条断言未改。
- `tests/outpath/meta.json`：描述补 BUG-051 / TC-0151。
- 记录：`.ai/bug-log.md` 新增 BUG-051 → Fixed、`.ai/task-cards/README.md` 登记、
  `.ai/sessions/SESSION-20261225-16.md`。

**验证记录（实跑）**：

- 红阶段（旧构建）：`.\test.ps1 -Category outpath -NoReport` → **10/15（5 failed）**：
  5 条正例缺 `hint:` 行 FAIL；反例 `tc0151_short_path_failure_no_hint` PASS。
- 绿阶段（`.\build.ps1 -SkipTest` 重建后）：同命令 → **15/15**。
- 受影响套件：`basics`、`multimod`、`libpath`、`freestanding`、`outpath` 退出码均 0。
- 全量：`.\verify.ps1` → **VERIFY OK，643/643**；`check_docs` 0 error / 0 warning，
  `doc_version` 0 error（88 份受锁文档），`docs_site` 0 error，退出码 0。

**偏离项 / 遗留**：

- 计划稿写红阶段 `9/15（6 failed）`，实测为 **10/15（5 failed）**（反例在旧实现上
  本就 PASS），已按实跑修正，未改断言。
- 计划稿写汇编写失败用 `-S -o`，实测 `-o` 在 `-S` 下仍指 exe、汇编默认写出会落到
  `tests/basics/HelloWorld.asm`；已改为 `-S -c`（并删除误生成的 `.asm`）。
- 仅做方案 A 的提示（`main.c`）；`src/platform/**` 仍用 ANSI API，260 上限与方案 C
  （宽 API + `\\?\`）未做，如需要另开卡。
- 受控文档未改：`docs/09-operations.md` 的 Windows 路径上限说明仍待文档卡处理。
- 未 `git commit`（未获提交许可，改动留在工作区）。
