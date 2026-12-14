# TC-0041 堆分配与内存原语全量脱敏（阶段 3）

## 状态

已完成（注：`MATUM_TOOLCHAIN=tatum` 下 269/270 通过，唯一失败 `asm/test_inline_asm` 已定位为 `tatum` `REL32_1` 重定位编码缺陷并已向 `tatum/.workbuddy/inbox/` 发交接单；默认 `msvc` 工具链下 270/270 全绿）

## 级别与依据

- **变更级别**：L2（消除 Windows MASM 目标最后一批 CRT 符号，使 `stage1` 与通用程序全量脱离 CRT）
- **依据**：`documents/adr/0021-win64-crt-free-and-tatum-bootstrap.md` 阶段 3

## 目标

1. 在 `src/backend/backend_masm.c` 中：
   - 过滤掉 `malloc` / `realloc` / `free` / `memcpy` / `memmove` / `memset` / `memcmp` 的外部 `EXTERN` 声明；
   - 改为发射 `GetProcessHeap` / `HeapAlloc` / `HeapReAlloc` / `HeapFree`（`kernel32.dll`）声明，并在 `.code` 段提供上述 7 个例程的原生实现（`HeapAlloc` 系列 + `rep movsb`/`stosb`/`cmpsb`）；
   - 保持 `src/lib/memory.mtm` 不变（不破坏 GAS/Linux 源码）。
2. 在 `src/platform/windows/win_masm.c` 中，默认 `link.exe` 路径改为 `/nodefaultlib /entry:matum_start kernel32.lib`（不再链接 `libcmt.lib`、`libvcruntime.lib`、`oldnames.lib`）。
3. 验证 `.\bootstrap.ps1 -NoClean -Toolchain tatum`（含 `stage1` 也走 `tatum` + `tatum-link`）与 `MATUM_TOOLCHAIN=tatum .\test.ps1` 全量 270/270 通过。

## 白名单文件

| 文件 | 改动 |
| --- | --- |
| `src/backend/backend_masm.c` | 过滤 CRT 符号 `EXTERN`、声明 `kernel32` 堆 API 并发射 7 个内存/堆例程 |
| `src/platform/windows/win_masm.c` | 移除 `libcmt.lib`/`libvcruntime.lib`/`oldnames.lib`，改用 `/nodefaultlib /entry:matum_start kernel32.lib` |
| `bootstrap.ps1` | `-Toolchain tatum` 时 `stage1` 与 `stage2` 均走 `tatum` + `tatum-link` |
| `documents/plan/status.md` | 更新本轮实测状态 |
| `.ai/sessions/SESSION-20261215-05.md` | 记录阶段 3 验收结果 |
