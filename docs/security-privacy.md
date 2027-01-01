---
title: Matum Security & Privacy
doc_id: SECURITY
version: 0.6
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: true
---

# Security & Privacy

Matum is a local compiler with no server, no accounts, and no telemetry. This file documents the **threat model, trust boundaries, and known risks** so nothing is left implicitly assumed.

## 1. Assets & Threat Model

| Asset | Threat | Impact | Current Control |
| --- | --- | --- | --- |
| Compiler executable integrity | Replaced with a malicious binary | Poisoned build artifacts | Reproducible builds (CMake + pinned source), gated releases (`plan/roadmap.md`); no signing yet (known gap) |
| User source code | Source leaked during compilation | IP exposure | No network access, no external logs; `temp/` and `build/` stay local |
| Generated executables | Arbitrary code execution | Same privileges as local user | Compiler only emits text and never runs user binaries; execution is the user's choice |
| Test environment | Test outputs executed locally | Local contamination | Fixtures come exclusively from `tests/**.mtm` in this repo; nothing is downloaded |
| Build environment | Poisoned toolchain (`ml64`/`link`/`as`/`ld`) | Poisoned artifacts | Official VS toolchain; no third-party build scripts |

**Trust boundary**: The local user is trusted; **input `.mtm` source is untrusted** (may be third-party examples); **assembly text inside `asm { ... }` is completely untrusted**.

## 2. Data Handling

| Item | Fact |
| --- | --- |
| Personal data collection | None. The compiler collects and uploads nothing |
| Network access | None. Compiler, tests, and gate scripts make no network requests |
| Telemetry / crash reporting | None |
| Temporary files | Intermediate assembly dirs `.matum_masm_*` and test workspace `tests/_test_tmp/`, kept beside outputs or inside the repo—never in the user home dir |
| Logs | Diagnostics on stdout/stderr only; never written to disk unless redirected |

This project performs no personal-data processing. Release notes must never claim data collection.

## 3. Known Security Boundaries (Documented Explicitly, Not Hidden)

1. **`asm { ... }` can emit arbitrary instructions**: Blocks are captured by brace depth and structurally checked in `src/backend/inline_asm.c` (operand shapes, inferable widths, rejecting directives and `ptr`), but **mnemonics are not allow-listed**—syscalls and privileged instructions are permitted. This is a deliberate design choice (FR-15, ADR-0013), meaning compiling untrusted source is equivalent to executing untrusted assembly. Do not compile `.mtm` files from untrusted sources.
2. **Library search paths can point anywhere**: `-L`, `MATUM_LIB_PATH`, and `--config` let the compiler read `.mtm` files from any directory and inject them into the root module. Pin paths in shared scripts to avoid environment hijacking.
3. **No sandbox or resource limits**: Very large sources or deep recursive imports (`module.c`) can exhaust memory. No cap is currently enforced (`plan/risks.md` RISK-06).
4. **No code signing or provenance verification**: Releases are unsigned executables; users verify origin themselves.
5. **Inherited privileges**: Generated executables run with the caller's privileges; misuse of raw heap/pointers can crash (no GC).
6. **Package supply chain (ADR-0016 target model)**: When pulling dependencies from Registry / Git / Local Path, `matum.lock` checksums serve as the trust anchor; third-party package source carries the same untrusted status as `asm {}` blocks.

## 4. Memory & Codegen Safety

| Risk | Description | Control |
| --- | --- | --- |
| Host frontend memory safety | `src/` is C11 with manual memory management | `/W4` warnings, explicit error handling, fatal exit on `grow_array` failure, `datatypes`/`limits` suites |
| Generated code memory safety | Explicit ownership, limited runtime checks | Language spec documents responsibilities (`design/design.md` §1.7); stdlib pairs `init`/`deinit` |
| Integer overflow | Wraps at bit width without trapping | Specified behavior; `*_overflow` helpers provided for explicit checks |
| Undefined behavior | Divide-by-zero, dangling pointers, OOB | Documented as platform-dependent; no diagnostic promised |

## 5. Supply Chain

- **Compiler core**: Zero third-party libraries (NFR-02).
- **Build time**: MSVC / Windows SDK / CMake from official installers; no binaries committed to the repo.
- **Tests & gates**: Python standard library and Node built-ins; no `package.json` dependency tree.
- **Forbidden**: Untrusted scripts, downloading tools over the network, committing `.exe`/`.dll` binaries.
- **"Tools" vs. "dependency source to compile"** (ADR-0020): The ban above covers downloading **tools**. `--fetch` retrieves **source trees to compile**—they are never executed, only read and checksummed:
  - Allowed: per ADR-0020 D5, calling external `git` to clone `https://` sources into `<project>/.matum/deps/`, then recomputing and verifying the source-tree checksum against `matum.lock` (reject on mismatch).
  - Still forbidden: executing any script inside a dependency package (no build scripts / `post-install` / `make` / `cmake`); any scheme other than `https://` (`http://` / `ssh://` / `git://` / `file://` rejected); signature/provenance verification (non-goal per ADR-0020 D7).
  - Residual exposure: external `git` reads global user config (`url.*.insteadOf`, proxies, credential helpers); this repo only clears selected `core.*` keys. The **checksum comparison is the sole backstop** (RISK-18).

## 6. Licensing & Distribution

Open-source software licensed under the **Apache License 2.0** (`SPDX-License-Identifier: Apache-2.0`; see [ADR-0078](./adr/0078-apache2-license-and-spdx.md)). Copyright 2026 Hexminds Technology Co., Ltd. (https://hexminds.com/). Attribution and third-party notices live in root [NOTICE](../NOTICE); full license terms live in root [LICENSE](../LICENSE).

## 7. Incident Response

When a security issue is discovered:

1. Stop using the affected version and preserve evidence (source, command line, artifact hashes);
2. Record it in `tracking/bug-log.md` with a minimal reproducer;
3. If it involves codegen or toolchain poisoning, treat it as an L3 change and assess whether to yank releases;
4. Add a `compile_error` or runtime regression test after fixing.
