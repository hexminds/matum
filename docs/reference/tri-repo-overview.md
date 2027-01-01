---
title: Hexminds Native Tri-Repo Overview (tatum / matum / atalanta)
doc_id: TRI-REPO-OVERVIEW
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Native Tri-Repo Overview (`tatum` -> `matum` -> `atalanta`)

> **Chinese mirror**: [`docs/zh-Hans/reference/tri-repo-overview.md`](../zh-Hans/reference/tri-repo-overview.md). This English document is the single source of truth.

`tatum`, `matum`, and `atalanta` form a single-direction, zero-third-party-runtime systems software stack under the Hexminds Native/Systems Python 3 Profile.

---

## 1. End-to-End Stack & Data Flow

```mermaid
flowchart LR
    T["1. tatum<br/>Assembler / Linker / Disassembler<br/>(C11 + .dat tables)"]
    M["2. matum<br/>Compiler + matumc Self-Hosting + Pkg<br/>(stage0 + matumc)"]
    A["3. atalanta<br/>16->32->64 Boot + Freestanding Kernel + KEX<br/>(Matum + Tatum asm)"]
    T -->|"tatum + tatum-link<br/>(COFF64 / ELF64 / flat bin)"| M
    T -->|"MBR/loader flat bin + PE64 link"| A
    M -->|"matumc --target=x64-freestanding<br/>--format=kex"| A
```

---

## 2. Recommended Workspace Layout

Clone all three repositories side by side. Each repo's `tools/env_config.py` automatically discovers sibling `build/release/bin` and `build/debug/bin` outputs:

```text
<workspace>/
├── tatum/      # build/release/bin/tatum[.exe], tatum-link[.exe]
├── matum/      # build/release/matumc[.exe], build/debug/matumc[.exe]
└── atalanta/   # boot/, kernel/, user/, Bochs golden images
```

---

## 3. Unified CLI Across All Three Repos

Every repository exposes the exact same pure Python 3 standard-library entry points:

| Command | Meaning | `tatum` | `matum` | `atalanta` |
| --- | --- | --- | --- | --- |
| `python tools/setup_hooks.py` | Install `.githooks/` (`pre-commit` + `commit-msg`) | Yes | Yes | Yes |
| `python tools/doctor.py` | Read-only environment + upstream capability probes | 13 checks | 14 checks (+ `tatum` COFF64 probe) | 12 checks (+ `tatum` & `matumc` probes) |
| `python tools/build.py` | Cross-platform CMake/Ninja build (`-c debug\|release\|both`) | Yes | Yes | Yes |
| `python tools/verify.py --docs-only` | T0: doc/mirror/index/context-budget gates | Yes | Yes | Yes |
| `python tools/verify.py --fast` | T2: fast regression | Debug core CTest | 38-suite fast run | 6-round Bochs smoke |
| `python tools/verify.py` | T3: standard close-out gate | Debug+Release CTest + diff | Full 42-suite C11 | CTest + 32-round Bochs + Golden |
| T4 deep gate | Domain-specific release gate | Full matrix | `--bootstrap` (`matumc` fixed point + 0-Fail) | `--determinism` (2x SHA-256) |

---

## 4. Cross-Repo Integration & Push Order

When a change spans upstream and downstream repositories, always follow **bottom-up order**:

```text
1. tatum (build release + debug -> verify -> commit -> push)
   -> 2. matum (doctor.py probe -> verify --bootstrap -> commit -> push)
      -> 3. atalanta (doctor.py --strict -> verify -> commit -> push)
```

- **Strict isolation**: never edit files outside the active repository unless explicitly authorized by the owner; otherwise file a 5-section handoff in the target repo's `.ai/inbox/YYYYMMDD-<from>-<topic>.md`.
- **Upstream fix -> downstream probe**: whenever `tatum` or `matum` fixes an ABI/encoding/CLI bug that previously blocked a downstream repo, keep a fast (<1s) regression probe in downstream `tools/doctor.py`.
