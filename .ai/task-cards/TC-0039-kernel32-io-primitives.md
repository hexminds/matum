# TC-0039 I/O 原语改用 kernel32（WriteFile / ReadFile）

## 状态

已完成

## 级别与依据

- **变更级别**：L2（修改后端与自举前端 I/O 运行时）
- **依据**：`documents/adr/0021-win64-crt-free-and-tatum-bootstrap.md`

## 目标

1. `src/backend/backend_masm.c`：`masm_os_write` / `masm_os_read` 改用 `GetStdHandle(-11/-10)` + `WriteFile` / `ReadFile`，移除 `_write` / `_read`。
2. `src/lib/stdio_win.mtm`：移除 CRT `_setmode(1, 32768)` 调用（`WriteFile` 原生写二进制字节流）。
3. `matumc.mtm`：
   - 内联原语 `__write_cp` / `__write_byte` / `__read_byte` 改用 `GetStdHandle` + `WriteFile` / `ReadFile`；
   - `emit_runtime()` 中的 `print_str`、`print_chars`、`print_int`、`println`、`print` 改用 `GetStdHandle(-11)` + `WriteFile`（含十进制整数格式化），移除 `printf`、`putchar`、`getchar`、`_write`、`_read` 及 `matum_fmt_*` 常量。

## 白名单文件

| 文件 | 改动 |
| --- | --- |
| `src/backend/backend_masm.c` | `masm_os_write`/`masm_os_read` 与 `io_*` 帧偏移改为 `kernel32` |
| `src/lib/stdio_win.mtm` | 移除 `_setmode` |
| `src/lib/stdio_intrinsics.mtm` | 移除 `_setmode` 声明（若无其他引用） |
| `matumc.mtm` | I/O 内联与 `emit_runtime()` 全部迁移到 `GetStdHandle` + `WriteFile` / `ReadFile` |

## 验收标准

1. `bootstrap/stage1.asm` 仅 `EXTERN` `kernel32.dll` 符号（`CreateFileA`/`CloseHandle`/`ReadFile`/`WriteFile`/`GetStdHandle`/`GetCommandLineA`/`ExitProcess`），零 CRT 符号。
2. 用 `ml64` + `link /nodefaultlib /entry:matum_start kernel32.lib` 链接 `stage1.asm` 产出的 `stage2.exe` 可正常执行并产出与 `stage1.asm` 逐字节一致的 `stage2.asm`。
3. `.\verify.ps1` 全量 270/270 通过。
