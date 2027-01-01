---
card_id: TC-0147
title: 修复 BUG-047：main.c 的 registry 根来源与配置读取改为检长诊断
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-29]
related_adr: [ADR-0019, ADR-0020, ADR-0042, ADR-0043, ADR-0045, ADR-0046]
related_task: [T-16]
---

# TC-0147 修复 BUG-047：main.c 的 registry 根来源与配置读取改为检长诊断

## 目标

`src/main.c` 五处 `registry_root[1024]` / `guard_registry[1024]` / `verify_registry[1024]`
以及 `read_config_registry_root` 的 `base_dir[1024]` / `value[1024]` 用 `snprintf` 静默截断
`--registry` / `MATUM_REGISTRY` / 配置项 `registry_root`；其上限 1023 还小于下游
`CL_PATH_MAX` / `FETCH_PATH_MAX`（2048）。本卡把 registry 根解析收口为单一助手：

1. 缓冲上限与下游对齐为 2048（可用 2047 字节）；
2. 超限走显式诊断（锚 `--registry` / `MATUM_REGISTRY` / 配置文件），禁止静默截断；
3. 配置值 JSON 解析与相对路径拼接同样检长，不再静默截断；
4. 补超长 registry 根回归用例（`--fetch` / `--resolve` / `--locked` / `--verify-lock` /
   `--update-lock` / 环境变量 / 配置文件）。

## 依据（原文引用）

- **BUG-047**：
  「`src/main.c` 五处 `registry_root[1024]` / `guard_registry[1024]` / `verify_registry[1024]`
  及 `read_config_registry_root` 的 `base_dir[1024]` / `value[1024]`」
  「拷贝 `--registry` / `MATUM_REGISTRY` / 配置项时用 `snprintf` 静默截断到 1023 字节；
  下游 ... 路径上限为 2047 ... ≥1024 的合法注册表根会被无声改写成另一条路径」
  「修法：与 TC-0146 同口径改为检长诊断（超限 `diag_error` 报
  `<what> is too long (<n> bytes, limit <cap-1> bytes)`，锚 CLI 或配置文件行）；
  对齐缓冲上限与下游 `CL_PATH_MAX`（或改为有界校验后传长度）；补超长 `--registry`/配置回归用例。」
- **AGENTS.md 红线 §0.1**「不伪造结果」、§0.4「不扩大范围，顺手发现的问题记账」。
- **TC-0146 先例**：同源静默截断统一改为 `diag_error` 检长诊断，文案
  `<what> is too long (<n> bytes, limit <cap-1> bytes)`。
- **用户 2026-12-25 续作指令**：「继续开发」→ 续 TC-0146 遗留 BUG-047（Open，待开卡）。

## 变更级别与理由

**L2**：改 `src/main.c` 的 CLI / 环境变量 / 配置文件对 registry 根的处理行为（静默截断 →
显式诊断），涉及公开 CLI 输入边界与下游闭包/获取链路；不改 CLI 选项语义、锁/清单格式、
不变量。

## 加载的上下文

- [x] AGENTS.md、docs/01-charter.md（I-12）、docs/03-requirements.md（FR-29）
- [x] .ai/bug-log.md（BUG-047、BUG-046 / TC-0145 / TC-0146 口径）
- [x] src/main.c（config 解析、五处 registry 根解析、各 `--fetch`/`--resolve`/`--locked`/
  `--verify-lock`/`--update-lock` 分支）
- [x] src/depclosure.c / src/fetch.c / src/resolve.c（`CL_PATH_MAX` / `FETCH_PATH_MAX` = 2048）
- [x] tests/registry/test.ps1、tests/resolve/test.ps1、tests/fetch/test.ps1

## 允许改动的文件（白名单）

- `src/main.c`
- `tests/registry/**`（仅新增夹具与断言，保留原断言）
- `.ai/task-cards/TC-0147-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、`.ai/bug-log.md`

## 明确禁止

- 不得改 `matum.lock` / 清单格式、SemVer 语义、求解与获取行为、其他 CLI 选项语义。
- 不得改 `src/depclosure.c` / `src/resolve.c` / `src/fetch.c`（下游已有检长，本卡只修 main.c）。
- 不得顺手改 `parse_lib_config` / `add_lib_path_list` / `directory_of` 的其它静默截断
  （不属 BUG-047 白名单范围；按红线 §0.4 记账为 BUG-048）。
- 不得改自举前端、IR、后端；不得引入第三方依赖。
- 不得删改既有测试断言；未获许可不得 `git commit` / `git push`。

## 实现要点

1. **常量与助手（main.c 本地 static）**
   - `#define MAIN_REGISTRY_MAX 2048`（与下游 `CL_PATH_MAX` / `FETCH_PATH_MAX` 一致，可用
     2047 字节）。
   - `main_check_len(src, cap, what, anchor)`：超限 `diag_error(anchor, 0, 0, "%s is too long
     (%zu bytes, limit %zu bytes)", what, len, cap - 1)` 返回 0。
   - `resolve_registry_root(registry_arg, config_file, out, out_size)`：按
     `--registry > MATUM_REGISTRY > 配置 registry_root` 优先级产出根；超限报诊断返回 0；
     无来源时 `out[0] = '\0'` 返回 1（下游走默认根）。
2. **配置读取（`read_config_registry_root`）**
   - 返回值区分「未找到/无 registry_root（0）」与「超限（-1，已报诊断）」；
   - `base_dir` / `value` 缓冲 2048；JSON 字符串解析新增带溢出标志的变体（`json_skip_value`
     仍用旧截断式跳过语义，不受影响），值超限报 `<config>: error: registry root is too long
     (N bytes, limit 2047 bytes)`；
   - 相对路径 `base_dir/value` 拼接结果超限同样报诊断（总字节数）；
   - config 路径本身超 `base_dir` 容量时报 `--config: error: config path is too long ...`。
3. **五处调用点**
   - `--locked` / `--frozen` 的 `guard_registry`、`--verify-lock` 的 `verify_registry`、
     `--fetch` / `--resolve` / `--update-lock` 的 `registry_root` 统一改调
     `resolve_registry_root`；失败时释放已解析锁/清单并返回 1，不进入下游。
4. **回归用例（tests/registry/test.ps1，先红后绿）**
   - `registry/tc0147_cli_registry_fetch_too_long`（`--fetch --registry <2048 字节>`）
   - `registry/tc0147_env_registry_resolve_too_long`（`--resolve` + `MATUM_REGISTRY=<2048 字节>`）
   - `registry/tc0147_locked_registry_too_long`（`--fetch --locked`）
   - `registry/tc0147_verify_lock_registry_too_long`（`--verify-lock`）
   - `registry/tc0147_update_lock_registry_too_long`（`--update-lock`）
   - `registry/tc0147_config_registry_too_long`（`--fetch --config <含 2048 字节 registry_root 的 JSON>`）
   - 断言文案：`--registry: error: registry root is too long (2048 bytes, limit 2047 bytes)` /
     `MATUM_REGISTRY: error: ...` / `tests/registry/tc0147_registry_root_too_long.json: error: ...`。

## 验收

- [x] 红阶段：先写用例并看到失败（`.\test.ps1 -Category registry -NoReport` → 12/18，6 条 tc0147 FAIL）
- [x] 绿阶段：实现后 `.\test.ps1 -Category registry -NoReport` → 18/18
- [x] `.\verify.ps1` → `VERIFY OK`（620/620，三项文档门禁 0 error，退出码 0）
- [x] bootstrap 固定点一致（`.\bootstrap.ps1 -NoClean` → `native bootstrap OK`，stage1/stage2 SHA256 均为 `14553AE1…8DD047`）
- [x] 受控文档未改（无需 `--bump`）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] 无受控文档改动（本卡只修 CLI 驱动层缺陷，不改需求/设计契约）
- [x] `.ai/task-cards/README.md`（TC-0147 登记 → Done）
- [x] `.ai/sessions/SESSION-20261225-12.md`（交接记录）
- [x] `.ai/bug-log.md`（BUG-047 → Fixed；新增 BUG-048 记录 main.c 其余配置/路径截断遗留）

## 实际改动 / 偏离项（完成后填写）

**实际改动**（均在本卡白名单内）：

- `src/main.c`：
  - 新增 `MAIN_REGISTRY_MAX 2048`（与下游 `CL_PATH_MAX` / `FETCH_PATH_MAX` 对齐）与
    `main_check_len` 检长助手（超限 `diag_error(anchor, 0, 0, "%s is too long (%zu bytes,
    limit %zu bytes)")`，禁用 `snprintf` 静默截断）。
  - `json_parse_string` 拆出 `json_parse_string_ex`（可带回解码总长度与溢出标志），旧函数作为
    包装保留，`json_skip_value` 的截断式跳过语义不变。
  - `read_config_registry_root`：`base_dir` / `value` 缓冲 2048；config 路径超限报
    `config path is too long`；`registry_root` 值超限报 `registry root is too long`；相对路径
    `base_dir/value` 拼接总长超限同文案诊断；返回 1/0/-1（找到/未找到/错误已报）。
  - 新增 `resolve_registry_root`：统一 `--registry > MATUM_REGISTRY > 配置 registry_root`
    优先级与检长，构造 2048 字节根；五处入口（`--fetch` / `--resolve` / `--update-lock` /
    `--locked`·`--frozen` guard / `--verify-lock`）全部改调，失败时释放已解析锁/清单后返回 1。
- 测试（`tests/registry/test.ps1` 新增 6 条，不改既有断言）：
  `registry/tc0147_cli_registry_fetch_too_long`、
  `registry/tc0147_env_registry_resolve_too_long`、
  `registry/tc0147_locked_registry_too_long`、
  `registry/tc0147_verify_lock_registry_too_long`、
  `registry/tc0147_update_lock_registry_too_long`、
  `registry/tc0147_config_registry_too_long`，以及夹具
  `tests/registry/tc0147_registry_root_too_long.json`（`registry_root` 为 2048 字节）。

**验证记录（实跑）**：

- 红阶段：`.\test.ps1 -Category registry -NoReport` → `12/18 (6 failed)`，失败均为新增
  tc0147 断言（旧实现静默截断后落到无关诊断/误报成功）。
- 绿阶段：`.\test.ps1 -Category registry -NoReport` → `18/18`；受影响套件
  `resolve` 39/39、`fetch` 16/16、`lockwrite` 16/16、`depverify` 17/17 均通过。
- 全量：`.\verify.ps1` → `VERIFY OK`，`620/620`，`check_docs` / `doc_version` / `docs_site`
  均 0 error，退出码 0。
- 自举：`.\bootstrap.ps1 -NoClean` → `native bootstrap OK`，`stage1.asm == stage2.asm`
  （SHA256 `14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047`）。

**偏离项 / 遗留**：

- 无偏离白名单改动。
- 未改 `src/main.c` 中 BUG-047 范围外的其它配置/路径静默截断（`parse_lib_config` 的
  `base_dir[1024]`/`value[1024]`、`add_config_lib_path` 的 `resolved[4096]`、
  `add_lib_path_list` 的 `copy[4096]`、`directory_of` 的 `snprintf` 拷贝、锁默认路径
  `[...][1024]` 等），已在 `.ai/bug-log.md` 登记 BUG-048（Open）。
- 未 `git commit`（本卡未获提交许可，改动保留在工作区）。
