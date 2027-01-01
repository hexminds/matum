/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "backend.h"

extern const Backend backend_gas;
extern const Backend backend_darwin;
extern const Backend backend_masm;

/* ---- 调用约定表（ADR-0053 S2） ---- */

static const char *win64_regs32[] = {"ecx", "edx", "r8d", "r9d"};
static const char *win64_regs64[] = {"rcx", "rdx", "r8", "r9"};
static const char *win64_xmm[] = {"xmm0", "xmm1", "xmm2", "xmm3"};
static const char *win64_alloc_gp_callee[] = {"r12", "r13", "r14", "r15", "rbx", "rsi", "rdi"};
static const char *win64_alloc_gp_caller[] = {"r8", "r9", "r10", "r11"};
static const char *win64_alloc_xmm_callee[] = {"xmm6",  "xmm7",  "xmm8",  "xmm9",
                                               "xmm10", "xmm11", "xmm12", "xmm13"};
static const char *win64_alloc_xmm_caller[] = {"xmm1", "xmm2", "xmm3", "xmm4", "xmm5"};

const BackendAbi backend_abi_win64 = {
    0, /* is_sysv */
    win64_regs32,
    win64_regs64,
    4,            /* max_param_slots */
    48,           /* stack_param_base */
    1,            /* read_stack_params */
    win64_regs64, /* call_gp_regs */
    win64_xmm,
    4,  /* call_max_gp */
    4,  /* call_max_xmm */
    32, /* call_shadow_space */
    32, /* call_spill_base */
    win64_alloc_gp_callee,
    7,
    win64_alloc_gp_caller,
    4,
    win64_alloc_xmm_callee,
    8,
    win64_alloc_xmm_caller,
    5,
};

static const char *sysv_regs32[] = {"edi", "esi", "edx", "ecx", "r8d", "r9d"};
static const char *sysv_regs64[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
static const char *sysv_xmm[] = {"xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7"};
static const char *sysv_alloc_gp_callee[] = {"r12", "r13", "r14", "r15", "rbx"};
static const char *sysv_alloc_gp_caller[] = {"r8", "r9", "r10", "r11", "rcx", "rdx"};
static const char *sysv_alloc_xmm_caller[] = {"xmm1", "xmm2", "xmm3", "xmm4",
                                              "xmm5", "xmm6", "xmm7"};

const BackendAbi backend_abi_sysv = {
    1, /* is_sysv */
    sysv_regs32,
    sysv_regs64,
    6,           /* max_param_slots */
    16,          /* stack_param_base */
    1,           /* read_stack_params */
    sysv_regs64, /* call_gp_regs */
    sysv_xmm,
    6, /* call_max_gp */
    8, /* call_max_xmm */
    0, /* call_shadow_space */
    0, /* call_spill_base */
    sysv_alloc_gp_callee,
    5,
    sysv_alloc_gp_caller,
    6,
    NULL, /* SysV AMD64 无 callee-saved XMM */
    0,
    sysv_alloc_xmm_caller,
    7,
};

const Backend *backend_select(CodegenTarget target) {
    if (target == CODEGEN_MASM)
        return &backend_masm;
    if (target == CODEGEN_DARWIN)
        return &backend_darwin;
    return &backend_gas;
}

static void win64_tatum_rodata(CodeBuf *cb) { buf_append(cb, "\nsection .rdata\n"); }

/* Tatum syntax with Win64 ABI. */
const Backend *backend_select_win64_tatum(void) {
    static Backend backend;
    static int initialized = 0;
    if (!initialized) {
        backend = backend_gas;
        backend.emit_rodata_section = win64_tatum_rodata;
        backend.name = "x86_64-tatum-win64";
        backend.default_abi = &backend_abi_win64;
        initialized = 1;
    }
    return &backend;
}
