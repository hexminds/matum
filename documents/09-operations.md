---
title: Matum 构建与运维
doc_id: OPERATIONS
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: true
---

# 构建与运维

本文件是"怎么把东西跑起来"的唯一出处：环境、命令、产物、已知限制、回滚。流程规则见 `process/`，不在此重复。

## 1. 环境要求

| 组件 | 要求 | 验证命令 |
| --- | --- | --- |
| Windows 10/11 x64 | 当前唯一实测平台 | — |
| Visual Studio 2022+（含 C++ 工作负载） | 需要 `cl`、`ml64`、`link`；本机实测 VS 18 Enterprise / MSVC 14.51 | `. .\setup_env.ps1` 后 `cl`/`ml64`/`link` 均在 PATH |
| Windows SDK | 提供 `rc`、`mt` 与链接库；本机实测 10.0.26100 | `where rc` |
| CMake | ≥ 3.16（本机 4.3.1-msvc1） | `cmake --version` |
| Ninja | 构建默认生成器；缺失时回退 VS 生成器（可能触发 MSBuild 的环境变量重复键问题） | `ninja --version` |
| PowerShell | 5.1 或 7+ | `$PSVersionTable.PSVersion` |
| Python | ≥ 3.8（仅文档门禁需要） | `python --version` |
| Node.js | ≥ 18（仅测试报告需要） | `node --version` |

`setup_env.ps1` 负责找到 `vcvars64.bat`、把编译器与 SDK 的 `PATH`/`INCLUDE`/`LIB` 导入当前会话，并把 `<repo>/src/lib` 追加到 `MATUM_LIB_PATH`。

## 2. 常用命令

| 目的 | 命令 |
| --- | --- |
| 构建（Debug）+ 跑全部测试 | `.\build.ps1` |
| 构建 Release | `.\build.ps1 -Release` |
| 只构建 | `.\build.ps1 -SkipTest` |
| 清理产物（白名单：`build/`、`tests/test_reports/`、`tests/_test_tmp/`、`documents/site/`） | `.\build.ps1 -Clean` |
| 只跑某个套件 | `.\test.ps1 -Category datatypes` |
| 只跑测试（已有可执行文件） | `.\test.ps1` |
| 统一验证（文档 + 版本锁 + 可选构建测试） | `.\verify.ps1` |
| 纯文档改动验证 | `.\verify.ps1 -DocsOnly` |
| 自举与固定点验证 | `.\bootstrap.ps1`（受限环境用 `-NoClean` 跳过清理） |
| 文档一致性 | `python tools/check_docs.py`（`--selftest` 自检） |
| 文档版本锁 | `python tools/doc_version.py --check` |
| 文档站点生成 | `python tools/gen_docs_site.py`（产物在 `documents/site/`，不入库） |
| 提示音 | `python tools/notify.py --type done`（`attention` / `fail`） |

构建产物固定在 `build/matumc.exe`（Debug 与 Release 同名，CMake 的 `RUNTIME_OUTPUT_DIRECTORY` 已统一）。测试报告写在 `tests/test_reports/{results.json,report.html}`（gitignore）。

## 3. 首次配置

```powershell
git config core.hooksPath .githooks   # 启用提交前门禁（每台机器一次）
. .\setup_env.ps1                     # 新开终端时先执行
.\build.ps1                           # 首次会跑全量测试
```

## 4. 已知限制与坑

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `CMakeCache.txt is different than the directory ...` | 仓库被移动/改名过，`build/` 里留着旧绝对路径；或换了生成器 | 删除 `build/` 后重新配置（`.\build.ps1 -Clean` 即可，它只删白名单路径） |
| `No CMAKE_C_COMPILER could be found` 或 `rc ... no such file` | `vcvars64.bat` 靠 `reg.exe` 定位 Windows SDK；`reg.exe` 不可用时只导入 MSVC 部分，`INCLUDE`/`LIB` 缺 ucrt/um，`PATH` 缺 `rc` | `setup_env.ps1` 已改为**直接扫描文件系统**补齐 SDK（不依赖注册表），并在缺件时明确报错。若仍失败，按提示安装 SDK 组件 |
| `The C compiler identification is unknown` + MSBuild 报 `MSB6001`（关键字 `HTTPS_PROXY` 与 `https_proxy` 重复） | 默认 `Visual Studio ...` 生成器走 MSBuild（.NET），遇到环境里仅大小写不同的重复变量会抛异常 | `build.ps1` 已优先使用 **Ninja** 生成器（不经过 MSBuild）。若机器上没有 `ninja`，脚本会警告并回退默认生成器 |
| 测试因宿主机安全策略中断（大量临时文件删除被拦） | 运行环境对批量删除有护栏 | 分批跑套件：`.\test.ps1 -Category <suite>`；这是环境限制，不是用例失败 |
| `.\bootstrap.ps1` 报 `Clean INCOMPLETE: tests\_test_tmp` 后仍继续 | 白名单清理按项容错，被宿主删除配额拦下的项会登记失败并 `exit 1`；自举侧只警告不阻断（产物会覆盖写） | 属预期行为（BUG-008）。要真正清干净就手工删 `tests/_test_tmp`，或用 `.\bootstrap.ps1 -NoClean` |
| `.\bootstrap.ps1` 在 `stage1` 清理处抛 `Remove-Item: missing path operand` | 旧实现用逗号列表作位置参数，在部分包装层下丢参（BUG-005） | 已改为逐条 `-LiteralPath`；若仍复现，检查是否运行的是未更新的脚本副本 |
| 中文输出乱码 | 控制台编码 | `test.ps1` 已设 `[Console]::OutputEncoding = UTF8`；`--tokens` 对控制字符转义 |

> **`.\build.ps1 -Clean` 已改为白名单删除（BUG-001，`Fixed`）。** 只删 `build/`、`tests/test_reports/`、`tests/_test_tmp/`、`documents/site/` 四个工具生成路径，逐条打印并 `-LiteralPath` 删除；`.git/`、`.ai/`、`.githooks/`、`documents/**/*.md`、`src/`、`tests/` 一律不动（根目录零散残留改为手工处理）。`-Clean` 也不再要求工具链可用——清理不需要编译器。

## 5. 发布

当前无远端仓库、无 CI、无安装包。发布以"可复现的本地产物"为准：

1. `.\verify.ps1` 全绿（文档门禁 + 构建 + 全量测试 + 固定点）；
2. 记录环境（MSVC/CMake/Windows SDK 版本）到 `plan/status.md` 的"最近实测"；
3. 产物：`build/matumc.exe` + `src/lib/`；
4. 不使用代码签名（已知缺口，见 `08-security-privacy.md` §3）。

**启用 CI 的触发条件**（满足任一即需新增 ADR）：出现远端仓库 / 出现第二名提交者 / 首次对外发布。

## 6. 回滚

| 场景 | 做法 |
| --- | --- |
| 编译产物行为异常 | 回到上一个已知良好的提交重新构建；旧 `.exe` 可并存，无数据迁移 |
| 语言行为变更被否决 | `git revert` 生成新提交；同步把 `07-traceability.md` 对应行状态退回 `Implemented` |
| 文档门禁误伤（规则过严） | 走 L2 变更修订 `tools/check_docs.py`，**不得**用 `--no-verify` 绕过 |
| 测试用例期望值写错 | 按"测试写错属 TDD 正常修正"处理，在任务卡记录红/绿证据；不得为通过而放宽正确性判据 |

## 7. 备份与恢复

- 仓库为唯一事实源，`build/`、`tests/_test_tmp/`、`tests/test_reports/`、`documents/site/` 均可再生，**不做备份**。
- 自举源码 `matumc.mtm` 与 `src/` 必须同时可构建；只删一侧会导致无法复现固定点（`plan/risks.md` RISK-04）。
- `.ai/` 目录**入库**：任务卡、会话交接、缺陷台账是审计依据，不得 gitignore。

## 8. 运行数字

用例数、套件数、通过率只在 `plan/status.md` 维护，且必须由命令实测（`AGENTS.md` §9 规则 2）。本文件不写数字。
