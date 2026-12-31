# Matum

**Matum** is a self-hosting systems programming language and compiler with explicit semantics and deterministic output. It provides a C11 host frontend (`src/`) and a self-hosted frontend written in Matum itself (`matumc.mtm`), lowering source code into Three-Address Code (TAC IR) and x86-64 / 8086 assembly, then assembling and linking executables or flat ROM images via platform toolchains (MSVC `ml64`/`link`, Tatum `tatum`/`tatum-link`, or NASM).

---

## Key Features

- **Deterministic Compilation**: Identical source code and compiler version produce byte-for-byte identical assembly, verified via stage1/stage2 fixed-point bootstrapping.
- **Explicit Semantics**: Fixed-width integers, no implicit integer conversions, explicit memory management, and fat-pointer `String` (`{ptr, len}`).
- **Four-Layer Unidirectional Pipeline**: `lexer -> parser -> module -> irgen -> backend -> platform`, with the IR layer completely decoupled from target platforms.
- **Dual-Frontend Parity**: Maintained side-by-side with the C11 host frontend and `matumc.mtm` self-hosted frontend.
- **Targets & Toolchains**:
  - Windows x64 (MASM assembly, supporting MSVC `ml64`/`link` and CRT-free `tatum`/`tatum-link`)
  - 16-bit 8086 real-mode ROM (NASM `-f bin` flat image)
  - Linux x64 / GAS (kept experimentally in tree; not a primary release target)
- **Standard Library**: Prebuilt modules in `src/lib/` (`stdio`, `memory`, `buffer`, `fileio`, `jsonc`, etc.).

---

## Repository Layout

```text
matum/
├── src/                  # C11 host compiler source code and standard library
│   ├── ir/               # Target-independent Three-Address Code (TAC IR)
│   ├── backend/          # x86-64 (MASM/GAS) and 8086 backends
│   ├── platform/         # OS abstractions and assembler/linker drivers
│   ├── lib/              # Matum standard library (.mtm)
│   └── ...               # Lexer, parser, AST, module, package management, utils
├── matumc.mtm            # Self-hosted compiler frontend written in Matum
├── examples/             # Example programs
├── tests/                # PowerShell test suites and generated reports
├── tools/                # Doc gates, version lock, and static site generators
├── docs/            # Controlled project documentation (charter, specs, ADRs, plans)
├── .ai/                  # Task cards, bug log, and session handoff notes
├── .githooks/            # Local Git hooks (pre-commit)
├── CMakeLists.txt        # CMake build configuration
├── build.ps1             # Incremental build and test wrapper
├── test.ps1              # Test suite runner
├── bootstrap.ps1         # Fixed-point self-hosting bootstrap script
├── verify.ps1            # Pre-delivery full verification gate (docs + build + tests)
├── AGENTS.md             # Development protocol for AI and human collaborators
└── CONTRIBUTING.md       # Contribution workflow and standards
```

---

## Quick Start (Windows)

### 1. Prerequisites

- MSVC toolchain (Visual Studio / Build Tools) and Windows SDK
- CMake and Ninja
- Python 3.10+ (required for build, test, bootstrap, and documentation gates)
- Node.js 22+ (for HTML test report generation)
- See [docs/09-operations.md](docs/09-operations.md) for exact versions and troubleshooting.

### 2. Initialize Hooks and Environment

CMake configure (including `.\build.ps1`) automatically sets `git config --local core.hooksPath .githooks` when unset (disable with `-DMATUM_INSTALL_GIT_HOOKS=OFF`). For doc-only setups before running CMake, use `tools/setup_hooks.py`:

```powershell
python tools/doctor.py                # Diagnose MSVC/SDK, tatum, hooks, and optional tools
python tools/setup_hooks.py           # or: python tools/setup_hooks.py --check
```

### 3. Build and Test

```powershell
# Incremental build and run the full test suite
.\build.ps1

# Build only (skip tests)
.\build.ps1 -SkipTest

# Run all tests or a single category
.\test.ps1
.\test.ps1 -Category basics

# Run the full verification gate (doc checks + version lock + site check + build + tests)
.\verify.ps1
```

### 4. Self-Hosting Bootstrap

```powershell
# Two-stage fixed-point bootstrap using the default Tatum toolchain
.\bootstrap.ps1

# Two-stage fixed-point bootstrap using the MSVC toolchain
.\bootstrap.ps1 -NoClean -Toolchain msvc
```

---

## Documentation

All controlled project facts live under `docs/`. See [docs/00-index.md](docs/00-index.md) for the full map:

- [Charter](docs/01-charter.md) — Vision, non-goals, engineering principles, and architectural invariants
- [Requirements](docs/03-requirements.md) — Functional (FR) and non-functional (NFR) requirements
- [High-Level Design](docs/05-high-level-design.md) / [Low-Level Design](docs/06-low-level-design.md) — Architecture, IR contract, and CLI specs
- [ADRs](docs/adr/README.md) — Architecture Decision Records
- [Roadmap](docs/plan/roadmap.md) / [Status](docs/plan/status.md) — Milestones and current measured baseline

---

## Contributing and License

- Please read [CONTRIBUTING.md](CONTRIBUTING.md) and [AGENTS.md](AGENTS.md) before making changes.
- **Implemented vs. Target Design**: The current implementation targets Windows x64 (MASM / Tatum) with file-level modules; the four-layer package model and `matum::*` stdlib namespace are target designs tracked in [docs/plan/roadmap.md](docs/plan/roadmap.md) and [docs/01-charter.md](docs/01-charter.md) §3.3.
- Licensed under the [Apache License 2.0](LICENSE) (see also [NOTICE](NOTICE)).
