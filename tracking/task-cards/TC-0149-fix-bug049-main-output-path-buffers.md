---
card_id: TC-0149
title: 修复 BUG-049：main.c 构建产物输出路径与派生默认名改为检长诊断
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-21, FR-26]
related_adr: [ADR-0006, ADR-0009]
related_task: [T-16]
---

# TC-0149 修复 BUG-049：main.c 构建产物输出路径与派生默认名改为检长诊断

## 目标

`src/main.c` 在构造构建产物路径时仍有多处静默截断或越界写入：

- 包构建分支：`out_dir[1024]` 拷贝到 1023 字节即静默截断；`mtmi_path[1024]` 与
  `asm_paths[u] = malloc(1024)` 用 `snprintf` 静默截断，超长时产物写到截短的路径。
- 单文件默认产物名：`default_asm_file[512]`、`default_bin_file[512]`、`default_kex[512]`、
  `default_obj_file[512]` 先 `snprintf` 拷贝输入路径再 `strcat` 扩展名；输入路径达到
  511 字节时 `strcat` 写穿栈缓冲，超过 511 字节时静默截断。
- `-o` / `-c` 显式输出路径没有统一长度检长；KEX 中间对象 `obj_file[1024]` 只有
  `fprintf("KEX object path too long")`，不含锚点与字节数。

本卡把上述路径全部纳入 `MAIN_PATH_MAX 2048`（与 TC-0148 对齐）的显式检长诊断，禁止
`snprintf` 静默截断与 `strcat` 写穿，并补超长回归用例。

## 依据（原文引用）

- **BUG-049**（`.ai/bug-log.md`）：「`src/main.c` 包构建分支 `out_dir[1024]`（拷贝时被
  `len >= sizeof(out_dir)` 静默截到 1023）、`mtmi_path[1024]`、`asm_paths[u] =
  malloc(1024)` + `snprintf`；单文件输出 `default_asm_file[512]`、`default_bin_file[512]`、
  `default_kex[512]`、`default_obj_file[512]`（`snprintf` 拷贝输入路径后 `strcat` 扩展名）、
  `obj_file[1024]`（已检长）外其余均无溢出检查。」
  「修法：统一用 `join_path` / 检长构造产物路径，上限对齐 `MAIN_PATH_MAX`；超限
  `diag_error` 锚 `-o` / `-c` / 输入文件；补超长输出路径回归用例（含 `default_asm_file`
  511→512 边界）。」
- **FR-26**（`docs/03-requirements.md`）：「命令行接口：`-o`、`-c`、`-S`、…；每个选项
  至少被一个用例或脚本覆盖」；**FR-24**：「诊断：编译失败写 stderr，含文件、行号与原因；
  退出码非 0」。
- **TC-0146 / TC-0147 / TC-0148 先例**：同源静默截断统一改为 `diag_error` 检长诊断，
  文案 `<what> is too long (<n> bytes, limit <cap-1> bytes)`，上限对齐下游 2048。
- **用户 2026-12-25 续作指令**：「继续」→ 续 TC-0148 遗留 BUG-049（Open，待开卡）。

## 变更级别与理由

**L2**：改 `src/main.c` 的 CLI 输出路径（`-o`/`-c`）与默认派生产物路径长度处理
（静默截断/写穿 → 显式诊断），涉及公开 CLI 输入边界；不改 CLI 选项语义、产物命名规则、
代码生成、链接器行为、不变量。

## 加载的上下文

- [x] AGENTS.md、docs/01-charter.md、docs/03-requirements.md（FR-21 / FR-24 / FR-26）
- [x] .ai/bug-log.md（BUG-049 与 BUG-046～048 口径）
- [x] src/main.c（产物路径构造、`-o` / `-c` 解析、包构建分支、单文件默认产物分支）
- [x] src/platform/windows/platform_win.c、src/platform/windows/win_masm.c（确认下游
  `PLAT_PATH_MAX = 2048`）
- [x] tests/scripts/test_runner.ps1、tests/multimod/test.ps1、tests/libpath/test.ps1

## 允许改动的文件（白名单）

- `src/main.c`
- `tests/outpath/**`（新增套件：meta.json、test.ps1）
- `.ai/task-cards/TC-0149-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、`.ai/bug-log.md`

## 明确禁止

- 不得改 `matum.toml` / `matum.lock` 格式、CLI 选项语义、默认产物命名规则（如 KEX 默认
  `<input>.kex` 的追加规则）、代码生成与链接行为。
- 不得改 `src/platform/**`（`platform_default_exe_name` 的静默截断按红线 §0.4 记账为
  BUG-050 待开卡）、`src/module.*`、`src/lockfile.*`。
- 不得改测试运行器 `tests/scripts/test_runner.ps1`。
- 不得删改既有测试断言；未获许可不得 `git commit` / `git push`。

## 实现要点

1. **助手（main.c 本地 static）**
   - `derive_output_path(out, cap, input, new_ext, replace_src_ext, what, anchor)`：
     以输入路径为基准派生默认产物名；`replace_src_ext != 0` 时仅当输入以
     `.mtm` 结尾才把该扩展替换为 `new_ext`，否则追加；计算最终长度 `need`，`need >= cap`
     时 `diag_error(anchor, 0, 0, "%s is too long (%zu bytes, limit %zu bytes)", what,
     need, cap - 1)` 并返回 0，禁止截断与 `strcat`。
   - `check_unit_artifact_path(out_dir, name, suffix, what, anchor)`：按
     `out_dir + "/" + name + suffix` 计算总长，超 `MAIN_PATH_MAX` 报
     `interface file path` / `assembly file path` 诊断并返回 0。
2. **显式 `-o` / `-c` 参数**：解析时即用 `main_check_len(v, MAIN_PATH_MAX, "output file
   path" / "assembly file path", "-o" / "-c")` 检长，超限当次返回 1（后出现的同名选项
   不再覆盖超长值）。
3. **单文件默认产物路径**：在读取源码前（`read_file(input_file)` 之前）按实际会使用的
   分支预检并派生到 `MAIN_PATH_MAX` 缓冲（`default_asm_file` / `default_bin_file` /
   `default_kex` / `default_obj_file`，锚输入文件）：
   - `!output_asm` → `assembly file path`（[`asm_ext`](src/main.c)，8086 为 `.asm`）；
   - `!asm_only && !output_exe` 且 `target_8086` → `ROM image path`（`.bin`）；
     否则 `format_kex` → `KEX image path`（追加 `.kex`）；否则 `target_freestanding` →
     `object file path`（`.obj`）。
   - 后续写入/汇编分支直接复用预检缓冲，删除 `snprintf`/`strcat` 推导。
4. **包构建分支**：`out_dir` 提到 `MAIN_PATH_MAX`，用 `directory_of(ref_out, ...)` 取代
   静默截断；在单元循环前用 `check_unit_artifact_path` 预检每个单元的 `.mtmi` 与汇编
   路径（锚 `-c` 或 `-o`），超限直接释放后返回 1，不产生半成品；`asm_paths[u]` 按实际
   长度分配。
5. **KEX 中间对象**：`obj_file[MAIN_PATH_MAX]`，`snprintf` 返回值超限时
   `diag_error(output_exe ? "-o" : input_file, 0, 0, "KEX object file path is too long
   (%zu bytes, limit %zu bytes)", ...)` 返回 1。

## 测试计划（先于实现填写）

新增套件 `tests/outpath/`（`meta.json` order 37 + `test.ps1`）：

- 表驱动 `compile_error`：
  - `outpath/o_output_path_too_long`：`-S -o <2048 字节>` →
    `-o: error: output file path is too long (2048 bytes, limit 2047 bytes)`
  - `outpath/c_asm_path_too_long`：`-S -c <2048 字节>` →
    `-c: error: assembly file path is too long (2048 bytes, limit 2047 bytes)`
  - `outpath/c_asm_path_at_limit_write_fails`：`-S -c <2047 字节>`（边界：检长放行，
    走到写文件失败）→ `error: failed to write assembly file`
- 脚本断言（`compile_error` 口径，超长默认输入路径无需真实存在，检长在读源前）：
  - `outpath/default_asm_path_too_long`：`-S <2044 字节无扩展名>` →
    `error: assembly file path is too long (2048 bytes, limit 2047 bytes)`
  - `outpath/default_kex_path_too_long`：`--target=x64-freestanding --format=kex
    <2043 字节>.mtm` → `error: KEX image path is too long (2051 bytes, limit 2047 bytes)`
  - `outpath/package_interface_path_too_long`：`--manifest pkg_ok/matum.toml
    -c <2039 字节目录>/out.asm -o <tmp>` → `-c: error: interface file path is too long
    (2048 bytes, limit 2047 bytes)`（首个单元为 `app`：2039 + 1 + 3 + 5 = 2048）
  - `outpath/package_output_path_too_long`：同上只给 `-o <2039 字节目录>/out.exe` →
    `-o: error: interface file path is too long (2048 bytes, limit 2047 bytes)`

红阶段命令：`.\test.ps1 -Category outpath -NoReport`，预期 7 条中 6 条 FAIL（边界放行
1 条 PASS）：旧实现分别报 `cannot write file` / `failed to write interface file` /
`cannot open file`，无检长诊断。

## 验收

- [x] 红阶段：先写用例并看到失败（`.\test.ps1 -Category outpath -NoReport` → **1/7，6 failed**）
- [x] 绿阶段：实现后 `.\test.ps1 -Category outpath -NoReport` **7/7** 全绿
- [x] `.\verify.ps1` 通过（**VERIFY OK，635/635**，`check_docs` / `doc_version` / `docs_site`
  均 0 error，退出码 0）
- [x] bootstrap 固定点一致（`.\bootstrap.ps1 -NoClean` → `native bootstrap OK`，
  stage1/stage2 SHA256 均为 `14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047`）
- [x] 受控文档未改（无需 `--bump`）
- [x] 提示音：done（完成后触发）
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] 无受控文档改动（本卡只修 CLI 驱动层产物路径缺陷，不改需求/设计契约）
- [x] `.ai/task-cards/README.md`（TC-0149 登记 → Done）
- [x] `.ai/sessions/SESSION-20261225-14.md`（交接记录）
- [x] `.ai/bug-log.md`（BUG-049 → Fixed；新增 BUG-050 记录 platform_default_exe_name 截断遗留）

## 实际改动 / 偏离项（完成后填写）

**实际改动**（均在本卡白名单内）：

- `src/main.c`：
  - 新增 `derive_output_path(out, cap, input, new_ext, replace_src_ext, what, anchor)`：
    以输入路径派生默认产物名（仅当输入以 `.mtm` 结尾时替换扩展，否则追加）；按结果长度
    超 `cap` 报 `<what> is too long (N bytes, limit M bytes)`，不再 `strcat` 写穿或
    `snprintf` 静默截断。
  - 新增 `check_unit_artifact_path(out_dir, name, suffix, what, anchor)`：包构建单元
    `out_dir + "/" + name + suffix` 的检长诊断。
  - `-o` / `-c` 解析时立即 `main_check_len(..., MAIN_PATH_MAX, "output file path" /
    "assembly file path", "-o" / "-c")`，超限当次返回 1（其后的同名选项不再覆盖）。
  - 读源前按实际分支预检并派生 `default_asm_file` / `default_bin_file` / `default_kex` /
    `default_obj_file`（`MAIN_PATH_MAX`，锚输入文件）：`assembly file path`（`.asm`/平台
    ext）、`ROM image path`（`.bin`）、`KEX image path`（追加 `.kex`）、`object file path`
    （`.obj`）；后续分支直接复用，删除原有 512 缓冲与 `snprintf`/`strcat` 推导。
  - 包构建分支：`out_dir` 提到 `MAIN_PATH_MAX`，`directory_of(ref_out, ...)` 取代静默
    截断；单元循环前预检所有单元的 `.mtmi` / 汇编路径（锚 `-c` 或 `-o`），超限释放
    后返回 1，不产生半成品；`asm_paths[u]` 按实际长度分配。
  - KEX 临时对象 `obj_file` 提到 `MAIN_PATH_MAX`，超限改为
    `diag_error(output_exe ? "-o" : input_file, ..., "KEX object file path is too long
    (N bytes, limit 2047 bytes)")`。
- 新增测试套件 `tests/outpath/`：`meta.json`（order 37）+ `test.ps1`（3 条表驱动
  `compile_error` + 4 条脚本断言，共 7 条）；未改 `tests/scripts/test_runner.ps1` 与
  任何既有断言。
- 记录：`.ai/task-cards/TC-0149-*.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`
  （BUG-049 → Fixed，新增 BUG-050 → Open）、`.ai/sessions/SESSION-20261225-14.md`。

**验证记录（实跑）**：

- 红阶段（TC-0148 构建）：`.\\test.ps1 -Category outpath -NoReport` → **1/7（6 failed）**：
  `o_output_path_too_long` / `c_asm_path_too_long` / `default_asm_path_too_long` /
  `default_kex_path_too_long` / `package_interface_path_too_long` /
  `package_output_path_too_long` 均 FAIL，旧实现只报 `cannot open file` /
  `cannot write file` / `failed to write interface file`；边界
  `c_asm_path_at_limit_write_fails` PASS。
- 绿阶段（实现后）：`.\\test.ps1 -Category outpath -NoReport` → **7/7**。
- 受影响套件复跑：`basics` 11/11、`multimod` 8/8、`freestanding` 27/27、`rom8086`
  15/15、`libpath` 12/12 全绿。
- 全量：`.\\verify.ps1` → **VERIFY OK，635/635**（新增 outpath 7 条），`check_docs` /
  `doc_version`（88 份）/ `docs_site` 均 0 error，退出码 0。
- 自举：`.\\bootstrap.ps1 -NoClean` → `native bootstrap OK`，stage1/stage2 SHA256 均为
  `14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047`（未变）。

**偏离项 / 遗留**：

- 无偏离白名单改动。
- 包构建用例的单元名实际以 `app`（3 字节）为首个单元，2048 字节取自实跑值（计划稿曾按
  `core_mod` 推定 2053，已按实际修正）。
- `platform_default_exe_name`（`name[512]`）与平台层 `PLAT_PATH_MAX` 内部路径拼接仍有
  静默截断，不属本卡白名单，已登记 BUG-050（Open，待开卡）。
- 未 `git commit`（本卡未获提交许可，改动保留在工作区）。
