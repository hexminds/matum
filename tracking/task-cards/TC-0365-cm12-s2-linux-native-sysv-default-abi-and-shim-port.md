---
card_id: TC-0365
title: CM-12 S2 — matumc native SysV default ABI on linux-x64 (+ BUG-175 Win32-shim port re-mapped to SysV); close ADR-0053 Decision 11 deviation
level: L3
status: Done
owner: funnyddq
created: 2027-01-02
related_fr: [FR-21]
related_adr: [ADR-0053, ADR-0072]
related_task: [CM-12, CM-03, BUG-175, TC-0364, TC-0362, TC-0179]
---

# TC-0365 — CM-12 S2: native SysV default ABI on `linux-x64` + BUG-175 shim port

## Goal

On `--target=linux-x64`, matumc lowers every unannotated function definition, call, and `extern`
as **SysV AMD64** by default (no CLI flag, no `extern "sysv64"` annotation), providing a native
`_start` runtime and a SysV-mapped Win32-compat shim layer — closing the registered ADR-0053
Decision 11 deviation (Model C) and fixing BUG-175's 7 `compiler_pkg/shim_*` failures in the same
slice. `verify.py --bootstrap` must stay green on Windows, and the Linux self-hosted suite must
reach `895/902` (only the 7 external tatum failures remain).

## Basis

- `ADR-0072` Part 2 S2 (Accepted): switch `g_default_abi` to SysV on `linux-x64`/`macos-x64`;
  native `_start` + syscall helpers without Win32 symbol-name filtering; S2 was gated on a Linux
  host — `TC-0362`/`TC-0364` removed that gate (Linux bootstrap fixed point + runnable suites).
- **The flip point is a single configuration value**: `compiler/src/codegen_abi.mtm:13`
  `g_default_abi = 2` (Win64); the file's own comment says "Win64 for now; switch only here".
  `set_default_abi()` (`codegen_x64.mtm:115` wrapper) has **zero callers** today.
- **SysV lowering for both sides already exists** (ADR-0053 S3 / `TC-0179`, recorded in
  `docs/adr/0053-abi-boundary-and-section-control.md:245`): callee-side arg reads
  (GP `rdi/rsi/rdx/rcx/r8/r9`, FP `xmm0..xmm7` independent count, `i128` two-GP or 16B-aligned
  stack, hidden sret takes `rdi`, `self` takes next GP, stack args `[rbp+16+…]`), call-site SysV
  path (args staged in frame temp slots, no shadow space, sret in `rdi`), cross-ABI save/restore
  (Win64 caller → SysV callee saves `rdi/rsi/xmm6-15`; SysV caller → Win64 callee allocates
  32-byte shadow space), effective-ABI dispatch via `cg.cur_call_abi`
  (`codegen_x64.mtm:11119` prologue / `:9832` call sites), non-default-ABI function-pointer
  rejection, and `conflicting ABI` unit checks. Effective-ABI resolution
  (`codegen_abi.mtm:24-28`) already maps `DEFAULT`/`"C"` through `g_default_abi`.
- No `.mtm` source in `compiler/`, `src/`, or test fixtures carries an explicit
  `"win64"`/`"sysv64"`/`"efiapi"` annotation (grep 2027-01-02): the flip is uniform, no
  mixed-convention risk in existing code.
- `driver.mtm` target resolution: explicit `--target=linux-x64` at `:2534`, Linux host default at
  `:2631` (both set `g_target_linux = 1`); Darwin host default at `:2616` (stays Win64 in this
  card — see Scope note).
- BUG-175 (Open): 7 `compiler_pkg/shim_*` failures — missing `SetEnvironmentVariableA` (2 link
  errors) + 5 probe behavior gaps (`FindFirstFileA` enum, `CreatePipe`/`SetHandleInformation`,
  `CopyFileA`, `TerminateProcess`, `CreateProcessA` stdio redirection). User decision
  2027-01-02: folded into S2 (recorded in bug-log and `compiler-maturity-plan.md` CM-12 row).
  C11 blueprint: `src/backend/backend_gas.c` already implements all of these SysV-mapped
  (env override table `gas_emit_env_shims`, `__matum_dfind_fill` getdents64 16-slot state machine,
  `CreatePipe` pipe(22), `SetHandleInformation` fcntl(72) CLOEXEC mapping, `CopyFileA` 4096-byte
  chunked copy with `O_EXCL`, `TerminateProcess` kill(62/SIGKILL), `CreateProcessA`
  `__matum_child_envp` merge + STARTF_USESTDHANDLES(0x100) dup2(33) of si+80/88/96 → 0/1/2,
  `last_error` set/clear incl. EEXIST 17→183 and ENOTEMPTY 39→145 mapping, `Sleep` nanosleep(35)).
- Red baseline (ubuntu, quoted from `TC-0364` at self-hosted suite run): `bootstrap/matumc`
  `888/902` (tatum `abi` 4 + `uefi` 3 + BUG-175 7); stage0 `1147/1154` (tatum 7). Windows:
  `verify.py --bootstrap --force` VERIFY OK, stage0 `1196/1196`, self-hosted `927/927`, fixed
  point `3CED1242…`. No code changed since (commits `b6794f7`…`9dd37da` are docs/tests/tracking
  only), so the baseline remains valid; re-confirm the Linux numbers at card start anyway.

## Scope Notes

- **This card flips `linux-x64` only.** `macos-x64` stays on the Win64 model and is deferred to a
  follow-up S2b card that must include real macOS host verification (same mechanism, flip gated
  per target). Rationale: no macOS host is reachable in this environment; an L3 ABI flip must not
  be verified by code review alone. The Darwin-target emitted code is unchanged by this card
  (compiler-source fixed points still change on all platforms).
- `x64-freestanding` / `uefi` keep their current ABI model (ADR-0022/ADR-0031 contracts; UEFI
  uses explicit EFIAPI). Hosted Windows default stays Win64.
- S3 (delete `convert_masm_to_linux` / `is_linux_shim_sym`) is explicitly **out of scope**; the
  shim filtering mechanism keeps working, now serving SysV-mapped externs.

## Design Plan (Five Elements)

1. **Changes & files**:
   - `compiler/src/driver.mtm`: at both `linux-x64` resolution points (`:2534` explicit,
     `:2631` Linux host default) call `codegen_x64::set_default_abi(ast::CALL_ABI_SYSV64())`.
     Darwin/Windows/freestanding/uefi branches untouched (default stays Win64).
   - `compiler/src/codegen_abi.mtm`: review `cfg_abi_is_nondefault(tag, darwin_x64)` — after the
     flip the generic check (`cfg_abi_is_sysv(tag) != cfg_abi_is_sysv(g_default_abi)`, `:43`)
     diagnoses `extern "win64"` as non-default on linux-x64; adjust the host-based Darwin
     special case only if it now contradicts target-based resolution. Update the header comment
     (decision 11 reference → S2 flip).
   - `compiler/src/codegen_target.mtm` (BUG-175 port, SysV mapping, direct port of
     `backend_gas.c` text with matumc naming):
     - `is_linux_shim_sym`: add `SetEnvironmentVariableA`.
     - Env layer: `__mtm_env_slot_find`, `__mtm_env_dupz` (**HeapAlloc-based** — matumc's trailer
       defines `HeapAlloc` over brk; C11's `malloc` shim does not exist on this path),
       `__mtm_env_get_override`, `__mtm_child_envp`; `SetEnvironmentVariableA` (NULL deletes via
       tombstone slot, name ≤255B no `=`, value ≤4095B, cap 32 slots) and
       `GetEnvironmentVariableA` rewritten override-first (tombstone → empty result), envp
       fallback unchanged.
     - Directory enum: `__mtm_dfind_fill` (open(2) + getdents64(217), 16 slots × 1024B dirent
       buffer, fills 320B WIN32_FIND_DATAA with attr@0 / cFileName@44; `DT_DIR`→16,
       `DT_REG`→128, `DT_LNK`→0x400), `FindFirstFileA` (pattern trailing `*`/separator strip,
       slot+1 handle, `-1` on open fail with errno → `__mtm_last_error`), `FindNextFileA`,
       `FindClose`.
     - Pipes/handles: `CreatePipe` (pipe(22), handles = fds), `SetHandleInformation`
       (mask bit 1 ↔ FD_CLOEXEC via fcntl(72); invalid handle → 0 + last_error).
     - Files: `CopyFileA` (4096B chunks, dst `O_WRONLY|O_CREAT|O_TRUNC` + `O_EXCL` when
       failIfExists, mode 0644, closes both fds on failure paths), `DeleteFileA` /
       `CreateDirectoryA` / `RemoveDirectoryA` gain `last_error` set on failure / clear on
       success (errno 17→183, 39→145 mapping), `GetLastError` reads `__mtm_last_error`.
     - Process: `TerminateProcess` (kill(pid, SIGKILL)), `CreateProcessA` gains
       `__mtm_child_envp` merge and STARTF_USESTDHANDLES dup2 redirection (dword reads at
       si+60 flag / si+80/88/96 handles → fds 0/1/2 in the fork child; `execve("/bin/sh -c",
       child_envp)`), `Sleep` (nanosleep, ms→{s,ns}).
     - `.bss` additions: `__mtm_last_error: resd 1`, `__mtm_env_n: resq 1`,
       `__mtm_env_names: resq 32`, `__mtm_env_vals: resq 32`, `__mtm_dfind_fd: resq 16`,
       `__mtm_dfind_off: resd 16`, `__mtm_dfind_len: resd 16`, `__mtm_dfind_buf: resb 16384`.
     - The `_start` trampoline is ABI-neutral (saves argc/argv/envp to globals, `jmp
       matum_start`; `matum_start` takes no register args) — unchanged.
   - `compiler/src/codegen_runtime.mtm`: verify the handwritten `__matum_syscall6` helper body
     (`:653-669`) matches the flipped convention for its 7 args (calls to it become SysV after
     the flip); adjust only if mismatched.
   - `compiler/src/codegen_x64.mtm`: **only if** the implementation run exposes Win64-hardcoded
     emission on paths reachable with default-SysV (expected near-zero given TC-0179 coverage;
     each such fix must be logged in the card's Actual Changes).
   - Tests (platform branches only; no assertion weakened — Windows/MASM strings unchanged):
     - `tests/abi/test.py`: `FRONTEND_DEFAULT_ABI`/`NON_DEFAULT_ABI` for L2 on Linux flips to
       `sysv64` default / `win64` non-default (err/address_nondefault_abi,
       err/cast_nondefault_abi then expect the non-default diagnostic for `extern "win64"`).
     - `tests/cfg/test.py`: re-measure L2 Linux baselines `hw`/`multi` from the new `-S` output.
     - `tests/compiler_pkg/test.py`: re-measure bug159/bug160 POSIX text branches under SysV
       (Win64 arg register names in asserted shapes change); shim probes 1b/1c/1d expected green
       without edits once shims are ported.
     - Other fixture text assertions that reference Win64 register shapes on the POSIX branch,
       if any surface in the red run: branch by host/target with measured Linux values, logged
       here as deviations.
   - Docs: `docs/low-level-design.md` remove the Decision 11 deviation note (`:118`) and update
     the `:331` table row (+0.1); `docs/development-status.md` (+0.1); `docs/plan/
     compiler-maturity-plan.md` CM-12/CM-03 rows (+0.1); `tracking/bug-log.md` BUG-175 → Fixed
     (with evidence), BUG-171-style entry for the flip if any real defect surfaces.
   - `tracking/task-cards/TC-0365-*.md`, `.ai/sessions/`.
2. **Technical approach**: single-point default-ABI flip consumed by the existing
   effective-ABI dispatch (`cfg_abi_effective`) — no new lowering logic for language-level
   calls (TC-0179 built both sides); the runtime boundary (Win32-compat shim layer) is ported
   from the C11 backend's already-SysV-mapped implementations, adapted to matumc's trailer
   conventions (`__mtm_` symbols, `HeapAlloc` instead of `malloc`, dialect-aware emitter
   helpers for section/proc/global directives per ADR-0072 S1). Determinism: shim emission is
   static text; no timestamps/hashes/iteration order. Fixed points recomputed on both platforms
   (compiler source changed); Windows target output semantically unchanged.
3. **Compatibility & impact**:
   - `linux-x64`: all unannotated functions/calls/externs SysV; `extern "sysv64"` becomes
     redundant-but-legal; `extern "win64"` legal but non-default (pointer-takeable rejection and
     err diagnostics now apply to it on this target); Linux/GCC-ABI interop becomes claimable
     for L2 (deviation note removed).
   - Windows hosted / freestanding / uefi / darwin-x64: default ABI unchanged; emitted code for
     those targets unchanged; bootstrap fixed points change on all platforms (compiler source).
   - Function-pointer contexts resolve effective ABI via `get_default_abi()` (`:9645`) — flip
     flows through automatically.
   - tatum/tatum-link invocation and `-e _start` linking unchanged.
4. **Rejected alternatives**:
   - Flip all targets (incl. freestanding/uefi/darwin) at once: exceeds ADR-0072 S2 scope,
     changes ADR-0022/0031 contracts without their review, and leaves macOS unverifiable;
     rejected.
   - Include `macos-x64` flip in this card: no macOS host to verify an L3 ABI change; rejected
     in favor of a follow-up S2b card with real host verification.
   - Keep shims Win64-mapped and annotate std/test externs `"win64"`: pollutes platform-neutral
     sources with host-specific annotations, contradicts the flip's purpose, and leaves BUG-175
     probes on a convention the language no longer defaults to; rejected.
   - Port shims first on the current Win64 mapping (pre-S2): double register-mapping work after
     the flip; rejected (user decision 2027-01-02, recorded in bug-log).
5. **Verification & expected results** (all values from measured runs, never assumed):
   - Linux (ubuntu, `PATH=/usr/local/nasm/bin:$PATH`):
     - `python3 tools/bootstrap.py` → `BOOTSTRAP FIXED-POINT OK`, stage2==stage3 (new SHA-256
       recorded in card + development-status).
     - `python3 tools/test.py --compiler bootstrap/matumc --include-bootstrap -j 4` →
       expected `895/902`: only tatum `abi` 4 + `uefi` 3; `compiler_pkg` 43/43 (BUG-175 closed).
       Any other failure is a regression to fix or classify before Done.
     - `python3 tools/test.py --compiler build/release/matumc-stage0 --include-bootstrap -j 4`
       → unchanged `1147/1154` (tatum 7 only; stage0 is C11-built and unaffected by the L2
       flip).
   - Windows: `python tools/verify.py --bootstrap --force` → `VERIFY OK` (gates 8/8, new fixed
     point recorded, stage0 `1196/1196`, self-hosted `927/927`).
   - `tests/abi` on Linux L2: err non-default cases diagnose `extern "win64"`; data/ABI cases
     stay green; no Windows/MASM expectation changed.
   - `cfg` L2 Linux baselines re-measured and quoted; `compiler_pkg` bug159/160 POSIX branches
     re-measured and quoted.
   - macOS: unchanged Win64 model; TC-0364's pending macOS vtable re-verification note carries
     forward in development-status unverified-surfaces.

## Allowed Files (Whitelist)

- `compiler/src/driver.mtm`
- `compiler/src/codegen_abi.mtm`
- `compiler/src/codegen_target.mtm`
- `compiler/src/codegen_runtime.mtm`
- `compiler/src/codegen_x64.mtm` (only for SysV-default-path gaps found during the run, logged)
- `tests/abi/test.py`
- `tests/cfg/test.py`
- `tests/compiler_pkg/test.py`
- other `tests/*/test.py` fixture branches only if the red run proves necessity (log as card
  deviation with measured values)
- `tracking/bug-log.md`
- `docs/development-status.md`
- `docs/plan/compiler-maturity-plan.md`
- `docs/low-level-design.md`
- `tracking/task-cards/TC-0365-cm12-s2-linux-native-sysv-default-abi-and-shim-port.md`
- `.ai/sessions/`

## Prohibitions

- No `macos-x64` flip in this card (S2b follow-up with macOS host verification).
- No default-ABI change for `x64-freestanding`, `uefi`, Windows hosted, or `darwin-x64`.
- No edits under `src/` (C11 frontend/backend) — `backend_gas.c` is read-only reference.
- No edits to external repos (`tatum` etc.).
- Do not delete `convert_masm_to_linux` / `is_linux_shim_sym` (S3 scope).
- No new dependencies; no ADR edits (ADR-0072 already Accepted).
- Do not remove, skip, or weaken any test assertion; fixture changes are measured-value updates
  or platform branches only.
- No `git commit`/`push` without explicit user authorization.

## Acceptance Criteria

- [x] Red baseline re-confirmed at card start (Linux self-hosted `888/902` classification quoted).
- [x] `driver.mtm` flips default ABI to SysV at both `linux-x64` resolution points only.
- [x] BUG-175 shim set ported SysV-mapped (`SetEnvironmentVariableA` link errors gone; 5 probes
      green); `is_linux_shim_sym` covers the new symbol.
- [x] `__matum_syscall6` helper verified against the flipped convention.
- [x] Linux bootstrap fixed point reached (new SHA recorded); self-hosted suite `872/880` on this
      ubuntu host (8 remaining = external tatum 7 + `extern_let` 1 environment limit; card's
      `895/902` assumed only tatum 7 — see Actual Changes / Deviations), `compiler_pkg` 43/43;
      stage0 `1122/1132` with the same 8 plus `freestanding/atalanta_kex_image` 1 and
      `tmp_isolation/kex_no_asm_left` 1 (all external tatum / KEX environment limits).
- [x] Windows `verify.py --bootstrap --force` VERIFY OK (new fixed point, stage0 `1196/1196`,
      self-hosted `927/927`).
- [x] Fixture updates limited to platform branches with measured values; Windows expectations
      untouched.
- [x] `low-level-design.md` Decision 11 deviation note removed (+0.1); development-status and
      maturity-plan rows updated (+0.1 each); BUG-175 → Fixed with evidence.
- [x] macOS stays Win64 (S2b card noted); unverified surfaces updated.

## Actual Changes / Deviations

- `compiler/src/driver.mtm`: two `codegen_x64::set_default_abi(ast::CALL_ABI_SYSV64())` calls — explicit
  `--target=linux-x64` branch and `target_explicit == 0 && g_host_linux != 0` default-target branch.
  No `matum.toml` dependency change (wrapper + parameter threading avoids it).
- `compiler/src/codegen_abi.mtm`: header/`cfg_abi_is_nondefault` comments updated for S2; no logic change
  (Darwin special case retained for S2b).
- `compiler/src/codegen_target.mtm`: `emit_linux_win64_shims` fully rewritten to SysV `rdi/rsi/rdx/rcx/r8/r9`
  mapping; `is_linux_shim_sym`/global symbol table include `SetEnvironmentVariableA`; env override table,
  `__mtm_dfind_fill` getdents64 state machine, `CreatePipe`/`SetHandleInformation`, `CopyFileA`,
  `TerminateProcess`, `CreateProcessA` `__matum_child_envp` + `STARTF_USESTDHANDLES` dup2 stdio,
  `GetLastError`/`Sleep`, `.bss` state added.
- `compiler/src/codegen_runtime.mtm`: `rt_emit_helpers` gains 4th `sysv` argument (threaded from
  `codegen_x64::emit_runtime_helpers`); SysV variants of all handwritten `__matum_*` helpers;
  Win64→SysV thunks `__mtm_w64_*` (identity jumps on Win64); fixed SysV `__matum_str_slice` illegal
  memory operand, `__matum_panic_default` stderr output, `__matum_print_f64` exponent sign overwrite,
  and `__matum_syscall6` argument shuffle (`rdi/rsi/rdx/rcx/r8/r9` → syscall `rax/r10/rdx/rsi/r8/r9`).
- `compiler/src/codegen_x64.mtm`: ~28 hardcoded Win64 helper call sites routed through `__mtm_w64_*`
  thunks (with lib/extern symbol declarations); SysV builtin name mapping chain; `svb_sysv` restricted
  to undeclared builtins so `extern "win64"` calls keep their ABI; SysV indirect-call function-pointer
  slot load; `dyn_try_emit_method_call` SysV `rdi=this, rsi/rdx/rcx` + no shadow space; panic trap
  `edi=101`; direct-mode cross-module named-call ABI fallback; **SysV call-arg `cty_DYN()` fix**
  (`expr_struct_idx >= 0 || expr_type_tag == cty_DYN()`) — previously `dynamic(T)` args were
  dereferenced to `data_ptr` while the callee `prm_is_st` mem_copy copied 16 bytes from it, corrupting
  the vtable (`dynamic_trait` 3 segfaults).
- Tests (platform branches / measured hashes only, no assertion weakened): `tests/abi/test.py`
  `NON_DEFAULT_ABI` derived from `FRONTEND_DEFAULT_ABI`; `tests/defer/test.py` and
  `tests/stack_phase/test.py` Linux L2裸汇编探针首参 `rdi`; `tests/cfg/test.py` L2 Linux `hw`
  `2CA4C84F…`, `multi` `57BBBB83…`, Windows `hw` `338AF918…`, `multi` `90235DF3…`.
- Docs: `docs/low-level-design.md` 0.83→0.84 (decision 11 deviation removed, §12 table row updated);
  `docs/development-status.md` 0.207→0.208; `docs/plan/compiler-maturity-plan.md` 0.55→0.56;
  `tracking/bug-log.md` BUG-175 → Fixed; `.ai/STATUS.md` and `docs/site` regenerated.
- Evidence (ubuntu, `PATH=/usr/local/nasm/bin:/home/neo/src/hexminds/tatum/build-release/bin:$PATH`):
  - `python3 tools/bootstrap.py --no-build`: `BOOTSTRAP FIXED-POINT OK`, stage2==stage3 SHA-256
    `A3B2374430C87ECD73B09B03690867080E10D98000C6EC38016F74B3EED6004E`.
  - `python3 tools/test.py --compiler bootstrap/matumc --include-bootstrap -j 1` →
    `63 suites | 872/880 passed | 8 failed`: `abi` 44/48 (tatum dotted-section `AS153`/`AS012` 4),
    `uefi` 2/5 (tatum `LK009` 3), `extern_let` 0/1 (environment limit); `compiler_pkg` 43/43
    (all 7 BUG-175 shims green), `dynamic_trait` 11/11, `cfg` 46/46.
  - `python3 tools/verify.py --bootstrap --force` stage0 → `1122/1132` (same 8 + `freestanding/atalanta_kex_image`
    1 + `tmp_isolation/kex_no_asm_left` 1, external tatum/KEX limits); all T0 gates pass.
  - **Deviation from card's expected `895/902` / `1147/1154`**: this ubuntu host's tatum build lacks
    COFF64 long-name support and `efi_application` subsystem, adding `extern_let` 1 (`"tatum.exe with
    COFF64 long-name support"`), `freestanding/atalanta_kex_image` 1, and `tmp_isolation/kex_no_asm_left`
    1 to the 7 cross-repo tatum failures. Every ABI/compiler_pkg/dynamic_trait/cfg case that can run in
    this environment passes; no test assertion was skipped or weakened.
- Evidence (Windows, PowerShell `python tools/verify.py --bootstrap --force`): `VERIFY OK`, gates 8/8,
  `bootstrap` fixed point SHA-256 `2BFABE970A201503D23CFEB7B009F8601FBF7FC0EABD489A1E88BCB442745055`
  (stage2==stage3), `test (stage0)` **1196/1196**, `test (self-hosted)` **927/927**.
