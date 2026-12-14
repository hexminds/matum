# TC-0037 I-12 平台抽象收口（消除非 platform/ 处的 `#ifdef _WIN32`）

## 状态

已完成

## 级别与依据

- **变更级别**：L2（扩展跨模块契约 `src/platform/platform.h`）
- **依据**：
  - `documents/01-charter.md` §5 不变量 I-12（「平台相关代码只出现在 `src/platform/**` 与 `src/backend/**`」）
  - `AGENTS.md` §11（「绝对禁止：在非 `src/platform/` 处判 `#ifdef _WIN32`」）
  - `documents/05-high-level-design.md` §2（`src/platform/**` 职责边界）

## 目标

将分散在 `src/checksum.c`、`src/fetch.c`、`src/module.c`、`src/main.c` 中的 `#ifdef _WIN32` 与 OS/文件系统/子进程原语下沉至 `src/platform/platform.h` 及 `src/platform/windows/platform_win.c`、`src/platform/linux/platform_linux.c`：

1. 路径与工作目录：`platform_is_abs_path`、`platform_canonicalize_path`、`platform_getcwd`
2. 文件系统与目录树：`platform_path_kind`、`platform_mkdir_p`、`platform_copy_tree`、`platform_remove_tree`、`platform_walk_tree`
3. 进程与工具：`platform_pid`、`platform_sleep_ms`、`platform_find_git`、`platform_run_capture`
4. 保持外部行为、诊断文案、错误码、确定性及自举固定点完全不变。

## 白名单文件

| 文件 | 改动 |
| --- | --- |
| `src/platform/platform.h` | 声明统一平台原语接口 |
| `src/platform/windows/platform_win.c` | 实现 Win32 原语（含 `MATUM_GIT_TIMEOUT_MS` 超时逻辑） |
| `src/platform/linux/platform_linux.c` | 实现 POSIX 原语，保持双平台源码对齐 |
| `src/checksum.c` | 改用 `platform_path_kind` / `platform_walk_tree`，移除 `#ifdef _WIN32` |
| `src/fetch.c` | 改用 `platform_*` 原语，移除全部 `#ifdef _WIN32` |
| `src/module.c` | 改用 `platform_is_abs_path` / `platform_canonicalize_path`，移除 `#ifdef _WIN32` |
| `src/main.c` | 改用 `platform_is_abs_path` / `platform_getcwd`，移除 `#ifdef _WIN32` |
| `documents/plan/status.md` | 更新本轮实测数字与变更记录 |
| `.ai/sessions/SESSION-20261215-01.md`（或新交接） | 记录收口结果 |

## 禁止项

- 不改动任何语言语义、IR、自举前端 `matumc.mtm` 或测试用例预期。
- 不在 `src/platform/` 中引入对 AST/IR 的反向依赖（遵守 I-01）。
- 不削弱或删减任何现有测试用例。

## 验收标准

1. `src/` 下除 `src/platform/` 与 `src/backend/` 外，`_WIN32` 出现次数为 **0**。
2. `.\verify.ps1` 全绿（**270 / 270**，文档门禁 0/0/0）。
3. `.\bootstrap.ps1 -NoClean` 固定点一致（`C441531D…0494F`）。
