---
title: Matum 风险登记册
doc_id: RISKS
version: 0.8
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-11
source_of_truth: true
---

# 风险登记册

每条风险都必须是**可观测的信号**，不能写"可能有风险"。每阶段结束复审一次，并把复审结果写进会话交接记录。

| ID | 风险 | 触发信号（可观测） | 影响 | 缓解 | 等级 |
| --- | --- | --- | --- | --- | --- |
| RISK-01 | 双前端语义漂移：C 前端与 `matumc.mtm` 对同一源码给出不同结果 | `bootstrap` 套件新增 `stage1_err_*` 用例开始需要"只对一侧断言"；HLD §3 对照表新增"未实现"行 | 高（自举可信度崩塌） | 固定点比对（2026-11-15 起实测可用，见 `plan/status.md` §2）+ 差异表必须逐项登记；新语言特性默认两侧都要实现，否则登记 | 高 |
| RISK-02 | GAS 路径未运行时验证 | 全部测试在 Windows 上用 MASM 跑。**2026-11-15 进展**：装上 MSYS2 后，GAS 生成物首次交给真实的 GNU as（binutils 2.47，`x86_64-pc-cygwin`）检验，113 个可编译用例全部零报错——**语法层已不是空白**。但链接需要 Linux libc（产物调 `malloc/free/memcpy/write/read`，SysV 传参），运行需要 Linux 内核；MSYS2 的 `ld` 只有 `i386pep/i386pe`（无 ELF 仿真），`wsl.exe` 仍在 Program Blacklist | 中（原「高」降级：语法已证，语义与运行时未证） | **已关闭（2026-11-17，范围收缩）**：使用者明确「不需要 GAS 语法兼容」，GAS/Linux 不再是交付目标，FR-20 已改为只承诺 MASM；`src/backend/backend_gas.c` 与 `src/platform/linux/` 保留在树里（仍参与编译），但不再声称支持。风险随"承诺范围"收缩而消失，**不是**被验证过 | 已关闭 |
| RISK-03 | 文档与实现漂移 | 文档描述的能力找不到对应测试；`check_docs.py` 出现悬空引用 | 中（决策失真） | 受控文档 + 追踪矩阵 + 门禁；HTML 副本已降级（ADR-0011） | 中 |
| RISK-04 | 无远端、无 CI | 所有验证只在本地；提交历史是唯一审计轨迹 | 中（回归只能靠自觉） | 每批必跑 `verify.ps1`；提交信息带 FR/ADR/T 编号；T-10 在触发条件满足时启动 | 中 |
| RISK-05 | 会话上下文丢失 | 新一轮会话重复提出已被否决的方案；交接记录缺失 | 中（返工） | `.ai/sessions/` 每轮必写；ADR 索引作为"已否决方案"清单 | 中 |
| RISK-06 | 无沙箱与资源上限 | 超大源码或深递归导入耗尽内存；`module.c` 递归加载无深度限制 | 低-中（本机工具） | `08-security-privacy.md` §3 登记；不要编译来源不明源码；T-08 评估上限 | 低 |
| RISK-07 | 运行数字腐烂 | `plan/status.md` 的用例数与其后提交不一致 | 低（误导） | 数字只在 status 维护且必须实测；`AGENTS.md` §9 规则 2 | 低 |
| RISK-08 | Windows 工具链环境脆弱 | `vcvars` 未识别 SDK（`INCLUDE` 缺 ucrt/um/shared）、`rc` 不在 PATH、仓库移动后 CMake 缓存失效、MSBuild 因重复键崩溃 | 中（构建失败，误判为代码问题） | `setup_env.ps1` 直接扫描文件系统补 SDK（不依赖 `reg.exe`）；`build.ps1` 改用 Ninja 绕开 MSBuild；`09-operations.md` §4 坑表 | 已缓解 |
| RISK-09 | 自举前端固定数组上限 | `matumc.mtm` 中 `tok_*` 65536、`loc_*` 512、`glob_*`/`fn_*` 256 等 13 组定长表 | 低（原「中」：超限曾**静默写穿**到相邻表，66000 个 `;` 会让产物少一个函数而退出码仍为 0） | **已缓解（TC-0016，2026-11-17）**：16 处写入点加容量检查，超限报 `error: too many … (limit N)` 并 exit 1，上限表登记在 `06-low-level-design.md` §1.2，`bootstrap/stage1_limit_*` 3 条用例锁住。**剩余**：上限是硬编码常量，不随输入规模增长 | 低 |
| RISK-10 | 未提交改动被覆盖 | **已解除**（2026-11-15T16:55）：积压的两批改动分三笔入库——`dac17c6`（T-05：`src/ir/`、`src/backend/x64_ir.*`、`src/codegen.c/h`、`src/main.c`、`CMakeLists.txt`、`tests/bootstrap/*`、`tests/scripts/*`）、`c37ace8`（TC-0004/0005/0006：`win_masm.c`、`test_runner.ps1`、`test.ps1`、`tests/limits/*`）、`a97cc2d`（文档与台账）。工作区现为干净 | 低（保留类目，防止再次堆积） | 动代码前先 `git status`；`AGENTS.md` §11 禁止覆盖未提交修改；一批改动跨会话没提交就该当风险处理 | 低 |
| RISK-11 | 门禁误伤导致 `--no-verify` | 提交被拒且原因不合理；有人使用 `--no-verify` | 中（门禁失效） | 门禁规则带 `--selftest`；报错文案给修法（`process/document-versioning.md` §5） | 中 |
| RISK-12 | `-Clean` 误删审计记录与提交门禁 | 执行 `.\build.ps1 -Clean` 后 `.ai/`、`.githooks/` 消失（未入库时不可恢复） | 高（审计轨迹与门禁同时失效） | **已缓解**：`-Clean` 改为白名单删除（`build/`、`tests/test_reports/`、`tests/_test_tmp/`、`documents/site/`），逐路径 `-LiteralPath` 并打印清单；`BUG-001` 记根因与验证 | 已缓解 |
| RISK-13 | 换机器后 Ninja 缺失，回退 VS 生成器触发 MSBuild 环境变量重复键崩溃 | 新机器上 `.\build.ps1` 报 `The C compiler identification is unknown` 且日志含 `MSB6001` / `https_proxy` | 中（构建不可用，且报错指向编译器） | `build.ps1` 回退时打印明确警告；`09-operations.md` §4 给出判定方法与装 Ninja 的建议；根治需清理宿主环境的大小写重复变量 | 中 |
| RISK-14 | 受限环境让验证只做了一半，却被当成"全绿" | 全量测试或自举在批量删除处中断（`SAFE_DELETE_BULK_CONFIRM_REQUIRED`）；后续步骤未执行，但日志看起来像失败而非"没跑" | 中（假阳性结论） | `plan/status.md` §5 显式列出"未验证面"；中断必须写进交接记录；用 `-NoClean`、`-Category`、分批跑规避 | 中 |
| RISK-15 | 编译/测试链路无超时，挂起被误当"还在跑" | `.\\test.ps1` 长时间无输出，`matumc` 进程 CPU 接近 0 但一直存活；`tests/_test_tmp` 里只有 `build.bat` 没有 `obj` | 中（假阴/假阳双向误判，浪费整段时间） | **已缓解**：`win_masm.c` 的 MASM 步骤（默认 60 s，`MATUM_MASM_TIMEOUT_MS`）与 `test_runner.ps1` 的用例运行（默认 60 s，`MATUM_RUN_TIMEOUT_SEC`）都有上限，超时判 `FAIL` + `[TIMEOUT]`；`PATH` 已备好 `ml64`/`link` 时不再 `call vcvars64.bat`（`BUG-009`） | 已缓解 |
| RISK-16 | 栈帧随语句数线性增长，深帧程序仍有上限 | 单函数语句数增加时 `.asm` 里的 `sub rsp, N` 随之线性增大（6000 条语句曾 ≈ 48 KB），程序会撞上默认 1 MB 栈上限，表现为 `0xC00000FD`（stack overflow） | 低（已关闭） | **已关闭（TC-0012，2026-11-16）**：临时值槽位改为按活跃区间复用。6000 条语句的 `main` 帧 48 032 B → **16 B**，10 006 条语句 80 048 B → **32 B**，`jsonc` 的 `parse_object` 1 368 B → 72 B。局部变量/参数/sret 仍全程存活，因此帧大小现在随「同时在用的变量数」而不是「语句数」增长——要撞 1 MB 得写出上万个别名互不重叠的局部变量。大帧探测分支（TC-0010）由新增的 `limits/test_big_frame_locals`（600 local → 4 832 B 帧）继续覆盖 | 低 |
| RISK-17 | 四层模型（ADR-0016）切片落地时破坏双前端一致性/固定点，或文档混淆现状态与目标态 | 任一 T-16 切片出现：自举前端 `matumc.mtm` 无法在可接受改动内支持新 Module/Namespace 语法；固定点连续两次失败；文档出现「四层已实现」而代码仍是 ADR-0005 模型；`::` 与 `.` 的限定名解析产生二义性 | 高（自举可信度崩塌 + I-07 文档失实） | ADR-0016 已在宪章 §3.3 / 术语表 §1.1 / HLD §2 / LLD §1 分写目标态与现状态；每个切片按 `process/change-control.md` 单独判级开卡、测试先行、固定点复验；`::` 分隔符须另开 L2 ADR 定案后方可动 lexer/parser。**当前为「目标态未实现」，触发信号出现即升级复审** | 中（目标态） |
| RISK-18 | 依赖获取被用户全局 git 配置挟持，同一 `matum.lock` 在不同机器取到不同源码 | `--fetch` 成功但复算摘要与锁不符；同一 lock 在两台机器上 `fetched=` 行的 `checksum=` 不同；`git config --get-all url.*.insteadOf` 非空；`core.autocrlf=true` 导致行尾变化 | 中（供应链完整性；目前无签名兜底） | **部分缓解（ADR-0020 D5）**：调用固定 `-c core.hooksPath= -c core.autocrlf=false -c advice.detachedHead=false`，只接受 `https://`，不做 `--depth=1`，不执行包内脚本；获取后**强制复算源树摘要与锁比对**，不匹配即拒绝——这是唯一兜底。**未缓解**：`url.*.insteadOf` 与代理/凭据助手仍生效，本仓不接管全局配置。触发即按 `08-security-privacy.md` §7 走事件响应并评估是否要求签名（另开 ADR） | 中 |

## 复审规则

1. **每批开始**：确认本批是否触发任何既有风险的信号。
2. **每阶段结束**：逐条复审等级与缓解措施，更新本文件并写交接记录。
3. 新增风险必须同时给出"触发信号"与"缓解"，否则不予登记。
4. 风险关闭时保留条目（标 `已关闭` 与关闭依据），不删除。
