---
title: ADR-0009 测试采用 PowerShell 套件 + JSON/HTML 报告
adr_id: ADR-0009
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: false
---

# ADR-0009 测试采用 PowerShell 套件 + JSON/HTML 报告

## 状态

Accepted（回溯自既有实现：`test.ps1` + `tests/<suite>/test.ps1` + `tests/scripts/`）

## 背景

编译器的测试形态与普通库不同：**一条用例 = 编译一段源码 + 运行产物 + 断言 stdout/退出码**，失败时还需要看到 Token/AST/IR 三个阶段的快照。通用测试框架（Pester、GoogleTest、pytest）默认面向"函数级断言"，把编译-运行-断言串起来需要写包装层。

现有实现：每个套件一个 `tests/<suite>/test.ps1`，声明 `$TestCases` 数组（`Name`/`File`/`Type`/`ExpectOutput`/`ExpectErrors`/`CompilerArgs`/`Env`），由 `tests/scripts/test_runner.ps1` 统一执行；结果写 `tests/test_reports/results.json`，再由 `tests/scripts/gen_html.js` 生成 `report.html`。

## 约束

- 每条用例必须能声明"期望 stdout 精确匹配"与"期望 stderr 含片段"两种断言。
- 用例必须能带编译器参数与环境变量（`libpath` 套件依赖 `-L`/`MATUM_LIB_PATH`/`--config`）。
- 失败时必须有足够上下文（源码、stdout、stderr、Token/AST/IR 快照）。
- 不得引入测试框架依赖（`04-tech-selection.md` §5）。
- 套件之间必须可并行（多个进程同时跑不同套件不互相干扰）。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 自研 PowerShell 套件 + JSON/HTML 报告 | 与"编译-运行-断言"形态天然贴合；零依赖；报告可带中间表示 | 自研 runner 需自己处理编码、清理、并发隔离 | **采纳** |
| B CTest | CMake 原生集成 | 断言能力弱（只能比 exit code / 正则），多阶段快照难表达；Windows 上依赖 CMake 生成器 | 否决 |
| C Pester | PowerShell 生态成熟 | 引入模块依赖（离线环境需手工安装）；用例声明变复杂 | 否决 |
| D pytest + 自定义 fixture | 表达力强 | 引入 Python 运行时依赖到测试链；与 PowerShell 构建脚本分裂 | 否决 |

## 决策

1. 一个套件 = `tests/<suite>/`，含 `test.ps1`、用例源码（`.mtm`）、可选 `.asm` 期望、`meta.json`（中英文名与排序）；
2. 用例类型固定三种：`run`、`run_input`、`compile_error`（`02-glossary.md` §4）；
3. runner 为每条用例创建隔离工作目录 `tests/_test_tmp/<suite>-<pid>/`，并为每例额外编译一次 `-S --tokens --ast --ir` 取快照（不覆盖用例产物）；
4. 结果统一写 `results.json`，HTML 报告由 Node 生成；`test.ps1` 在任一失败时以 1 退出；
5. `bootstrap` 套件的 stage1 用例由 `tests/bootstrap/test.ps1` 自行驱动（不经 runner）。

## 理由

- 用例声明的本质是"数据"（源文件 + 期望），而非"代码"。`$TestCases` 数组让新增用例只需改一处，不需要写断言函数。
- 三阶段快照是排查降级缺陷最有效的手段，通用框架没有这个概念。
- 隔离目录是并行运行的前提：编译器会在产物旁创建 `.matum_masm_*` 中间目录，不隔离就会互相清理。
- 单文件 PowerShell 脚本让"跑测试"与"跑构建"共享同一套环境假设（`setup_env.ps1`），不需要第二套工具链。

## 后果

- **正面**：零依赖、可在裸 Windows 上跑；报告含源码/输出/中间表示，定位快；新增套件成本低（复制模板即可）。
- **负面**：断言能力有限（精确匹配 + 子串），无法表达"模糊匹配/统计断言"；runner 需要自己处理 UTF-8 编码、进程清理、临时目录（`test_runner.ps1` 已积累了不少这类代码）；PowerShell 在 Linux 上的可用性依赖 `pwsh`，跨平台测试未验证。
- **中性 / 后续义务**：新增用例必须登记 `Name`/`Type`；报告生成依赖 Node（缺失时测试仍跑，只是无 HTML）；`tests/test_reports/` 与 `tests/_test_tmp/` 不入库。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-06 测试覆盖 | 是 | 本 ADR 定义测试的声明与执行形态 |
| I-05 确定性 | 是 | 每例独立目录，避免残留产物影响结果 |
| I-11 需求可追踪 | 是 | 追踪矩阵按套件/用例映射 |
| 其他 | 否 | — |

## 复审触发条件

- 用例总数超过 300，或单次全量耗时超过 10 分钟（需要分片/并行调度）；
- 需要断言"编译产物二进制等价"或"性能阈值"，当前断言模型无法表达；
- Linux 成为一等测试平台，PowerShell 不可用或行为差异大。

## 关联

- 需求：FR-25、NFR-03
- 文档：`06-low-level-design.md` §9、`09-operations.md` §2、`design/architecture.md` 附录 B
- 追踪矩阵：FR-25 行
