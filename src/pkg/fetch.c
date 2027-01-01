/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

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

#include "fetch.h"
#include "checksum.h"
#include "depspec.h"
#include "platform/platform.h"
#include "sha256.h"
#include "utils.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define FETCH_PATH_MAX 2048
#define FETCH_KEY_MAX 1024

/* 检长（TC-0146）：超限经 diag_error 报错并返回 0，禁止 snprintf 静默截断。
 * 文案 `<what> for '<label>' is too long (<n> bytes, limit <cap-1> bytes)`；label 为 NULL 省略
 * `for`。 */
static int fetch_check_len(const char *src, size_t cap, const char *what, const char *label,
                           const char *path, int line) {
    size_t len = strlen(src);
    if (len >= cap) {
        if (label)
            diag_error(path, line, 0, "%s for '%s' is too long (%zu bytes, limit %zu bytes)", what,
                       label, len, cap - 1);
        else
            diag_error(path, line, 0, "%s is too long (%zu bytes, limit %zu bytes)", what, len,
                       cap - 1);
        return 0;
    }
    return 1;
}

/* 检长格式化：超限清空 dst 并按同文案诊断。 */
static int fetch_format_checked(char *dst, size_t cap, const char *what, const char *label,
                                const char *path, int line, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(dst, cap, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= cap) {
        dst[0] = '\0';
        if (label)
            diag_error(path, line, 0, "%s for '%s' is too long (%d bytes, limit %zu bytes)", what,
                       label, n < 0 ? 0 : n, cap - 1);
        else
            diag_error(path, line, 0, "%s is too long (%d bytes, limit %zu bytes)", what,
                       n < 0 ? 0 : n, cap - 1);
        return 0;
    }
    return 1;
}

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

#define fetch_pid platform_pid
#define fetch_sleep_ms platform_sleep_ms
#define path_kind platform_path_kind
#define mkdir_p platform_mkdir_p
#define mkdir_one platform_mkdir_p
#define copy_tree platform_copy_tree
#define remove_tree platform_remove_tree
#define find_git platform_find_git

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

static int git_timeout_ms(void) {
    /* 外部 git 默认 60 s 超时，避免网络/凭据挂起导致 --fetch 僵死；
     * 可通过 MATUM_GIT_TIMEOUT_MS 覆盖。 */
    const char *env = getenv("MATUM_GIT_TIMEOUT_MS");
    if (env && *env) {
        long v = strtol(env, NULL, 10);
        if (v > 0 && v <= 0x7fffffffL)
            return (int)v;
    }
    return 60000;
}

static int run_git_capture(const char *cwd, const char *const argv[], char *out, size_t outcap) {
    return platform_run_capture(cwd, argv, out, outcap, git_timeout_ms());
}

/* 以无 checkout 的方式克隆到 dst；git 路径走 argv[0]，配置清空 core 干扰项。 */
static int git_clone(const char *git, const char *url, const char *dst, char *out, size_t outcap) {
    const char *argv[] = {git,
                          "-c",
                          "core.hooksPath=",
                          "-c",
                          "core.autocrlf=false",
                          "-c",
                          "advice.detachedHead=false",
                          "clone",
                          "--no-checkout",
                          url,
                          dst,
                          NULL};
    return run_git_capture(NULL, argv, out, outcap);
}

/* 在 repo_dir 里 checkout 指定 commit（分离 HEAD，落工作树）。 */
static int git_checkout(const char *git, const char *repo_dir, const char *commit, char *out,
                        size_t outcap) {
    const char *argv[] = {git,
                          "-c",
                          "core.hooksPath=",
                          "-c",
                          "core.autocrlf=false",
                          "-c",
                          "advice.detachedHead=false",
                          "checkout",
                          commit,
                          NULL};
    return run_git_capture(repo_dir, argv, out, outcap);
}

/* 在 repo_dir 里把 rev 解析/校验为 commit（`git rev-parse --verify <rev>^{commit}`）。 */
static int git_rev_parse(const char *git, const char *repo_dir, const char *rev, char *out,
                         size_t outcap) {
    char spec[320];
    snprintf(spec, sizeof(spec), "%s^{commit}", rev);
    const char *argv[] = {git,
                          "-c",
                          "core.hooksPath=",
                          "-c",
                          "core.autocrlf=false",
                          "-c",
                          "advice.detachedHead=false",
                          "rev-parse",
                          "--verify",
                          spec,
                          NULL};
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
static int lock_find_git(const LockFile *lf, const char *src_key, char *rev_out, size_t rev_cap) {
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
    if (!fetch_format_checked(path, sizeof(path), "cache path", NULL, NULL, 0, "%s/SOURCE",
                              cache_dir))
        return 0;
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
static int fetch_one_registry(const char *base, const char *regroot, const ManifestDep *d,
                              DepSpec *spec, const LockFile *lf, const char *manifest_path) {
    char src_key[FETCH_KEY_MAX];
    if (!depspec_source_key(spec, src_key, sizeof(src_key))) {
        diag_error(manifest_path, d->line, 0, "dependency '%s': cannot resolve registry source",
                   d->alias);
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
    if (!fetch_format_checked(src_dir, sizeof(src_dir), "registry source path", d->alias,
                              manifest_path, d->line, "%s/%s/%s", regroot, spec->package_id,
                              version))
        return 0;
    int kind = path_kind(src_dir);
    if (kind == 0) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': registry source '%s/%s' does not exist", d->alias,
                   spec->package_id, version);
        return 0;
    }
    if (kind != 1) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': registry source '%s/%s' is not a directory", d->alias,
                   spec->package_id, version);
        return 0;
    }

    /* 3. 缓存键：registry- + sha256("<registry:<id>>\n<version>") 前 16 位小写 hex。 */
    char seed[FETCH_KEY_MAX];
    if (!fetch_format_checked(seed, sizeof(seed), "cache key", d->alias, manifest_path, d->line,
                              "%s\n%s", src_key, version))
        return 0;
    char key_hex[65];
    sha256_hex((const unsigned char *)seed, strlen(seed), key_hex);
    char key[FETCH_KEY_MAX];
    snprintf(key, sizeof(key), "registry-%.16s", key_hex);

    /* 4. 缓存路径：<manifest 目录>/.matum/deps/<key>/；输出用相对 manifest 目录的稳定形式。 */
    char deps_root[FETCH_PATH_MAX];
    char cache_dir[FETCH_PATH_MAX];
    char cache_rel[FETCH_PATH_MAX];
    if (!fetch_format_checked(deps_root, sizeof(deps_root), "cache path", d->alias, manifest_path,
                              d->line, "%s/.matum/deps", base) ||
        !fetch_format_checked(cache_dir, sizeof(cache_dir), "cache path", d->alias, manifest_path,
                              d->line, "%s/%s", deps_root, key) ||
        !fetch_format_checked(cache_rel, sizeof(cache_rel), "cache path", d->alias, manifest_path,
                              d->line, ".matum/deps/%s", key))
        return 0;

    int lock_idx = lf ? lock_find(lf, src_key) : -1;

    /* 5. 幂等命中：<key>/ 存在且有 SOURCE → 对源目录复算摘要（缓存目录含 SOURCE，
     *       不能直接算），输出 cached= 前缀。 */
    char source_file[FETCH_PATH_MAX];
    if (!fetch_format_checked(source_file, sizeof(source_file), "cache path", d->alias,
                              manifest_path, d->line, "%s/SOURCE", cache_dir))
        return 0;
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

        printf("cached=%s source=%s version=%s checksum=%s cache=%s lock=%s\n", d->alias, src_key,
               version, got, cache_rel, lock_state);
        return 1;
    }

    /* 6. 新建 tmp 并平铺复制源目录内容（先清上次异常残留）。 */
    if (!mkdir_p(deps_root)) {
        diag_error(manifest_path, d->line, 0, "dependency '%s': cannot create cache directory '%s'",
                   d->alias, deps_root);
        return 0;
    }

    char tmp_dir[FETCH_PATH_MAX];
    if (!fetch_format_checked(tmp_dir, sizeof(tmp_dir), "cache path", d->alias, manifest_path,
                              d->line, "%s/%s.tmp-%d", deps_root, key, fetch_pid()))
        return 0;
    remove_tree(tmp_dir);

    if (!mkdir_one(tmp_dir)) {
        diag_error(manifest_path, d->line, 0, "dependency '%s': cannot create cache directory '%s'",
                   d->alias, tmp_dir);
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
    if (!fetch_format_checked(source_file, sizeof(source_file), "cache path", d->alias,
                              manifest_path, d->line, "%s/SOURCE", tmp_dir))
        return 0;
    char source_content[FETCH_KEY_MAX * 2];
    snprintf(source_content, sizeof(source_content), "%s\n%s\n", src_key, version);
    if (!write_file(source_file, source_content)) {
        diag_error(manifest_path, d->line, 0,
                   "dependency '%s': cannot write SOURCE for cache entry '%s'", d->alias, key);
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
            diag_error(manifest_path, d->line, 0, "cache entry '%s' appeared concurrently", key);
        else
            diag_error(manifest_path, d->line, 0, "failed to commit cache entry '%s' (errno %d)",
                       key, commit_errno);
        remove_tree(tmp_dir);
        return 0;
    }

    printf("fetched=%s source=%s version=%s checksum=%s cache=%s lock=%s\n", d->alias, src_key,
           version, got, cache_rel, lock_state);
    return 1;
}

/* 去掉末尾换行/空白，供 git 报错文本内联进 diag_error。 */
static char *trim_trailing(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t'))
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
static int fetch_one_git(const char *base, const ManifestDep *d, DepSpec *spec, const LockFile *lf,
                         const char *manifest_path, char *resolved_commit) {
    char src_key[FETCH_KEY_MAX];
    if (!depspec_source_key(spec, src_key, sizeof(src_key))) {
        diag_error(manifest_path, d->line, 0, "dependency '%s': cannot resolve git source",
                   d->alias);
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
    if (!fetch_format_checked(deps_root, sizeof(deps_root), "cache path", d->alias, manifest_path,
                              d->line, "%s/.matum/deps", base))
        return 0;

    /* 3. 短 rev（7～39 位 hex）且无锁：先克隆到 scratch 再 `rev-parse` 解析。 */
    char scratch_dir[FETCH_PATH_MAX];
    int have_scratch = 0;
    if (!have_commit) {
        if (!mkdir_p(deps_root)) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': cannot create cache directory '%s'", d->alias, deps_root);
            return 0;
        }
        if (!fetch_format_checked(scratch_dir, sizeof(scratch_dir), "cache path", d->alias,
                                  manifest_path, d->line, "%s/git-resolve.tmp-%d", deps_root,
                                  fetch_pid()))
            return 0;
        remove_tree(scratch_dir);
        char out[8192];
        int rc = git_clone(tool, url, scratch_dir, out, sizeof(out));
        if (rc != 0) {
            diag_error(manifest_path, d->line, 0, "dependency '%s': git clone '%s' failed: %s",
                       d->alias, url, git_err(rc, out));
            remove_tree(scratch_dir);
            return 0;
        }
        have_scratch = 1;
        char ro[8192];
        if (git_rev_parse(tool, scratch_dir, spec->rev, ro, sizeof(ro)) != 0 ||
            !find_commit_in_output(ro, commit, sizeof(commit))) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': cannot resolve git revision '%s' for '%s'", d->alias,
                       spec->rev, url);
            remove_tree(scratch_dir);
            return 0;
        }
        have_commit = 1;
    }

    if (resolved_commit)
        snprintf(resolved_commit, 41, "%s", commit);

    /* 4. 缓存键：git- + sha256("git:<url>\n<40 位 commit>") 前 16 位小写 hex。 */
    char seed[FETCH_KEY_MAX];
    snprintf(seed, sizeof(seed), "%s\n%s", src_key, commit);
    char key_hex[65];
    sha256_hex((const unsigned char *)seed, strlen(seed), key_hex);
    char key[FETCH_KEY_MAX];
    snprintf(key, sizeof(key), "git-%.16s", key_hex);

    char cache_dir[FETCH_PATH_MAX];
    char cache_rel[FETCH_PATH_MAX];
    if (!fetch_format_checked(cache_dir, sizeof(cache_dir), "cache path", d->alias, manifest_path,
                              d->line, "%s/%s", deps_root, key) ||
        !fetch_format_checked(cache_rel, sizeof(cache_rel), "cache path", d->alias, manifest_path,
                              d->line, ".matum/deps/%s", key)) {
        if (have_scratch)
            remove_tree(scratch_dir);
        return 0;
    }

    /* 5. 幂等命中：<key>/ 存在且有 SOURCE → 读回取货时写下的摘要，输出 cached=。 */
    char source_file[FETCH_PATH_MAX];
    if (!fetch_format_checked(source_file, sizeof(source_file), "cache path", d->alias,
                              manifest_path, d->line, "%s/SOURCE", cache_dir)) {
        if (have_scratch)
            remove_tree(scratch_dir);
        return 0;
    }
    if (path_kind(cache_dir) == 1 && path_kind(source_file) == 2) {
        char stored[80];
        if (!read_cached_checksum(cache_dir, stored, sizeof(stored))) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': cached entry '%s' is missing its checksum", d->alias, key);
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
        printf("cached=%s source=%s version=%s checksum=%s cache=%s lock=%s\n", d->alias, src_key,
               commit, got, cache_rel, lock_state);
        return 1;
    }

    /* 6. 材料化：复用 scratch（短 rev 已克隆）或全新 `git clone` 到 <key>.tmp-<pid>。 */
    if (!mkdir_p(deps_root)) {
        diag_error(manifest_path, d->line, 0, "dependency '%s': cannot create cache directory '%s'",
                   d->alias, deps_root);
        if (have_scratch)
            remove_tree(scratch_dir);
        return 0;
    }

    char tmp_dir[FETCH_PATH_MAX];
    if (!fetch_format_checked(tmp_dir, sizeof(tmp_dir), "cache path", d->alias, manifest_path,
                              d->line, "%s/%s.tmp-%d", deps_root, key, fetch_pid())) {
        if (have_scratch)
            remove_tree(scratch_dir);
        return 0;
    }

    char materialized[FETCH_PATH_MAX];
    char out[8192];
    if (have_scratch) {
        snprintf(materialized, sizeof(materialized), "%s", scratch_dir);
    } else {
        snprintf(materialized, sizeof(materialized), "%s", tmp_dir);
        remove_tree(tmp_dir);
        int rc = git_clone(tool, url, tmp_dir, out, sizeof(out));
        if (rc != 0) {
            diag_error(manifest_path, d->line, 0, "dependency '%s': git clone '%s' failed: %s",
                       d->alias, url, git_err(rc, out));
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
                   "dependency '%s': git revision '%s' not found in '%s'", d->alias, commit, url);
        remove_tree(materialized);
        return 0;
    }

    /* 8. checkout 落工作树（分离 HEAD）。 */
    int co_rc = git_checkout(tool, materialized, commit, out, sizeof(out));
    if (co_rc != 0) {
        diag_error(manifest_path, d->line, 0, "dependency '%s': git checkout '%s' failed: %s",
                   d->alias, commit, git_err(co_rc, out));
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
    if (!fetch_format_checked(source_file, sizeof(source_file), "cache path", d->alias,
                              manifest_path, d->line, "%s/SOURCE", materialized)) {
        remove_tree(materialized);
        return 0;
    }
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
            diag_error(manifest_path, d->line, 0, "cache entry '%s' appeared concurrently", key);
        else
            diag_error(manifest_path, d->line, 0, "failed to commit cache entry '%s' (errno %d)",
                       key, commit_errno);
        remove_tree(materialized);
        return 0;
    }

    printf("fetched=%s source=%s version=%s checksum=%s cache=%s lock=%s\n", d->alias, src_key,
           commit, got, cache_rel, lock_state);
    return 1;
}

int fetch_deps(const Manifest *m, const LockFile *lf, const char *manifest_path,
               const char *registry_root) {
    char base[FETCH_PATH_MAX];
    if (!fetch_check_len(manifest_path, sizeof(base), "manifest path", NULL, NULL, 0))
        return 0;
    manifest_dir(manifest_path, base, sizeof(base));

    char regroot[FETCH_PATH_MAX];
    if (registry_root && *registry_root) {
        if (!fetch_check_len(registry_root, sizeof(regroot), "registry root", NULL, NULL, 0))
            return 0;
        snprintf(regroot, sizeof(regroot), "%s", registry_root);
    } else if (!join_path(regroot, sizeof(regroot), base, "registry")) {
        diag_error(NULL, 0, 0, "registry root is too long");
        return 0;
    }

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
            if (!fetch_one_git(base, d, &spec, lf, manifest_path, NULL))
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
            diag_error(manifest_path, d->line, 0, "dependency '%s': path '%s' is too long",
                       d->alias, spec.path);
            ok = 0;
            depspec_free(&spec);
            continue;
        }
        if (!checksum_is_dir(full)) {
            diag_error(manifest_path, d->line, 0, "dependency '%s': path '%s' is not a directory",
                       d->alias, spec.path);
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
            diag_error(manifest_path, d->line, 0, "dependency '%s': source key is too long",
                       d->alias);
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
        printf("fetched=%s source=%s version=- checksum=%s cache=- lock=%s\n", d->alias, key, got,
               lock_state);
        depspec_free(&spec);
    }
    return ok;
}

/* 获取闭包中的单个已求解条目。缓存始终属于根项目，path 则相对于声明方。 */
int fetch_closure_item(const DepSpec *spec, const char *version, const char *alias,
                       const char *decl_path, int line, const char *root_path,
                       const char *registry_root, const LockFile *lf, char *commit) {
    char base[FETCH_PATH_MAX];
    if (!fetch_check_len(root_path, sizeof(base), "manifest path", NULL, NULL, 0))
        return 0;
    manifest_dir(root_path, base, sizeof(base));
    char regroot[FETCH_PATH_MAX];
    if (registry_root && *registry_root) {
        if (!fetch_check_len(registry_root, sizeof(regroot), "registry root", NULL, NULL, 0))
            return 0;
        snprintf(regroot, sizeof(regroot), "%s", registry_root);
    } else if (!join_path(regroot, sizeof(regroot), base, "registry")) {
        diag_error(NULL, 0, 0, "registry root is too long");
        return 0;
    }
    ManifestDep dep;
    dep.alias = (char *)alias;
    dep.spec = NULL;
    dep.line = line;
    DepSpec selected = *spec;
    if (spec->scheme == DEPSPEC_REGISTRY) {
        selected.version_req = (char *)version;
        return fetch_one_registry(base, regroot, &dep, &selected, lf, decl_path);
    }
    if (spec->scheme == DEPSPEC_GIT)
        return fetch_one_git(base, &dep, &selected, lf, decl_path, commit);
    if (spec->scheme == DEPSPEC_PATH) {
        /* 路径相对于声明方，不使用根项目缓存目录。 */
        char raw[FETCH_PATH_MAX];
        int n = snprintf(raw, sizeof(raw), "path:%s", spec->path);
        if (n < 0 || (size_t)n >= sizeof(raw)) {
            diag_error(decl_path, line, 0, "dependency '%s': path is too long", alias);
            return 0;
        }
        dep.spec = raw;
        Manifest one;
        manifest_init(&one);
        one.deps = &dep;
        one.dep_count = 1;
        return fetch_deps(&one, lf, decl_path, registry_root);
    }
    return 0;
}
