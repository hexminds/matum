/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#define _XOPEN_SOURCE 700

#include "macos_asm.h"
#include "../../utils.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* MAC-06 骨架：一次调用最多 64 个输入汇编文件（与 Linux 平台层一致）。 */
#define MACOS_ASM_MAX_OBJS 64
#define MACOS_TMP_PATH_MAX 512

/* 运行外部工具（tatum / tatum-link）并等待退出；诊断文案与 Linux 平台层同形。 */
static int macos_run_tool(char *const argv[], const char *tool_label) {
    if (g_verbose) {
        printf("Exec:");
        for (int i = 0; argv[i]; i++)
            printf(" %s", argv[i]);
        printf("\n");
        fflush(stdout);
    }

    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "error: failed to start %s: %s\n", tool_label, strerror(errno));
        return 1;
    }
    if (pid == 0) {
        execvp(argv[0], argv);
        if (errno == ENOENT)
            fprintf(stderr, "error: %s '%s' not found on PATH\n", tool_label, argv[0]);
        else
            fprintf(stderr, "error: failed to execute %s: %s\n", tool_label, strerror(errno));
        _exit(127);
    }

    int status;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0) {
        fprintf(stderr, "error: failed waiting for %s: %s\n", tool_label, strerror(errno));
        return 1;
    }
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return 1;
}

/* ADR-0052：中间产物只落在本次构建私有的临时目录（TMPDIR，缺省 /tmp），
 * 由调用方在所有退出路径清理。 */
static int macos_make_work_dir(char *out, size_t cap) {
    const char *base = getenv("TMPDIR");
    if (!base || !*base)
        base = "/tmp";
    int n = snprintf(out, cap, "%s/matum_%d_XXXXXX", base, (int)getpid());
    if (n < 0 || (size_t)n >= cap) {
        fprintf(stderr, "error: temporary work directory path is too long\n");
        return 0;
    }
    if (!mkdtemp(out)) {
        fprintf(stderr, "error: failed to create temporary work directory: %s\n", strerror(errno));
        return 0;
    }
    return 1;
}

/* 宿主对象格式：Mach-O 64 位（x86_64）；入口符号由链接时 -e _start 指定，
 * Tatum 不自动加下划线前缀，汇编标签字面即为 _start。 */
static int g_debug_info = 0;

void macos_set_debug_info(int enabled) { g_debug_info = enabled ? 1 : 0; }

static int macos_assemble_object(const char *asm_file, const char *obj_file) {
    char *argv[9];
    int k = 0;
    argv[k++] = "tatum";
    argv[k++] = "--syntax=tatum";
    argv[k++] = "-f";
    argv[k++] = "macho64";
    if (g_debug_info)
        argv[k++] = "-g";
    argv[k++] = "-o";
    argv[k++] = (char *)obj_file;
    argv[k++] = (char *)asm_file;
    argv[k] = NULL;
    return macos_run_tool(argv, "Tatum assembler");
}

int macos_assemble_link(const char *asm_file, const char *exe_name) {
    const char *files[1] = {asm_file};
    return macos_assemble_link_many(files, 1, exe_name);
}

int macos_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name) {
    if (!asm_files || asm_count <= 0)
        return 1;

    char work_dir[MACOS_TMP_PATH_MAX];
    if (!macos_make_work_dir(work_dir, sizeof(work_dir)))
        return 1;

    char obj_paths[MACOS_ASM_MAX_OBJS][MACOS_TMP_PATH_MAX];
    char *link_argv[MACOS_ASM_MAX_OBJS + 8];
    int count = asm_count < MACOS_ASM_MAX_OBJS ? asm_count : MACOS_ASM_MAX_OBJS;
    int assembled = 0;
    int rc = 0;

    for (int i = 0; i < count; i++) {
        int n = snprintf(obj_paths[i], sizeof(obj_paths[i]), "%s/obj_%d.o", work_dir, i);
        if (n < 0 || (size_t)n >= sizeof(obj_paths[i])) {
            fprintf(stderr, "error: temporary object file path is too long\n");
            rc = 1;
            break;
        }
        if (macos_assemble_object(asm_files[i], obj_paths[i]) != 0) {
            unlink(obj_paths[i]);
            rc = 1;
            break;
        }
        assembled++;
    }

    if (rc == 0) {
        int k = 0;
        link_argv[k++] = "tatum-link";
        link_argv[k++] = "-e";
        link_argv[k++] = "_start";
        link_argv[k++] = "-o";
        link_argv[k++] = (char *)exe_name;
        /* TC-0188 / MAC-08：按需解析 libSystem 动态符号（_posix_spawn）；对无动态导入的
         * 静态 Mach-O 产物逐字节无影响（探针实测 sha256 相同）。 */
        link_argv[k++] = "-l";
        link_argv[k++] = "system";
        for (int i = 0; i < assembled; i++)
            link_argv[k++] = obj_paths[i];
        link_argv[k] = NULL;
        rc = macos_run_tool(link_argv, "Tatum linker");
    }

    for (int i = 0; i < assembled; i++)
        unlink(obj_paths[i]);
    rmdir(work_dir);
    return rc;
}

int macos_assemble_freestanding(const char *asm_file, const char *out_file) {
    /* macOS 下 x64-freestanding 目标不在首期范围（macOS 计划 §1.3）；骨架先按宿主对象格式产
     * macho64， 使 `platform.h` 契约完整，后续按需另立切片。 */
    char *argv[] = {"tatum",          "--syntax=tatum", "-f", "macho64", "-o",
                    (char *)out_file, (char *)asm_file, NULL};
    return macos_run_tool(argv, "Tatum assembler");
}

int macos_assemble_win64_tatum(const char *asm_file, const char *out_file) {
    char *argv[] = {"tatum",          "--syntax=tatum", "-f", "win64", "-o",
                    (char *)out_file, (char *)asm_file, NULL};
    return macos_run_tool(argv, "Tatum assembler");
}

int macos_link_static_kex(const char *obj_file, const char *out_file) {
    char *argv[] = {"tatum-link",
                    "--target=kex",
                    "--image-base=0x8000000000",
                    "-e",
                    "_start",
                    "-o",
                    (char *)out_file,
                    (char *)obj_file,
                    NULL};
    return macos_run_tool(argv, "Tatum linker");
}

int macos_link_uefi(const char *obj_file, const char *entry_symbol, const char *out_file) {
    const char *entry = (entry_symbol && *entry_symbol) ? entry_symbol : "EfiMain";
    char *argv[] = {"tatum-link",  "--subsystem", "efi_application", "--reloc",        "-e",
                    (char *)entry, "-o",          (char *)out_file,  (char *)obj_file, NULL};
    return macos_run_tool(argv, "Tatum linker");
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

int macos_build_from_asm(const char *asm_code, size_t asm_len, PlatformBuildKind kind,
                         const char *out_path) {
    if (!asm_code || !out_path || !*out_path)
        return 1;

    char work_dir[MACOS_TMP_PATH_MAX];
    if (!macos_make_work_dir(work_dir, sizeof(work_dir)))
        return 1;

    char tmp_asm[MACOS_TMP_PATH_MAX];
    int n = snprintf(tmp_asm, sizeof(tmp_asm), "%s/input.s", work_dir);
    if (n < 0 || (size_t)n >= sizeof(tmp_asm)) {
        fprintf(stderr, "error: temporary assembly file path is too long\n");
        rmdir(work_dir);
        return 1;
    }
    if (!write_text_file(tmp_asm, asm_code, asm_len)) {
        fprintf(stderr, "error: failed to write temporary assembly file '%s'\n", tmp_asm);
        unlink(tmp_asm);
        rmdir(work_dir);
        return 1;
    }

    int rc = 1;
    switch (kind) {
    case PLAT_BUILD_EXE:
        rc = macos_assemble_link(tmp_asm, out_path);
        break;
    case PLAT_BUILD_OBJ:
        rc = macos_assemble_freestanding(tmp_asm, out_path);
        break;
    case PLAT_BUILD_OBJ_WIN64:
        rc = macos_assemble_win64_tatum(tmp_asm, out_path);
        break;
    case PLAT_BUILD_KEX: {
        char tmp_obj[MACOS_TMP_PATH_MAX];
        n = snprintf(tmp_obj, sizeof(tmp_obj), "%s/kex.o", work_dir);
        if (n < 0 || (size_t)n >= sizeof(tmp_obj)) {
            fprintf(stderr, "error: temporary object file path is too long\n");
            break;
        }
        rc = macos_assemble_win64_tatum(tmp_asm, tmp_obj);
        if (rc == 0)
            rc = macos_link_static_kex(tmp_obj, out_path);
        unlink(tmp_obj);
        break;
    }
    case PLAT_BUILD_UEFI: {
        char tmp_obj[MACOS_TMP_PATH_MAX];
        n = snprintf(tmp_obj, sizeof(tmp_obj), "%s/uefi.obj", work_dir);
        if (n < 0 || (size_t)n >= sizeof(tmp_obj)) {
            fprintf(stderr, "error: temporary object file path is too long\n");
            break;
        }
        rc = macos_assemble_win64_tatum(tmp_asm, tmp_obj);
        if (rc == 0)
            rc = macos_link_uefi(tmp_obj, "EfiMain", out_path);
        unlink(tmp_obj);
        break;
    }
    default:
        rc = 1;
        break;
    }

    unlink(tmp_asm);
    rmdir(work_dir);
    return rc;
}
