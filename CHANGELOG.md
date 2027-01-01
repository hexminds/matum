# Changelog

All notable product changes to **Matum** are documented in this file.
This project follows [Semantic Versioning](https://semver.org/) (`MAJOR.MINOR.PATCH`) for compiler/toolchain releases (distinct from controlled-document revision locks `0.1 -> 0.2`).

## [Unreleased]

### Added
- Build-input constants and version identity (`ADR-0082` / `FR-38`, `TC-0366`): both frontends accept repeatable `--build-define NAME=VALUE` (max 64; `NAME` `[A-Za-z_][A-Za-z0-9_]*` ≤64 bytes; `VALUE` valid UTF-8 without control bytes, 0–256 bytes; duplicates rejected) and resolve `build_const("KEY")` (string-literal key only) at compile time exactly like an equal string literal — hosted `String`, zero-heap `.rdata` in `str`-expected contexts and on `--target=x64-freestanding` — with injected bytes never re-lexed and verbatim-identical dual-frontend diagnostics.
- `matumc -V` / `--version` prints the single-line identity `matumc <X.Y.Z>[+g<rev12>][.dirty]` (exit 0, empty stderr) identically from `matumc-stage0` and the self-hosted `matumc`; `--help` prints the same identity instead of the hardcoded `v0.0.1`.
- `tools/version.py` (stdlib only): single source for the identity triple (`MATUM_VERSION` from `CMakeLists.txt`, `MATUM_REVISION` from `git rev-parse HEAD`, `MATUM_DIRTY` from `git status --porcelain`) with `--header PATH` (writes `matum_version.h` only when content changes), `--check` (aligns `CMakeLists.txt`, `compiler/matum.toml`, `CHANGELOG.md`, and HEAD tag `vX.Y.Z`) and `--print`; wired as the `version` gate in `tools/verify.py` and the `docs-and-governance` CI job. CMake generates the stage0 header from it, `tools/build.py` refreshes it before each build, and `tools/bootstrap.py` passes the same triple to every bootstrap stage.
- New test suites `tests/build_const/` (25 cases) and `tests/version/` (13 cases), run against both stage0 and self-hosted `matumc`.
- Tri-repo native governance alignment: pure Python `tools/{doctor,build,test,bootstrap,verify,format,gen_ai_index,check_context_budget,check_commit_msg,notify}.py`, bilingual `docs/zh-Hans/` mirror support, and `.githooks/commit-msg`.

## [0.1.0] - 2026-12-26

### Summary
- Initial SemVer baseline for the Matum compiler (C11 L1 host frontend + self-hosting Matum L2 12-module compiler, Windows/Linux Tatum toolchain integration, `x64-freestanding`, `8086-rom`, and built-in SemVer/lockfile package resolution).
