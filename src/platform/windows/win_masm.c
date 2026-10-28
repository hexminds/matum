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
    for (int i = 0; i < 10; i++) {
        if (DeleteFileA(path))
            return;
        if (GetLastError() == ERROR_FILE_NOT_FOUND)
            return;
        Sleep(20);
    }
}

static void join_path(char *out, size_t out_size, const char *dir, const char *name) {
    size_t len = strlen(dir);
    if (len > 0 && (dir[len - 1] == '\\' || dir[len - 1] == '/'))
        snprintf(out, out_size, "%s%s", dir, name);
    else
        snprintf(out, out_size, "%s\\%s", dir, name);
}

/* 把路径转成绝对路径，使批处理可在任意工作目录下运行 */
static void to_abs_path(const char *path, char *out, size_t out_size) {
    if (_fullpath(out, path, out_size) == NULL)
        snprintf(out, out_size, "%s", path);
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

/* 为本次编译在可写出 (输出可执行文件所在目录) 创建独立临时工作目录，
 * 避免把 MASM 中间文件写进源码目录 */
static int make_work_dir(const char *base_dir, char *out, size_t out_size) {
    char name[64];
    snprintf(name, sizeof(name), ".matum_masm_%d_%lu", _getpid(),
             (unsigned long)GetTickCount());
    join_path(out, out_size, base_dir, name);

    if (CreateDirectoryA(out, NULL))
        return 1;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

/* 删除临时工作目录内的所有文件，再删除目录本身。
 * 目录里除了我们的中间文件，还会有链接器临时文件以及 cmd 执行批处理时
 * 产生的脚本策略检测文件，这些文件可能被短暂占用，因此做有限次重试。
 * 注意：占位时间通常会长于本进程的生命周期（杀软实时扫描），所以这里只做
 * 尽力而为的清理，不可依赖它一定成功。 */
static void remove_work_dir(const char *dir) {
    for (int attempt = 0; attempt < 15; attempt++) {
        char pattern[PATH_BUF];
        join_path(pattern, sizeof(pattern), dir, "*");

        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pattern, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (strcmp(fd.cFileName, ".") == 0 ||
                    strcmp(fd.cFileName, "..") == 0)
                    continue;
                char fp[PATH_BUF];
                join_path(fp, sizeof(fp), dir, fd.cFileName);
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
    char asm_abs[PATH_BUF];
    char exe_abs[PATH_BUF];
    char exe_dir[PATH_BUF];
    char work_dir[PATH_BUF];
    char vcvars[PATH_BUF];
    char obj_file[PATH_BUF];
    char bat_file[PATH_BUF];
    char probe_file[PATH_BUF];
    char result_file[PATH_BUF];

    /* ml64/link 的中间文件全部放在输出可执行文件目录下的独立临时工作目录里，
     * 且所有路径先转成绝对路径，这样既不会污染源码目录，批处理也能在任意
     * 工作目录下运行 */
    to_abs_path(asm_file, asm_abs, sizeof(asm_abs));
    to_abs_path(exe_name, exe_abs, sizeof(exe_abs));
    path_dirname(exe_abs, exe_dir, sizeof(exe_dir));

    if (!make_work_dir(exe_dir, work_dir, sizeof(work_dir))) {
        fprintf(stderr,
                "error: cannot create temporary MASM working directory under '%s'\n",
                exe_dir);
        return 1;
    }

    join_path(obj_file, sizeof(obj_file), work_dir, "out.obj");
    join_path(bat_file, sizeof(bat_file), work_dir, "build.bat");
    join_path(probe_file, sizeof(probe_file), work_dir, "probe.bat");
    join_path(result_file, sizeof(result_file), work_dir, "vswhere.txt");

    if (!find_vcvars(probe_file, result_file, vcvars, sizeof(vcvars))) {
        fprintf(stderr,
                "error: cannot find Visual Studio vcvars64.bat; "
                "install the MSVC x64 toolchain or run from a VS developer prompt\n");
        remove_work_dir(work_dir);
        return 1;
    }

    if (!write_batch(bat_file, vcvars, obj_file, asm_abs, exe_abs)) {
        fprintf(stderr, "error: cannot write MASM build script '%s'\n", bat_file);
        remove_work_dir(work_dir);
        return 1;
    }

    char *old_tmp = _strdup(getenv("TMP") ? getenv("TMP") : "");
    char *old_temp = _strdup(getenv("TEMP") ? getenv("TEMP") : "");
    _putenv_s("TMP", work_dir);
    _putenv_s("TEMP", work_dir);
    _putenv_s("TMPDIR", work_dir);

    char cmd[PATH_BUF * 2];
    snprintf(cmd, sizeof(cmd), "call \"%s\"", bat_file);
    int ret = system(cmd);

    _putenv_s("TMP", old_tmp ? old_tmp : "");
    _putenv_s("TEMP", old_temp ? old_temp : "");
    free(old_tmp);
    free(old_temp);

    remove_work_dir(work_dir);

    return ret;
}

#endif /* _WIN32 */
