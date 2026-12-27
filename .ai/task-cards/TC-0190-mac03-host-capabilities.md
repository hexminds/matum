---
card_id: TC-0190
title: MAC-03 测试宿主能力查询层与 meta.json 约定
level: L2
status: Done
owner: funnyddq
created: 2026-12-28
related_fr: [FR-20, FR-21, NFR-03]
related_adr: [ADR-0054]
related_task: [TC-0184]
---

# TC-0190 MAC-03 测试宿主能力查询层与 meta.json 约定

## 目标

按 `docs/plan/macos-hosted-target-plan.md` 的 `MAC-03` 切片，在 `tests/scripts/test_runner.py` 增加宿主能力查询入口（`detect_host_caps()` / `get_host_caps()`）与按宿主语法渲染汇编断言的纯函数助手，并在 `tools/test.py` 实现套件 `meta.json` 的 `host_caps` 覆写约定（经 `MATUM_HOST_CAPS` 环境变量下发给子进程）。本卡只做能力探测与参数传递，不改任何既有断言、不改测试用例期望值、不改编译器实现。

> 授权依据：用户 2026-12-28 指令「继续」；`ADR-0054` 已 `Accepted`；`TC-0189`（MAC-09）已提交 `f324672`，按计划顺序进入 P1 切片 `MAC-03`。

## 依据（原文引用）

- `docs/plan/macos-hosted-target-plan.md` §4 表 `MAC-03`：「`tests/scripts/test_runner.py`（宿主能力查询）、套件 `meta.json` 约定」；验收判据：「宿主能力字段可被套件查询；Windows 全量结果与改前逐条一致；macOS 侧参数不再硬编码 `.exe`/`win64`」。
- 同文件 §3.3：「测试夹具引入宿主能力描述（`tests/scripts/` 下统一入口）：`host_os`、`object_format`、`asm_syntax`、`obj_ext`、`exe_ext`、入口符号、Bochs 配置方言。各套件按宿主选择参数与断言，Windows 分支原样保留。」
- 同文件 §5 P1：「**MAC-03** 只做宿主能力探测与参数传递，不改任何断言；Windows 行为零变化。」
- `docs/adr/0054-macos-x86-64-hosted-target.md` 决策 7：「测试运行器/夹具引入宿主能力描述（`host_os`、`object_format`、`asm_syntax`、`obj_ext`、`exe_ext`、入口符号、Bochs 配置方言），断言按宿主选目标格式但保持原判定强度；禁止新增 `skip`」。
- 现状事实（2026-12-28 读码）：`tests/scripts/test_runner.py` 已有 `EXE_EXT = ".exe" if os.name == "nt" else ""`，无宿主能力表；`tools/test.py` 的 `read_meta()` 只读 `name`/`description`/`order` 供报告使用；各套件只用 `sys.platform`/`os.name` 做零散判断。

## 变更级别与理由

**L2**：跨 `tests/scripts/`、`tools/` 与 `docs/process/`，新增测试基础设施契约（宿主能力字段与 `meta.json` 覆写约定），影响全部 47 个套件的运行环境变量；不改语言语义、IR 契约、CLI 契约、不变量与既有断言。

## 加载的上下文

- [x] `AGENTS.md`、`docs/01-charter.md`
- [x] `docs/adr/0054-macos-x86-64-hosted-target.md`
- [x] `docs/plan/macos-hosted-target-plan.md` §2、§3.3、§4、§5
- [x] `tests/scripts/test_runner.py`、`tools/test.py`、`tests/outpath/test.py`（`EXE_EXT`/后缀先例）
- [x] `docs/process/dev-test-playbook.md`、`.ai/handoff-practices.md`、`docs/plan/status.md` §2.1

## 允许改动的文件（白名单）

- `tests/scripts/test_runner.py`
- `tools/test.py`
- `docs/process/dev-test-playbook.md`（宿主能力与 `meta.json` 约定章节，升 `0.4→0.5`）
- `docs/plan/status.md`（实测与未验证面）
- `.ai/task-cards/TC-0190-mac03-host-capabilities.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-02.md`、`.ai/sessions/INDEX.md`
- `.ai/bug-log.md`（若发现不一致）
- `docs/site/`（仅 `tools/gen_docs_site.py` 生成物）

## 明确禁止

- 不改 `src/**`、`compiler/**`、`src/platform/**`、`CMakeLists.txt`。
- 不改 `tests/<cat>/**` 任何套件脚本与夹具（本卡只提供能力查询，套件迁移归 `TC-0191`/`TC-0192`）。
- 不删除/弱化/跳过任何既有断言，不新增 `skip`。
- 不触碰兄弟仓 `tatum`/`atalanta`。
- 未获授权不执行 `git add` / `git commit` / `git push`。
- 不在文档里写会过期的运行数字到受控设计文档（运行快照只写 `status.md` 与会话记录）。

## 设计方案（五要素）

1. **改动点与文件**
   - `tests/scripts/test_runner.py`：
     - `HOST_CAPS_ENV = "MATUM_HOST_CAPS"`。
     - `detect_host_caps()`：按 `sys.platform` 返回宿主能力字典，字段固定为：`host_os`（`windows`/`darwin`/`linux`）、`object_format`（`coff64`/`macho64`/`elf64`）、`asm_syntax`（`masm`/`tatum`）、`obj_ext`（`.obj`/`.o`）、`asm_ext`（`.asm`/`.s`）、`exe_ext`（`.exe`/``）、`default_abi`（`win64`/`sysv64`）、`arg_regs_int`（Win64 `rcx,rdx,r8,r9`；SysV `rdi,rsi,rdx,rcx,r8,r9`）、`entry_symbol`（`matum_start`/`_start`）、`path_list_sep`（`;`/`:`）、`shell_argv`（`["cmd","/c"]`/`["/bin/sh","-c"]`）。Windows 分支的取值与既有硬编码逐项一致（如 `EXE_EXT == ".exe"`、MASM、COFF64、Win64）。
     - `get_host_caps()`：若 `MATUM_HOST_CAPS` 为 JSON 对象则以其值覆写 `detect_host_caps()` 的同名字段（只接受能力表内字段，忽略未知键），否则直接探测；保证返回新字典，不共享可变状态。
     - 汇编文本断言助手（只做语法匹配，不改变任何断言判定强度）：`asm_has_public(asm, sym)`（`PUBLIC sym` / `global sym` / `matum_public(sym)` 三者等价形态）、`asm_has_extern(asm, sym)`（`EXTERN sym:` / `extern sym`）、`asm_has_extern_fn(asm, sym)`（`EXTERN sym:PROC` / `extern sym`）、`asm_func_label(asm, sym)`（`sym PROC` / `sym:`）、`asm_func_body(asm, name)`（MASM `sym PROC..ENDP`；Tatum `sym:` 起至空行；两者都先试 `name` 再试 `matum_fn_name`）、`asm_mem(size, addr)`（MASM `qword ptr [rbp + 16]` / Tatum `qword [rbp + 16]`）。
     - `EXE_EXT` 改为由 `detect_host_caps()["exe_ext"]` 推导（取值不变）。
   - `tools/test.py`：`sys.path` 引入 `tests/scripts`，导入 `test_runner`；`run_suite()` 依据该套件 `meta.json` 的可选 `"host_caps": { ... }` 覆写基础能力表，并把最终 JSON 写入子进程环境变量 `MATUM_HOST_CAPS`。未声明 `host_caps` 的套件只拿到宿主检测值；`"host_caps"` 不是对象时忽略（与 `read_meta()` 既有容错一致）。报告/入口参数不变。
   - `docs/process/dev-test-playbook.md`：新增「宿主能力与套件 `meta.json` 覆写约定」小节（字段表、`MATUM_HOST_CAPS`、`meta.json` 示例、助手函数语义、Windows 取值保持不变）。
   - `docs/plan/status.md`：§1 记录本卡实测；§2 登记 Windows/Linux 未在本机实跑。

2. **技术取向**：能力表集中在 `test_runner.py`（计划点名的统一入口），以纯字典 + 纯函数暴露，子进程通过环境变量获取经 `meta.json` 覆写后的最终值；套件既可 `import test_runner as tr` 直接查询，也可自行解析环境变量。助手一律「按宿主语法返回等价形态」，不改变原断言的判定内容与强度，迁移留给 `MAC-04`。不引入新依赖。

3. **兼容性与影响面**：
   - 不变：`detect_host_caps()` 在 Windows 上的每个字段等于改造前硬编码（`.exe`/`.obj`/`.asm`/MASM/COFF64/Win64/`matum_start`/`;`），Linux 为 ELF64/Tatum/SysV/`_start`/`:`；既有 47 套件在未迁移前继续使用各自代码，行为不变；`tools/test.py` 命令行、并发调度、报告结构不变。
   - 改变：套件子进程新增 `MATUM_HOST_CAPS` 环境变量；读取 `meta.json` 时多解析可选 `host_caps` 字段。
   - 未验证面：本机仅 macOS（Darwin）；Windows/Linux 宿主上的 `detect_host_caps()` 返回值与全量结果逐条一致只能由代码审查 + 合成平台表核对，待对应宿主复验（`status.md` §2 登记）。
   - 风险：覆写键若拼错会被忽略（只接受能力表内键），文档写明字段表降低误用；无运行时副作用。

4. **被否决方案与理由**
   - **否决 B：把能力表放进每个套件各自探测（`sys.platform` 判断散落）。** 与计划「`tests/scripts/` 下统一入口」冲突，且 47 个套件重复实现、无法经 `meta.json` 单点覆写。
   - **否决 C：只提供模块常量（`ASM_SYNTAX = ...`），不提供环境覆写与 `meta.json` 约定。** 无法在单个套件上钉死目标方言（`meta.json` 覆写是计划明确要求的约定），也不便于跨宿主合成验证。
   - **否决 D：本卡一并改写 `abi`/`freestanding`/`extern_let` 等套件断言。** 属 `MAC-04` 范围，且本卡验收明确「只做能力探测与参数传递，不改任何断言」；混做无法独立审计红→绿证据。
   - **否决 E：把能力表做成独立 `host_caps.py` 而不暴露于 `test_runner.py`。** 计划点名的入口是 `test_runner.py`；套件已普遍 `import test_runner as tr`，独立模块会让 47 个套件多一次导入路径约定。

5. **验证方式与期望值来源**
   - 红阶段（改前）：`python3 -c "import sys; sys.path.insert(0,'tests/scripts'); import test_runner as tr; print(hasattr(tr,'get_host_caps'), hasattr(tr,'detect_host_caps'))"` 期望输出 `False False`；`grep -c 'MATUM_HOST_CAPS' tests/scripts/test_runner.py tools/test.py` 期望 `0`。
   - 绿阶段（改后）：
     - 同一命令输出 `True True`；`get_host_caps()` 在本机返回 `host_os=darwin, object_format=macho64, asm_syntax=tatum, obj_ext=.o, asm_ext=.s, exe_ext=, default_abi=sysv64, entry_symbol=_start, path_list_sep=:, shell_argv=['/bin/sh','-c']`。
     - 合成平台表核对：`detect_host_caps("win32")` / `detect_host_caps("linux")` 的字段与改造前硬编码逐项一致（Windows：`coff64/masm/.obj/.asm/.exe/win64/rcx,rdx,r8,r9/matum_start/;`；Linux：`elf64/tatum/.o/.s//sysv64/_start/:`）。
     - 助手函数对两份真实 `-S` 输出（Tatum 形态取自本机 `HelloWorld.mtm`；MASM 形态用固定字符串样本）返回期望布尔/子串。
     - `MATUM_HOST_CAPS='{"host_os":"linux","asm_syntax":"tatum"}'` 下 `get_host_caps()` 覆写生效，非法 JSON 回退到探测值；未知键被忽略。
     - `python3 tools/test.py --compiler build/debug/matumc -c basics,outpath` 全绿（套件行为不回归）；最终全量口径见 `status.md`。
     - 文档门禁：`python3 tools/verify.py --docs-only`（本卡改动含代码，改用五项独立门禁并记录原文）或收口时 `python3 tools/verify.py`。

## 测试计划（先于实现填写）

- **豁免新增套件用例的理由**：本卡是测试基础设施（能力表与传递约定），不产生新的语言行为；以「红→绿命令 + 合成平台矩阵 + 既有套件回归」作为可判定验收，并在 `status.md` 写明未在真实 Windows/Linux 宿主实跑的未验证面（按 `AGENTS.md` §5 例外条款）。
- 红命令：见「验证方式」5 第一条。
- 绿命令：见「验证方式」5 第二至六条。
- 不可本机验证：Windows/Linux 宿主的全量逐条结果一致（无对应宿主，代码审查 + 合成表核对，登记未验证面）。

## 验收

- [x] 红阶段证据记录
- [x] `test_runner.py` 提供 `detect_host_caps`/`get_host_caps` 与汇编断言助手
- [x] `tools/test.py` 支持 `meta.json` `host_caps` 覆写并经 `MATUM_HOST_CAPS` 下发
- [x] Windows/Linux 合成能力表与改造前硬编码逐项一致
- [x] 既有套件回归通过（口径见 `status.md`）
- [x] 文档同步（playbook 升版、status、本卡、会话、索引）

## 需要同步的文档

- [x] `docs/process/dev-test-playbook.md`（0.4→0.5）
- [x] `docs/plan/status.md`
- [x] `.ai/task-cards/TC-0190-mac03-host-capabilities.md`、`.ai/task-cards/INDEX.md`
- [x] `.ai/sessions/SESSION-20261228-02.md`、`.ai/sessions/INDEX.md`
- [x] `docs/site/`

## 实际改动 / 偏离项（完成后填写）

- `tests/scripts/test_runner.py`：新增 `HOST_CAPS_ENV`/`HOST_CAPS_FIELDS`、`detect_host_caps(platform_name=None)`、`apply_host_caps_override`、`get_host_caps`、6 个汇编断言助手（`asm_has_public`/`asm_has_extern`/`asm_has_extern_fn`/`asm_func_label`/`asm_func_body`/`asm_mem`）；`EXE_EXT` 改由能力表派生（值不变）。字段表中 `bochs_config_dialect` 预留为 `null`，运行时 Bochs 探测由 `TC-0191` 的 `tests/scripts/bochs_caps.py` 提供（未改字段表语义）。
- `tools/test.py`：`prepare_env` 写 `MATUM_HOST_CAPS`；`run_suite()` 读 `meta.json` 的 `host_caps` 对象覆写后重写该环境变量；其余调度/报告逻辑未改。
- 文档：`docs/process/dev-test-playbook.md` 0.4→0.5 新增 §5.4；`docs/plan/status.md` 0.176→0.177（与 `TC-0191` 同批收口）；本会话 `SESSION-20261228-02.md`。
- 偏离项：无（白名单内）。红/绿与回归实测见 `SESSION-20261228-02.md`；全量口径见 `status.md` §2.1（收口后 46 套件 699 PASS / 51 FAIL，全部剩余失败归 `MAC-04`/`MAC-10`/`MAC-11`）。
