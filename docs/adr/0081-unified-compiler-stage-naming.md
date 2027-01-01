---
title: Unified Compiler Stage Naming (matumc-stage{0,1,2,3} and matumc)
adr_id: ADR-0081
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0081 Unified Compiler Stage Naming (`matumc-stage{0,1,2,3}` and `matumc`)

## Status

`Accepted` (2027-01-01; implemented under `TC-0354`).

## Background and Problem

After retiring the legacy L1 single-file bootstrap (`ADR-0080`), the repository still has two naming mismatches:

1. **Inverted product naming**: The C11 seed/host compiler is named `build/release/matumc[.exe]` (sounds like the final product), while the self-hosted Matum compiler we actually aim to deliver is named `bootstrap/stage3[.exe]` (sounds like a throwaway intermediate artifact).
2. **Stale labels and inconsistent prefixes**: `tools/verify.py` still prints `test (L2)` after L1 was retired, and `stage{1,2,3}` lack the `matumc-` prefix used in `tatum-link` and proposed for `matumc-stage0`.

At the toolchain level across `tatum` and `matum`, we follow a layered rule:
- **External / user-facing binaries follow industry convention**: assemblers/linkers omit `c` (`tatum`, `tatum-link`, matching `nasm`/`masm`/`ld`); compilers carry `c` (`matumc`, matching `gcc`/`rustc`/`javac`).
- **Internal bootstrap stages are uniformly prefixed and match log terminology**: `matumc-stage{0,1,2,3}` use hyphens to match `tatum-link` and match `stage0`–`stage3` verbatim so filenames and logs never drift.

## Alternatives Considered

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| **Option A (Accepted)**: `matumc-stage0` (C11 seed), `matumc-stage{1,2,3}` (bootstrap stages), `matumc` (final verified self-hosted binary copied/emitted from `matumc-stage3`), and `verify.py` labels `stage0` / `bootstrap` / `self-hosted` | Zero special cases; every artifact is self-describing in any directory or CI log; aligns with `tatum-link` hyphen style and reserves `matumc` for the final self-hosted compiler | Touches CMake target name, `env_config.py`, `bootstrap.py`, `verify.py`, `test.py`, CI, and docs | **Accepted** |
| **Option B (Rejected)**: `matumc0` for C11 and unprefixed `stage{1,2,3}` inside `bootstrap/` | Slightly shorter filenames | Mental mapping drift (`matumc0` ↔ `stage0`); inconsistent prefix rules between stage0 and stages 1–3 | Rejected |
| **Option C (Rejected)**: Keep C11 as `matumc.exe` indefinitely and leave self-hosted as `stage3.exe` | Zero edits | Confuses users/contributors about which binary is the target compiler | Rejected |

## Decision

1. **Seed compiler (C11 host, stage0)**:
   - Rename the CMake executable output from `matumc` to `matumc-stage0` (producing `build/debug|release/matumc-stage0[.exe]`).
2. **Bootstrap stage artifacts**:
   - Rename `bootstrap/stage{1,2,3}[.exe]` → `bootstrap/matumc-stage{1,2,3}[.exe]` (POSIX: `bootstrap/matumc-stage1`, `bootstrap/s2/matumc-stage2`, `bootstrap/s3/matumc-stage3`).
3. **Final self-hosted compiler**:
   - After `SHA256(matumc-stage2) == SHA256(matumc-stage3)` succeeds, emit `bootstrap/matumc[.exe]` (exact copy of verified `matumc-stage3[.exe]`).
4. **Verification labels (`tools/verify.py`)**:
   - `build (release)` → `build (stage0)`
   - `test (release)` → `test (stage0)`
   - `bootstrap` → `bootstrap (stage1→2→3)`
   - `test (L2)` → `test (self-hosted)` (running `bootstrap/matumc[.exe]`)
5. **Test compiler matching**:
   - Update `SkipCompiler` and `is_l2` predicates in `tests/` to match `matumc-stage3` / `matumc` (self-hosted) rather than `stage3` / `startswith("stage")`.

## Positive / Negative Examples

### Positive (after ADR-0081)
```sh
build/release/matumc-stage0.exe              # C11 seed compiler (stage0)
bootstrap/matumc-stage1.exe                  # built by matumc-stage0
bootstrap/matumc-stage2.exe                  # built by matumc-stage1
bootstrap/matumc-stage3.exe                  # built by matumc-stage2 (SHA256 == stage2)
bootstrap/matumc.exe                         # final verified self-hosted compiler
python tools/test.py --compiler bootstrap/matumc.exe -c arrays
```

### Negative (ambiguous naming retired by ADR-0081)
```sh
build/release/matumc.exe                     # ambiguous: actually C11 stage0, not self-hosted
bootstrap/stage3.exe                         # unclear prefix and sounds temporary
verify.py: test (L2)                         # stale label from pre-ADR-0080 L1/L2 era
```

## Invariant Compliance Check

- `I-05` (Dual-frontend consistency): Clarified — `matumc-stage0` (C11) vs `matumc` (self-hosted).
- `I-08` (Determinism): Preserved — `matumc-stage2 == matumc-stage3` binary SHA-256 fixed point remains mandatory, and `bootstrap/matumc` is a byte-identical copy.
- `I-01`–`I-04`, `I-06`–`I-07`, `I-09`–`I-12`: Unchanged.
