/* fetch.c — ADR-0020 D1/D2/D3/D4 依赖获取编排（TC-0034 / TC-0035 / TC-0036）
 *
 * 本文件做四件事：
 *   1. 把清单里每条依赖的 spec 解析成「源码在哪」；
 *   2. `path:` 分支按 D1 原地引用（不复制），复算源树摘要（ADR-0019 D3 口径）；
 *   3. `registry:` 分支按 D1 在本地镜像 `<root>/<id>/<ver>/` 找到源码树，按 D2 复制进
 *      项目内 `.matum/deps/<key>/`（D4 走 `tmp-<pid>` → `rename` 原子落盘），命中已有
 *      缓存时幂等输出 `cached=`，并按 D3 复算摘要与锁比对；
 *   4. `git:` 分支按 ADR-0020 冻结规则调用外部 git.exe（`git clone` 不浅克隆、不执行
 *      脚本，`rev-parse` 解析 40 位 commit，`checkout` 落工作树），走同一套 `tmp-<pid>`
 *      → `rename` 原子落盘与幂等命中判定。
 *
 * 不做的事（ADR-0020 D7）：写锁、版本求解、依赖树递归。
 * 外部 git 调用只接受 `https://`（由 depspec 校验），并清空 core 干扰配置。 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include "fetch.h"
#include "checksum.h"
#include "depspec.h"
#include "sha256.h"
#include "utils.h"

#ifdef _WIN32
#include <process.h>
/* WinAPI 的 LockFile 与 lockfile.h 里的 LockFile 类型名冲突；本文件只用
 * FindFirstFile/GetFileAttributes 等目录遍历 API，用不上锁文件 API，故在引入
 * windows.h 前把该符号改名，避免 C2365 重定义。 */
#define LockFile LockFile_winapi
#include <windows.h>
#undef LockFile
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#define FETCH_PATH_MAX 2048
#define FETCH_KEY_MAX 1024

/* 清单文件所在目录；无目录部分时返回 "."。 */
static void manifest_dir(const char *manifest_path, char *out, size_t cap) {
    snprintf(out, cap, "%s", manifest_path);
    char *slash = strrchr(out, '\\');
    char *slash2 = strrchr(out, '/');
    if (slash2 && (!slash || slash2 > slash))
        slash = slash2;
    if (slash) {
        *slash = '\0';
        if (out[0] == '\0')
            snprintf(out, cap, ".");
    } else {
        snprintf(out, cap, ".");
    }
}

static int join_path(char *out, size_t cap, const char *dir, const char *rel) {
    int n = snprintf(out, cap, "%s/%s", dir, rel);
    return n > 0 && (size_t)n < cap;
}

/* 在锁里按 source 找条目，返回下标或 -1。
 * path: 依赖的 source 在锁里是原形（local:<rel>）；registry: 是 `registry:<id>`。 */
static int lock_find(const LockFile *lf, const char *key) {
    for (int i = 0; i < lf->count; i++) {
        if (strcmp(lf->packages[i].source, key) == 0)
            return i;
    }
    return -1;
}

static int fetch_pid(void) {
#ifdef _WIN32
    return (int)_getpid();
#else
    return (int)getpid();
#endif
}

static void fetch_sleep_ms(int ms) {
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
#endif
}

/* 0 = 不存在；1 = 目录；2 = 存在但不是目录。与 checksum.c 同源平台判定，
 * 供 fetch 区分「不存在」与「不是目录」两条诊断。 */
static int path_kind(const char *path) {
    if (!path || !*path)
        return 0;
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES)
        return 0;
    return (attr & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 2;
#else
    struct stat st;
    if (stat(path, &st) != 0)
        return 0;
    return S_ISDIR(st.st_mode) ? 1 : 2;
#endif
}

static int mkdir_one(const char *path) {
#ifdef _WIN32
    /* 用 Win32 CreateDirectoryA 而非 CRT _mkdir：后者不接受 forward slash
     * 路径分隔符，而本文件生成的路径混用 `\`（Windows 基路径）与 `/`
     * （join_path / deps_root 拼接），CreateDirectoryA 两者皆可。 */
    return CreateDirectoryA(path, NULL) != 0;
#else
    return mkdir(path, 0755) == 0;
#endif
}

/* 逐级创建目录（父级缺失时一并创建）。返回 1 成功 / 0 失败。 */
static int mkdir_p(const char *path) {
    char tmp[FETCH_PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    char *p = tmp;
#ifdef _WIN32
    /* 跳过驱动器盘符（如 "C:" / "C:\"）：裸盘符不是可创建目录，且
     * GetFileAttributesA("C:") 解析到驱动器当前目录，结果不可靠。 */
    if (tmp[0] && tmp[1] == ':') {
        p += 2;
        if (*p == '/' || *p == '\\')
            p++;
    }
#endif
    for (; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char saved = *p;
            *p = '\0';
            if (tmp[0] != '\0') {
                int kind = path_kind(tmp);
                if (kind == 0) {
                    if (!mkdir_one(tmp))
                        return 0;
                } else if (kind != 1) {
                    return 0;
                }
            }
            *p = saved;
        }
    }
    int kind = path_kind(tmp);
    if (kind == 0) {
        if (!mkdir_one(tmp))
            return 0;
    } else if (kind != 1) {
        return 0;
    }
    return 1;
}

static int copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in)
        return 0;
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return 0;
    }
    char buf[8192];
    size_t n;
    int ok = 1;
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

/* 递归把 src_dir 的内容平铺复制进 dst_dir（不含外层目录名）。
 * 跳过 "." / ".."、以 '.' 开头的路径段、重解析点/符号链接（复制阶段不做特殊诊断，
 * 符号链接由摘要阶段拦住——与 checksum.c 口径一致）。返回 1 成功 / 0 失败。 */
static int copy_tree(const char *src_dir, const char *dst_dir) {
#ifdef _WIN32
    char pattern[FETCH_PATH_MAX];
    snprintf(pattern, sizeof(pattern), "%s\\*", src_dir);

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

        char src[FETCH_PATH_MAX], dst[FETCH_PATH_MAX];
        snprintf(src, sizeof(src), "%s\\%s", src_dir, name);
        snprintf(dst, sizeof(dst), "%s\\%s", dst_dir, name);

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
            continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!mkdir_one(dst) || !copy_tree(src, dst)) {
                ok = 0;
                break;
            }
        } else {
            if (!copy_file(src, dst)) {
                ok = 0;
                break;
            }
        }
    } while (FindNextFileA(h, &fd));

    FindClose(h);
    return ok;
#else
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

        char src[FETCH_PATH_MAX], dst[FETCH_PATH_MAX];
        snprintf(src, sizeof(src), "%s/%s", src_dir, name);
        snprintf(dst, sizeof(dst), "%s/%s", dst_dir, name);

        struct stat st;
        if (lstat(src, &st) != 0) {
            ok = 0;
            break;
        }
        if (S_ISLNK(st.st_mode))
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (!mkdir_one(dst) || !copy_tree(src, dst)) {
                ok = 0;
                break;
            }
        } else if (S_ISREG(st.st_mode)) {
            if (!copy_file(src, dst)) {
                ok = 0;
                break;
            }
        }
        /* 其他类型（socket/fifo 等）不参与 */
    }

    closedir(d);
    return ok;
#endif
}

/* 递归删除目录（回滚 tmp 用）。 */
static void remove_tree(const char *path) {
#ifdef _WIN32
    char pattern[FETCH_PATH_MAX];
    snprintf(pattern, sizeof(pattern), "%s\\*", path);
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
        char full[FETCH_PATH_MAX];
        snprintf(full, sizeof(full), "%s\\%s", path, name);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            remove_tree(full);
        else
            DeleteFileA(full);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    RemoveDirectoryA(path);
#else
    DIR *d = opendir(path);
    if (!d)
        return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        const char *name = ent->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;
        char full[FETCH_PATH_MAX];
        snprintf(full, sizeof(full), "%s/%s", path, name);
        struct stat st;
        if (lstat(full, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode))
            remove_tree(full);
        else
            unlink(full);
    }
    closedir(d);
    rmdir(path);
#endif
}

/* ---- git: 分支辅助（TC-0036） ------------------------------------------ */

/* 是否恰为 40 位小写 hex（git 输出的 commit 恒为小写；锁里的 rev 也被
 * lockfile.c 限定为 40 位小写 hex）。 */
static int is_hex40_lower(const char *s) {
    if (strlen(s) != 40)
        return 0;
    for (const char *p = s; *p; p++) {
        int c = (unsigned char)*p;
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return 0;
    }
    return 1;
}

/* 查找 git：顺序 MATUM_GIT → Windows 常见安装位置 → PATH 中的 "git"。
 * 与 rom8086 分支的 find_nasm 同构：返回可执行路径（可能为相对/裸名，交由
 * CreateProcess/execvp 在 PATH 里解析），不在这里判断可用性。 */
static const char *find_git(char *scratch, size_t cap) {
    const char *env = getenv("MATUM_GIT");
    if (env && *env) {
        snprintf(scratch, cap, "%s", env);
        return scratch;
    }
#ifdef _WIN32
    const char *prog = getenv("ProgramFiles");
    const char *progx = getenv("ProgramFiles(x86)");
    const char *local = getenv("LOCALAPPDATA");
    if (prog && *prog) {
        snprintf(scratch, cap, "%s\\Git\\cmd\\git.exe", prog);
        if (path_kind(scratch) == 2)
            return scratch;
    }
    if (progx && *progx) {
        snprintf(scratch, cap, "%s\\Git\\cmd\\git.exe", progx);
        if (path_kind(scratch) == 2)
            return scratch;
    }
    if (local && *local) {
        snprintf(scratch, cap, "%s\\Programs\\Git\\cmd\\git.exe", local);
        if (path_kind(scratch) == 2)
            return scratch;
    }
#endif
    return "git";
}

/* 运行 git，合并 stdout+stderr 到 out（最多 outcap-1 字节）。argv 以 NULL 结尾，
 * argv[0] 为 git 路径；cwd 为 NULL 时继承父进程工作目录。返回退出码；启动失败
 * 返回 -1。stdin 一律从空流读，避免 git 为凭据/确认提示挂起。 */
static void append_capture(char *out, size_t outcap, size_t *total,
                           const char *buf, size_t n) {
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

#ifdef _WIN32
static DWORD git_timeout_ms(void) {
    /* 外部 git 默认 60 s 超时，避免网络/凭据挂起导致 --fetch 僵死；
     * 可通过 MATUM_GIT_TIMEOUT_MS 覆盖。 */
    const char *env = getenv("MATUM_GIT_TIMEOUT_MS");
    if (env && *env) {
        long v = strtol(env, NULL, 10);
        if (v > 0)
            return (DWORD)v;
    }
    return 60000;
}
#endif

static int run_git_capture(const char *cwd, const char *const argv[],
                           char *out, size_t outcap) {
    if (outcap == 0)
        return -1;
    out[0] = '\0';
#ifdef _WIN32
    /* 拼 CreateProcess 命令行：含空格/制表符/引号的参数包双引号，内部引号翻倍。 */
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
    CloseHandle(in_write); /* 父端关写端 → 子进程 stdin 立即 EOF */

    STARTUPINFOA si;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in_read;
    si.hStdOutput = out_write;
    si.hStdError = out_write;

    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof(pi));
    BOOL ok = CreateProcessA(NULL, cmdline, NULL, NULL, TRUE, CREATE_NO_WINDOW,
                             NULL, cwd, &si, &pi);
    CloseHandle(in_read);
    CloseHandle(out_write);
    if (!ok) {
        CloseHandle(out_read);
        return -1;
    }
    CloseHandle(pi.hThread);

    DWORD timeout_ms = git_timeout_ms();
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
        if ((DWORD)(GetTickCount() - start_tick) >= timeout_ms) {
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
                 (unsigned long)timeout_ms);
        return -1;
    }

    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    return (int)code;
#else
    int fds[2];
    if (pipe(fds) != 0)
        return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[0]);
        close(fds[1]);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            close(devnull);
        }
        if (cwd && chdir(cwd) != 0)
            _exit(127);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(fds[1]);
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
#endif
}

/* 以无 checkout 的方式克隆到 dst；git 路径走 argv[0]，配置清空 core 干扰项。 */
static int git_clone(const char *git, const char *url, const char *dst,
                     char *out, size_t outcap) {
    const char *argv[] = { git, "-c", "core.hooksPath=", "-c", "core.autocrlf=false",
                           "-c", "advice.detachedHead=false", "clone", "--no-checkout",
                           url, dst, NULL };
    return run_git_capture(NULL, argv, out, outcap);
}

/* 在 repo_dir 里 checkout 指定 commit（分离 HEAD，落工作树）。 */
static int git_checkout(const char *git, const char *repo_dir, const char *commit,
                        char *out, size_t outcap) {
    const char *argv[] = { git, "-c", "core.hooksPath=", "-c", "core.autocrlf=false",
                           "-c", "advice.detachedHead=false", "checkout", commit, NULL };
    return run_git_capture(repo_dir, argv, out, outcap);
}

/* 在 repo_dir 里把 rev 解析/校验为 commit（`git rev-parse --verify <rev>^{commit}`）。 */
static int git_rev_parse(const char *git, const char *repo_dir, const char *rev,
                         char *out, size_t outcap) {
    char spec[320];
    snprintf(spec, sizeof(spec), "%s^{commit}", rev);
    const char *argv[] = { git, "-c", "core.hooksPath=", "-c", "core.autocrlf=false",
                           "-c", "advice.detachedHead=false", "rev-parse", "--verify",
                           spec, NULL };
    return run_git_capture(repo_dir, argv, out, outcap);
}

/* 从 git 输出里提取首个 40 位小写 hex（rev-parse 可能把 warning 混进 stderr）。 */
static int find_commit_in_output(const char *out, char *commit, size_t cap) {
    size_t len = strlen(out);
    for (size_t i = 0; i + 40 <= len; i++) {
        size_t j = 0;
        for (; j < 40; j++) {
            char c = out[i + j];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
                break;
        }
        if (j != 40)
            continue;
        if (i > 0) {
            char prev = out[i - 1];
            if ((prev >= '0' && prev <= '9') || (prev >= 'a' && prev <= 'f'))
                continue; /* 属于更长串的中间，跳过 */
        }
        if (i + 40 < len) {
            char next = out[i + 40];
            if ((next >= '0' && next <= '9') || (next >= 'a' && next <= 'f'))
                continue;
        }
        if (40 >= cap)
            return 0;
        memcpy(commit, out + i, 40);
        commit[40] = '\0';
        return 1;
    }
    return 0;
}

/* 在锁里按 git URL 找条目（锁 source 为 `git:<url>#<40hex>`，与清单 key `git:<url>`
 * 前缀匹配），并把 rev 复制到 rev_out。找不到返回 -1。 */
static int lock_find_git(const LockFile *lf, const char *src_key,
                         char *rev_out, size_t rev_cap) {
    if (!lf)
        return -1;
    for (int i = 0; i < lf->count; i++) {
        const char *s = lf->packages[i].source;
        if (strncmp(s, "git:", 4) != 0)
            continue;
        const char *hash = strchr(s + 4, '#');
        size_t url_len = hash ? (size_t)(hash - s) : strlen(s);
        if (strlen(src_key) != url_len || strncmp(s, src_key, url_len) != 0)
            continue;
        if (hash) {
            const char *rev = hash + 1;
            if (rev_out && rev_cap > 0) {
                if (strlen(rev) >= rev_cap)
                    return -1;
                strcpy(rev_out, rev);
            }
        }
        return i;
    }
    return -1;
}

/* 读回 git 缓存 SOURCE 第三行（取货时写入的 64 位小写 hex 摘要）。
 * git 缓存是源码树的唯一副本，SOURCE 若参与摘要会污染结果，故命中时不重算树，
 * 直接信任取货时已验证过的摘要。 */
static int read_cached_checksum(const char *cache_dir, char *out, size_t cap) {
    char path[FETCH_PATH_MAX];
    snprintf(path, sizeof(path), "%s/SOURCE", cache_dir);
    char *content = read_file(path);
    if (!content)
        return 0;
    const char *line = content;
    for (int i = 0; i < 2; i++) {
        char *nl = strchr(line, '\n');
        if (!nl) {
            free(content);
            return 0;
        }
        line = nl + 1;
    }
    char *nl = strchr(line, '\n');
    size_t n = nl ? (size_t)(nl - line) : strlen(line);
    /* SOURCE 经 write_file 文本模式写盘（Windows 上 \n 变 \r\n），
     * 而 read_file 按二进制读回，故行尾可能残留 \r，需一并剥掉。 */
    if (n > 0 && line[n - 1] == '\r')
        n--;
    if (n == 0 || n >= cap) {
        free(content);
        return 0;
    }
    memcpy(out, line, n);
    out[n] = '\0';
    free(content);
    return 1;
}

/* registry: 分支（TC-0035）：解析版本 → 找源目录 → 算缓存键 → 幂等命中或
 * 复制 + 原子落盘 → 复算源树摘要 → 锁比对。成功返回 1，失败经 diag_error 报错并返回 0。 */
static int fetch_one_registry(const char *base, const char *regroot,
                              const ManifestDep *d, DepSpec *spec,
                              const LockFile *lf, const char *manifest_path) {
    char src_key[FETCH_KEY_MAX];
    if (!depspec_source_key(spec, src_key, sizeof(src_key))) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': cannot resolve registry source", d->alias);
        return 0;
    }

    /* 1. 解析版本：精确 semver 直接用；`*` 由锁钉住。 */
    const char *version = spec->version_req;
    if (strcmp(version, "*") == 0) {
        int li = lf ? lock_find(lf, src_key) : -1;
        if (li < 0) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': cannot resolve version '*' without a lock entry for '%s'",
                       d->alias, spec->package_id);
            return 0;
        }
        version = lf->packages[li].version;
    }

    /* 2. 源目录：<registry_root>/<id>/<ver>/（id 保持 owner.name 两段，不做路径转义）。 */
    char src_dir[FETCH_PATH_MAX];
    snprintf(src_dir, sizeof(src_dir), "%s/%s/%s", regroot, spec->package_id, version);
    int kind = path_kind(src_dir);
    if (kind == 0) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': registry source '%s/%s' does not exist",
                   d->alias, spec->package_id, version);
        return 0;
    }
    if (kind != 1) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': registry source '%s/%s' is not a directory",
                   d->alias, spec->package_id, version);
        return 0;
    }

    /* 3. 缓存键：registry- + sha256("<registry:<id>>\n<version>") 前 16 位小写 hex。 */
    char seed[FETCH_KEY_MAX];
    snprintf(seed, sizeof(seed), "%s\n%s", src_key, version);
    char key_hex[65];
    sha256_hex((const unsigned char *)seed, strlen(seed), key_hex);
    char key[FETCH_KEY_MAX];
    snprintf(key, sizeof(key), "registry-%.16s", key_hex);

    /* 4. 缓存路径：<manifest 目录>/.matum/deps/<key>/；输出用相对 manifest 目录的稳定形式。 */
    char deps_root[FETCH_PATH_MAX];
    char cache_dir[FETCH_PATH_MAX];
    char cache_rel[FETCH_PATH_MAX];
    snprintf(deps_root, sizeof(deps_root), "%s/.matum/deps", base);
    snprintf(cache_dir, sizeof(cache_dir), "%s/%s", deps_root, key);
    snprintf(cache_rel, sizeof(cache_rel), ".matum/deps/%s", key);

    int lock_idx = lf ? lock_find(lf, src_key) : -1;

    /* 5. 幂等命中：<key>/ 存在且有 SOURCE → 对源目录复算摘要（缓存目录含 SOURCE，
     *       不能直接算），输出 cached= 前缀。 */
    char source_file[FETCH_PATH_MAX];
    snprintf(source_file, sizeof(source_file), "%s/SOURCE", cache_dir);
    if (path_kind(cache_dir) == 1 && path_kind(source_file) == 2) {
        char hex[65];
        if (!checksum_tree(src_dir, hex))
            return 0;

        char got[80];
        snprintf(got, sizeof(got), "sha256:%s", hex);

        const char *lock_state = "none";
        if (lf) {
            if (lock_idx < 0) {
                lock_state = "missing";
            } else if (strcmp(lf->packages[lock_idx].checksum, got) != 0) {
                /* 复用旧缓存：报错但不自动删除（ADR-0020 D3）。 */
                diag_error(manifest_path, d->line, 0,
                           "checksum mismatch for '%s': expected '%s', got '%s'", src_key,
                           lf->packages[lock_idx].checksum, got);
                return 0;
            } else {
                lock_state = "ok";
            }
        }

        printf("cached=%s source=%s version=%s checksum=%s cache=%s lock=%s\n",
               d->alias, src_key, version, got, cache_rel, lock_state);
        return 1;
    }

    /* 6. 新建 tmp 并平铺复制源目录内容（先清上次异常残留）。 */
    if (!mkdir_p(deps_root)) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': cannot create cache directory '%s'", d->alias,
                   deps_root);
        return 0;
    }

    char tmp_dir[FETCH_PATH_MAX];
    snprintf(tmp_dir, sizeof(tmp_dir), "%s/%s.tmp-%d", deps_root, key, fetch_pid());
    remove_tree(tmp_dir);

    if (!mkdir_one(tmp_dir)) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': cannot create cache directory '%s'", d->alias,
                   tmp_dir);
        return 0;
    }

    if (!copy_tree(src_dir, tmp_dir)) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': failed to copy registry source '%s/%s'", d->alias,
                   spec->package_id, version);
        remove_tree(tmp_dir);
        return 0;
    }

    /* 7. 校验（D3）：对 tmp（此刻无 SOURCE，等于源树摘要）复算摘要并与锁比对。 */
    char hex[65];
    if (!checksum_tree(tmp_dir, hex)) {
        remove_tree(tmp_dir);
        return 0;
    }
    char got[80];
    snprintf(got, sizeof(got), "sha256:%s", hex);

    const char *lock_state = "none";
    if (lf) {
        if (lock_idx < 0) {
            lock_state = "missing";
        } else if (strcmp(lf->packages[lock_idx].checksum, got) != 0) {
            diag_error(manifest_path, d->line, 0,
                       "checksum mismatch for '%s': expected '%s', got '%s'", src_key,
                       lf->packages[lock_idx].checksum, got);
            remove_tree(tmp_dir);
            return 0;
        } else {
            lock_state = "ok";
        }
    }

    /* 8. 写 SOURCE（两行：原始 source、解析后版本）。 */
    snprintf(source_file, sizeof(source_file), "%s/SOURCE", tmp_dir);
    char source_content[FETCH_KEY_MAX * 2];
    snprintf(source_content, sizeof(source_content), "%s\n%s\n", src_key, version);
    if (!write_file(source_file, source_content)) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': cannot write SOURCE for cache entry '%s'", d->alias,
                   key);
        remove_tree(tmp_dir);
        return 0;
    }

    /* 9. 原子落盘：rename 为 <key>。同卷内原子；目标已出现即并发（D4）。
     *      Windows 实时防护可能瞬时锁定刚写入的文件，使 rename 偶发 EACCES，
     *      故对「目标仍未出现」的失败做有界重试，抵抗瞬时锁而不改原子语义。 */
    int committed = 0;
    int commit_errno = 0;
    for (int attempt = 0; attempt < 8; attempt++) {
        if (rename(tmp_dir, cache_dir) == 0) {
            committed = 1;
            break;
        }
        commit_errno = errno;
        if (path_kind(cache_dir) == 1)
            break; /* 并发出现，交给下方诊断 */
        if (attempt + 1 < 8)
            fetch_sleep_ms(10 * (attempt + 1));
    }
    if (!committed) {
        if (path_kind(cache_dir) == 1)
            diag_error(manifest_path, d->line, 0,
                       "cache entry '%s' appeared concurrently", key);
        else
            diag_error(manifest_path, d->line, 0,
                       "failed to commit cache entry '%s' (errno %d)", key,
                       commit_errno);
        remove_tree(tmp_dir);
        return 0;
    }

    printf("fetched=%s source=%s version=%s checksum=%s cache=%s lock=%s\n",
           d->alias, src_key, version, got, cache_rel, lock_state);
    return 1;
}

/* 去掉末尾换行/空白，供 git 报错文本内联进 diag_error。 */
static char *trim_trailing(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' ||
                     s[n - 1] == '\t'))
        s[--n] = '\0';
    return s;
}

static const char *git_err(int rc, char *out) {
    trim_trailing(out);
    if (*out)
        return out;
    if (rc < 0)
        return "git is not available";
    return "git command failed";
}

/* git: 分支（TC-0036）：解析 40 位 commit → 算缓存键 → 幂等命中或
 * `git clone`（不浅克隆、不执行脚本）→ `rev-parse` 校验 → `checkout` 落工作树
 * → 摘要 + 锁比对 → 写 SOURCE → `rename` 原子落盘。成功返回 1，失败报错返回 0。 */
static int fetch_one_git(const char *base, const ManifestDep *d, DepSpec *spec,
                         const LockFile *lf, const char *manifest_path) {
    char src_key[FETCH_KEY_MAX];
    if (!depspec_source_key(spec, src_key, sizeof(src_key))) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': cannot resolve git source", d->alias);
        return 0;
    }
    const char *url = spec->url;

    /* 1. 解析 40 位 commit：锁优先（锁 source 的 `#<40hex>`）；无锁用清单 rev
     *    的 40 位 hex；清单无 rev 且无锁 → 无法解析，报错。 */
    char commit[41];
    int have_commit = 0;
    int lock_idx = lock_find_git(lf, src_key, commit, sizeof(commit));
    if (lock_idx >= 0) {
        have_commit = 1;
    } else if (spec->rev == NULL) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': cannot resolve git revision without a lock entry for '%s'",
                   d->alias, src_key);
        return 0;
    } else if (strlen(spec->rev) == 40 && is_hex40_lower(spec->rev)) {
        snprintf(commit, sizeof(commit), "%s", spec->rev);
        have_commit = 1;
    }

    /* 2. 查找 git。 */
    char git[FETCH_PATH_MAX];
    const char *tool = find_git(git, sizeof(git));

    char deps_root[FETCH_PATH_MAX];
    snprintf(deps_root, sizeof(deps_root), "%s/.matum/deps", base);

    /* 3. 短 rev（7～39 位 hex）且无锁：先克隆到 scratch 再 `rev-parse` 解析。 */
    char scratch_dir[FETCH_PATH_MAX];
    int have_scratch = 0;
    if (!have_commit) {
        if (!mkdir_p(deps_root)) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': cannot create cache directory '%s'", d->alias,
                       deps_root);
            return 0;
        }
        snprintf(scratch_dir, sizeof(scratch_dir), "%s/git-resolve.tmp-%d", deps_root,
                 fetch_pid());
        remove_tree(scratch_dir);
        char out[8192];
        int rc = git_clone(tool, url, scratch_dir, out, sizeof(out));
        if (rc != 0) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': git clone '%s' failed: %s", d->alias, url,
                       git_err(rc, out));
            remove_tree(scratch_dir);
            return 0;
        }
        have_scratch = 1;
        char ro[8192];
        if (git_rev_parse(tool, scratch_dir, spec->rev, ro, sizeof(ro)) != 0 ||
            !find_commit_in_output(ro, commit, sizeof(commit))) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': cannot resolve git revision '%s' for '%s'",
                       d->alias, spec->rev, url);
            remove_tree(scratch_dir);
            return 0;
        }
        have_commit = 1;
    }

    /* 4. 缓存键：git- + sha256("git:<url>\n<40 位 commit>") 前 16 位小写 hex。 */
    char seed[FETCH_KEY_MAX];
    snprintf(seed, sizeof(seed), "%s\n%s", src_key, commit);
    char key_hex[65];
    sha256_hex((const unsigned char *)seed, strlen(seed), key_hex);
    char key[FETCH_KEY_MAX];
    snprintf(key, sizeof(key), "git-%.16s", key_hex);

    char cache_dir[FETCH_PATH_MAX];
    char cache_rel[FETCH_PATH_MAX];
    snprintf(cache_dir, sizeof(cache_dir), "%s/%s", deps_root, key);
    snprintf(cache_rel, sizeof(cache_rel), ".matum/deps/%s", key);

    /* 5. 幂等命中：<key>/ 存在且有 SOURCE → 读回取货时写下的摘要，输出 cached=。 */
    char source_file[FETCH_PATH_MAX];
    snprintf(source_file, sizeof(source_file), "%s/SOURCE", cache_dir);
    if (path_kind(cache_dir) == 1 && path_kind(source_file) == 2) {
        char stored[80];
        if (!read_cached_checksum(cache_dir, stored, sizeof(stored))) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': cached entry '%s' is missing its checksum",
                       d->alias, key);
            if (have_scratch)
                remove_tree(scratch_dir);
            return 0;
        }
        char got[80];
        snprintf(got, sizeof(got), "sha256:%s", stored);
        const char *lock_state = "none";
        if (lf) {
            if (lock_idx < 0) {
                lock_state = "missing";
            } else if (strcmp(lf->packages[lock_idx].checksum, got) != 0) {
                diag_error(manifest_path, d->line, 0,
                           "checksum mismatch for '%s': expected '%s', got '%s'", src_key,
                           lf->packages[lock_idx].checksum, got);
                if (have_scratch)
                    remove_tree(scratch_dir);
                return 0;
            } else {
                lock_state = "ok";
            }
        }
        if (have_scratch)
            remove_tree(scratch_dir);
        printf("cached=%s source=%s version=%s checksum=%s cache=%s lock=%s\n",
               d->alias, src_key, commit, got, cache_rel, lock_state);
        return 1;
    }

    /* 6. 材料化：复用 scratch（短 rev 已克隆）或全新 `git clone` 到 <key>.tmp-<pid>。 */
    if (!mkdir_p(deps_root)) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': cannot create cache directory '%s'", d->alias,
                   deps_root);
        if (have_scratch)
            remove_tree(scratch_dir);
        return 0;
    }

    char tmp_dir[FETCH_PATH_MAX];
    snprintf(tmp_dir, sizeof(tmp_dir), "%s/%s.tmp-%d", deps_root, key, fetch_pid());

    char materialized[FETCH_PATH_MAX];
    char out[8192];
    if (have_scratch) {
        snprintf(materialized, sizeof(materialized), "%s", scratch_dir);
    } else {
        snprintf(materialized, sizeof(materialized), "%s", tmp_dir);
        remove_tree(tmp_dir);
        int rc = git_clone(tool, url, tmp_dir, out, sizeof(out));
        if (rc != 0) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': git clone '%s' failed: %s", d->alias, url,
                       git_err(rc, out));
            remove_tree(tmp_dir);
            return 0;
        }
    }

    /* 7. 校验：40 位 commit 必须确实存在于克隆里（`rev-parse --verify <c>^{commit}`）。 */
    char ro[8192];
    char verify[41];
    if (git_rev_parse(tool, materialized, commit, ro, sizeof(ro)) != 0 ||
        !find_commit_in_output(ro, verify, sizeof(verify)) || strcmp(verify, commit) != 0) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': git revision '%s' not found in '%s'", d->alias, commit,
                   url);
        remove_tree(materialized);
        return 0;
    }

    /* 8. checkout 落工作树（分离 HEAD）。 */
    int co_rc = git_checkout(tool, materialized, commit, out, sizeof(out));
    if (co_rc != 0) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': git checkout '%s' failed: %s", d->alias, commit,
                   git_err(co_rc, out));
        remove_tree(materialized);
        return 0;
    }

    /* 9. 摘要（此刻 .git 已被 checksum_tree 排除，SOURCE 尚未写入，等于工作树摘要）。 */
    char hex[65];
    if (!checksum_tree(materialized, hex)) {
        remove_tree(materialized);
        return 0;
    }
    char got[80];
    snprintf(got, sizeof(got), "sha256:%s", hex);

    const char *lock_state = "none";
    if (lf) {
        if (lock_idx < 0) {
            lock_state = "missing";
        } else if (strcmp(lf->packages[lock_idx].checksum, got) != 0) {
            diag_error(manifest_path, d->line, 0,
                       "checksum mismatch for '%s': expected '%s', got '%s'", src_key,
                       lf->packages[lock_idx].checksum, got);
            remove_tree(materialized);
            return 0;
        } else {
            lock_state = "ok";
        }
    }

    /* 10. 写 SOURCE（三行：source、commit、hex 摘要）。 */
    snprintf(source_file, sizeof(source_file), "%s/SOURCE", materialized);
    char source_content[FETCH_KEY_MAX + 256];
    snprintf(source_content, sizeof(source_content), "%s\n%s\n%s\n", src_key, commit, hex);
    if (!write_file(source_file, source_content)) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': cannot write SOURCE for cache entry '%s'", d->alias, key);
        remove_tree(materialized);
        return 0;
    }

    /* 11. 原子落盘：rename 为 <key>（与 registry 同款有界重试）。 */
    int committed = 0;
    int commit_errno = 0;
    for (int attempt = 0; attempt < 8; attempt++) {
        if (rename(materialized, cache_dir) == 0) {
            committed = 1;
            break;
        }
        commit_errno = errno;
        if (path_kind(cache_dir) == 1)
            break;
        if (attempt + 1 < 8)
            fetch_sleep_ms(10 * (attempt + 1));
    }
    if (!committed) {
        if (path_kind(cache_dir) == 1)
            diag_error(manifest_path, d->line, 0,
                       "cache entry '%s' appeared concurrently", key);
        else
            diag_error(manifest_path, d->line, 0,
                       "failed to commit cache entry '%s' (errno %d)", key, commit_errno);
        remove_tree(materialized);
        return 0;
    }

    printf("fetched=%s source=%s version=%s checksum=%s cache=%s lock=%s\n",
           d->alias, src_key, commit, got, cache_rel, lock_state);
    return 1;
}

int fetch_deps(const Manifest *m, const LockFile *lf, const char *manifest_path,
               const char *registry_root) {
    char base[FETCH_PATH_MAX];
    manifest_dir(manifest_path, base, sizeof(base));

    char regroot[FETCH_PATH_MAX];
    if (registry_root && *registry_root)
        snprintf(regroot, sizeof(regroot), "%s", registry_root);
    else
        join_path(regroot, sizeof(regroot), base, "registry");

    int ok = 1;
    for (int i = 0; i < m->dep_count; i++) {
        const ManifestDep *d = &m->deps[i];
        DepSpec spec;
        if (!depspec_parse(d->spec, d->alias, manifest_path, d->line, &spec)) {
            ok = 0;
            continue;
        }

        if (spec.scheme == DEPSPEC_REGISTRY) {
            if (!fetch_one_registry(base, regroot, d, &spec, lf, manifest_path))
                ok = 0;
            depspec_free(&spec);
            continue;
        }
        if (spec.scheme == DEPSPEC_GIT) {
            if (!fetch_one_git(base, d, &spec, lf, manifest_path))
                ok = 0;
            depspec_free(&spec);
            continue;
        }
        if (spec.scheme != DEPSPEC_PATH) {
            depspec_free(&spec); /* 语法已通过，理论不可达；保守返回失败 */
            ok = 0;
            continue;
        }

        char full[FETCH_PATH_MAX];
        if (!join_path(full, sizeof(full), base, spec.path)) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': path '%s' is too long", d->alias, spec.path);
            ok = 0;
            depspec_free(&spec);
            continue;
        }
        if (!checksum_is_dir(full)) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': path '%s' is not a directory", d->alias,
                       spec.path);
            ok = 0;
            depspec_free(&spec);
            continue;
        }

        char hex[65];
        if (!checksum_tree(full, hex)) {
            ok = 0; /* 摘要失败的诊断已由 checksum_tree 给出 */
            depspec_free(&spec);
            continue;
        }

        char key[FETCH_KEY_MAX];
        if (!depspec_source_key(&spec, key, sizeof(key))) {
            ok = 0;
            depspec_free(&spec);
            continue;
        }

        char got[80];
        snprintf(got, sizeof(got), "sha256:%s", hex);

        const char *lock_state = "none";
        if (lf) {
            int li = lock_find(lf, key);
            if (li < 0) {
                lock_state = "missing";
            } else if (strcmp(lf->packages[li].checksum, got) != 0) {
                diag_error(manifest_path, d->line, 0,
                           "checksum mismatch for '%s': expected '%s', got '%s'", key,
                           lf->packages[li].checksum, got);
                ok = 0;
                depspec_free(&spec);
                continue;
            } else {
                lock_state = "ok";
            }
        }

        /* version=- 与 cache=- 是 ADR-0020 D1 的显式声明：path 依赖不带版本、不进缓存 */
        printf("fetched=%s source=%s version=- checksum=%s cache=- lock=%s\n", d->alias,
               key, got, lock_state);
        depspec_free(&spec);
    }
    return ok;
}
