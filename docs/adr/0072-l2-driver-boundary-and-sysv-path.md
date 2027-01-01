---
title: L2 Driver Boundary (NP-15) and Elimination of convert_masm_to_linux Shim (CM-12)
adr_id: ADR-0072
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0072 L2 Driver Boundary (`NP-15`) and Elimination of `convert_masm_to_linux` Shim (`CM-12`)

## Status

`Accepted` (2026-12-31 user approved; implementation slices S1→S3 tracked separately under `CM-12`).

## Background and Problem

Two tightly coupled architectural debts remain in the self-hosted L2 compiler (`compiler/src/`):

1. **MASM-to-Linux text-rewriting shim (`CM-12` / `ADR-0053` Decision 11)**:
   - `compiler/src/codegen_x64.mtm` emits MASM-flavored assembly unconditionally and then post-processes the full text buffer through `codegen_target::convert_masm_to_linux()` (`compiler/src/codegen_target.mtm:579`) when `--target=linux-x64` is selected (and similarly `convert_masm_to_darwin()` for macOS).
   - Because of this architecture, `ADR-0053` Decision 11 (Model C) explicitly pinned L2's `g_default_abi` to **Win64** even on `--target=linux-x64`. Consequently, L2-compiled Linux binaries do not follow the native System V AMD64 default ABI (`"C"` = SysV), cannot interoperate safely with system C/GCC libraries, and rely on hand-maintained symbol-filtering shims (`is_linux_shim_sym`).
   - Meanwhile, the C11 frontend (`src/backend/`) already models dialect and calling convention orthogonally (`BackendAbi`: `backend_abi_win64` vs `backend_abi_sysv`) with native SysV emission (`ADR-0040`).
2. **Driver scope vs. package management (`NP-15`)**:
   - The C11 driver (`src/main.c`) and the L2 driver (`compiler/src/driver.mtm`) both carry manifest parsing, dependency verification, lockfile handling, and CLI flag plumbing.
   - As `matum` matures toward self-hosted parity, keeping a full package manager duplicated inside the L2 compiler core expands the bootstrap trust surface (`ADR-0070`), slows fixed-point verification, and creates drift between C11 and L2 CLI behavior.

## Constraints

- **I-02 (Platform-independent IR / dialect isolation)**: Target syntax and ABI decisions must stay cleanly isolated in target/emitter layers rather than leaking into semantic checks or ad-hoc regex-like text rewriting.
- **I-05 (Determinism & bootstrap fixed-point)**: Every migration slice must preserve byte-identical deterministic output and pass `python tools/verify.py --bootstrap`.
- **I-06 / P-06 (No extra dependencies)**: Zero new third-party dependencies.
- **ADR-0053 (ABI boundary)**: Closing the registered Model C deviation requires L2 `--target=linux-x64` (and `--target=macos-x64`) to default `"C"` / unannotated functions to SysV AMD64 without breaking Win64 hosted self-hosting.
- **ADR-0070 (Full-source trusted bootstrap)**: Shrinking the L2 compiler core reduces the audited bootstrap TCB.

## Alternatives Considered

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **Option A (Recommended)**: Focus L2 on compiler core (`NP-15` split) + phase out `convert_masm_to_linux` via native dialect/ABI emitter (`CM-12`) | Closes `ADR-0053` Decision 11 deviation; enables true Linux/GCC C ABI interop from L2; eliminates fragile line-by-line MASM→NASM text rewriting; shrinks bootstrap TCB; aligns with `CM-20` (potential lightweight L2 IR) | Requires phased L2 work and a Linux host to validate SysV runtime/ABI end-to-end; package management CLI stays in host tooling (`matum-pkg` / C11 driver) | **Recommended** |
| **Option B (Rejected)**: Keep `convert_masm_to_linux` and expand L2 to mirror 100% of C11 package manager flags | Zero short-term migration work on L2 emitter | Permanently locks L2 Linux default ABI to Win64 (breaks `ADR-0053` parity); compounds duplication between C11 and L2 package management; enlarges bootstrap TCB | Rejected |
| **Option C (Rejected)**: Big-bang rewrite of L2 emitter and immediate deletion of `convert_masm_to_linux` in a single task card | Removes shim immediately | High regression risk across Windows/macOS/Linux fixed points; hard to bisect ABI vs. syntax bugs | Rejected |

## Proposed Decision and Rationale

### Part 1: L2 Driver Boundary (`NP-15`)

1. **Compiler-core scope for L2**: `compiler/src/` focuses on being a deterministic, self-hosted **compiler core** (`lexer` → `parser` → `sema` → `codegen` → `driver`): single-file compilation, `--manifest` multi-module compilation against pre-fetched/locked dependencies, `--target=...`, `-O0`/`-O1`, `-g`, and assembler/linker orchestration through `std.sys`.
2. **Package management boundary**: Network/git fetching, registry mirroring, SemVer solving, and lockfile mutation (`--fetch`, `--lock`, `--update`) are **host-tooling responsibilities** (retained in the C11 host driver or an external `matum-pkg` tool built later), not part of the bootstrap fixed-point core.
3. **Existing L2 package modules**: Retain currently passing L2 `pkg_*` modules in read-only/frozen maintenance mode during transition; do not add new package-resolution features to L2. Extract or archive them only in a dedicated follow-up card once `matum-pkg` / host CLI owns the full workflow.

### Part 2: Phased Elimination of `convert_masm_to_linux` (`CM-12`)

Follow a three-slice migration (each slice independently verified with `python tools/verify.py --bootstrap`):

1. **S1 — Dialect emitter hooks in `codegen_target.mtm` (no ABI flip yet)**:
   - Replace line-by-line post-hoc rewriting of `EXTERN` / `PUBLIC` / `PROC` / `ENDP` / `.data` / `.code` / `END` with explicit target-aware emitter helpers (`emit_section_data`, `emit_section_text`, `emit_extern`, `emit_public`, `emit_proc_begin`, `emit_proc_end`).
   - Emit Tatum/NASM syntax directly when `g_linux_x64 != 0` or `g_darwin_x64 != 0`, keeping `g_default_abi = Win64` in S1 so syntax changes are isolated from ABI changes.
2. **S2 — Native SysV default ABI on `--target=linux-x64` (and `macos-x64`)**:
   - Switch `g_default_abi` to SysV AMD64 on Linux/macOS targets (L2 already implements SysV callee/caller lowering for `extern "sysv64"` from `TC-0179`!).
   - Provide native SysV runtime entry (`_start`) and syscall helpers on Linux without Win32 symbol-name shims (`is_linux_shim_sym`).
   - Remove the `ADR-0053` Decision 11 deviation note from `docs/low-level-design.md` and `docs/development-status.md` once Linux host verification passes.
3. **S3 — Delete `convert_masm_to_linux` (and follow up on `convert_masm_to_darwin`)**:
   - Remove `convert_masm_to_linux` once zero callers emit MASM syntax on Linux.
   - Verify Windows, macOS, and Linux all pass `python tools/verify.py --bootstrap`.

## Positive and Negative Examples

### Positive: Explicit target-aware emission (S1) and native SysV default ABI (S2)

```matum
// Good: emit target directives directly without a post-hoc text rewriter
public unsafe function emit_func_begin(ab: pointer(asm_buf::AsmBuf), name: str): void {
    if (g_linux_x64 != 0 || g_darwin_x64 != 0) {
        asm_buf::buf_str(ab, "global ");
        asm_buf::buf_str(ab, name);
        asm_buf::buf_str(ab, "\n");
        asm_buf::buf_str(ab, name);
        asm_buf::buf_str(ab, ":\n");
    } else {
        asm_buf::buf_str(ab, "PUBLIC ");
        asm_buf::buf_str(ab, name);
        asm_buf::buf_str(ab, "\n");
        asm_buf::buf_str(ab, name);
        asm_buf::buf_str(ab, " PROC\n");
    }
}
```

### Negative: Post-hoc MASM string rewriting and Win64-on-Linux default ABI

```matum
// Bad: emitting MASM unconditionally, rewriting lines with substring scans,
// and forcing g_default_abi = Win64 even when targeting Linux x86-64.
asm_buf::buf_str(out_ab, "PUBLIC foo\nfoo PROC\n    ...\nfoo ENDP\nEND\n");
codegen_target::convert_masm_to_linux(out_ab, address(nasm_ab), is_lib, g_linux_nasm_compat);
```

## Negative Consequences

- Developers on Linux/macOS who invoke L2 directly for `--fetch`/`--lock` will need to use the C11 host driver (or future `matum-pkg` CLI).
- S2 requires real Linux host verification (SysV ABI + ELF64 linking + `_start` entry) before the Model C deviation can be closed.
- Temporarily (during S1), L2 will carry both the new emitter helpers and the shrinking legacy path until S3 deletes `convert_masm_to_linux`.

## Review Triggers

Revisit this ADR if any of the following occur:
1. A requirement arises for L2 to become a standalone user-facing package manager with zero host tooling.
2. `CM-20` approves introducing a lightweight IR/SSA layer in `compiler/src/`, in which case S1/S3 emitter helpers should be designed directly as IR backend hooks.
3. `tatum` changes its native Linux/ELF64 directive syntax.

## Invariant Compliance

- **I-01～I-04**: Compliant (no language semantics change; external `tatum` / `tatum-link` remain unchanged).
- **I-05**: Compliant (deterministic emission and bootstrap fixed-point verified at each slice).
- **I-06～I-12**: Compliant (zero new dependencies; platform differences isolated in target/runtime layers).

## Related References

- `docs/plan/compiler-maturity-plan.md` (`CM-12`, `CM-20`)
- `docs/plan/next-phase-plan.md` (`NP-15`)
- `docs/adr/0053-abi-boundary-and-section-control.md` (Decision 11 / Model C deviation)
- `docs/adr/0040-linux-x64-freestanding.md`
- `docs/adr/0070-full-source-bootstrap-strategy.md`
- `compiler/src/codegen_target.mtm` (`convert_masm_to_linux`)
