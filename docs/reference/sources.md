---
title: External Sources and References
doc_id: SOURCES
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# External Sources and References

Records external sources referenced by this repository and their reliability. Only entries that actually influenced decisions are listed.

| # | Source | Used For | Confidence |
| --- | --- | --- | --- |
| S-01 | Microsoft x64 calling convention (`RCX/RDX/R8/R9`, 32B shadow space, `sret`) | Calling convention and stack frame layout (`low-level-design.md` §3) | Official doc; verified against emitted assembly |
| S-02 | System V AMD64 ABI (`RDI/RSI/RDX/RCX/R8/R9`) | SysV prologue/calling convention | Official spec |
| S-03 | Intel / AMD ISA manuals (SSE2, `cvttsd2si`, shift-count masking) | Float/int conversions and shift semantics | Official manual; verified on local `ml64` |
| S-04 | IEEE 754-2019 (NaN comparison semantics) | Float comparison and printing | Standard; locked by `datatypes/test_float_nan_compare` |
| S-05 | MASM syntax (`PROC/ENDP`, `DWORD PTR`, `.data?`) | Windows dialect emission | Tool doc; governed by actual `ml64` behavior |
| S-06 | GAS Intel syntax (`.intel_syntax noprefix`) | Historical Linux/MinGW dialect emission | Tool doc; retired/closed path (RISK-02) |
| S-07 | `lucia` documentation framework (controlled docs + ADRs + process + gates) | Governance structure (`ADR-0001`) | Internal sibling repo practice |
| S-08 | `tatum` C-repo gate practices (Python scripts + pre-commit) | Gate implementation (`ADR-0010`) | Internal sibling repo practice |

## Usage Rules

1. Cite which specific decision an external source informs.
2. When official docs conflict with measured tool behavior, **measured behavior wins**.
3. Cross-reference new `S-NN` entries from their related ADRs.
