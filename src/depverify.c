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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "depverify.h"
#include "depspec.h"
#include "semver.h"
#include "utils.h"

#define DEPVERIFY_KEY_MAX 1024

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

int depverify_check(const Manifest *m, const LockFile *lf,
                    const char *manifest_path, const char *lock_path) {
    int ok = 1;
    int spec_failed = 0; /* spec 非法时不再扫锁：无法判断哪些锁条目才是「多余」的 */
    int *matched = (int *)calloc((size_t)(lf->count > 0 ? lf->count : 1), sizeof(int));
    if (!matched)
        return 0;

    for (int i = 0; i < m->dep_count; i++) {
        const ManifestDep *d = &m->deps[i];
        DepSpec spec;
        if (!depspec_parse(d->spec, d->alias, manifest_path, d->line, &spec)) {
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

        int hit = -1, hit2 = -1, hits = 0;
        for (int j = 0; j < lf->count; j++) {
            char lkey[DEPVERIFY_KEY_MAX];
            lock_source_key(lf->packages[j].source, lkey, sizeof(lkey));
            if (strcmp(lkey, key) == 0) {
                hits++;
                if (hit < 0)
                    hit = j;
                else if (hit2 < 0)
                    hit2 = j;
            }
        }

        if (hits == 0) {
            diag_error(manifest_path, d->line, 0,
                       "dependency '%s' has no entry in the lock file (source '%s')",
                       d->alias, key);
            ok = 0;
            depspec_free(&spec);
            continue;
        }
        if (hits > 1) {
            diag_error(lock_path, lf->packages[hit2].line, 0,
                       "two lock entries share source '%s'", key);
            ok = 0;
            depspec_free(&spec);
            continue;
        }

        const LockPackage *pkg = &lf->packages[hit];
        if (spec.scheme == DEPSPEC_REGISTRY && spec.version_req &&
            strcmp(spec.version_req, "*") != 0) {
            int satisfied;
            if (spec.has_range)
                satisfied = semver_range_accepts_exact(&spec.range, pkg->version);
            else
                satisfied = (strcmp(spec.version_req, pkg->version) == 0);
            if (!satisfied) {
                if (spec.has_range) {
                    diag_error(manifest_path, d->line, 0,
                               "locked version '%s' for '%s' does not satisfy constraint '%s'",
                               pkg->version, spec.package_id, spec.version_req);
                } else {
                    diag_error(manifest_path, d->line, 0,
                               "dependency '%s' requires version '%s' but the lock pins '%s'",
                               d->alias, spec.version_req, pkg->version);
                }
                ok = 0;
                depspec_free(&spec);
                continue;
            }
        }

        printf("dep=%s source=%s version=%s\n", d->alias, key,
               spec.scheme == DEPSPEC_REGISTRY ? pkg->version : "-");
        matched[hit] = 1;
        depspec_free(&spec);
    }

    if (!spec_failed) {
        for (int j = 0; j < lf->count; j++) {
            if (matched[j])
                continue;
            diag_error(lock_path, lf->packages[j].line, 0,
                       "lock entry '%s' is not required by the manifest",
                       lf->packages[j].source);
            ok = 0;
        }
    }

    if (ok)
        printf("verified=%d\n", m->dep_count);
    free(matched);
    return ok;
}
