#ifndef PLATFORM_H
#define PLATFORM_H

#include "../../codegen.h"

/*
 * Platform abstraction: assemble + link
 * Each platform provides its own implementation; main.c calls only this interface.
 */

int platform_assemble_link(const char *asm_file, const char *exe_name);
const char *platform_default_exe_name(const char *input_file);
CodegenTarget platform_codegen_target(void);
const char *platform_asm_ext(void);
const char *platform_stdio_file(void);
/* Separator used in MATUM_LIB_PATH and --lib-path values: ';' on Windows,
 * ':' elsewhere. */
char platform_path_list_separator(void);

#endif /* PLATFORM_H */
