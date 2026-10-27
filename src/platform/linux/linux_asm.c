#include "linux_asm.h"
#include "../../utils.h"

#include <stdio.h>
#include <stdlib.h>

int linux_assemble_link(const char *asm_file, const char *exe_name) {
    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "cc -o %s %s", exe_name, asm_file);
    if (g_verbose)
        printf("Assembling+Linking: %s\n", cmd);
    fflush(stdout);
    return system(cmd);
}
