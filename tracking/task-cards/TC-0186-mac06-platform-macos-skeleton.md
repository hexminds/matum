---
card_id: TC-0186
title: MAC-06 macOS 平台层骨架与 CMake APPLE 分支
level: L2
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-20, FR-21, NFR-03]
related_adr: [ADR-0054]
related_task: [TC-0184]
---

# TC-0186 MAC-06 macOS 平台层骨架与 CMake APPLE 分支

## 目标

按 `docs/plan/macos-hosted-target-plan.md` 的 `MAC-06` 切片，在 `src/platform/macos/` 落位 Darwin 平台层（`platform_macos.c`、`macos_asm.c`、`macos_asm.h`），实现 `src/platform/platform.h` 全部契约，并在 `CMakeLists.txt` 增加 `elseif(APPLE)` 分支，使 macOS 主机不再编译 Linux 平台层，而是用 Tatum `macho64` + `tatum-link` 生成 Mach-O（当前仅骨架，运行时与代码生成由 `MAC-07` 承接）。

> 授权依据：用户 2026-12-27 指令「提交，tatum 已经在做 mac 适配了。你专心做本仓的事情」——`TC-0184`/`TC-0185` 已提交为 `dca56e3`；本卡按计划推进本仓实现，`ADR-0054` 已 `Accepted`。

## 依据（原文引用）

- `docs/plan/macos-hosted-target-plan.md` §4 表 `MAC-06`：「`src/platform/macos/{platform_macos.c,macos_asm.c,macos_asm.h}` 骨架、`CMakeLists.txt` `APPLE` 分支、`tools/build.py` 产物路径」；验收判据：「macOS 构建产出 `build/debug/matumc`（Mach-O）；`platform_*` 全部符号链接通过；`--help` 可用；Windows/Linux 构建不回归；已定稿 Mach-O 符号前缀/入口/链接参数」。
- `docs/adr/0054-macos-x86-64-hosted-target.md` 决策 2：「汇编用 `tatum --syntax=tatum`，目标格式 `macho64`；链接用 `tatum-link`，入口沿用 `_start` 约定；可执行文件无扩展名；中间对象沿用构建私有临时目录并在任意退出路径清理（`ADR-0052`）」；决策 3：「新增 `src/platform/macos/...` 实现 `platform.h` 全部契约；`CMakeLists.txt` 增加 `elseif(APPLE)` 分支，Linux 路径保持不变」。
- `docs/adr/0054` 决策 4：`platform_codegen_target()` 与 `platform_stdio_file()` 的 Darwin 取值属 `MAC-07`（代码生成与运行时），本卡可先用临时桥接。
- `src/platform/platform.h`：`platform.h` 全部函数清单（汇编链接、`platform_build_from_asm`、默认产物名、`CodegenTarget`、路径/文件系统/进程原语）。
- 本机探针（2026-12-27，`MAC-02` 前后）：`tatum --syntax=tatum -f macho64 -o t.o t.s` + `tatum-link -e _start -o t t.o` 产出的 Mach-O 可直接运行；Tatum 不自动加下划线前缀，入口符号以源码中 `_start` 字面为准。
- 红线 11：`tatum` / `tatum-link` 兄弟仓只读，本卡不改动。

## 变更级别与理由

**L2**：新增平台层实现与构建分支，跨 `src/platform/`、`CMakeLists.txt`，影响 macOS 宿主的产物格式与工具链调用；`ADR-0054`（Accepted）为授权记录。不改语言语法、AST/IR 契约、不变量与既有 Windows/Linux 平台实现。

## 加载的上下文

- [x] `AGENTS.md`、`docs/01-charter.md` §5、§8
- [x] `docs/adr/0054-macos-x86-64-hosted-target.md`
- [x] `docs/plan/macos-hosted-target-plan.md` §2、§3、§4
- [x] `src/platform/platform.h`、`src/platform/linux/{platform_linux.c,linux_asm.c,linux_asm.h}`、`src/platform/windows/platform_win.c`
- [x] `CMakeLists.txt`、`tools/build.py`、`tools/env_config.py`
- [x] `docs/plan/status.md` §2.1

## 允许改动的文件（白名单）

- `src/platform/macos/platform_macos.c`（新增）
- `src/platform/macos/macos_asm.c`（新增）
- `src/platform/macos/macos_asm.h`（新增）
- `CMakeLists.txt`
- `.ai/task-cards/TC-0186-mac06-platform-macos-skeleton.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261227-13.md`、`.ai/sessions/INDEX.md`
- `docs/plan/status.md`
- `docs/site/`（仅 `tools/gen_docs_site.py` 生成物）

## 明确禁止

- 不改 `src/platform/linux/**`、`src/platform/windows/**`、`src/backend/**`、`src/ir/**`、`src/main.c`、`compiler/**`、`tests/**`、`tools/**`（`tools/build.py` 若实测无需改动则不动）。
- 不改 `ADR-0054`、不新增不变量、不改既有测试断言或新增 `skip`。
- 不新增 CLI 目标拼写（ADR-0054 决策 5）。
- 不触碰 `tatum` 兄弟仓；未获授权不执行 `git add` / `git commit` / `git push`（本轮用户已要求提交上一批，不含本卡新改动，新改动完成后待授权）。

## 设计方案（五要素）

1. **改动点与文件**
   - `src/platform/macos/macos_asm.h`：声明 `macos_assemble_link`、`macos_assemble_link_many`、`macos_assemble_freestanding`、`macos_assemble_win64_tatum`、`macos_link_static_kex`、`macos_build_from_asm`。
   - `src/platform/macos/macos_asm.c`：fork/execvp 调用 `tatum` / `tatum-link`（诊断文案与 Linux 平台层一致）；每次调用用 `mkdtemp` 创建构建私有临时工作目录（`TMPDIR`，缺省 `/tmp`），中间 `.o`/`.s` 全部落其中并在所有退出路径 `unlink` + `rmdir` 清理；主机汇编参数 `tatum --syntax=tatum -f macho64 -o <obj> <asm>`，链接参数 `tatum-link -e _start -o <exe> <objs...>`（入口符号 `_start`，不额外加下划线前缀）。
   - `src/platform/macos/platform_macos.c`：按 `platform_linux.c` 同构实现 `platform.h` 全部 25 个函数；POSIX 文件系统/进程/路径逻辑与 Linux 保持同语义（`PLAT_PATH_MAX` 2048、路径列表分隔符 `:`、无扩展名可执行产物、`.s` 汇编后缀、`platform_is_abs_path` 同 Linux 判定、`platform_run_capture` 同语义）；`platform_canonicalize_path` 用 `PATH_MAX` 栈缓冲的 `realpath(path, buf)`；`platform_codegen_target()` 临时返回 `CODEGEN_GAS`（注释标注 `MAC-07` 替换）；`platform_stdio_file()` 临时返回 `stdio_linux.mtm`（注释标注 `MAC-07` 改为 `stdio_darwin.mtm`）；`PLAT_BUILD_ROM_BIN` 继续分派 `rom8086_build_from_asm`；`PLAT_BUILD_OBJ`/`PLAT_BUILD_OBJ_WIN64`/`PLAT_BUILD_KEX` 分别用 `-f macho64` / `-f win64` / `win64 + tatum-link --target=kex` 实现，保持与 Linux 分支同形。
   - `CMakeLists.txt`：`if(WIN32)` / `elseif(APPLE)` / `elseif(UNIX)` / `else()` 分支；APPLE 编入 `src/platform/macos/{macos_asm.c,platform_macos.c}`；`target_include_directories` 增加 `src/platform/macos`；APPLE 追加 `_DARWIN_C_SOURCE`（严格 C11 下暴露 `mkdtemp` 等 Darwin POSIX 声明，`_XOPEN_SOURCE=700` 保留）；Windows 与 Linux 分支源码/编译选项不变。
   - 文档：`docs/plan/status.md` 记录 `MAC-06` 实测（仅本机 macOS 可验证项 + 未验证面）；任务卡、会话与索引。
   - `tools/build.py`：实测已按非 Windows 解析 `build/<cfg>/matumc`，无需改动（任务卡注明）。
2. **技术取向**：macOS 平台层与 Linux 平台层文件同构但独立实现，不抽公共 POSIX 文件；汇编/链接工具调用统一收在 `macos_asm.c`，`platform_macos.c` 只做契约适配；临时目录用 `mkdtemp` 保证并发安全且任何路径清理；平台差异全部留在 `src/platform/macos/`（`I-12`），`src/ir/` 零改动（`I-02`）。
3. **兼容性与影响面**
   - 不变：Windows 构建分支、Linux 构建分支（`else()` → `elseif(UNIX)` 对 Linux/Unix 恒定成立）、`platform.h` 契约、`src/backend/**` 与 `src/ir/**` 生成物、`compiler/**`。
   - 改变：macOS 主机 `matumc` 开始编译 `src/platform/macos/`，hosted 汇编由 ELF64 切换为 Mach-O（`macho64`）经 `tatum-link -e _start` 链接；`platform_stdio_file()`/`platform_codegen_target()` 暂维持 Linux 桥接，`HelloWorld` 运行期仍不符合 Darwin syscall 语义，属 `MAC-07` 范围。
   - 未验证面：Windows/Linux 构建本机无法执行，仅以 diff 审查确认分支未变；`MAC-09`/`MAC-04` 等夹具/缺陷类失败不因本卡变化。
   - 风险：macOS 临时目录使用 `TMPDIR`/`/tmp` 的 `mkdtemp`，清理失败时仅可能残留空目录（失败路径均 `rmdir`）；`_DARWIN_C_SOURCE` 只对 APPLE 构建启用。
4. **被否决方案与理由**
   - **否决 B：抽 `src/platform/posix/platform_posix.c` 由 Linux/macOS 共用。** 本机无 Linux 运行环境，无法验证抽取后 Linux 逐字节行为不变；且 `TC-0174` 后 Linux 侧尚有既有临时命名约定，抽取会扩大回归面到 `src/platform/linux/`，违反「不扩大范围」。
   - **否决 C：macOS 继续复用 `src/platform/linux/`，只改 `CMakeLists` 追加 `macho64` 参数。** 会让 Linux 专有路径（`/tmp/matum_<pid>_0.s`、ELF 链接参数、`platform_linux.c` 命名）与 Darwin 语义混淆，违背 ADR-0054 决策 3；且 `platform_stdio_file`/`codegen target` 后续无法按目标分叉。
   - **否决 D：在 `MAC-06` 一并实现 Darwin syscall 代码生成与 `stdio_darwin.mtm`。** 属 `MAC-07`，超出本卡验收且会触碰 `src/backend/**` 与 `src/lib/**`，扩大红面；本卡只做骨架与可启动的 `matumc`。
   - **否决 E：静态写死 `/tmp/matum_<pid>.o` 中间对象。** 多并发构建同一 PID 复用场景下命名冲突且不满足「本次构建私有临时目录」；改用 `mkdtemp` 私有目录。
5. **验证方式与期望值来源**
   - 红阶段（改前）：`grep -c 'src/platform/linux' build/debug/build.ninja` = 39、`grep -c 'src/platform/macos' build/debug/build.ninja` = 0；`src/platform/macos/` 不存在。
   - 绿阶段（改后）：`python3 tools/build.py`（Debug）重建成功；`file build/debug/matumc` 为 `Mach-O 64-bit executable x86_64`；`grep -c 'src/platform/macos' build/debug/build.ninja` > 0；`build/debug/build.ninja` 不再包含 `src/platform/linux/`；`./build/debug/matumc --help` exit 0 且包含 `Usage:`；`nm -u build/debug/matumc | grep ' platform_'` 为空，`nm build/debug/matumc | grep ' _platform_'` 覆盖 `platform.h` 全部 25 个函数；本轮既有全绿 8 套件（`checksum,depspec,depverify,fetch,ir_ssa,lockwrite,registry,resolve`）回归通过；`python3 tools/verify.py --docs-only` → `VERIFY OK（docs-only）`。

## 测试计划（先于实现填写）

- **豁免新增用例的理由**：本卡是平台层骨架与构建分支，不产生新的可观察语言行为；macOS 执行类用例的宿主能力查询属 `MAC-03`，Mach-O 冒烟用例属 `MAC-12`。按 `AGENTS.md` §5 例外条款，以构建/符号/回归命令作为可判定验收，并在任务卡与 `status.md` 写明未验证面。
- 红命令：改前 `grep -c 'src/platform/macos' build/debug/build.ninja` = 0（记录原文）。
- 绿命令：见「验证方式」5；回归套件命令 `python3 tools/test.py -c checksum,depspec,depverify,fetch,ir_ssa,lockwrite,registry,resolve` 期望 8 套件全 PASS。
- 不可本机验证：Windows/Linux 构建与测试（无对应宿主）；如实记录，不宣称通过。

## 验收

- [x] 红阶段证据记录（改前构建引用）
- [x] 三个 macOS 平台层文件落位，`platform.h` 全部函数实现
- [x] `CMakeLists.txt` 增加 `elseif(APPLE)`，Windows/Linux 分支保持原样
- [x] `python3 tools/build.py` 成功产出 Mach-O `build/debug/matumc`
- [x] `--help` 可用；`platform_*` 符号全部解析
- [x] 8 个既有全绿套件回归通过
- [x] `status.md` 记录实测与未验证面，任务卡完成并重建索引
- [x] 文档门禁五项独立全绿（`verify.py --docs-only` 因工作区含代码改动按设计拒绝，已记录原文）

## 需要同步的文档

- [x] `docs/plan/status.md`（§1 增加 MAC-06 实测，§2 未验证面登记 Windows/Linux 未在本机复验）
- [x] `.ai/task-cards/TC-0186-mac06-platform-macos-skeleton.md`、`.ai/task-cards/INDEX.md`
- [x] `.ai/sessions/SESSION-20261227-13.md`、`.ai/sessions/INDEX.md`
- [x] `docs/site/`（`gen_docs_site.py`）

## 实际改动 / 偏离项（完成后填写）

- **实际改动**：
  - 新增 `src/platform/macos/macos_asm.h`、`macos_asm.c`：`macos_assemble_link`/`_many`、`macos_assemble_freestanding`、`macos_assemble_win64_tatum`、`macos_link_static_kex`、`macos_build_from_asm`；`fork/execvp` 调用 `tatum`（`--syntax=tatum -f macho64` / `win64`）与 `tatum-link`（hosted：`-e _start -o <exe> <objs...>`）；每次调用用 `mkdtemp` 在 `TMPDIR`（缺省 `/tmp`）建私有工作目录，汇编/对象/临时汇编全部落其中并在所有退出路径 `unlink` + `rmdir`。
  - 新增 `src/platform/macos/platform_macos.c`：实现 `platform.h` 全部 25 个函数（POSIX 文件系统/路径/进程逻辑与 `platform_linux.c` 同构；`platform_default_exe_name` 无扩展名；`platform_asm_ext()` 返回 `.s`；`platform_path_list_separator()` 返回 `:`；`platform_canonicalize_path` 用 `realpath(path, buf)`；`platform_codegen_target()` 暂返 `CODEGEN_GAS`、`platform_stdio_file()` 暂返 `stdio_linux.mtm`，均注释标注 `MAC-07` 替换；`PLAT_BUILD_ROM_BIN` 仍分派 `rom8086_build_from_asm`）。
  - `CMakeLists.txt`：`if(WIN32)` / `elseif(APPLE)` / `elseif(UNIX)` / `else(FATAL_ERROR)`；APPLE 编入 `src/platform/macos/{macos_asm.c,platform_macos.c}`；include 增加 `src/platform/macos`；APPLE 追加 `_DARWIN_C_SOURCE`（严格 C11 下暴露 `mkdtemp` 等声明）。
  - `docs/plan/status.md`（0.172→0.173）：§1 增加 MAC-06 实测条；§2 未验证面补 MAC-06 未复验面与临时桥接；§2.1 刷新为 MAC-06 后全量基线（477 PASS / 270 FAIL / 747 例，8 全绿 / 27 部分 / 11 零通过）。
  - `.ai` 记录：本卡；新增 `SESSION-20261227-13.md`；`gen_ai_index.py` 重建两份 INDEX；`gen_docs_site.py` 重建站点。
- **红阶段证据**：改前 `build/debug/build.ninja` 中 `src/platform/linux` 39 处、`src/platform/macos` 0 处；`src/platform/macos/` 不存在。
- **绿阶段证据**：
  - `python3 tools/build.py`（Debug）成功；`file build/debug/matumc` = `Mach-O 64-bit executable x86_64`；`python3 tools/build.py -c release` 成功且 `build/release/matumc` 同为 Mach-O，`--help` 输出 `matum compiler v0.0.1` 并以 0 退出。
  - `build/debug/build.ninja`：`linux_asm.c|platform_linux.c` 引用 0 处，`macos_asm.c|platform_macos.c` 引用 5 处；`nm -u build/debug/matumc | grep platform_` = 0；`nm build/debug/matumc` 定义 `_platform_*` 25 个（与 `platform.h` 函数清单一一对应）。
  - 回归：`python3 tools/test.py --compiler build/debug/matumc -c checksum,depspec,depverify,fetch,ir_ssa,lockwrite,registry,resolve` → `Total: 171 | Passed: 171 | Failed: 0`，exit 0。
  - 冒烟：`PATH=<tatum>/bin:$PATH ./build/debug/matumc -o /tmp/mprobe/hw2 tests/basics/HelloWorld.mtm` 编译退出 0，产物 `Mach-O 64-bit executable x86_64`，`${TMPDIR:-/tmp}/matum_*` 前后均为 0；产物运行退出 137（Darwin 运行时仍为 Linux syscall 语义，属 MAC-07）。
  - 全量：`python3 tools/test.py --compiler build/debug/matumc` → 46 套件 `477 PASS / 270 FAIL`（747 例，Wall 57.6s），写入 `status.md` §2.1。
  - 文档门禁：`python3 tools/verify.py --docs-only` 因工作区存在 4 个代码/配置改动按设计拒绝（输出「--docs-only 与代码改动冲突，拒绝跳过构建与测试」，exit 1）；五项独立门禁全绿：`check_docs` 0 error / 0 warning、`doc_version --check` 0 error（105 份）、`gen_ai_index --check` OK、`check_context_budget` ok（status 23.1 KB / 上限 24 KB）、`gen_docs_site --check` 0 error。
- **偏离项**：
  - `tools/build.py` 未改（已按非 Windows 解析 `build/<cfg>/matumc`，实测无需改动）。
  - `platform_is_abs_path` 与 `platform_getcwd` 保持 `platform_linux.c` 同语义（`/` 与 `\\` 均视为绝对路径起始），未在 MAC-06 顺手「修正」以免两 POSIX 宿主行为分叉。
  - 新增 `mkdtemp` 临时目录需要 APPLE `_DARWIN_C_SOURCE`（已在 `CMakeLists.txt` 条件追加，Linux/Windows 不定义）。
- **未验证面**：
  - Windows/Linux 构建与测试本机无法复验（diff 确认 Windows/Linux 分支源码与编译选项未改）。
  - `platform_codegen_target()`/`platform_stdio_file()` 仍为 Linux 临时桥接，`HelloWorld` 及执行类套件未通过（`MAC-07`）；`compiler_pkg` 链接仍缺 Win32 垫片（`MAC-08`）；夹具平台化与冒烟用例分别属 `MAC-04`/`MAC-12`。
  - 本机编译器为 macOS clang（非 MSVC），构建警告仅有仓库既有 `utils.h` 注释警告与 `x64_ir.c` 未使用函数警告，新增 macOS 平台层文件无新增警告。
- **提示音**：done
