#include "../platform.h"
#include "win_masm.h"

int platform_assemble_link(const char *asm_file, const char *exe_name) {
    return masm_assemble_link(asm_file, exe_name);
}

const char *platform_default_exe_name(void) {
    return "matum_out.exe";
}

CodegenTarget platform_codegen_target(void) {
    return CODEGEN_MASM;
}

const char *platform_asm_ext(void) {
    return ".asm";
}

const char *platform_stdio_file(void) {
    return "stdio_win.mtm";
}
