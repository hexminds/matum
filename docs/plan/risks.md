---
title: Matum 风险登记册
doc_id: RISKS
version: 0.18
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-27
source_of_truth: true
---

# 风险登记册

每条风险都必须是**可观测的信号**，不能写"可能有风险"。每阶段结束复审一次，并把复审结果写进会话交接记录。

| ID | 风险 | 触发信号（可观测） | 影响 | 缓解 | 等级 |
| --- | --- | --- | --- | --- | --- |
| RISK-01 | 双前端语义漂移：C 前端与 `matumc.mtm` 对同一源码给出不同结果 | `bootstrap` 套件新增 `stage1_err_*` 用例开始需要"只对一侧断言"；HLD §3 对照表新增"未实现"行 | 高（自举可信度崩塌） | 固定点比对（2026-11-15 起实测可用，见 `plan/status.md` §2）+ 差异表必须逐项登记；新语言特性默认两侧都要实现，否则登记 | 高 |
| RISK-02 | Linux C11 后端的验证范围有限 | `tests/freestanding/test_linux.py` 在 Linux GCC/Tatum 环境失败；SysV C 互操作未覆盖的语言类型出现错误落位；有人将目标回归结果误述为 Linux 全量或 macOS 支持 | 中（Linux C11 特定目标的 ABI 回归尚非全量；macOS 状态另见 RISK-27） | **部分缓解（TC-0129）**：Linux 普通目标、freestanding ELF64、SysV 标量/浮点/聚合/String 互操作有定向回归；不支持的 extern struct 按值返回明确记录；保留旧 GNU as 探针为历史证据。Linux 全量语言套件另行立项；macOS/Mach-O 已另立 ADR-0054 并转入 RISK-27 | 中 |
| RISK-03 | 文档与实现漂移 | 文档描述的能力找不到对应测试；`check_docs.py` 出现悬空引用 | 中（决策失真） | 受控文档 + 追踪矩阵 + 门禁；HTML 副本已降级（ADR-0011） | 中 |
| RISK-04 | 无远端、无 CI | 所有验证只在本地；提交历史是唯一审计轨迹 | 中（回归只能靠自觉） | 每批必跑 `verify.ps1`；提交信息带 FR/ADR/T 编号；T-10 在触发条件满足时启动 | 中 |
| RISK-05 | 会话上下文丢失 | 新一轮会话重复提出已被否决的方案；交接记录缺失 | 中（返工） | `.ai/sessions/` 每轮必写；ADR 索引作为"已否决方案"清单 | 中 |
| RISK-06 | 无沙箱与资源上限 | 超大源码或深递归导入耗尽内存；`module.c` 递归加载无深度限制 | 低-中（本机工具） | `08-security-privacy.md` §3 登记；不要编译来源不明源码；T-08 评估上限 | 低 |
| RISK-07 | 运行数字腐烂 | `plan/status.md` 的用例数与其后提交不一致 | 低（误导） | 数字只在 status 维护且必须实测；`AGENTS.md` §9 规则 2 | 低 |
| RISK-08 | Windows 工具链环境脆弱 | `vcvars` 未识别 SDK（`INCLUDE` 缺 ucrt/um/shared）、`rc` 不在 PATH、仓库移动后 CMake 缓存失效、MSBuild 因重复键崩溃 | 中（构建失败，误判为代码问题） | `setup_env.ps1` 直接扫描文件系统补 SDK（不依赖 `reg.exe`）；`build.ps1` 改用 Ninja 绕开 MSBuild；`09-operations.md` §4 坑表 | 已缓解 |
| RISK-09 | 自举前端固定数组上限 | `matumc.mtm` 中 `tok_*` 65536、`loc_*` 512、`glob_*`/`fn_*` 256 等 13 组定长表 | 低（原「中」：超限曾**静默写穿**到相邻表，66000 个 `;` 会让产物少一个函数而退出码仍为 0） | **已缓解（TC-0016，2026-11-17）**：16 处写入点加容量检查，超限报 `error: too many … (limit N)` 并 exit 1，上限表登记在 `06-low-level-design.md` §1.2，`bootstrap/stage1_limit_*` 3 条用例锁住。**剩余**：上限是硬编码常量，不随输入规模增长 | 低 |
| RISK-10 | 未提交改动被覆盖 | **已解除**（2026-11-15T16:55）：积压的两批改动分三笔入库——`dac17c6`（T-05：`src/ir/`、`src/backend/x64_ir.*`、`src/codegen.c/h`、`src/main.c`、`CMakeLists.txt`、`tests/bootstrap/*`、`tests/scripts/*`）、`c37ace8`（TC-0004/0005/0006：`win_masm.c`、`test_runner.ps1`、`test.ps1`、`tests/limits/*`）、`a97cc2d`（文档与台账）。工作区现为干净 | 低（保留类目，防止再次堆积） | 动代码前先 `git status`；`AGENTS.md` §11 禁止覆盖未提交修改；一批改动跨会话没提交就该当风险处理 | 低 |
| RISK-11 | 门禁误伤导致 `--no-verify` | 提交被拒且原因不合理；有人使用 `--no-verify` | 中（门禁失效） | 门禁规则带 `--selftest`；报错文案给修法（`process/document-versioning.md` §5） | 中 |
| RISK-12 | `-Clean` 误删审计记录与提交门禁 | 执行 `.\build.ps1 -Clean` 后 `.ai/`、`.githooks/` 消失（未入库时不可恢复） | 高（审计轨迹与门禁同时失效） | **已缓解**：`-Clean` 改为白名单删除（`build/`、`tests/test_reports/`、`tests/_test_tmp/`、`docs/site/`），逐路径 `-LiteralPath` 并打印清单；`BUG-001` 记根因与验证 | 已缓解 |
| RISK-13 | 换机器后 Ninja 缺失，回退 VS 生成器触发 MSBuild 环境变量重复键崩溃 | 新机器上 `.\build.ps1` 报 `The C compiler identification is unknown` 且日志含 `MSB6001` / `https_proxy` | 中（构建不可用，且报错指向编译器） | `build.ps1` 回退时打印明确警告；`09-operations.md` §4 给出判定方法与装 Ninja 的建议；根治需清理宿主环境的大小写重复变量 | 中 |
| RISK-14 | 受限环境让验证只做了一半，却被当成"全绿" | 全量测试或自举在批量删除处中断（`SAFE_DELETE_BULK_CONFIRM_REQUIRED`）；后续步骤未执行，但日志看起来像失败而非"没跑" | 中（假阳性结论） | `plan/status.md` §5 显式列出"未验证面"；中断必须写进交接记录；用 `-NoClean`、`-Category`、分批跑规避 | 中 |
| RISK-15 | 编译/测试链路无超时，挂起被误当"还在跑" | `.\\test.ps1` 长时间无输出，`matumc` 进程 CPU 接近 0 但一直存活；`tests/_test_tmp` 里只有 `build.bat` 没有 `obj` | 中（假阴/假阳双向误判，浪费整段时间） | **已缓解**：`win_masm.c` 的 MASM 步骤（默认 60 s，`MATUM_MASM_TIMEOUT_MS`）与 `test_runner.ps1` 的用例运行（默认 60 s，`MATUM_RUN_TIMEOUT_SEC`）都有上限，超时判 `FAIL` + `[TIMEOUT]`；`PATH` 已备好 `ml64`/`link` 时不再 `call vcvars64.bat`（`BUG-009`） | 已缓解 |
| RISK-16 | 栈帧随语句数线性增长，深帧程序仍有上限 | 单函数语句数增加时 `.asm` 里的 `sub rsp, N` 随之线性增大（6000 条语句曾 ≈ 48 KB），程序会撞上默认 1 MB 栈上限，表现为 `0xC00000FD`（stack overflow） | 低（已关闭） | **已关闭（TC-0012，2026-11-16）**：临时值槽位改为按活跃区间复用。6000 条语句的 `main` 帧 48 032 B → **16 B**，10 006 条语句 80 048 B → **32 B**，`jsonc` 的 `parse_object` 1 368 B → 72 B。局部变量/参数/sret 仍全程存活，因此帧大小现在随「同时在用的变量数」而不是「语句数」增长——要撞 1 MB 得写出上万个别名互不重叠的局部变量。大帧探测分支（TC-0010）由新增的 `limits/test_big_frame_locals`（600 local → 4 832 B 帧）继续覆盖 | 低 |
| RISK-17 | 四层模型（ADR-0016）切片落地时破坏双前端一致性/固定点，或文档混淆现状态与目标态 | 任一 T-16 切片出现：自举前端 `matumc.mtm` 无法在可接受改动内支持新 Module/Namespace 语法；固定点连续两次失败；文档出现「四层已实现」而代码仍是 ADR-0005 模型；`::` 与 `.` 的限定名解析产生二义性 | 高（自举可信度崩塌 + I-07 文档失实） | ADR-0016 已在宪章 §3.3 / 术语表 §1.1 / HLD §2 / LLD §1 分写目标态与现状态；每个切片按 `process/change-control.md` 单独判级开卡、测试先行、固定点复验；`::` 分隔符须另开 L2 ADR 定案后方可动 lexer/parser。**当前为「目标态未实现」，触发信号出现即升级复审** | 中（目标态） |
| RISK-18 | 依赖获取被用户全局 git 配置挟持，同一 `matum.lock` 在不同机器取到不同源码 | `--fetch` 成功但复算摘要与锁不符；同一 lock 在两台机器上 `fetched=` 行的 `checksum=` 不同；`git config --get-all url.*.insteadOf` 非空；`core.autocrlf=true` 导致行尾变化 | 中（供应链完整性；目前无签名兜底） | **部分缓解（ADR-0020 D5）**：调用固定 `-c core.hooksPath= -c core.autocrlf=false -c advice.detachedHead=false`，只接受 `https://`，不做 `--depth=1`，不执行包内脚本；获取后**强制复算源树摘要与锁比对**，不匹配即拒绝——这是唯一兜底。**未缓解**：`url.*.insteadOf` 与代理/凭据助手仍生效，本仓不接管全局配置。触发即按 `08-security-privacy.md` §7 走事件响应并评估是否要求签名（另开 ADR） | 中 |
| RISK-19 | 本地 registry 镜像可被写入，求解结果受镜像内容影响 | `--resolve` 对同一 manifest + 同一 lock 在不同镜像内容下产出不同 `version`/`checksum`；registry 根下出现非 SemVer 形状目录或重复版本目录 | 中（无锁求解结果随环境漂移，可复现性受镜像治理影响） | 求解只读 registry 不写镜像（ADR-0042 D3）；候选枚举仅遍历 registry 根下指定包的子目录、过滤非 SemVer 形状目录并按目录名 UTF-8 字节序升序排序；`--resolve` 不写任何文件（含 matum.lock），锁命中时直接复用锁中 checksum 不重算。镜像自身的写入权限与内容治理属 registry 管理面，不在编译器内闭环 | 中 |
| RISK-20 | 无清单叶子绕过身份校验 | 依赖源码树缺少 matum.toml | 中 | ADR-0043 D1 兼容旧包；有清单时校验身份，缺清单时沿用 spec | 中 |
| RISK-21 | 跨层冲突依赖声明顺序 | 调整声明顺序后贪心选择不同版本或报冲突 | 中 | ADR-0043 D3 固定声明序 BFS，跨层冲突显式报错，不回溯 | 中 |
| RISK-22 | 无清单 `path:` / `git:` 叶子的 `name` 与 `source` 同形，锁里字段冗余 | 锁文件出现 `name` 与 `source` 完全相同的 `[[package]]` 块；后续出现要求 `name` 严格唯一且不带 scheme 的诉求 | 低（字段冗余不影响校验，但破坏 `name` 作为身份唯一标识的预期） | **复审（TC-0141，2026-12-25）**：ADR-0045 D2 明确这是身份缺位下的既定冗余，不发明伪 id；ADR-0046 D1–D3 用 `name → version → source` 跨字段一致性把合法叶子形态钉死（`local:<rel>` + `"-"` + 同名 source；`git:<url>` + `"-"` + `<name>#<40hex>`），`--verify-lock` 仍按 source 匹配。如需收紧须新 ADR（ADR-0045 复审触发条件 2 / ADR-0046 复审触发条件 2） | 低 |
| RISK-23 | `--frozen` 下源码缺失延迟到编译/获取阶段才报错 | `--frozen` 时锁条目存在但本地缓存（`git:`）或镜像目录（`registry:`）缺失，报错延迟到编译或 fetch 阶段才暴露 | 低-中（用户误以为 `--frozen` 可跳过 `--fetch`） | **复审（TC-0141，2026-12-25）**：ADR-0045 D6 锁只给 source 映射、不保证源码就位；`depverify_frozen` 已落地，缺锁条目报 `no lock entry for '<id>'`，缺源码沿用 C7 诊断定位；`06-low-level-design.md` §7 明示 `--frozen` 隐含「锁必须存在」且不求解、不获取，不可与 `--update-lock` / `--resolve` / `--fetch` 同用 | 低 |
| RISK-24 | `matum.lock` v1 合法值域扩展导致旧解析器互操作断裂 | 第三方工具或未升级的旧版 `matumc` 读取含 `local:<rel>` / `git:<url>` 叶子 `name`、`version = "-"` 的锁时报 `invalid package name` / `invalid package version` | 低-中（跨工具/跨版本读锁失败，但正式 Package 条目不受影响） | ADR-0046 保持 `version = 1` 且只扩展取值域，v1 正式包条目逐字节仍合法；写入与解析共用同一套取值域判定（C5），禁止写出读不回的锁；若第三方工具需读 v1 叶子条目，按 ADR-0046 复审触发条件 1 评估升 `version = 2` | 低 |
| RISK-25 | `src/main.c` 派生默认锁路径（`default_lock_path` 及其 `guard_default` / `default_lock` / `input_default` 分支）的溢出诊断分支无法在 Windows 运行验证 | 有人构造 ≥ 2038 字节的 `--manifest` 路径并期望命中 `lock file path is too long`，但 `manifest_parse` 先因 `MAX_PATH` 打不开清单文件；Linux 侧无对应用例 | 低（仅影响超长 manifest 路径输入，短路径行为未变；锁写入另有 `lockfile.c` 自身检长兜底） | **接受剩余风险（TC-0148，2026-12-25）**：`default_lock_path` 改为先算总长再写入、超限报 `lock file path is too long` 诊断；构造与 `--update-lock <2048>` 可运行验证同源（`main_check_len` / 2048 上限）；有 Linux 套件或长路径环境时补跑 | 低 |
| RISK-26 | 平台层（BUG-050 / TC-0150）若干检长分支无法在本机运行验证 | 有人构造触发下列分支并期望新诊断，却先失败在其他检查：(a) 包构建默认 exe 名超 2047 字节的 `--manifest <超长路径>` 先因清单打不开失败；(b) Windows 下 `platform_win.c` 目录遍历（`mkdir_p`/`copy_tree`/`remove_tree`/`list_dir`）超限分支受 `MAX_PATH` 无法创建 2048 字节真实目录；(c) `win_masm.c` 除临时工作目录外的 `-c`/对象/脚本路径超限分支同理；(d) `linux_asm.c` 的 `linker command line is too long` 与 `platform_linux.c` 目录拼接在本机无 Linux 运行环境 | 低（这些分支只在 2048 字节边界触发；可运行路径已由 TC-0150 的 2 条用例与既有套件覆盖） | **接受剩余风险（TC-0150，2026-12-25）**：分支均为「先算长度、超限拒绝/跳过」的防御逻辑，短路径行为不变；Windows 上 `default_exe` 派生与 MASM 临时工作目录超限 2 条用例已实跑；Linux 侧与 Windows 同构待有环境补跑 `tests/outpath`（含 `tc0150_*`）；触发即按 BUG 流程补用例 | 低 |
| RISK-27 | macOS hosted 目标（ADR-0054）实施跨越平台层、Darwin 运行时、Win32 垫片与双前端，切片期间出现「半成品被当成支持面」或波及 Windows/Linux 既有产物 | 文档/提交在 `MAC-07`、`MAC-10`、`MAC-11` 完成前宣称 macOS 已支持；Windows 抽样汇编哈希变化；Linux 平台层行为变化；`tools/bootstrap.py --mode l2` 固定点漂移；为换 macOS 绿灯新增 `skip` 或放宽断言 | 高（支持面失真 + 既有平台回归 + 自举固定点漂移） | **已立项管控（ADR-0054 / TC-0184，2026-12-27）**：全仓口径固定为「已立项、实施中、未落地前不得宣称可用」；按 `plan/macos-hosted-target-plan.md` 的 `MAC-01`～`MAC-14` 逐片开卡、先红后绿、禁止新增 skip；每片跑 `verify.py`（含 `--bootstrap`）并对照 Windows/Linux 抽样产物哈希；`check_docs.py` / `doc_version.py` 门禁 | 中 |
| RISK-28 | Darwin 运行时与工具链缺口使 macOS 执行类套件或包构建留下长尾失败：① `tatum-link` 在 Mach-O 输入含非空 `.bss` 时未把 zerofill 计入 `__DATA.vmsize`，`__LINKEDIT.vmaddr` 与 `__DATA` 重叠，内核以 SIGKILL（exit 137）拒绝加载产物；② Darwin raw `fork(2)` 返回 `ENOSYS(78)`、raw `posix_spawn(244)` 无法按 libc 签名成功，`CreateProcessA` 垫片无法用现有 raw syscall 实现；③ `SetEnvironmentVariableA` 等 Win32 垫片尚未在 Darwin 实现 | 任一 Mach-O 产物带 `.bss` 运行 exit 137 / `otool -l` 显示 `__LINKEDIT.vmaddr < __DATA.vmaddr + __DATA.vmsize`；`sys_exec/exec_and_io` 运行 exit=-11 或子进程断言失败；`matumc --manifest compiler/matum.toml` 报 `undefined symbol 'SetEnvironmentVariableA'`；有人用 `tatum-link` 链接含 `.bss` 的 `macho64` 目标后误判为 matum 代码生成缺陷 | 中（仅影响 macOS 侧运行/进程创建能力与 `sys_exec`、`compiler_pkg` 套件；不影响 Windows/Linux 产物） | **部分缓解（TC-0187，2026-12-27）**：① `backend_darwin` 的 `darwin_bss_section()` 暂把 BSS 并入 `.data`（`resb`/`resq` 文件内零填充）规避重叠，`HelloWorld`/执行类套件可运行；已按红线 11 向 `tatum/.ai/inbox/MATUM-TC0187-tatum-macho-bss-linkedit-overlap.md` 提交五段式交接单（含布局源码位置 `link_macho_out.c:408` 与复现样例），收到回执并复验后移除规避；② `CreateProcessA` 以失败桩占位（不伪造成功），`sys_exec/exec_and_io` 如实失败，归 `MAC-08` 补齐 Darwin 进程创建实现；③ Win32 垫片与 `SetEnvironmentVariableA` 归 `MAC-08`。 | 中 |

## 复审规则

1. **每批开始**：确认本批是否触发任何既有风险的信号。
2. **每阶段结束**：逐条复审等级与缓解措施，更新本文件并写交接记录。
3. 新增风险必须同时给出"触发信号"与"缓解"，否则不予登记。
4. 风险关闭时保留条目（标 `已关闭` 与关闭依据），不删除。
