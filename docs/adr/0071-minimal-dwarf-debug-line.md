---
title: Minimal DWARF .debug_line Contract via Tatum Source Markers (CM-10)
adr_id: ADR-0071
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# ADR-0071 Minimal DWARF `.debug_line` Contract via Tatum Source Markers (`CM-10`)

## Status

`Accepted` (2026-12-31 user approved; S1 implementation tracked by `TC-0336`).

## Background and Problem

1. **Debugger usability gap**: `matum` currently emits x86-64 assembly without source-line markers, and `src/main.c` / `src/platform/` do not expose or forward `-g` / `--debug-info` to `tatum`. As a result, ELF64 binaries produced by `matum` cannot be stepped by `.mtm` source line in GDB.
2. **Existing capability in `tatum` (read-only audit)**: Inspection of sibling repo `tatum` shows it **already implements** debug-section emission behind `-g` / `--debug-info`:
   - `tatum/src/lang_ir.c:505` (`lang_srcmark_parse`): parses `%line <line> "<file>"` source markers into `LangSrcMap`.
   - `tatum/src/lang_ir.c:106` (`lang_ir_debug_line`): resolves each statement's source line via `ir->srcmap`.
   - `tatum/src/dwarf.c:239,337,380` (`emit_line`, `dwarf_emit_elf`, `dwarf_emit_macho`): emits DWARF 3 `.debug_info`, `.debug_abbrev`, `.debug_line`, and `.debug_aranges` for ELF (and DWARF 2 for Mach-O).
   - `tatum/src/codeview.c`: emits COFF CodeView line info for Win64.
3. **Known single-file limitation in `tatum`'s line table**: `tatum/src/dwarf.c:256-260` currently records a single `name` in the DWARF `file_names` header table per object file. Per-module `.obj` compilation in `matum` fits this constraint cleanly, while merged multi-file single-TU assembly would need a follow-up `tatum` inbox request if multi-file line tables are desired.
4. **Existing line metadata in `matum`**: `src/ir/ir.h:171` already carries `int line;` on `IRInstr` (currently populated primarily for `IR_ASM` and `panic`/trap paths).

## Constraints

- **I-04 (External assembler and linker)**: `matum` must **not** hand-roll DWARF/CodeView binary sections; all object-level debug sections remain emitted by `tatum`.
- **I-05 (Determinism)**: Default builds (without `-g`) must emit **byte-identical** assembly and preserve L2 bootstrap fixed-point SHA256. With `-g`, debug markers must be deterministic (relative/normalized source path, no timestamps or random IDs).
- **I-06 / P-06 (No extra dependencies)**: Zero new libraries or external tools required beyond the existing `tatum` toolchain and optional GDB during manual/Linux verification.
- **Cross-repo boundary (Redline 11)**: `tatum` is read-only from this repo; any future multi-file `file_names` table extension must go through `tatum/.ai/inbox/`.

## Alternatives Considered

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **Option A (Recommended)**: Propagate `line` in `matum` IR, emit `%line <line> "<file>"` when `-g` is set, and pass `-g` to `tatum` | Reuses `tatum`'s tested DWARF 3 / DWARF 2 / CodeView emitters; preserves I-04; minimal surface in `matum`; zero changes to default (non-`-g`) output | Single-TU multi-file assembly maps to one header `file_names` entry until `tatum` extends `emit_line`; GAS/NASM direct backends are out of scope for v1 | **Recommended** |
| **Option B (Rejected)**: Emit raw `.section .debug_line` bytes directly from `matum` | Full control over DWARF encoding without relying on `tatum` | Duplicates `tatum/src/dwarf.c`, violates the spirit of I-04, high maintenance burden across ELF/Mach-O/COFF | Rejected |
| **Option C (Rejected)**: Emit GAS-only `.file`/`.loc` directives | Familiar syntax for GNU `as` | Does not match `tatum`'s `%line` parser (`lang_srcmark_parse`), fragments Linux/macOS/Windows debug story | Rejected |

## Proposed Decision and Rationale

1. **CLI flag**: Add `-g` (alias `--debug-info`) to `matum` C11 CLI (`src/main.c`). Default is off.
2. **IR line propagation**: Populate `IRInstr.line` (and copy it through `SsaInstr` / `ssa_lower_to_ir` when `-O1` is active) for statement-level lowering (`IR_ASSIGN`, `IR_STORE`, `IR_CALL`, `IR_RETURN`, `IR_BR`, `IR_COND_BR`, `IR_BOUNDS_CHECK`, etc.). When a line is unknown, keep `0` and emit no marker.
3. **Assembly marker emission**: In `tatum` dialect output, when `-g` is enabled and `cur_line != last_emitted_line && cur_line > 0`, emit:
   ```asm
   %line <line> "<normalized-file>"
   ```
   Deduplicate consecutive instructions with the same line. Do not emit `%line` when `-g` is off or during peephole passes (wait: peephole must preserve `%line` lines or treat them as non-eliminable line anchors, or emit markers without breaking instruction-pair matching).
4. **Platform forwarding**: When `-g` is set and the assembler backend is `tatum`, forward `-g` to the `tatum` invocation in `src/platform/`. For non-`tatum` assemblers, warn or reject `-g` explicitly instead of silently dropping debug info.
5. **Peephole interaction**: In `src/backend/x64_common.c` (`x64_peephole_optimize`), `%line` directives must be skipped cleanly (not treated as instructions and not merged across jumps) so `-O1 -g` stays safe.
6. **Phased rollout**:
   - **S1**: C11 `-g` flag + `IRInstr.line` propagation (non-SSA / `-O0` first) + `%line` emission + `tatum -g` forwarding + unit test asserting `%line` output and ELF `.debug_line` section presence.
   - **S2**: `-O1 -g` (`SsaInstr.line` propagation + peephole preservation) + Linux GDB breakpoint/backtrace smoke test.
   - **S3 (optional, cross-repo)**: If multi-file merged TU debugging is needed, file a `tatum/.ai/inbox/` note requesting multi-entry `file_names` support in `tatum/src/dwarf.c`.

## Positive and Negative Examples

### Positive: `matum` emits `%line` markers consumed by `tatum -g`

```asm
; matumc -g -O0 foo.mtm (tatum dialect)
%line 4 "foo.mtm"
    mov rax, 42
%line 5 "foo.mtm"
    add rax, 1
    ret
```

With `tatum -g` assembling this into ELF64, `tatum/src/dwarf.c` emits `.debug_line` mapping each instruction offset to lines 4 and 5 of `foo.mtm`.

### Negative: Hand-rolling raw DWARF bytes or emitting `%line` by default

```asm
; BAD 1: violates I-04 by duplicating tatum's DWARF encoder inside matum
.section .debug_line,"",@progbits
    .long ...

; BAD 2: emitting %line when -g is NOT requested (breaks I-05 byte-identical baseline)
%line 4 "foo.mtm"
    mov rax, 42
```

## Negative Consequences

- Enabling `-g` slightly increases intermediate `.asm` size and disables cross-line peephole fusions where a `%line` anchor sits between two instructions.
- Line numbers under `-O1` (inlining / DCE / strength reduction) are best-effort (first-line mapping), matching standard compiler expectations.

## Review Triggers

Revisit this ADR if any of the following occur:
1. A requirement arises for variable/type DWARF info (`.debug_info` DIEs for locals/structs), not just `.debug_line` stack traces.
2. Merged multi-file single-TU debugging hits `tatum/src/dwarf.c`'s single-file `file_names` header limitation.
3. L2 self-hosted compiler (`compiler/src/`) is required to support `-g` (open a separate L2 card after `CM-12` / `CM-20`).

## Invariant Compliance

- **I-01～I-03**: Unchanged (no language semantics or IR dialect leak; `%line` is only emitted in `src/backend/` / `src/platform/` when targeting `tatum`).
- **I-04**: Compliant (all DWARF/CodeView encoding stays inside `tatum`).
- **I-05**: Compliant (default non-`-g` output is byte-identical; `-g` output is deterministic).
- **I-06～I-12**: Compliant.

## Related References

- `docs/plan/compiler-maturity-plan.md` (`CM-10`)
- `docs/adr/0006-external-assembler-linker.md`
- `tatum/src/lang_ir.c` (`lang_srcmark_parse`, `lang_ir_debug_line`)
- `tatum/src/dwarf.c` (`emit_line`, `dwarf_emit_elf`, `dwarf_emit_macho`)
