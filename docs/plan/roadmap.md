---
title: Matum Roadmap
doc_id: ROADMAP
version: 0.77
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# Roadmap

This file is the **single source of truth** for phases, task groups, and gates. Runtime numbers (case counts, pass rates) live in `development-status.md`, not here.

## 1. Phases

| Phase | Theme | Goal | Status |
| --- | --- | --- | --- |
| M0 | Language core & bootstrap | Host frontend compiles full language subset; bootstrap frontend works; fixed point holds | Done (as of `b156b2a`) |
| M1 | Codegen purification | AST → TAC → asm three layers; backend vtable; dumpable IR | Basically complete; closeout in T-05 |
| M2 | Governance & docs framework | Controlled docs, ADRs, processes, runtime records, end-to-end gates | Done (T-01–T-04, gate G1 passed) |
| M3 | Portability & robustness | Linux C11/Tatum target verification; diagnostic quality; scale limits; env checks | Done: TC-0129 verified Linux C11/Tatum & SysV ABI interop; diagnostics/limits/bootstrap caps in TC-0013/0014/0017/0011/0016; macOS x86_64 hosted landed in M7 (ADR-0054); Linux full language suite closed on both frontends (`TC-0367`, 2027-01-02) |
| M4 | Language extensions & 4-layer model | T-16 four-layer model (Package/Module/Namespace/Symbol, ADR-0016) + `i128/u128` (ADR-0050) + `#[cfg]` (ADR-0056) + IR opt passes (ADR-0029) | Mostly complete (T-16 ①–⑤, `i128/u128` TC-0164, `#[cfg]` TC-0214 closed; Block-Argument SSA optimization moved into M7) |
| M5 | Full bootstrap (L2 multi-file Matum compiler) | T-17: Rewrite and self-host `matumc` in modern Matum (`[[module]]` + `tatum`/`tatum-link` + no CRT) | Achieved (`python tools/bootstrap.py --mode l2` 12-module fixed point matches; L2 full 0-Failed check integrated in `verify.py --bootstrap`) |
| M6 | Bare-metal & OS development | T-18–T-22: `--target=x64-freestanding`, x64 kernel & shell with `tatum` bootloader; kernel evolution moved to `atalanta` (`tatum → matum → atalanta`) | Language & prototype closed (T-18/T-19 done; T-20 ①②③ VMM done; higher-half/sched/userland/FS moved to `atalanta`; UEFI `--target=uefi` tracked in `NP-07`) |
| M7 | Cross-platform hosts, TypeTable, memory safety & next-gen SSA | First-class macOS hosted (ADR-0054) + `std.sys` (ADR-0055) + `TypeId`/`TypeTable` (ADR-0057) + **T-25 memory model (M1–M4, `memory-model-plan.md`)** + `str`/`rune` (NP-10) + Block-Argument SSA opt (ADR-0029) | **In Progress** (ADR-0054/0055/0056/0057 landed; T-25 M1–M4 and core CM slices landed — see `compiler-maturity-plan.md`) |

## 2. Task Groups

| ID | Task | Scope | Depends On | Status |
| --- | --- | --- | --- | --- |
| T-01 | Docs framework skeleton | `docs/index`–`operations`, `adr/`, `plan/`, `process/`, `reference/` | — | Done |
| T-02 | Convert existing design docs | Add frontmatter, register in index, demote HTML to legacy copies | T-01 | Done |
| T-03 | Runtime records | `.ai/` (task cards, sessions, bug log) | T-01 | Done |
| T-04 | Gates & verification entry | `tools/check_docs.py`, `doc_version.py`, `gen_docs_site.py`, `notify.py`, `verify.py`, `.githooks/pre-commit` | T-01 | Done (legacy `verify.ps1` migrated to `tools/verify.py` in `TC-0182`) |
| T-05 | M1 closeout: commit IR/backend | Commit `src/ir/`, `src/backend/x64_ir.*`, and doc sync | — | Done (`dac17c6`, 2026-11-15) |
| T-06 | Linux backend runtime verification | Run suites beyond `bootstrap` on Linux/WSL/MinGW or declare limits | T-05 | **Done (TC-0129)**: Linux C11/Tatum native path covers normal target, freestanding ELF64, and SysV C ABI interop (not full Linux language suite) |
| T-07 | Diagnostic quality | Unified format (`file:line: reason`), fill missing line numbers | — | Done (TC-0013/TC-0014, 2026-11-17; GAP-04 closed) |
| T-08 | Scale limits & memory audit | Expand `limits` suite; register bootstrap fixed array caps | T-05 | Done (TC-0016, 2026-11-17): caps in `low-level-design.md` §1.2, bounds checks emit `error: too many … (limit N)` and exit 1. Dynamic growth of bootstrap caps not yet done |
| T-09 | Module system `require` / symbol import | Legacy `design/module-design-deprecated.md` draft | T-05 | **Deprecated (2026-12-10)**: superseded by ADR-0016 four-layer model (T-16) |
| T-16 | Four-layer code organization (ADR-0016) | ① Package manifest/lock/semver/dep graph (ADR-0018/0019/0020/0042/0045/0046); ② multi-file Module + DAG + 3-tier visibility + `.obj`/`.mtmi`; ③ Namespace & `::`/`.` (ADR-0017); ④ `core`/`alloc`/`std` split (ADR-0030); ⑤ dual-frontend consistency & fixed point | T-05, ADR-0016 | **Closed (2026-12-30)**: ①–⑤ landed (`TC-0024`–`0044`, `TC-0132`–`0141`, `TC-0235`); `BUG-043` fixed in `TC-0135` |
| T-10 | CI and remote | GitHub Actions (`.github/workflows/ci.yml`) with Windows / Linux / macOS jobs (ADR-0054 / MAC-13) | ADR-0054 | macOS local MAC-14 & `TC-0231`–`TC-0240` verified; cloud runners & Linux full suite ongoing (`NP-13`) |
| T-11 | Docs site & search enhancements | Add navigation/search to generated site | T-04 | Pending (non-blocking) |
| T-12 | Milestone doc audit | Check item-by-item per `process/ai-workflow.md` §9 | End of each phase | Periodic |
| T-13 | Stack slot reuse | Live-interval temporary slot allocation in `src/backend/x64_ir.c`; closed RISK-16 | T-05 | Done (TC-0012, 2026-11-16) |
| T-15 | 16-bit 8086 real-mode target | `src/backend/backend_8086.*` + `src/platform/rom8086/`: NASM `-f bin` flat ROM, Bochs verification; integer subset only | T-05 | **S3b achieved** (2026-11-18, TC-0021): segment overrides and far immediates in `asm {}`, VGA POST/INT 10h/B8000 verification. **Next S3c**: clean-room interrupt handlers |
| T-14 | Inline asm using tatum syntax | Replace MASM passthrough with tatum syntax subset rendered per dialect | T-05 | Done (TC-0015, 2026-11-17): ADR-0013 Accepted, `src/backend/inline_asm.c` |
| T-17 | Full bootstrap (L2 multi-file compiler) | 4 phases: OS primitives → `compiler/` multi-file compiler → fixed point → default bootstrap chain | M0, T-16 ②③ | **Achieved** (12-module fixed point matches, `l2_stage3` passes full suite) |
| T-18 | x64 bare-metal target & Bochs shell OS (`TC-0087`) | ADR-0022/0023, `--target=x64-freestanding`, `--no-runtime`, `--entry`, Bochs shell, native `iretq` | T-17, ADR-0022/0023 | **Achieved** (`TC-0088`–`TC-0091`) |
| T-19 | OS compiler & toolchain primitives | `volatile_*` (ADR-0024), atomics/barrier (ADR-0025), restricted fnptrs (ADR-0026), heap hook contract (ADR-0027), monomorphized generics (ADR-0028), `tatum-link` higher-half/ELF64 | T-18, ADR-0022–0028 | **Achieved** (`TC-0092`, `TC-0093`, `TC-0097`, `TC-0098`, `TC-0099`, `TC-0101`) |
| T-20 | Kernel exceptions & memory subsystem | ① unified exception stubs & CR2 dump; ② E820 PMM; ③ dynamic 4-level paging VMM | T-18, T-19 | ①②③ VMM verified in matum (TC-0094–0096); kernel heap dropped (TC-0100); higher-half moved to `atalanta` |
| T-21 | Timer, scheduler & Ring 3 | PIT/APIC, TCB/preemptive sched, TSS, `syscall`/`sysret` | T-20 | Moved to `atalanta` (static user-program codegen in matum per ADR-0044) |
| T-22 | Storage, FS & user program loader | PCI/ATA/AHCI, basic FS, ELF64/PE64 loader | T-21 | Moved to `atalanta` |
| T-23 | Conditional compilation `#[cfg]` (`NP-14`, `FR-37`) | Static stripping of top-level decls & imports, closed predicate set, dual-frontend sync | ADR-0056, T-17 | **Done** (`TC-0214`, `tests/cfg/` 45 cases, 2026-12-29) |
| T-24 | `std.sys` child capture timeout | Full-path timeout in `pkg_fetch.mtm::pf_run_capture` | ADR-0055, TC-0227 | **Done** (`TC-0239`) |
| T-25 | Memory management, access & allocation model (M1–M4 + M5+) | `docs/plan/memory-model-plan.md`: M1 definite init + `errdefer` (ADR-0058); M2 C1 `linear` (ADR-0059); M3 XOR/B1/V1/R1/G1–G3 (ADR-0060); M4 `MaybeUninit`/Arena/N1/atomics/SSA `noalias` (ADR-0061–0064) | ADR-0057, ADR-0032–0039, ADR-0029 | **In Progress / Core landed** (`TC-0260`–`TC-0277`) |

## 3. Execution Order and Scope Boundaries

```
M0–M6 (Completed baseline: bootstrap + T-16 4-layer org + bare-metal/OS primitives + macOS/std.sys/TypeTable)
        │
        ▼
M7 main line (strictly ordered by Performance > Safety > Control > Simplicity):
  P1 Performance: NP-11 Block-Argument SSA (ADR-0029) Lowering -> Opt passes -> Linear-scan regalloc
  P2 Safety:      T-25 Memory model (M1 ADR-0058 -> M2 linear -> sema_mem split -> M3 XOR/B1/V1/R1 -> M4 alloc/noalias)
  P3 Control:     NP-07 (--target=uefi), NP-10 (str/rune), NP-14 (remaining T4 types), §7.2 hardware/debug blind spots
  P4 Stability:   Windows regression cleanup, NP-13 (Linux full suite), NP-15 (L2 driver boundary), M5+ (tatum+matum synergy)
```

- **T-01–T-05, T-16 are complete**: see table above; `design/module-design-deprecated.md` remains `Deprecated`.
- **Platform claims match verified boundaries**: Windows x64 and macOS x86_64 hosted have dual-frontend full-suite & fixed-point baselines in `development-status.md`; Linux now has dual-frontend full-suite & fixed-point baselines as well (`TC-0367` / `CM-03`, `RISK-02` mitigated), with macOS ABI flip (`CM-12` S2b) and GDB verification (`CM-10`) still open.
- **32-bit x86 (IA-32 protected mode)**: currently listed as unimplemented in `charter.md` §3.2; enabling it requires an L3 ADR and a new `x86-freestanding` target.

## 4. Gates

### G1: Governance Framework Ready (M2)

- [x] `python tools/check_docs.py` 0 error and `--selftest` passed (2026-11-15)
- [x] `python tools/doc_version.py --check` clean (2026-11-15)
- [x] `python tools/verify.py --docs-only` passed (2026-11-16, originally `verify.ps1 -DocsOnly`)
- [x] Full test suite green (`python tools/test.py`, numbers in `development-status.md` §3)
- [x] Fixed point holds (`python tools/bootstrap.py --mode all`)
- [x] All controlled docs registered in `index.md`
- [x] `AGENTS.md` and `process/` free of contradictions

### G2: Portability & Robustness (M3)

- [x] GAS path: explicitly documented as unsupported (2026-11-17; see `plan/risks.md` RISK-02)
- [x] All `compile_error` cases include line-number assertions (TC-0017, 2026-11-17)
- [x] `limits` suite covers 5000 symbols / 5000 literals (TC-0011, 2026-11-16)
- [x] Unified diagnostic format (`file:line: reason`) across module stage (TC-0017, 2026-11-17)

## 5. Risks and Follow-ups

See `plan/risks.md`. Mid/long-term gaps compared to mainstream systems languages (restricted `comptime`/`static_assert`, packed bitfields, zero-heap `dyn Trait`, minimal DWARF debug info) are tracked in [plan/next-phase-plan.md](./next-phase-plan.md) §7. Any new task must be registered here before opening a task card (`process/ai-workflow.md` §3).
