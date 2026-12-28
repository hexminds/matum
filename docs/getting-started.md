---
title: Matum Getting Started and Source Map
doc_id: GETTING-STARTED
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-28
source_of_truth: true
---

# Getting Started with Matum

> **Chinese mirror**: [`docs/zh-Hans/getting-started.md`](./zh-Hans/getting-started.md). This English document is the single source of truth.
>
> Want the cross-repo picture (`tatum` -> `matum` -> `atalanta`)? Read [`docs/reference/tri-repo-overview.md`](./reference/tri-repo-overview.md).

This guide gets a new developer or AI collaborator from a fresh clone to building `matumc`, running a Matum program, running targeted/full tests, and understanding where every compiler subsystem lives in **15 minutes**.

---

## 1. Prerequisites & Directory Layout

Place `tatum` and `matum` (and optionally `atalanta`) as sibling directories so `tools/env_config.py` discovers them automatically:

```text
<workspace>/
├── tatum/      # assembler & linker (`tatum`, `tatum-link`)
├── matum/      # this repository (`matumc`)
└── atalanta/   # OS kernel & userland (optional consumer)
```

Required tools: **Python 3.10+**, **CMake 3.21+**, **Ninja**, **MSVC (VS) on Windows** or **GCC on Linux**, and a built sibling `tatum` (`build/release/bin/` or `build/debug/bin/`). You do **not** need to initialize VS Developer Command Prompt manually—`tools/build.py` loads `Launch-VsDevShell.ps1` automatically on Windows.

---

## 2. First 10 Minutes: Check, Build, Run, Verify

```sh
# 1. Enable local git pre-commit + commit-msg hooks (once per clone)
python tools/setup_hooks.py

# 2. Pre-flight environment diagnostics (<1s, checks MSVC/GCC, CMake, Ninja, sibling tatum)
python tools/doctor.py

# 3. Build host compiler (Debug -> build/debug/matumc[.exe], Release -> build/release/matumc[.exe])
python tools/build.py -c release
./build/release/matumc --version

# 4. Run one targeted suite (T1, ~3-5s)
python tools/verify.py --category basics

# 5. Run fast regression (T2, ~30s) or full C11 suite (T3, ~60-90s)
python tools/verify.py --fast
python tools/verify.py

# 6. Run full L2 self-hosting fixed-point + L2 0-Fail re-verification (T4)
python tools/verify.py --bootstrap
```

If any tool lives in a non-standard location, copy `.matum.local.example.json` to `.matum.local.json` (gitignored) instead of editing `PATH` or scripts.

---

## 3. One-Page Source Map (C11 L1 vs Matum L2)

Matum maintains two frontends that share the same language specification (`I-05`):
- **L1 (`src/`)**: C11 host seed compiler (also hosts package manifest/SemVer/lockfile/fetch CLI).
- **L2 (`compiler/src/`)**: 12-module self-hosting compiler written in Matum itself.

| Subsystem | C11 Host (`src/`) | Self-Hosting L2 (`compiler/src/`) | Where to Add Tests |
| --- | --- | --- | --- |
| CLI & Driver | `src/main.c` | `compiler/src/driver.mtm` | `tests/outpath/`, `tests/libpath/` |
| Lexer & Tokens | `src/tokens.{h,c}`, `src/lexer.{h,c}` | `compiler/src/tokens.mtm`, `lexer.mtm` | `tests/basics/`, `tests/datatypes/` |
| Parser & AST | `src/ast.{h,c}`, `src/parser.{h,c}` | `compiler/src/ast.mtm`, `parser.mtm` | `tests/basics/`, `tests/generics/` |
| Modules & Visibility | `src/module.{h,c}` | `compiler/src/driver.mtm` | `tests/modules/`, `tests/multimod/` |
| IR & SSA (Platform-Agnostic) | `src/ir/ir.{h,c}`, `irgen.c`, `ssa.c` | *(direct AST -> x64)* | `tests/ir_ssa/` |
| x64 / 8086 Codegen | `src/backend/x64_ir.c`, `backend_masm.c`, `backend_8086.c` | `compiler/src/codegen_x64.mtm`, `backend_8086.mtm` | `tests/freestanding/`, `tests/rom8086/`, `tests/x64_os/` |
| OS Platform Layer | `src/platform/windows/`, `src/platform/linux/` | `compiler/src/driver.mtm` | `tests/sys_exec/`, `tests/extern_let/` |
| Packages / SemVer / Lock | `src/manifest.c`, `semver.c`, `lockfile.c`, `resolve.c`, `fetch.c` | `compiler/src/pkg_meta.mtm`, `pkg_verify.mtm`, `pkg_fetch.mtm` | `tests/manifest/`, `tests/resolve/`, `tests/lockwrite/` |
| Standard Prelude | `src/lib/core.mtm`, `stdio.mtm`, `alloc.mtm`, `memory.mtm` | *(shared)* | `tests/memory/`, `tests/allocator/` |

---

## 4. Standard Development Loop

Follow [`docs/process/dev-test-playbook.md`](./process/dev-test-playbook.md) and [`AGENTS.md`](../AGENTS.md):

```text
Design (Task Card + 5-element proposal) -> Pre-Review -> Implement (TDD)
  -> Verify (tools/verify.py) -> Code Review -> Handoff (.ai/sessions/) -> Commit -> Push
```

- **Never leak platform syntax into `src/ir/`** (`I-02`).
- **Any language or codegen change must keep C11 and L2 in sync** and close with `python tools/verify.py --bootstrap`.
- **Controlled document edits** bump `version` by `+0.1` in the same commit (`docs/zh-Hans/` Chinese mirrors are exempt).
