/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "win_masm.h"
#include "../../utils.h"

#ifdef _WIN32

#include <io.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

/* BUG-050 / TC-0150：与 main 的 MAIN_PATH_MAX / platform 的 PLAT_PATH_MAX（2048）对齐，
 * 路径拼接改检长诊断，禁止 snprintf 静默截断。 */
#define PATH_BUF 2048

static int g_debug_info = 0;

void masm_set_debug_info(int enabled) { g_debug_info = enabled ? 1 : 0; }

static int file_exists(const char *path) { return _access(path, 0) == 0; }

static void delete_file_retry(const char *path) {
    for (int i = 0; i < 10; i++) {
        if (DeleteFileA(path))
            return;
        if (GetLastError() == ERROR_FILE_NOT_FOUND)
            return;
        Sleep(20);
    }
}

/* 拼接 "<dir>\<name>"；放不下返回 0 且不写入（BUG-050 / TC-0150）。 */
static int join_path(char *out, size_t out_size, const char *dir, const char *name) {
    size_t dlen = strlen(dir);
    size_t nlen = strlen(name);
    int sep = !(dlen > 0 && (dir[dlen - 1] == '\\' || dir[dlen - 1] == '/'));
    size_t need = dlen + (size_t)sep + nlen + 1;
    if (need > out_size)
        return 0;
    memcpy(out, dir, dlen);
    if (sep)
        out[dlen] = '\\';
    memcpy(out + dlen + (size_t)sep, name, nlen + 1);
    return 1;
}

static void report_path_too_long(const char *what, size_t need, size_t cap) {
    fprintf(stderr, "error: %s is too long (%zu bytes, limit %zu bytes)\n", what, need, cap - 1);
}

/* 把路径转成绝对路径，使批处理可在任意工作目录下运行；放不下返回 0（不截断）。 */
static int to_abs_path(const char *path, char *out, size_t out_size) {
    if (_fullpath(out, path, out_size) != NULL)
        return 1;
    size_t len = strlen(path);
    if (len >= out_size)
        return 0;
    memcpy(out, path, len + 1);
    return 1;
}

static int path_dirname(const char *path, char *out, size_t out_size) {
    const char *slash = strrchr(path, '\\');
    const char *slash2 = strrchr(path, '/');
    if (slash2 && (!slash || slash2 > slash))
        slash = slash2;

    if (slash) {
        size_t len = (size_t)(slash - path);
        if (len >= out_size)
            return 0;
        memcpy(out, path, len);
        out[len] = '\0';
    } else {
        if (out_size < 2)
            return 0;
        out[0] = '.';
        out[1] = '\0';
    }
    return 1;
}

/* 为本次编译在可写出 (输出可执行文件所在目录) 创建独立临时工作目录，
 * 避免把 MASM 中间文件写进源码目录。返回 1 成功、0 创建失败、
 * -1 路径超限（已打印诊断）。(BUG-050 / TC-0150) */
static int make_work_dir(const char *base_dir, char *out, size_t out_size) {
    char name[64];
    snprintf(name, sizeof(name), ".matum_masm_%d_%lu", _getpid(), (unsigned long)GetTickCount());
    if (!join_path(out, out_size, base_dir, name)) {
        report_path_too_long("temporary MASM working directory path",
                             strlen(base_dir) + 1 + strlen(name), out_size);
        return -1;
    }

    if (CreateDirectoryA(out, NULL))
        return 1;
    return GetLastError() == ERROR_ALREADY_EXISTS ? 1 : 0;
}

/* 删除临时工作目录内的所有文件，再删除目录本身。
 * 目录里除了我们的中间文件，还会有链接器临时文件以及 cmd 执行批处理时
 * 产生的脚本策略检测文件，这些文件可能被短暂占用，因此做有限次重试。
 * 注意：占位时间通常会长于本进程的生命周期（杀软实时扫描），所以这里只做
 * 尽力而为的清理，不可依赖它一定成功。 */
static void remove_work_dir(const char *dir) {
    for (int attempt = 0; attempt < 15; attempt++) {
        char pattern[PATH_BUF];
        if (!join_path(pattern, sizeof(pattern), dir, "*"))
            return; /* 路径超限：放弃尽力清理 */

        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pattern, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0)
                    continue;
                char fp[PATH_BUF];
                if (!join_path(fp, sizeof(fp), dir, fd.cFileName))
                    continue;
                SetFileAttributesA(fp, FILE_ATTRIBUTE_NORMAL);
                DeleteFileA(fp);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }

        if (RemoveDirectoryA(dir))
            return;
        DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
            return;
        Sleep(30);
    }
}

static void trim(char *s) {
    char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p++;
    if (p != s)
        memmove(s, p, strlen(p) + 1);

    size_t len = strlen(s);
    while (len > 0) {
        char c = s[len - 1];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
            break;
        s[--len] = '\0';
    }
}

/* 在 PATH 里查找工具。有意不搜索当前目录：当前目录可能被写入同名可执行文件，
 * 那样就等于允许源码目录劫持链接步骤。 */
static int tool_on_path(const char *tool, char *out, size_t out_size) {
    const char *path = getenv("PATH");
    if (!path || !*path)
        return 0;

    const char *p = path;
    while (*p) {
        const char *sep = strchr(p, ';');
        size_t len = sep ? (size_t)(sep - p) : strlen(p);
        if (len > 0 && len < PATH_BUF) {
            char dir[PATH_BUF];
            char cand[PATH_BUF];
            memcpy(dir, p, len);
            dir[len] = '\0';
            /* PATH 里的条目偶尔带引号 */
            if (len >= 2 && dir[0] == '"' && dir[len - 1] == '"') {
                memmove(dir, dir + 1, len - 2);
                dir[len - 2] = '\0';
            }
            if (join_path(cand, sizeof(cand), dir, tool) && file_exists(cand)) {
                if (strlen(cand) >= out_size)
                    return 0;
                memcpy(out, cand, strlen(cand) + 1);
                return 1;
            }
        }
        if (!sep)
            break;
        p = sep + 1;
    }
    return 0;
}

#define MASM_DEFAULT_TIMEOUT_MS 60000UL
#define VSWHERE_TIMEOUT_MS 20000UL

/* 外部工具的超时上限。挂住的构建步骤会静默拖死整条测试链（BUG-009），
 * 因此一律有界等待；需要放宽时设 MATUM_MASM_TIMEOUT_MS。 */
static unsigned long masm_timeout_ms(void) {
    const char *env = getenv("MATUM_MASM_TIMEOUT_MS");
    if (env && *env) {
        long v = strtol(env, NULL, 10);
        if (v > 0)
            return (unsigned long)v;
    }
    return MASM_DEFAULT_TIMEOUT_MS;
}

/* 带超时运行命令行。返回子进程退出码；超时或无法启动时返回 -1，
 * 超时另把 *timed_out 置 1。 */
static int run_with_timeout(const char *command, unsigned long timeout_ms, int *timed_out) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;

    if (timed_out)
        *timed_out = 0;

    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    char *cmdline = _strdup(command);
    if (!cmdline)
        return -1;

    BOOL ok = CreateProcessA(NULL, cmdline, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi);
    free(cmdline);
    if (!ok)
        return -1;

    DWORD wait = WaitForSingleObject(pi.hProcess, (DWORD)timeout_ms);
    int rc;
    if (wait == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 5000);
        if (timed_out)
            *timed_out = 1;
        rc = -1;
    } else if (wait == WAIT_FAILED) {
        rc = -1;
    } else {
        DWORD code = 1;
        if (!GetExitCodeProcess(pi.hProcess, &code))
            code = 1;
        rc = (int)code;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return rc;
}

static int find_vcvars(const char *probe_file, const char *result_file, char *out,
                       size_t out_size) {
    char path[PATH_BUF];

    const char *vcinstalldir = getenv("VCINSTALLDIR");
    if (vcinstalldir && *vcinstalldir &&
        join_path(path, sizeof(path), vcinstalldir, "Auxiliary\\Build\\vcvars64.bat") &&
        file_exists(path)) {
        if (strlen(path) >= out_size)
            return 0;
        memcpy(out, path, strlen(path) + 1);
        return 1;
    }

    const char *vsinstalldir = getenv("VSINSTALLDIR");
    if (vsinstalldir && *vsinstalldir &&
        join_path(path, sizeof(path), vsinstalldir, "VC\\Auxiliary\\Build\\vcvars64.bat") &&
        file_exists(path)) {
        if (strlen(path) >= out_size)
            return 0;
        memcpy(out, path, strlen(path) + 1);
        return 1;
    }

    const char *pf86 = getenv("ProgramFiles(x86)");
    char vswhere[PATH_BUF];
    int have_vswhere = 0;
    if (pf86 && *pf86)
        have_vswhere = join_path(vswhere, sizeof(vswhere), pf86,
                                 "Microsoft Visual Studio\\Installer\\vswhere.exe");
    if (!have_vswhere)
        snprintf(vswhere, sizeof(vswhere),
                 "C:\\Program Files (x86)\\Microsoft Visual Studio\\Installer\\vswhere.exe");

    if (!file_exists(vswhere))
        snprintf(vswhere, sizeof(vswhere), "vswhere.exe");

    FILE *pf = fopen(probe_file, "wb");
    if (!pf)
        return 0;
    fprintf(pf, "@echo off\r\n");
    fprintf(pf,
            "\"%s\" -latest -products * "
            "-requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 "
            "-find VC\\Auxiliary\\Build\\vcvars64.bat > \"%s\" 2>nul\r\n",
            vswhere, result_file);
    fclose(pf);

    /* call 是 cmd 内置命令，CreateProcess 不会像 system() 那样自动套一层 cmd */
    char cmd[PATH_BUF * 2];
    int cn = snprintf(cmd, sizeof(cmd), "cmd.exe /c call \"%s\"", probe_file);
    if (cn < 0 || (size_t)cn >= sizeof(cmd)) {
        delete_file_retry(probe_file);
        return 0;
    }
    int rc = run_with_timeout(cmd, VSWHERE_TIMEOUT_MS, NULL);
    delete_file_retry(probe_file);

    if (rc == 0) {
        char *content = read_file(result_file);
        if (content) {
            trim(content);
            size_t clen = strlen(content);
            if (*content && clen < out_size && file_exists(content)) {
                memcpy(out, content, clen + 1);
                free(content);
                delete_file_retry(result_file);
                return 1;
            }
            free(content);
        }
    }
    delete_file_retry(result_file);
    return 0;
}

static int find_tatum_tool(const char *env_name, const char *exe_name, const char *sibling_hint,
                           char *out, size_t out_size) {
    const char *env = getenv(env_name);
    if (env && *env && file_exists(env)) {
        size_t elen = strlen(env);
        if (elen >= out_size)
            return 0;
        memcpy(out, env, elen + 1);
        return 1;
    }
    if (sibling_hint && *sibling_hint) {
        char dir[PATH_BUF];
        if (path_dirname(sibling_hint, dir, sizeof(dir)) &&
            join_path(out, out_size, dir, exe_name) && file_exists(out))
            return 1;
    }
    /* 优先级：ENV > sibling > PATH > 相对可执行文件目录推导 > 相对 cwd 开发目录 */
    if (tool_on_path(exe_name, out, out_size))
        return 1;
    const char *rel_dirs[] = {"..\\tatum\\build\\release\\bin",
                              "..\\tatum\\build\\debug\\bin",
                              "..\\tatum\\build\\bin",
                              "..\\tatum\\build-release\\bin",
                              "..\\tatum\\build-release\\bin\\Release",
                              "..\\tatum\\build\\bin\\Release",
                              "..\\..\\tatum\\build\\release\\bin",
                              "..\\..\\tatum\\build\\debug\\bin",
                              "..\\..\\tatum\\build\\bin",
                              "..\\..\\tatum\\build-release\\bin",
                              "..\\..\\tatum\\build-release\\bin\\Release"};
    /* 基于 matumc.exe 自身所在目录向上推导（脱离 cwd 限制，切到 _test_tmp 也能找到 tatum） */
    char self_path[PATH_BUF];
    DWORD self_len = GetModuleFileNameA(NULL, self_path, PATH_BUF);
    if (self_len > 0 && self_len < PATH_BUF) {
        char base[PATH_BUF];
        if (path_dirname(self_path, base, sizeof(base))) {
            const char *exe_rel_dirs[] = {
                "..\\..\\tatum\\build\\release\\bin",     "..\\..\\tatum\\build\\debug\\bin",
                "..\\..\\..\\tatum\\build\\release\\bin", "..\\..\\..\\tatum\\build\\debug\\bin",
                "..\\tatum\\build\\release\\bin",         "..\\tatum\\build\\debug\\bin"};
            for (int i = 0; i < (int)(sizeof(exe_rel_dirs) / sizeof(exe_rel_dirs[0])); i++) {
                char dir_cand[PATH_BUF];
                char cand[PATH_BUF];
                if (!join_path(dir_cand, sizeof(dir_cand), base, exe_rel_dirs[i]))
                    continue;
                if (!join_path(cand, sizeof(cand), dir_cand, exe_name))
                    continue;
                if (file_exists(cand) && to_abs_path(cand, out, out_size))
                    return 1;
            }
        }
    }
    for (int i = 0; i < (int)(sizeof(rel_dirs) / sizeof(rel_dirs[0])); i++) {
        char cand[PATH_BUF];
        if (!join_path(cand, sizeof(cand), rel_dirs[i], exe_name))
            continue;
        if (file_exists(cand)) {
            if (!to_abs_path(cand, out, out_size))
                continue;
            return 1;
        }
    }
    return 0;
}

static int write_tatum_batch_many(const char *bat_file, const char *tatum_exe,
                                  const char *tatum_link_exe, const char *const *obj_files,
                                  const char *const *asm_files, int count, const char *exe_name) {
    FILE *f = fopen(bat_file, "wb");
    if (!f)
        return 0;

    fprintf(f, "@echo off\r\n");
    for (int i = 0; i < count; i++) {
        fprintf(f, "\"%s\" --syntax=masm -f win64%s -o \"%s\" \"%s\"%s\r\n", tatum_exe,
                g_debug_info ? " -g" : "", obj_files[i], asm_files[i], g_verbose ? "" : " >nul");
        fprintf(f, "if errorlevel 1 exit /b 1\r\n");
    }
    fprintf(f,
            "\"%s\"%s --image-base 0x400000 -e matum_start --subsystem console "
            "-o \"%s\"",
            tatum_link_exe, g_debug_info ? " -g" : "", exe_name);
    for (int i = 0; i < count; i++)
        fprintf(f, " \"%s\"", obj_files[i]);
    const char *lib_env = getenv("LIB");
    if (lib_env && *lib_env) {
        char *copy = _strdup(lib_env);
        if (copy) {
            char *p = copy;
            while (p && *p) {
                char *semi = strchr(p, ';');
                if (semi)
                    *semi = '\0';
                if (*p)
                    fprintf(f, " -L \"%s\"", p);
                p = semi ? (semi + 1) : NULL;
            }
            free(copy);
        }
    }
    fprintf(f, " -l kernel32%s\r\n", g_verbose ? "" : " >nul");
    fclose(f);
    return 1;
}

static int write_batch_many(const char *bat_file, const char *vcvars, const char *const *obj_files,
                            const char *const *asm_files, int count, const char *exe_name) {
    FILE *f = fopen(bat_file, "wb");
    if (!f)
        return 0;

    fprintf(f, "@echo off\r\n");
    /* vcvars 为空表示调用方已经在开发者环境里（PATH 有 ml64/link、LIB 已设），
     * 此时不必再跑一次 vcvars64.bat——那一步在本环境可能长时间不返回（BUG-009） */
    if (vcvars && *vcvars) {
        fprintf(f, "call \"%s\" >nul\r\n", vcvars);
        fprintf(f, "if errorlevel 1 exit /b 1\r\n");
    }
    for (int i = 0; i < count; i++) {
        fprintf(f, "ml64 /nologo /c /Fo \"%s\" \"%s\"%s\r\n", obj_files[i], asm_files[i],
                g_verbose ? "" : " >nul");
        fprintf(f, "if errorlevel 1 exit /b 1\r\n");
    }
    fprintf(f,
            "link /nologo /nodefaultlib /entry:matum_start /incremental:no "
            "/subsystem:console /out:\"%s\"",
            exe_name);
    for (int i = 0; i < count; i++)
        fprintf(f, " \"%s\"", obj_files[i]);
    fprintf(f, " kernel32.lib%s\r\n", g_verbose ? "" : " >nul");

    fclose(f);
    return 1;
}

int masm_assemble_link(const char *asm_file, const char *exe_name) {
    return masm_assemble_link_many(&asm_file, 1, exe_name);
}

/* 在已建好的 work_dir 内把 asm_abs[0..asm_count) 逐个汇编成 work_dir\mod_<i>.obj
 * 并链接成 exe_abs（入参均已是绝对路径）。返回子进程退出码（非 0 即失败）；
 * 不清理 work_dir，由调用方统一 remove_work_dir。 */
static int run_assemble_link(const char *const *asm_abs, int asm_count, const char *work_dir,
                             const char *exe_abs) {
    char vcvars[PATH_BUF];
    char bat_file[PATH_BUF];
    char probe_file[PATH_BUF];
    char result_file[PATH_BUF];
    char ml64_path[PATH_BUF];
    char link_path[PATH_BUF];

    char **obj_files = (char **)calloc((size_t)asm_count, sizeof(char *));
    if (!obj_files)
        return 1;
    int ret = 1;

    for (int i = 0; i < asm_count; i++) {
        obj_files[i] = (char *)malloc(PATH_BUF);
        if (!obj_files[i])
            goto done;
        char obj_name[64];
        snprintf(obj_name, sizeof(obj_name), "mod_%d.obj", i);
        if (!join_path(obj_files[i], PATH_BUF, work_dir, obj_name)) {
            report_path_too_long("object file path", strlen(work_dir) + 1 + strlen(obj_name),
                                 PATH_BUF);
            goto done;
        }
    }

    if (!join_path(bat_file, sizeof(bat_file), work_dir, "build.bat")) {
        report_path_too_long("MASM build script path", strlen(work_dir) + 1 + 9, sizeof(bat_file));
        goto done;
    }
    if (!join_path(probe_file, sizeof(probe_file), work_dir, "probe.bat")) {
        report_path_too_long("MASM probe script path", strlen(work_dir) + 1 + 9,
                             sizeof(probe_file));
        goto done;
    }
    if (!join_path(result_file, sizeof(result_file), work_dir, "vswhere.txt")) {
        report_path_too_long("MASM probe result path", strlen(work_dir) + 1 + 11,
                             sizeof(result_file));
        goto done;
    }

    const char *tc = getenv("MATUM_TOOLCHAIN");
    int script_ok = 0;
    if (!(tc && _stricmp(tc, "msvc") == 0)) {
        char tatum_exe[PATH_BUF];
        char tatum_link_exe[PATH_BUF];
        if (!find_tatum_tool("MATUM_TATUM", "tatum.exe", NULL, tatum_exe, sizeof(tatum_exe))) {
            fprintf(stderr, "error: tatum.exe not found (set MATUM_TATUM or add to PATH)\n");
        } else if (!find_tatum_tool("MATUM_TATUM_LINK", "tatum-link.exe", tatum_exe, tatum_link_exe,
                                    sizeof(tatum_link_exe))) {
            fprintf(stderr,
                    "error: tatum-link.exe not found (set MATUM_TATUM_LINK or add to PATH)\n");
        } else {
            if (g_verbose)
                fprintf(stderr, "asm: using tatum (%s) + tatum-link (%s)\n", tatum_exe,
                        tatum_link_exe);
            script_ok =
                write_tatum_batch_many(bat_file, tatum_exe, tatum_link_exe,
                                       (const char *const *)obj_files, asm_abs, asm_count, exe_abs);
            if (!script_ok)
                fprintf(stderr, "error: cannot write tatum build script '%s'\n", bat_file);
        }
    } else {
        const char *lib_env = getenv("LIB");
        vcvars[0] = '\0';

        int have_vc_tools = tool_on_path("ml64.exe", ml64_path, sizeof(ml64_path)) &&
                            tool_on_path("link.exe", link_path, sizeof(link_path)) && lib_env &&
                            *lib_env;

        if (have_vc_tools) {
            if (g_verbose)
                fprintf(stderr, "asm: ml64/link found in PATH, skipping vcvars64.bat\n");
            script_ok = 1;
        } else if (!find_vcvars(probe_file, result_file, vcvars, sizeof(vcvars))) {
            fprintf(stderr, "error: cannot find Visual Studio vcvars64.bat; "
                            "install the MSVC x64 toolchain or run from a VS developer prompt\n");
        } else {
            script_ok = 1;
        }
        if (script_ok) {
            script_ok = write_batch_many(bat_file, vcvars, (const char *const *)obj_files, asm_abs,
                                         asm_count, exe_abs);
            if (!script_ok)
                fprintf(stderr, "error: cannot write MASM build script '%s'\n", bat_file);
        }
    }

    if (!script_ok)
        goto done;

    char cmd[PATH_BUF * 2];
    int cn = snprintf(cmd, sizeof(cmd), "cmd.exe /c call \"%s\"", bat_file);
    if (cn < 0 || (size_t)cn >= sizeof(cmd)) {
        report_path_too_long("MASM command line", strlen(bat_file) + 18, sizeof(cmd));
        goto done;
    }

    char *old_tmp = _strdup(getenv("TMP") ? getenv("TMP") : "");
    char *old_temp = _strdup(getenv("TEMP") ? getenv("TEMP") : "");
    _putenv_s("TMP", work_dir);
    _putenv_s("TEMP", work_dir);
    _putenv_s("TMPDIR", work_dir);

    unsigned long timeout = masm_timeout_ms();
    int timed_out = 0;
    ret = run_with_timeout(cmd, timeout, &timed_out);

    if (timed_out)
        fprintf(stderr,
                "error: ml64/link exceeded %lu ms and was terminated "
                "(adjust with MATUM_MASM_TIMEOUT_MS)\n",
                timeout);

    _putenv_s("TMP", old_tmp ? old_tmp : "");
    _putenv_s("TEMP", old_temp ? old_temp : "");
    free(old_tmp);
    free(old_temp);

done:
    for (int i = 0; i < asm_count; i++)
        free(obj_files[i]);
    free(obj_files);
    return ret;
}

int masm_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name) {
    if (!asm_files || asm_count <= 0)
        return 1;

    char exe_abs[PATH_BUF];
    char exe_dir[PATH_BUF];
    char work_dir[PATH_BUF];

    /* ml64/link 的中间文件全部放在输出可执行文件目录下的独立临时工作目录里，
     * 且所有路径先转成绝对路径，这样既不会污染源码目录，批处理也能在任意
     * 工作目录下运行 */
    if (!to_abs_path(exe_name, exe_abs, sizeof(exe_abs))) {
        report_path_too_long("output file path", strlen(exe_name), sizeof(exe_abs));
        return 1;
    }
    if (!path_dirname(exe_abs, exe_dir, sizeof(exe_dir))) {
        report_path_too_long("output directory path", strlen(exe_abs), sizeof(exe_dir));
        return 1;
    }

    int mk = make_work_dir(exe_dir, work_dir, sizeof(work_dir));
    if (mk < 0)
        return 1;
    if (mk == 0) {
        fprintf(stderr, "error: cannot create temporary MASM working directory under '%s'\n",
                exe_dir);
        return 1;
    }

    char **asm_abs = (char **)calloc((size_t)asm_count, sizeof(char *));
    if (!asm_abs) {
        remove_work_dir(work_dir);
        return 1;
    }
    int ret = 1;
    for (int i = 0; i < asm_count; i++) {
        asm_abs[i] = (char *)malloc(PATH_BUF);
        if (!asm_abs[i])
            goto done;
        if (!to_abs_path(asm_files[i], asm_abs[i], PATH_BUF)) {
            report_path_too_long("assembly file path", strlen(asm_files[i]), PATH_BUF);
            goto done;
        }
    }
    ret = run_assemble_link((const char *const *)asm_abs, asm_count, work_dir, exe_abs);

done:
    for (int i = 0; i < asm_count; i++)
        free(asm_abs[i]);
    free(asm_abs);
    remove_work_dir(work_dir);
    return ret;
}

static int ends_with_ci(const char *s, const char *suffix) {
    size_t slen = strlen(s);
    size_t xlen = strlen(suffix);
    if (slen < xlen)
        return 0;
    return _stricmp(s + slen - xlen, suffix) == 0;
}

int masm_assemble_freestanding(const char *asm_file, const char *out_file) {
    if (!asm_file || !out_file)
        return 1;

    char tatum_exe[PATH_BUF];
    if (!find_tatum_tool("MATUM_TATUM", "tatum.exe", NULL, tatum_exe, sizeof(tatum_exe))) {
        fprintf(stderr, "error: tatum.exe not found (set MATUM_TATUM or add to PATH)\n");
        return 1;
    }

    char asm_abs[PATH_BUF];
    char out_abs[PATH_BUF];
    if (!to_abs_path(asm_file, asm_abs, sizeof(asm_abs))) {
        report_path_too_long("assembly file path", strlen(asm_file), sizeof(asm_abs));
        return 1;
    }
    if (!to_abs_path(out_file, out_abs, sizeof(out_abs))) {
        report_path_too_long("output file path", strlen(out_file), sizeof(out_abs));
        return 1;
    }

    const char *fmt = "win64";
    if (ends_with_ci(out_abs, ".bin"))
        fmt = "bin";
    else if (ends_with_ci(out_abs, ".o"))
        fmt = "elf64";

    if (g_verbose)
        fprintf(stderr, "asm: freestanding tatum (%s) -f %s -> %s\n", tatum_exe, fmt, out_abs);

    char cmd[PATH_BUF * 3];
    int cn = snprintf(cmd, sizeof(cmd), "\"%s\" --syntax=masm -f %s%s -o \"%s\" \"%s\"", tatum_exe,
                      fmt, g_debug_info ? " -g" : "", out_abs, asm_abs);
    if (cn < 0 || (size_t)cn >= sizeof(cmd)) {
        report_path_too_long("tatum command line", cn < 0 ? 0 : (size_t)cn, sizeof(cmd));
        return 1;
    }

    unsigned long timeout = masm_timeout_ms();
    int timed_out = 0;
    int ret = run_with_timeout(cmd, timeout, &timed_out);
    if (timed_out) {
        fprintf(stderr,
                "error: tatum exceeded %lu ms and was terminated "
                "(adjust with MATUM_MASM_TIMEOUT_MS)\n",
                timeout);
        return 1;
    }
    return ret;
}

/* 把汇编文本写成工作目录内的文件（文本模式，与驱动 write_file 写出的字节一致）。 */
static int write_asm_text(const char *path, const char *asm_code, size_t asm_len) {
    FILE *f = fopen(path, "w");
    if (!f)
        return 0;
    size_t n = asm_len ? fwrite(asm_code, 1, asm_len, f) : 0;
    int ok = (n == asm_len);
    if (fclose(f) != 0)
        ok = 0;
    return ok;
}

/* ADR-0052 / TC-0174：从内存中的汇编文本构建目标（EXE / OBJ / OBJ_WIN64 / KEX）。
 * 汇编文本写进输出文件目录下的临时工作目录并在所有退出路径清理（含失败）。 */
int masm_build_from_asm(const char *asm_code, size_t asm_len, PlatformBuildKind kind,
                        const char *out_path) {
    if (!asm_code || !out_path || !*out_path)
        return 1;

    char out_abs[PATH_BUF];
    char out_dir[PATH_BUF];
    char work_dir[PATH_BUF];
    if (!to_abs_path(out_path, out_abs, sizeof(out_abs))) {
        report_path_too_long("output file path", strlen(out_path), sizeof(out_abs));
        return 1;
    }
    if (!path_dirname(out_abs, out_dir, sizeof(out_dir))) {
        report_path_too_long("output directory path", strlen(out_abs), sizeof(out_dir));
        return 1;
    }

    int mk = make_work_dir(out_dir, work_dir, sizeof(work_dir));
    if (mk < 0)
        return 1;
    if (mk == 0) {
        fprintf(stderr, "error: cannot create temporary MASM working directory under '%s'\n",
                out_dir);
        return 1;
    }

    int ret = 1;
    char asm_path[PATH_BUF];
    if (!join_path(asm_path, sizeof(asm_path), work_dir, "unit_0.asm")) {
        report_path_too_long("assembly file path", strlen(work_dir) + 1 + 11, sizeof(asm_path));
    } else if (!write_asm_text(asm_path, asm_code, asm_len)) {
        fprintf(stderr, "error: failed to write intermediate assembly file '%s'\n", asm_path);
    } else if (kind == PLAT_BUILD_OBJ) {
        ret = masm_assemble_freestanding(asm_path, out_abs);
    } else if (kind == PLAT_BUILD_OBJ_WIN64) {
        ret = masm_assemble_win64_tatum(asm_path, out_abs);
    } else if (kind == PLAT_BUILD_KEX) {
        char obj_path[PATH_BUF];
        if (!join_path(obj_path, sizeof(obj_path), work_dir, "unit_0.obj")) {
            report_path_too_long("object file path", strlen(work_dir) + 1 + 10, sizeof(obj_path));
        } else if (masm_assemble_win64_tatum(asm_path, obj_path) == 0) {
            ret = masm_link_static_kex(obj_path, out_abs);
        }
    } else if (kind == PLAT_BUILD_UEFI) {
        char obj_path[PATH_BUF];
        if (!join_path(obj_path, sizeof(obj_path), work_dir, "unit_0.obj")) {
            report_path_too_long("object file path", strlen(work_dir) + 1 + 10, sizeof(obj_path));
        } else if (masm_assemble_win64_tatum(asm_path, obj_path) == 0) {
            ret = masm_link_uefi(obj_path, "EfiMain", out_abs);
        }
    } else if (kind == PLAT_BUILD_EXE) {
        const char *files[1] = {asm_path};
        ret = run_assemble_link((const char *const *)files, 1, work_dir, out_abs);
    }
    remove_work_dir(work_dir);
    return ret;
}

#endif /* _WIN32 */

int masm_assemble_win64_tatum(const char *asm_file, const char *out_file) {
    char tool[PATH_BUF], asm_abs[PATH_BUF], out_abs[PATH_BUF], cmd[PATH_BUF * 3];
    if (!asm_file || !out_file)
        return 1;
    if (!find_tatum_tool("MATUM_TATUM", "tatum.exe", NULL, tool, sizeof(tool))) {
        fprintf(stderr, "error: tatum.exe not found (set MATUM_TATUM or add to PATH)\n");
        return 1;
    }
    if (!to_abs_path(asm_file, asm_abs, sizeof(asm_abs))) {
        report_path_too_long("assembly file path", strlen(asm_file), sizeof(asm_abs));
        return 1;
    }
    if (!to_abs_path(out_file, out_abs, sizeof(out_abs))) {
        report_path_too_long("output file path", strlen(out_file), sizeof(out_abs));
        return 1;
    }
    int cn = snprintf(cmd, sizeof(cmd), "\"%s\" --syntax=tatum -f win64%s -o \"%s\" \"%s\"", tool,
                      g_debug_info ? " -g" : "", out_abs, asm_abs);
    if (cn < 0 || (size_t)cn >= sizeof(cmd)) {
        report_path_too_long("tatum command line", cn < 0 ? 0 : (size_t)cn, sizeof(cmd));
        return 1;
    }
    int timed_out = 0;
    int ret = run_with_timeout(cmd, masm_timeout_ms(), &timed_out);
    if (timed_out)
        fprintf(stderr, "error: tatum assembly timed out\n");
    return timed_out ? 1 : ret;
}

int masm_link_static_kex(const char *obj_file, const char *out_file) {
    char tool[PATH_BUF], obj_abs[PATH_BUF], out_abs[PATH_BUF], cmd[PATH_BUF * 3];
    if (!find_tatum_tool("MATUM_TATUM_LINK", "tatum-link.exe", NULL, tool, sizeof(tool))) {
        fprintf(stderr, "error: tatum-link.exe not found (set MATUM_TATUM_LINK or add to PATH)\n");
        return 1;
    }
    if (!to_abs_path(obj_file, obj_abs, sizeof(obj_abs))) {
        report_path_too_long("object file path", strlen(obj_file), sizeof(obj_abs));
        return 1;
    }
    if (!to_abs_path(out_file, out_abs, sizeof(out_abs))) {
        report_path_too_long("output file path", strlen(out_file), sizeof(out_abs));
        return 1;
    }
    int cn = snprintf(cmd, sizeof(cmd),
                      "\"%s\" --target=kex --image-base=0x8000000000 -e _start "
                      "-o \"%s\" \"%s\"",
                      tool, out_abs, obj_abs);
    if (cn < 0 || (size_t)cn >= sizeof(cmd)) {
        report_path_too_long("tatum-link command line", cn < 0 ? 0 : (size_t)cn, sizeof(cmd));
        return 1;
    }
    int timed_out = 0;
    int ret = run_with_timeout(cmd, masm_timeout_ms(), &timed_out);
    if (timed_out)
        fprintf(stderr, "error: Tatum KEX link timed out\n");
    return timed_out ? 1 : ret;
}

int masm_link_uefi(const char *obj_file, const char *entry_symbol, const char *out_file) {
    char tool[PATH_BUF], obj_abs[PATH_BUF], out_abs[PATH_BUF], cmd[PATH_BUF * 3];
    const char *entry = (entry_symbol && *entry_symbol) ? entry_symbol : "EfiMain";
    if (!find_tatum_tool("MATUM_TATUM_LINK", "tatum-link.exe", NULL, tool, sizeof(tool))) {
        fprintf(stderr, "error: tatum-link.exe not found (set MATUM_TATUM_LINK or add to PATH)\n");
        return 1;
    }
    if (!to_abs_path(obj_file, obj_abs, sizeof(obj_abs))) {
        report_path_too_long("object file path", strlen(obj_file), sizeof(obj_abs));
        return 1;
    }
    if (!to_abs_path(out_file, out_abs, sizeof(out_abs))) {
        report_path_too_long("output file path", strlen(out_file), sizeof(out_abs));
        return 1;
    }
    int cn = snprintf(cmd, sizeof(cmd),
                      "\"%s\" --subsystem efi_application --reloc -e %s -o \"%s\" \"%s\"", tool,
                      entry, out_abs, obj_abs);
    if (cn < 0 || (size_t)cn >= sizeof(cmd)) {
        report_path_too_long("tatum-link command line", cn < 0 ? 0 : (size_t)cn, sizeof(cmd));
        return 1;
    }
    int timed_out = 0;
    int ret = run_with_timeout(cmd, masm_timeout_ms(), &timed_out);
    if (timed_out)
        fprintf(stderr, "error: Tatum UEFI link timed out\n");
    return timed_out ? 1 : ret;
}
