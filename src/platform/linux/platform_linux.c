#include <stdio.h>
#include <string.h>

#include "../platform.h"
#include "linux_asm.h"

int platform_assemble_link(const char *asm_file, const char *exe_name) {
    return linux_assemble_link(asm_file, exe_name);
}

const char *platform_default_exe_name(const char *input_file) {
    static char name[512];
    const char *basename = strrchr(input_file, '/');
    if (!basename) basename = input_file;
    else basename++;

    const char *ext = strrchr(basename, '.');
    if (ext) {
        size_t len = ext - basename;
        if (len >= sizeof(name)) len = sizeof(name) - 1;
        memcpy(name, basename, len);
        name[len] = '\0';
    } else {
        snprintf(name, sizeof(name), "%s", basename);
    }
    return name;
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

char platform_path_list_separator(void) {
    return ':';
}
