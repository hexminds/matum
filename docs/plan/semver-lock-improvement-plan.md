---
title: SemVer and matum.lock Improvement Plan
doc_id: PLAN-SEMVER-LOCK
version: 0.6
status: Draft
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# SemVer and `matum.lock` Improvement Plan

Consolidates **12 improvement items** identified during the 2026-12-25 review of `src/semver.{h,c}`, `src/resolve.c`, `src/lockfile.{h,c}`, and `src/depverify.c`.

> Contract note: item 8 (`SL-08`, prerelease match scope aligned with npm/cargo) tightens [ADR-0042](../adr/0042-version-solving-semver-range.md) and required amending ADR-0042 before implementation.

---

## 1. Improvement Matrix (12 Items)

| ID | Priority | Module | Issue | Target Fix | Acceptance |
| --- | --- | --- | --- | --- | --- |
| SL-01 | P0 | `src/semver.c` (`compare_ident`) | `isdigit(*a)` misclassifies mixed segments like `1alpha` as numeric | Add `is_all_digits(const char *s, size_t len)` | `1.0.0-2 < 1.0.0-1alpha < 1.0.0-alpha`, `1.0.0-01 < 1.0.0-01a` |
| SL-02 | P0 | `src/semver.c` (`parse_version_at`, `expand_caret_tilde`) | No overflow/leading-zero checks; `base + 1` wraps at `UINT_MAX` | Reject leading zeros and `> UINT_MAX`; guard caret/tilde bump | `01.2.3`, `999999999999.0.0`, `^4294967295.0.0` rejected |
| SL-03 | P0 | `src/resolve.c` (`resolve_solve_registry`) | Missing candidate/directory lists in errors (ADR-0042 D8) | Append deterministic `candidates: [...]` / visible entries | All 3 error paths include sorted lists |
| SL-04 | P0 | `src/lockfile.c`, `src/manifest.c` | Duplicate SemVer validators (`manifest_valid_semver` vs `semver_parse`) | Converge on `semver_parse()` | Single SemVer validator repo-wide |
| SL-05 | P1 | `src/resolve.c` (`resolve_lock_find`) | Returns first duplicate `source` while `depverify.c` rejects duplicates | Report ambiguity/error consistently | Both `--resolve` and `--verify-lock` reject duplicate `source` |
| SL-06 | P1 | `src/resolve.c` (`CandidateList`) | Re-parses candidate strings repeatedly in loops | Store parsed `SemVer` once in `CandidateList` | Remove redundant parses; existing tests pass |
| SL-07 | P1 | `src/lockfile.c` (`lock_pkg_cmp`) | Tie-breaking lacks `source` key | Add `strcmp(x->source, y->source)` as 3rd sort key | Byte-identical `matum.lock` regardless of input order |
| SL-08 | P1 | `src/semver.c` (`semver_range_matches`) + ADR-0042 | Prerelease enabled across entire clause instead of matching `(M, m, p)` | Align with npm/cargo: require same `(M, m, p)` prerelease comparator in clause | `>=1.2.3-alpha.1,<2.0.0` matches `1.2.3-alpha.2`/`1.2.3-beta.1`, rejects `1.9.0-beta.1`/`1.2.4-alpha.1` |
| SL-09 | P2 | `src/lockfile.c` (`lockfile_write`) | `tmp_path[1024]` smaller than `2048` elsewhere | Unify buffer limit to `2048` | Long paths (1024–2047) succeed |
| SL-10 | P2 | `src/semver.c` (`compare_prerelease`) | Segments >=256 bytes fall back to `strcmp` | Compare `(ptr, len)` slices directly | Accurate SemVer ordering past 256 bytes |
| SL-11 | P2 | `src/lockfile.c` + `src/platform/` | Missing `fflush` + `fsync` before rename | Add `platform_file_sync()` (`fsync` / `FlushFileBuffers`) | No regression; failed writes preserve existing lockfile |
| SL-12 | P2 | `src/semver.c` / tests | Edge cases (`^0.0.0`, `^0.0.x`, `~0.0.x`, `=`, `\|\|`, rejected ops) | Expand test matrix & document unsupported ops in `semver.h` | New edge tests pass in `tests/resolve/` & `tests/depspec/` |

---

## 2. Execution Status (2026-12-25)

| Card | Items | Status | Notes |
| --- | --- | --- | --- |
| TC-0142 | SL-01, SL-02, SL-03, SL-04 | Landed | Mixed idents, leading-zero/overflow guards, D8 candidate lists, unified `semver_parse()` |
| TC-0143 | SL-05, SL-06, SL-07 | Landed | Duplicate `source` rejection, single parse in `CandidateList`, 3rd sort key `source` |
| TC-0144 | SL-09, SL-10, SL-11, SL-12 | Landed | 2048 path buffer, slice compare, `platform_file_sync()`, edge-case matrix |
| TC-0235 | SL-08 | Landed | ADR-0042 0.4 (D2.1) approved; `semver_range_matches` updated; `resolve` R1–R5 & `depverify` D1–D2 green |
| Related | BUG-046 | Fixed | `src/depclosure.c` version buffer truncation fixed (`TC-0145`) |
