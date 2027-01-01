---
title: Compiler Internals
doc_id: IMPL-COMPILER
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Compiler Internals

> For authoritative stage contracts, IR specifications, ABI rules, and CLI flags, see [`docs/low-level-design.md`](../low-level-design.md). For live metrics and test coverage, see [`docs/development-status.md`](../development-status.md) and [`docs/traceability.md`](../traceability.md).

---

## 1. Compilation Flows (`stage0` vs. `matumc`)

Matum maintains two frontends sharing the same language specification (`I-05`):

- **`stage0` (`src/`, C11)**: Parses file arguments directly, runs module merging and semantic checks in the AST/IR-gen stage, lowers AST to target-independent Three-Address Code (TAC IR) and Block-Argument SSA (`src/ir/`), emits target assembly via `src/backend/`, and invokes external assemblers/linkers through `src/platform/`.
- **`matumc` (`compiler/src/`, Matum)**: Compiled by `stage0` to produce `matumc-stage1`, then compiled by itself to produce `matumc-stage2` and `matumc-stage3`. Binary SHA-256 fixed-point equality (`matumc-stage2 == matumc-stage3 -> bootstrap/matumc`) verifies determinism (`I-04` / `ADR-0004` / `ADR-0081`).

---

## 2. Core Data Structures

- **`stage0` (C11)**:
  - `Token` / `Lexer`: zero-copy byte slices into the source buffer with file/line/column spans.
  - `AstNode`: tagged union covering declarations, statements, expressions, types, attributes, and `asm { ... }` raw blocks.
  - `Symbol` / `Type`: interned `TypeId` and `TypeTable` pool (`ADR-0057`), fat-pointer `String` (`{ptr, len}`), explicit pointer/reference modifiers (`ref(T)`, `mut ref(T)`, `pointer(T)`, `pointer(immut T)`, `const`).
  - `IRProgram` / `IRFunc` / `IRInstr`: platform-independent TAC IR (`src/ir/`), strictly free of register names and assembly dialect strings (`I-02`).
- **`matumc` (`compiler/src/`)**:
  - Modular Matum layout (`tokens.mtm`, `lexer.mtm`, `ast.mtm`, `parser.mtm`, `codegen_x64.mtm`, `backend_8086.mtm`, `driver.mtm`, `pkg_meta.mtm`, `pkg_verify.mtm`, `pkg_fetch.mtm`, etc.).
  - Any diagnostic slice stored into global state must be value-copied rather than borrowing temporary source buffers (`low-level-design.md` §12).

---

## 3. Lexer & Inline Assembly Capture Details

- **Token mapping**: identifiers, keywords, numeric literals (decimal, `0x`, `0o`, `0b`, `_` separators), string literals (7 escape sequences), punctuation (`::`, `=>`, `?`, etc.).
- **Inline assembly (`asm { ... }`)**: the lexer captures raw block text verbatim between balanced braces so target-specific instructions pass through without polluting the IR layer (`I-02`).

---

## 4. Code Generation Strategy

- **AST -> TAC IR -> Backend**:
  - Target-independent lowering lives in `src/ir/irgen.c` and `src/ir/ssa.c`.
  - Target backends implement the backend vtable (`ADR-0007`) and ABI tables (`BackendAbi` for Win64 vs. SysV AMD64, orthogonal to syntax dialect).
- **Primary Targets**:
  - **Windows x64**: Tatum native syntax / MASM (`COFF64`), CRT-free `tatum`/`tatum-link` or MSVC `ml64`/`link`.
  - **Linux x64**: Tatum native syntax (`ELF64`, SysV AMD64).
  - **macOS x86-64**: Tatum native syntax (`Mach-O`, `ADR-0054`).
  - **Freestanding / UEFI**: `--target=x64-freestanding`, `--target=uefi`.
  - **8086 Real-Mode ROM**: NASM `-f bin` flat image (`ADR-0014` / `ADR-0015`).
- **Intrinsics**: MMIO/port I/O, `volatile_read`/`volatile_write`, atomic operations, memory barriers, and `__file_*` runtime hooks are lowered directly according to their target ABI contracts.

---

## 5. Self-Hosting Bootstrap Workflow

Bootstrap is executed via the pure Python 3 entry point:

```sh
python tools/bootstrap.py                # matumc fixed-point verification
python tools/verify.py --bootstrap       # Full T4 gate (stage0 + matumc fixed point + matumc suite)
```

Stages:
1. Build the C11 seed compiler (`matumc-stage0`).
2. Compile `compiler/matum.toml` with `stage0` to produce `matumc-stage1`.
3. Compile `compiler/matum.toml` with `stage1` to produce `matumc-stage2`.
4. Compile `compiler/matum.toml` with `stage2` to produce `matumc-stage3`.
5. Assert binary SHA-256 equality between `matumc-stage2` and `matumc-stage3`, and emit `bootstrap/matumc`.

See [`docs/reference/bootstrap-guide.md`](../reference/bootstrap-guide.md) for manual steps and troubleshooting.

---

## 6. Runtime Built-in Registration & Key Lowering Details

- **Built-in registration**: runtime hooks (`alloc`/`dealloc`/`realloc`, panic handler, I/O intrinsics) are registered before emission and linked against the platform runtime or freestanding stubs.
- **Parameter passing**: follows the active `BackendAbi` table (Win64: `RCX`/`RDX`/`R8`/`R9` + 32-byte shadow space; SysV AMD64: `RDI`/`RSI`/`RDX`/`RCX`/`R8`/`R9`; stack spillover for additional arguments; `sret` hidden pointer for aggregate returns).
- **Global initialization**: emitted in deterministic order before user entry.
- **`String` slice layout**: `{ptr, len}` fat pointer (not a NUL-terminated C string, `ADR-0008`).
- **Stack frames & labels**: deterministic monotonic label generation and 16-byte stack alignment at call boundaries.

---

## 7. File Index & Test Coverage

- **Source map**: see [`docs/getting-started.md`](../getting-started.md) §3 for the one-page `stage0` vs. `matumc` source table.
- **Live test counts & status**: see [`docs/development-status.md`](../development-status.md) and [`docs/traceability.md`](../traceability.md).
