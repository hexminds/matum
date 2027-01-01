---
title: Matum Compiler Internals and Implementation Notes
doc_id: IMPL-COMPILER-INTERNALS
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Compiler Internals and Implementation Notes

> Companion implementation document split out from [`docs/design/architecture.md`](../design/architecture.md) so design contracts remain separate from compiler internals.
>
> For authoritative stage contracts, IR specifications, ABI rules, and CLI flags, see [`docs/low-level-design.md`](../low-level-design.md). For live metrics and test coverage, see [`docs/development-status.md`](../development-status.md) and [`docs/traceability.md`](../traceability.md).

---

## 1. Compilation Flows (L1 Host vs. L2 Self-Hosted)

Matum maintains two frontends sharing the same language specification (`I-05`):

- **L1 Host Frontend (`src/`, C11)**: Parses file arguments directly, runs module merging and semantic checks in the AST/IR-gen stage, lowers AST to target-independent Three-Address Code (TAC IR) and Block-Argument SSA (`src/ir/`), emits target assembly via `src/backend/`, and invokes external assemblers/linkers through `src/platform/`.
- **L2 Self-Hosted Frontend (`compiler/src/`, 12 Matum modules)**: Compiled by L1 to produce `stage1`, then compiled by itself to produce `stage2`. Byte-for-byte fixed-point equality verifies determinism (`I-04` / `ADR-0004`).

---

## 2. Core Data Structures

- **L1 (C11)**:
  - `Token` / `Lexer`: zero-copy byte slices into the source buffer with file/line/column spans.
  - `AstNode`: tagged union covering declarations, statements, expressions, types, attributes, and `asm { ... }` raw blocks.
  - `Symbol` / `Type`: interned `TypeId` and `TypeTable` pool (`ADR-0057`), fat-pointer `String` (`{ptr, len}`), explicit pointer/reference modifiers (`ref(T)`, `mut ref(T)`, `pointer(T)`, `pointer(immut T)`, `const`).
  - `IRProgram` / `IRFunc` / `IRInstr`: platform-independent TAC IR (`src/ir/`), strictly free of register names and assembly dialect strings (`I-02`).
- **L2 (`compiler/src/`)**:
  - Parallel 12-module layout (`tokens.mtm`, `lexer.mtm`, `ast.mtm`, `parser.mtm`, `codegen_x64.mtm`, `backend_8086.mtm`, `driver.mtm`, `pkg_meta.mtm`, `pkg_verify.mtm`, `pkg_fetch.mtm`, etc.).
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

Bootstrap is executed via the pure Python 3 entry point (replacing the legacy PowerShell script):

```sh
python tools/bootstrap.py --mode l2      # L2 12-module fixed-point verification
python tools/bootstrap.py --mode all     # L1 + L2 fixed-point verification
python tools/verify.py --bootstrap       # Full T4 gate (C11 + L2 fixed point + L2 test suite)
```

Stages:
1. Build the C11 host compiler (L1).
2. Compile the self-hosted compiler source with L1 to produce `stage1`.
3. Compile the self-hosted source with `stage1` to emit `stage1.asm`.
4. Assemble/link `stage1.asm` to produce `stage2`.
5. Compile the self-hosted source with `stage2` to emit `stage2.asm`.
6. Assert byte-for-byte equality between `stage1.asm` and `stage2.asm`.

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

- **Source map**: see [`docs/getting-started.md`](../getting-started.md) §3 for the one-page L1 vs. L2 source table.
- **Live test counts & status**: see [`docs/development-status.md`](../development-status.md) and [`docs/traceability.md`](../traceability.md).
