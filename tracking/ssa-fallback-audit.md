# C11 SSA `incomplete = 1` Fallback Audit (`TC-0378` / `TC-0379`)

> Uncontrolled measurement record under `tracking/` (alongside `perf-baseline.md` and `development-log.md`). Does not participate in controlled-doc version lock.

## 1. Motivation

After completing `CM-01`–`CM-22` (including `CM-16` S1–S3 AVX2/FMA auto-vectorization), `src/ir/irgen.c` still contained **62** `cx->ssa_func->incomplete = 1` sites. Whenever any single site executes inside a function, `SsaFunc.incomplete` is set to `1`, which causes five downstream consumers to skip the **entire function**:

- `src/backend/x64_ssa.c` (skip SSA register-allocated codegen, fall back to non-SSA `x64_ir`)
- `src/ir/ssa.c` `ssa_validate_program` (skip SSA structural validation)
- `src/ir/ssa.c` `ssa_is_inlinable_leaf` (forbid inlining the function)
- `src/ir/ssa.c` `ssa_optimize_program` (skip constant folding, DCE, bounds-check elimination, and inlining)
- `src/ir/ssa.c` `ssa_analyze_f64_vec_loop` (skip AVX2/FMA auto-vectorization)

Rather than blindly trying to clear all 62 static sites (which include defensive guards and genuinely non-SSA constructs such as inline `asm { ... }`), we ran a runtime hit-count audit to identify which sites actually fire in real code and synthetic tests.

## 2. Test Subjects & Methodology

- **Tooling**: A zero-repo-edit scratch script instrumented all 62 `incomplete = 1` lines in a copy of `src/ir/irgen.c` (`fprintf(stderr, "[SSA_INC] <line> <func>\n", ...)`), compiled it with the exact Release flags from `build/release/build.ninja`, and linked against existing `build/release` object files.
- **Subjects** (Windows x64 Release, `-O1`):
  1. **`compiler/src/`** (`compiler/matum.toml`, 28 modules — real self-hosted compiler source). *Note*: both before and after runs invoked `--manifest compiler/matum.toml -o <tmp>` without bootstrap `--build-define` flags, so both exited `rc=1` at the same early point; the scanned prefix is directly comparable before vs. after.
  2. **`benchmarks/pi/pi.mtm`** (numeric hot loop benchmark).
  3. **`tests/**/*.mtm`** (positive single-file scan across all suites; `err_*` and `compile_error` skipped; `416` files compiled OK).
- **Cleanup note**: `matumc-stage0 -S` writes `<src_stem>.asm` next to the input file; `tests/checksum/tree/a.asm` generated during the scan was removed before running `checksum` / `fetch` tests.

## 3. Baseline Results (Before `TC-0378`, commit `2a869c1`)

### 3.1 `benchmarks/pi/pi.mtm`
- `rc=0`, **`0` hits** (stays 100% on SSA, enabling `1196.4ms -> 81.2ms` AVX2 speedup).

### 3.2 `compiler/src/` (scanned prefix, `rc=1`)
- **22** unique incomplete functions, **595** total hits:

| `irgen.c` Line | Enclosing Function | Hits | Share |
| --- | --- | ---: | ---: |
| `L3648` | `call_sym_from_decl` (call emission) | **479** | **80.5%** |
| `L4243` | `lower_binary` | 65 | 10.9% |
| `L4008` | `lower_binary` (ptr add) | 30 | 5.0% |
| `L9011` | `lower_return` | 12 | 2.0% |
| `L8543` | `lower_deref_assign` | 4 | 0.7% |
| `L8906` | `lower_while` | 3 | 0.5% |
| `L11823` | `lower_function` (non-scalar param) | 2 | 0.3% |

### 3.3 `tests/**/*.mtm` (`416` files compiled OK)
- **2154** total hits across 35 suites (top sites):

| `irgen.c` Line | Enclosing Function | Hits | Files | Share |
| --- | --- | ---: | ---: | ---: |
| `L3648` | `call_sym_from_decl` (call emission) | **1368** | **149** | **63.5%** |
| `L11823` | `lower_function` (non-scalar param) | 332 | 41 | 15.4% |
| `L4243` | `lower_binary` | 81 | 25 | 3.8% |
| `L8185` | `lower_var_decl` | 68 | 27 | 3.2% |
| `L8228` | `lower_var_decl` | 50 | 21 | 2.3% |
| `L8081` | `lower_match_expr` | 31 | 6 | 1.4% |
| `L9288` | `lower_stmt` (`AST_ASM`) | 13 | 8 | 0.6% |

## 4. Preliminary Conclusions

1. **One single gate dominates real-world fallbacks**: `L3648` accounted for **80.5%** of hits in `compiler/src/` and **63.5%** in `tests/**/*.mtm`.
2. **Root cause at `L3648`**:
   ```c
   if (self_op.kind == IRV_NONE && indirect_fp.kind == IRV_NONE && !need_sret && ssa_ok &&
       !in->sym_plain_extern && !in->sym_export_name && in->call_abi == CALL_ABI_DEFAULT)
   ```
   Any call to a plain `extern`, `#[export_name(...)]`, or explicit-ABI (`extern "win64"` / `"sysv64"`) function evicted the **entire caller** from SSA.
3. **Cascading fallbacks**: Returning `ssa_invalid()` from `L3648` also triggered downstream `incomplete = 1` hits in `lower_binary` (`L4243`, `L4008`), `lower_deref_assign` (`L8543`), and `lower_while` (`L8906`).
4. **Tests vs. real code differ sharply**: Synthetic tests hit `L3648` mostly for non-scalar args / `sret` / `self_op` / function pointers, whereas the real self-hosted compiler (`compiler/src/`) hit it predominantly for `extern` / `export_name` / `call_abi` calls.

## 5. Improvement Method (`TC-0378`)

Forward the three call-symbol metadata fields onto `SsaInstr` (`I-02` clean, zero platform dialect in IR):

1. **`src/ir/ssa.h`**: add `sym_plain_extern`, `sym_export_name`, and `call_abi` to `SsaInstr`.
2. **`src/ir/irgen.c`**: remove `!in->sym_plain_extern && !in->sym_export_name && in->call_abi == CALL_ABI_DEFAULT` from the `incomplete = 1` guard and copy those fields onto the emitted `SsaInstr`.
3. **`src/ir/ssa.c`**: preserve them in `ssa_lower_to_ir_with_meta`, and block inlining across `sym_plain_extern` / `sym_export_name` / non-default `call_abi` calls in `ssa_is_inlinable_leaf`.
4. **`src/backend/x64_ssa.c`**: cleanly decline non-default `call_abi` in `resolve_call_target` (delegating to `x64_ir`), and resolve `sym_export_name` / `sym_plain_extern` directly when absent from `prog->funcs[]`.
5. **`tests/ir_ssa/test.py`**: add `ir_ssa/test_tc0378_ssa_call_metadata` verifying unmangled `call tc0378_ext_add` under `--ssa-codegen -S`, exact runtime exit `84`, and `func @caller_ext` / `func @caller_abi` staying in `--ssa-stats`.

## 6. Before / After Comparison (`TC-0378`)

*(Line numbers in `irgen.c` shifted `+2` after adding metadata copies, e.g. `L3648` -> `L3650`.)*

### 6.1 `compiler/src/` (real self-hosted compiler, scanned prefix)

| Metric | Before (`2a869c1`) | After (`TC-0378`) | Delta |
| --- | ---: | ---: | ---: |
| **Total `incomplete = 1` hits** | **595** | **120** | **-475 (-79.8%)** |
| **Unique incomplete functions** | **22** | **12** | **-10 (-45.5%)** |
| Call emission (`L3648` / `L3650`) | 479 | 72 | **-407 (-85.0%)** |
| `lower_binary` (`L4243` / `L4245`) | 65 | 31 | **-34 (-52.3%)** |
| `lower_binary` ptr add (`L4008` / `L4010`) | 30 | 0 | **-30 (-100.0%)** |
| `lower_return` (`L9011` / `L9013`) | 12 | 12 | 0 |
| `lower_deref_assign` (`L8543` / `L8545`) | 4 | 1 | -3 (-75.0%) |
| `lower_while` (`L8906` / `L8908`) | 3 | 2 | -1 (-33.3%) |
| `lower_function` (`L11823` / `L11825`) | 2 | 2 | 0 |

### 6.2 `tests/**/*.mtm` (`416` files compiled OK)

| Metric | Before (`2a869c1`) | After (`TC-0378`) | Delta |
| --- | ---: | ---: | ---: |
| **Total `incomplete = 1` hits** | **2154** | **2138** | -16 (-0.7%) |
| Call emission (`L3648` / `L3650`) | 1368 (149 files) | 1356 (145 files) | -12 (-4 files) |
| `x64_os` incomplete funcs | 3 | 0 | **-3 (-100.0%)** |
| `abi` incomplete funcs | 2 | 0 | **-2 (-100.0%)** |
| `lower_binary` (`L4243` / `L4245`) | 81 (25 files) | 78 (23 files) | -3 (-2 files) |

### 6.3 Verification Summary

- `python tools/test.py -c ir_ssa`: **76/76 PASS** (new `ir_ssa/test_tc0378_ssa_call_metadata` green)
- `python tools/test.py -c checksum`: **6/6 PASS**
- `python tools/test.py -c fetch`: **16/16 PASS**
- Earlier `python tools/verify.py` (T3, before fixing `tc0378` test fixture & stray `a.asm`): all 10 gates PASS, 62/66 suites PASS; remaining 4 were `ir_ssa` (fixture `unsafe` + `-S` output path, now **76/76**), `checksum`/`fetch` (stray `a.asm`, now **6/6** & **16/16**), and `version` (`cross_frontend_equal` / `print_matches_compilers`, expected until `bootstrap/matumc.exe` is rebuilt from the same dirty/committed SHA).

## 7. Next Candidate Slices (if continuing SSA coverage work)

1. ~~Consider a full `compiler/matum.toml` audit with `--build-define` flags matching `tools/bootstrap.py` to cover all 28 modules.~~ **Done in §8 (`TC-0379`)**.
2. Remaining top causes in `compiler/src/` (all 28 modules): `L3654` (`sret=1`: **16** hits / **12** first-hit funcs; `invalid_ssa_val`: **89** arg events; `decay_agg_ptr`: **34** arg events; `array_param`: **15** arg events), `L4249` (`lower_binary`: **60** hits / **12** first-hit funcs), and `L4014` (`lower_binary` ptr add: **35** hits).

## 8. Full 28-Module `--build-define` Audit & `TC-0379` (`str_to_ptr` Call Arg Forwarding)

*(Instrumentation note: during the initial full-28-module run, a braceless `if` in the scratch script caused `L5375` `emit_bounds_panic` to print unconditionally even when `mark_incomplete == 0`. All numbers below are from the corrected braced `{ ... }` instrumentation.)*

- **Method**: In `src/ir/irgen.c` (`build_call_args`, BUG-158 string-to-`pointer(T)` branch), forward `ssa_args[i] = cx->ssa_last; ssa_args[i].type = expected_type;` instead of unconditionally clearing `*ssa_ok = 0` (still clearing `*ssa_ok = 0` if `!ssa_value_valid(cx->ssa_last)`). `ssa_val_to_ir` / `ssa_lower_to_ir_with_meta` already preserve `IRV_STR` + `is_string = 1` + `pass_type`, and `x64_ssa.c:119-125` safely declines `IRV_STR` / non-scalar call args (delegating codegen to `x64_ir`).
- **Regression test**: `ir_ssa/test_tc0379_ssa_str_to_ptr_call_arg` in `tests/ir_ssa/test.py` (`--ssa-stats`, `--ssa-lower`, `--ssa-codegen -o` runtime exit `65`).

### 8.1 Before / After (`compiler/matum.toml`, all 28 modules with `--build-define`)

| Metric | After `TC-0378` (`33d481d`) | After `TC-0379` | Delta |
| --- | ---: | ---: | ---: |
| **Total `incomplete = 1` hits** | **244** | **217** | **-27 (-11.1%)** |
| **Unique incomplete functions** | **36** | **30** | **-6 (-16.7%)** |
| Call emission (`L3650` / `L3654`) | 118 | 91 | **-27 (-22.9%)** |
| `str_to_ptr` `ssa_ok=0` triggers | 107 | **0** | **-107 (-100.0%)** |
| `codegen_mono__ab_str` hits | 22 | **0** | **-22 (-100.0%)** |
| `sema_mem__lin_report` hits | 3 | **0** | **-3 (-100.0%)** |
| `invalid_ssa_val` `ssa_ok=0` triggers | 89 | 89 | 0 |
| `decay_agg_ptr` `ssa_ok=0` triggers | 34 | 34 | 0 |
| `array_param` `ssa_ok=0` triggers | 15 | 15 | 0 |
| `L4245` / `L4249` (`lower_binary`) | 60 | 60 | 0 |
| `L4010` / `L4014` (`lower_binary` ptr add) | 35 | 35 | 0 |

### 8.2 Verification Summary (`TC-0379`)

- `python tools/format.py --check src/ir/irgen.c`: **OK**
- `python tools/build.py -c debug` and `python tools/build.py -c release`: **OK**
- `python tools/test.py -c ir_ssa`: **77/77 PASS** (including new `ir_ssa/test_tc0379_ssa_str_to_ptr_call_arg`)
- Full 28-module audit exited at the final `tatum` assemble step (`IO003` on the long scratch temp path) after lowering all 28 modules identically in both before and after runs.

### 8.3 First-Hit Breakdown (Baseline After `TC-0378`, 36 Unique Incomplete Functions)

| First-Hit `irgen.c` Line | Enclosing Function | Unique Funcs | Share | Breakdown |
| --- | --- | ---: | ---: | --- |
| `L3650` | `lower_call` | 22 | 61.1% | `sret=1, ssa_ok=1`: **12**; `sret=0, ssa_ok=0`: **10** |
| `L4245` | `lower_binary` | 12 | 33.3% | — |
| `L4010` | `lower_binary` (ptr add) | 2 | 5.6% | — |

*(Note: in §3.2/§6.1 the enclosing function of `L3648`/`L3650` was labelled `call_sym_from_decl`; the exact enclosing function is `lower_call`, which calls `call_sym_from_decl`.)*

### 8.4 Recommended Next Slices

1. ~~`decay_agg_ptr` in `build_call_args` (**34** `ssa_ok=0` triggers).~~ **Done in §9 (`TC-0380`)**.
2. `invalid_ssa_val` (**89** `ssa_ok=0` triggers) and `array_param` (**15** triggers) in `build_call_args`.
3. `sret=1` in `lower_call` (**16** hits / **12** first-hit unique funcs).
4. `L4253` `lower_binary` (**60** hits / **12** first-hit unique funcs) and `L4018` `lower_binary` ptr add (**35** hits).

## 9. `TC-0380` (`decay_agg_ptr` Call Arg Forwarding)

- **Method**: In `src/ir/irgen.c` (`build_call_args`, BUG-178 aggregate-to-`pointer(T)` decay branch), forward `ssa_args[i] = cx->ssa_last; ssa_args[i].type = expected_type;` instead of unconditionally clearing `*ssa_ok = 0` (still clearing `*ssa_ok = 0` if `!ssa_value_valid(cx->ssa_last)`).
- **Regression test**: `ir_ssa/test_tc0380_ssa_decay_agg_ptr_call_arg` in `tests/ir_ssa/test.py` (`--ssa-stats`, `--ssa-lower`, `--ssa-codegen -o` runtime exit `42`).

### 9.1 Before / After (`compiler/matum.toml`, all 28 modules with `--build-define`)

| Metric | After `TC-0379` (`54900be`) | After `TC-0380` | Delta |
| --- | ---: | ---: | ---: |
| **Total `incomplete = 1` hits** | **217** | **217** | 0 |
| **Unique incomplete functions** | **30** | **30** | 0 |
| Call emission (`L3654` / `L3658`) | 91 | 91 | 0 |
| `decay_agg_ptr` `ssa_ok=0` triggers | 34 | **0** | **-34 (-100.0%)** |
| `invalid_ssa_val` `ssa_ok=0` triggers | 89 | 89 | 0 |
| `array_param` `ssa_ok=0` triggers | 15 | 15 | 0 |

*(Why total hits stayed flat: every `compiler/src/` call site that triggered `decay_agg_ptr` also triggered `invalid_ssa_val` or `array_param` on another argument in the same call. Standalone callers passing aggregate lvalues to `pointer(T)` now stay complete in SSA IR, as locked by `ir_ssa/test_tc0380_ssa_decay_agg_ptr_call_arg`.)*

### 9.2 Verification Summary (`TC-0380`)

- `python tools/format.py --check src/ir/irgen.c`: **OK**
- `python tools/build.py -c release`: **OK**
- `python tools/test.py -c ir_ssa`: **78/78 PASS** (including new `ir_ssa/test_tc0380_ssa_decay_agg_ptr_call_arg`)

## 10. `TC-0381` (SSA Immediates for `size_of` / `align_of` / `offset_of` / `comptime`)

- **Root cause**: `src/ir/irgen.c:7035-7050` returned `ir_imm(...)` for `AST_SIZEOF`, `AST_ALIGNOF`, `AST_OFFSETOF`, and `AST_COMPTIME_BLOCK` without updating `cx->ssa_last`, leaving invalid SSA values that cascaded into `lower_binary` (`L4253`), `lower_call` (`L3658`), and `lower_deref_assign` (`L8553`).
- **Method**: Emit `cx->ssa_last = ssa_value_imm(g_ssa_prog, TYPE_USIZE/TYPE_I64, val, NULL)` in all four cases.
- **Regression test**: `ir_ssa/test_tc0381_ssa_const_queries` in `tests/ir_ssa/test.py` (`--ssa-stats` + `--ssa-codegen -o` runtime exit `43`).

### 10.1 Full 28-Module Progression (`compiler/matum.toml`, braced instrumentation with `--build-define`)

| Metric | After `TC-0378` (`33d481d`) | After `TC-0379` (`54900be`) | After `TC-0380` (`7154f09`) | After `TC-0381` | Cumulative Delta |
| --- | ---: | ---: | ---: | ---: | ---: |
| **Total `incomplete = 1` hits** | 244 | 217 | 217 | **183** | **-61 (-25.0%)** |
| **Unique incomplete functions** | 36 | 30 | 30 | **16** | **-20 (-55.6%)** |
| Call emission (`L3650`–`L3658`) | 118 | 91 | 91 | **76** | **-42 (-35.6%)** |
| `lower_binary` (`L4245`–`L4253`) | 60 | 60 | 60 | **47** | **-13 (-21.7%)** |
| `lower_binary` ptr add (`L4010`–`L4018`) | 35 | 35 | 35 | **30** | **-5 (-14.3%)** |
| `str_to_ptr` `ssa_ok=0` | 107 | **0** | 0 | 0 | **-107 (-100.0%)** |
| `decay_agg_ptr` `ssa_ok=0` | 34 | 34 | **0** | 0 | **-34 (-100.0%)** |
| `invalid_ssa_val` `ssa_ok=0` | 89 | 89 | 89 | **74** | **-15 (-16.9%)** |
| `array_param` `ssa_ok=0` | 15 | 15 | 15 | 15 | 0 |

### 10.2 Verification Summary (`TC-0381`)

- `python tools/format.py --check src/ir/irgen.c`: **OK**
- `python tools/build.py -c release`: **OK**
- `python tools/test.py -c ir_ssa`: **79/79 PASS** (including new `ir_ssa/test_tc0381_ssa_const_queries`)

## 11. `TC-0382` (`IRF_SRET` Call Forwarding + `match`-Arm `ssa_env` Leak Fix)

- **Method**:
  - `src/ir/irgen.c`: emit `ssa_emit_lea` for the hidden `sret` local, keep `need_sret` calls in SSA IR with `si->flags |= IRF_SRET; si->lhs = ssa_sret_addr;` and `result.type = dst_type` (`pointer(slot_type)`).
  - `src/ir/ssa.c`: restore `in->flags |= IRF_SRET; in->c = ssa_val_to_ir(si->lhs);` in `ssa_lower_to_ir_with_meta`, track `ins->lhs` as used when `(ins->flags & IRF_SRET)` in DCE (`L2072`, `L2169`) and live intervals (`L2900`), and skip inlining `IRF_SRET` calls (`L2313`).
  - `src/backend/x64_ssa.c`: explicitly decline `IRF_SRET` in `ssa_op_supported` (delegating codegen to `x64_ir`).
  - **Latent bug caught by `ssa_validate_program`**: once `env_read_lit` stayed complete in SSA, `ssa_validate_program` flagged non-dominating `match`-arm bindings `%t1300`/`%t1306` leaking into post-`match` `if` edge arguments. Fixed by saving/restoring `cx->ssa_env_count` alongside `cx->match_bind_count` in both `match` lowering loops in `src/ir/irgen.c`.
- **Regression test**: `ir_ssa/test_tc0382_ssa_sret_call` in `tests/ir_ssa/test.py` (enum `sret` call + `match` arm binding + post-`match` `if`, runtime exit `42`).

### 11.1 Full 28-Module Progression (`compiler/matum.toml`, braced instrumentation with `--build-define`)

| Metric | After `TC-0378` | After `TC-0379` | After `TC-0380` | After `TC-0381` | After `TC-0382` | Cumulative Delta |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| **Total `incomplete = 1` hits** | 244 | 217 | 217 | 183 | **155** | **-89 (-36.5%)** |
| **Unique incomplete functions** | 36 | 30 | 30 | 16 | **4** | **-32 (-88.9%)** |
| Call emission (`L3650`–`L3668`) | 118 | 91 | 91 | 76 | **60** | **-58 (-49.2%)** |
| `sret=1` `lower_call` hits | 16 | 16 | 16 | 16 | **0** | **-16 (-100.0%)** |
| `lower_return` (`L9013`–`L9033`) | 12 | 12 | 12 | 12 | **0** | **-12 (-100.0%)** |
| `lower_binary` (`L4245`–`L4263`) | 60 | 60 | 60 | 47 | 47 | **-13 (-21.7%)** |
| `lower_binary` ptr add | 35 | 35 | 35 | 30 | 30 | **-5 (-14.3%)** |
| `str_to_ptr` `ssa_ok=0` | 107 | **0** | 0 | 0 | 0 | **-107 (-100.0%)** |
| `decay_agg_ptr` `ssa_ok=0` | 34 | 34 | **0** | 0 | 0 | **-34 (-100.0%)** |
| `invalid_ssa_val` `ssa_ok=0` | 89 | 89 | 89 | 74 | 74 | **-15 (-16.9%)** |

*(Remaining 4 unique incomplete functions across all 28 modules: `driver_main`, `sema_mem__di_check_match`, `sema_mem__di_check_stmt`, and `codegen_mono__mono_expand`.)*

### 11.2 Verification Summary (`TC-0382`)

- `python tools/format.py --check src/ir/irgen.c src/ir/ssa.c src/backend/x64_ssa.c`: **OK**
- `python tools/build.py -c release`: **OK**
- `python tools/test.py -c ir_ssa`: **80/80 PASS** (including new `ir_ssa/test_tc0382_ssa_sret_call`)
- Full 28-module `ssa_validate_program`: **0 errors** (exited at final `tatum` assemble step due to long scratch path `IO003`, identical to prior runs).

## 12. `TC-0383` (Local-Array SSA `IR_LOAD` + `array_param` Call-Arg Forwarding)

- **Root cause**: All 4 remaining non-param incomplete functions (`driver_main`, `sema_mem__di_check_match`, `sema_mem__di_check_stmt`, `codegen_mono__mono_expand`) shared the same gap:
  - `codegen_mono__mono_expand`, `sema_mem__di_check_match`, and `sema_mem__di_check_stmt` all first hit `L4028` (`ptr_add l=0 r=1 lt=25 rt=25`), where `lt=25` is `AST_IDENT` for a local array because `lower_ident` skipped updating `cx->ssa_last` when `v->is_array == 1`.
  - `driver_main` first hit `L3668` (`callee=m27__sys_argv`, `ssa_ok=0`) because `build_call_args` unconditionally cleared `*ssa_ok = 0` on `array_param` arguments.
- **Method**:
  - `src/ir/irgen.c`: in `lower_ident`, emit `IR_LOAD` with `ssa_value_local(g_ssa_prog, v->type, v->name, 1, v->is_param, v->is_string)` and result type `type_make_pointer(v->type)` (matching the existing `is_global_array` branch), and clear `cx->ssa_last = ssa_invalid()` when `!ssa_scalar_ok(v->type)`. In `build_call_args`, forward `ssa_args[i] = cx->ssa_last;` on `expr_is_array_argument`.
  - `src/backend/x64_ssa.c`: guard `!v->is_array` in `ssa_val_operand_supported` and `!in->args[i].is_array` in `ssa_op_supported` (`IR_CALL`) so `x64_ssa` cleanly delegates local-array operands to `x64_ir`.
- **Regression test**: `ir_ssa/test_tc0383_ssa_local_array_param` in `tests/ir_ssa/test.py` (local array + `ptr_add` + `array_param` call, runtime exit `42`).

### 12.1 Full 28-Module Progression (`compiler/matum.toml`, braced instrumentation with `--build-define`)

| Metric | After `TC-0378` | After `TC-0379` | After `TC-0380` | After `TC-0381` | After `TC-0382` | After `TC-0383` | Cumulative Delta |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| **Total `incomplete = 1` hits** | 244 | 217 | 217 | 183 | 155 | **2** (`L11877` only) | **-242 (-99.2%)** |
| **Unique incomplete funcs (body)** | 36 | 30 | 30 | 16 | 4 | **0** | **-36 (-100.0%)** |
| **Unique incomplete funcs (incl. `L11877` param)** | 38 | 32 | 32 | 18 | 6 | **2** (`m27__sys_argv`, `m29__read_line`) | **-36 (-94.7%)** |
| `driver_main` hits | — | — | — | — | 93 | **0** | **-93 (-100.0%)** |
| `sema_mem__di_check_stmt` hits | — | — | — | — | 36 | **0** | **-36 (-100.0%)** |
| `sema_mem__di_check_match` hits | — | — | — | — | 14 | **0** | **-14 (-100.0%)** |
| `codegen_mono__mono_expand` hits | — | — | — | — | 12 | **0** | **-12 (-100.0%)** |

## 13. `TC-0384` (SSA Entry Block Params for Array Parameters — **0 Hits Across All 28 Modules**)

- **Root cause**: After `TC-0383` (`4242481`), only 2 `incomplete = 1` hits remained across all 28 modules of `compiler/matum.toml`: `m27__sys_argv` (`src/lib/sys.mtm:601`) and `m29__read_line` (`src/lib/stdio.mtm:286`), both hitting `L11877` solely for `char[]` array parameters (`is_array == 1`).
- **Method**:
  - `src/ir/irgen.c`: in `lower_function`, emit an entry block param of type `type_make_pointer(pt)` for `is_array` parameters, tag `pv.is_array = 1; pv.is_param = 1;`, and bind it in `ssa_env_set`.
  - `src/ir/ssa.c`: in `ssa_is_inlinable_leaf`, skip callees whose instructions reference `lhs.is_array` or `rhs.is_array`.
  - `src/backend/x64_ssa.c`: unchanged (`x64_ssa_func_supported` already declines `fn->params[i].is_array == 1` to `x64_ir`).
- **Regression test**: `ir_ssa/test_tc0384_ssa_array_param_entry` in `tests/ir_ssa/test.py` (`sum_arr384(a: i32[], n: i32)` stays complete in `--ssa-stats` and `--ssa-lower`, runtime exit `42`).

### 13.1 Final 28-Module Result (`compiler/matum.toml`, braced instrumentation with `--build-define`)

| Metric | After `TC-0378` | After `TC-0382` | After `TC-0383` | After `TC-0384` | Cumulative Delta |
| --- | ---: | ---: | ---: | ---: | ---: |
| **Total `incomplete = 1` hits** | 244 | 155 | 2 | **0** | **-244 (-100.0%)** |
| **Unique incomplete functions** | 38 | 6 | 2 | **0** | **-38 (-100.0%)** |
| `ssa_validate_program` errors | 0 | 0 | 0 | **0** | **0** |
