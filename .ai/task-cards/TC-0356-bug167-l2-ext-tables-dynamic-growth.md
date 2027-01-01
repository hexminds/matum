---
card_id: TC-0356
title: Fix BUG-167: dynamic realloc growth for L2 ext_* symbol tables
level: L2
status: Done
owner: funnyddq
created: 2027-01-01T20:05:00+08:00
bug: BUG-167
requirements: [FR-27]
---

# TC-0356 — Fix BUG-167: Dynamic `realloc` Growth for L2 `ext_*` Symbol Tables

## 1. Goal

Resolve open defect `BUG-167`: in the L2 self-hosted compiler (`compiler/src/codegen_ctx.mtm` and `compiler/src/codegen_x64.mtm`), four external symbol tables still use fixed capacities (`256` / `512`) and silently drop entries when full:

1. `cg.ext_offs` / `cg.ext_lens` / `cg.ext_mods` (`cg.ext_count`, previously capped at `512`)
2. `cg.ext_data_offs` / `cg.ext_data_lens` / `cg.ext_data_mods` (`cg.ext_data_count`, previously capped at `256`)
3. `cg.ext_decl_*` (`cg.ext_decl_count`, previously capped at `256`)
4. `el_ext_offs` / `el_ext_lens` / `el_ext_sizes` (`el_ext_count`, previously capped at `256`)

Replace all four fixed caps with `realloc` doubling growth following the established `TC-0163` / `TC-0218` `ctx_sr_ensure_*_cap` pattern, emitting a unified `diag::diag_error(0, 0, "out of memory growing ...")` diagnostic if allocation fails.

## 2. Five-Element Design Plan

### 2.1 Changes and Whitelist Files

- `compiler/src/codegen_ctx.mtm`:
  - Add `ext_cap: i32;`, `ext_data_cap: i32;`, `ext_decl_cap: i32;` to `CodegenCtx`.
  - Add `ctx_cg_ensure_ext_cap`, `ctx_cg_ensure_ext_data_cap`, `ctx_cg_ensure_ext_decl_cap`.
- `compiler/src/codegen_x64.mtm`:
  - Add `el_ext_cap: i32 = 0;` next to `el_ext_count`.
  - Initialize `el_ext_cap = 256`, `cg.ext_cap = 256` (intentionally `256` so the 28-module self-host build exercises `256 -> 512` growth immediately), `cg.ext_data_cap = 256`, `cg.ext_decl_cap = 256`.
  - Replace all four fixed-cap `if (count < 256/512)` guards with dynamic growth checks.
- `tests/limits/test.py`:
  - Add `limits/test_many_externs` compiling a generated `.mtm` source with 300 `extern function` declarations/calls and 300 `extern let` declarations/reads via `-S -c <out_asm>`, asserting that `ext_fn_299` and `ext_var_299` appear in the emitted assembly (no silent truncation).
- `.ai/bug-log.md`: mark `BUG-167` as `Fixed` after verification.
- Closeout: new `.ai/sessions/` handoff and refreshed `.ai/` indices.

### 2.2 Technical Approach

- Reuse the exact doubling `realloc` pattern from `ctx_sr_ensure_*_cap` in `compiler/src/codegen_ctx.mtm`.
- Keep old pointers intact if any `realloc` returns `null`, report OOM via `diag::diag_error`, and return `-1` so callers abort inserting without corrupting memory or silently dropping symbols.

### 2.3 Compatibility and Impact

- No language, ABI, IR, or CLI contract changes.
- Only affects L2 compiler internal table allocation; eliminates silent `EXTERN` dropping when a module references more than 256 external functions/data symbols/declarations.

### 2.4 Rejected Alternatives and Rationale

- **Simply bumping constants (`256 -> 1024`)**: rejected because it only postpones the exact same silent truncation failure as `codegen_x64.mtm` and user code grow.

### 2.5 Verification Method and Expected Value Source

- `python tools/test.py -c limits` (C11)
- `python tools/test.py -c limits --compiler bootstrap/matumc.exe` (L2, after bootstrap)
- Final verdict: `python tools/verify.py --bootstrap` exits `0` with binary fixed point `matumc-stage2.exe == matumc-stage3.exe` and 0 unexpected failures.

## 3. Acceptance Criteria

- [x] No fixed `256`/`512` cap remains on `cg.ext_*`, `cg.ext_data_*`, `cg.ext_decl_*`, or `el_ext_*`.
- [x] `limits/test_many_externs` passes on both C11 and L2 (300 extern functions + 300 extern lets emitted without truncation).
- [x] `python tools/verify.py --bootstrap` exits `0`.
- [x] `BUG-167` updated to `Fixed` in `.ai/bug-log.md`.

## 4. Measured Verification Results

- `python tools/verify.py --bootstrap` → `VERIFY OK` (exit `0`, total `193.89s`):
  - Gates: `check_docs`, `doc_version`, `check_copyright`, `check_drift`, `gen_ai_index`, `check_context_budget`, `docs_site_selftest`, `docs_site` all `[PASS]`.
  - `build (stage0)`: `[PASS]` (`1.68s`).
  - `bootstrap (stage1→2→3)`: `[PASS]` (`56.83s`, 28 modules, binary fixed point `matumc-stage2.exe == matumc-stage3.exe -> matumc.exe`, SHA256 `303DA7BD98BDCAA3B2658F76ABFCEB516E0646FF43AD2EBD7214584500396C6E`). Note: `cg.ext_cap` starts at `256`, so the 28-module self-host build directly exercises `256 -> 512` doubling.
  - `test (stage0)`: **63/63 suites, 1194/1194 passed, 0 failed** (`limits 10/10`).
  - `test (self-hosted)`: **63/63 suites, 925/925 passed, 0 failed** (`limits 9/9`).
