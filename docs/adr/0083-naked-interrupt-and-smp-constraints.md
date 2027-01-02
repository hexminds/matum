---
title: Hardened #[naked] / #[interrupt] Contracts and SMP Constraints
adr_id: ADR-0083
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# ADR-0083 Hardened `#[naked]` / `#[interrupt]` Contracts and SMP Constraints

## Status

`Accepted` (2027-01-02; user-approved **Decision 1 Option A** and **Decision 2 Option A**). Extends `ADR-0023` (which remains `Accepted`) with decidable dual-frontend signature rules, explicit error-code / stack-alignment / vector-state contracts, and compiler-level SMP guarantees.

## Background and Problem

`matum` already ships `#[naked]` and `#[interrupt]` on both frontends (`src/backend/x64_ir.c`, `compiler/src/codegen_x64.mtm`, and `backend_8086`), and `TC-0359` (`BUG-168`) restored the `ADR-0023` GP register save/restore sequence (`rax`, `rbx`, `rcx`, `rdx`, `rsi`, `rdi`, `r8`–`r15`) around `#[interrupt]` bodies. However, inspecting the live code reveals six concrete contract gaps that matter as `atalanta` moves toward multi-core (SMP) kernel Bring-Up:

1. **No signature validation on `#[interrupt]` functions.** Neither `src/ir/irgen.c:11722-11725` nor `compiler/src/codegen_x64.mtm:11702-11709` rejects parameters or non-`void`/`()`/`never` return types on `#[interrupt]`. An `#[interrupt]` handler with parameters silently reads arbitrary interrupted register values as arguments.
2. **No error-code exception variant or alignment rule.** On x86-64, hardware pushes 5 qwords (`SS, RSP, RFLAGS, CS, RIP`, 40 bytes) for normal interrupts and 6 qwords (adding `error_code`, 48 bytes) for exceptions such as `#DF`, `#TS`, `#NP`, `#SS`, `#GP`, `#PF`, `#AC`. The current `#[interrupt]` epilogue unconditionally executes `iretq` without popping an error code, and saving 14 GP registers (112 bytes) + `push rbp` (8 bytes) leaves `rsp % 16 == 0` only for the *no-error-code* case.
3. **No XMM / x87 / AVX state contract.** Both backends save the 14 GP registers (excluding `rsp`/`rbp` managed by the frame chain), but do **not** save/restore `xmm0`–`xmm15`, `mxcsr`, or `x87` state. If a handler or a callee uses floating-point/SSE instructions, interrupted context vector state is silently corrupted.
4. **No `DF` (direction flag) / `CLD` / `SWAPGS` boundary.** Neither backend emits `cld` on interrupt entry or defines whether ring-3→ring-0 `swapgs` is compiler-managed or kernel-managed.
5. **Dual-frontend `#[naked]` body check parity gap.** C11 `src/ir/irgen.c:11793-11800` rejects non-`asm` statements in a `#[naked]` body (`"naked function body may only contain asm blocks"`), while the self-hosted compiler's `codegen_x64.mtm` lacks an equivalent check in `emit_func` (audit needed during implementation).
6. **No explicit SMP contract at the compiler boundary.** `matum` provides five-tier `Ordering::*` atomics (`ADR-0063`) and `volatile_read`/`volatile_write` (`ADR-0024`), but has not formally stated what the compiler guarantees (and refuses to guarantee) for multi-core kernels: re-entrancy of generated code, absence of hidden global mutable scratch buffers, per-CPU storage responsibility, and `IF`/spinlock discipline.

## Constraints

- `I-01` unidirectional pipeline; `I-02` `src/ir/` remains free of register names and assembly dialect; `I-03` semantic checks execute once before backend emission.
- `I-04` assembly continues through external `tatum` / NASM tooling.
- `I-05` / `NFR-01` determinism: identical inputs emit byte-identical output.
- `I-06` dual-frontend parity: identical syntax, verbatim diagnostics, and paired positive/`compile_error` tests.
- `I-07` unimplemented rules in this ADR must not be documented as live until their task cards complete.
- `I-10` this ADR must move to `Accepted` before any compiler edits.
- Pre-1.0: breaking changes to previously unvalidated `#[interrupt]` signatures are permitted.
- `ADR-0023` Decision 1 recommended kernel pattern (unified `isr_common_stub` in `tatum` / `#[naked]`) remains valid and recommended.

## Alternatives Considered

### Decision 1 — `#[interrupt]` scope for error codes and vector state

#### Background Knowledge

1. **x86-64 hardware interrupt frame & 16-byte stack alignment (Intel SDM Vol. 3A §6.14.2):**
   - When an interrupt or exception fires in 64-bit mode, the CPU first forces `RSP` down to a 16-byte boundary (`rsp &= ~0xF`) and then pushes **5 qwords** (40 bytes) for normal interrupts/IRQs: `SS`, `RSP`, `RFLAGS`, `CS`, `RIP`. On handler entry, `rsp % 16 == 8`.
   - For exceptions with a hardware error code (`#DF`, `#TS`, `#NP`, `#SS`, `#GP`, `#PF`, `#AC`, `#CP`), the CPU pushes a **6th qword** (`error_code`, 48 bytes total). On handler entry, `rsp % 16 == 0`.
   - Saving all 14 GP registers (`14 * 8 = 112` bytes, `112 % 16 == 0`) plus `push rbp` (`8` bytes) shifts alignment by 8 bytes:
     - **No-error-code entry**: `rsp % 16 == 8` → after 14 pushes (`8`) + `push rbp` → **`rsp % 16 == 0`** (valid for calls and SSE `movaps`).
     - **Error-code entry**: `rsp % 16 == 0` → after 14 pushes (`0`) + `push rbp` → **`rsp % 16 == 8`** (misaligned!).
2. **Why `iretq` crashes on error-code exceptions:** `iretq` unconditionally pops `{RIP, CS, RFLAGS, RSP, SS}`. If a hardware `error_code` (for example, `#PF` code `0x2` = write to non-present page) is still at `[rsp]`, `iretq` loads `0x2` as the return `RIP` and immediately faults again (leading to `#GP` / `#DF` / triple fault).
3. **Why `cld` matters (`RFLAGS.DF`, bit 10):** If interrupted code was executing a backward string operation (`std; rep movsb` inside `memmove` for overlapping buffers), `RFLAGS.DF` is `1` when the handler starts. Both System V AMD64 and Win64 ABIs require `DF == 0` on function entry. Without `cld`, any string/copy loop called from the ISR decrements pointers instead of incrementing them and silently corrupts memory. Because `iretq` restores `RFLAGS`, the interrupted code's original `DF` is preserved automatically.
4. **Why `fxsave64` / `xsave` cannot be emitted blindly:** `fxsave64` needs a 512-byte, 16-byte-aligned buffer and raises `#UD` if `CR4.OSFXSR == 0` (common during early boot before SSE is enabled). `xsave` requires a runtime-sized buffer queried from `CPUID.(EAX=0x0D, ECX=0):EBX` (832 to 2,688+ bytes depending on AVX/AVX-512). Unconditionally saving vector state in every IRQ would break early boot and bloat every kernel/IST stack frame.

#### Concrete Illustrations

```text
No-error-code entry (e.g. IRQ0 timer)        Error-code entry (e.g. #PF vector 14)
-------------------------------------        -------------------------------------
[+40] old SS       (CPU aligned RSP to 16)   [+48] old SS       (CPU aligned RSP to 16)
[+32] old RSP                                [+40] old RSP
[+24] old RFLAGS                             [+32] old RFLAGS
[+16] old CS                                 [+24] old CS
[ +8] old RIP      <-- rsp % 16 == 8         [+16] old RIP
      push rax..r15 (112B)                   [ +8] error_code   <-- rsp % 16 == 0
      push rbp      (8B)                           push rax..r15 (112B)
      --> rsp % 16 == 0 (call-safe!)               push rbp      (8B)
      iretq pops {RIP..SS} cleanly                 --> rsp % 16 == 8 (MISALIGNED!)
                                                   iretq pops error_code AS RIP -> CRASH
```

- **Missing `cld` hazard:** User/kernel code runs `memmove` (overlapping copy, sets `DF = 1`) → timer IRQ fires → handler calls `memcpy` → without `cld`, `rep movsb` walks *backward* from `dst` and overwrites adjacent heap/stack objects.
- **Unvalidated parameter hazard:** If `#[interrupt] unsafe function isr(code: u64): void` were allowed, the compiler would read `rdi`/`rcx` as `code`, which actually holds whatever arbitrary value the interrupted program had in that register.

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| A: **Minimal safe contract**: `#[interrupt]` is strictly *no-error-code*, 0-arg, `void`/`()`/`never`, GP-only (`rax`–`r15`), emits `cld` on entry, documents FP/SSE caller responsibility; error-code exceptions (`#PF`, `#GP`, `#DF`, ...) **must** use `#[naked]` / `tatum` `isr_common_stub` | Minimal compiler complexity; zero risk of bloating every IRQ with 512-byte `fxsave64` frames or breaking FPU-disabled early-boot kernels; explicit and predictable stack layout (`rsp % 16 == 0` guaranteed after `push rbp`) | Handlers for error-code exceptions still require a small assembly stub; calling arbitrary external functions that use SSE inside `#[interrupt]` requires discipline | **Accepted** |
| B: Add `#[interrupt(error_code)]` + automatic `fxsave64`/`xsave` in compiler prologue/epilogue | Allows writing `#PF`/`#GP` handlers and FP-using ISRs directly in Matum without stubs | `fxsave64` requires 512-byte 16-byte-aligned buffers and fails with `#UD` if `CR4.OSFXSR == 0` (early boot); `xsave` size is runtime-dependent via `CPUID`; adds significant ABI/frame complexity to both C11 and L2 backends | Rejected (defer until a concrete kernel need triggers review) |
| C: Leave `#[interrupt]` unconstrained (current state) | Zero implementation work | Allows silent register/stack corruption on parameterized handlers, error-code exceptions, and dual-frontend divergence | Rejected |

### Decision 2 — SMP & per-CPU state model at the compiler boundary

#### Background Knowledge

1. **`cli` / `sti` only protects the *local* CPU:** `cli` clears `RFLAGS.IF` on the executing logical core only. On a multi-core machine, CPU 0 running with `IF = 0` and CPU 1 running in parallel can still enter the same critical section at the exact same cycle.
2. **`volatile` is NOT an SMP synchronization primitive:** `volatile_read` / `volatile_write` (`ADR-0024`) tells the compiler "do not delete, merge, or reorder this memory access" (designed for hardware MMIO registers). It emits plain `mov` instructions with no `lock` prefix and no memory barrier. Both the compiler (for neighboring non-volatile stores) and the CPU's out-of-order store buffer can still reorder operations across cores.
3. **Why hidden compiler global scratch state breaks SMP:** If a compiler-generated prologue, stack probe, or `core` helper temporarily stashes a value in a module-global variable (e.g. `static saved_rax: u64`), two cores entering the same `#[interrupt]` handler concurrently overwrite each other's saved register before restoring it, causing nondeterministic register corruption.
4. **Why `swapgs` cannot be emitted blindly by the compiler:** On x86-64, `swapgs` swaps `IA32_GS_BASE` and `IA32_KERNEL_GS_BASE`. If an interrupt fires from ring 3 (user → kernel), `swapgs` is required to switch to the kernel per-CPU struct; if it fires from ring 0 (kernel → kernel), executing `swapgs` *swaps back to the user GS base* and crashes the kernel. Only the kernel's entry stub (which inspects the saved `CS & 3` RPL bits) knows whether a ring transition occurred.

#### Concrete Illustrations

```matum
// WRONG (SMP data race): volatile does NOT publish 'payload' before 'ready' across cores
unsafe function producer_bad(payload: pointer(u64), ready: pointer(u64)): void {
    volatile_write(payload, 42);
    volatile_write(ready, 1);  // Other CPU may observe ready==1 while payload is still stale!
}

// RIGHT (SMP-safe): Release/Acquire establishes happens-before across cores (ADR-0063)
unsafe function producer_ok(payload: pointer(u64), ready: pointer(u64)): void {
    atomic_store(payload, 42, Ordering::Relaxed);
    atomic_store(ready, 1, Ordering::Release);
}
```

```matum
// WRONG (local-only): cli does NOT stop CPU 1 from modifying shared_queue concurrently
unsafe function enqueue_bad(): void {
    asm { "cli" }
    // ... mutate shared_queue ...
    asm { "sti" }  // Also clobbers caller's IF if interrupts were already disabled!
}

// RIGHT (conceptual kernel pattern): save/restore RFLAGS + atomic spinlock
//   1. Save caller RFLAGS (pushfq) and disable local IRQs (cli)
//   2. Acquire atomic SpinLock (compare_exchange Acquire)
//   3. Mutate shared_queue
//   4. Release SpinLock (store Release)
//   5. Restore caller RFLAGS (popfq, only re-enables IF if it was previously 1)
```

```text
// Ring-conditional swapgs belongs in the kernel entry stub, NOT compiler prologue:
isr_entry:
    test qword [rsp + 8], 3   ; check saved CS.RPL (assuming no error code; +16 if error code)
    jz   .from_kernel         ; ring 0 -> ring 0: DO NOT swapgs!
    swapgs                    ; ring 3 -> ring 0: switch to kernel per-CPU GS base
.from_kernel:
    ...
```

| Option | Pros | Cons | Decision |
| --- | --- | --- | --- |
| A: **Zero-magic SMP contract**: compiler never emits hidden global mutable scratch state in functions, `#[interrupt]` handlers, or runtime helpers; `volatile` does **not** imply inter-CPU ordering (use `Ordering::*` atomics); per-CPU storage (`gs:`/`IA32_GS_BASE`, `swapgs`), IST stacks, and `cli`/`sti`+spinlock guards remain explicit `unsafe` kernel code | Keeps compiler simple, deterministic, and independent of OS paging/GDT/TSS layout; prevents hidden data races in SMP kernels | Kernel must implement `per_cpu`, `SpinLock`, and `IrqGuard` explicitly (matching `atalanta`'s existing design) | **Accepted** |
| B: Add language-level `#[thread_local]` / `#[per_cpu]` and compiler-managed spinlocks | Slightly less boilerplate in kernel code | Couples compiler IR/backend to OS-specific GS/FS/TLS ABI and allocator hooks; out of scope for `CM-22` | Rejected |

## Decision

### 1. `#[naked]` Contract (Dual-Frontend Parity)

1. Must be declared `unsafe function`. Diagnostic (existing, verbatim):
   `'#[naked]' function must be declared 'unsafe function'`
2. Cannot be combined with `#[interrupt]` or `#[panic_handler]`.
3. Body statements may contain **only** `asm { ... }` blocks (enforced on **both** C11 and self-hosted frontends). Diagnostic (verbatim):
   `naked function body may only contain asm blocks`
4. Backend emits **no** prologue, **no** epilogue, **no** stack frame probe, **no** register saves, and **no** implicit `ret`. The function label opens directly onto the emitted inline-asm instructions.

### 2. `#[interrupt]` Contract (No-Error-Code x64 Entry)

1. Must be declared `unsafe function`. Diagnostic (existing, verbatim):
   `'#[interrupt]' function must be declared 'unsafe function'`
2. Cannot be combined with `#[naked]` or `#[panic_handler]`.
3. **Signature restriction**: an `#[interrupt]` function must take **0 parameters** and return **`void`**, **`()`**, or **`never`**. Diagnostic (verbatim, both frontends):
   `'#[interrupt]' function must take no parameters and return void, (), or never`
4. **No-error-code x86-64 frame contract**:
   - Assumes CPU entered via a **no-error-code** interrupt/trap gate (hardware pushed 5 qwords: `SS, RSP, RFLAGS, CS, RIP`; per AMD64/Intel SDM, CPU aligns `RSP` to 16 bytes before pushing, so `rsp % 16 == 8` on entry).
   - Prologue pushes all 14 GP registers (`rax`, `rbx`, `rcx`, `rdx`, `rsi`, `rdi`, `r8`–`r15` — 112 bytes), emits `cld` (so string/ABI ops never inherit `RFLAGS.DF = 1` from interrupted code), and executes `push rbp; mov rbp, rsp`. At this point `rsp % 16 == 0`, preserving 16-byte stack alignment for all `frame % 16 == 0` bodies and nested calls.
   - Epilogue executes `mov rsp, rbp; pop rbp`, pops the 14 GP registers in reverse order, and executes `iretq` (which restores `RFLAGS`, including the interrupted `DF` and `IF` bits).
   - Error-code exceptions (`#DF`, `#TS`, `#NP`, `#SS`, `#GP`, `#PF`, `#AC`, `#CP`) **must not** use `#[interrupt]` directly; use a `#[naked]` or `tatum` `isr_common_stub` that normalizes the frame (see `ADR-0023` Decision 1).
5. **Vector / FPU state contract**: `#[interrupt]` preserves GP registers only (`rax`–`r15`, `rbp`, `rsp`). Direct FP/SSE/AVX instructions inside an `#[interrupt]` function body are **not** implicitly saved; if a handler or its callees use vector registers while interrupted code may hold live vector state, the handler must save/restore via an explicit `#[naked]` / `tatum` stub.

### 3. Compiler-Level SMP Constraints

1. **No hidden mutable scratch state**: compiler-generated prologues, epilogues, stack probes, `#[interrupt]` stubs, `#[naked]` bodies, and `core` runtime helpers must **never** read or write a shared global mutable scratch variable. All compiler temporaries live in registers or on the active stack (per-CPU kernel stack or IST stack).
2. **Interrupts and atomics are orthogonal**:
   - `volatile_read` / `volatile_write` (`ADR-0024`) forbid compiler elimination/coalescing for MMIO, and provide **zero** inter-CPU ordering or atomicity guarantees.
   - Cross-CPU synchronization **must** use `atomic_*` with explicit `Ordering::*` (`ADR-0063`).
   - On x86-64, disabling interrupts (`cli`) protects only against local-CPU interrupt re-entrancy, **never** against another CPU executing concurrently; SMP critical sections require both local IRQ masking (if shared with an ISR) and an atomic lock.
3. **No implicit `swapgs` / per-CPU base**: `matumc` does not emit `swapgs` or reference `gs:`/`fs:` implicitly. Ring-3→ring-0 transitions and per-CPU pointer access belong in explicit `unsafe` kernel code (typically the `tatum` / `#[naked]` entry stub).
4. **Re-entrancy guarantee**: every `#[interrupt]` handler uses only its own stack frame and caller-managed state, so identical handlers may run concurrently on multiple CPUs without compiler-introduced races.

### 4. Planned Incremental Slices (After Approval)

- **S1**: Dual-frontend `#[interrupt]` signature check + self-hosted `#[naked]` body check parity + `compile_error` tests.
- **S2**: Emit `cld` in `#[interrupt]` prologue on both x64 backends + update `tests/freestanding/test.py` assertion.
- **S3**: Document the SMP contract in `docs/low-level-design.md` and note `atalanta` handoff expectations (no code change required in `matum` beyond S1/S2).

## Positive / Negative Examples

### Positive: valid no-error-code `#[interrupt]` handler (x64 freestanding)

```matum
// Compiled with: matumc --target=x64-freestanding --no-runtime isr.mtm -o isr.obj
extern "C" function pic_send_eoi(irq: u8): void;

#[interrupt]
unsafe function irq0_timer_handler(): void {
    // Hardware pushed SS, RSP, RFLAGS, CS, RIP (no error code).
    // Compiler pushes rax..r15 (14 regs), executes cld, sets up rbp (rsp % 16 == 0),
    // runs body, restores rbp and r15..rax, and exits via iretq.
    pic_send_eoi(0);
}
```

### Positive: error-code exception via `#[naked]` stub (`ADR-0023` pattern)

```matum
#[naked]
unsafe function page_fault_stub(): void {
    asm {
        // CPU pushed error code on top of RIP/CS/RFLAGS/RSP/SS.
        // Push vector number, jump to shared stub that saves GPRs, aligns stack,
        // calls Matum isr_dispatch(frame), drops vector+errcode, and runs iretq.
        "push 14"
        "jmp isr_common_stub"
    }
}
```

### Negative: rejected forms (must fail on both frontends)

```matum
// Missing unsafe
#[interrupt]
function bad_safe_isr(): void {}
// error: '#[interrupt]' function must be declared 'unsafe function'

// Parameters are forbidden (no defined calling convention from hardware gate)
#[interrupt]
unsafe function bad_param_isr(code: u64): void {}
// error: '#[interrupt]' function must take no parameters and return void, (), or never

// Non-void return is forbidden (hardware ignores rax on iretq)
#[interrupt]
unsafe function bad_ret_isr(): i32 {
    return 0;
}
// error: '#[interrupt]' function must take no parameters and return void, (), or never

// Non-asm statement inside #[naked] body (must be rejected on BOTH frontends)
#[naked]
unsafe function bad_naked_body(): void {
    let x: i32 = 1;
}
// error: naked function body may only contain asm blocks
```

## Negative Consequences

- Kernel authors cannot write error-code exception handlers (`#PF`, `#GP`, `#DF`) purely with `#[interrupt]` and must keep a small `#[naked]` or `tatum` assembly trampoline.
- Adding `cld` adds 1 byte / 1 cycle to every `#[interrupt]` entry (negligible compared to 14 `push`/`pop` pairs and `iretq`).
- Any existing `#[interrupt]` test or code that declared dummy parameters or returned `i32` will become a compile error once S1 lands (pre-1.0 accepted).
- Floating-point/SSE state is not automatically protected in `#[interrupt]`; callers using SSE in interrupts must save it explicitly in a stub.

## Invariant Compliance Check

- `I-01`: compliant — signature and body checks run in frontend/IR-gen; `cld` and save/restore stay in x64 backends.
- `I-02`: compliant — no register names or x86 instructions enter `src/ir/`.
- `I-03`: compliant — attribute/signature validation completes before backend emission.
- `I-04`: compliant — output still routes through external `tatum`/NASM.
- `I-05`: compliant — deterministic prologue/epilogue sequence.
- `I-06`: compliant — S1/S2 require paired positive and verbatim `compile_error` tests on both frontends.
- `I-07`: compliant — marked `Proposed`; unimplemented checks are explicitly labeled as target contract.
- `I-08`: compliant — new ADR starts at `0.1`; updated index files bump `+0.1`.
- `I-09`: compliant — single source of truth lives in Markdown.
- `I-10`: satisfied — this `Accepted` ADR precedes any implementation task card.
- `I-11`: compliant — implementation card will link `FR-30` and update `docs/traceability.md`.
- `I-12`: compliant — no host OS leakage; affects freestanding x64 (and `#[naked]` check applies target-agnostically).

## Review Triggers

- `atalanta` needs direct Matum-only `#[interrupt(error_code)]` handlers (without an assembly stub) → open a new ADR defining the error-code frame pop and alignment contract.
- Kernel ISRs begin using SSE/AVX intentionally and require compiler-managed `fxsave64`/`xsave` → revisit Decision 1 Option B.
- `matum` adds a second freestanding architecture (e.g. `arm64-freestanding`) → generalize the register-save and IRQ-state contract per architecture.
- Language adds native per-CPU / thread-local storage keywords (`#[per_cpu]` / `#[thread_local]`) → revisit Decision 2 Option B.
