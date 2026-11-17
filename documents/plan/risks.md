---
title: Matum 风险登记册
doc_id: RISKS
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-16
source_of_truth: true
---

# 风险登记册

每条风险都必须是**可观测的信号**，不能写"可能有风险"。每阶段结束复审一次，并把复审结果写进会话交接记录。

| ID | 风险 | 触发信号（可观测） | 影响 | 缓解 | 等级 |
| --- | --- | --- | --- | --- | --- |
| RISK-01 | 双前端语义漂移：C 前端与 `matumc.mtm` 对同一源码给出不同结果 | `bootstrap` 套件新增 `stage1_err_*` 用例开始需要"只对一侧断言"；HLD §3 对照表新增"未实现"行 | 高（自举可信度崩塌） | 固定点比对（2026-11-15 起实测可用，见 `plan/status.md` §2）+ 差异表必须逐项登记；新语言特性默认两侧都要实现，否则登记 | 高 |
| RISK-02 | GAS 路径未运行时验证 | 全部测试在 Windows 上用 MASM 跑。**2026-11-15 进展**：装上 MSYS2 后，GAS 生成物首次交给真实的 GNU as（binutils 2.47，`x86_64-pc-cygwin`）检验，113 个可编译用例全部零报错——**语法层已不是空白**。但链接需要 Linux libc（产物调 `malloc/free/memcpy/write/read`，SysV 传参），运行需要 Linux 内核；MSYS2 的 `ld` 只有 `i386pep/i386pe`（无 ELF 仿真），`wsl.exe` 仍在 Program Blacklist | 中（原「高」降级：语法已证，语义与运行时未证） | 文档写"编译期 + 汇编期已验证，运行期未验证"；T-06 需要**另一台 Linux 机器**（或先放开 `wsl.exe` 黑名单）才能跑套件 | 高 |
| RISK-03 | 文档与实现漂移 | 文档描述的能力找不到对应测试；`check_docs.py` 出现悬空引用 | 中（决策失真） | 受控文档 + 追踪矩阵 + 门禁；HTML 副本已降级（ADR-0011） | 中 |
| RISK-04 | 无远端、无 CI | 所有验证只在本地；提交历史是唯一审计轨迹 | 中（回归只能靠自觉） | 每批必跑 `verify.ps1`；提交信息带 FR/ADR/T 编号；T-10 在触发条件满足时启动 | 中 |
| RISK-05 | 会话上下文丢失 | 新一轮会话重复提出已被否决的方案；交接记录缺失 | 中（返工） | `.ai/sessions/` 每轮必写；ADR 索引作为"已否决方案"清单 | 中 |
| RISK-06 | 无沙箱与资源上限 | 超大源码或深递归导入耗尽内存；`module.c` 递归加载无深度限制 | 低-中（本机工具） | `08-security-privacy.md` §3 登记；不要编译来源不明源码；T-08 评估上限 | 低 |
| RISK-07 | 运行数字腐烂 | `plan/status.md` 的用例数与其后提交不一致 | 低（误导） | 数字只在 status 维护且必须实测；`AGENTS.md` §9 规则 2 | 低 |
| RISK-08 | Windows 工具链环境脆弱 | `vcvars` 未识别 SDK（`INCLUDE` 缺 ucrt/um/shared）、`rc` 不在 PATH、仓库移动后 CMake 缓存失效、MSBuild 因重复键崩溃 | 中（构建失败，误判为代码问题） | `setup_env.ps1` 直接扫描文件系统补 SDK（不依赖 `reg.exe`）；`build.ps1` 改用 Ninja 绕开 MSBuild；`09-operations.md` §4 坑表 | 已缓解 |
| RISK-09 | 自举前端固定数组上限 | `matumc.mtm` 中 `tok_*` 65536、`loc_*` 512、`glob_*`/`fn_*` 256；超限行为未定义 | 中（自举编译器编译大程序失败） | HLD §3 登记；T-08 评估；不要用自举前端编译超大程序 | 中 |
| RISK-10 | 未提交改动被覆盖 | **已解除**（2026-11-15T16:55）：积压的两批改动分三笔入库——`dac17c6`（T-05：`src/ir/`、`src/backend/x64_ir.*`、`src/codegen.c/h`、`src/main.c`、`CMakeLists.txt`、`tests/bootstrap/*`、`tests/scripts/*`）、`c37ace8`（TC-0004/0005/0006：`win_masm.c`、`test_runner.ps1`、`test.ps1`、`tests/limits/*`）、`a97cc2d`（文档与台账）。工作区现为干净 | 低（保留类目，防止再次堆积） | 动代码前先 `git status`；`AGENTS.md` §11 禁止覆盖未提交修改；一批改动跨会话没提交就该当风险处理 | 低 |
| RISK-11 | 门禁误伤导致 `--no-verify` | 提交被拒且原因不合理；有人使用 `--no-verify` | 中（门禁失效） | 门禁规则带 `--selftest`；报错文案给修法（`process/document-versioning.md` §5） | 中 |
| RISK-12 | `-Clean` 误删审计记录与提交门禁 | 执行 `.\build.ps1 -Clean` 后 `.ai/`、`.githooks/` 消失（未入库时不可恢复） | 高（审计轨迹与门禁同时失效） | **已缓解**：`-Clean` 改为白名单删除（`build/`、`tests/test_reports/`、`tests/_test_tmp/`、`documents/site/`），逐路径 `-LiteralPath` 并打印清单；`BUG-001` 记根因与验证 | 已缓解 |
| RISK-13 | 换机器后 Ninja 缺失，回退 VS 生成器触发 MSBuild 环境变量重复键崩溃 | 新机器上 `.\build.ps1` 报 `The C compiler identification is unknown` 且日志含 `MSB6001` / `https_proxy` | 中（构建不可用，且报错指向编译器） | `build.ps1` 回退时打印明确警告；`09-operations.md` §4 给出判定方法与装 Ninja 的建议；根治需清理宿主环境的大小写重复变量 | 中 |
| RISK-14 | 受限环境让验证只做了一半，却被当成"全绿" | 全量测试或自举在批量删除处中断（`SAFE_DELETE_BULK_CONFIRM_REQUIRED`）；后续步骤未执行，但日志看起来像失败而非"没跑" | 中（假阳性结论） | `plan/status.md` §5 显式列出"未验证面"；中断必须写进交接记录；用 `-NoClean`、`-Category`、分批跑规避 | 中 |
| RISK-15 | 编译/测试链路无超时，挂起被误当"还在跑" | `.\\test.ps1` 长时间无输出，`matumc` 进程 CPU 接近 0 但一直存活；`tests/_test_tmp` 里只有 `build.bat` 没有 `obj` | 中（假阴/假阳双向误判，浪费整段时间） | **已缓解**：`win_masm.c` 的 MASM 步骤（默认 60 s，`MATUM_MASM_TIMEOUT_MS`）与 `test_runner.ps1` 的用例运行（默认 60 s，`MATUM_RUN_TIMEOUT_SEC`）都有上限，超时判 `FAIL` + `[TIMEOUT]`；`PATH` 已备好 `ml64`/`link` 时不再 `call vcvars64.bat`（`BUG-009`） | 已缓解 |
| RISK-16 | 栈帧随语句数线性增长，深帧程序仍有上限 | 单函数语句数增加时 `.asm` 里的 `sub rsp, N` 随之线性增大（6000 条语句曾 ≈ 48 KB），程序会撞上默认 1 MB 栈上限，表现为 `0xC00000FD`（stack overflow） | 低（已关闭） | **已关闭（TC-0012，2026-11-16）**：临时值槽位改为按活跃区间复用。6000 条语句的 `main` 帧 48 032 B → **16 B**，10 006 条语句 80 048 B → **32 B**，`jsonc` 的 `parse_object` 1 368 B → 72 B。局部变量/参数/sret 仍全程存活，因此帧大小现在随「同时在用的变量数」而不是「语句数」增长——要撞 1 MB 得写出上万个别名互不重叠的局部变量。大帧探测分支（TC-0010）由新增的 `limits/test_big_frame_locals`（600 local → 4 832 B 帧）继续覆盖 | 低 |

## 复审规则

1. **每批开始**：确认本批是否触发任何既有风险的信号。
2. **每阶段结束**：逐条复审等级与缓解措施，更新本文件并写交接记录。
3. 新增风险必须同时给出"触发信号"与"缓解"，否则不予登记。
4. 风险关闭时保留条目（标 `已关闭` 与关闭依据），不删除。
