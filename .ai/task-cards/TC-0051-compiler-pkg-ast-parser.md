---
card_id: TC-0051
title: Implement T-17 Phase 2 ast and parser modules in compiler/
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-10, FR-29]
related_adr: [ADR-0016, ADR-0017]
related_task: [T-17]
---

# TC-0051 `compiler/` AST Pool & Recursive-Descent Parser (`T-17` Phase 2)

## Goal
Extend `compiler/` (`T-17` Phase 2) with arena-allocated AST nodes and a recursive-descent parser capable of parsing real multi-module Matum source files:
1. `compiler/src/tokens.mtm` & `lexer.mtm`: full punctuation and 1-/2-char operator tokens (`==`, `!=`, `<=`, `>=`, `&&`, `||`, `::`, etc.).
2. `compiler/src/ast.mtm`: dynamic `AstPool` (`malloc`/`realloc`/`free`) with index-based `AstNode`s and parent-child linked lists.
3. `compiler/src/parser.mtm`: recursive-descent parser for top-level declarations (`namespace`, `import`, `use`, `public`/`package`/`private`, `extern`, `function`, `struct`, `let`), statements (`let`, `let _ =`, `if`/`elseif`/`else`, `while`, `return`, `break`, `continue`, `defer`, assignments, calls), and expressions with operator precedence.
4. `compiler/src/main.mtm` & `compiler/matum.toml`: wire `ast` and `parser` modules into `driver` and report AST node/declaration counts + syntax diagnostics.

## Basis
- `documents/plan/roadmap.md` (`M5 / T-17` Phase 2).

## Change Level & Justification
- **Level**: `L2` — Extends `compiler/` package, `tests/compiler_pkg/`, and `documents/plan/status.md`.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md`
- [x] `compiler/matum.toml`, `compiler/src/tokens.mtm`, `compiler/src/lexer.mtm`, `compiler/src/main.mtm`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0051-compiler-pkg-ast-parser.md`
- `compiler/`
- `src/ir/irgen.c` (fix `AST_EXTERN_DECL` struct-by-value check so `pointer(Struct)` returns are allowed)
- `tests/compiler_pkg/`
- `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break existing tests or `bootstrap.ps1` fixed point.

## Test Plan
- Extend `tests/compiler_pkg/`:
  - `compiler_pkg/build_pkg`: builds `compiler/matum.toml` cleanly.
  - `compiler_pkg/parse_hello`: parses `tests/basics/HelloWorld.mtm` and verifies token count, AST node count, top-level decls, and function count.
  - `compiler_pkg/parse_self`: parses `compiler/src/main.mtm` itself (using `namespace`, `use`, `defer`, `struct`, `while`, `elseif`, `address`, `dereference`, `cast`).
  - `compiler_pkg/lex_err_string` & `compiler_pkg/parse_err_syntax`: verifies syntax error reporting and non-zero exit code.

## Acceptance Checklist
- [x] `.\test.ps1 -Category compiler_pkg -NoReport` passes all cases.
- [x] `.\verify.ps1` passes completely (`VERIFY OK`).
- [x] `documents/plan/status.md` bumped and synced.
