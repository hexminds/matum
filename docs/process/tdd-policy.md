---
title: Matum 测试驱动开发规范
doc_id: TDD-POLICY
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: true
---

# 测试驱动开发规范（TDD Policy）

**权威依据**：`01-charter.md` I-06、ADR-0009、`03-requirements.md` FR-25。本文件是"测试何时写、怎么断言、何时跑"的唯一出处。

## 1. 三条硬规则

| # | 规则 | 自动化 |
| --- | --- | --- |
| T-1 | 每个语言特性必须有至少一条用例；新增 `compile_error` 分支必须断言诊断片段 | 评审 + 追踪矩阵 |
| T-2 | 先写用例并看到失败（红），再写实现，再跑通（绿），最后重构 | 任务卡记录红/绿证据 |
| T-3 | **每次代码改动收口前必须跑一次全量验证**（`python tools/verify.py`，默认跳过 HTML 报告与二次 IR dump）；迭代中优先用单套件或 `--fast` 快速反馈；仅改 Markdown 时可跳过（`python tools/verify.py --docs-only`） | `verify.py` + pre-commit |

跳过测试、放宽断言、改期望输出以掩盖失败，均属 `AGENTS.md` 红区。

## 2. 红 → 绿 → 重构

```powershell
# ① 红：新增用例（tests/<suite>/test.py）
python tools/test.py -c basics        # 期望 FAIL 或编不过

# ② 绿：实现（lexer/parser/irgen/x64_ir）
python tools/build.py
python tools/test.py -c basics        # 期望 PASS

# ③ 重构 + 全量回归
python tools/verify.py                # 文档门禁 + 构建 + 全量测试
```

红阶段输出（失败原因、失败数）必须摘记到任务卡"验收"，否则无法证明测试先行。**不接受"测试和实现一起写完再跑一次"冒充 TDD。**

## 3. 用例形态与断言规则

| 类型 | 断言什么 | 允许的期望值来源 |
| --- | --- | --- |
| `run` | 退出码 + stdout 精确匹配 | 手工推导（纸笔/规范），不得用被测编译器输出反填 |
| `run_input` | 同上，另加 stdin 喂入 | 同上 |
| `compile_error` | 退出码非 0 + stderr 含指定片段 | 规范中的诊断要求（`06-low-level-design.md` §6） |

规则：

1. **期望值必须来自规范或手工推导**。用编译器自身输出生成期望值，等于断言"它和昨天一样"，无法发现一直存在的错误。
2. **一次用例只测一个语义点**。多语义混在一条用例里，失败时无法定位是哪条规则坏了。
3. **新增特性必须同时补正例与反例**（合法输入 + 非法输入的诊断）。
4. **不得为了通过而改 `ExpectOutput`**；确属期望值写错，按"测试写错属正常修正"处理并在任务卡记录依据。
5. **升级失效用例转负例**：语言或语义规则升级导致存量正例失效时，不得静默删除或弱化断言；若旧写法代表被新规则明确禁止的模式，必要时保留或迁入负例（改为 `compile_error` 并断言具体诊断文案），原正例按最小面迁移至合法写法以保持原覆盖意图，并在任务卡记录迁移依据。

## 4. 命令表

| 命令 | 作用 | 何时用 |
| --- | --- | --- |
| `python tools/test.py -c <suite>` | 只跑一个套件 | 迭代中红/绿快速反馈 |
| `python tools/test.py --fast` | 快速回归（跳过 `compiler_pkg`/`limits`/`rom8086`/`x64_os` 慢套件） | 跨模块迭代自测 |
| `python tools/verify.py` | 文档门禁 + 构建 + 全量测试（默认不生成 HTML 报告） | 任务收口（单卡只需跑一次，无需先再跑 `test.py`） |
| `python tools/verify.py --report` | 同上，额外生成 `results.json` 与 `report.html` | 需要排查 AST/IR/SSA 报告时 |
| `python tools/verify.py --docs-only` | 仅文档门禁 | 纯文档改动 |
| `python tools/bootstrap.py --mode l2` | L2 自举与 12 模块固定点验证 | 改动 `compiler/src/*.mtm` 或代码生成时 |

## 5. 豁免

> **仅修改文档、不涉及代码/脚本/配置时，可以跳过构建与测试。**

判定由 `verify.py` 依据 `git diff --name-only` 自动完成：

- 改动全部是 `docs/**`、`AGENTS.md`、`README.md`、`.ai/**` → 允许 `--docs-only`；
- 只要出现 `.c`/`.h`/`.mtm`/`.py`/`.js`/`.json`/`CMakeLists.txt` 等任一文件，`--docs-only` 直接中止；
- 即便跳过测试，`check_docs.py` 与 `doc_version.py` **不豁免**。

反例（不算豁免）：只改了 `CMakeLists.txt` 一行、只调了 `test_runner.py`、在文档里贴了段会被执行的脚本。

## 6. 失败排查顺序

固定点或套件失败时，按以下顺序缩小范围：

1. **单套件**：`python tools/test.py -c <suite>` 确认是否全局。
2. **看报告**：`tests/test_reports/report.html` 的 Token/AST/IR 三块，判断是词法、语法还是降级错。
3. **看汇编**：`matumc -S -c out.asm x.mtm`，确认发射结果。
4. **对比 IR**：`matumc --ir -S -c out.asm x.mtm`，确认语义结论是否符合预期。
5. **二分**：若是回归，`git bisect` 到引入提交；若是新特性，先加最小复现用例。

**禁止**：先改断言、先删用例、先 `--no-verify`。

## 7. 反模式

| 反模式 | 正确做法 |
| --- | --- |
| 「先把实现写完，测试下个任务补」 | T-2；无红阶段证据即任务未完成 |
| 「这条用例一直不稳定，先注释掉」 | 查明不确定性来源（时间/路径/顺序），修根因 |
| 「期望输出太长，用前缀匹配吧」 | 断言完整输出；若确实需要，改用 `compile_error` 的片段断言 |
| 「只改文档，顺手改了 `test.py`，不用跑测试」 | 出现脚本改动即 `docOnly = false` |
| 「hook 太麻烦，`--no-verify`」 | 禁止；门禁失败要修根因 |
