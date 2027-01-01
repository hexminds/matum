/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* depverify.c — ADR-0019 D4 清单与锁文件一致性校验（TC-0033）
 *
 * 判定四件事（D4 原文：缺条目、多条目、版本不满足、source 不匹配）：
 *   1. 清单每条依赖都能在锁里找到同 source 的条目；
 *   2. 锁里每条条目都被某条依赖命中（不允许多余条目）；
 *   3. registry 依赖的锁钉住版本满足清单约束（`*` 接受任意；精确版本要求相等；
 *      范围表达式用 ADR-0042 的匹配判定，TC-0137）；
 *   4. 同一 source 在锁里出现两次即歧义，报错。
 *
 * 不做的事（D5）：获取、校验和比对、锁写入。 */

#include "depverify.h"
#include "depgraph.h"
#include "depspec.h"
#include "platform/platform.h"
#include "semver.h"
#include "sha256.h"
#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEPVERIFY_KEY_MAX 1024
#define DVERR(...)                                                                                 \
    do {                                                                                           \
        if (!quiet)                                                                                \
            diag_error(__VA_ARGS__);                                                               \
    } while (0)

/* 归一化键（path:X→local:X 等）由 depspec_source_key 统一提供，避免两处漂移。 */

/* 锁 source 归一化：git:<url>#<rev> 截掉 rev（清单里的 rev 只是来源锚点，D1）。 */
static void lock_source_key(const char *source, char *out, size_t cap) {
    if (strncmp(source, "git:", 4) == 0) {
        const char *hash = strchr(source + 4, '#');
        size_t len = hash ? (size_t)(hash - source) : strlen(source);
        if (len >= cap)
            len = cap - 1;
        memcpy(out, source, len);
        out[len] = '\0';
        return;
    }
    snprintf(out, cap, "%s", source);
}

#define VERIFY_PATH_MAX 2048

typedef struct {
    Manifest manifest;
    char path[VERIFY_PATH_MAX];
    int parent;
    int lock_index;
    int owned;
} VerifyPackage;

static void verify_dir(const char *path, char *out, size_t cap) {
    snprintf(out, cap, "%s", path);
    char *slash = strrchr(out, '\\');
    char *other = strrchr(out, '/');
    if (other && (!slash || other > slash))
        slash = other;
    if (slash)
        *slash = '\0';
    else
        snprintf(out, cap, ".");
}

static int verify_package_path(const DepSpec *spec, const LockPackage *pkg, const char *decl_path,
                               const char *root_dir, const char *registry_root, char *out,
                               size_t cap) {
    char base[VERIFY_PATH_MAX];
    verify_dir(decl_path, base, sizeof(base));
    int n = -1;
    if (spec->scheme == DEPSPEC_PATH) {
        n = snprintf(out, cap, "%s/%s/matum.toml", base, spec->path);
    } else if (spec->scheme == DEPSPEC_REGISTRY) {
        char registry[VERIFY_PATH_MAX];
        if (registry_root && *registry_root)
            snprintf(registry, sizeof(registry), "%s", registry_root);
        else
            snprintf(registry, sizeof(registry), "%s/registry", root_dir);
        n = snprintf(out, cap, "%s/%s/%s/matum.toml", registry, spec->package_id, pkg->version);
    } else if (spec->scheme == DEPSPEC_GIT) {
        const char *commit = strchr(pkg->source + 4, '#');
        if (!commit)
            return 0;
        char seed[DEPVERIFY_KEY_MAX + 128];
        n = snprintf(seed, sizeof(seed), "git:%s\n%s", spec->url, commit + 1);
        if (n < 0 || (size_t)n >= sizeof(seed))
            return 0;
        char hex[65];
        sha256_hex((const unsigned char *)seed, strlen(seed), hex);
        n = snprintf(out, cap, "%s/.matum/deps/git-%.16s/matum.toml", root_dir, hex);
    }
    return n >= 0 && (size_t)n < cap;
}

static int depverify_run(const Manifest *m, const LockFile *lf, const char *manifest_path,
                         const char *lock_path, const char *registry_root, int quiet) {
    int ok = 1, spec_failed = 0, verified = 0;
    int *matched = (int *)calloc((size_t)(lf->count > 0 ? lf->count : 1), sizeof(int));
    size_t capacity = (size_t)lf->count + 1;
    VerifyPackage *queue = (VerifyPackage *)calloc(capacity, sizeof(VerifyPackage));
    if (!matched || !queue) {
        free(matched);
        free(queue);
        return 0;
    }
    char root_dir[VERIFY_PATH_MAX];
    verify_dir(manifest_path, root_dir, sizeof(root_dir));
    queue[0].manifest = *m;
    snprintf(queue[0].path, sizeof(queue[0].path), "%s", manifest_path);
    queue[0].parent = -1;
    queue[0].lock_index = -1;
    size_t count = 1;
    DepGraph graph = {0};
    for (size_t q = 0; q < count; q++) {
        /* 队列容量由锁条目数限定，每个锁条目最多入队一次。 */
        VerifyPackage *current = &queue[q];
        const Manifest *manifest = &current->manifest;
        const char *path = current->path;
        for (int i = 0; i < manifest->dep_count; i++) {
            const ManifestDep *d = &manifest->deps[i];
            DepSpec spec;
            if (!depspec_parse(d->spec, d->alias, path, d->line, &spec)) {
                ok = 0;
                spec_failed = 1;
                continue;
            }
            char key[DEPVERIFY_KEY_MAX];
            if (!depspec_source_key(&spec, key, sizeof(key))) {
                depspec_free(&spec);
                ok = 0;
                spec_failed = 1;
                continue;
            }
            int hit = -1, hit2 = -1;
            for (int j = 0; j < lf->count; j++) {
                char lkey[DEPVERIFY_KEY_MAX];
                lock_source_key(lf->packages[j].source, lkey, sizeof(lkey));
                if (strcmp(lkey, key) == 0) {
                    if (hit < 0)
                        hit = j;
                    else if (hit2 < 0)
                        hit2 = j;
                }
            }
            if (hit < 0) {
                DVERR(path, d->line, 0,
                      "dependency '%s' has no entry in the lock file (source '%s')", d->alias, key);
                ok = 0;
                depspec_free(&spec);
                continue;
            }
            if (hit2 >= 0) {
                DVERR(lock_path, lf->packages[hit2].line, 0, "two lock entries share source '%s'",
                      key);
                ok = 0;
                depspec_free(&spec);
                continue;
            }
            const LockPackage *pkg = &lf->packages[hit];
            if (spec.scheme == DEPSPEC_REGISTRY && spec.version_req &&
                strcmp(spec.version_req, "*") != 0) {
                int satisfied = spec.has_range
                                    ? semver_range_accepts_exact(&spec.range, pkg->version)
                                    : strcmp(spec.version_req, pkg->version) == 0;
                if (!satisfied) {
                    if (spec.has_range)
                        DVERR(path, d->line, 0,
                              "locked version '%s' for '%s' does not satisfy constraint '%s'",
                              pkg->version, spec.package_id, spec.version_req);
                    else
                        DVERR(path, d->line, 0,
                              "dependency '%s' requires version '%s' but the lock pins '%s'",
                              d->alias, spec.version_req, pkg->version);
                    ok = 0;
                    depspec_free(&spec);
                    continue;
                }
            }
            int *cycle = NULL, cycle_count = 0;
            int edge =
                depgraph_add(&graph, current->lock_index, hit, lf->count, &cycle, &cycle_count);
            if (edge <= 0) {
                if (edge == 0) {
                    char chain[VERIFY_PATH_MAX];
                    size_t off = 0;
                    chain[0] = '\0';
                    for (int k = 0; k < cycle_count; k++) {
                        int n = snprintf(chain + off, sizeof(chain) - off, "%s%s", k ? " -> " : "",
                                         lf->packages[cycle[k]].name);
                        if (n < 0 || (size_t)n >= sizeof(chain) - off)
                            break;
                        off += (size_t)n;
                    }
                    DVERR(path, d->line, 0, "circular dependency detected: %s", chain);
                }
                free(cycle);
                ok = 0;
                depspec_free(&spec);
                continue;
            }
            if (!quiet)
                printf("dep=%s source=%s version=%s\n", d->alias, key,
                       spec.scheme == DEPSPEC_REGISTRY ? pkg->version : "-");
            if (!matched[hit]) {
                matched[hit] = 1;
                verified++;
                char child_path[VERIFY_PATH_MAX];
                if (!verify_package_path(&spec, pkg, path, root_dir, registry_root, child_path,
                                         sizeof(child_path))) {
                    DVERR(path, d->line, 0, "cannot locate manifest for dependency '%s'", d->alias);
                    ok = 0;
                    spec_failed = 1;
                } else if (platform_path_kind(child_path) == 2) {
                    Manifest child;
                    if (!manifest_parse(child_path, &child)) {
                        ok = 0;
                        spec_failed = 1;
                    } else if (strcmp(child.id, pkg->name) != 0 ||
                               strcmp(child.version, pkg->version) != 0) {
                        DVERR(child_path, child.id_line, 0,
                              "manifest identity '%s@%s' does not match lock '%s@%s'", child.id,
                              child.version, pkg->name, pkg->version);
                        manifest_free(&child);
                        ok = 0;
                    } else {
                        VerifyPackage *entry = &queue[count++];
                        entry->manifest = child;
                        snprintf(entry->path, sizeof(entry->path), "%s", child_path);
                        entry->parent = (int)q;
                        entry->lock_index = hit;
                        entry->owned = 1;
                    }
                }
            }
            depspec_free(&spec);
        }
    }
    if (!spec_failed) {
        for (int j = 0; j < lf->count; j++) {
            if (!matched[j]) {
                DVERR(lock_path, lf->packages[j].line, 0,
                      "lock entry '%s' is not required by the manifest", lf->packages[j].source);
                ok = 0;
            }
        }
    }
    if (ok && !quiet)
        printf("verified=%d\n", verified);
    for (size_t q = 1; q < count; q++)
        if (queue[q].owned)
            manifest_free(&queue[q].manifest);
    free(queue);
    free(matched);
    free(graph.edges);
    return ok;
}

int depverify_check(const Manifest *m, const LockFile *lf, const char *manifest_path,
                    const char *lock_path, const char *registry_root) {
    return depverify_run(m, lf, manifest_path, lock_path, registry_root, 0);
}

int depverify_check_quiet(const Manifest *m, const LockFile *lf, const char *manifest_path,
                          const char *lock_path, const char *registry_root) {
    return depverify_run(m, lf, manifest_path, lock_path, registry_root, 1);
}

/* ADR-0045 D6：只读锁判定，不求解（不比对版本约束）、不获取、不写锁。
 * 用锁条目做 BFS 展开，逐条确认归一化 source 在锁中存在；缺条目锚在声明行。 */
int depverify_frozen(const Manifest *m, const LockFile *lf, const char *manifest_path,
                     const char *lock_path, const char *registry_root) {
    int ok = 1;
    (void)lock_path;
    int *matched = (int *)calloc((size_t)(lf->count > 0 ? lf->count : 1), sizeof(int));
    size_t capacity = (size_t)lf->count + 1;
    VerifyPackage *queue = (VerifyPackage *)calloc(capacity, sizeof(VerifyPackage));
    if (!matched || !queue) {
        free(matched);
        free(queue);
        return 0;
    }
    char root_dir[VERIFY_PATH_MAX];
    verify_dir(manifest_path, root_dir, sizeof(root_dir));
    queue[0].manifest = *m;
    snprintf(queue[0].path, sizeof(queue[0].path), "%s", manifest_path);
    queue[0].parent = -1;
    queue[0].lock_index = -1;
    size_t count = 1;
    for (size_t q = 0; q < count && ok; q++) {
        VerifyPackage *current = &queue[q];
        const Manifest *manifest = &current->manifest;
        const char *path = current->path;
        for (int i = 0; i < manifest->dep_count; i++) {
            const ManifestDep *d = &manifest->deps[i];
            DepSpec spec;
            if (!depspec_parse(d->spec, d->alias, path, d->line, &spec)) {
                ok = 0;
                break;
            }
            char key[DEPVERIFY_KEY_MAX];
            if (!depspec_source_key(&spec, key, sizeof(key))) {
                depspec_free(&spec);
                ok = 0;
                break;
            }
            int hit = -1;
            for (int j = 0; j < lf->count; j++) {
                char lkey[DEPVERIFY_KEY_MAX];
                lock_source_key(lf->packages[j].source, lkey, sizeof(lkey));
                if (strcmp(lkey, key) == 0) {
                    hit = j;
                    break;
                }
            }
            if (hit < 0) {
                const char *id = spec.scheme == DEPSPEC_REGISTRY ? spec.package_id
                                 : spec.scheme == DEPSPEC_PATH   ? spec.path
                                                                 : spec.url;
                diag_error(path, d->line, 0, "no lock entry for '%s'", id ? id : key);
                ok = 0;
                depspec_free(&spec);
                break;
            }
            if (matched[hit]) {
                depspec_free(&spec);
                continue;
            }
            matched[hit] = 1;
            char child_path[VERIFY_PATH_MAX];
            if (!verify_package_path(&spec, &lf->packages[hit], path, root_dir, registry_root,
                                     child_path, sizeof(child_path))) {
                diag_error(path, d->line, 0, "cannot locate manifest for dependency '%s'",
                           d->alias);
                ok = 0;
                depspec_free(&spec);
                break;
            }
            if (platform_path_kind(child_path) == 2) {
                Manifest child;
                if (!manifest_parse(child_path, &child)) {
                    ok = 0;
                    depspec_free(&spec);
                    break;
                }
                VerifyPackage *entry = &queue[count++];
                entry->manifest = child;
                snprintf(entry->path, sizeof(entry->path), "%s", child_path);
                entry->parent = (int)q;
                entry->lock_index = hit;
                entry->owned = 1;
            }
            depspec_free(&spec);
        }
    }
    for (size_t q = 1; q < count; q++)
        if (queue[q].owned)
            manifest_free(&queue[q].manifest);
    free(queue);
    free(matched);
    return ok;
}
