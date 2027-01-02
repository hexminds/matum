/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "linux_asm.h"
#include "../../utils.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int run_cmd(const char *cmd) {
    if (g_verbose)
        printf("Exec: %s\n", cmd);
    fflush(stdout);
    return system(cmd);
}

static int g_debug_info = 0;

void linux_set_debug_info(int enabled) { g_debug_info = enabled ? 1 : 0; }

int linux_assemble_tatum(char *const argv[]) {
    if (g_verbose) {
        printf("Exec:");
        for (int i = 0; argv[i]; i++)
            printf(" %s", argv[i]);
        printf("\n");
        fflush(stdout);
    }

    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "error: failed to start Tatum assembler: %s\n", strerror(errno));
        return 1;
    }
    if (pid == 0) {
        execvp(argv[0], argv);
        if (errno == ENOENT)
            fprintf(stderr, "error: Tatum assembler 'tatum' not found on PATH\n");
        else
            fprintf(stderr, "error: failed to execute Tatum assembler: %s\n", strerror(errno));
        _exit(127);
    }

    int status;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0) {
        fprintf(stderr, "error: failed waiting for Tatum assembler: %s\n", strerror(errno));
        return 1;
    }
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return 1;
}

int linux_assemble_link(const char *asm_file, const char *exe_name) {
    const char *files[1] = {asm_file};
    return linux_assemble_link_many(files, 1, exe_name);
}

int linux_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name) {
    if (!asm_files || asm_count <= 0)
        return 1;
    char link_cmd[4096];
    int n = g_debug_info
                ? snprintf(link_cmd, sizeof(link_cmd), "tatum-link -g -e _start -o %s", exe_name)
                : snprintf(link_cmd, sizeof(link_cmd), "tatum-link -e _start -o %s", exe_name);
    if (n < 0 || (size_t)n >= sizeof(link_cmd)) {
        fprintf(stderr, "error: linker command line is too long\n");
        return 1;
    }
    size_t pos = (size_t)n;
    char tmp_obj[64][512];
    int count = asm_count < 64 ? asm_count : 64;
    int rc = 0;

    for (int i = 0; i < count; i++) {
        snprintf(tmp_obj[i], sizeof(tmp_obj[i]), "/tmp/matum_%d_%d.o", (int)getpid(), i);
        char *asm_argv[9];
        int ak = 0;
        asm_argv[ak++] = "tatum";
        asm_argv[ak++] = "--syntax=tatum";
        asm_argv[ak++] = "-f";
        asm_argv[ak++] = "elf64";
        if (g_debug_info)
            asm_argv[ak++] = "-g";
        asm_argv[ak++] = "-o";
        asm_argv[ak++] = tmp_obj[i];
        asm_argv[ak++] = (char *)asm_files[i];
        asm_argv[ak] = NULL;
        rc = linux_assemble_tatum(asm_argv);
        if (rc != 0)
            break;
        n = snprintf(link_cmd + pos, sizeof(link_cmd) - pos, " %s", tmp_obj[i]);
        if (n < 0 || (size_t)n >= sizeof(link_cmd) - pos) {
            fprintf(stderr, "error: linker command line is too long\n");
            rc = 1;
            break;
        }
        pos += (size_t)n;
    }

    if (rc == 0) {
        rc = run_cmd(link_cmd);
    }

    for (int i = 0; i < count; i++) {
        unlink(tmp_obj[i]);
    }
    return rc;
}

int linux_assemble_freestanding(const char *asm_file, const char *out_file) {
    char *argv[9];
    int k = 0;
    argv[k++] = "tatum";
    argv[k++] = "--syntax=tatum";
    argv[k++] = "-f";
    argv[k++] = "elf64";
    if (g_debug_info)
        argv[k++] = "-g";
    argv[k++] = "-o";
    argv[k++] = (char *)out_file;
    argv[k++] = (char *)asm_file;
    argv[k] = NULL;
    return linux_assemble_tatum(argv);
}

static int write_text_file(const char *path, const char *text, size_t len) {
    FILE *f = fopen(path, "w");
    if (!f)
        return 0;
    size_t n = len ? fwrite(text, 1, len, f) : 0;
    int ok = (n == len);
    if (fclose(f) != 0)
        ok = 0;
    return ok;
}

/* ADR-0052 / TC-0174：从内存中的汇编文本构建目标（EXE / OBJ / OBJ_WIN64 / KEX）。
 * 汇编文本沿用本后端既有的临时命名（/tmp/matum_<pid>_0.s），所有退出路径删除。
 * 注意：Linux 宿主路径无法在 Windows 开发机上实跑（RISK-02）。 */
int linux_build_from_asm(const char *asm_code, size_t asm_len, PlatformBuildKind kind,
                         const char *out_path) {
    if (!asm_code || !out_path || !*out_path)
        return 1;

    char tmp_asm[512];
    int n = snprintf(tmp_asm, sizeof(tmp_asm), "/tmp/matum_%d_0.s", (int)getpid());
    if (n < 0 || (size_t)n >= sizeof(tmp_asm)) {
        fprintf(stderr, "error: temporary assembly file path is too long\n");
        return 1;
    }
    if (!write_text_file(tmp_asm, asm_code, asm_len)) {
        fprintf(stderr, "error: failed to write temporary assembly file '%s'\n", tmp_asm);
        unlink(tmp_asm);
        return 1;
    }

    int rc = 1;
    switch (kind) {
    case PLAT_BUILD_EXE:
        rc = linux_assemble_link(tmp_asm, out_path);
        break;
    case PLAT_BUILD_OBJ:
        rc = linux_assemble_freestanding(tmp_asm, out_path);
        break;
    case PLAT_BUILD_OBJ_WIN64: {
        char *argv[] = {"tatum", "--syntax=tatum", "-f",    "win64",
                        "-o",    (char *)out_path, tmp_asm, NULL};
        rc = linux_assemble_tatum(argv);
        break;
    }
    case PLAT_BUILD_KEX: {
        char tmp_obj[512];
        int m = snprintf(tmp_obj, sizeof(tmp_obj), "/tmp/matum_%d_kex.o", (int)getpid());
        if (m < 0 || (size_t)m >= sizeof(tmp_obj)) {
            fprintf(stderr, "error: temporary object file path is too long\n");
            break;
        }
        char *argv1[] = {"tatum", "--syntax=tatum", "-f", "win64", "-o", tmp_obj, tmp_asm, NULL};
        rc = linux_assemble_tatum(argv1);
        if (rc == 0) {
            char *argv2[] = {"tatum-link",
                             "--target=kex",
                             "--image-base=0x8000000000",
                             "-e",
                             "_start",
                             "-o",
                             (char *)out_path,
                             tmp_obj,
                             NULL};
            rc = linux_assemble_tatum(argv2);
        }
        unlink(tmp_obj);
        break;
    }
    case PLAT_BUILD_UEFI: {
        char tmp_obj[512];
        int m = snprintf(tmp_obj, sizeof(tmp_obj), "/tmp/matum_%d_uefi.obj", (int)getpid());
        if (m < 0 || (size_t)m >= sizeof(tmp_obj)) {
            fprintf(stderr, "error: temporary object file path is too long\n");
            break;
        }
        char *argv1[] = {"tatum", "--syntax=tatum", "-f", "win64", "-o", tmp_obj, tmp_asm, NULL};
        rc = linux_assemble_tatum(argv1);
        if (rc == 0) {
            char *argv2[] = {"tatum-link", "--subsystem", "efi_application", "--reloc", "-e",
                             "EfiMain",    "-o",          (char *)out_path,  tmp_obj,   NULL};
            rc = linux_assemble_tatum(argv2);
        }
        unlink(tmp_obj);
        break;
    }
    default:
        rc = 1;
        break;
    }

    unlink(tmp_asm);
    return rc;
}
