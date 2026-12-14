# Contributing to Matum

Thank you for your interest in **Matum**. To preserve compilation determinism, architectural invariants, and documentation integrity, all contributors (human and AI) must follow [AGENTS.md](AGENTS.md) and the processes in `documents/process/`.

---

## 1. Before You Start

1. Read the development protocol: [AGENTS.md](AGENTS.md).
2. Check [documents/00-index.md](documents/00-index.md) for the relevant design specs and ADRs.
3. Enable local Git hooks and initialize the build environment:
   ```powershell
   git config core.hooksPath .githooks
   . .\setup_env.ps1
   ```
4. Confirm the baseline passes before making edits:
   ```powershell
   .\verify.ps1
   ```

---

## 2. Change Levels and Task Cards

Changes are classified from L0 to L3 (see [AGENTS.md](AGENTS.md) §6.2):

- **L0 / L1**: Typo/formatting fixes or internal single-file implementation changes without altering public contracts.
- **L2**: Cross-module changes or updates to public/IR/CLI contracts or repository structure. Requires a task card in `.ai/task-cards/`, plus ADRs and [documents/07-traceability.md](documents/07-traceability.md) updates where applicable.
- **L3**: Changes to architectural invariants (`I-01`–`I-12`), toolchains, licensing, or breaking CLI behavior. Requires an `Accepted` ADR and explicit maintainer approval.

---

## 3. Code and Testing Standards

- **Architectural Boundaries**:
  - Maintain strict unidirectional dependencies: `lexer -> parser -> module -> irgen -> backend -> platform`.
  - Keep `src/ir/` completely free of assembly dialects, register names, or platform macros.
  - Confine OS-specific code to `src/platform/` (and target-specific codegen to `src/backend/`).
- **TDD Policy**:
  - Every code change must include corresponding tests under `tests/` (`run`, `run_input`, or `compile_error`).
  - Never delete tests, weaken assertions, or skip suites to make checks pass.
  - See [documents/process/tdd-policy.md](documents/process/tdd-policy.md).

---

## 4. Controlled Documentation and Version Lock

- Controlled Markdown files under `documents/` (and `AGENTS.md`) are protected by a version lock: any substantive edit must bump `version` by `+0.1` in the same commit.
- New controlled documents must start at `version: 0.1` and be registered in [documents/00-index.md](documents/00-index.md).
- See [documents/process/document-versioning.md](documents/process/document-versioning.md).

---

## 5. Verification Before Committing

Run the full verification gate before submitting any commit:

```powershell
.\verify.ps1
```

Commit message format:

```text
<type>(<scope>): <ID-anchor> <summary>

- detail 1
- detail 2
```

Include traceability anchors (such as `TC-xxxx`, `ADR-xxxx`, `FR-xx`, or `BUG-xxx`) in commit summaries.
