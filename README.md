# Matum

[English](README.md) | [简体中文](README.zh-Hans.md)

**Matum** is a self-hosting systems programming language and compiler with explicit semantics and deterministic output. It provides a C11 host frontend (`src/`) and a 12-module self-hosted frontend written in Matum (`compiler/src/`), lowering source code into Three-Address Code (TAC IR) and x86-64 / 8086 assembly, then assembling and linking executables or flat ROM images via platform toolchains (Tatum `tatum`/`tatum-link`, MSVC `ml64`/`link`, or NASM).

---

## Key Features

- **Deterministic Compilation**: Identical source code and compiler version produce byte-for-byte identical output, verified via stage1/stage2 fixed-point bootstrapping.
- **Explicit Semantics**: Fixed-width integers, no implicit integer conversions, explicit memory management, and fat-pointer `String` (`{ptr, len}`).
- **Unidirectional Pipeline**: `lexer -> parser -> module -> irgen -> backend -> platform`, with the IR layer completely decoupled from target platforms.
- **Dual-Frontend Parity**: Maintained side-by-side with the C11 host frontend (L1, `src/`) and the 12-module Matum self-hosted frontend (L2, `compiler/src/`).
- **Targets & Toolchains**:
  - Windows x64 (Tatum native syntax / MASM, supporting CRT-free `tatum`/`tatum-link` and MSVC `ml64`/`link`)
  - Linux x64 (Tatum native syntax, ELF64 / SysV AMD64)
  - macOS x86-64 hosted target (`ADR-0054`)
  - `x64-freestanding` and UEFI (`--target=uefi`)
  - 16-bit 8086 real-mode ROM (NASM `-f bin` flat image)
- **Three-Tier Standard Library**: Prebuilt modules in `src/lib/` (`core`, `alloc`, `std`).

---

## Repository Layout

```text
matum/
├── src/                  # C11 host compiler (L1) and standard library
│   ├── ir/               # Target-independent Three-Address Code (TAC IR) & SSA
│   ├── backend/          # x86-64 and 8086 backends
│   ├── platform/         # OS abstractions and assembler/linker drivers
│   ├── lib/              # Matum standard library (.mtm)
│   └── ...               # Lexer, parser, AST, module, package management, utils
├── compiler/src/         # 12-module self-hosted compiler frontend (L2)
├── examples/             # Example programs
├── tests/                # Python 3 test suites
├── tools/                # Build, test, bootstrap, doc gates, and site generator
├── docs/                 # Controlled documentation (English source of truth)
│   └── zh-Hans/          # Simplified Chinese mirror translations
├── .ai/                  # Task cards, bug log, and session handoff notes
├── .githooks/            # Local Git hooks (pre-commit, commit-msg)
├── CMakeLists.txt        # CMake build configuration
├── AGENTS.md             # Development protocol for AI and human collaborators
└── CONTRIBUTING.md       # Contribution workflow and language policy
```

---

## Quick Start

All build, test, bootstrap, and documentation-gate entry points use pure Python 3 standard library scripts under `tools/`.

### 1. Prerequisites

- **Python 3.10+**, **CMake 3.21+**, and **Ninja**
- Windows: **MSVC** (Visual Studio / Build Tools, loaded automatically via `vswhere` + `Launch-VsDevShell.ps1`) and Windows SDK
- Linux / macOS: **GCC** or **Clang**
- Sibling [`tatum`](https://github.com/hexminds/tatum) toolchain (`tatum` / `tatum-link`, auto-detected by `tools/env_config.py`)
- See [docs/getting-started.md](docs/getting-started.md) and [docs/operations.md](docs/operations.md) for setup details and troubleshooting.

### 2. Initialize Hooks and Check Environment

```sh
python tools/setup_hooks.py           # Enable .githooks/ (pre-commit + commit-msg)
python tools/doctor.py                # Diagnose compiler, SDK, tatum, and hooks
```

### 3. Build, Test, and Verify

```sh
# Incremental build (Debug by default; use -c release for Release)
python tools/build.py

# Run a single test suite (T1) or fast regression (T2)
python tools/test.py -c arrays
python tools/test.py --fast

# Run full verification gate (T3: doc gates + build + C11 full suite)
python tools/verify.py

# Run T4 including L2 fixed-point bootstrap and L2 full suite
python tools/verify.py --bootstrap
```

---

## Documentation & Language Policy

All **new** documents, ADRs, task cards, session handoff notes, commit messages, and code comments default to **English as the single source of truth**. Historical Chinese archives under `docs/` are preserved as-is. Optional Simplified Chinese translations live under `docs/zh-Hans/` at matching relative paths.

See [docs/index.md](docs/index.md) for the full documentation map:

- [Getting Started](docs/getting-started.md) ([中文](docs/zh-Hans/getting-started.md)) — 15-minute setup and L1/L2 source map
- [Tri-Repo Overview](docs/reference/tri-repo-overview.md) ([中文](docs/zh-Hans/reference/tri-repo-overview.md)) — `tatum` → `matum` → `atalanta` stack and commands
- [Charter](docs/charter.md) — Vision, non-goals, engineering principles, and architectural invariants
- [Requirements](docs/requirements.md) — Functional (FR) and non-functional (NFR) requirements
- [High-Level Design](docs/high-level-design.md) / [Low-Level Design](docs/low-level-design.md) — Architecture, IR contract, and CLI specs
- [ADRs](docs/adr/README.md) — Architecture Decision Records
- [Roadmap](docs/plan/roadmap.md) / [Status](docs/development-status.md) — Milestones and current measured baseline

---

## Contributing and License

- Please read [CONTRIBUTING.md](CONTRIBUTING.md) and [AGENTS.md](AGENTS.md) before making changes.
- Licensed under the [Apache License 2.0](LICENSE) (see also [NOTICE](NOTICE)).
