# Changelog

All notable product changes to **Matum** are documented in this file.
This project follows [Semantic Versioning](https://semver.org/) (`MAJOR.MINOR.PATCH`) for compiler/toolchain releases (distinct from controlled-document revision locks `0.1 -> 0.2`).

## [Unreleased]

### Added
- `matumc --version` / `-V` flag backed by CMake `project(matumc VERSION 0.1.0)`.
- Tri-repo native governance alignment: pure Python `tools/{doctor,build,test,bootstrap,verify,format,gen_ai_index,check_context_budget,check_commit_msg,notify}.py`, bilingual `docs/zh-Hans/` mirror support, and `.githooks/commit-msg`.

## [0.1.0] - 2026-12-26

### Summary
- Initial SemVer baseline for the Matum compiler (C11 L1 host frontend + self-hosting Matum L2 12-module compiler, Windows/Linux Tatum toolchain integration, `x64-freestanding`, `8086-rom`, and built-in SemVer/lockfile package resolution).
