#include "../platform.h"
#include "linux_asm.h"

int platform_assemble_link(const char *asm_file, const char *exe_name) {
    return linux_assemble_link(asm_file, exe_name);
}

const char *platform_default_exe_name(void) {
    return "a.out";
}

CodegenTarget platform_codegen_target(void) {
    return CODEGEN_GAS;
}

const char *platform_asm_ext(void) {
    return ".s";
}

const char *platform_stdio_file(void) {
    return "stdio_linux.mtm";
}
