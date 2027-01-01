# Contributing to Matum

Thank you for your interest in **Matum**. To preserve compilation determinism, architectural invariants, and documentation integrity, all contributors (human and AI) must follow [AGENTS.md](AGENTS.md) and the processes in `docs/process/`.

---

## 1. Before You Start

1. Read the development protocol: [AGENTS.md](AGENTS.md).
2. Check [docs/index.md](docs/index.md) and [docs/getting-started.md](docs/getting-started.md) for the relevant design specs and ADRs.
3. Enable local Git hooks and verify your environment (on Windows, MSVC/SDK is loaded automatically via `Launch-VsDevShell.ps1`):
   ```sh
   python tools/setup_hooks.py
   python tools/doctor.py
   ```
4. Confirm the baseline passes before making edits:
   ```sh
   python tools/verify.py
   ```

---

## 2. Language Policy

- **English is the default language** for all new documents, ADRs, design specs, plans, process docs, task cards, session handoff notes, commit messages, and code comments.
- **`docs/` is the single source of truth**; historical Chinese archives under `docs/` remain untouched.
- Optional Simplified Chinese mirrors live under `docs/zh-Hans/` at matching relative paths, share the same `doc_id`/`adr_id` as the English source, and do **not** require independent version bumps.

---

## 3. Change Levels and Task Cards

Changes are classified from L0 to L3 (see [AGENTS.md](AGENTS.md) §6.2):

- **L0 / L1**: Typo/formatting fixes or internal single-file implementation changes without altering public contracts.
- **L2**: Cross-module changes or updates to public/IR/CLI contracts or repository structure. Requires a task card in `.ai/task-cards/`, plus ADRs and [docs/traceability.md](docs/traceability.md) updates where applicable.
- **L3**: Changes to architectural invariants (`I-01`–`I-12`), toolchains, licensing, or breaking CLI behavior. Requires an `Accepted` ADR and explicit maintainer approval.

---

## 4. Code and Testing Standards

- **Architectural Boundaries**:
  - Maintain strict unidirectional dependencies: `lexer -> parser -> module -> irgen -> backend -> platform`.
  - Keep `src/ir/` completely free of assembly dialects, register names, or platform macros.
  - Confine OS-specific code to `src/platform/` (and target-specific codegen to `src/backend/`).
- **TDD Policy**:
  - Every code change must include corresponding tests under `tests/` (`run`, `run_input`, or `compile_error`).
  - Never delete tests, weaken assertions, or skip suites to make checks pass.
  - See [docs/process/tdd-policy.md](docs/process/tdd-policy.md).

---

## 5. Controlled Documentation and Version Lock

- Controlled Markdown files under `docs/` (excluding `docs/zh-Hans/`) and `AGENTS.md` are protected by a version lock: any substantive edit must bump `version` by `+0.1` in the same commit via `python tools/doc_version.py --bump <files>`.
- New controlled docs must start at `version: 0.1`, default to English, and be registered in [docs/index.md](docs/index.md).
- See [docs/process/document-versioning.md](docs/process/document-versioning.md).

---

## 6. Verification Before Committing

Run the verification gate before submitting any commit:

```sh
python tools/verify.py              # T3: doc gates + build + C11 full suite
python tools/verify.py --bootstrap  # T4: add L2 fixed-point and L2 full suite (when touching compiler/src/)
python tools/verify.py --gates-only # T0+: doc/index/budget/site gates only
```

Commit message format (English by default):

```text
<type>(<scope>): <ID-anchor> <summary>

- detail 1
- detail 2
```

Include traceability anchors (such as `TC-xxxx`, `ADR-xxxx`, `FR-xx`, or `BUG-xxx`) immediately after the colon.
