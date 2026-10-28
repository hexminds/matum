#include <stdio.h>
#include <string.h>

#include "../platform.h"
#include "win_masm.h"

int platform_assemble_link(const char *asm_file, const char *exe_name) {
    return masm_assemble_link(asm_file, exe_name);
}

const char *platform_default_exe_name(const char *input_file) {
    static char name[512];
    const char *basename = strrchr(input_file, '/');
    if (!basename) basename = strrchr(input_file, '\\');
    if (!basename) basename = input_file;
    else basename++;

    const char *ext = strrchr(basename, '.');
    if (ext) {
        size_t len = ext - basename;
        if (len >= sizeof(name)) len = sizeof(name) - 5;
        memcpy(name, basename, len);
        name[len] = '\0';
    } else {
        snprintf(name, sizeof(name), "%s", basename);
    }
    strcat(name, ".exe");
    return name;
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

char platform_path_list_separator(void) {
    return ';';
}
