---
card_id: TC-0044
title: Logical namespace decoupling, contextual use imports, and cross-module globals (T-16 Slice 3)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-29]
related_adr: [ADR-0016, ADR-0017]
related_task: [T-16]
---

# TC-0044 Logical `namespace`, Contextual `use`, & Cross-Module Globals

## Goal
Implement Slice ③ of T-16 (decoupling logical namespaces from physical `[[module]]` units):
1. Add `namespace a::b;` declaration (backward-compatible with `module name;`) allowing multiple `[[module]]` units to contribute symbols into the same logical namespace.
2. Add contextual `use a::b::sym [as alias];` and `use a::b [as alias];` imports without breaking existing identifiers named `use` (e.g. `tests/limits/test_many_literals.mtm`).
3. Support cross-`.obj` references to `public`/`package` global scalar variables (`EXTERN matum_g_<sym>:QWORD`).

## Basis (Verbatim References)
- FR-29 Acceptance Criteria (`documents/03-requirements.md`):
  > 「每个落地切片另开 ADR/任务卡，验收须含：Package 身份隔离同名 Namespace 的正例、循环依赖 `compile_error` 断言、可见性三层用例、固定点复验；源码语法沿用 `.mtm` + `function`/`let`」
- Next-Gen Architecture Blueprint (`documents/design/next-gen-architecture.md` v0.4 §3.1):
  > `Multiple modules (e.g., arch_x86_64 and arch_riscv64) may contribute to the same logical namespace (e.g., kernel::arch::mmu).`

## Change Level & Justification
- **Level**: `L2` — Extends `tokens`/`lexer`, `ast`/`parser`, `module`, `irgen`, and `backend` (`x64_ir`/`backend_masm`).

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/design/next-gen-architecture.md`
- [x] `src/tokens.h`, `src/lexer.c`, `src/ast.h`, `src/parser.c`, `src/module.c`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0044-logical-namespace-and-use.md`
- `src/tokens.h`, `src/tokens.c`, `src/lexer.c`
- `src/ast.h`, `src/ast.c`, `src/parser.c`
- `src/module.c`
- `src/ir/ir.h`, `src/ir/irgen.c`
- `src/backend/backend.h`, `src/backend/backend_masm.c`, `src/backend/x64_ir.c`
- `tests/multimod/`
- `documents/plan/roadmap.md`, `documents/plan/status.md`

## Explicitly Forbidden
- Do NOT break `tests/limits/` (`function use(...)`), `tests/modules/` (20/20), or `bootstrap` fixed point.
- No target dialects in `src/ir/`.

## Test Plan (TDD: Red before Green)
- Add `tests/multimod/ns_use/` (`matum.toml` with `mod_a`, `mod_b` both contributing to `namespace demo::math;`, plus `app` using `use demo::math::add;` and `use demo::math::scale_val;` and `demo::math::mul_by_scale(...)`).
- Red phase command: `.\test.ps1 -Category multimod -NoReport` (fails on `namespace` / `use`).

## Acceptance Checklist
- [x] Red phase recorded (`.\test.ps1 -Category multimod -NoReport` 7/8 PASS, `multimod/namespace_use` FAIL before implementation)
- [x] Green phase recorded (`.\test.ps1 -Category multimod -NoReport` 8/8 PASS; `limits` 5/5 PASS)
- [x] `.\verify.ps1` passes
- [x] Notification sound: `done`

## Actual Changes / Deviations
- Modified: `src/tokens.h`, `src/tokens.c`, `src/lexer.c`, `src/ast.h`, `src/ast.c`, `src/parser.c`, `src/module.c`, `src/ir/ir.h`, `src/ir/irgen.c`, `src/backend/backend.h`, `src/backend/backend_masm.c`, `src/backend/x64_ir.c`.
- Added `tests/multimod/ns_use/` and `multimod/namespace_use` in `tests/multimod/test.ps1`.
- Synced `documents/plan/roadmap.md` (`0.32 -> 0.33`) and `documents/plan/status.md` (`0.62 -> 0.63`).
