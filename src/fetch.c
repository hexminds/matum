/* fetch.c — ADR-0020 D1/D3 依赖获取编排（TC-0034）
 *
 * 本文件只做三件事：
 *   1. 把清单里每条依赖的 spec 解析成「源码在哪」；
 *   2. `path:` 分支按 D1 原地引用（不复制），复算源树摘要（ADR-0019 D3 口径）；
 *   3. 按 D3 与锁比对，逐条输出。
 *
 * 不做的事（ADR-0020 D7）：联网、调外部 git、建缓存目录、写锁、版本求解、依赖树递归。
 * `registry:` / `git:` 在这里显式报未实现，而不是静默跳过——静默跳过会让
 * `--fetch` 看起来成功却什么都没取到。 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fetch.h"
#include "checksum.h"
#include "depspec.h"
#include "utils.h"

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
 * path: 依赖的 source 在锁里是原形（local:<rel>），不涉及 git 截 rev 的归一化。 */
static int lock_find(const LockFile *lf, const char *key) {
    for (int i = 0; i < lf->count; i++) {
        if (strcmp(lf->packages[i].source, key) == 0)
            return i;
    }
    return -1;
}

int fetch_deps(const Manifest *m, const LockFile *lf, const char *manifest_path) {
    char base[FETCH_PATH_MAX];
    manifest_dir(manifest_path, base, sizeof(base));

    int ok = 1;
    for (int i = 0; i < m->dep_count; i++) {
        const ManifestDep *d = &m->deps[i];
        DepSpec spec;
        if (!depspec_parse(d->spec, d->alias, manifest_path, d->line, &spec)) {
            ok = 0;
            continue;
        }

        if (spec.scheme == DEPSPEC_REGISTRY || spec.scheme == DEPSPEC_GIT) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s': fetching '%s' sources is not implemented yet "
                       "(ADR-0020 D1; only 'path:' is available)",
                       d->alias,
                       spec.scheme == DEPSPEC_REGISTRY ? "registry:" : "git:");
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
