---
title: Matum + Tatum x64 OS Kernel & Shell Plan (AI Handoff Guide)
doc_id: OS_KERNEL_PLAN
version: 0.12
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum + Tatum x64 OS Kernel & Shell Plan (AI Handoff Guide)

Executable breakdown of **M6 (`T-18`–`T-22`)** from [plan/roadmap.md](./roadmap.md). Authoritative phases & gates remain in `roadmap.md`; measured counts live in [development-status.md](../development-status.md).

---

## 1. Mandatory Constraints

1. **Invariants (`I-01`–`I-12`)**: zero platform dialect in `src/ir/` (`I-02`), single semantic pass (`I-03`), external `tatum`/`tatum-link` (`I-04`), dual-frontend parity and 12-module fixed point (`I-05`).
2. **ADR first (`I-10`)**: new syntax, builtins, or ABI contracts require an `Accepted` ADR first.
3. **Cross-repo read-only (Red Line 11)**: never edit `tatum/` directly; submit five-section handoffs under `tatum/.ai/inbox/`.
4. **TDD & decidable acceptance**: red→green in `tests/freestanding/`, `tests/os_primitives/`, `tests/x64_os/`.
5. **No unauthorized commits**: edit working tree only; bump controlled docs by `+0.1`.

---

## 2. Completed Baseline (as of `d2687c3`, 2026-12-17)

- **T-18 (`TC-0088`–`TC-0091`)**: `--target=x64-freestanding`, `--no-runtime`, `--entry` (`ADR-0022`), interrupt/MMIO contract (`ADR-0023`), dual-frontend Bochs shell OS, native `iretq`.
- **T-19 landed slices**: `volatile_read`/`volatile_write` (`ADR-0024`/`TC-0092`), 6 atomic/barrier builtins (`ADR-0025`/`TC-0093`).
- **T-20a (`TC-0094`)**: unified 0–31 exception stubs, `InterruptFrame`, `#DF`/`#GP`/`#PF` CR2 dump, Shell `ud`/`pf`.
- **T-20b (`TC-0095`)**: E820 4 KiB bitmap PMM (`pmm_init`, `pmm_alloc_page`, `pmm_free_page`), Shell `mem`/`pmmtest`.
- **T-20c① (`TC-0096`)**: dynamic 4-level paging VMM (`vmm_map_page`/`vmm_unmap_page` + `invlpg_addr`), Shell `vmmtest` (map → rw → unmap → `#PF` with matching `CR2`). Kernel heap (`kmalloc`/`kfree`) was dropped (`TC-0100`); higher-half evolution moved to `atalanta`.

| Asset | Path | Role |
| --- | --- | --- |
| 16-bit MBR boot | `tests/x64_os/boot/mbr.asm` | 512B, `INT 13h AH=42h` loader |
| 16→32→64 loader | `tests/x64_os/boot/loader.asm` | E820 (`0x5000`), A20, 4-level identity paging, PE64 load to `0x100000` |
| Asm ISR/I/O glue | `tests/x64_os/kernel/isr.asm` | `lidt_load`, `outb`/`inb`, IRQ1, 0–31 exception stubs, `invlpg_addr` |
| Matum x64 kernel | `tests/x64_os/kernel/kernel.mtm` | PIC, IDT, VGA, COM1, PS/2 ring buffer, shell |
| Bochs test suite | `tests/x64_os/test.py` | Image build + headless serial checks (C11 & L2) |

---

## 3. Slice Roadmap

- **Stage 1 (`T-19` remaining)**:
  - `T-19c`: restricted function pointers (`ADR-0026`/`TC-0097`).
  - `T-19d`: `freestanding` heap hook contract (`malloc`/`realloc`/`free`, `ADR-0027`/`TC-0098`).
  - `T-19e`: `tatum-link` higher-half/VMA-LMA/ELF64 bare-metal output (delivered in `tatum` P28: `TC-382`, `TC-391`–`TC-394`).
- **Stage 2 (`T-20`)**: exception stubs (`TC-0094`), E820 PMM (`TC-0095`), VMM paging (`TC-0096`).
- **Stage 3 (`T-21`)**: timer/APIC, kernel threads & preemptive scheduler, TSS & Ring 3 (`syscall`/`sysret`) — moved to `atalanta`.
- **Stage 4 (`T-22`)**: PCI/ATA/AHCI, filesystem, ELF64/PE64 user loader — moved to `atalanta`.
- **Optional 32-bit x86 (IA-32)**: excluded from `charter.md` §3.2 unless unlocked via L3 ADR.

---

## 4. Cross-Repo Matrix (Matum ↔ Tatum)

| Item | Owner | Status |
| --- | --- | --- |
| `iretq`/`iretd`/`iretw` encoding | Tatum | Done (`TC-378`), integrated in `TC-0091` |
| Higher-half base, VMA/LMA split, ELF64 bare-metal link | Tatum | Delivered in `tatum` P28 (`TC-382`, `TC-391`–`TC-394`) |
| `tatum --syntax=nasm` mixed 16/32/64 boot assembly | Tatum | Available |

---

## 5. Single-Slice Handoff SOP

1. Read `AGENTS.md` → `development-status.md` → latest session handoff → target slice.
2. Create `tracking/task-cards/TC-XXXX-<slug>.md` with whitelist & decidable acceptance; accept ADR first if needed.
3. Confirm green baseline.
4. TDD red → green on both frontends (if compiler) and verify `python tools/bootstrap.py --mode l2`.
5. Bump modified controlled docs (`+0.1`), regenerate docs site, run `python tools/verify.py`.
6. Write session note under `.ai/sessions/` and await explicit approval before committing.
