---
title: Matum Risk Register
doc_id: RISKS
version: 0.29
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# Risk Register

Every risk must state an **observable trigger signal**, never vague claims like "may have risk". Review at the end of each phase and record findings in the session handoff.

| ID | Risk | Trigger Signal (Observable) | Impact | Mitigation | Level |
| --- | --- | --- | --- | --- | --- |
| RISK-01 | Dual-frontend semantic drift between C frontend and `matumc.mtm` | New `stage1_err_*` cases asserting one side only; new "unimplemented" rows in HLD §3 | High | Fixed-point comparison + diff table tracking; new language features land on both frontends or register explicitly | High |
| RISK-02 | Limited verification scope of Linux C11 backend | `tests/freestanding/test_linux.py` fails on Linux; SysV ABI mismatches; targeted regression mistaken for full Linux/macOS support | Medium | **Mitigated (TC-0129 + TC-0367 / CM-03)**: full Linux suite green on both frontends (`VERIFY OK` 2027-01-02, stage0 1193/1193, self-hosted 941/941) after tatum `6144c789` and L2 `BUG-179` fix; macOS tracked under RISK-27 | Low |
| RISK-03 | Doc/implementation drift | Documented capability lacks a test; dangling refs in `check_docs.py` | Medium | Controlled docs + traceability matrix + gates; HTML copies deprecated (ADR-0011) | Medium |
| RISK-04 | Single-person local gate reliance | **Mitigated (remote & CI enabled)**: `origin` and `.github/workflows/ci.yml` active (`operations.md` §5); branch protection & `CODEOWNERS` still needed before opening community PRs | Low | Always run `python tools/verify.py` before commit; anchored commit messages | Mitigated |
| RISK-05 | Session context loss | New session re-proposes rejected options; missing handoff note | Medium | Mandatory `.ai/sessions/` note per session; ADR index serves as rejected-options log | Medium |
| RISK-06 | No sandboxing / resource caps | Huge input or deep recursive imports exhaust memory; `module.c` recursion uncapped | Low–Medium | Disclosed in `security-privacy.md` §3; do not compile untrusted input; caps tracked in T-08 | Low |
| RISK-07 | Stale runtime numbers | `development-status.md` counts diverge from later commits | Low | Numbers live only in `development-status.md` and must be measured (`AGENTS.md` §9) | Low |
| RISK-08 | Fragile Windows toolchain env | `vcvars` misses SDK (`INCLUDE`), `rc` missing, stale CMake cache, MSBuild duplicate-key crash | Medium | Auto-detect SDK via filesystem scan; Ninja generator bypasses MSBuild; pitfall table in `operations.md` §4 | Mitigated |
| RISK-09 | Bootstrap frontend fixed array caps | 13 fixed tables in `matumc.mtm` (`tok_*` 65536, `loc_*` 512, `glob_*`/`fn_*` 256, etc.) | Low | **Mitigated (TC-0016)**: 16 write sites bounds-checked with `error: too many … (limit N)` and exit 1; caps documented in `low-level-design.md` §1.2 | Low |
| RISK-10 | Uncommitted changes overwritten | **Cleared** (2026-11-15): backlogged changes committed (`dac17c6`, `c37ace8`, `a97cc2d`) | Low | Always check `git status` before editing; avoid multi-session uncommitted accumulation | Low |
| RISK-11 | Gate false positives inviting `--no-verify` | Valid commit blocked unfairly; someone uses `--no-verify` | Medium | Gate rules ship `--selftest`; error messages include remediation (`process/document-versioning.md` §5) | Medium |
| RISK-12 | `-Clean` deleting audit records/hooks | `.ai/` or `.githooks/` deleted by clean script | High | **Mitigated**: whitelist-only deletion (`build/`, `tests/test_reports/`, `tests/_test_tmp/`, `docs/site/`); `BUG-001` | Mitigated |
| RISK-13 | Missing Ninja falls back to VS generator & MSBuild env crash | `The C compiler identification is unknown` with `MSB6001` | Medium | Emit clear warning on fallback; recommend Ninja in `operations.md` §4 | Medium |
| RISK-14 | Partial verification in restricted env mistaken for full green | Bulk delete aborts suite mid-run; subsequent steps never executed | Medium | Explicitly list unverified surfaces in `development-status.md` §5 and session notes | Medium |
| RISK-15 | Missing timeouts causing silent hangs | Test runner stalls with 0% CPU | Medium | **Mitigated**: MASM timeout (`MATUM_MASM_TIMEOUT_MS`, default 60s) and run timeout (`MATUM_RUN_TIMEOUT_SEC`, default 60s) | Mitigated |
| RISK-16 | Stack frame grows linearly with statement count | `sub rsp, N` scales with statements (6000 stmts ≈ 48 KB) | Low (closed) | **Closed (TC-0012)**: live-interval temporary slot reuse reduced 6000-stmt frame 48,032 B → 16 B | Low |
| RISK-17 | Four-layer model (ADR-0016) breaks dual-frontend consistency or confuses current/target state | Fixed point fails repeatedly; docs claim unimplemented target as current | High | Separate current vs. target states across charter/glossary/HLD/LLD; per-slice cards, TDD, and fixed-point checks | Medium (target) |
| RISK-18 | Global git config hijacks dependency fetch | Checksum mismatch across machines; `url.*.insteadOf` or `core.autocrlf=true` alters fetched tree | Medium | **Partially mitigated (ADR-0020 D5)**: invoke with `-c core.hooksPath= -c core.autocrlf=false`, `https://` only, mandatory post-fetch tree checksum verification | Medium |
| RISK-19 | Mutable local registry mirror alters solve output | `--resolve` returns different versions/checksums across mirror edits | Medium | Resolver is read-only and sorts candidate directories deterministically (ADR-0042 D3); lock hits reuse recorded checksum | Medium |
| RISK-20 | Manifest-less leaf bypasses identity check | Dependency tree lacks `matum.toml` | Medium | ADR-0043 D1 compatibility; validate identity when manifest exists | Medium |
| RISK-21 | Cross-layer conflicts depend on declaration order | Reordering deps selects different version or conflicts | Medium | ADR-0043 D3 fixed declaration-order BFS; fail explicitly without backtracking | Medium |
| RISK-22 | Manifest-less `path:`/`git:` leaves duplicate `name` and `source` | `[[package]]` entries have identical `name` and `source` | Low | ADR-0046 D1–D3 enforce cross-field consistency (`local:<rel>`/`git:<url>`, `version = "-"`); match by `source` | Low |
| RISK-23 | `--frozen` defers missing-source errors until build/fetch | Cache/mirror missing while lock entry exists | Low–Medium | `depverify_frozen` checks lock entries; `low-level-design.md` §7 documents `--frozen` does not solve or fetch | Low |
| RISK-24 | `matum.lock` v1 leaf value domain breaks older parsers | Older parser rejects `local:<rel>`/`git:<url>` or `version = "-"` | Low–Medium | Keep `version = 1`; writer and parser share the same validation rules (ADR-0046 C5) | Low |
| RISK-25 | Unrunnable `default_lock_path` overflow branch on Windows | `>= 2038`-byte `--manifest` hits `MAX_PATH` before length check | Low | **Accepted residual risk (TC-0148)**: length-checked before write; lockfile writer also bounds-checks | Low |
| RISK-26 | Unrunnable platform path-overflow branches (BUG-050 / TC-0150) | `MAX_PATH` blocks constructing 2048-byte real directories on Windows; Linux untested locally | Low | **Accepted residual risk (TC-0150)**: defensive pre-write length checks; 2 runnable Windows tests pass | Low |
| RISK-27 | macOS hosted target (ADR-0054) claims premature support or regresses Win/Linux | Docs claim support before `MAC-07`/`10`/`11`; Windows asm hashes drift | High | Tracked via `MAC-01`–`MAC-14` slices with zero added skips and `verify.py --bootstrap` | Medium |
| RISK-28 | Darwin runtime/toolchain gaps (`.bss` overlap, `_posix_spawn` import, `sys_exec` fixture) | SIGKILL exit 137 on `.bss`, undefined `_posix_spawn` | Medium | ① **Closed (TC-0237)** after tatum `TC-469`; ②③ mitigated (TC-0188); remaining `sys_exec` fixture tracked separately | Medium |
| RISK-29 | POSIX Win32 shim stubs and untested Linux `TC-0188` edits | Stub APIs return `-1`/`0` on macOS/Linux | Medium | **Closed (TC-0208)** for 7 symbols (`BUG-077`); Linux side reviewed by code inspection, awaiting Linux CI | Low (Linux unrun) |
| RISK-30 | Tatum Mach-O PC32 relocation missing addend writeback | `add dword [rel value], 1` writes offset by `tail` bytes | Medium | **Closed (TC-0204)** after tatum `TC-472` (`e96740f0`); r11 workaround removed, guarded by `inline_asm_direct_rel_imm` | Medium |
| RISK-31 | Dual-track transition for ADR-0055 (`std.sys` + UTF-8 contract) | Premature claim that `std.sys` is sole OS entry; `sys_linux` untested | High | Transition status documented; S1a (TC-0211) & S1b (TC-0212) pass on macOS and Windows (`BUG-103`/`104` fixed); only `sys_linux` remains unrun locally | Medium |

## Review Rules

1. **Start of each batch**: check whether any existing risk signal is triggered.
2. **End of each phase**: review severity and mitigations, update this file, and note in the session handoff.
3. Every new risk must include both an observable trigger signal and a mitigation.
4. Keep closed risk entries (marked `Closed` with evidence); never delete them.
