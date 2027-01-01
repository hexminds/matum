---
title: Matum Cross-Developer Environment Reproducibility
doc_id: ENV-REPRO
version: 0.5
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum Cross-Developer Environment Reproducibility

Defines the **five-layer defense** ensuring consistent builds, tests, and tool discovery across Windows, Linux, and macOS developer machines.

> Operational commands: [operations.md](../operations.md); tiered verification: [dev-test-playbook.md](./dev-test-playbook.md); measured numbers: [development-status.md](../development-status.md).

---

## 1. Common Cross-Machine Failure Modes

1. Implicit env pollution (`HTTP_PROXY`/`http_proxy` case-duplicate keys crashing MSBuild `MSB6001`, `PYTHONPATH` hijacking, `core.autocrlf` drift).
2. Hard-coded tool paths or stale sibling `tatum` builds (`BUG-064`).
3. Split build directories (`build/` vs `build/debug|release/`).
4. Shell dialect differences (PowerShell 5.1/7, CMD, Bash).
5. Missing upfront environment health checks.

## 2. Five-Layer Defense

| Layer | Mechanism | Status |
| --- | --- | --- |
| **1. Env sanitization & explicit config** | `.gitattributes` (LF/CRLF/binary), `.matum.local.json` (gitignored), `tools/env_config.py` strips proxy/`PYTHONPATH`/`PYTHONHOME` and forces `PYTHONIOENCODING=utf-8` | Landed |
| **2. Doctor health check** | `python tools/doctor.py [--json] [--strict]` checks Python, config, hooks, CMake/Ninja, compiler, `matumc`, `tatum`/`tatum-link` (incl. **COFF64 long-symbol probe**), optional `nasm`/`bochs`/`node` | Landed |
| **3. Cross-platform Python entry points** | Pure Python 3 stdlib scripts (`doctor.py`, `build.py`, `test.py`, `bootstrap.py`, `verify.py`, `format.py`, `check_commit_msg.py`); root `.ps1`/`.sh` removed | Landed |
| **4. Toolchain lock & decoupled layout** | `.tools/bin` hook in `env_config.py` (optional `toolchain.json` lock TBD) | Hook ready |
| **5. Clean CI & containers** | GitHub Actions (`.github/workflows/ci.yml`); optional `.devcontainer/` TBD | CI active |

## 3. Deterministic Tool Discovery Order

[tools/env_config.py](../../tools/env_config.py) resolves tools in strict priority order:
1. CLI flag (e.g., `--compiler`)
2. Env var (`MATUM_COMPILER`, `MATUM_TATUM`, `MATUM_TATUM_LINK`, `MATUM_NASM`, `MATUM_BOCHS`)
3. `.matum.local.json`
4. `PATH`
5. `.tools/bin`
6. Sibling repo (`../tatum/build/release|debug/bin`) or OS default locations

Multiple `matumc` binaries are resolved by newest mtime. On Windows, `src/platform/windows/win_masm.c` locates `tatum` relative to `GetModuleFileNameA`, independent of `cwd`.

## 4. Quick Onboarding

```powershell
python tools/doctor.py
Copy-Item .matum.local.example.json .matum.local.json   # only if overriding tool paths
python tools/verify.py --fast
python tools/verify.py                                  # add --bootstrap when L2 changes
```

## 5. Cross-Repo Probes & `.ai/inbox/` Naming

1. **Upstream fix → downstream probe**: whenever an upstream repo fixes a blocking ABI/encoding/CLI bug, add a fast capability probe in downstream `tools/doctor.py`.
2. **`.ai/inbox/` naming**: `YYYYMMDD-<from>-<topic>.md` across all three repos, keeping `.ai/inbox/.gitkeep`. Delete notes after handling so empty = no pending items.
