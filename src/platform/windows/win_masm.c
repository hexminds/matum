#include "win_masm.h"
#include "../../utils.h"

#ifdef _WIN32

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <process.h>
#include <io.h>
#include <windows.h>

#define PATH_BUF 1024

static int file_exists(const char *path) {
    return _access(path, 0) == 0;
}

static void delete_file_retry(const char *path) {
    for (int i = 0; i < 50; i++) {
        if (DeleteFileA(path))
            return;
        if (GetLastError() == ERROR_FILE_NOT_FOUND)
            return;
        Sleep(20);
    }
}

static void path_dirname(const char *path, char *out, size_t out_size) {
    const char *slash = strrchr(path, '\\');
    const char *slash2 = strrchr(path, '/');
    if (slash2 && (!slash || slash2 > slash))
        slash = slash2;

    if (slash) {
        size_t len = (size_t)(slash - path);
        if (len >= out_size)
            len = out_size - 1;
        memcpy(out, path, len);
        out[len] = '\0';
    } else {
        snprintf(out, out_size, ".");
    }
}

static void join_path(char *out, size_t out_size, const char *dir, const char *name) {
    size_t len = strlen(dir);
    if (len > 0 && (dir[len - 1] == '\\' || dir[len - 1] == '/'))
        snprintf(out, out_size, "%s%s", dir, name);
    else
        snprintf(out, out_size, "%s\\%s", dir, name);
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

static int find_vcvars(const char *probe_file, const char *result_file,
                       char *out, size_t out_size) {
    char path[PATH_BUF];

    const char *vcinstalldir = getenv("VCINSTALLDIR");
    if (vcinstalldir && *vcinstalldir) {
        join_path(path, sizeof(path), vcinstalldir, "Auxiliary\\Build\\vcvars64.bat");
        if (file_exists(path)) {
            snprintf(out, out_size, "%s", path);
            return 1;
        }
    }

    const char *vsinstalldir = getenv("VSINSTALLDIR");
    if (vsinstalldir && *vsinstalldir) {
        join_path(path, sizeof(path), vsinstalldir, "VC\\Auxiliary\\Build\\vcvars64.bat");
        if (file_exists(path)) {
            snprintf(out, out_size, "%s", path);
            return 1;
        }
    }

    const char *pf86 = getenv("ProgramFiles(x86)");
    char vswhere[PATH_BUF];
    if (pf86 && *pf86)
        join_path(vswhere, sizeof(vswhere), pf86,
                  "Microsoft Visual Studio\\Installer\\vswhere.exe");
    else
        snprintf(vswhere, sizeof(vswhere),
                 "C:\\Program Files (x86)\\Microsoft Visual Studio\\Installer\\vswhere.exe");

    if (!file_exists(vswhere))
        snprintf(vswhere, sizeof(vswhere), "vswhere.exe");

    FILE *pf = fopen(probe_file, "wb");
    if (!pf)
        return 0;
    fprintf(pf, "@echo off\r\n");
    fprintf(pf, "\"%s\" -latest -products * "
                "-requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 "
                "-find VC\\Auxiliary\\Build\\vcvars64.bat > \"%s\" 2>nul\r\n",
            vswhere, result_file);
    fclose(pf);

    char cmd[PATH_BUF * 2];
    snprintf(cmd, sizeof(cmd), "call \"%s\"", probe_file);
    int rc = system(cmd);
    delete_file_retry(probe_file);

    if (rc == 0) {
        char *content = read_file(result_file);
        if (content) {
            trim(content);
            if (*content && file_exists(content)) {
                snprintf(out, out_size, "%s", content);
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

static int write_batch(const char *bat_file, const char *vcvars,
                       const char *obj_file, const char *asm_file,
                       const char *exe_name) {
    FILE *f = fopen(bat_file, "wb");
    if (!f) return 0;

    fprintf(f, "@echo off\r\n");
    fprintf(f, "call \"%s\" >nul\r\n", vcvars);
    fprintf(f, "if errorlevel 1 exit /b 1\r\n");
    fprintf(f, "ml64 /nologo /c /Fo \"%s\" \"%s\"%s\r\n", obj_file, asm_file,
            g_verbose ? "" : " >nul");
    fprintf(f, "if errorlevel 1 exit /b 1\r\n");
    fprintf(f, "link /nologo /incremental:no /subsystem:console /out:\"%s\" \"%s\" "
               "kernel32.lib libcmt.lib libvcruntime.lib oldnames.lib%s\r\n",
            exe_name, obj_file, g_verbose ? "" : " >nul");

    fclose(f);
    return 1;
}

int masm_assemble_link(const char *asm_file, const char *exe_name) {
    char asm_dir[PATH_BUF];
    char base[PATH_BUF];
    char vcvars[PATH_BUF];
    char obj_file[PATH_BUF];
    char bat_file[PATH_BUF];
    char probe_file[PATH_BUF];
    char result_file[PATH_BUF];

    path_dirname(asm_file, asm_dir, sizeof(asm_dir));
    snprintf(base, sizeof(base), "%s\\.matum_masm_%d", asm_dir, _getpid());
    snprintf(obj_file, sizeof(obj_file), "%s.obj", base);
    snprintf(bat_file, sizeof(bat_file), "%s.bat", base);
    snprintf(probe_file, sizeof(probe_file), "%s_probe.bat", base);
    snprintf(result_file, sizeof(result_file), "%s_vswhere.txt", base);

    if (!find_vcvars(probe_file, result_file, vcvars, sizeof(vcvars))) {
        fprintf(stderr,
                "error: cannot find Visual Studio vcvars64.bat; "
                "install the MSVC x64 toolchain or run from a VS developer prompt\n");
        return 1;
    }

    if (!write_batch(bat_file, vcvars, obj_file, asm_file, exe_name)) {
        fprintf(stderr, "error: cannot write MASM build script '%s'\n", bat_file);
        return 1;
    }

    char *old_tmp = _strdup(getenv("TMP") ? getenv("TMP") : "");
    char *old_temp = _strdup(getenv("TEMP") ? getenv("TEMP") : "");
    _putenv_s("TMP", asm_dir);
    _putenv_s("TEMP", asm_dir);
    _putenv_s("TMPDIR", asm_dir);

    char cmd[PATH_BUF * 2];
    snprintf(cmd, sizeof(cmd), "call \"%s\"", bat_file);
    int ret = system(cmd);

    _putenv_s("TMP", old_tmp ? old_tmp : "");
    _putenv_s("TEMP", old_temp ? old_temp : "");
    free(old_tmp);
    free(old_temp);

    delete_file_retry(obj_file);
    delete_file_retry(bat_file);
    delete_file_retry(probe_file);
    delete_file_retry(result_file);

    return ret;
}

#endif /* _WIN32 */
