---
card_id: TC-0200
title: BUG-083 第一类 L2 宿主缺口清零（Darwin 目录枚举/文件复制/进程管道垫片与宿主工具链路径）
level: L2
status: Done
owner: funnyddq
created: 2026-12-28
related_fr: [FR-13, FR-20, FR-30]
related_adr: [ADR-0054, ADR-0052, ADR-0040]
related_task: [TC-0194, TC-0196, TC-0199]
---

# TC-0200 BUG-083 第一类 L2 宿主缺口清零（27 条）

## 目标

在 **Windows / Linux 既有行为与测试断言逐字节不变** 的前提下，补齐 L2 自举前端（`compiler/src/`）在 macOS x86_64 宿主上的包管理/工具链能力，使 `BUG-083` 第一类 27 条失败全部转绿：

| 套件 | 失败数 | 实测主要根因 |
| --- | --- | --- |
| `checksum` | 4 | `FindFirstFileA` 在 Darwin 为 `-1` 桩 → 所有目录报 `cannot read directory` |
| `fetch` | 5 | 同上，`pkg_verify::checksum_tree` 失败 |
| `registry` | 8 | `CopyFileA` 为 0 桩（`failed to copy registry source`）+ `checksum_tree` |
| `git` | 7 | `CreatePipe` 为 0 桩 → `pf_run_capture` 返回 -1 → `git is not available` |
| `l2_tmp_isolation` | 3 | `--target=x64-freestanding`/`8086-rom` 时 `g_target_darwin=0` 导致 `\` 路径与 `cmd /c`；`--manifest` 模块输出写死 `.asm` 而非宿主 `.s` |

基线（`python3 tools/verify.py --bootstrap`，HEAD `77fb515`）：C11 全量 47 套件 **760 PASS / 0 FAIL**；L2 12 模块固定点 **OK**（Stage2==Stage3）；L2 编译器全量复验 **542 PASS / 60 FAIL**（602 例）→ `VERIFY FAILED`。本卡 5 套件单独基线：`python3 tools/test.py --compiler bootstrap/l2_s3/l2_stage3 -c checksum,fetch,git,registry,l2_tmp_isolation` → **17 PASS / 27 FAIL**（44 例；其中 `l2_tmp_isolation` 3 条失败已逐条采集 Expected/Actual，`checksum`/`fetch`/`git`/`registry` 已逐条采集CompileOutput）。

## 依据（原文引用）

- FR-20 验收标准：「Windows MASM 回归；`tests/freestanding/test_linux.py` 验证 Linux 普通目标、无宿主胶水 ELF64、确定性及 GCC C 调用方/被调方互操作；macOS 验收随 `MAC` 切片补齐（当前未实现）」；FR-20 正文：「macOS x86_64 hosted 目标已立项（ADR-0054，2026-12-27 接受：Tatum `macho64` + Darwin 运行时），按 `plan/macos-hosted-target-plan.md` 的 `MAC` 切片实施中，未落地前不宣称可用」。
- ADR-0054 决策 6：「`compiler/src/main.mtm` 与 `codegen_x64.mtm` 增加按宿主选择 Darwin 目标的分支；L2 12 模块固定点与 `tools/verify.py --bootstrap` 在 macOS 上必须全绿」；决策 7：「禁止新增 `skip`」。
- `.ai/bug-log.md` `BUG-083`：第一类「L2 包管理/工具链 Windows 路径与命令（`cmd`、反斜杠、`.exe`）27 条（checksum 4、fetch 5、git 7、registry 8、l2_tmp_isolation 3）」；用户 2026-12-28 裁定路线 A：保持 ADR-0054 决策 6 与 `verify.py` 门禁不变，另开 L2/L3 清零卡逐条修复。
- `docs/process/task-card.md` §1：五要素方案；`AGENTS.md` §4 L2 自举前端护栏：写入全局状态的字节切片必须值拷贝、改动 `compiler/src/*.mtm` 后收口必跑 `python tools/verify.py --bootstrap`。
- `TC-0194` 否决方案 F 明确「实现 Darwin `FindFirstFileA/FindNextFileA`（opendir/readdir）」当时面大且仅为清理目录，故本卡在 BUG-083 清零阶段重新承担该实现。

## 变更级别与理由

**L2（不需要新 ADR）**：跨 `compiler/src/` 多文件实现，涉及 L2 Darwin Win32 垫片的能力补齐与驱动路径规则；属「修 bug（行为符合既有定义）」——`checksum`/`fetch`/`git`/`registry`/`l2_tmp_isolation` 的期望输出与判定强度全部由既有 C11 前端与 `ADR-0019 D3` 定义，本卡只让 L2 对齐，不改语言行为、不改 IR/Backend 契约、不改 CLI 语义、不改门禁判定、不新增依赖、不新增目标平台，故按 `docs/process/change-control.md` §2/§3 与 `docs/adr/README.md` §1 无需新 ADR。关联已 Accepted 的 `ADR-0054` / `ADR-0052` / `ADR-0040`。

## 加载的上下文

- [x] `AGENTS.md`、`docs/process/task-card.md`、`docs/process/change-control.md`、`docs/process/definition-of-ready.md`、`docs/process/tdd-policy.md`
- [x] `docs/03-requirements.md` FR-13/FR-20/FR-30、`docs/07-traceability.md`、`docs/adr/0054-macos-x86-64-hosted-target.md`
- [x] `.ai/bug-log.md` `BUG-083`、`.ai/task-cards/TC-0194*.md`、`.ai/task-cards/TC-0199*.md`、`docs/plan/macos-hosted-target-plan.md`
- [x] `compiler/src/codegen_x64.mtm`（`emit_darwin_win64_shims` 13000-13470）、`compiler/src/main.mtm`（`g_target_darwin`/`path_sep_byte`/`cleanup_tmp_work_dir`/`assemble_freestanding_one`/mode 2）、`compiler/src/pkg_verify.mtm` 370-425、`compiler/src/pkg_fetch.mtm` 175-245/357-440/441-465、`compiler/src/backend_8086.mtm` 1635-1665
- [x] `src/checksum.c`、`src/platform/macos/macos_asm.c`、`tests/checksum/test.py`、`tests/fetch/test.py`、`tests/git/test.py`、`tests/registry/test.py`、`tests/l2_tmp_isolation/test.py`（只读参照）
- [x] macOS SDK `spawn.h`（`posix_spawn_file_actions_t` 为 `void *`）

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`（Darwin 垫片：目录枚举、文件复制、进程管道与 file_actions）
- `compiler/src/main.mtm`（宿主探测全局化、路径分隔符、宿主汇编扩展名、freestanding/8086-rom 宿主命令）
- `compiler/src/backend_8086.mtm`（`b86_run_nasm` 宿主无 `cmd /c` 分支）
- `docs/plan/status.md`、`docs/07-traceability.md`（如文档同步，各 +0.1）
- `.ai/bug-log.md`（`BUG-083` 第一类 27 条逐条转绿记录，卡未全清仍保持 `Open`）
- `.ai/task-cards/TC-0200-bug083-l2-darwin-host-shims-and-paths.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-12.md`、`.ai/sessions/INDEX.md`
- `docs/site/`（生成物）

## 明确禁止

- 不改 `src/**`（C11 编译器与平台层）、不改 `tests/**`、不改 `tools/**`、不改 `compiler/matum.toml`、不改兄弟仓 `tatum`（只读；缺口按红线 11 走交接单）。
- 不新增 `skip`、不删用例、不放宽断言、不改 `verify.py` 门禁、不改 `ADR-0054` 决策 6、不按进程名杀进程。
- 不改 Windows / Linux 既有分支字面命令与路径（`cmd /c`、`\`、`.asm`、Win32 `FindFirstFileA` 调用）；所有 Darwin 能力走新增垫片实现与 `g_host_darwin` 新分支。
- 不触碰 `BUG-083` 第二类（Win64 MASM 模型 27 条）、第三类（垫片/IR 5 条）、第四类（内联汇编 1 条）；不顺手修 `BUG-077`/`BUG-080`。
- 未获用户明确授权不执行 `git add`/`git commit`/`git push`。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**
   - `compiler/src/codegen_x64.mtm`：在 `emit_darwin_win64_shims` 中把 `FindFirstFileA`/`FindNextFileA`/`FindClose`、`CopyFileA`、`CreatePipe` 从空桩替换为 POSIX 实现；`CreateProcessA` 在 `si` 含 `STARTF_USESTDHANDLES` 时经 `_posix_spawn_file_actions_{init,adddup2,addclose,destroy}` 连接管道；补 `extern _opendir/_readdir/_lstat/_closedir/_pipe/_posix_spawn_file_actions_*` 声明与 `.data` 中有限句柄槽。
   - `compiler/src/main.mtm`：新增 `g_host_darwin` 并在参数解析后由 `host_is_darwin()` 无条件赋值；`path_sep_byte()` 按宿主而非目标选择 `/`；`assemble_freestanding_one` 增 Darwin 分支（`tatum --syntax=tatum -f <fmt>`，对齐 `macos_assemble_freestanding`）；mode 2 模块 `.asm` 输出按宿主改为 `.s`；`cleanup_tmp_work_dir` 的 Darwin 已知名清理与宿主扩展名一致。
   - `compiler/src/backend_8086.mtm`：`b86_run_nasm` 增 `g_host_darwin` 分支，去掉 `cmd /c ""` 前缀直接调用 `nasm -f bin -o "<bin>" "<asm>"`。
   - 文档/交接：`docs/plan/status.md`、`docs/07-traceability.md`、`.ai/bug-log.md`、本卡与 `SESSION-20261228-12.md`，重建索引与站点。

2. **技术取向**
   - **单一 ABI 桥接层**：L2 上层（`pkg_verify.mtm`/`pkg_fetch.mtm`/`pkg_meta.mtm`）继续调用 Win32 表面符号不改；Darwin 垫片把 Win32 语义映射到 libSystem/POSIX，与 C11 `backend_darwin` 同宿主口径（`ADR-0054` 决策 6 的双前端一致）。
   - `WIN32_FIND_DATAA` 按 320 字节布局：`dwFileAttributes` 偏移 0（`0x10` 目录、`0x400` 符号链接、`0x80` 普通文件）、`cFileName` 偏移 44（260 字节）；`FindFirstFileA` 去掉模式尾部 `/*` 或 `\*` 后 `opendir`，以 `.data` 中固定 16 槽保存 `DIR*`（句柄从 1 起），`FindNextFileA` 用 `readdir` + `lstat`（macOS `stat64` 系统调用 `0x2000152`，`st_mode` 偏移 4，`0xA000`=S_IFLNK、`0x4000`=S_IFDIR）逐项填充，`FindClose` 调 `closedir` 清槽；不跟随符号链接，保证 `checksum/symlink` 与 `ADR-0019 D3` 一致。
   - `CopyFileA(rcx=src, rdx=dst, r8d=failIfExists)` 用 `open(5)`/`read(3)`/`write(4)`/`close(6)` 分块拷贝（4096 字节栈缓冲，`O_RDONLY=0`、`O_WRONLY|O_CREAT|O_TRUNC=0x601`，`failIfExists` 时 `O_EXCL=0x800`），成功返回 1、失败写 `__mtm_last_error` 并返回 0。
   - `CreatePipe(rcx=phRead, rdx=phWrite, ...)` 用 Darwin `pipe(42)` 返回的两个 fd 直接作为 `usize` 句柄；`CreateProcessA` 从 `si+60` 判 `0x100`（`STARTF_USESTDHANDLES`），从 `si+80/88/96` 取 stdin/stdout/stderr 句柄，`posix_spawn_file_actions_t` 为 `void *`（SDK `spawn.h`），经 `adddup2` 连接到 0/1/2、再 `addclose` 关闭多余读端后 `_posix_spawn`；`pf_run_capture` 既有 `ReadFile`/`CloseHandle`/`WaitForSingleObject` 因句柄即 fd 直接复用。
   - 宿主判定 `g_host_darwin` 与 `--target=` 解耦：显式 `--target=x64-freestanding`/`8086-rom` 时仍按宿主选择路径分隔符与无 `cmd /c` 命令，Windows/Linux 宿主 `g_host_darwin=0` 分支字面不变。

3. **兼容性与影响面**
   - Windows/Linux：`g_host_darwin=0`，`path_sep_byte()` 返回 `\`，`assemble_freestanding_one`/`b86_run_nasm`/module `.asm` 分支与既有逐字节一致；Darwin 垫片代码仅在 `g_darwin_x64 != 0` 时发射，不进入 COFF64/ELF64 产物。需 Windows `python tools/verify.py --bootstrap` 复核（登记未验证面）。
   - macOS：C11 全量 760/0 预期不变；L2 固定点由 `bootstrap.py` 动态计算 `stage2 == stage3`（无硬编码哈希），改 `compiler/src/*.mtm` 后须重跑 `--bootstrap` 确认固定点；L2 全量复验目标由 542/60 → **569/33**（本卡 27 条全转绿、其余 33 条属 BUG-083 第二～四类，不新增失败）。
   - `FR-20` 口径仍为「实施中，未落地前不宣称可用」；`BUG-083` 保持 `Open` 直到 60 条清零与 `--bootstrap` 达 `VERIFY OK`。

4. **被否决方案与理由**
   - **否决 A：在 `tools/test.py` 或 `tests/*/test.py` 对 L2 的 27 条失败加 skip / 改期望。** 直接违反 `AGENTS.md` 红线 2、ADR-0054 决策 7 与用户路线 A 裁定。
   - **否决 B：在 L2 改用 `popen`/`/bin/sh` 管道重定向实现 `pf_run_capture`。** 需改 `compiler/src/pkg_fetch.mtm` 调用协议并引入新中间层，破坏 Win32 表面一致性与双前端对齐；按既有 `si` 结构补 `_posix_spawn_file_actions` 改动面更小。
   - **否决 C：把 L2 目录枚举改为编译期生成文件清单再传给 `checksum_tree`。** 绕开 `FindFirstFileA` 语义，无法覆盖 `fetch`/`registry` 的递归复制与删除树，且 `checksum/symlink` 负例无法保真。
   - **否决 D：把 Darwin `FindFirstFileA` 实现为调用 `find`/`ls` 子进程。** 引入外部命令依赖与路径转义风险，且递归遍历中 fork 开销大；直接 `opendir`/`readdir`/`lstat` 与 C11 `platform_list_dir` 同语义。

5. **验证方式与期望值来源**
   - 红阶段（已实测，基线）：`python3 tools/test.py --compiler bootstrap/l2_s3/l2_stage3 -c checksum,fetch,git,registry,l2_tmp_isolation` → **17 PASS / 27 FAIL**；`python3 tools/verify.py --bootstrap` → `VERIFY FAILED`（542/60）。
   - 绿阶段：实现后重跑上述 5 套件 → **44/44**（对应 27 条逐条转绿，期望值来自 `tests/checksum/test.py`、`tests/fetch/test.py`、`tests/git/test.py`、`tests/registry/test.py`、`tests/l2_tmp_isolation/test.py` 与 `ADR-0019 D3`，一字不改）；随后 `python3 tools/verify.py --bootstrap` → C11 全量 0 FAIL、L2 固定点 OK、L2 全量复验 **569 PASS / 33 FAIL**（仅余 BUG-083 第二～四类，不新增失败，仍如实输出 `VERIFY FAILED` 直至 60 条清零）；`python3 tools/check_docs.py`、`python3 tools/doc_version.py --check` 双绿。
   - 确定性：两次 `python3 tools/bootstrap.py --mode l2` 的最终 Mach-O SHA-256 一致。

## 测试计划（先于实现填写）

- 新增 / 修改的用例：**无**（既有 5 套件 27 条失败用例即为本卡契约，不改任何测试文件）。
- 红阶段命令与预期失败：`python3 tools/test.py --compiler bootstrap/l2_s3/l2_stage3 -c checksum,fetch,git,registry,l2_tmp_isolation` → 17 PASS / 27 FAIL（已实测，逐条 Expected/Actual 见卡内基线记录与 `BUG-083`）。

## 验收

- [x] 红阶段基线已记录（命令 + 17 PASS / 27 FAIL）
- [x] 绿阶段：5 套件 44/44；`python3 tools/verify.py --bootstrap` 的 C11 0 FAIL + L2 固定点 OK + L2 复验 **587/15**（较方案预期 569/33 多转绿 26 条，无新增失败；余 15 条属 BUG-083 第二～四类）
- [x] `python3 tools/check_docs.py` 与 `python3 tools/doc_version.py --check` 双绿；`gen_ai_index.py` 与 `gen_docs_site.py` 已重建
- [x] 受控文档已 `--bump` 且本卡只升一轮；`BUG-083` 第一类 27 条已标转绿（汇总仍 `Open`）
- [x] 提示音：attention（本卡 27 条清零，但 MAC-14 终态 `VERIFY OK` 仍待其余 15 条）
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [ ] `docs/plan/status.md`（+0.1，TC-0200 实测快照）
- [ ] `docs/07-traceability.md`（+0.1，FR-20/NFR-03 补 TC-0200 映射）
- [ ] `.ai/bug-log.md`（`BUG-083` 第一类 27 条逐条转绿）
- [ ] `.ai/sessions/SESSION-20261228-12.md` 与两个 `INDEX.md`

## 实际改动 / 偏离项（完成后填写）

- **改动量**：`compiler/src/codegen_x64.mtm`（+519/-15）、`compiler/src/main.mtm`（+44/-13）、`compiler/src/backend_8086.mtm`（+17/-0），合计 +580/-28；未改 `src/**`、`tests/**`、`tools/**`、`compiler/matum.toml`；未新增任何 skip。
- **实现要点**：`emit_darwin_win64_shims` 以 `opendir`/`readdir`/`lstat(0x2000152)` 实现 `FindFirstFileA`/`FindNextFileA`/`FindClose`（16 槽 `DIR*`、不跟随符号链接）、`open/read/write/close` 实现 `CopyFileA`、`pipe(42)` 实现 `CreatePipe`（fd 即句柄）、`_posix_spawn_file_actions_*` 实现 `CreateProcessA` 的 `STARTF_USESTDHANDLES` 与 `addchdir_np`；`main.mtm` 新增 `g_host_darwin` 并按宿主选择路径分隔符/汇编后缀 `.s`/freestanding 命令；`backend_8086.mtm` 的 `b86_run_nasm` 去 `cmd /c`。
- **偏离项（测试数据优于方案预期）**：方案预估 5 套件转绿后全量复验 569/33；实测 **587/15**（净转绿 45 条）——`g_host_darwin` 解耦与 `.s` 后缀收敛同时修复了 `abi` 8、`extern_let` 6、`freestanding` 2、`multimod` 1、`rom8086` 9，无新增失败。余 15 条归 `BUG-083` 第二～四类，另卡处理。
- **验证证据（macOS 2026-12-28）**：5 套件 17/27 → **44/0**；`bootstrap.py --mode l2` 两次固定点 SHA-256 `ECE685C1285BE053B6DC4A6EE54856796AE70BF81E3E19B1D26AEBE87B9AADFB`；`verify.py --bootstrap` C11 760/0、L2 固定点 OK、L2 复验 587/15；`check_docs.py` 0 error、`doc_version.py --check` 0 error。详见 `SESSION-20261228-12.md`。
