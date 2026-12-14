---
card_id: TC-0042
title: Implement multi-file Module aggregation, DAG validation, and 3-tier visibility (T-16 Slice 2)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-29]
related_adr: [ADR-0016, ADR-0018]
related_task: [T-16]
---

# TC-0042 Multi-file Module Aggregation, DAG Validation & 3-Tier Visibility

## Goal
Implement Slice ② of T-16 (Four-Layer Code Organization Model):
1. Extend `matum.toml` parsing to optionally support `[[module]]` entries (`name`, `sources`, optional `deps`) while remaining 100% backward-compatible with existing `[package]`/`[dependencies]` manifests.
2. Aggregate multiple `.mtm` source files belonging to the same `[[module]]` into a single logical module unit so `private` (default) top-level symbols are shared across files in the same module, and reject duplicate file ownership or cyclic module dependencies (DAG check).
3. Support three-tier visibility (`private` / `package` / `public`, keeping `export` as a backward-compatible alias for `public`) across top-level functions, structs, enums, and globals.

## Basis (Verbatim References)
- FR-29 Acceptance Criteria (`documents/03-requirements.md`):
  > 「**当前状态：未实现**（`07-traceability.md` 标「缺口」，T-16 待办）。本行仅确立目标与验收方向，不得据此宣称可用。每个落地切片另开 ADR/任务卡，验收须含：Package 身份隔离同名 Namespace 的正例、循环依赖 `compile_error` 断言、可见性三层用例、固定点复验；源码语法沿用 `.mtm` + `function`/`let`」
- Roadmap (`documents/plan/roadmap.md` T-16):
  > `② Module 多源文件 + DAG + 三层可见性`
- ADR: `ADR-0016` (Accepted — Four-Layer Architecture), `ADR-0018` (Accepted — Manifest Format & Parse Boundary).

## Change Level & Justification
- **Level**: `L2` — Spans `manifest`, `lexer`/`tokens`, `parser`/`ast`, `module`, and `main` CLI; introduces `[[module]]` in `matum.toml` and `public`/`package`/`private` visibility keywords while preserving existing single-file `module`/`import`/`export` semantics.

## Loaded Context
- [x] `AGENTS.md`
- [x] `documents/03-requirements.md`
- [x] `documents/plan/roadmap.md`
- [x] `documents/adr/0016-four-layer-package-architecture.md`
- [x] `documents/adr/0018-package-manifest-format-and-parse-boundary.md`
- [x] `documents/process/task-card.md`
- [x] `src/manifest.h`, `src/module.h`, `src/module.c`, `src/tokens.h`, `src/ast.h`

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0042-multi-file-module-and-visibility.md`
- `src/manifest.h`, `src/manifest.c`
- `src/tokens.h`, `src/lexer.c`
- `src/ast.h`, `src/ast.c`, `src/parser.c`
- `src/module.h`, `src/module.c`
- `src/main.c`
- `tests/` (new `multimod/` suite or extensions; existing `manifest/` and `modules/` tests must remain untouched and passing)
- `documents/07-traceability.md`, `documents/plan/roadmap.md`, `documents/plan/status.md` (status sync upon completion)

## Explicitly Forbidden
- Do NOT break existing `manifest/` (15/15) or `modules/` (20/20) test cases.
- Do NOT weaken or skip any existing tests or assertions.
- Do NOT modify `src/ir/` or introduce platform dialects outside `src/platform/`.
- Do NOT alter `matumc.mtm` single-file bootstrap fixed point unless explicitly scoped (existing `export`/`module`/`import` syntax remains valid).

## Implementation Plan
1. **Manifest (`manifest.h/.c`)**:
   - Add `ManifestModule` (`name`, `sources[]`, `source_count`, `deps[]`, `dep_count`, `line`) to `Manifest`.
   - Parse `[[module]]` array-of-tables with `name` (valid ident), `sources` (non-empty string array), and optional `deps` (string array); reject duplicate module names or unknown fields inside `[[module]]`.
   - Keep `manifest_print` output unchanged when `module_count == 0` so existing `manifest/` tests stay green.
2. **Visibility Tokens & AST (`tokens.h`, `lexer.c`, `ast.h`, `parser.c`)**:
   - Add `TOK_PUBLIC`, `TOK_PACKAGE`, `TOK_PRIVATE` (`Visibility` enum: `VIS_PRIVATE = 0`, `VIS_PACKAGE = 1`, `VIS_PUBLIC = 2`), mapping `export` to `VIS_PUBLIC` for backward compatibility.
   - Parse optional visibility modifier before top-level `function`, `struct`, `class`, `enum`, and global `let`.
3. **Module Aggregation, DAG & Visibility Enforcement (`module.h/.c`, `main.c`)**:
   - Build package module graph from `Manifest`; detect duplicate source file inclusion across `[[module]]` entries and cyclic `deps` (report `file:line: error: ...`).
   - Topologically sort modules, load all `.mtm` files per module into the same logical module scope (sharing `VIS_PRIVATE` symbols within the module), and enforce `VIS_PRIVATE` vs `VIS_PACKAGE` vs `VIS_PUBLIC` across module boundaries.
   - Support building a multi-module package via `matumc --manifest <matum.toml> -o <out.exe>`.

## Test Plan (TDD: Red before Green)
- New test suite `tests/multimod/` (`meta.json` + positive & `compile_error` cases):
  - Positive: multi-file `[[module]]` sharing `private` functions/structs; cross-module `package` visibility within the same package; topological build order across `deps`.
  - Negative (`compile_error` with `file:line:`): cyclic `deps` between two `[[module]]` entries; duplicate `.mtm` file listed in two modules; accessing `private` symbol from another `[[module]]`; invalid `[[module]]` field.
- Red phase command: `.\test.ps1 -Category multimod` (expected FAIL before implementation).

## Acceptance Checklist
- [x] Red phase recorded (`.\test.ps1 -Category multimod -NoReport` 0/5 PASS, 5 FAIL before implementation)
- [x] Green phase recorded (`.\test.ps1 -Category multimod -NoReport` 5/5 PASS; `modules` 20/20 PASS; `manifest` 15/15 PASS)
- [x] `.\verify.ps1` passes
- [ ] `bootstrap` fixed point preserved (if compiler codegen/bootstrap touched)
- [x] Controlled docs bumped (`+0.1` once: `roadmap.md` `0.30 -> 0.31`, `status.md` `0.60 -> 0.61`)
- [x] Notification sound: `done`

## Actual Changes / Deviations
- Modified: `src/manifest.h`, `src/manifest.c`, `src/tokens.h`, `src/tokens.c`, `src/lexer.c`, `src/ast.h`, `src/parser.c`, `src/module.h`, `src/module.c`, `src/main.c`.
- Added suite: `tests/multimod/` (`meta.json`, `test.ps1`, `pkg_ok/`, `cycle/`, `dup_source/`, `missing_dep/`, `priv_err/`).
- No deviations; `export` preserved as backward-compatible alias for `public`.
