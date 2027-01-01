---
title: Matum Project Milestones
doc_id: MILESTONES
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Project Milestones

This file records only **notable, defining milestones** in the project's evolution (breakthroughs, evidence links, and retrospective notes).

- **Plan & gates**: see [roadmap.md](./roadmap.md)
- **Current measured snapshot**: see [development-status.md](../development-status.md)
- **Daily measured log archive**: see [development-log.md](../../tracking/development-log.md)

---

## 2026-12-31 — First Step Toward Reproducible Builds & Full-Source Trusted Bootstrapping (ADR-0070 S1 / S2)

- **Related decision**: [ADR-0070](../adr/0070-full-source-bootstrap-strategy.md) (Route A: `stage0-posix` / `TinyCC`)
- **Empirical basis**: `tracking/task-cards/TC-0288-adr0070-tinycc-s1-probe.md`, `tracking/task-cards/TC-0289-adr0070-tinycc-s2-full-chain.md`, [development-log.md](../../tracking/development-log.md)
- **Key breakthroughs**:
  1. **S1 (`matum` stage0)**: On Linux x86-64 (Ubuntu 26.04.1 LTS), TinyCC `0.9.28rc` compiled and linked `matum` C11 stage0 with zero modifications (all **33/33** source files in `src/` passed with zero errors and zero warnings).
  2. **S2 (full-chain TinyCC loop)**: Using the existing `-DTATUM_STATIC_LINK=OFF` flag, TinyCC `0.9.28rc` built the latest `tatum` & `tatum-link` (`c8302c62`, **109/109** passing, zero errors, only 2 non-blocking warnings filed via cross-repo handoff), enabling a **`tcc`-built `matumc` + `tcc`-built `tatum` + `tcc`-built `tatum-link`** chain to run the 12-module L2 three-stage fixed-point bootstrap without GCC or binutils.
  3. **GCC 15.2 vs. TinyCC 0.9.28rc dual-host cross-check**: Both complete chains produced byte-identical `l2_stage2` ELF64 binaries (`SHA256: 75e0bb401010882176adc879e80cd70291d4900bac3b230228735896ea6f30f4`).
- **Milestone note** (`funnyddq`, 2026-12-31):
  > This marks an important milestone: our first concrete step toward Reproducible Builds and full-source trusted bootstrapping. Both `matum` and `tatum` built under TinyCC `0.9.28rc` with zero source modifications (`matum` with zero errors/warnings, `tatum` with zero errors and two minor warnings tracked for cleanup), and the L2 binaries bootstrapped under TinyCC and GCC matched byte for byte.
- **Next directions**: Once `tatum` resolves the 2 warnings and `-DTATUM_STATIC_LINK=OFF` note, continue validating against `stage0-posix` / older `tcc` versions and evaluate the long-term Route B (`hex0` → `tatum0` → `matum`).
