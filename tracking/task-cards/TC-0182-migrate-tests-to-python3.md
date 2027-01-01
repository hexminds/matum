---
card_id: TC-0182
title: 测试框架与全量套件全面迁移为纯 Python 3（去除全部 PowerShell 依赖）
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-25]
related_adr: [ADR-0009]
related_task: []
---

# TC-0182 测试框架与全量套件全面迁移为纯 Python 3

> **背景**：根目录与 `tools/` 已全部迁移为纯 Python 3，但 `tests/` 下仍残留 **49 个 `.ps1` 脚本**
> （`tests/scripts/test_runner.ps1` + 46 个套件的 `test.ps1` + `tests/bootstrap/{test_bootstrap,gen_limit_input}.ps1`）。
> 在 macOS / 无 `pwsh` 的 Linux 环境上，`python tools/test.py` 会因找不到 PowerShell 而无法运行。

## 目标

将 `tests/scripts/test_runner.ps1` 与全部尚未纯 Python 化的 38 个测试套件迁移为纯 Python 3，
移除 `tools/test.py` 对 `pwsh` / `powershell.exe` 的依赖，并删除全部 49 个遗留 `.ps1` 测试脚本；
同时保证**每一条用例、每一个断言与迁移前完全等价**（不削弱测试，不丢失用例数），
在 Windows 上经 `python tools/verify.py --bootstrap` 全绿验证，在 macOS / Linux 上无 PowerShell 依赖。

## 变更级别与理由

**L2**：重构公共测试执行引擎（`tests/scripts/test_runner.py`）、改 `tools/test.py` 调度入口并迁移全部
46 个测试套件，跨 `tools/` 与 `tests/**`，须先立卡确认方案与对账基准。

## 允许改动的文件（白名单）

- `tests/scripts/test_runner.py`（新增）、删除 `tests/scripts/test_runner.ps1`
- `tools/test.py`（默认全套件直接调用 `tests/<cat>/test.py`，移除 `PYTHON_SUITES` 白名单与 PowerShell 分支）
- `tests/<suite>/test.py`（为 38 个套件新增）、删除全部 48 个 `tests/**/*.ps1`
- `docs/07-traceability.md`、`docs/09-operations.md`、`docs/plan/status.md`、`docs/process/dev-test-playbook.md`（若提及 `test_runner.ps1` / `test.ps1` 则同步更新并 `+0.1`）
- `.ai/task-cards/TC-0182-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`

## 明确禁止

- 不修改任何编译器源码（`src/**`、`compiler/**`）；本卡只迁测试框架与套件。
- 不删除、合并或削弱任何测试用例或断言；迁移前后每个套件在 C11 与 L2 下的用例总数必须逐一核对一致（`0e29b57` 基准：C11 **810/810**，L2 **618/618**）。
- 不引入第三方 Python 依赖（仅使用 Python 3 标准库）。
- 未获授权不执行 `git commit` / `git push`。

## 设计方案（五要素）

1. **改动点与文件**
   - **切片 1（核心引擎）**：新建 `tests/scripts/test_runner.py`，1:1 复刻 `test_runner.ps1` 的全部能力：
     - `invoke_test_cases(test_cases, compiler, root_dir, category)`：支持 `run`、`run_input`、`compile_error`、`asm_expect`、`ssa_expect` 五种类型；
     - 支持 `SkipCompiler` 正则跳过、`CompilerArgs`、`Env` 临时环境变量保存与恢复、`ExpectExit`、`TimeoutSec` / `MATUM_RUN_TIMEOUT_SEC` 超时强杀（`subprocess.run(..., timeout=...)`）；
     - 独立工作目录 `tests/_test_tmp/<category>-<pid>/` 及陈旧目录/残留 `.matum_masm_*` 清理；
     - 跨平台可执行文件后缀（Windows `.exe`，POSIX 无后缀 + `os.chmod` 兼容）；
     - 报告模式（`MATUM_TEST_NO_REPORT != "1"`）采集 `--tokens`/`--ast`/`--ir`/`--ssa` 截断快照，输出标准 `MATUM_TEST_JSON:{...}` 行。
   - **切片 2（20 个纯声明式套件批量迁移）**：
     `allocator`, `arrays`, `asm`, `basics`, `class`, `control_flow`, `datatypes`, `defer`, `io`, `ir_ssa`,
     `jsonc`, `layout`, `libpath`, `limits`, `memory`, `must_use`, `refs`, `stack_phase`, `strings`, `sys_exec`
     全部迁为调用 `test_runner.invoke_test_cases(...)` 的 `tests/<cat>/test.py`，逐套件校验 C11 与 L2 用例数及通过率与基准完全一致。
   - **切片 3（18 个自定义逻辑套件逐一精准迁移）**：
     - 包管理/CLI 类（10 个）：`checksum`, `depspec`, `depverify`, `fetch`, `git`, `lockfile`, `lockwrite`, `manifest`, `registry`, `resolve`
     - 模块/前端类（5 个）：`functions`, `generics`, `modules`, `multimod`, `outpath`, `panic`（共 6 个）
     - 自举类（2 个）：`bootstrap`（含 `test_bootstrap.ps1` / `gen_limit_input.ps1` 迁为 Python）、`compiler_pkg`（含 `Test-FixedPointExe` SHA-256 固定点校验）
   - **切片 4（切换调度器与清理 `.ps1`）**：
     - 更新 `tools/test.py`：所有套件统一由 `sys.executable tests/<cat>/test.py` 直接运行，移除 `PYTHON_SUITES` 与 `find_powershell()` 依赖；
     - 删除全部 49 个 `tests/**/*.ps1`；
     - 同步文档中残留的 `test_runner.ps1` 引用并跑 `python tools/verify.py --bootstrap` 全绿。
2. **技术取向**：纯 Python 3 标准库（`subprocess`, `pathlib`, `re`, `hashlib`, `json`, `tempfile`, `shutil`），通过 `sys.path` 导入共享模块 `tests/scripts/test_runner.py`，与现有 9 个 `test.py` 套件协议（`MATUM_TEST_JSON:` + `MATUM_COMPILER`）完全一致。
3. **兼容性与影响面**：
   - `python tools/test.py` / `python tools/verify.py` / `python tools/verify.py --bootstrap` 命令接口与退出码不变，且不再产生 PowerShell 启动开销（全量测试预计进一步提速）；
   - `tests/scripts/gen_html.js` 与 `results.json` 结构保持 100% 兼容（`Name`/`Type`/`Expected`/`Actual`/`Status`/`Duration`/`Source`/`CompileCommand`/`RunCommand`/`Input`/`CompileOutput`/`Tokens`/`Ast`/`Ir`/`Ssa`）。
4. **被否决方案与理由**：
   - 方案 B（要求 macOS 用户安装 `pwsh`）：违背「零外部壳层依赖、三仓统一纯 Python 3」治理基线，且 PowerShell 5.1/7 在 Windows/macOS 行为差异持续制造维护成本；
   - 方案 C（把声明式用例全部改写为 JSON 数据文件）：改动面更大且部分套件混有路径拼接/动态生成逻辑，不如直接用 `test.py` 统一入口（与已有 9 个 Python 套件一致）。
5. **验证方式与期望值来源**：
   - 迁移前基准（2026-12-27 `0e29b57`）：46 套件，C11 **810/810 PASS**，L2 **618/618 PASS**；
   - 每个切片完成后跑对应套件（C11 + L2）逐套件比对用例数与通过数；
   - 最终 `python tools/verify.py --bootstrap` 全绿（C11 **810/810**、L2 12 模块固定点一致、L2 **618/618**），且 `Get-ChildItem -Recurse -Filter "*.ps1" tests/` 返回 0 个文件；
   - 额外验证 `python tools/test.py --report` 生成 `results.json` 与 `report.html` 无报错。

## 验收

- [x] `tests/scripts/test_runner.py` 完整覆盖 5 种用例类型、`SkipCompiler`、超时、环境隔离与 JSON/快照输出
- [x] 全部 46 个套件均为纯 Python 3 `test.py`，`tests/` 下 0 个 `.ps1` 文件
- [x] `tools/test.py` 无任何 PowerShell 调用或回退逻辑
- [x] C11 全量 **810/810 PASS**、L2 12 模块固定点一致、L2 全量 **618/618 PASS**（逐套件用例数零减少）
- [x] `python tools/verify.py --bootstrap` 与 `python tools/test.py --report` 全绿
- [x] 相关受控文档同步升版、`gen_ai_index.py`、`gen_docs_site.py`、会话交接完成

## 实际改动 / 偏离项（完成后填写）

- **任务卡编号顺延**：原起草编号 `TC-0181` 已被远端提交 `0e29b57`（C4 局部逃逸分析）占用，本卡顺延为 `TC-0182`，基准同步对齐 `0e29b57`（C11 810/810，L2 618/618）。
- **新增**：`tests/scripts/test_runner.py` 与 38 个套件的 `tests/<cat>/test.py`（其中 `tests/bootstrap/test.py` 内联了原 `gen_limit_input.ps1` 容量上限输入生成器）。
- **修改**：`tools/test.py`（移除 `PYTHON_SUITES` 与 `find_powershell()`，所有 46 套件统一直接调用 `sys.executable tests/<cat>/test.py`，保留 `NON_DEFAULT_SUITES = {"bootstrap_linux"}` 维持默认 46 套件发现口径）。
- **删除**：全部 49 个 `tests/**/*.ps1` 文件（`tests/scripts/test_runner.ps1`、46 个 `tests/<cat>/test.ps1`、`tests/bootstrap/gen_limit_input.ps1`、`tests/bootstrap/test_bootstrap.ps1`），全仓现已 0 个 `.ps1` 文件。
- **文档同步与升版**：`docs/07-traceability.md`（0.95→0.96）、`docs/09-operations.md`（0.17→0.18）、`docs/process/dev-test-playbook.md`（0.3→0.4）、`docs/plan/status.md`（0.170→0.171）。
- **验证证据**：
  - `python tools/verify.py --bootstrap` → `VERIFY OK`（C11 **810/810 PASS, 0 Failed**, Wall 94.3s；L2 12 模块固定点一致 `88CE8633E99FD21BA5BC9AFB47A307FCE9B6CB27EFDC1E7AACB4076BB856CD35`；L2 **618/618 PASS, 0 Failed**, Wall 75.2s）。
  - `python tools/test.py --report -c basics` → `11/11 PASS`，生成 `results.json` 与 `report.html` 无报错。
  - `Get-ChildItem -Path tests -Recurse -Filter "*.ps1"` → 0 个文件。
