/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATUM_X64_SSA_H
#define MATUM_X64_SSA_H

#include "../codebuf.h"
#include "../ir/ir.h"
#include "../ir/ssa.h"
#include "backend.h"

/*
 * NP-11 / CM-08 (TC-0294):
 * Drive x86-64 code emission from ssa_linear_scan_func() + x64_ssa_map_regalloc().
 *
 * Returns 1 if `sf` was emitted cleanly into `out` (and `*io_label_counter` updated).
 * Returns 0 without writing anything to `out` if `sf` uses constructs outside
 * the register-allocated subset, allowing x64_ir.c to fall back cleanly.
 */
void x64_ssa_set_target_features(int mask);

int x64_ssa_try_emit_func(CodeBuf *out, const IrProgram *prog, const IrFunc *fn,
                          const SsaProgram *ssa, const SsaFunc *sf, const Backend *be,
                          const BackendAbi *abi, const char *fname, int *io_label_counter,
                          int debug_info, const char *debug_path);

#endif /* MATUM_X64_SSA_H */
