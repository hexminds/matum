#include "linux_asm.h"
#include "../../utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Rewrite MASM/GAS size qualifiers ("byte ptr ", "word ptr ", "dword ptr ",
 * "qword ptr ") and "[rip + sym]" into NASM syntax for tatum --syntax=nasm. */
static int normalize_to_nasm(const char *in_path, const char *out_path) {
    FILE *fi = fopen(in_path, "rb");
    if (!fi) return 0;
    fseek(fi, 0, SEEK_END);
    long sz = ftell(fi);
    fseek(fi, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fi); return 0; }
    size_t nr = fread(buf, 1, (size_t)sz, fi);
    buf[nr] = '\0';
    fclose(fi);

    FILE *fo = fopen(out_path, "wb");
    if (!fo) { free(buf); return 0; }

    size_t i = 0;
    while (i < nr) {
        if (strncmp(buf + i, " ptr ", 5) == 0) {
            fputc(' ', fo);
            i += 5;
        } else if (strncmp(buf + i, "[rip + ", 7) == 0) {
            fputs("[rel ", fo);
            i += 7;
        } else {
            fputc(buf[i], fo);
            i++;
        }
    }
    fclose(fo);
    free(buf);
    return 1;
}

static int run_cmd(const char *cmd) {
    if (g_verbose)
        printf("Exec: %s\n", cmd);
    fflush(stdout);
    return system(cmd);
}

int linux_assemble_link(const char *asm_file, const char *exe_name) {
    const char *files[1] = { asm_file };
    return linux_assemble_link_many(files, 1, exe_name);
}

int linux_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name) {
    if (!asm_files || asm_count <= 0) return 1;
    char link_cmd[4096];
    int pos = snprintf(link_cmd, sizeof(link_cmd), "tatum-link -e _start -o %s", exe_name);
    char tmp_asm[64][512];
    char tmp_obj[64][512];
    int count = asm_count < 64 ? asm_count : 64;
    int rc = 0;

    for (int i = 0; i < count; i++) {
        snprintf(tmp_asm[i], sizeof(tmp_asm[i]), "/tmp/matum_%d_%d.asm", (int)getpid(), i);
        snprintf(tmp_obj[i], sizeof(tmp_obj[i]), "/tmp/matum_%d_%d.o", (int)getpid(), i);
        if (!normalize_to_nasm(asm_files[i], tmp_asm[i])) {
            fprintf(stderr, "error: failed to prepare assembly for tatum: %s\n", asm_files[i]);
            rc = 1;
            break;
        }
        char asm_cmd[1024];
        snprintf(asm_cmd, sizeof(asm_cmd),
                 "tatum --syntax=nasm -f elf64 -o %s %s", tmp_obj[i], tmp_asm[i]);
        rc = run_cmd(asm_cmd);
        if (rc != 0) break;
        pos += snprintf(link_cmd + pos, sizeof(link_cmd) - (size_t)pos, " %s", tmp_obj[i]);
    }

    if (rc == 0) {
        rc = run_cmd(link_cmd);
    }

    for (int i = 0; i < count; i++) {
        unlink(tmp_asm[i]);
        unlink(tmp_obj[i]);
    }
    return rc;
}
