---
card_id: TC-0213
title: 修复 compiler_pkg 三条 POSIX 编写 shim 探针在 Windows 宿主的测试夹具假设缺陷（BUG-105）
level: L1
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21]
related_bug: [BUG-105]
related_task: [TC-0208, TC-0210]
---

# TC-0213 修复 `compiler_pkg` 三条 shim 探针在 Windows 宿主的测试夹具平台假设缺陷（BUG-105）

## 目标与范围

在 Windows 宿主跑通 `python tools/verify.py --bootstrap`（接手 `SESSION-20261229-03` 后的 Windows 复验收口）时发现 `compiler_pkg` 稳定 3 条失败：`shim_find_file_enum`（exit=3）、`shim_copy_file`（dst 字节 `b'copy-src-42\r\n'`）、`shim_create_process_stdio`（case 2 stderr 捕获到 0 字节，exit=16）。

根因均为 TC-0208 / TC-0210 在 macOS 编写探针时带入的 POSIX 假设，**不是** Win32 API 或编译器代码生成缺陷：

1. `shim_find_file_enum` 假定普通文件 `dwFileAttributes == 128`（POSIX 垫片合成 `FILE_ATTRIBUTE_NORMAL`），而 Windows NTFS 上新建 `a.txt` 为 `FILE_ATTRIBUTE_ARCHIVE`（32）；目录判断 `a0 == 16` 在 Windows 同样应按 `FILE_ATTRIBUTE_DIRECTORY` 位（`a0 & 16`）判断。
2. `shim_copy_file` 用 `Path.write_text("copy-src-42\n")` 生成源文件，Windows Python 文本模式默认把 `\n` 写成 `\r\n`，而期望字节写死 `b"copy-src-42\n"`。
3. `shim_create_process_stdio` 的命令串 `"printf out-ok"` / `"printf err-ok >&2"` 依赖 `/bin/sh -c` 解析重定向；Windows 真实 `CreateProcessA` 不经过 shell，`>&2` 被当普通参数传给外部 `printf.exe`，且干净 Windows 环境 PATH 未必含 Git `usr/bin` 的 `printf.exe`。

**不在范围**：不改编译器源码（`src/`、`compiler/src/`）、不改后端 Win32/垫片实现、不放宽断言、不 skip 任何用例、不改 POSIX 分支行为。

## 变更级别与理由

L1：仅 `tests/compiler_pkg/test.py` 单文件测试夹具的宿主平台适配（与 TC-0192/TC-0193 夹具平台化同类），不改公开契约、不改编译器行为；三处断言期望值（`files=1 dirs=1`、逐字节 `b"copy-src-42\n"`、6 字节 `out-ok`/`err-ok`）保持原样或更严。属黄区测试目录改动，本卡即事前任务卡与五要素方案（在修改 `test.py` 前写就；当前为 `接手工作` + 自动权限模式会话）。

## 允许改动的文件（白名单）

- `tests/compiler_pkg/test.py`（仅上述 3 处探针的宿主分支/字节写入方式）
- `.ai/bug-log.md`（新增 `BUG-105` 并更新汇总）
- `.ai/task-cards/TC-0213-compiler-pkg-shim-probes-win-host.md`（本卡）
- `.ai/sessions/SESSION-20261229-04.md` 与生成索引（`gen_ai_index.py` 产物）

## 设计方案（五要素）

1. **改动点与文件**：仅改 `tests/compiler_pkg/test.py`：
   - `shim_find_file_enum`：新增局部变量 `enum_dir_cond = "a0 == 16" if is_posix_shim else "(a0 & 16) != 0"`、`enum_file_cond = "a0 == 128" if is_posix_shim else "(a0 & 16) == 0"`，拼入 `if (n0 != 46)` 内两处条件；目录/文件计数、`sub`/`a.txt` 逐字节名字校验、`.`/`..` 跳过、`FindClose` 与不存在目录返回负句柄断言全部不变。
   - `shim_copy_file`：`copy_in.write_text("copy-src-42\n", encoding="utf-8")` 改为 `copy_in.write_bytes(b"copy-src-42\n")`（全平台逐字节写 LF，消除文本模式 CRLF 翻译；POSIX 上写入字节与改前完全一致）。
   - `shim_create_process_stdio`：`cmd_out`/`cmd_err` 的命令文本按 `is_posix_shim` 分支——POSIX 保持 `"printf out-ok"` / `"printf err-ok >&2"` 原样；Windows 用纯 cmd 内建命令 `cmd.exe /d /s /c "<nul set /p=out-ok"` 与 `cmd.exe /d /s /c "1>&2 <nul set /p=err-ok"`（`set /p` 提示符不附带换行，重定向前置避免值尾多空格；不依赖外部 `printf.exe`），`exp_out`/`exp_err` 仍为 `"out-ok"`/`"err-ok"`（各 6 字节精确比对）。
2. **技术取向**：沿用套件既有 `is_posix_shim = os.name != "nt"` 分支惯例与 `_matum_cbytes` 生成方式，不引入新 helper 或外部工具依赖。
3. **兼容性与影响面**：POSIX（macOS/Linux）生成的 `.mtm` 探针源码逐字节不变（`write_bytes` 与 POSIX `write_text` 字节相同）；L2 编译器侧同样按宿主跑 `tests/compiler_pkg/test.py`，`a0 & 16` 为 `i32` 位运算、L2 支持。Windows 断言强度不降低（`a.txt`/`sub` 计数仍须恰好各 1、文件名逐字节匹配、捕获内容仍须精确 6 字节 `out-ok`/`err-ok`）。
4. **被否决方案与理由**：
   - 跳过（skip）这 3 条 Windows 探针：违反 AGENTS.md 红线 2 与 TC-0208 逐符号覆盖意图，否决。
   - 把 Windows 期望改为接受 `a0==32` 或 `b"...\r\n"`：放宽了与 POSIX 不同且不稳定的字面假设，不如按位判断属性、显式控制源字节干净；对 `printf` 路径硬编码 `C:\Program Files\Git\usr\bin\printf.exe` 则绑定 Git 安装位置，否决。
5. **验证方式与期望值来源**：
   - 红（已实测）：Windows 宿主 `python tools/test.py -c compiler_pkg` → **28/31**（恰上述 3 条 FAIL，`exit=3`、`dst=b'copy-src-42\r\n'`、`exit=16: err-ok`）。
   - 绿：修复后 1d 探针段全过，再跑 `python tools/test.py -c compiler_pkg` → **31/31 PASS**（C11）。
   - 收口：Windows 宿主 `python tools/verify.py --bootstrap` 全绿（T3 C11 全量 + L2 12 模块固定点 + L2 全量复验）。

## 验收

- [x] 红阶段记录：Windows `compiler_pkg` 28/31（3 条精确 FAIL 与退出码/actual 已取证）。
- [x] 绿阶段：Windows `compiler_pkg` 31/31（C11 与 L2 均 31/31）；`verify.py --bootstrap` 全绿（`VERIFY OK`：C11 841/841、L2 固定点 OK、L2 647/647）。
- [x] 索引更新、会话交接回填、提示音（`gen_ai_index.py` 已跑，回填后 `verify.py --gates-only` 复验，`notify.py --type done`）。

## 实际改动 / 偏离项（完成后填写）

- 改动 `tests/compiler_pkg/test.py`：
  - 新增 `enum_dir_if` / `enum_file_if` 两个条件字符串变量（`is_posix_shim` 时分别为原字面 `"            if (a0 == 16) {
"` 与 `"                if (a0 == 128) {
"`；Windows 为 `if ((a0 & 16) != 0)` / `if ((a0 & 16) == 0)`），经 `+` 拼入 `enum_code`（避开 Python 三元表达式隐式字符串拼接语法限制）。
  - `copy_in.write_text("copy-src-42
", encoding="utf-8")` → `copy_in.write_bytes(b"copy-src-42
")`。
  - `cmd_out`/`cmd_err` 按 `is_posix_shim` 二选一：POSIX 为原 `"printf out-ok"` / `"printf err-ok >&2"`；Windows 为 `cmd.exe /d /s /c "<nul set /p=out-ok"` / `cmd.exe /d /s /c "1>&2 <nul set /p=err-ok"`。
- 偏离项：无（白名单内仅改 `tests/compiler_pkg/test.py` 与 `.ai/` 记录，未动受控文档与编译器源码）。
