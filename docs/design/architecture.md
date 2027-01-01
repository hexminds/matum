---
title: Matum Compiler Architecture
doc_id: DESIGN-ARCH
version: 0.8
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Matum Compiler Architecture

**Version:** 1.0
**Date:** 2025-10-25
**Repository:** `c:\Users\marcv\src\matum`

---

## Contents

1. [Design Philosophy](#1-design-philosophy)
2. [System Architecture](#2-system-architecture)
3. [Compilation Pipeline](#3-compilation-pipeline)
4. [Data Structures](#4-data-structures)
5. [Lexer](#5-lexer)
6. [Parser](#6-parser)
7. [Code Generator](#7-code-generator)
8. [Bootstrap Process](#8-bootstrap-process)
9. [Runtime System](#9-runtime-system)
10. [Key Implementation Details](#10-key-implementation-details)

---

## 1. Design Philosophy

### 1.1 Core Goals

Matum is a **self-hosting compiler** focused on:

- **Self-hosting**: the compiler is written in Matum and compiles itself.
- **Minimal dependencies**: the bootstrapped compiler reads source via stdin/stdout without requiring a C runtime.
- **Deterministic output**: two consecutive self-compilations produce byte-identical assembly (fixed-point verification).
- **Cross-platform backends**: supports MASM (Windows) and Tatum native/GAS-legacy (Linux) assembly dialects.

### 1.2 Design Decisions

| Decision | Choice | Rationale |
|---|---|---|
| Target platform | x86-64 Windows/Linux | Primary desktop/server platforms |
| Assembly dialect | MASM + Tatum/GAS | Covers both major toolchains |
| Bootstrap I/O | stdin/stdout | Avoids chicken-and-egg runtime file I/O dependency |
| Calling convention | Register args + stack spill | Matches target x64 ABI |
| String type | `String` fat pointer (`{ptr, len}`) | Zero-copy slices, safe |
| Global init | Supports `int x = 0;` | Familiar C-like ergonomics |

### 1.3 Classic Bootstrap Tradition

```
Stage 0: C11 seed compiler (matumc-stage0) ← built from src/ via MSVC/GCC
Stage 1: Bootstrap (matumc-stage1)         ← stage0 compiles compiler/matum.toml
Stage 2: Bootstrap (matumc-stage2)         ← stage1 compiles compiler/matum.toml
Stage 3: Fixed point (matumc-stage3)       ← stage2 compiles compiler/matum.toml
Check:   stage2 == stage3 -> matumc        ← byte-identical SHA-256
```

---

## 2. System Architecture

### 2.1 Project Layout

```
matum/
├── src/                    # C11 compiler source
│   ├── main.c              # Entry: CLI parsing, file I/O, build orchestration
│   ├── tokens.c/h          # Token definitions
│   ├── lexer.c/h           # Lexer
│   ├── parser.c/h          # Recursive-descent parser
│   ├── ast.c/h             # AST node definitions and helpers
│   ├── module.c/h          # File-module loading, exports, private isolation
│   ├── codegen.c/h         # Orchestration: AST → IR → assembly
│   ├── codebuf.c/h         # Assembly text buffer
│   ├── ir/                 # Three-address code (TAC / IR)
│   │   ├── ir.h/c          #   IR data structures, creation, printing
│   │   └── irgen.c/h       #   AST → TAC lowering (symbols/types/overloads)
│   ├── backend/            # Target backend layer: dialect + ABI + intrinsics
│   │   ├── backend.h/c     #   Backend vtable and selection
│   │   ├── x64_common.c/h  #   Shared x86-64 predicates and emit helpers
│   │   ├── x64_ir.c/h      #   IR → x86-64 assembly emission
│   │   ├── backend_masm.c  #   Windows x64 MASM backend (ml64)
│   │   └── backend_gas.c   #   Linux backend (historical filename)
│   ├── utils.c/h           # Utilities (file I/O, diagnostics)
│   └── platform/           # Platform assemble+link layer
├── src/lib/                # System libraries (imported by library name)
│   ├── stdio.mtm           # Unified I/O API
│   ├── stdio_win.mtm       # Windows implementation
│   ├── stdio_linux.mtm     # Linux implementation
│   ├── memory.mtm          # Memory primitives and string views
│   ├── buffer.mtm          # Dynamic containers
│   ├── fileio.mtm          # File I/O
│   └── jsonc.mtm           # JSONC parser (import "jsonc";)
├── tests/                  # Test suites
├── examples/               # Sample programs
├── compiler/               # Self-hosted matumc compiler source
└── tools/                  # Pure Python 3 build/test/bootstrap/verify scripts
```

### 2.2 Compilation Pipeline

```
Source (.mtm)
    │
    ▼
Lexer (lexer)        → Token[]
    │
    ▼
Parser (parser)      → AST
    │
    ▼
Module Loader        → Merged AST (validates exports & isolates privates)
    │
    ▼
IR Lowering (irgen)  → Three-address code (TAC / IR)
    │
    ▼
Code Generator       → .asm / .s (x64_ir)
    │
    ▼
Assembler + Linker   → Executable
```

### 2.3 Dual-Frontend Architecture

Matum maintains both the C11 seed compiler (`src/`, `stage0`) and the self-hosted compiler (`compiler/`, `matumc`). For the authoritative live capability matrix, see `high-level-design.md` §3.

#### Namespace Isolation

Non-root module symbols (functions, globals, arrays, structs/classes, enums) are renamed before AST merge as `<normalized_module>__<name>` (`.`/`-` replaced by `_`), preventing collisions across modules while leaving the root module (`main`, `print`) unmangled.

Symbols from other modules are accessed either:
- Unqualified after `import "math.mtm";` (errors on ambiguity);
- Qualified after `import "math.mtm" as m;` using `::` (e.g., `m::add(...)`, `m::Point`, `Color::RED`).

### 2.4 Library Search Path

`import` accepts path form (`import "helpers.mtm";`) and library-name form (`import "stdio";`). Library search priority (first match wins):

1. `-L` / `--lib-path <dir>` (repeatable; `;` on Windows, `:` on POSIX)
2. `MATUM_LIB_PATH` environment variable
3. `--config <file.json>` (`"lib_paths"` array or `"lib_path"` string)
4. Built-in defaults: `src/lib`, `../src/lib`, `../../src/lib`, and `src/lib`/`../src/lib`/`lib` next to the executable.

`MATUM_RUNTIME` (full path to `stdio.mtm`) overrides search paths.

> **Name resolution separator (ADR-0017, Accepted, implemented)**: `::` is reserved for static qualified names (packages, modules, namespaces, types, aliases) and `.` is reserved for member access (instance fields and methods).

---

## 3. Compilation Pipeline

> Implementation internals moved to [`docs/implementation/compiler-internals.md`](../implementation/compiler-internals.md) §1.

## 4. Data Structures

> Implementation internals moved to [`docs/implementation/compiler-internals.md`](../implementation/compiler-internals.md) §2.

## 5. Lexer

### 5.1 Token Type Mapping

> Implementation internals moved to [`docs/implementation/compiler-internals.md`](../implementation/compiler-internals.md) §3.

### 5.2 Lexical Rules

```
Numbers:     [0-9](_?[0-9])* | 0[xX][0-9a-fA-F](_?[0-9a-fA-F])*
             | 0[oO][0-7](_?[0-7])* | 0[bB][01](_?[01])*
Identifiers: [a-zA-Z_][a-zA-Z0-9_]*
Strings:     "..." (escapes: \n, \t, \\, \", \r, \uXXXX, \UXXXXXXXX)
Comments:    // single-line comment to end of line
Whitespace:  space / tab / newline (skipped)
```

### 5.3 Keyword Recognition

The lexer scans an identifier and matches it against a keyword table (`keywords[]` in C; `TOK_*` globals in bootstrap).

### 5.4 Inline Assembly Text Capture

> Implementation internals moved to [`docs/implementation/compiler-internals.md`](../implementation/compiler-internals.md) §3.

## 6. Parser

### 6.1 Grammar Overview (EBNF)

```
program       := top_level*
top_level     := extern_decl | var_decl | func_def | array_decl
func_def      := type IDENT '(' params ')' block
params        := param (',' param)* | ε
param         := type IDENT ('[]')?
block         := '{' stmt* '}'
stmt          := var_decl | assign | if_stmt | while_stmt
               | return_stmt | expr_stmt | continue | break | asm_stmt
asm_stmt      := 'asm' ASM_TEXT (';')?
var_decl      := type IDENT ('=' expr)? ';'
               | type IDENT '[' NUMBER ']' ';'
assign        := IDENT '=' expr ';'
               | IDENT '[' expr ']' '=' expr ';'
if_stmt       := 'if' '(' expr ')' block ('else' block)?
while_stmt    := 'while' '(' expr ')' block
expr          := or_expr
or_expr       := and_expr ('||' and_expr)*
and_expr      := cmp_expr ('&&' cmp_expr)*
cmp_expr      := add_expr (('==' | '!=' | '<' | '<=' | '>' | '>=') add_expr)?
add_expr      := mul_expr (('+' | '-') mul_expr)*
mul_expr      := unary (('*' | '/') unary)*
unary         := '-' unary | primary
primary       := NUMBER | STRING | 'null'
               | 'address' '(' expr ')' | 'dereference' '(' expr ')'
               | 'cast' '(' type ',' expr ')'
               | 'to_int_type' '(' expr ')'
               | IDENT ('(' args ')' | '[' expr ']')? | '(' expr ')'
type          := primitive_type | 'pointer' '(' type ')'
```

### 6.2 Type System

| Type | Size | Notes |
|---|---|---|
| `int` | 4 bytes | Signed 32-bit integer |
| `char` | 1 byte | Legacy 1-byte integer (use `rune` for Unicode scalar values) |
| `String` | 16 bytes | Fat pointer slice `{ptr, len}` |
| `void` | - | No return value |
| `type[]` | 4×N bytes | Array (N elements) |
| `pointer(T)` | 8 bytes | Mutable raw pointer |
| `pointer(immut T)` | 8 bytes | Read-only raw pointer |
| `ref(T)` | 8 bytes | Read-only reference |
| `mut ref(T)` | 8 bytes | Mutable reference |

`const` is orthogonal to `immut`: `const` freezes the binding, while `immut` freezes the pointee (ADR-0033).

#### 6.2.1 Coexistence of Pointers and References (ADR-0033)

| Type | Mutability | Nullable | Arithmetic | Write-Through |
|---|---|---|---|---|
| `ref(T)` | Read-only ref | No | No | Forbidden |
| `mut ref(T)` | Mutable ref | No | No | Allowed |
| `pointer(T)` | Mutable raw ptr | Yes (`null`) | Yes | Allowed |
| `pointer(immut T)` | Read-only raw ptr | Yes (`null`) | Yes | Forbidden |

References reuse the 8-byte pointer lowering path with zero backend changes. Creation uses safe `borrow(x)` / `borrow_mut(x)`; dereference uses explicit `dereference(r)` (safe on refs, `unsafe` on raw pointers). `pointer(T)` → `pointer(immut T)` widens implicitly; the reverse requires explicit `cast`.

### 6.3 Operator Precedence (Low to High)

```
1. ||                  logical OR
2. &&                  logical AND
3. == != < <= > >=     comparison
4. + -                 add / subtract
5. * / %               mul / div / mod
6. - (unary)           negation
```

---

## 7. Code Generator

> Implementation internals moved to [`docs/implementation/compiler-internals.md`](../implementation/compiler-internals.md) §4 (authoritative stage and ABI contracts in [`docs/low-level-design.md`](../low-level-design.md)).

## 8. Bootstrap Process

> Execution steps moved to [`docs/implementation/compiler-internals.md`](../implementation/compiler-internals.md) §5; full guide in [`docs/reference/bootstrap-guide.md`](../reference/bootstrap-guide.md).

## 9. Runtime System

### 9.1 Standard Library Layout

```
lib/
├── stdio.mtm          # Unified platform-neutral I/O API
├── stdio_win.mtm      # Windows backend
└── stdio_linux.mtm    # Linux backend
```

### 9.2 External Dependencies (Windows)

| Library | Purpose |
|---|---|
| `kernel32.lib` | Windows API (`SetConsoleCP`, etc.) |
| `libcmt.lib` | C runtime (`_write`, `_read`, `printf`) |
| `libvcruntime.lib` | VC++ runtime |
| `oldnames.lib` | POSIX compatibility layer |

### 9.3 Built-In Registration & 10. Key Implementation Details

> Moved to [`docs/implementation/compiler-internals.md`](../implementation/compiler-internals.md) §6.

## Appendix: File Index and Test Coverage

> Source map: [`docs/getting-started.md`](../getting-started.md) §3; live coverage and numbers: [`docs/development-status.md`](../development-status.md) and [`docs/traceability.md`](../traceability.md).
