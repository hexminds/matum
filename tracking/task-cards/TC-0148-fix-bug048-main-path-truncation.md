---
card_id: TC-0148
title: 修复 BUG-048：main.c 的库路径、配置路径与锁/运行时路径改为检长诊断
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-21, FR-29]
related_adr: [ADR-0019, ADR-0020, ADR-0042, ADR-0043, ADR-0045, ADR-0046]
related_task: [T-16]
---

# TC-0148 修复 BUG-048：main.c 的库路径、配置路径与锁/运行时路径改为检长诊断

## 目标

`src/main.c` 仍有多处路径缓冲靠 `snprintf` / `strcat` 静默截断到容量-1：

- `parse_lib_config` 的 `base_dir[1024]` / `value[1024]`（`--config` 的 `lib_path` / `lib_paths`）
- `add_config_lib_path` 的 `resolved[4096]`（配置相对路径拼接）
- `add_lib_path_list` 的 `copy[4096]`（`-L`/`--lib-path` 与 `MATUM_LIB_PATH` 列表）
- `directory_of` 的 `snprintf` 拷贝（调用方无法得知溢出）
- 锁/运行时默认路径缓冲：`guard_default[1024]`、`default_lock[1024]`、`input_default[1024]`、
  `target_lock[1024]`、`default_lock_path`、`runtime_path[1024]` 与 `read_runtime_source`
  内的 `path` / `platform` / `dir` / `current_dir[1024]`（`PreludePaths.paths[][1024]`）

本卡把上述路径构造收口到与下游一致的上限（`MAIN_PATH_MAX 2048`，对齐
`MATUM_LOCK_PATH_MAX` / `CL_PATH_MAX` / `FETCH_PATH_MAX` / `VERIFY_PATH_MAX`），
超限走显式诊断或跳过候选，禁止静默截断，并补超长回归用例。

## 依据（原文引用）

- **BUG-048**：
  「`src/main.c` 的 `parse_lib_config`（`base_dir[1024]`、`value[1024]`）、
  `add_config_lib_path`（`resolved[4096]`）、`add_lib_path_list`（`copy[4096]`）、
  `directory_of`（`snprintf` 拷贝）、锁/运行时默认路径缓冲（`guard_default[1024]`、
  `default_lock[1024]`、`input_default[1024]`、`target_lock[1024]` 等）」
  「修法：沿用 TC-0147 的 `main_check_len` / 检长 JSON 解析口径：`parse_lib_config` 对
  config 路径/base_dir/value 检长并报诊断；`add_config_lib_path`/`add_lib_path_list` 拼接
  前检长；`directory_of` 改返回长度/溢出状态；默认锁路径与运行时路径锚 `--lock` /
  `MATUM_RUNTIME` / `--manifest` 报诊断；补超长 lib_path/锁路径回归用例。」
- **AGENTS.md 红线 §0.1**「不伪造结果」、§0.4「不扩大范围，顺手发现的问题记账」。
- **TC-0146 / TC-0147 先例**：同源静默截断统一改为 `diag_error` 检长诊断，文案
  `<what> is too long (<n> bytes, limit <cap-1> bytes)`。
- **用户 2026-12-25 续作指令**：「继续开发」→ 续 TC-0147 遗留 BUG-048（Open，待开卡）。

## 变更级别与理由

**L2**：改 `src/main.c` 的 CLI / 环境变量 / 配置文件对库搜索路径、配置路径、锁与运行时
路径的处理行为（静默截断 → 显式诊断或跳过候选），涉及公开 CLI 输入边界；不改 CLI 选项
语义、锁/清单格式、库搜索优先级、不变量。

## 加载的上下文

- [x] AGENTS.md、docs/01-charter.md、docs/03-requirements.md（FR-21 / FR-29）
- [x] .ai/bug-log.md（BUG-048 与 BUG-046 / BUG-047 口径）
- [x] src/main.c（`parse_lib_config`、`add_config_lib_path`、`add_lib_path_list`、
  `directory_of`、`read_runtime_source`、`default_lock_path` 与四处锁默认路径分支）
- [x] src/lockfile.h（`MATUM_LOCK_PATH_MAX 2048`）、src/depclosure.c / src/fetch.c /
  src/depverify.c（`CL_PATH_MAX` / `FETCH_PATH_MAX` / `VERIFY_PATH_MAX` = 2048）
- [x] tests/libpath/test.ps1、tests/registry/test.ps1、tests/scripts/test_runner.ps1

## 允许改动的文件（白名单）

- `src/main.c`
- `tests/libpath/**`（仅新增夹具与用例，保留原断言）
- `tests/registry/test.ps1`（仅新增 `--update-lock` 超长锁路径用例，保留原断言）
- `docs/plan/risks.md`（登记不可运行验证的剩余风险，RISK-25）
- `.ai/task-cards/TC-0148-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、`.ai/bug-log.md`

## 明确禁止

- 不得改 `matum.lock` / 清单格式、SemVer 语义、求解与获取行为、其他 CLI 选项语义。
- 不得改 `src/lockfile.*` / `src/depclosure.*` / `src/fetch.*` / `src/depverify.*` /
  `src/module.*`（下游已有检长，本卡只修 main.c）。
- 不得顺手改构建产物输出路径缓冲（`asm_paths` / `mtmi_path` / `default_asm_file` /
  `default_bin_file` / `default_kex` / `obj_file` / `default_obj_file` / `out_dir`；
  按红线 §0.4 记账为 BUG-049）。
- 不得改自举前端、IR、后端；不得引入第三方依赖。
- 不得删改既有测试断言；未获许可不得 `git commit` / `git push`。

## 实现要点

1. **常量与助手（main.c 本地 static）**
   - `#define MAIN_PATH_MAX 2048`（对齐 `MATUM_LOCK_PATH_MAX` / `CL_PATH_MAX` /
     `FETCH_PATH_MAX` / `VERIFY_PATH_MAX`，可用 2047 字节）；
     `#define MAIN_PATH_LIST_MAX 4096`（`-L` / `MATUM_LIB_PATH` 列表总长上限，保持既有
     输入范围）。
   - `join_path(out, out_size, a, b)`：写 `"<a>/<b>"`，超限返回 0（不写入）。
   - `directory_of` 返回 `int`：路径超 `out_size` 返回 0（不写入、不截断）。
   - `default_lock_path` 返回 `int`：先按 `manifest_path` 计算 `prefix + "matum.lock"`
     总长，超 `cap` 时 `diag_error(manifest_path, 0, 0, "lock file path is too long
     (%zu bytes, limit %zu bytes)", total, cap - 1)` 返回 0。
2. **库搜索路径与配置（`add_lib_path_list` / `add_config_lib_path` / `parse_lib_config`）**
   - `add_lib_path_list(value, anchor)` 返回 `int`：整表超 `MAIN_PATH_LIST_MAX - 1` 报
     `library path list is too long (<n> bytes, limit 4095 bytes)`；单项（修剪空白后）超
     `MAIN_PATH_MAX - 1` 报 `library path is too long (<n> bytes, limit 2047 bytes)`；
     anchor 为 `--lib-path`（`-L` 同锚）或 `MATUM_LIB_PATH`。
   - `add_config_lib_path(value, base_dir, config_path)` 返回 `int`：绝对路径值超限、或
     `base_dir + "/" + value` 总长超限报 `library path is too long (<n> bytes, limit
     2047 bytes)`，anchor 为 config 文件路径。
   - `parse_lib_config`：先 `main_check_len(config_path, MAIN_PATH_MAX, "config path",
     config_path)`；`lib_path` / `lib_paths` 用 `json_parse_string_ex` 检溢出，溢出报
     `library path is too long (<decoded_len> bytes, limit 2047 bytes)`，不再输出
     `invalid config file` 叠加错误；`base_dir` 提到 `MAIN_PATH_MAX`。
   - 调用点（main 1182-1184）失败直接 return 1。
3. **运行时预置库路径（`read_runtime_source` / `read_stdio_pair` / `sibling_lib_path`）**
   - `PreludePaths.paths` 与 `runtime_path` 提到 `MAIN_PATH_MAX`；`sibling_lib_path`
     先检 `base` 是否放得下再拷贝。
   - `MATUM_RUNTIME` 超限或 `dir + "/" + stdio_plat` 放不下时，锚 `MATUM_RUNTIME` 报
     `runtime path is too long (<n> bytes, limit 2047 bytes)`，`read_runtime_source`
     返回 `-1`（main 收到 `-1` 直接 `free(source); return 1`，不再叠打印通用「找不到
     stdio.mtm」）；未命中仍返回 0 走原通用错误。
   - 搜索路径候选拼接用 `join_path`，放不下则跳过该候选（缺 stdio.mtm 最终走通用错误）。
   - `add_default_lib_paths` 的 `exe_dir` / `path` 提到 `MAIN_PATH_MAX`，`directory_of`
     失败或无冗余拼接时跳过该默认候选（默认值，不阻断编译）。
4. **锁默认路径（`default_lock_path` 与四处分支）**
   - `guard_default` / `default_lock` / `input_default` / `target_lock` 提到
     `MAIN_PATH_MAX`；`resolve` 分支用 `default_lock_path` 取代手写 `snprintf` 拷贝。
   - `failure` 均释放已解析锁/清单后 `return 1`；`--update-lock <file>` 显式值超限报
     `--update-lock: error: lock file path is too long (2048 bytes, limit 2047 bytes)`。
   - `read_config_registry_root` 的 config 路径检长提到 `read_file` 之前（超长 config
     路径无论是否存在都报 `config path is too long`）。
5. **回归用例（先红后绿）**
   - `tests/libpath/test.ps1` 新增（输入用 `tests/libpath/test_import_by_name.mtm`，
     `compile_error`）：
     - `tc0148_cli_lib_path_too_long`：`--lib-path <2048>` →
       `--lib-path: error: library path is too long (2048 bytes, limit 2047 bytes)`
     - `tc0148_env_lib_path_list_too_long`：`MATUM_LIB_PATH=<4096>` →
       `MATUM_LIB_PATH: error: library path list is too long (4096 bytes, limit 4095 bytes)`
     - `tc0148_env_lib_path_item_too_long`：`MATUM_LIB_PATH=lib<sep><2048>` →
       `MATUM_LIB_PATH: error: library path is too long (2048 bytes, limit 2047 bytes)`
     - `tc0148_config_lib_path_value_too_long`：夹具 `tc0148_lib_path_too_long.json`
       （绝对 `lib_path` 2048 字节）→ `<夹具>: error: library path is too long (2048 bytes,
       limit 2047 bytes)`
     - `tc0148_config_lib_paths_join_too_long`：夹具 `tc0148_lib_paths_join_too_long.json`
       （相对 `lib_paths[0]` 2040 字节）→ `<夹具>: error: library path is too long (2054
       bytes, limit 2047 bytes)`
     - `tc0148_config_path_too_long`：`--config <2048>` →
       `<2048>: error: config path is too long (2048 bytes, limit 2047 bytes)`
     - `tc0148_env_runtime_too_long`：`MATUM_RUNTIME=<2048>` →
       `MATUM_RUNTIME: error: runtime path is too long (2048 bytes, limit 2047 bytes)`
   - `tests/registry/test.ps1` 新增 1 条：
     - `registry/tc0148_update_lock_target_too_long`：
       `--manifest tests/registry/fetch.toml --update-lock <2048>` →
       `--update-lock: error: lock file path is too long (2048 bytes, limit 2047 bytes)`

## 验收

- [x] 红阶段：先写用例并看到失败（`.\test.ps1 -Category libpath -NoReport` → 5/12，7 条
  tc0148 FAIL；`-Category registry` → 18/19，1 条 tc0148 FAIL，实际输出为截断到 1023 字节的
  `lll…: error: cannot write lock file`）
- [x] 绿阶段：`.\test.ps1 -Category libpath -NoReport` → **12/12**；
  `-Category registry` → **19/19**
- [x] `.\verify.ps1` 通过（**VERIFY OK，628/628**，`check_docs` / `doc_version` / `docs_site`
  均 0 error，退出码 0）
- [x] bootstrap 固定点一致（`.\bootstrap.ps1 -NoClean` → `native bootstrap OK`，
  stage1/stage2 SHA256 均为 `14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047`）
- [x] 提示音：done（完成后触发）
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `docs/plan/risks.md`：新增 RISK-25（派生默认锁路径溢出诊断分支在 Windows 不可运行
  验证），version 0.14 → 0.15；`docs/site/` 重新生成（`gen_docs_site.py`）
- [x] `.ai/task-cards/README.md`（TC-0148 登记 → Done）
- [x] `.ai/sessions/SESSION-20261225-13.md`（交接记录）
- [x] `.ai/bug-log.md`（BUG-048 → Fixed；新增 BUG-049 记录产物输出路径截断遗留）

## 实际改动 / 偏离项（完成后填写）

**实际改动**（均在本卡白名单内）：

- `src/main.c`：
  - 新增 `MAIN_PATH_MAX 2048`（对齐 `MATUM_LOCK_PATH_MAX` / `CL_PATH_MAX` /
    `FETCH_PATH_MAX` / `VERIFY_PATH_MAX`）、`MAIN_PATH_LIST_MAX 4096` 与
    `join_path(out, out_size, a, b)`（超限返回 0，不写入）。
  - `sibling_lib_path` 先检 `base` 是否放得下再拷贝；`PreludePaths.paths`、
    `read_stdio_pair` 五个路径缓冲、`runtime_path`、`read_runtime_source` 的
    `path` / `platform` / `dir` / `current_dir` 全部提到 `MAIN_PATH_MAX`；`read_stdio_pair`
    的 `out->paths` 拷贝改检长 `memcpy`。
  - `directory_of` 改返回 `int`（超 `out_size` 返回 0，不写入不截断）；`add_default_lib_paths`
    改用 `join_path` 并在 `directory_of` 失败或候选放不下时跳过（默认值不阻断）。
  - `add_lib_path_list(value, anchor)` 返回 `int`：整表超 `MAIN_PATH_LIST_MAX - 1` 报
    `library path list is too long (N bytes, limit 4095 bytes)`；单项超 `MAIN_PATH_MAX - 1`
    报 `library path is too long (N bytes, limit 2047 bytes)`。
  - `add_config_lib_path(value, base_dir, config_path)` 返回 `int`：绝对路径值超限或
    `base_dir/value` 拼接总长超限报 `library path is too long (N bytes, limit 2047 bytes)`，
    anchor 为 config 路径。
  - `parse_lib_config`：先检 config 路径长度（`config path is too long`）；新增
    `parse_lib_config_value` 用 `json_parse_string_ex` 检溢出并调用 `add_config_lib_path`；
    `diag_reported` 避免超限诊断后叠加 `invalid config file`；`base_dir` 提到 `MAIN_PATH_MAX`。
  - `read_config_registry_root`：config 路径检长提到 `read_file` 之前（超长路径无论是否
    存在都报 `config path is too long`）。
  - `read_runtime_source` 返回 1/0/-1：`MATUM_RUNTIME` 超限或 `dir + "/" + stdio_plat`
    放不下报 `MATUM_RUNTIME: error: runtime path is too long (2048 bytes, limit 2047 bytes)`
    并返回 -1；搜索路径候选拼接用 `join_path`，放不下则跳过；main 对 `-1` 直接
    `free(source); return 1`，对 `0` 保留原通用「找不到 stdio.mtm」提示。
  - `default_lock_path` 改返回 `int`：先按 `manifest_path` 算 `prefix + "matum.lock"` 总长，
    超 `cap` 报 `lock file path is too long (N bytes, limit cap-1 bytes)` 并返回 0；
    `guard_default` / `default_lock` / `input_default` / `target_lock` 提到
    `MAIN_PATH_MAX`，`--resolve` 分支改用 `default_lock_path` 取代手写 `snprintf` 拷贝；
    `--update-lock <file>` 超限报 `--update-lock: error: lock file path is too long (2048
    bytes, limit 2047 bytes)`；失败路径均释放已解析锁/清单后返回 1。
  - `cli_lib_paths` / `MATUM_LIB_PATH` 调用点改为检查返回值并返回 1。
- 测试：
  - `tests/libpath/test.ps1` 新增 7 条 tc0148 用例（`cli_lib_path_too_long`、
    `env_lib_path_list_too_long`、`env_lib_path_item_too_long`、
    `config_lib_path_value_too_long`、`config_lib_paths_join_too_long`、
    `config_path_too_long`、`env_runtime_too_long`）与 2 个夹具
    `tests/libpath/tc0148_lib_path_too_long.json`（绝对 `lib_path` 2048 字节）、
    `tests/libpath/tc0148_lib_paths_join_too_long.json`（相对 `lib_paths[0]` 2040 字节，
    拼接后 2054 字节）。
  - `tests/registry/test.ps1` 新增 1 条 `registry/tc0148_update_lock_target_too_long`。

**验证记录（实跑）**：

- 红阶段：`.\test.ps1 -Category libpath -NoReport` → `5/12 (7 failed)`；
  `.\test.ps1 -Category registry -NoReport` → `18/19 (1 failed)`（旧实现静默截断 target_lock
  到 1023 字节后报 `cannot write lock file`）。
- 绿阶段：`libpath` 12/12；`registry` 19/19。
- 全量：`.\verify.ps1` → `VERIFY OK`，`628/628`，`check_docs` 0 error / 0 warning，
  `doc_version` 0 error（88 份），`docs_site` 0 error（改 `risks.md` 后先跑
  `python tools/gen_docs_site.py` 再验证），退出码 0。
- 自举：`.\bootstrap.ps1 -NoClean` → `native bootstrap OK`，stage1/stage2 SHA256 均为
  `14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047`（未变）。

**偏离项 / 遗留**：

- 无偏离白名单改动。
- 未运行验证的分支：`default_lock_path` 溢出诊断（`guard_default` / `default_lock` /
  `input_default` 及 `--update-lock` 默认目标派生）在 Windows 上无法构造 ≥ 2038 字节且可被
  `manifest_parse` 打开的 `--manifest` 路径（`MAX_PATH` 限制），原因与剩余风险已登记
  `docs/plan/risks.md` RISK-25；同源检长逻辑已由 `--update-lock <2048 字节>` 用例覆盖。
- 未改构建产物输出路径缓冲（`out_dir` / `mtmi_path` / `asm_paths` / `default_asm_file` /
  `default_bin_file` / `default_kex` / `default_obj_file`），已登记 BUG-049（Open）。
- 未 `git commit`（本卡未获提交许可，改动保留在工作区）。
