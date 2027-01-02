---
title: Matum Low-Level Design (Contract Index)
doc_id: LLD
version: 0.88
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-02
source_of_truth: true
---

# Low-Level Design (Contract Index)

This document is the **index of cross-module contracts**: it collects details scattered across `design/` and `implementation/` in one place and pins conventions that would break compatibility if changed. Detailed algorithms and data structures live in those documents; this file provides authoritative summaries and pointers without duplicating bodies.

> Conflict resolution: contract clauses defer to this document; implementation details defer to code and `design/architecture.md`; language behavior defers to `design/keywords.md` and `design/design.md`.

## 1. Compilation Units and Stage Contracts

| Stage | Input | Output | Failure Behavior |
| --- | --- | --- | --- |
| Lexing | Source text (UTF-8) | `Token[]` (kind, lexeme, line; each `asm` block is one token) | Unclosed string/`asm`, invalid char → diagnostic and exit 1 |
| Parsing | `Token[]` | Root `ASTNode*` program | Syntax error → diagnostic + line, exit 1 |
| Modules | Root AST + `import` list | Merged root AST (non-root module symbols renamed) | Module collision, cycle, private access, alias conflict → diagnostic, exit 1 |
| Lowering | Merged AST | `IrProgram` (`IrFunc[]`, `IrGlobal[]`, literal pools) | Unknown symbol, type mismatch, overload ambiguity → diagnostic, exit 1 |
| Emission | `IrProgram` + `Backend` | Assembly text (`CodeBuf`) | Internal invariant failure → abort with error (bug) |
| Platform | Assembly text | `.asm` file or executable | Assembler/linker failure → pass through stderr, exit 1 |

**Contract**: Stages communicate solely through the data structures above; hidden shared state (e.g., emission querying the AST) is forbidden.

**Target-state note (ADR-0016 Accepted, in progress)**: Under the four-layer model, a Package resolution stage (manifest/lock/version/dependency graph) precedes Module loading, Module expands to multi-file DAG + three-layer visibility, and Namespace resolution preserves I-03 (resolve semantics once). The table above describes the current baseline (ADR-0005); per P-04/I-07, do not document unimplemented target stages as existing behavior. Per-slice L2 ADRs under T-16 govern contract updates.

### 1.1 Inline Assembly Contract (ADR-0013)

`asm { ... }` text is captured verbatim by brace depth during lexing (single token); `irgen` stores it with the `asm` keyword's line inside `IR_ASM` (`text` + `line`). At emit time, `src/backend/inline_asm.c` parses it into statements and renders them for the target dialect. Dialect rules live strictly in the backend; `IR_ASM` contains no register or section names (I-02).

Allowed forms: labels `name:`; instructions (mnemonics are **not** allowlisted; optional `lock`/`rep` prefixes); `//` line comments and non-nested block comments; `;` as statement separator; memory operands `[base ± disp]`, `[base + index*scale + disp]`, `[sym]`, `[sym ± disp]`; explicit widths `byte|word|dword|qword`; immediates.

Additional 8086-only forms (`--target=8086-rom`, ADR-0013 §5): segment overrides `[es:di]`, `[es:bx + si + 4]`, `word [es:di]`, `[es:0x40]`; far immediates `call 0C000h:0003h`. On x64 targets these emit `segment override 'es:' is only supported on the 8086-rom target` and `far pointer operands are only supported on the 8086-rom target`.

Rejected (`<file>:<line>: error: inline asm: <reason>`, no passthrough fallback): `#` meta-statements, data/section directives, `ptr` keyword, `%reg`, manual `[rip + ...]`, unclosed block comments or brackets, bare absolute addresses without register or symbol, memory operands with ambiguous width, and **mixing symbol with register** (`[sym + rcx*4]`, `[rax + sym]`: emits ADDR32 relocation and fails with `LNK2017` on Win64; `lea` the address first).

Migration table (legacy → Tatum subset):

| Legacy (raw MASM passthrough) | New (Tatum subset) | Note |
| --- | --- | --- |
| `mov dword ptr [sym], eax` | `mov dword [sym], eax` | Renderer inserts `ptr` |
| `mov eax, [sym]` | `mov eax, [sym]` | Register operand infers width |
| `mov dword ptr [rbp-8], 1` | `mov dword [rbp - 8], 1` | Spaces allowed around operators |
| `mov eax, 1 ; init` | `mov eax, 1 // init` | `;` is now a statement separator |
| `mov eax, [rip + sym]` (GAS) | `mov eax, [sym]` | Target dialect controls `rip` |
| `mov eax, [sym + rcx*4]` | `lea rdx, sym` + `mov eax, [rdx + rcx*4]` | Cannot mix symbol and register (`LNK2017`) |

Per-target rendering: Windows MASM uses `<size> ptr [...]`; Linux outputs Tatum native syntax without `ptr`, and Tatum resolves symbol memory operands with x64 RIP-relative addressing. `backend_gas.c` is a historical filename and does not emit GNU GAS dialect.

### 1.2 Conditional Compilation `#[cfg]` Contract (ADR-0056 / `FR-37`, implemented, `TC-0214`)

> Implemented on both `stage0` and `matumc`; `tests/cfg/` locks the predicate truth table, skipper boundaries, target matrix, and all diagnostics.

- **Syntax & placement**: `#[cfg(<predicate>)]` may appear only in a contiguous attribute block before top-level declarations/imports (composable with `export`/`public`/`package`/`private`/`unsafe`/`const`/`extern` and existing attributes). Allowed targets: `import`/`use`, function defs and `extern` decls (including `extern "<abi>"`), global `let`/`extern let`, `struct`/`class`/`enum`/`type`/`trait`. Forbidden on `module`, statements/expressions inside functions, `struct`/`class` fields or methods, `enum` variants, and `trait` method signatures. Multiple `#[cfg]` on one item AND together.
- **Predicate set**: `target_os` ∈ `{"windows", "linux", "darwin", "uefi", "none"}` (`"uefi"` via `--target=uefi`, `ADR-0031` / `TC-0284`); `target_arch` ∈ `{"x86_64", "x86"}`; bare `freestanding`. Combinators: `all(...)`/`any(...)` (≥1 arg), `not(...)` (exact 1 arg), arbitrarily nested, no empty parens or trailing commas. Evaluated non-short-circuiting at parse time (both sides validate keys and values) without reading env, clock, or filesystem.
- **Target mapping**: Windows x64 hosted → `("windows", "x86_64", false)`; Linux x86_64 → `("linux", "x86_64", false)`; macOS x86_64 → `("darwin", "x86_64", false)`; `x64-freestanding` → `("none", "x86_64", true)`; `8086-rom` → `("none", "x86", true)`; `uefi` → `("uefi", "x86_64", true)`.
- **Target injection**: `stage0` `src/platform/` exposes `platform_target_os_name()` (no `#ifdef`); `src/main.c` combines it with `target_8086`/`target_freestanding` and calls `parser_set_cfg_target(...)` before root parsing (shared with nested `import`s). `matumc` `compiler/src/driver.mtm` calls `set_cfg_target(os_id, arch_id, freestanding)`. Parsers do not depend on drivers or platform preprocessor macros.
- **Skipping**: Top-level attribute loops pre-scan contiguous `#[...]` blocks and evaluate `cfg`. If all are active, strip `cfg` and continue normal parsing. If any is `false`, skip remaining attributes and one balanced top-level item span — braced declarations (`function`/`struct`/`class`/`enum`/`trait`) skip to matching `}` (ignoring braces inside strings); semicolon declarations (`import`/`use`/`type`/`let`/bodyless `extern`) skip to depth-0 `;` — without calling `parse_*`, registering structs, emitting AST nodes, or loading `import` paths. Lexical validity and delimiter balance are still enforced (`unclosed cfg-excluded item`, `unexpected closing bracket in cfg-excluded item`).
- **Diagnostics**: see §6 `cfg` row (verbatim identical on `stage0` and `matumc`).

## 2. IR Contract

| Item | Convention |
| --- | --- |
| Instruction shape | At most one opcode, two source operands (`a`, `b`), and one destination (`dst`) |
| Operand kinds | `IRV_TEMP`, `IRV_LOCAL`, `IRV_GLOBAL`, immediate, string/float literal pool index, function symbol, label |
| Instruction set | Moves `MOVE/LOAD/STORE/LOAD_IND/STORE_IND`; atomics & fence `ATOMIC_FETCH_ADD/ATOMIC_EXCHANGE/ATOMIC_CMPXCHG/FENCE`; arrays & addr `LOAD_ARR/STORE_ARR/ELEM_ADDR/LEA/ADD_IMM`; ptr arith `PTR_ADD/PTR_SUB/PTR_DIFF`; ops `BINOP/UNOP/CAST/TOBOOL`; aggregates `STRUCT_COPY/ZERO_MEM/NEW/DELETE`; cfg `LABEL/JMP/JZ/RET`; calls `CALL/INTRINSIC`; frame & raw `LOCAL_DECL/ASM/NOP` |
| Lowering rules | Field access = `ADD_IMM` + `LOAD_IND`; array access = `ELEM_ADDR` + indirect load; struct by value = addr + `STRUCT_COPY` |
| Platform independence | **No** register names, section names, or dialect symbols; `mangle_*` deferred to emission (I-02) |
| Debug output | `--ir` prints only `from_input` functions/globals (excludes prelude) |
| Flags | `IRF_FLOAT/F64/WIDE/UNSIGNED/SRET/RET_VAL`; `IRF_VOLATILE` (64, ADR-0024) forbids DCE/dup/merge/split/reorder; `IRF_ATOMIC` (128, ADR-0025) same; `IRF_INDIRECT` (256, ADR-0026) marks indirect `CALL` where `a` is the function pointer |
| volatile built-ins | `volatile_read(p): T` / `volatile_write(p, v): void` (ADR-0024): `p` must be `pointer(T)` with 1/2/4/8-byte integer `T`; single access of `sizeof(T)`, no implied atomicity or barrier; `--ir` prints `load_ind.volatile` / `store_ind.volatile` |
| Atomic & barrier built-ins | `atomic_load(p): T`, `atomic_store(p, v): void`, `atomic_fetch_add(p, delta): T`, `atomic_exchange(p, v): T`, `atomic_compare_exchange(p, expected, desired): bool`, `memory_barrier(): void` (ADR-0025): `seq_cst`, 1/2/4/8-byte integer `T`; x64 emits `mov`/`lock xchg`/`lock xadd`/`lock cmpxchg`+`sete al; movzx eax, al`/`mfence`; `8086-rom` rejects `IRF_ATOMIC` |
| `panic` & trap built-ins (ADR-0051, `TC-0172`) | `panic(msg: String): void` is a compiler built-in (1 `String` arg). With `#[panic_handler]`, calls handler then `IRI_TRAP`; hosted without handler emits `IRI_PANIC_DEFAULT` (prints `panic: <msg>\n` to stderr, exits 101); freestanding without handler errors `freestanding target requires a #[panic_handler] function`. `IRI_PANIC_DEFAULT`/`IRI_TRAP` append to the intrinsic enum; freestanding emits `ud2`, Atalanta static user calls `sys_exit(101)`, `8086-rom` rejects both `panic` and `#[panic_handler]` |
| Restricted function pointers (ADR-0026) | `function(T1,...): R`: encoded in C11 as `TYPE_FN_FLAG | (sig_id << 8)` with signature table; `address(fn)` lowers to `IR_LEA` + func symbol; `fp(args)` lowers to `IR_CALL` with `IRF_INDIRECT`; overloads require explicit `cast`; exact structural signature matching; `8086-rom` rejects |
| `extern "<abi>"` tag (ADR-0053 S2/S3, `TC-0178` / `TC-0179`) | `IrFunc` and `IrInstr` (`IR_CALL` only) carry `call_abi`: `DEFAULT`, `C`, `WIN64`, `SYSV64`, `EFIAPI`. Effective ABI resolves `DEFAULT`/`C` → target default, `WIN64`/`EFIAPI` → Microsoft x64, `SYSV64` → System V AMD64; mismatches report `conflicting ABI for function '<name>'`; indirect calls use target default. `src/ir/` stores only the source tag (I-02). `matumc` uses `AstNode.call_abi` |
| External data symbols (ADR-0047, `TC-0162` / `TC-0168`) | `IRGlobal` adds `is_extern`, `is_readonly` (`immut`), `is_linker_symbol` (`#[linker_symbol]`), reusing `is_external = 1` for storage exemption. Emits on-demand unmangled `EXTERN`/`extern` only for referenced symbols (MASM `BYTE/WORD/DWORD/QWORD`, `BYTE` for aggregates with `lea`; ELF64 RIP-relative). `8086-rom` rejects |
| `__syscall6` built-in (ADR-0055 S1, `TC-0211`) | `__syscall6(nr, a1, a2, a3, a4, a5, a6): i64` (`unsafe` only, `IRI_SYSCALL6`, `--ir` prints `syscall6`). POSIX passes System V syscall regs (Linux raw `rax`, Darwin normalizes CF-set `errno` to `-errno`); `matumc` calls `__matum_syscall6`. Non-POSIX targets error `intrinsic '__syscall6' is only supported on POSIX hosted targets` |

Machine-readable definitions live in `src/ir/ir.h`.

### 2.1 Block-Argument SSA IR (`TC-0102`–`TC-0105`, `TC-0109`, `TC-0110`)

Slices 1–6 built the `SsaProgram` data structure, `--ssa` observer, and dual emission from `irgen` (gated behind `g_build_ssa`, zero overhead when disabled) covering straight-line arithmetic, `if`/`else`, `return`, `f32`/`f64`, unary ops, casts, pointers/calls/`while`/short-circuit `&&`/`||`, scalar array/struct accesses and `struct_copy`, `String` by-value/`__str_len`/`__str_slice`, `new`/`delete`, and atomic/volatile intrinsics — with zero impact on linear IR, backend emission, or fixed point.

| Item | Convention |
| --- | --- |
| Form | Phi-free block-argument SSA: blocks pass live values via block parameters and explicit jump arguments |
| Data structures | `src/ir/ssa.h`: `SsaProgram` (`SsaFunc[]`), `SsaFunc` (`SsaBlock[]`, entry params), `SsaBlock` (label, `SsaInst[]`, terminator), `SsaInst` |
| Platform independence | No register names, section names, or ABI constants (I-02); `--ssa` only prints IR |
| Observer | `--ssa` coexists with `--tokens`/`--ast`/`--ir`; `codegen_dump_ssa` returns immediately when off |
| Dual emission | `g_build_ssa` defaults off; when on, `irgen` dual-emits into SSA for the controlled subset while backend still consumes linear IR |
| Subset boundary | Does **not** emit SSA for `defer`, inline `asm`, struct pass/return by value (`sret`), ordinary function `String` by-value args, or whole-aggregate SSA values. No phi, no backend change, no optimization passes |
| Test evidence | `tests/ir_ssa/` (14 cases covering `TC-0102`, `TC-0103`, `TC-0104`, `TC-0105`, `TC-0109`, `TC-0110`) |

## 3. Calling Convention Contract (x86-64)

| Item | MASM (Windows x64) | Linux x86-64 (SysV AMD64) |
| --- | --- | --- |
| Integer/pointer arg regs | `RCX, RDX, R8, R9` | `RDI, RSI, RDX, RCX, R8, R9` (6 GP slots) |
| Float arg regs | `XMM0..XMM3` (per `Backend` table) | `XMM0..XMM7`, counted separately from GP |
| Stack args | Caller reserves 32-byte shadow space; spill args start at `[RSP+32]` | No shadow space; overflow scalars and MEMORY-class aggregates pass on stack, callee reads first at `[RBP+16]` |
| `String` arg | 2 integer slots (`ptr`, `len`), stored in reverse order to avoid clobbering `RDX` | `{ptr, len}` classified as two INTEGER eightbytes; spilled together if regs insufficient |
| `i128`/`u128` arg & return (`TC-0164`) | 2 consecutive integer slots (low, high) independently in regs or stack; returns `RAX`=low, `RDX`=high | 2 INTEGER eightbytes (both in GP if available, else entire 16B on stack aligned to 16); returns `RAX`=low, `RDX`=high |
| Aggregate by-value arg | 1 slot holding source address; callee copies into local slot on entry | Up to 2 eightbytes classified INTEGER/SSE; spilled together if either pool lacks space; >16B or unclassifiable passed in memory on stack |
| Aggregate by-value return | Hidden `sret` pointer as integer arg 0; returns `RAX` = that address | ≤16B classifiable returned in `RAX`/`RDX` and `XMM0`/`XMM1`; MEMORY class uses hidden `sret` in `RDI` |
| Method call | `self` is arg 1; `sret` precedes `self` | `self` takes a GP slot; hidden `sret` (if needed) takes `RDI` first |
| Indirect call (ADR-0026) | Identical to direct call; callee addr loaded into volatile reg then `call` | Same SysV rules; target addr called indirectly via reg |
| `panic` handler (ADR-0051) | `#[panic_handler] unsafe function <name>(msg: String): void`; at most one per program; halt sequence appended after `panic` call and every handler return | Same; halt sequence is `exit(101)` syscall |

The Linux classifier merges fields per eightbyte into INTEGER or SSE (INTEGER wins on mix); up to 2 aligned eightbytes pass in registers. C11 `irgen` still rejects `extern` struct return-by-value (`struct by value is not supported for extern functions`).

**Explicit `extern "<abi>"` (ADR-0053 S2/S3, `TC-0178` / `TC-0179`)**: Legal case-sensitive labels are `"C"`, `"win64"`, `"sysv64"`, `"efiapi"` (others error `unknown ABI '<val>'`). Labeled definitions are always public (`PUBLIC`/`global`); `private`/`package` errors `extern ABI function cannot be private or package`. Link-name priority: `#[export_name]` → labeled source name → default mangle. Cross-ABI calls save/restore `RDI`/`RSI`/`XMM6`–`XMM15` on Win64 callers calling SysV, and allocate 32-byte shadow space on SysV callers calling Win64. Non-default ABI functions cannot be taken as function pointers (`cannot use function '<name>' with non-default ABI '<label>' as a function pointer`). **TC-0365 / CM-12 S2, TC-0371 / CM-12 S2b & TC-0372 / CM-12 S3c (ADR-0072 Part 2)**: on `--target=linux-x64`, `--target=darwin-x64`, and the Linux/macOS host default targets, `driver.mtm` calls `codegen_x64::set_default_abi(ast::CALL_ABI_SYSV64())`, so `DEFAULT`/`"C"` lower to SysV AMD64 (decision 11 deviation closed on both POSIX hosted targets); both POSIX hosts emit native Tatum/NASM syntax directly without `convert_masm_to_linux()` or `convert_masm_to_darwin()` post-processing (`is_posix_shim_sym()` is the single shared shim predicate). Windows hosted, `x64-freestanding`, and `uefi` keep the Win64 model. `8086-rom` rejects at compile time.

## 4. Types and Layout Contract

| Type | Size | Align | Notes |
| --- | --- | --- | --- |
| `i8`/`u8`/`bool`/`byte`/`char` | 1 | 1 | Narrow types promote to `i32` in arithmetic |
| `i16`/`u16` | 2 | 2 | Same |
| `i32`/`u32` | 4 | 4 | `int` is an alias for `i32` |
| `i64`/`u64`/`usize`/`isize`/pointer | 8 | 8 | `usize` matches target pointer width (64-bit on x86-64) |
| `i128`/`u128` (`TC-0164` / ADR-0050) | 16 | 16 | Two's-complement dual 64-bit words (low@0, high@8); 16B aligned x64 stack slots; supports `+ - * / % & \| ^ << >>`, comparisons, unary `- ~ !`, integer casts, globals/arrays/pointers, Win64/SysV ABI; float conversions rejected; `8086-rom` rejects |
| `f32`/`f64` | 4 / 8 | 4 / 8 | IEEE 754 binary32/binary64 |
| `String` | 16 | 8 | `{ptr, len}` fat pointer, non-NUL-terminated (ADR-0008); grows via `call realloc` (ADR-0027); `s.as_str(): str` zero-copy borrow view (ADR-0065 S2) |
| `str` (ADR-0065 / `TC-0278`, `TC-0279`) | 16 | 8 | Zero-heap immutable UTF-8 borrow view (`TYPE_STR = 22` / `TY_STR() = 20`); literals in `.rdata` under `x64-freestanding` (zero heap refs); hosted produces `.rdata` `str` only when expected. No implicit `String` conversion, immutable, non-indexable; reuses M3c B1 diagnostics. `8086-rom` rejects |
| `rune` (ADR-0065 / `TC-0278`, `TC-0279`) | 4 | 4 | Unsigned Unicode scalar value (`TYPE_RUNE = 23` / `TY_RUNE() = 21`), strictly isolated from integers and `char` (compare & explicit `cast` allowed). Single-quoted literals validated against RFC 3629 scalar range (`invalid unicode scalar value in rune literal`). `8086-rom` rejects |
| Array `T[N]` | `N × size(T)` | elem align | 0-based indexing, no runtime bounds check |
| `struct` | sum of aligned fields | max field align | Value type, no methods, no inheritance |
| `union` (ADR-0068 / `TC-0286`) | `align_up(max(field size), total_align)` | `max(field align)` (1 under `#[packed]`, plus `#[align(N)]`) | Native untagged union; all fields at offset `0`; supports generics `type Name(T) = union { ... };`. Forbids empty unions, inheritance, `never`/`String`/`linear`/non-escaping reference views. Writes and whole copies are safe; field reads require `unsafe` |
| `class` | struct + single-inheritance prefix | same | Value semantics; `new` returns `pointer(Class)` |
| `enum` (tagless, FR-12) | 4 | 4 | Signed integer; `to_number` yields `int` |
| `enum` (with payload, ADR-0037 / `TC-0126`) | `align_up(4, P_align) + union_size` rounded to total align | `max(4, P_align)` | `i32` tag at offset 0; payload union at `align_up(4, P_align)`. Zeroed before construction; `to_number` reads tag `i32`; compile-time only, no heap/RTTI |
| `function(T1,...): R` (ADR-0026) | 8 | 8 | Non-capturing function pointer; `R` allows scalars, structs, and `pointer(T)` (`TC-0111`); v1 forbids nested fn types, varargs, `type` aliases, and overload auto-disambiguation; explicit `cast` to/from `pointer(byte)`/`pointer(u8)`; `8086-rom` rejects |
| `match` (ADR-0038 / `TC-0127`) | none (pure lowering) | none | `match <enum_var> { <Variant>(<bind>...) => <expr>, ..., _ => <expr> }`. Enum-variable scrutinee only; exhaustive; scalar bindings/results only (aggregates error). Verbatim dual-frontend diagnostics listed in original spec; `8086-rom` rejects (`match is not supported on target 8086-rom`) |
| `?` error propagation (ADR-0039 / `TC-0128`) | none (pure lowering) | none | Postfix `expr?`, higher precedence than unary/binary ops. Requires `{Ok, Err}` (1 payload each) enum, enclosing fn returning matching `Result(_, E_fn)`, scalar `T`/`E`, `E == E_fn`. On `Err`, writes sret, runs `defer` LIFO, returns early. Forbidden inside `defer`; `8086-rom` rejects |
| `errdefer` (ADR-0058 / `TC-0260`) | none (pure lowering, zero drop flag) | none | `errdefer <stmt>` / `errdefer { <stmt>* }` only in `Result`-returning functions; shares LIFO stack with `defer` (`DEFER_ALWAYS`/`DEFER_ON_ERR`). Zero-cost skip on `Ok`; runs on `?`/`Err`/dynamic `Err`. Forbids `return`, `?`, and escaping `break`/`continue` inside block; `8086-rom` rejects |
| `linear` resources (ADR-0059 / `TC-0261`) | none (static check, zero drop flag) | none | `linear struct`/`enum`/`type`; `stage0` `is_linear`, `matumc` `EF_LINEAR = 262144`. `check_linear_decls` enforces contagion and global ban; arrays inherit linearity. 3-state definite-init check (`Uninit`/`Init`/`Consumed`) integrated with `defer`/`errdefer` and loops. `unsafe` `linear_into_raw`/`linear_from_raw` emit 0 extra instructions |
| Borrow XOR, R1 & views (ADR-0060 M3b/M3c, `TC-0265`–`TC-0267`) | none (static check; views are 16B `{ptr/data, len}`) | none | C11 `src/ir/irgen.c` and `matumc` `compiler/src/sema_mem.mtm` implement `check_borrow_xor` with intra-procedural CFG, 4×30-bit (120 origins) bitset liveness and loan reachability, `BxPlace` field splitting (`depth ≤ 4`), `linear` freeze while borrowed, call-arg aliasing checks, and R1 return-borrow propagation. M3c enforces B1/R1 on `Slice`/`Slice(T)`/`Str` while exempting POD `RawSlice`/`RawSlice(T)`/`RawStr` |
| `MaybeUninit(T)` & definite init (ADR-0061 M4a, `TC-0268`) | same as `T` | same as `T` | `src/lib/core.mtm` defines `type MaybeUninit(T) = struct { value: T; };`. Policy A forbids safe `address(uninit)` (`unsafe` allowed and sets `Init`), tracks plain `struct` fields (≤64) via bitmask, and treats `MaybeUninit` locals as `DI_INIT` |
| `trait` & parameterized `Result(T,E)` (ADR-0034 / ADR-0035) | none | none | `trait Name { function m(...): R; }` (implicit receiver as first arg, no `Self`), `A: TraitName` bounds on generics, static monomorphized dispatch to direct `call` (`__T<hash>`). Slices 1–3 landed `src/lib/alloc.mtm` (`Result(T,E)`, `Allocator`, `Arena`/`ArenaState`, `VecCore`). Dynamic erasure deferred |

**Contract**: `size(T)` and field offsets are computed once during lowering and recorded in IR; emission must not recompute them (I-03).

**`struct`/`class` layout modes and attributes (ADR-0049, `TC-0161`)**:

| Item | Contract |
| --- | --- |
| Layout modes | `#[layout(C)]` (natural alignment, nested non-packed struct uses child `total_align`); `#[layout(packed)]` (all field align 1, contiguous, `total_align = 1`); `#[layout(auto)]` (own fields stably sorted by descending align); bare default matches `LAYOUT_C` field alignment with minimum `size_of = 8` on both `stage0` and `matumc` |
| `#[packed]` | Shorthand for `#[layout(packed)]`; last mode wins in source order; `struct`/`class` only |
| `#[align(N)]` | Single integer literal `N ∈ {1, 2, 4, 8, 16}`; `struct`/`class` only; composable with `#[layout(...)]`/`#[packed]`; `total_align = max(base_total_align, N)`, `size_of` rounded up to multiple of `total_align` |
| True address alignment (`BUG-062`, x86-64) | `stage0` stack slots (`A=16` bypasses 8-aligned pool) and `matumc` `add_local_ex` align before allocation (relying on `rbp ≡ 0 mod 16`); globals emit `ALIGN A` (`A ≥ 2`); heap `new` relies on 16B `malloc`. `8086-rom` guarantees metadata only |
| `matumc` internal encoding | `AST_STRUCT_DECL` `sp.flags`: bits 0..1 `layout_mode`, bit 2 `must_use`, bits 3..4 `vis`, bits 5..6 `naked`/`interrupt`, bit 7 `is_cls`, bits 8..10 `align_code` (0=none, 1..5 = 1/2/4/8/16) |

**External data symbols (`extern let`, ADR-0047, `TC-0162` S1+S4, `TC-0168` S2)**:

- Syntax: `[export | public] [#[linker_symbol]] extern let [immut] name: type;` — top-level only, no initializer, explicit type.
- Naming & conflict: unmangled, no module prefix; idempotent duplicates with identical type/qualifiers allowed, mismatches error `conflicting types for extern variable '<name>'`, collision with defining `let` errors `duplicate global variable '<name>'`.
- `unsafe` boundary (ADR-0032): reads, writes, `volatile_*`/`atomic_*`, and `address(name)` require `unsafe`.
- S2 read-only & address-only (`TC-0168`): `immut` forbids all writes (`cannot write to immutable extern variable '<name>'`); `#[linker_symbol]` forbids direct read/write (`linker symbol '<name>' is address-only and cannot be read or written`), allowing only `address(name)`.
- Calling convention: global data symbol only; backend emits `BYTE`/`WORD`/`DWORD`/`QWORD` (`BYTE` + `lea` for aggregates) on MASM, RIP-relative on ELF64.

## 5. Naming and Symbol Contract

| Case | Rule | Example |
| --- | --- | --- |
| Module top-level symbol | `<normalized_module>__<name>` (`.`/`-` → `_`) | `math.mtm` `add` → `math__add` |
| Root module | Unmangled (`main`, `print` stay stable) | `main` |
| User functions & overloads | `mangle_func(name, is_user, overloaded, index, is_plain_extern)` | `Backend.mangle_func` |
| Global variables | `mangle_global` | `Backend.mangle_global` |
| Generic instances (ADR-0028) | `<module>__<name>__T<hash>` (FNV-1a 32-bit, 8 lowercase hex over canonical comma-joined type args) | `core__id__T<8hex>` |
| String/float literals | Separate labels `matum_strN` / `matum_fltN` | Decoupled from array growth |
| Labels | `matum_L<N>`, monotonically increasing | `matum_L42` |
| `extern "<abi>"` / `#[export_name]` (ADR-0053) | Priority: `#[export_name]` → labeled source name → default `mangle_func`; always `PUBLIC`/`global` | `sysv_sum6` |
| Allocator reserved symbols (ADR-0027) | `malloc`/`realloc`/`free` stay unmangled | `malloc`/`realloc`/`free` |
| Static monomorphized dispatch (ADR-0034 / ADR-0035) | Uses `__T<hash>`, direct `call`, no vtable/RTTI symbols | `consume__Tf22a6288` |

**Static allocator contract (ADR-0034 / ADR-0035)**: v1 freezes `Allocator` trait + static monomorphization; `malloc`/`realloc`/`free` remain as Win64 host compatibility shims (ADR-0027). Dynamic erasure (`ptr + vtable`) is deferred until ADR-0028 is revisited.

**Heap hook contract (ADR-0027)**: `new T` → `call malloc(size(T))`, `delete p` → `call free(p)`, `String` growth → `call realloc(p, new_cap)`. Under `x64-freestanding`, missing allocator definitions/`extern`s error with `freestanding target requires custom allocator (malloc/free) or avoid heap allocation`. `8086-rom` rejects heap allocation.

**Cross-unit generic template visibility (`TC-0124` / `BUG-032`)**: L2 registers units containing generic nodes during collection, merges directly imported generic dependency ASTs into the current `pool` (relocating token/source/node indices), refreshes external return signatures from `FUNC_DEF`, and runs `mono_expand` in the caller unit (single direct-import hop; no `.mtmi` template exchange).

## 6. Diagnostics Contract

| Item | Convention |
| --- | --- |
| Channel | Errors on stderr, normal output on stdout |
| Format | `<file>:<line>[:<col>]: error: <reason>`, degrading gracefully to `<file>:<line>: error: …` or `error: …` |
| Minimum fields | File path, line, reason (omit location only when no source position exists) |
| Exit point | Unified through `diag_error(file, line, col, fmt, ...)` in `src/utils.c` |
| Exit code | `0` success, `1` compile failure, `0` `--help` |
| Categories | Lex / parse / semantic / inline asm; `compile_error` cases assert message snippets |
| Allocator diagnostics (ADR-0034/0035) | `type '<T>' does not implement trait '<Trait>': missing '<method>' with matching signature`; `trait method cannot have a body`; `trait '<Name>' cannot be used as a type`; `duplicate trait '<Name>'`; `expected trait name after ':'`; `cannot infer type arguments for generic function` |
| Layout diagnostics (ADR-0049 / `TC-0161`) | `align attribute requires N to be a power of two between 1 and 16`; `align attribute must precede a struct or class`; `layout attribute must precede a struct or class`; `unknown attribute '<name>'` |
| `cfg` diagnostics (ADR-0056 / `TC-0214`) | `cfg attribute requires a predicate in parentheses`; `unknown cfg predicate '<name>'`; `invalid value '<value>' for cfg predicate '<key>'`; `cfg key predicate expects a string value`; `invalid cfg predicate operator arguments`; `top-level cfg predicate cannot be a comma list; use all(...) or any(...)`; `cfg attribute must precede a top-level declaration or import`; `unclosed cfg-excluded item`; `unexpected closing bracket in cfg-excluded item` |
| `extern let` diagnostics (ADR-0047) | `extern let is only allowed at top level`; `extern let cannot have an initializer`; `accessing extern variable '<name>' requires an unsafe block or function`; `extern let is not supported on the 8086-rom target`; `conflicting types for extern variable '<name>'`; `duplicate global variable '<name>'`; `cannot write to immutable extern variable '<name>'`; `linker symbol '<name>' is address-only and cannot be read or written`; `linker_symbol attribute must precede an extern let declaration` |
| `panic` & `#[panic_handler]` (ADR-0051) | `panic_handler attribute must precede a function`; `'#[panic_handler]' function must be declared 'unsafe function'`; `'#[panic_handler]' function must take exactly one String parameter and return void`; `duplicate #[panic_handler] function`; `freestanding target requires a #[panic_handler] function`; `panic() requires 1 argument` / `panic() requires a String argument`; `panic is not supported on the 8086-rom target` / `'#[panic_handler]' is not supported on the 8086-rom target` |
| `#[export_name]` & `#[section]` (ADR-0053 S1) | `invalid section name` / `invalid export_name`; `cannot use default section`; `duplicate section attribute` / `duplicate export_name attribute`; `section attribute must precede a function definition or a global variable definition` / `export_name attribute must precede a function definition or a global variable definition`; `export_name cannot be private or package`; `section '<name>' cannot mix code, initialized data, and uninitialized data`; `duplicate exported symbol '<sym>'`; `'#[section]' is not supported on the 8086-rom target` / `'#[export_name]' is not supported on the 8086-rom target` |
| `extern "<abi>"` (ADR-0053 S2/S3) | `unknown ABI '<val>'`; `extern ABI function cannot be private or package`; `conflicting ABI for function '<name>'`; `cannot use function '<name>' with non-default ABI '<label>' as a function pointer`; `'extern "<abi>"' is not supported on the 8086-rom target` |
| Local escape (`TC-0181`) | `cannot return a reference to a local variable` (pure AST conservative may-escape, verbatim dual-frontend) |
| Definite init & `errdefer` (ADR-0058/0061) | `use of uninitialized local variable '<name>'`; `cannot take address of uninitialized local variable '<name>' outside unsafe block`; `'errdefer' can only be used in a function returning a Result`; `'return' is not allowed inside an errdefer block`; `'?' is not allowed inside an errdefer block`; `'break' cannot exit an errdefer block` / `'continue' cannot exit an errdefer block`; `'errdefer' is not supported on target 8086-rom` |
| `linear` (ADR-0059) | `struct '<name>' contains linear field '<field>' and must be declared linear`; `enum '<name>' contains linear payload in variant '<variant>' and must be declared linear`; `use of consumed linear variable '<name>'`; `cannot overwrite unconsumed linear variable '<name>'`; `linear variable '<name>' is not consumed before scope exit`; `linear variable '<name>' has inconsistent consumption state across branches`; `cannot consume outer linear variable '<name>' inside loop`; `linear variable '<name>' is already consumed by defer` / `linear variable '<name>' is already consumed by errdefer` |
| Borrow B1/G2/XOR/R1/views (ADR-0060) | `reference type cannot be stored in struct field '<field>'`; `reference type cannot be used in global variable '<name>'`; `access to mutable global '<name>' requires unsafe block`; `cannot mutably borrow '<place>' while it is already borrowed`; `cannot immutably borrow '<place>' while it is mutably borrowed`; `cannot access '<place>' while it is mutably borrowed`; `cannot assign to '<place>' while it is borrowed`; `cannot consume linear variable '<name>' while it is borrowed`; `cannot return reference without an input reference parameter` |
| Build-input constants & version identity (ADR-0082 / `FR-38`, `TC-0366`) | Source diagnostics (with file:line): `expected '(' after build_const`; `build_const requires a string literal key`; `expected ')' after build_const`; `invalid build_const key '<key>'`; `unknown build_const key '<key>'`. CLI diagnostics (stderr, no location): `malformed --build-define '<arg>' (expected NAME=VALUE)`; `--build-define requires NAME=VALUE`; `invalid --build-define name '<name>'`; `duplicate --build-define '<name>'`; `--build-define value for '<name>' exceeds 256 bytes`; `too many --build-define entries (max 64)`; `invalid --build-define value for '<name>' (must be valid UTF-8 without control bytes)` |
| Forbidden | Bare numeric error codes; `error` without location where available; silently downgrading errors |


Sample lines:

```
tests/basics/test_invalid_literal.mtm:3:11: error: invalid binary literal '0b102'
tests/class/test_class_err_new_unknown.mtm:2: error: new on unknown class
tests/asm/inline_asm_ptr.mtm:7: error: inline asm: 'ptr' is not part of the inline asm syntax
tests/modules/cycle_b.mtm:3: error: circular import
tests/depspec/registry_single.toml:6: error: invalid dependency spec 'registry:v1' for alias 'a': registry id must be of the form owner.name
tests/fetch/missing_dir.toml:6: error: dependency 'm': path '../checksum/nope' is not a directory
tests/fetch/checksum_mismatch.toml:6: error: checksum mismatch for 'local:../checksum/tree': expected 'sha256:000…', got 'sha256:c171…'
error: cannot read config file 'matum.json'
```

## 7. CLI and Library Search Contract

### macOS x86_64 Hosted Platform Contract (ADR-0054)

On macOS x86_64 (Darwin), `src/platform/macos/` assembles with `tatum --syntax=tatum -f macho64` and links via `tatum-link` to an extensionless executable. Entry parses `argc/argv/envp` per Darwin stack layout; syscalls use `0x2000000 + class` with CF+errno; `platform_stdio_file()` returns `src/lib/stdio_darwin.mtm`. C11 adds no `--target` value (hosted follows host); L2 adds `--target=darwin-x64` (default on Darwin, `TC-0194`). `src/ir/` stays platform-agnostic (I-02 / I-12). CI runs on `macos-15-intel` (`TC-0198`).

### Atalanta Static User Programs (ADR-0044)

`--target=x64-freestanding --object-format=win64` selects Tatum Win64 COFF and Win64 argument layout. `--user-program` emits `_start`, `sys_putstr`, `sys_exit`, and read-only literals, passing `argc/argv/envp` to `main` while preserving `auxv`. External symbols and inline asm are forbidden. `--format=kex` invokes Tatum linker with `--target=kex --image-base=0x8000000000 -e _start`.

```
matumc [options] <input.mtm>
  -o <file>            Output artifact path (default derived from input)
  -S                   Emit assembly only
  -c <file>            Assembly output path
  -L, --lib-path <dir> Append library search directory (repeatable; accepts ; / :)
  --config <file>      Load lib_paths / lib_path from JSON
  --manifest <file>    Validate restricted TOML manifest (ADR-0018); alone prints name/id/version/deps
  --check-specs        Validate dependency specs (ADR-0019 D1); requires --manifest
  --lock <file>        Validate matum.lock v1 (ADR-0019 + ADR-0046); alone prints package list
  --checksum <dir>     Compute canonical package source-tree sha256 (ADR-0019 D3)
  --verify-lock <file> Read-only closure vs lock check (ADR-0043 D7); requires --manifest
  --resolve            Read-only BFS dependency resolution (ADR-0042 / ADR-0043); requires --manifest
  --fetch              Fetch dependency closure (path:, registry:, git: https://) and verify checksums
  --update-lock [<f>]  Rewrite matum.lock atomically (ADR-0045 D1-D4 / ADR-0046); requires --manifest
  --locked             Read-only guard: lock must exist and match closure (ADR-0045 D5)
  --frozen             Read-only guard: lock is sole truth, no solve/fetch/write (ADR-0045 D6)
  --registry <dir>     Local registry mirror root (--registry > MATUM_REGISTRY > config > <manifest>/registry)
  --tokens|--ast|--ir|--ssa  Print IR snapshots (input file only)
  --target=8086-rom    Emit 16-bit real-mode ROM (ADR-0014, §11)
  --target=x64-freestanding  Emit freestanding x64 object (implies --no-runtime, ADR-0022)
  --no-runtime         Skip loading host prelude stdio.mtm (ADR-0022)
  --entry <symbol>     Freestanding entry symbol (default kernel_main, ADR-0022)
  --build-define NAME=VALUE  Inject build_const("NAME") value (repeatable; max 64)
  -V, --version        Print `matumc <X.Y.Z>[+g<rev12>][.dirty]` identity and exit 0
  --verbose            Verbose logging
  --help               Show help (first line carries the version identity)
```

Intermediate files (ADR-0052): `-S`, `-S -c <asm>`, `-c <asm>` with output, and `--manifest` `.asm`/`.mtmi` are caller artifacts and kept. Other driver-generated assembly files are written to a per-build temp directory and cleaned up on all exit paths (pid-tagged paths appear only under `--verbose`).

Search order: `-L` > `MATUM_LIB_PATH` > `--config` > built-in defaults (`src/lib`, `../src/lib`, `../../src/lib`, and `src/lib`/`../src/lib`/`lib` next to the executable). `MATUM_RUNTIME` overrides search paths.

### Build-Input Constants and Version Identity (ADR-0082 / `FR-38`, `TC-0366`)

`build_const("KEY")` is a primary expression that accepts only a string-literal key (`[A-Za-z_][A-Za-z0-9_]*`, 1–64 bytes) and resolves it against the repeatable `--build-define NAME=VALUE` table (long option only; max 64 entries; `NAME` as above, `VALUE` valid UTF-8 without control bytes `<0x20`/`0x7F`, 0–256 bytes; duplicates rejected; unused defines allowed). Resolution happens once during lowering (`I-03`): the injected bytes enter the ordinary string-literal pool and lower exactly like an equal string literal — hosted `String`, or zero-heap `.rdata` in `str`-expected contexts and on `--target=x64-freestanding` — and are never re-lexed. Compile inputs are therefore `(source, target, define map)`; CLI define errors write stderr and leave stdout artifact-free; both frontends emit verbatim-identical diagnostics (`§6`).

`-V` / `--version` print exactly one stdout line `matumc <X.Y.Z>[+g<rev12>][.dirty]` and exit 0 with empty stderr; `--help` prints the same identity on its first line. The three values come solely from `tools/version.py` (`MATUM_VERSION` from `CMakeLists.txt`, 12-hex lowercase `MATUM_REVISION` from `git rev-parse HEAD`, `MATUM_DIRTY` `0|1` from `git status --porcelain`): stage0 receives them through the generated `matum_version.h` (under the build directory), L2 through `build_const("MATUM_VERSION")` / `build_const("MATUM_REVISION")` / `build_const("MATUM_DIRTY")` passed by `tools/bootstrap.py` to every stage. Compilers never invoke git or read environment/clock/cwd. `tools/version.py --check` is the `version` gate: `CMakeLists.txt`, `compiler/matum.toml`, and `CHANGELOG.md` must declare the same version, the manifest version stays pure `X.Y.Z`, and a `vX.Y.Z` tag on HEAD (when present) must match.

## 8. Prelude Library Contract

| Item | Convention |
| --- | --- |
| Injection | Prepends `stdio.mtm` (+ `stdio_{win,linux,darwin}.mtm`), `memory.mtm`, `buffer.mtm`, etc. |
| Symbol ownership | Prelude lives in root module unmangled (`print`/`println` stable) |
| Extension | Add `src/lib/*.mtm` and import by library name |
| Memory convention | Owned containers pair `init`/`deinit` and forbid value copies (`design/memory.md` §7.2) |
| Three-layer split (ADR-0030) | `core` (heap/OS-free), `alloc` (explicit `Allocator`), `std` (OS host); all explicitly imported |
| Unrecoverable error (ADR-0051) | `panic(msg: String)` is a compiler built-in, not a library function |

### OS Primitive Layer `std.sys` Contract (ADR-0055, S1 landed `TC-0211`/`TC-0212`)

- **Surface**: `src/lib/sys.mtm` (`module std.sys`); platform selection via `platform_sys_file()` returning `sys_win.mtm` / `sys_linux.mtm` / `sys_darwin.mtm`.
- **Domains**: args, env, file I/O, metadata/remove/rename/copy, dir create/remove/list, pipes, process spawn/wait/exit/terminate, standard handles (`enum StdStream { IN, OUT, ERR }`), time/sleep, unified `SysError` (`NotFound`, `AlreadyExists`, `PermissionDenied`, `NotEmpty`, `InvalidArgument`, `InvalidEncoding`, `Other`).
- **Text encoding**: UTF-8 everywhere (ADR-0008); POSIX passes bytes through; `sys_win` converts strictly `UTF-8 ↔ UTF-16LE` (`MB_ERR_INVALID_CHARS`/`WC_ERR_INVALID_CHARS`).
- **Process creation**: `spawn_argv` uses explicit argv blob semantics (no implicit `/bin/sh -c`); `spawn_shell` is explicit shell semantics (`/bin/sh -c` or `cmd.exe /d /s /c`). Standard streams support `IO_INHERIT = -1`, `IO_NULL = -2`, or handle `>= 0`.
- **Darwin note**: macOS 11.7 libSystem lacks `posix_spawn_file_actions_addchdir_np`; Darwin uses `_fork` + `_execvp` with `_chdir`.
- **Transition (`TC-0215`)**: legacy `sys_*` Win32 surface in `src/lib/sys.mtm` now delegates strictly to `__sys_*` primitives without `extern`ing Win32 APIs directly.

## 9. Test Contract

| Item | Convention |
| --- | --- |
| Case declaration | Case lists inside `tests/<suite>/test.py` (`name`/`file`/`type` required) |
| Case types | `run`, `run_input`, `compile_error` (`glossary.md` §4); `tests/rom8086` adds `rom` (Bochs port `0xE9`) |
| Expected values | Hand-derived `ExpectOutput` / `ExpectErrors`; never generated from implementation output |
| Isolation | Per-suite `tests/_test_tmp/<suite>-<pid>/` |
| Reports | `tests/test_reports/results.json` + `report.html` (with Token/AST/IR/SSA snapshots) |
| Fixed point | `python tools/bootstrap.py` (`matumc-stage2 == matumc-stage3 -> matumc`, SHA-256) |

## 10. Change Triggers

Any change to the IR instruction set, calling conventions, type layout, naming rules, minimum diagnostic fields, CLI semantics, library search order, prelude injection, or test contract is L2 (requires an ADR). Each slice of the four-layer model (T-16) requires its own ADR.

## 11. 16-bit 8086 ROM Target Contract (ADR-0014 / ADR-0015, S1–S3b)

`--target=8086-rom` selects an independent 16-bit emitter producing NASM syntax assembled via `nasm -f bin` into a 64 KB flat ROM image.

| Item | Convention |
| --- | --- |
| Image | Exactly 64 KB; `bits 16`, `org 0`; reset vector at `0xFFF0` (`0F000h:_start`) |
| Checksum | Final byte makes full 64 KB byte sum ≡ 0 (mod 256), finalized by `src/platform/rom8086/` |
| Segments | `CS = 0xF000` (ROM); `DS = SS = 0x1000` (RAM, 64 KB), `SP = 0xFFFE` growing down |
| Data residence | Initialized data image `mtm_data_start`..`mtm_data_end` copied to matching `DS:` offsets via `rep movsb` |
| Entry | `_start` sets segments, copies data, calls `mtm_f_main`, then loops with `cli; nop; jmp` (`BUG-018`) |
| Integer width | All integer types represented at ≤16 bits (`bool`/`char`/`i8`/`u8`/`byte` = 1B; `i16`/`u16`/`i32`/`u32`/`int`/`usize`/`isize`/`enum` = 2B); `i64`/`u64` rejected; literal range `-32768..65535` |
| Data segment budget | `mtm_data_end ≤ 0xE000` (8 KB stack reserve); overflow rejects before emitting `.asm`/`.bin` (`TC-0023`) |
| Calling convention | Args pushed right-to-left, return in `AX`, caller cleans; params `[bp+4+2i]`, locals `[bp-2-2i]` |
| Naming | Functions `mtm_f_<name>`, globals `mtm_g_<name>` |
| Register contract | `load_operand()` clobbers `AX` for narrow extension; load `BX` before `AX` (`BUG-014`) |
| Inline asm | `CODEGEN_NASM16`: no `ptr`, no `rip`; supports segment overrides `[es:di]` and far immediates `call 0C000h:0003h` |
| Capability gates | Rejects floats, `String`, structs/classes, heap, extern/runtime fns, local arrays, `address(local)`, `panic`, `#[panic_handler]`, `#[section]`, `#[export_name]`, `extern "<abi>"` |
| Verification | External `nasm -f bin` + Bochs (`port_e9_hack` output on stdout); **omit `address=`** from `romimage:` in Bochs 3.1 |

## 12. L2 Bootstrap Frontend Internal Contracts (`BUG-043` / `TC-0135`)

| Contract | Convention |
| --- | --- |
| Diagnostic buffer ownership | Byte slices written into global `diag.mtm` state must be copied by value into static buffers; never hold pointers to caller buffers like `cg.src` |
| Cross-module template visibility | Merged template tables (`g_ga_*`, `g_ge_*`) must never return the first bare-name match; `ge_add` deduplicates by node index and lookups enforce `mono_node_can_see_tmpl` |
| Shared `sym_kind` table | `sym_kind = 3` in `StructReg.sym_*` is reserved for freestanding `extern` summaries; audit all read sites when adding values |
| AST slot traversal | `AstNode.a/b/c` overload node and token indices by `kind`/`flags`; recursive walkers must check slot kind before recursing |
| Dynamic struct field pool | `register_struct` counts fields dynamically and doubles `sr.fld_*`/`sr.names` via `realloc` (no fixed 128-field cap; `BUG-065` fixed in `TC-0163`) |
| `extern let` L2 state | Uses `AST_EXTERN_LET_DECL` (kind 45) with `EF_IMMUT=65536` / `EF_LINKER_SYM=131072` and side-tables `el_glob_is_*` / `el_alias_*` |
| `extern "<abi>"` L2 state | Uses `AstNode.call_abi` (`0=DEFAULT`, `1=C`, `2=WIN64`, `3=SYSV64`, `4=EFIAPI`) and single module-level `g_default_abi` (Win64 by default; `driver.mtm` flips it to SysV on `linux-x64` / Linux host default per `TC-0365` and on `darwin-x64` / macOS host default per `TC-0371`, closing ADR-0053 Decision 11 deviation on both POSIX hosted targets) |
| Build-input constants L2 state | `AST_BUILD_CONST` (kind 54) stores the raw key token as `text_off`/`text_len` (with quotes) and `tok_idx`, decoded by `tokens::decode_string_span` to mirror C11; the define table lives in `codegen_x64.mtm` globals `g_bdef_*` installed by `set_build_defines` (byte copies per `BUG-043`, max 64×65/257) and `CodegenCtx.bdef_*`; injected values enter the string pool as raw entries (`str_is_raw`) emitted byte-by-byte in `.rdata`; `--build-define`/`-V`/`--version` argument strings come from `sys::argv` (strict UTF-8) and must match C11's Windows UTF-8 argv path (`win_utf8_argv` in `src/main.c`) |

## 13. `#[naked]` / `#[interrupt]` and SMP Contracts (`ADR-0083` / `CM-22`)

| Contract | Convention |
| --- | --- |
| `#[naked]` rules (both frontends) | Must be `unsafe function`, cannot combine with `#[interrupt]` or `#[panic_handler]`, body statements must be `asm { ... }` only (`naked function body may only contain asm blocks`), no prologue/epilogue/frame probe/implicit `ret` |
| `#[interrupt]` signature (both frontends) | Must be `unsafe function`, **0 parameters**, return type **`void`, `()`, or `never`** (`'#[interrupt]' function must take no parameters and return void, (), or never`); enforced in `src/parser.c` and `compiler/src/parser.mtm` |
| `#[interrupt]` x64 frame contract | Strictly **no-error-code** interrupt/trap gate entry (`rsp % 16 == 8`); prologue pushes all 14 GP registers (`rax`–`r15`, 112B), emits `cld` (so `RFLAGS.DF == 0` for body/callees), then `push rbp; mov rbp, rsp` (`rsp % 16 == 0`); epilogue pops `rbp`, pops 14 GP regs in reverse, and executes `iretq` (restoring `RFLAGS`, including caller's original `DF` and `IF`). Error-code exceptions (`#DF`/`#PF`/`#GP`/...) must use a `#[naked]` or `tatum` `isr_common_stub` (`ADR-0023`) |
| Vector / FPU state | Not implicitly saved (`fxsave64`/`xsave` omitted to avoid `#UD` when `CR4.OSFXSR == 0` and 512B+ frame bloat); callers using SSE/AVX inside interrupts must save vector state in a stub or disable SSE in the kernel target |
| Compiler SMP guarantees | No hidden global mutable scratch state in generated prologues, epilogues, stack probes, `#[interrupt]`/`#[naked]` code, or `core` helpers; `volatile_read`/`volatile_write` (`ADR-0024`) provide **no** cross-CPU ordering (use `atomic_*` + `Ordering::*`, `ADR-0063`); `cli`/`sti` only masks local-CPU IRQs; no implicit `swapgs` or `gs:`/`fs:` access (ring-conditional `swapgs` and per-CPU storage stay explicit `unsafe` kernel code) |
