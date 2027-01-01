# TC-0251 — 修复 BUG-115 / BUG-116

- **状态**：`Done`（待全量验证收口）
- **级别**：L2
- **创建日期**：2026-12-30T02:25:14+08:00
- **关联缺陷**：`BUG-115`、`BUG-116`（另记新发现 `BUG-117`）

## 五要素设计方案

1. **改动点与文件**
   - `tests/sys_exec/test.py`：新增 `_windows_exec_case()`，镜像既有 `_posix_exec_case()`。
   - `tests/compiler_pkg/test.py`：从 `self_modules` 移除显式前置的 `src/lib/sys.mtm`，改由 `main.mtm` 按 `import "sys"` 自动解析 `src/lib/sys.mtm` 与平台实现单元（`in_is_lib=1`），与 `compiler/matum.toml` 口径一致。
   - `.ai/bug-log.md`：关闭 `BUG-115`、`BUG-116`，登记新发现的 `BUG-117`（显式把 `src/lib/sys.mtm` 作为 CLI `unit 0` 传入时，`s2` 的 `run_tatum_link` 会丢失 `-L ... -l kernel32` 尾部参数）。
   - `.ai/sessions/`：新增本次会话交接记录。

2. **技术取向**
   - **BUG-115**：严格遵守 `docs/06-low-level-design.md` §8 契约（`sys_exec_ptr` 经 `__sys_spawn_shell` 执行，`compiler/src/main.mtm` 依赖 `>nul 2>&1` 重定向）。在 Windows 分支为不存在命令追加 `2>nul` 隔离 stderr，期望 `cmd.exe /d /s /c` 的精确退出码 `1`，与 POSIX `_posix_exec_case()`（`2>/dev/null`、退出码 `127`）对称。
   - **BUG-116**：根因不是并发超时，而是 `self_modules` 显式把 `src/lib/sys.mtm` 放在 `unit 0` 时 `s2` 生成的 `run_tatum_link` 丢失了 `-L ... -l kernel32`（`LIB=""` 仍丢失 `-l kernel32`）。去掉冗余显式前置后 `s2 == s3` 达到二进制固定点（SHA-256 `7E62F8C988250EE7702EC845881EEC94B55B17FF29D938DA0BC56A8F9FA0E17D`），并把底层 `unit 0 = sys.mtm` 异常记入 `BUG-117` 单独跟进，避免扩大本次修复范围。

3. **兼容性与影响面**
   - 不修改 `src/`、`compiler/src/` 与任何公开契约或 `exec_and_io.mtm` 夹具原文。
   - POSIX 分支行为完全不变。

4. **被否决方案及理由**
   - 否决将 `sys_exec_ptr` 改回 `spawn_argv`：违背 `docs/06-low-level-design.md` §8 契约，且破坏 `compiler/src/main.mtm` 的 `>nul 2>&1` 与 POSIX `_posix_exec_case()` 的 `exit 0`/`2>/dev/null`。
   - 否决在无根因分析下放宽 `self_compile_fixed_point` 断言：违反红线 2。

5. **验证方式与期望值来源**
   - 期望值来源：Windows `cmd.exe /d /s /c` 实测退出码 `1`、`tests/sys_exec/exec_and_io.mtm` 既有 `0/7/*/1/1/8/109/115`；`s2`/`s3` SHA-256 一致且能编译运行 `HelloWorld.mtm` 输出 `Hello, World!`。
   - 验证命令：
     - `python tools/test.py -c sys_exec`
     - `python tools/test.py -c compiler_pkg`
     - `python tools/verify.py`
