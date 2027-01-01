---
card_id: TC-0169
title: 修复 BUG-067：L2 驱动层进程级临时目录隔离
level: L2
status: Done
owner: funnyddq
created: 2026-12-26
related_fr: [FR-34]
related_adr: [ADR-0024]
related_bug: [BUG-067]
---

# TC-0169 修复 BUG-067：L2 驱动层临时文件进程级隔离

## 目标

修复 `compiler/src/main.mtm`（L2 自举驱动层，`.ai/bug-log.md` 误记为 `driver.mtm`）未按进程隔离临时目录与
`TMP`/`TEMP`/`TMPDIR` 的缺陷，使并发调用 `l2_stage3.exe` 时 `tatum` / `cmd.exe` 的中间文件与
`%TMP%` 下临时文件不与其它进程互相覆盖；对齐 C11 `src/platform/windows/win_masm.c` 的
`.matum_masm_<pid>_<tick>` 隔离策略，并移除 `tools/verify.py` L2 复验的 `-j 1` 规避。

## 依据（原文引用）

- `.ai/bug-log.md` BUG-067：`compiler/src/driver.mtm`（临时 `.asm`/`.obj` 路径命名未按进程 PID 隔离），
  6 路并发偶发 `os_primitives/atomic_basic`（`error: tatum assemble failed / 系统找不到指定的路径`）与
  `generics/test_generic_id`（exit=1）；判定为「L2 驱动层缺少与 C11 `win_masm.c` 同等的进程级临时目录隔离」。
- `src/platform/windows/win_masm.c` `make_work_dir` / `masm_assemble_link_many`：创建
  `.matum_masm_<pid>_<tick>`，将 `TMP`/`TEMP`/`TMPDIR` 指向该目录，子进程结束后尽力清理。
- `docs/plan/status.md` §1：`BUG-067`（L2 驱动层 6 路并发时临时文件路径竞态，`verify.py --bootstrap`
  默认 `-j 1` 规避）。
- `tools/verify.py` L2 复验注释：`L2 compiler currently shares temp paths across concurrent invocations;
  default to -j 1 unless caller explicitly passes -j.`

## 变更级别与理由

**L2**：改动 L2 自举驱动层源码 `compiler/src/main.mtm` 与统一验证入口；不改语言语法、AST/IR 契约、
公开 CLI 或不变量，无新 ADR 需求；复用已 Accepted 的 ADR-0024 / FR-34 双前端一致要求。

## 加载的上下文

- [x] AGENTS.md、.ai/bug-log.md（BUG-067）、docs/plan/status.md
- [x] `src/platform/windows/win_masm.c`（`make_work_dir`、`remove_work_dir`、TMP/TEMP/TMPDIR 隔离）
- [x] `compiler/src/main.mtm`（`assemble_one`、`assemble_freestanding_one`、`run_tatum_link`、
  `compile_one_unit_mod`、`derive_ext_path`、`main` 输出路径与 defer 结构）
- [x] `src/lib/sys.mtm`（`sys_exec_ptr` → `CreateProcessA` 继承父进程环境）
- [x] `../tatum/src/outfile.c`（`tatum_tmpfile_near` 依赖 `GetTempPathW`）
- [x] `tools/verify.py`、`tools/test.py`、`tests/scripts/test_runner.ps1`、`tests/multimod/test.ps1`

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `compiler/src/main.mtm`：新增 Win32 外部声明（`GetCurrentProcessId`、`GetTickCount`、
     `CreateDirectoryA`、`SetEnvironmentVariableA`）；新增全局 `g_tmp_work_dir`/`g_tmp_env_*` 与
     `ensure_tmp_work_dir(out_dir_ptr, out_dir_len)` / `cleanup_tmp_work_dir()`；在 `main` 注册
     `defer cleanup_tmp_work_dir()`；在调用 `sys::sys_exec_ptr` 的汇编/链接路径前惰性初始化；
     **明确区分内部过渡产物与调用方显式契约**：
     - `mode == 2` 内部过渡用的 `asm_path`（`<out>.asm` / `<out>_<ui>.asm`）与 `obj_path`
       （`<out>.obj` / `<out>_<ui>.obj`）**全部**写入 `g_tmp_work_dir`，输出目录既不残留 `.obj` 也不残留 `_0.asm`；
     - `-S` 显式汇编输出、`has_manifest` 的 `mod_asm_path`（模块 `<mod>.asm`）与 `.mtmi`、`.bin`
       保持原输出目录不变（满足 `tests/multimod`、`tests/outpath`）。
   - `tools/verify.py`：移除 L2 复验默认 `-j 1` 规避，改为沿用 `tools/test.py` 默认并发（6 workers）。
   - `tools/bootstrap.py`：L2 固定点校验原依赖 `bootstrap/l2_stage*.exe_<i>.asm` 残留，
     隔离后改为比对确定性最终二进制 `l2_stage2.exe` 与 `l2_stage3.exe` 的 SHA-256
     （与 Linux 侧一致，且覆盖链接阶段）。
   - `tests/l2_tmp_isolation/`（新增纯 Python 套件）+ `tools/test.py`（登记 `PYTHON_SUITES`）：
     并发运行多实例编译 + 输出目录无中间产物残留断言（C11 与 L2 双前端通用）。
   - `.ai/bug-log.md`（BUG-067 → Fixed）、`docs/plan/status.md`（+0.1）、`.ai/task-cards/INDEX.md`
     （`gen_ai_index.py` 重建）、`.ai/sessions/**`、`.ai/task-cards/TC-0169-*.md`。

2. **技术取向**：复用 C11 `win_masm.c` 已验证的「输出可执行文件所在目录下建 `.matum_masm_<pid>_<tick>`
   + 覆盖 TMP/TEMP/TMPDIR + 进程退出时恢复环境并尽力清理」模式；用 `GetCurrentProcessId()` 与
   `GetTickCount()` 保证名字唯一；`CreateDirectoryA` 返回 `ERROR_ALREADY_EXISTS` 视为成功；清理沿用
   `cmd /c rd /s /q "<dir>"` 尽力而为（Windows 上杀软/链接器可能短暂占用），不引入新依赖。
   仅在真正调用外部汇编/链接工具时惰性初始化，避免 `-S`/`--ast`/`--ir` 等纯前端模式产生副作用。

3. **兼容性与影响面**：
   - 调用方显式指定的 `-S -c <asm>`、`has_manifest` 的模块 `.asm`、`.mtmi`
     （`tests/multimod`、`tests/outpath` 断言）、`.bin` 与最终 `.exe` 路径完全不变；
     仅 `mode == 2` 内部过渡 `.asm`/`.obj` 与 `%TMP%` 下的临时文件转入隔离目录，测试与用户无需改调用方式。
   - `tests/compiler_pkg/test.ps1` 中对 `${exe}_*.obj` 仅做 `Remove-Item` 清理，不校验其存在。
   - 12 模块 L2 固定点：仅改 `compiler/src/main.mtm` 驱动层，不改 `codegen_x64.mtm` 等代码生成逻辑，
     预期 `l2_stage2.exe == l2_stage3.exe`（二进制 SHA-256）保持一致，仍按门禁实测确认。
   - 不改 C11 前端与任何平台许可文件；不提交/不推送。

4. **被否决方案与理由**：
   - **否决 A：仅把 `.asm`/`.obj` 文件名加上 PID 后缀，不改 TMP/TEMP**。理由：BUG-067 的报错发生在
     `tatum` / `cmd.exe` 子进程侧（`系统找不到指定的路径`），上游 `tatum_tmpfile_near` 使用
     `GetTempPathW`，共享 `%TMP%` 下的脚本策略检测/临时文件竞态仍在；且与 C11 `win_masm.c` 策略不一致。
   - **否决 B：把全部中间产物（含 `-S -c <asm>`、`has_manifest` 的模块 `.asm` 和 `.mtmi`）移入隔离目录**。
     理由：会破坏 `tests/multimod/test.ps1` 与 `tests/outpath/test.ps1` 对 `.mtmi`/per-module `.asm`
     输出路径的既有契约，超出 BUG-067 范围；但 `mode == 2` 自己生成、调用方未要求的过渡 `.asm`
     不属于该契约，必须与 `.obj` 一并入隔离目录。

5. **验证方式与期望值来源**：
   - TDD 红：新增 `tests/l2_tmp_isolation/test.py` 断言编译后输出目录无 `.obj` / 内部 `.asm` 残留，
     且多实例并发编译均产出预期运行输出；改前 L2 会在输出目录留下 `.obj` 与 `_0.asm` 而红，C11 已隔离而绿。
   - 绿：改后 C11 与 L2 双前端新套件全绿；`python tools/test.py --compiler bootstrap/l2_stage3.exe -j 6`
     与 `-j 12` 多轮并发全绿（0 Failed）；`python tools/verify.py --bootstrap` 全绿且 L2 复验走默认并发；
     L2 12 模块固定点一致。期望值来源于 C11 `win_masm.c` 既有隔离契约与 `BUG-067` 验收描述，不写死运行数字。

## 允许改动的文件（白名单）

- `compiler/src/main.mtm`
- `tools/verify.py`、`tools/test.py`、`tools/bootstrap.py`
- `tests/l2_tmp_isolation/**`（新增套件）
- `docs/plan/status.md`（+0.1）
- `.ai/bug-log.md`、`.ai/task-cards/TC-0169-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`
- `docs/site/`（`gen_docs_site.py` 派生产物，不入库但门禁比对）

## 明确禁止

- 不改 `compiler/src/codegen_x64.mtm` 等代码生成模块（避免无谓固定点漂移）。
- 不改 `src/` C11 前端与 `../tatum/` 等外部仓库。
- 不弱化既有测试断言、不跳过门禁、不执行 `git add/commit/push`。

## 验收标准

1. [x] `tests/l2_tmp_isolation` 在 C11 与 L2 双前端均全绿（4/4），退出码 0。
2. [x] `python tools/test.py --compiler bootstrap/l2_stage3.exe -j 6` 与 `-j 12` 全绿（541/541，0 Failed）。
3. [x] `python tools/bootstrap.py --mode l2` 退出码 0，`l2_stage2.exe` 与 `l2_stage3.exe` SHA-256 一致（12 模块二进制固定点）。
4. [x] `python tools/verify.py --bootstrap` 全绿（`VERIFY OK`，C11 729/729，L2 541/541，L2 复验不再使用 `-j 1`）。
5. [x] `.ai/bug-log.md` BUG-067 置 `Fixed` 且附实测证据；`docs/plan/status.md` 同步升版至 0.158。

## 提示音

`done`（收口时执行 `python tools/notify.py --type done`）
