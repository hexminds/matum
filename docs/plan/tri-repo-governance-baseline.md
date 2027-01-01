---
title: Tri-Repo Architecture, Workflow & Governance Baseline (tatum / matum / atalanta)
doc_id: TRI_REPO_GOV
version: 0.6
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Tri-Repo Architecture, Workflow & Governance Baseline (`tatum` / `matum` / `atalanta`)

> Records the 8 cross-repo governance policies approved by `funnyddq` on 2026-12-26 for the three independent repositories `tatum`, `matum`, and `atalanta`.
>
> **Maintenance model**: three independent repos, zero external repo dependencies, contract alignment via five-section `.ai/inbox/` handoffs.

---

## 1. Positioning & Dependency Topology

```
tatum (assembler / linker / archiver / disassembler)
  └──▶ matum (language compiler / C11 L1 + Matum L2 dual frontends / pkg mgmt)
         └──▶ atalanta (16→32→64 bootloader / freestanding kernel / KEX userland OS)
```

---

## 2. Eight Approved Policies

| # | Domain | Decision |
| --- | --- | --- |
| **S-01** | **Docs language & naming** | English is the single source of truth under `docs/`; optional Chinese mirrors live under `docs/zh-Hans/` with matching `doc_id`/`adr_id` and no version bump required. |
| **S-02** | **Cross-repo maintenance** | Independent repos + contract alignment (no shared submodule repo); coordinate via `.ai/inbox/`. |
| **S-03** | **Developer / AI entry points** | Pure Python 3 `tools/*.py` entry points; remove root `.ps1`/`.bat`/`.sh` wrapper scripts. |
| **S-04** | **Gate scripts location** | Consolidate `check_docs.py`, `doc_version.py`, `gen_ai_index.py`, `check_context_budget.py`, etc. under `tools/`. |
| **S-05** | **AI collaboration & gates** | Five-element design plan upfront, Green/Yellow/Red zones, L0–L3 levels, `.ai/handoff-practices.md`, `.ai/*/INDEX.md`, context budget gate, read-only cross-repo rule. |
| **S-06** | **Toolchain probing** | `doctor.py` capability probes + `env_config.py` sibling discovery (`build/debug\|release/bin`). |
| **S-07** | **Formatting / notify / CI** | Shared `.clang-format` + `tools/format.py` (C11 repos), `tools/notify.py`, `.github/workflows/ci.yml`. |
| **S-08** | **Rollout** | Establish baseline first, then close out per repo in waves. |

### Ecosystem Dual-Profile
- **B/S Profile (`hexminds/platform`, Node 22+)**: serves web repos (`admin`, `identity`, `website`, `fourpillars`).
- **Native/Systems Profile (`tatum` / `matum` / `atalanta`, pure Python 3 stdlib)**: zero Node dependency, isomorphic `tools/*.py` contract.

---

## 3. Unified Engineering Base

### 3.1 CLI Entry Points (`tools/*.py`)
- `python tools/doctor.py [--json] [--strict]`
- `python tools/build.py [-c debug|release|both] [--clean]`
- `python tools/verify.py [--docs-only | --fast | <T1/T4 flags>]`
- `python tools/setup_hooks.py [--check]`
- `python tools/notify.py --type done|attention|fail [--dry-run]`

Path resolution order: `CLI flag > env var > .<repo>.local.json > sibling repo auto-detect > PATH`.

### 3.2 `.ai/` Layout & Gates
- `tracking/task-cards/` + `INDEX.md`, `.ai/sessions/` + `INDEX.md`, `tracking/bug-log.md`, `.ai/handoff-practices.md`, `.ai/inbox/`.
- `.githooks/pre-commit` invokes `check_docs.py`, `doc_version.py --check`, `gen_ai_index.py --check`, `check_context_budget.py`, and `format.py --check` (C11).

### 3.3 Docs Layout
- English sources under `docs/` without numeric prefixes (`index.md`, `charter.md`, `glossary.md`, `requirements.md`, `technology-selection.md`, `high-level-design.md`, `traceability.md`, `security-privacy.md`, `operations.md`, `development-status.md`, `development-log.md`).
- Chinese mirrors under `docs/zh-Hans/` (`source_of_truth: false`, exempt from `doc_version.py`).
- Bilingual root entries: `README.md` (English) and `README.zh-Hans.md` (Chinese).

---

## 4. Preserved Domain Differences

| Repo | Architectural Paradigm | Invariants |
| --- | --- | --- |
| **`tatum`** | Data-table driven (`.dat` → Python gen → C) | Never hand-edit generated files; row order is semantics; byte-identical across OSes |
| **`matum`** | Unidirectional pipeline + platform-independent IR + dual frontends (C11 L1 / Matum L2) | Zero dialect in `src/ir/`; clean stdout for bootstrap pipes; 12-module fixed point |
| **`atalanta`** | Staged bootloader + zero-dep freestanding kernel + KEX userland | Bootloader→Kernel ABI; machine-readable panic; byte-identical repeated images |

---

## 5. Rollout Status

- **Wave A (entry points & gates)**: **Closed** across `matum` (`ffb8f39`), `tatum` (`TC-430`), and `atalanta` (`TC-050`).
- **Wave B (toolchain probing)**: **Closed** across all three repos (`doctor.py --strict` green).
- **Wave C (formatting & CI)**: **Closed** in `matum` (`9053079`).
- **Wave D (bilingual docs)**: **D1 closed** (`4276f18`); **D2 active** (English source of truth, `docs/zh-Hans/` mirrors).
- **Wave E (commit-msg hook, SemVer + `CHANGELOG.md`, `status.md` split & `.ai/inbox/` cleanup, root community files)**: tracked per repo (`TC-0166` in `matum`, `TC-431` in `tatum`, `TC-051` in `atalanta`).
