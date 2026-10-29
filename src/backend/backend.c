#include "backend.h"

extern const Backend backend_gas;
extern const Backend backend_masm;

const Backend *backend_select(CodegenTarget target) {
    if (target == CODEGEN_MASM)
        return &backend_masm;
    return &backend_gas;
}
