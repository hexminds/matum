---
card_id: TC-0358
title: Fix BUG-163: exact byte length for str literals in stage0 and 16-byte {ptr, len} str in self-hosted compiler
level: L2
status: Done
owner: funnyddq
created: 2027-01-01T20:34:00+08:00
related_fr: []
related_adr: [ADR-0065]
related_task: []
---

# TC-0358 — Fix BUG-163: Embedded NUL in `str` Literals (Stage0 & Self-Hosted)

## 1. Goal

Fix `BUG-163` so that `str` literals containing embedded `\0` / `\u0000` / `\U00000000` preserve their exact UTF-8 byte length across both frontends (`matumc-stage0` and self-hosted `bootstrap/matumc`), returning O(1) `.len` per `ADR-0065` (e.g. `let s: str = "a\u0000bc"; return s.len;` returns `4`).

## 2. Five-Element Design Plan

1. **Changes & files**:
   - Stage0 (C11): `src/tokens.h`, `src/tokens.c`, `src/lexer.c`, `src/ast.h`, `src/ast.c`, `src/parser.c`, `src/ir/ir.h`, `src/ir/ir.c`, `src/ir/irgen.c`, `src/ir/ssa.c`, `src/backend/x64_ir.c`.
   - Self-hosted (Matum): `compiler/src/codegen_x64.mtm` (and `compiler/src/codegen_ctx.mtm` / `codegen_abi.mtm` / `codegen_data.mtm` as required by `TY_STR()` sites).
   - Tests: `tests/utf8_types/` (embedded `\0` / `\u0000` happy path, boundary, and parameter/return cases).
   - Records: `tracking/bug-log.md` (`BUG-163` → `Fixed`).
2. **Technical approach**:
   - **Stage0**: Add `int value_len;` (`-1` = fallback to `strlen` for internal C-string callers) to `Token`, `ASTNode`, and `IrLit`. Preserve decoded byte count `i` in `lexer.c`, propagate through `parser.c` → `irgen.c` → `ssa.c` (`ir_add_string_len`), deduplicate by `(len, memcmp)` and copy via `malloc(len + 1) + memcpy`. Replace `strlen(lit->value)` in `src/backend/x64_ir.c` with `lit->len` while still appending a trailing `0` byte in `.rdata` for `cstr` / C interop compatibility.
   - **Self-hosted (Option A)**: Align `TY_STR()` with the 16-byte `{ptr, len}` fat-pointer layout specified by `ADR-0065` (matching `TY_STRING()`), and emit O(1) length load for `str.len` instead of the runtime NUL-scan loop.
3. **Compatibility & impact**:
   - `cstr` / `c"..."` (ADR-0079, embedded NUL already rejected) and `String` behavior remain unchanged.
   - `ir_add_string(p, s)` remains as a wrapper calling `ir_add_string_len(p, s, -1)`.
   - Must pass `matumc-stage2 == matumc-stage3` SHA-256 fixed point and full self-hosted test suite.
4. **Rejected alternative**:
   - Rejecting embedded `\0` / `\u0000` in `str` literals contradicts `ADR-0065` Decision 1 (non-NUL-terminated `str`).
   - Folding literal lengths only (Option B) leaves `str` parameters/returns NUL-scanned and was rejected in favor of Option A.
5. **Verification & expected results**:
   - Per `ADR-0065`, `"a\u0000bc".len` and `let s: str = "a\u0000bc"; return s.len;` return `4` on both `matumc-stage0` and `bootstrap/matumc`.
   - `python tools/verify.py --bootstrap` exits `0` (gates + stage0 build/tests + stage1→2→3 fixed point + self-hosted full tests).

## 3. Acceptance Criteria

- [x] Stage0 preserves exact byte length for `\0` / `\u0000` / `\U00000000` in `str` literals through `Token` → `ASTNode` → `IrLit` → `x64_ir`.
- [x] Self-hosted compiler represents `TY_STR()` as 16-byte `{ptr, len}` and emits O(1) `.len` (no NUL-scan loop).
- [x] New tests in `tests/utf8_types/` cover direct literal, local variable, empty/trailing-NUL, and function param/return.
- [x] `python tools/verify.py --bootstrap` exits `0` with 0 failures and binary fixed point.
- [x] `tracking/bug-log.md` marks `BUG-163` as `Fixed`.

## 4. Actual Changes / Verification Evidence

- Stage0 (`src/`): Added `literal_len` / `value_len` / `len` (`-1` fallback to `strlen`) to `Token`, `ASTNode`, and `IrLit`; added `token_new_len`, `ast_new_string_len`, and `ir_add_string_len` (`(len, memcmp)` dedup + `memcpy`); preserved `len` in `src/ir/ssa.c` metadata copy; replaced `strlen` in `src/backend/x64_ir.c`.
- Incidental blocker fixed inline in `src/codegen.c` (`codegen_splice_ssa_funcs`): synced newly appended string literals from `ssa_ir->strings[base->string_count..]` into `base` via `ir_add_string_len`. Previously `ssa_lower_to_ir_with_meta` appended `"index out of bounds"` (`base=49, ssa=50`), causing `x64_emit_program` to read past `base->strings` and AV (`0xC0000005`) on `x64_os` / `kernel.mtm`.
- Self-hosted (`compiler/src/codegen_x64.mtm`): Option A — added `is_pair_ty(t)` helper (`is_128_ty(t) || t == TY_STR()`), set `prim_size_span("str") = 16`, coerced `AST_STRING()` to `(rax = ptr, rdx = decoded_str_len)` in `emit_expr_as_type(..., TY_STR())`, replaced `str.len` NUL-scan loop with O(1) `mov rax, rdx`, updated `String::as_str()` to return `(rax = ptr, rdx = len)`, and updated local load/store/assign/defer-return/Win64 & SysV param/arg marshaling to use `is_pair_ty`.
- Tests: added `tests/utf8_types/test_str_embedded_nul.mtm` and registered it in `tests/utf8_types/test.py` (`4\n5\n0\n1\n4\n4\n4\n4`).
- `python tools/verify.py --bootstrap` → `VERIFY OK` (204.11s):
  - All 9 gates `PASS` (`clang_format` 12 files).
  - `build (stage0)`: `build/release/matumc-stage0.exe`.
  - `bootstrap (stage1→2→3)`: 28 modules, `matumc-stage2.exe == matumc-stage3.exe -> matumc.exe`, SHA-256 `D0D109DD24B3B993F16328BC4C142F3718F425BEA9CEFD2DF2957179EA96C35A` (86.86s).
  - `test (stage0)`: 63 suites, `1195/1195 passed`, 0 failed (`utf8_types` 20/20, `x64_os` 16/16).
  - `test (self-hosted)`: 63 suites, `926/926 passed`, 0 failed (`utf8_types` 20/20, `x64_os` 8/8).
