---
card_id: TC-0088
title: T-18a 实现 --target=x64-freestanding 与 --no-runtime（双前端对齐）
level: L2
status: Done
owner: funnyddq
created: 2026-12-16
related_fr: [M6, T-18]
related_adr: [ADR-0022, ADR-0023]
related_task: [T-18]
---

# TC-0088 T-18a 实现 --target=x64-freestanding 与 --no-runtime

## 目标
按照 `ADR-0022`，在 C11 宿主前端与 `compiler/` 自举前端同步实现：
1. `--target=x64-freestanding`（隐含 `--no-runtime`）、`--no-runtime`、`--entry <sym>`（默认 `kernel_main`）；
2. freestanding 模式下跳过 `stdio.mtm` 运行时合并，不发射 `matum_start`、`ExitProcess`、`GetProcessHeap` / `HeapAlloc` / `HeapReAlloc` / `HeapFree`；
3. 支持 `-S` 输出纯净 MASM 汇编与 `-c` 调用 `tatum --syntax=masm -f win64`（或 `-f elf64`）产 `.obj` 而不强制链接 `kernel32`；
4. 新增 `tests/freestanding/` 测试套件，并保持 `.\verify.ps1` 与 `.\bootstrap.ps1 -Mode l2` 全绿。

## 允许改动的文件（白名单）
- `src/main.c`
- `src/backend/backend.h`、`src/backend/backend_masm.c`、`src/backend/x64_ir.c`（若需）
- `src/platform/platform.h`、`src/platform/windows/win_masm.c`、`src/platform/windows/platform_win.c`
- `compiler/src/main.mtm`、`compiler/src/codegen_x64.mtm`
- `tests/freestanding/*`、`tests/test.ps1`（若需登记新套件）
- `documents/03-requirements.md`、`documents/06-low-level-design.md`、`documents/07-traceability.md`、`documents/plan/status.md`
