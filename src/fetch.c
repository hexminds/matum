/* fetch.c — ADR-0020 D1/D2/D3/D4 依赖获取编排（TC-0034 / TC-0035）
 *
 * 本文件做三件事：
 *   1. 把清单里每条依赖的 spec 解析成「源码在哪」；
 *   2. `path:` 分支按 D1 原地引用（不复制），复算源树摘要（ADR-0019 D3 口径）；
 *   3. `registry:` 分支按 D1 在本地镜像 `<root>/<id>/<ver>/` 找到源码树，按 D2 复制进
 *      项目内 `.matum/deps/<key>/`（D4 走 `tmp-<pid>` → `rename` 原子落盘），命中已有
 *      缓存时幂等输出 `cached=`，并按 D3 复算摘要与锁比对。
 *
 * 不做的事（ADR-0020 D7）：联网、调外部 git、写锁、版本求解、依赖树递归。
 * `git:` 在这里显式报未实现（归 TC-0036），而不是静默跳过——静默跳过会让
 * `--fetch` 看起来成功却什么都没取到。 */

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
#include <direct.h>
#include <process.h>
/* WinAPI 的 LockFile 与 lockfile.h 里的 LockFile 类型名冲突；本文件只用
 * FindFirstFile/GetFileAttributes 等目录遍历 API，用不上锁文件 API，故在引入
 * windows.h 前把该符号改名，避免 C2365 重定义。 */
#define LockFile LockFile_winapi
#include <windows.h>
#undef LockFile
#else
#include <dirent.h>
#include <sys/stat.h>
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
    return _mkdir(path) == 0;
#else
    return mkdir(path, 0755) == 0;
#endif
}

/* 逐级创建目录（父级缺失时一并创建）。返回 1 成功 / 0 失败。 */
static int mkdir_p(const char *path) {
    char tmp[FETCH_PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp; *p; p++) {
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
        _rmdir(path);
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
    _rmdir(path);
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
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': fetching 'git:' sources is not implemented yet "
                       "(ADR-0020 D1; only 'path:' is available)",
                       d->alias);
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
