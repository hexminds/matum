# TC-0038 Win32 原生入口与 GetCommandLineA 参数解析

## 状态

已完成

## 级别与依据

- **变更级别**：L2（修改后端与自举前端运行时契约）
- **依据**：`documents/adr/0021-win64-crt-free-and-tatum-bootstrap.md`

## 目标

1. 在 `src/backend/backend_masm.c` 与 `matumc.mtm` 中新增 `PUBLIC matum_start` / `matum_start PROC`（调用 `main` 后将 `eax` 传给 `ExitProcess`），并保留 `PUBLIC main` 兼容现有测试。
2. 将 `backend_masm.c` 与 `matumc.mtm` 中的 `read_file_arg` 由 `EXTERN __argc:DWORD` / `EXTERN __argv:QWORD` 改为调用 `GetCommandLineA` 解析命令行第 1 个实参（支持双引号包裹与空格分隔）。

## 白名单文件

| 文件 | 改动 |
| --- | --- |
| `src/backend/backend_masm.c` | 发射 `matum_start`、声明 `GetCommandLineA`/`ExitProcess`、`read_file_arg` 改用 `GetCommandLineA` |
| `matumc.mtm` | 发射 `matum_start`、声明 `GetCommandLineA`/`ExitProcess`、`read_file_arg` 改用 `GetCommandLineA` |

## 验收标准

1. `stage1.asm` 不再出现 `__argc`、`__argv`。
2. `.\verify.ps1` 全量 270/270 通过；`.\bootstrap.ps1 -NoClean` 固定点一致。
