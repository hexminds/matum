#include "backend.h"

extern const Backend backend_gas;
extern const Backend backend_masm;

const Backend *backend_select(CodegenTarget target) {
    if (target == CODEGEN_MASM)
        return &backend_masm;
    return &backend_gas;
}

static void win64_tatum_rodata(CodeBuf *cb) {
    buf_append(cb, "\nsection .rdata\n");
}

/* Tatum syntax with Win64 argument registers and stack layout. */
const Backend *backend_select_win64_tatum(void) {
    static Backend backend;
    static int initialized = 0;
    static const char *regs32[] = {"ecx", "edx", "r8d", "r9d"};
    static const char *regs64[] = {"rcx", "rdx", "r8", "r9"};
    static const char *xmm[] = {"xmm0", "xmm1", "xmm2", "xmm3"};
    if (!initialized) {
        backend = backend_gas;
        backend.emit_rodata_section = win64_tatum_rodata;
        backend.name = "x86_64-tatum-win64";
        backend.param_regs32 = regs32;
        backend.param_regs64 = regs64;
        backend.max_param_slots = 4;
        backend.stack_param_base = 48;
        backend.call_gp_regs = regs64;
        backend.call_xmm_regs = xmm;
        backend.call_max_gp = 4;
        backend.call_max_xmm = 4;
        backend.call_shadow_space = 32;
        backend.call_spill_base = 32;
        initialized = 1;
    }
    return &backend;
}
