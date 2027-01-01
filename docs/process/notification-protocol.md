---
title: Matum Notification Cue Protocol
doc_id: NOTIFY
version: 0.4
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Notification Cue Protocol

Defines **when** to emit an audio collaboration cue, **which** tone to play, and **how** to degrade gracefully. Audio cues are signals, never acceptance evidence.

## 1. Triggers

| # | Event | Type |
| --- | --- | --- |
| N-1 | Task card completed and `verify.py` passed | `done` |
| N-2 | Waiting for human confirmation/clarification/approval | `attention` |
| N-3 | Blocked on permissions, missing info, or doc conflict | `attention` |
| N-4 | Gate passed / vetoed | `done` / `fail` |
| N-5 | Verification failed and cannot close out | `fail` |
| N-6 | N-1 and N-2 in same turn | **`done` then `attention`** |

Play as the last action before replying (optional for pure Q&A with zero edits).

## 2. Signals & Usage

- `done`: ascending two-tone (880 → 1174 Hz)
- `attention`: descending three-tone (660 → 523 → 440 Hz)
- `fail`: low two-tone (330 → 220 Hz)

```powershell
python tools/notify.py --type done
python tools/notify.py --type done ; python tools/notify.py --type attention
python tools/notify.py --type done --dry-run
```

Implemented in `tools/notify.py` using Python stdlib WAV generation. Exits `0` on audio failure unless `--strict` is passed. Do not log cue playback in task cards or session notes.

## 3. Platform Playback & Fallback

- **Windows**: PowerShell `System.Media.SoundPlayer.PlaySync()`
- **macOS**: `afplay`
- **Linux**: `aplay -q`
- **Fallback**: terminal BEL `\x07` + one-line notice (temp WAV deleted immediately).

## 4. Prohibitions

Never fail a task or commit because audio playback failed, never substitute audio for written conclusions, and never skip `attention` when stopping to wait for user input.
