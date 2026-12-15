---
card_id: TC-0049
title: Implement Phase 1 bootstrap OS primitives (CLI args, file I/O, child process exec)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: []
related_task: [T-17]
---

# TC-0049 Phase 1 Bootstrap OS Primitives

## Goal
Provide the minimal CRT-free OS primitives in Matum (`src/lib/sys.mtm` + Win32 `kernel32` externs) needed by a multi-file self-hosted compiler (`T-17` Phase 1):
1. Command-line argument parsing from `GetCommandLineA` (`sys_argc()`, `sys_argv(index, out_buf, max_len)`).
2. Child process execution (`sys_exec(cmd)` using `CreateProcessA` + `WaitForSingleObject` + `GetExitCodeProcess` + `CloseHandle`) returning the child's exit code (or `-1` on launch failure).
3. Verify `sys_argc` / `sys_argv`, `fileio` read/write by path, and `sys_exec` (exit 0 and non-zero) under both `msvc` and `tatum` toolchains.

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 1).

## Change Level & Justification
- **Level**: `L2` — Adds `src/lib/sys.mtm` and new test suite `tests/sys_exec/`, and updates `documents/plan/roadmap.md` & `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `src/lib/fileio.mtm`, `src/lib/fileio_intrinsics.mtm`
- [x] `src/platform/windows/win_masm.c`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0049-bootstrap-os-primitives.md`
- `src/lib/sys.mtm`
- `tests/sys_exec/`
- `documents/plan/roadmap.md`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests or `bootstrap.ps1` fixed point (`14553AE1...8DD047`).

## Test Plan
- New suite `tests/sys_exec/`:
  - `sys_exec/cli_and_fileio`: reads CLI arguments via `sys_argc()`/`sys_argv()`, writes a file via `fileio`, reads it back, and verifies contents.
  - `sys_exec/exec_exit_codes`: runs child commands via `sys_exec(...)` and verifies exit code `0`, exit code `7`, and `-1` for a non-existent executable.

## Acceptance Checklist
- [x] `.\test.ps1 -Category sys_exec -NoReport` passes all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
