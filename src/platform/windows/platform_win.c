/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <ctype.h>
#include <direct.h>
#include <io.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "../platform.h"
#include "../rom8086/rom8086.h"
#include "win_masm.h"

#define PLAT_PATH_MAX 2048

int platform_assemble_link(const char *asm_file, const char *exe_name) {
    return masm_assemble_link(asm_file, exe_name);
}

int platform_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name) {
    return masm_assemble_link_many(asm_files, asm_count, exe_name);
}

int platform_build_from_asm(const char *asm_code, size_t asm_len, PlatformBuildKind kind,
                            const char *out_path) {
    if (kind == PLAT_BUILD_ROM_BIN)
        return rom8086_build_from_asm(asm_code, asm_len, out_path);
    return masm_build_from_asm(asm_code, asm_len, kind, out_path);
}

int platform_link_static_kex(const char *obj_file, const char *out_file) {
    return masm_link_static_kex(obj_file, out_file);
}

int platform_link_uefi(const char *obj_file, const char *entry_symbol, const char *out_file) {
    return masm_link_uefi(obj_file, entry_symbol, out_file);
}

int platform_assemble_win64_tatum(const char *asm_file, const char *out_file) {
    return masm_assemble_win64_tatum(asm_file, out_file);
}

void platform_set_debug_info(int enabled) { masm_set_debug_info(enabled); }

int platform_assemble_freestanding(const char *asm_file, const char *out_file) {
    return masm_assemble_freestanding(asm_file, out_file);
}

int platform_default_exe_name(const char *input_file, char *out, size_t out_cap, size_t *needed) {
    const char *basename = strrchr(input_file, '/');
    const char *bs2 = strrchr(input_file, '\\');
    if (!basename || (bs2 && bs2 > basename))
        basename = bs2;
    if (!basename)
        basename = input_file;
    else
        basename++;

    const char *ext = strrchr(basename, '.');
    size_t base_len = ext ? (size_t)(ext - basename) : strlen(basename);
    size_t need = base_len + 4; /* ".exe" */
    if (needed)
        *needed = need;
    if (need >= out_cap)
        return 0;
    memcpy(out, basename, base_len);
    memcpy(out + base_len, ".exe", 5);
    return 1;
}

CodegenTarget platform_codegen_target(void) { return CODEGEN_MASM; }

const char *platform_asm_ext(void) { return ".asm"; }

const char *platform_stdio_file(void) { return "stdio_win.mtm"; }

const char *platform_sys_file(void) { return "sys_win.mtm"; }
const char *platform_target_os_name(void) { return "windows"; }

char platform_path_list_separator(void) { return ';'; }

int platform_is_abs_path(const char *path) {
    if (!path || !*path)
        return 0;
    if (path[0] == '/' || path[0] == '\\')
        return 1;
    if (isalpha((unsigned char)path[0]) && path[1] == ':')
        return 1;
    return 0;
}

int platform_canonicalize_path(const char *path, char *out, size_t out_size) {
    return _fullpath(out, path, out_size) != NULL;
}

char *platform_getcwd(char *buf, size_t size) { return _getcwd(buf, (int)size); }

int platform_path_kind(const char *path) {
    if (!path || !*path)
        return 0;
    DWORD attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES)
        return 0;
    return (attr & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 2;
}

int platform_rename_replace(const char *from, const char *to) {
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
}

int platform_file_sync(FILE *f) {
    if (!f)
        return -1;
    intptr_t handle = _get_osfhandle(_fileno(f));
    if (handle == -1)
        return -1;
    return FlushFileBuffers((HANDLE)handle) ? 0 : -1;
}

/* 拼接 "<dir>\<name>" 进 PLAT_PATH_MAX 缓冲；超限返回 0，不截断（BUG-050 / TC-0150）。 */
static int plat_path_join(char *out, size_t out_size, const char *dir, const char *name) {
    int n = snprintf(out, out_size, "%s\\%s", dir, name);
    return n >= 0 && (size_t)n < out_size;
}

int platform_mkdir_p(const char *path) {
    char tmp[PLAT_PATH_MAX];
    size_t path_len = strlen(path);
    if (path_len >= sizeof(tmp))
        return 0;
    memcpy(tmp, path, path_len + 1);
    char *p = tmp;
    /* 跳过驱动器盘符（如 "C:" / "C:\"）：裸盘符不是可创建目录。 */
    if (tmp[0] && tmp[1] == ':') {
        p += 2;
        if (*p == '/' || *p == '\\')
            p++;
    }
    for (; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char saved = *p;
            *p = '\0';
            if (tmp[0] != '\0') {
                int kind = platform_path_kind(tmp);
                if (kind == 0) {
                    if (!CreateDirectoryA(tmp, NULL))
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
        if (!CreateDirectoryA(tmp, NULL))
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
    char pattern[PLAT_PATH_MAX];
    if (!plat_path_join(pattern, sizeof(pattern), src_dir, "*"))
        return 0;

    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return 0;

    int ok = 1;
    do {
        const char *name = fd.cFileName;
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

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
            continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!CreateDirectoryA(dst, NULL) || !platform_copy_tree(src, dst)) {
                ok = 0;
                break;
            }
        } else {
            if (!copy_file_bin(src, dst)) {
                ok = 0;
                break;
            }
        }
    } while (FindNextFileA(h, &fd));

    FindClose(h);
    return ok;
}

void platform_remove_tree(const char *path) {
    char pattern[PLAT_PATH_MAX];
    if (!plat_path_join(pattern, sizeof(pattern), path, "*")) {
        RemoveDirectoryA(path);
        return;
    }
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        RemoveDirectoryA(path);
        return;
    }
    do {
        const char *name = fd.cFileName;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;
        char full[PLAT_PATH_MAX];
        if (!plat_path_join(full, sizeof(full), path, name))
            continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            platform_remove_tree(full);
        else
            DeleteFileA(full);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    RemoveDirectoryA(path);
}

int platform_list_dir(const char *abs_dir, PlatformDirFn cb, void *ctx) {
    char pattern[PLAT_PATH_MAX];
    if (!plat_path_join(pattern, sizeof(pattern), abs_dir, "*"))
        return 0;

    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return 0;

    int ok = 1;
    do {
        const char *name = fd.cFileName;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;
        int is_sym = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? 1 : 0;
        int is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
        if (!cb(name, is_dir, is_sym, ctx))
            break;
    } while (FindNextFileA(h, &fd));

    FindClose(h);
    return ok;
}

int platform_pid(void) { return (int)_getpid(); }

void platform_sleep_ms(int ms) { Sleep((DWORD)ms); }

const char *platform_find_git(char *scratch, size_t cap) {
    const char *env = getenv("MATUM_GIT");
    if (env && *env) {
        snprintf(scratch, cap, "%s", env);
        return scratch;
    }
    const char *prog = getenv("ProgramFiles");
    const char *progx = getenv("ProgramFiles(x86)");
    const char *local = getenv("LOCALAPPDATA");
    if (prog && *prog) {
        snprintf(scratch, cap, "%s\\Git\\cmd\\git.exe", prog);
        if (platform_path_kind(scratch) == 2)
            return scratch;
    }
    if (progx && *progx) {
        snprintf(scratch, cap, "%s\\Git\\cmd\\git.exe", progx);
        if (platform_path_kind(scratch) == 2)
            return scratch;
    }
    if (local && *local) {
        snprintf(scratch, cap, "%s\\Programs\\Git\\cmd\\git.exe", local);
        if (platform_path_kind(scratch) == 2)
            return scratch;
    }
    return "git";
}

static void append_capture(char *out, size_t outcap, size_t *total, const char *buf, size_t n) {
    if (*total + n >= outcap) {
        if (*total < outcap - 1) {
            size_t avail = outcap - 1 - *total;
            memcpy(out + *total, buf, avail);
            *total = outcap - 1;
        }
    } else {
        memcpy(out + *total, buf, n);
        *total += n;
    }
}

int platform_run_capture(const char *cwd, const char *const argv[], char *out, size_t outcap,
                         int timeout_ms) {
    if (outcap == 0)
        return -1;
    out[0] = '\0';

    char cmdline[8192];
    size_t pos = 0;
    int overflow = 0;
    for (int i = 0; argv[i] && !overflow; i++) {
        if (i > 0) {
            if (pos + 1 >= sizeof(cmdline)) {
                overflow = 1;
                break;
            }
            cmdline[pos++] = ' ';
        }
        const char *a = argv[i];
        int quote = (a[0] == '\0');
        for (const char *p = a; *p; p++) {
            if (*p == ' ' || *p == '\t' || *p == '"') {
                quote = 1;
                break;
            }
        }
        if (!quote) {
            size_t n = strlen(a);
            if (pos + n >= sizeof(cmdline)) {
                overflow = 1;
                break;
            }
            memcpy(cmdline + pos, a, n + 1);
            pos += n;
        } else {
            if (pos + 1 >= sizeof(cmdline)) {
                overflow = 1;
                break;
            }
            cmdline[pos++] = '"';
            for (const char *p = a; *p; p++) {
                if (*p == '"') {
                    if (pos + 1 >= sizeof(cmdline)) {
                        overflow = 1;
                        break;
                    }
                    cmdline[pos++] = '"';
                }
                if (pos + 1 >= sizeof(cmdline)) {
                    overflow = 1;
                    break;
                }
                cmdline[pos++] = *p;
            }
            if (pos + 1 >= sizeof(cmdline)) {
                overflow = 1;
                break;
            }
            cmdline[pos++] = '"';
        }
    }
    if (overflow)
        return -1;
    cmdline[pos] = '\0';

    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = NULL;

    HANDLE out_read = NULL, out_write = NULL;
    if (!CreatePipe(&out_read, &out_write, &sa, 0))
        return -1;
    SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0);

    HANDLE in_read = NULL, in_write = NULL;
    if (!CreatePipe(&in_read, &in_write, &sa, 0)) {
        CloseHandle(out_read);
        CloseHandle(out_write);
        return -1;
    }
    CloseHandle(in_write);

    STARTUPINFOA si;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in_read;
    si.hStdOutput = out_write;
    si.hStdError = out_write;

    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof(pi));
    BOOL ok =
        CreateProcessA(NULL, cmdline, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, cwd, &si, &pi);
    CloseHandle(in_read);
    CloseHandle(out_write);
    if (!ok) {
        CloseHandle(out_read);
        return -1;
    }
    CloseHandle(pi.hThread);

    DWORD limit_ms = (timeout_ms > 0) ? (DWORD)timeout_ms : 60000U;
    DWORD start_tick = GetTickCount();
    int timed_out = 0;
    size_t total = 0;
    char buf[4096];
    for (;;) {
        DWORD avail = 0;
        if (PeekNamedPipe(out_read, NULL, 0, NULL, &avail, NULL) && avail > 0) {
            DWORD n = 0;
            DWORD to_read = avail < sizeof(buf) ? avail : (DWORD)sizeof(buf);
            if (!ReadFile(out_read, buf, to_read, &n, NULL) || n == 0)
                break;
            append_capture(out, outcap, &total, buf, (size_t)n);
            continue;
        }
        DWORD wait = WaitForSingleObject(pi.hProcess, 50);
        if (wait == WAIT_OBJECT_0) {
            while (PeekNamedPipe(out_read, NULL, 0, NULL, &avail, NULL) && avail > 0) {
                DWORD n = 0;
                DWORD to_read = avail < sizeof(buf) ? avail : (DWORD)sizeof(buf);
                if (!ReadFile(out_read, buf, to_read, &n, NULL) || n == 0)
                    break;
                append_capture(out, outcap, &total, buf, (size_t)n);
            }
            break;
        }
        if ((DWORD)(GetTickCount() - start_tick) >= limit_ms) {
            timed_out = 1;
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 5000);
            break;
        }
    }
    out[total] = '\0';
    CloseHandle(out_read);

    if (timed_out) {
        CloseHandle(pi.hProcess);
        snprintf(out, outcap,
                 "git exceeded %lu ms and was terminated "
                 "(adjust with MATUM_GIT_TIMEOUT_MS)",
                 (unsigned long)limit_ms);
        return -1;
    }

    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    return (int)code;
}
