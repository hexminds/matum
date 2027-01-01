/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#define _XOPEN_SOURCE 700

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../platform.h"
#include "../rom8086/rom8086.h"
#include "linux_asm.h"

#define PLAT_PATH_MAX 2048

int platform_assemble_link(const char *asm_file, const char *exe_name) {
    return linux_assemble_link(asm_file, exe_name);
}

int platform_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name) {
    if (!asm_files || asm_count <= 0)
        return 1;
    return linux_assemble_link_many(asm_files, asm_count, exe_name);
}

int platform_build_from_asm(const char *asm_code, size_t asm_len, PlatformBuildKind kind,
                            const char *out_path) {
    if (kind == PLAT_BUILD_ROM_BIN)
        return rom8086_build_from_asm(asm_code, asm_len, out_path);
    return linux_build_from_asm(asm_code, asm_len, kind, out_path);
}

int platform_link_static_kex(const char *obj_file, const char *out_file) {
    char *argv[] = {"tatum-link",
                    "--target=kex",
                    "--image-base=0x8000000000",
                    "-e",
                    "_start",
                    "-o",
                    (char *)out_file,
                    (char *)obj_file,
                    NULL};
    return linux_assemble_tatum(argv);
}

int platform_link_uefi(const char *obj_file, const char *entry_symbol, const char *out_file) {
    const char *entry = (entry_symbol && *entry_symbol) ? entry_symbol : "EfiMain";
    char *argv[] = {"tatum-link",  "--subsystem", "efi_application", "--reloc",        "-e",
                    (char *)entry, "-o",          (char *)out_file,  (char *)obj_file, NULL};
    return linux_assemble_tatum(argv);
}

int platform_assemble_win64_tatum(const char *asm_file, const char *out_file) {
    char *argv[] = {"tatum",          "--syntax=tatum", "-f", "win64", "-o",
                    (char *)out_file, (char *)asm_file, NULL};
    return linux_assemble_tatum(argv);
}

void platform_set_debug_info(int enabled) { linux_set_debug_info(enabled); }

int platform_assemble_freestanding(const char *asm_file, const char *out_file) {
    return linux_assemble_freestanding(asm_file, out_file);
}

int platform_default_exe_name(const char *input_file, char *out, size_t out_cap, size_t *needed) {
    const char *basename = strrchr(input_file, '/');
    if (!basename)
        basename = input_file;
    else
        basename++;

    const char *ext = strrchr(basename, '.');
    size_t base_len = ext ? (size_t)(ext - basename) : strlen(basename);
    if (needed)
        *needed = base_len;
    if (base_len >= out_cap)
        return 0;
    memcpy(out, basename, base_len);
    out[base_len] = '\0';
    return 1;
}

CodegenTarget platform_codegen_target(void) { return CODEGEN_GAS; }

const char *platform_asm_ext(void) { return ".s"; }

const char *platform_stdio_file(void) { return "stdio_linux.mtm"; }

const char *platform_sys_file(void) { return "sys_linux.mtm"; }
const char *platform_target_os_name(void) { return "linux"; }

char platform_path_list_separator(void) { return ':'; }

int platform_is_abs_path(const char *path) { return path && (path[0] == '/' || path[0] == '\\'); }

int platform_canonicalize_path(const char *path, char *out, size_t out_size) {
    char *res = realpath(path, NULL);
    if (!res)
        return 0;
    int ok = (snprintf(out, out_size, "%s", res) < (int)out_size);
    free(res);
    return ok;
}

char *platform_getcwd(char *buf, size_t size) { return getcwd(buf, size); }

int platform_path_kind(const char *path) {
    if (!path || !*path)
        return 0;
    struct stat st;
    if (stat(path, &st) != 0)
        return 0;
    return S_ISDIR(st.st_mode) ? 1 : 2;
}

int platform_rename_replace(const char *from, const char *to) { return rename(from, to); }

int platform_file_sync(FILE *f) {
    if (!f)
        return -1;
    return fsync(fileno(f));
}

/* 拼接 "<dir>/<name>" 进 PLAT_PATH_MAX 缓冲；超限返回 0，不截断（BUG-050 / TC-0150）。 */
static int plat_path_join(char *out, size_t out_size, const char *dir, const char *name) {
    int n = snprintf(out, out_size, "%s/%s", dir, name);
    return n >= 0 && (size_t)n < out_size;
}

int platform_mkdir_p(const char *path) {
    char tmp[PLAT_PATH_MAX];
    size_t path_len = strlen(path);
    if (path_len >= sizeof(tmp))
        return 0;
    memcpy(tmp, path, path_len + 1);
    for (char *p = tmp; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char saved = *p;
            *p = '\0';
            if (tmp[0] != '\0') {
                int kind = platform_path_kind(tmp);
                if (kind == 0) {
                    if (mkdir(tmp, 0755) != 0)
                        return 0;
                } else if (kind != 1) {
                    return 0;
                }
            }
            *p = saved;
        }
    }
    int kind = platform_path_kind(tmp);
    if (kind == 0) {
        if (mkdir(tmp, 0755) != 0)
            return 0;
    } else if (kind != 1) {
        return 0;
    }
    return 1;
}

static int copy_file_bin(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in)
        return 0;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return 0;
    }
    char buf[8192];
    int ok = 1;
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            ok = 0;
            break;
        }
    }
    if (ferror(in))
        ok = 0;
    fclose(in);
    if (fclose(out) != 0)
        ok = 0;
    return ok;
}

int platform_copy_tree(const char *src_dir, const char *dst_dir) {
    DIR *d = opendir(src_dir);
    if (!d)
        return 0;

    int ok = 1;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        const char *name = ent->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;
        if (name[0] == '.')
            continue;

        char src[PLAT_PATH_MAX], dst[PLAT_PATH_MAX];
        if (!plat_path_join(src, sizeof(src), src_dir, name) ||
            !plat_path_join(dst, sizeof(dst), dst_dir, name)) {
            ok = 0;
            break;
        }

        struct stat st;
        if (lstat(src, &st) != 0) {
            ok = 0;
            break;
        }
        if (S_ISLNK(st.st_mode))
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (mkdir(dst, 0755) != 0 || !platform_copy_tree(src, dst)) {
                ok = 0;
                break;
            }
        } else if (S_ISREG(st.st_mode)) {
            if (!copy_file_bin(src, dst)) {
                ok = 0;
                break;
            }
        }
    }

    closedir(d);
    return ok;
}

void platform_remove_tree(const char *path) {
    DIR *d = opendir(path);
    if (!d)
        return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        const char *name = ent->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;
        char full[PLAT_PATH_MAX];
        if (!plat_path_join(full, sizeof(full), path, name))
            continue;
        struct stat st;
        if (lstat(full, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode))
            platform_remove_tree(full);
        else
            unlink(full);
    }
    closedir(d);
    rmdir(path);
}

int platform_list_dir(const char *abs_dir, PlatformDirFn cb, void *ctx) {
    DIR *d = opendir(abs_dir);
    if (!d)
        return 0;

    int ok = 1;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        const char *name = ent->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;
        char full[PLAT_PATH_MAX];
        if (!plat_path_join(full, sizeof(full), abs_dir, name)) {
            ok = 0;
            break;
        }
        struct stat st;
        if (lstat(full, &st) != 0)
            continue;
        int is_sym = S_ISLNK(st.st_mode) ? 1 : 0;
        int is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
        if (!cb(name, is_dir, is_sym, ctx))
            break;
    }

    closedir(d);
    return ok;
}

int platform_pid(void) { return (int)getpid(); }

void platform_sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

const char *platform_find_git(char *scratch, size_t cap) {
    const char *env = getenv("MATUM_GIT");
    if (env && *env) {
        snprintf(scratch, cap, "%s", env);
        return scratch;
    }
    return "git";
}

int platform_run_capture(const char *cwd, const char *const argv[], char *out, size_t outcap,
                         int timeout_ms) {
    (void)timeout_ms;
    if (outcap == 0)
        return -1;
    out[0] = '\0';

    int fds[2];
    if (pipe(fds) != 0)
        return -1;
    int errpipe[2];
    if (pipe(errpipe) != 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    (void)fcntl(errpipe[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(errpipe[1], F_SETFD, FD_CLOEXEC);
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        close(errpipe[0]);
        close(errpipe[1]);
        return -1;
    }
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[0]);
        close(fds[1]);
        close(errpipe[0]);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            close(devnull);
        }
        int failed = 1;
        if (cwd && chdir(cwd) != 0) {
            (void)write(errpipe[1], &failed, sizeof(failed));
            _exit(127);
        }
        execvp(argv[0], (char *const *)argv);
        (void)write(errpipe[1], &failed, sizeof(failed));
        _exit(127);
    }
    close(fds[1]);
    close(errpipe[1]);
    int exec_failed = 0;
    ssize_t err_read;
    do {
        err_read = read(errpipe[0], &exec_failed, sizeof(exec_failed));
    } while (err_read < 0 && errno == EINTR);
    close(errpipe[0]);
    if (err_read == (ssize_t)sizeof(exec_failed)) {
        int status = 0;
        waitpid(pid, &status, 0);
        return -1;
    }
    size_t total = 0;
    char buf[4096];
    ssize_t n;
    while ((n = read(fds[0], buf, sizeof(buf))) > 0) {
        if (total + (size_t)n >= outcap) {
            if (total < outcap - 1) {
                memcpy(out + total, buf, outcap - 1 - total);
                total = outcap - 1;
            }
        } else {
            memcpy(out + total, buf, (size_t)n);
            total += (size_t)n;
        }
    }
    out[total] = '\0';
    close(fds[0]);
    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    return -1;
}
