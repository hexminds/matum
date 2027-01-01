# `.ai/` — AI Collaboration Runtime State

This directory holds **AI collaboration runtime files** (committed, not gitignored). Project-level tracking records (`task-cards/`, `bug-log.md`, `perf-baseline.md`, `development-log.md`) live under `tracking/`.

| Path | Content | When Written | Rules |
| --- | --- | --- | --- |
| `sessions/` | Session handoffs `SESSION-YYYYMMDD-NN.md`: actual changes, red/green evidence, deviations, next-turn reads | End of each session | One per session; records with deviations are never deleted |
| `inbox/` | Cross-repo / parallel workstream handoff dropbox (`AGENTS.md` §0 Red Line #11) | When notifying another repo/workstream | Append-only; receiver deletes after handling |
| `handoff-practices.md` | Reusable cross-AI troubleshooting notes and workflow practices | When a reusable lesson is found | Keep concise and actionable |
| `STATUS.md` | Generated session-start status board (`python tools/gen_ai_index.py`) | Generated | Do not edit by hand |

## Boundaries

- **`.ai/`**: AI collaboration runtime (`sessions/`, `inbox/`, `handoff-practices.md`, `STATUS.md`).
- **`tracking/`**: Project-level uncontrolled tracking & audit records (`task-cards/`, `bug-log.md`, `perf-baseline.md`, `development-log.md`).
- **`docs/`**: Controlled specification documents with version locks (`charter.md`, `requirements.md`, `high-level-design.md`, `low-level-design.md`, ADRs, etc.).

## Naming

- Session handoff: `SESSION-20261115-01.md` (date + two-digit sequence)

## Prohibitions

- Do not add `.ai/` to `.gitignore`.
- Do not use session handoffs to replace task cards or design docs.
- Do not leave "handle next time" in handoffs — open items must state who decides what.
