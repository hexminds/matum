---
title: Matum 当前状态
doc_id: STATUS
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: true
---

# 当前状态

本文件是**运行数字的唯一出处**（`01-charter.md` §6、RISK-07）。其他任何文档都不写用例数、通过率、耗时；要数字就来这里，且必须是命令实测、注明时间。

数字会过期，所以每条都带测量时间。**看数字先看时间。**

## 1. 最近一次实测

| 项 | 值 |
| --- | --- |
| 测量时间 | 构建与自举 `2026-11-15T14:26:00+08:00`；全量测试 `2026-11-15T14:18:00+08:00` |
| 被测编译器（测试） | `build/matumc.exe`，366 080 字节（Debug，CMake+Ninja+MSVC，构建于 2026-11-15T14:12:26+08:00） |
| 被测编译器（构建与自举） | `build/matumc.exe`，175 616 字节（Release，CMake+Ninja+MSVC，构建于 2026-11-15T14:26:00+08:00） |
| 工作区基线提交 | `b156b2a refactor: 提取目标后端层，与平台无关的代码生成分离` |
| 工作区状态 | **有未提交改动**（`src/ir/`、`src/backend/x64_ir.*`、`src/codegen.c`、`src/main.c`、`CMakeLists.txt`、`tests/scripts/*`、`build.ps1`、`setup_env.ps1`、`bootstrap.ps1` 等，见 RISK-10） |

环境：

| 组件 | 实测值 |
| --- | --- |
| OS | Windows（x64） |
| MSVC | 14.51.36231（Visual Studio 18 Enterprise） |
| Windows SDK | 10.0.26100.0 |
| CMake | 4.3.1-msvc1 |
| PowerShell | 7.x |
| Python | 3.13（仅门禁用） |
| Node.js | 22（仅报告用） |

## 2. 构建

| 项 | 结果 | 命令 |
| --- | --- | --- |
| 完整构建 + 测试 | **成功**，`build/matumc.exe` 366 080 字节 | `.\build.ps1` |
| 只构建 | **成功** | `.\build.ps1 -SkipTest` |
| 生成器 | Ninja（`…\VS\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe`） | 脚本自动探测 |
| 白名单清理 | **成功**，只删 4 个生成路径，`.ai/`、`.githooks/`、`tests/*.asm` 存活 | `.\build.ps1 -Clean` |
| `--help` | 正常输出用法，退出码 0 | `.\build\matumc.exe --help` |
| 自举固定点 | **通过**：`stage1.asm` 与 `stage2.asm` SHA256 相等，均为 `7300B963E6AF5F384B52DD7F83BB5F67B51ADC6513C1C24198C4A6E914ADA944`（各 1 422 142 字节） | `.\bootstrap.ps1 -NoClean` |

> 历史记录（同日早些时候）：CMake 路径曾同时坏在两处——SDK 未进 `INCLUDE`/`LIB`/`PATH`（BUG-002），以及 MSBuild 因环境变量大小写重复键崩溃（BUG-006）。两处已在 TC-0002 修复，因此现在的构建入口可以正常使用。

## 3. 测试

命令：`.\test.ps1`（全量，含 HTML 报告生成）
结果：**129 通过 / 0 失败 / 15 个套件**，退出码 0（被测产物：Debug `build/matumc.exe`，366 080 字节）。

> **这组数字对应 Debug 产物，不对应 §2 末尾的 Release 产物。** 用 Release 产物复跑全量的尝试在 2026-11-15T14:29 被宿主删除配额拦下（`count:54` > 阈值 50，BUG-004），在第一个套件 `arrays` 前即中断，未取得结果。见 §5。

| 套件 | 通过/总数 | 套件 | 通过/总数 |
| --- | --- | --- | --- |
| arrays | 4/4 | libpath | 5/5 |
| asm | 3/3 | limits | 2/2 |
| basics | 10/10 | memory | 5/5 |
| bootstrap | 20/20 | modules | 13/13 |
| class | 16/16 | strings | 2/2 |
| control_flow | 1/1 | functions | 5/5 |
| datatypes | 34/34 | io | 3/3 |
| jsonc | 6/6 | **合计** | **129/129** |

报告产物：`tests/test_reports/results.json`、`tests/test_reports/report.html`（均 gitignore）。

同日共跑过三轮全量（`cl` 直编产物两轮、CMake+Ninja 产物一轮），三轮结论一致：15 套件、129 通过、0 失败。

## 4. 文档门禁

| 检查 | 结果 | 命令 |
| --- | --- | --- |
| 文档一致性 | 0 error / 0 warning | `python tools/check_docs.py` |
| 门禁自检 | `SELFTEST OK：9/9` | `python tools/check_docs.py --selftest` |
| 版本锁 | 0 error（0 份纳入比对） | `python tools/doc_version.py --check` |
| 文档站点 | 与 `documents/site/` 产物一致 | `python tools/gen_docs_site.py --check` |

**版本锁"0 份纳入比对"要读懂**：本批文档全部是新增（未进 HEAD），`doc_version.py` 对新增文件只校验"初始版本必须 0.1"，不做基线比对。真正的版本锁周期要等首次提交后才生效——所以它现在**没有被验证过**，只被"逻辑上通过"过。

## 5. 未验证面（必须与上面的绿并列来看）

| 项 | 状态 | 依据 |
| --- | --- | --- |
| 自举的**默认路径**（自动 `-Clean`） | **受限环境下不完整** | `.\bootstrap.ps1` 在清理 `tests/_test_tmp` 时被宿主删除配额拦下（BUG-004），`-Clean` 报 `Clean INCOMPLETE` 后按设计继续；固定点本身已由 `-NoClean` 路径验证通过（§2 末行） |
| 自举产物长期留存 | **不留存** | `bootstrap/` 被 `.gitignore` 忽略，是再生物；固定点的证据是每次运行的 SHA256，不是产物文件 |
| Release 产物上的全量测试 | **未测** | 用 2026-11-15T14:26 的 Release 产物复跑 `.\test.ps1` 时被宿主删除配额拦下（BUG-004），第一个套件前中断。129/129 的结论仍只对 Debug 产物成立 |
| GAS / Linux 运行时 | **无证据** | 全部套件在 Windows + MASM 上跑；`backend_gas.c` 只参与编译（RISK-02、GAP-01） |
| 全新机器首次构建 | **未验证** | 本轮修复依赖本机 `ninja` 存在；缺 Ninja 的回退路径会触发 MSBuild 重复键问题（RISK-13） |
| 自举前端规模上限 | **未定义超限行为** | RISK-09、GAP-02 |
| 版本锁真实周期 | **未经历提交** | 本批未提交（未获授权） |

## 6. 复现命令

```powershell
# 1) 环境（必须；否则 cl/ml64/rc 不在 PATH，SDK 头文件与库也不在搜索路径）
. .\setup_env.ps1

# 2) 构建（脚本自动选 Ninja 生成器；无 Ninja 时回退 VS 生成器）
.\build.ps1 -SkipTest

# 3) 测试
.\test.ps1

# 4) 自举固定点（stage1/stage2 汇编 SHA256 必须相等）
#    -NoClean 跳过清理：默认路径会在 tests/_test_tmp 的批量删除处被宿主配额拦下（BUG-004）
.\bootstrap.ps1 -NoClean

# 5) 白名单清理（只删 build/、tests/test_reports/、tests/_test_tmp/、documents/site/）
.\build.ps1 -Clean

# 6) 文档门禁
python tools/check_docs.py
python tools/check_docs.py --selftest
python tools/doc_version.py --check
python tools/gen_docs_site.py --check
```

受宿主安全策略限制时，全量 `.\test.ps1` 会在批量删除临时文件处中断（BUG-004）；此时改用 `.\test.ps1 -Category <suite>` 分批跑，并在本文件注明"分批测量"。同理，`-Clean` 与 `bootstrap.ps1` 的默认路径在删除配额耗尽时也会报 `Clean INCOMPLETE`——它按设计继续，但要把"这次没清干净"记下来。

## 7. 变更记录

| 时间 | 变化 | 证据 |
| --- | --- | --- |
| 2026-11-15T14:05:00+08:00 | 首次建立本文件。129/129 全绿（`cl` 直编产物）；文档门禁 0 error；固定点未复跑 | `.\test.ps1`、`python tools/check_docs.py` |
| 2026-11-15T14:18:00+08:00 | TC-0002 修完 BUG-001/002/006 后，构建改走 CMake + Ninja 并全链路成功；全量 129/129（CMake 产物）；`-Clean` 白名单验证通过 | `.\build.ps1`、`.\test.ps1`、临时副本 `-Clean` 断言 |
| 2026-11-15T14:26:00+08:00 | TC-0003：修 BUG-005/007/008 后**自举固定点首次现场复跑通过**（两份汇编 SHA256 相等）；Release 产物 175 616 字节；GAP-05 关闭，FR-23 / NFR-01 升回「已覆盖」 | `.\bootstrap.ps1 -NoClean`、GAP-05 关闭证据 |

## 8. 维护规则

1. 每次改动代码或跑完一批验证，**必须**回来更新 §1 的时间与 §2–§4 的数字；不更新等于让本文件说谎。
2. 只写实测值。没跑就写"未验证"并说明原因，不写"应该没问题"。
3. 不写耗时与百分比的估算值；要写就贴命令与原始输出位置。
4. 数字变化不需要升版讨论，但受控文档的规则一样适用：改动正文 → `version` +0.1（`process/document-versioning.md`）。
