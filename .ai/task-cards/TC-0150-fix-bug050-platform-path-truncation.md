---
card_id: TC-0150
title: 修复 BUG-050：平台层默认产物名与内部路径拼接改为检长诊断
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-21, FR-24, FR-26]
related_adr: [ADR-0006, ADR-0009]
related_task: [T-16]
---

# TC-0150 修复 BUG-050：平台层默认产物名与内部路径拼接改为检长诊断

## 目标

`src/platform/` 仍有与 BUG-047～049 同源的静默截断：

- `platform_default_exe_name`（`platform_win.c` / `platform_linux.c`）用
  `static char name[512]`：basename 超长时把 `len` 静默截到 507/511 字节再拼
  `.exe` 或直接截断返回；接口无长度反馈，调用方无法判断是否被截。
- `win_masm.c` 的 `PATH_BUF 1024` 路径缓冲：`join_path` / `to_abs_path` /
  `path_dirname` 均 `snprintf` 静默截断；`main` 允许 2047 字节的 `-o`/`-c`，
  落到平台层会被截到 1023 字节后照常执行汇编/链接，产物名错位。
- `linux_asm.c` 的 `link_cmd[4096]` 拼接未检查 `snprintf` 返回值；`pos` 超限后
  `sizeof(link_cmd) - pos` 下溢可越界写入。
- `platform_win.c` / `platform_linux.c` 的 `PLAT_PATH_MAX 2048` 目录遍历
  （`platform_mkdir_p` / `platform_copy_tree` / `platform_remove_tree` /
  `platform_list_dir`）用 `snprintf` 拼接子路径，超限静默截断后读写错误路径。

本卡把上述点统一改为检长并给出显式失败/诊断，上限对齐 `MAIN_PATH_MAX 2048`，
补可运行回归用例，不可运行验证的剩余分支登记风险。

## 依据（原文引用）

- **BUG-050**（`.ai/bug-log.md`）：「平台层 `platform_default_exe_name` 与汇编/链接
  临时路径仍可能静默截断」；修法：「`platform_default_exe_name` 改为调用方传缓冲/返回
  状态并检长诊断；平台层内部路径拼接逐处检长（或统一上限并在超限时返回错误）；补超长
  basename / 近限 `-o` 回归用例；需评估是否动平台接口契约（L2，需任务卡）。」
- **FR-21**（`docs/03-requirements.md`）：「平台抽象：汇编+链接、默认产物名、源文件
  后缀、路径列表分隔符、`stdio` 实现文件选择」。**FR-24**：「诊断：编译失败写 stderr，
  含文件、行号与原因；退出码非 0」。**FR-26**：「命令行接口…每个选项至少被一个用例或
  脚本覆盖」。
- **TC-0146～TC-0149 先例**：同源静默截断统一改为
  `diag_error` 检长诊断，文案 `<what> is too long (<n> bytes, limit <cap-1> bytes)`，
  路径上限对齐下游 2048。
- **用户 2026-12-25 续作指令**：「继续」→ 续 TC-0149 遗留 BUG-050（Open，待开卡）。

## 变更级别与理由

**L2**：改 `src/platform/platform.h` 的 `platform_default_exe_name` 接口（跨模块契约），
改平台层路径处理与错误返回；不改 CLI 选项语义、默认产物命名规则、代码生成/汇编输出、
不变量。

## 加载的上下文

- [x] AGENTS.md、docs/01-charter.md、docs/03-requirements.md（FR-21/24/26）
- [x] .ai/bug-log.md（BUG-050 与 BUG-047～049 口径）、docs/plan/risks.md（RISK-25 口径）
- [x] src/main.c（预检区 1371-1401、包构建分支、单文件产物分支、usage）
- [x] src/platform/platform.h、windows/platform_win.c、windows/win_masm.c、
  linux/platform_linux.c、linux/linux_asm.c
- [x] tests/outpath/test.ps1、tests/scripts/test_runner.ps1

## 允许改动的文件（白名单）

- `src/main.c`
- `src/platform/platform.h`
- `src/platform/windows/platform_win.c`
- `src/platform/windows/win_masm.c`
- `src/platform/linux/platform_linux.c`
- `src/platform/linux/linux_asm.c`
- `tests/outpath/**`
- `docs/plan/risks.md`（新增 RISK-26，version 0.15 → 0.16）
- `.ai/task-cards/TC-0150-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、`.ai/bug-log.md`

## 明确禁止

- 不得改默认产物命名规则（Windows 追加 `.exe`、Linux 不追加；去扩展名规则不变）。
- 不得改 CLI 选项语义、`-o`/`-c` 2047 字节上限、代码生成与链接行为。
- 不得改 `src/ir/`、`src/backend/`、锁/清单/registry 模块、测试运行器。
- 不得删改既有测试断言；未获许可不得 `git commit` / `git push`。

## 实现要点

1. **接口** `platform.h`：
   `int platform_default_exe_name(const char *input_file, char *out, size_t out_cap,
   size_t *needed);`
   成功写 NUL 结尾名并返回 1；放不下返回 0、不写 `out`（可写空串）、把所需长度
   （含平台后缀，不含 NUL）写入 `*needed`（`needed != NULL` 时）。
2. **两平台实现**：Windows = basename 去最后 `.` 后扩展名取前缀 + `.exe`；Linux = 仅
   basename 去最后扩展名。basename 取最后 `/` 或 `\` 之后。`out_cap` 判定 `need >= out_cap`。
3. **main.c**：
   - `print_usage`：小缓冲派生示例名，失败回退 `"program"`。
   - 单文件预检区（`!have_pkg_manifest`，1378-1401）在 `!output_exe && !asm_only` 的
     最后 else 分支派生 `default_exe_file`，失败 `diag_error(input_file, ..., "output
     file path is too long (%zu bytes, limit %zu bytes)", need, sizeof - 1)` 并返回 1；
     1745 行直接复用。
   - 包构建分支在 `ref_out` 派生处预检 `pkg_default_exe`（锚 `manifest_file`），
     1570 行直接用；失败释放 `pkg_build`/`runtime_ast` 后返回 1。
4. **win_masm.c**：`PATH_BUF 2048`；`join_path` / `to_abs_path` / `path_dirname` 改返回
   int（0 超限不写）；`make_work_dir` 返回 -1 超限（打印
   `error: temporary MASM working directory path is too long (N bytes, limit 2047 bytes)`）、
   0 创建失败、1 成功；关键路径（exe_abs/asm_abs/obj_files/bat_file/probe_file/
   result_file / cmd 拼接）超限打印
   `error: <what> is too long (N bytes, limit M bytes)` 并清理后返回 1；工具探测
   （tool_on_path / find_tatum_tool / find_vcvars）超限跳过候选或返回失败。
5. **linux_asm.c**：`link_cmd` 首拼与逐对象拼接检查 `snprintf` 返回值，超限打印
   `error: linker command line is too long` 并返回 1（先不越界）。
6. **platform_win.c / platform_linux.c**：目录遍历各 `snprintf` 拼接改为先判长：
   `platform_mkdir_p`/`platform_copy_tree`/`platform_list_dir` 返回 0 失败；
   `platform_remove_tree` 跳过超限子项（void 尽力清理）；不再截断使用。

## 测试计划（先于实现填写）

在 `tests/outpath/test.ps1` 追加（保留既有 7 条断言）：

- `outpath/tc0150_default_exe_path_too_long`：输入 2048 字节无扩展名裸名 +
  `-c <短路径>`（绕过汇编默认派生）→ 前置派生默认 exe 名超限：
  `error: output file path is too long (<2048+平台后缀字节数> bytes, limit 2047 bytes)`。
- `outpath/tc0150_masm_workdir_path_too_long`（Windows）：`-o <2038 字节目录>/out.exe`
  （2046 字节通过 `-o` 检长）+ `-c build/_outpath_tc0150_dummy.asm` + 真实输入
  `tests/basics/HelloWorld.mtm` → 平台层拼临时工作目录超限：
  `error: temporary MASM working directory path is too long (`。

红阶段预期：旧构建两用例均 FAIL（分别报 `cannot open file` 与
`cannot create temporary MASM working directory`）。绿阶段预期：outpath 全绿。

## 验收

- [x] 红阶段：`.\\test.ps1 -Category outpath -NoReport` → 7/9（2 failed：`tc0150_default_exe_path_too_long` 报 `cannot open file`、`tc0150_masm_workdir_path_too_long` 报长路径 `error[LK011]: cannot open output file`）
- [x] 绿阶段：`.\\test.ps1 -Category outpath -NoReport` → 9/9
- [x] `.\\verify.ps1` 通过（637/637；check_docs / doc_version / docs_site 均 0 error）
- [x] bootstrap 固定点一致（`.\\bootstrap.ps1 -NoClean` → native bootstrap OK，stage1/stage2 SHA256 均为 `14553AE1…8DD047`）
- [x] 提示音：done（完成后触发）
- [x] DoD 任务级清单全部勾选（受影响套件 basics 11/11、multimod 8/8、freestanding 27/27、rom8086 15/15、libpath 12/12）

## 需要同步的文档

- [x] `docs/plan/risks.md`：新增 RISK-26（不可运行时验证的平台层路径分支），version 0.15 → 0.16
- [x] `.ai/task-cards/README.md`（TC-0150 登记 → Done）
- [x] `.ai/sessions/SESSION-20261225-15.md`（交接记录）
- [x] `.ai/bug-log.md`（BUG-050 → Fixed；无新增遗留）

## 实际改动 / 偏离项（完成后填写）

**实际改动**（均在本卡白名单内）：

- `src/platform/platform.h`：`platform_default_exe_name(input, out, out_cap, &needed)`
  改返回 int（1 成功；0 溢出不写 out，`*needed` 返回所需长度含平台后缀不含 NUL）。
- `src/platform/windows/platform_win.c`：按新签名实现（basename 取最后 `/` 或 `\`，
  去最后 `.` 后扩展名取前缀 + `.exe`，`need >= out_cap` 返回 0）；新增
  `plat_path_join` 并用于 `mkdir_p`（先检总长）/`copy_tree`/`remove_tree`（超限跳过子项）/
  `list_dir`，删除静默截断。
- `src/platform/linux/platform_linux.c`：按新签名实现（去扩展不追加后缀）；同样用
  `plat_path_join` 改造 `mkdir_p`/`copy_tree`/`remove_tree`/`list_dir`。
- `src/platform/windows/win_masm.c`：`PATH_BUF 1024 → 2048`；`join_path`/`to_abs_path`/
  `path_dirname` 改返回 int；新增 `report_path_too_long` 统一报
  `error: <what> is too long (N bytes, limit M bytes)`；`make_work_dir` 返回 -1 超限并报
  `temporary MASM working directory path is too long (...)`；exe/汇编/对象/批处理脚本/
  探测脚本/命令行拼接逐处检长；`tool_on_path`/`find_tatum_tool`/`find_vcvars` 超限跳过
  候选或返回失败；新增 `free_unit_paths` 统一释放阵列与工作目录。
- `src/platform/linux/linux_asm.c`：`link_cmd` 首拼与逐对象拼接检查 `snprintf` 返回值，
  超限报 `linker command line is too long` 返回 1（消除 `pos` 超限后 `sizeof - pos` 下溢）。
- `src/main.c`：usage 用小缓冲派生示例名；单文件预检 `!output_exe && !asm_only` 的 else
  分支派生 `default_exe_file`（读源前，锚输入文件，超限 `output file path is too long`
  返回 1）并在 1745 行复用；包构建分支预检 `pkg_default_exe`（锚 `manifest_file`）并
  在 1570 行复用。
- `tests/outpath/test.ps1`：追加 2 条用例
  （`tc0150_default_exe_path_too_long` 平台动态计算后缀字节数、
  `tc0150_masm_workdir_path_too_long` 仅 Windows 跑）；`tests/outpath/meta.json` 更新描述。
- 记录：`.ai/bug-log.md`（BUG-050 → Fixed、汇总表）、`.ai/task-cards/README.md`、
  `.ai/sessions/SESSION-20261225-15.md`、`docs/plan/risks.md`（RISK-26，0.16）与重新生成的
  `docs/site/`。

**验证记录（实跑）**：

- 红：`.\test.ps1 -Category outpath -NoReport` → **7/9（2 failed）**（首次运行时脚本内
  临时变量误用保留名 `$isWindows` 触发 PowerShell 只读告警，已改名 `$isWinOs`；
  改名前 2 条新增用例已按预期 FAIL）。
- 绿：同命令 → **9/9**。
- 受影响套件：basics 11/11、multimod 8/8、freestanding 27/27、rom8086 15/15、
  libpath 12/12。
- 全量：`.\verify.ps1` → **VERIFY OK，637/637**，check_docs 0/0、doc_version 0 error
  （88 份受锁文档）、docs_site 0 error，退出码 0。
- 自举：`.\bootstrap.ps1 -NoClean` → native bootstrap OK，stage1/stage2 SHA256 一致
  `14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047`。

**偏离项 / 遗留**：

- 无白名单外代码改动。
- 包构建默认 exe 超限、`platform_win.c` 目录遍历、除工作目录外的 `win_masm` 分支、
  Linux 侧 `linux_asm.c`/`platform_linux.c` 分支在本机无法运行验证（无 Linux 环境 /
  Windows `MAX_PATH` 限制），已登记 **RISK-26**（低，接受剩余风险）。
- 未 `git commit`（待用户授权）。

