/* resolve.c — ADR-0042 D3–D7 依赖版本求解器（TC-0137 / TC-0138）
 *
 * 本文件只做一件事：求解 registry: 依赖的选定版本——
 *   1. 候选来自本地镜像 <root>/<id>/<ver>/ 的版本目录，按目录名 UTF-8 字节序升序；
 *   2. 三层算法：锁优先 → 约束求交 → 就高不就低（ADR-0042 D4）；
 *   3. path:/git: 依赖不参与版本求解，由闭包层（src/depclosure.c）按 spec 解析结果原样列为已选定。
 *
 * 选定结果交回调用方（TC-0138 起由闭包层持有）；不写任何文件（不写 matum.lock，
 * ADR-0019 D5 / ADR-0020 D7）。依赖树递归属 ADR-0043，由闭包层实现。
 *
 * checksum 无锁求解时按 ADR-0019 D3 口径复算（源树摘要），锁命中时取锁值。 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "checksum.h"
#include "depspec.h"
#include "resolve.h"
#include "semver.h"
#include "utils.h"
#include "platform/platform.h"

#define RESOLVE_PATH_MAX 2048
#define RESOLVE_KEY_MAX 1024

/* ---- 锁查找 ----------------------------------------------------------------- */

/* 在锁里按 source 精确查找，返回下标或 -1（path:/registry: 的 source 在锁里是原形）。 */
int resolve_lock_find(const LockFile *lf, const char *key) {
    if (!lf)
        return -1;
    for (int i = 0; i < lf->count; i++) {
        if (strcmp(lf->packages[i].source, key) == 0)
            return i;
    }
    return -1;
}

/* git: 清单 source 是 git:<url>，锁里是 git:<url>#<40hex>，按前缀+分隔符匹配。 */
int resolve_lock_find_git(const LockFile *lf, const char *url) {
    if (!lf)
        return -1;
    char key[RESOLVE_KEY_MAX];
    snprintf(key, sizeof(key), "git:%s", url);
    size_t klen = strlen(key);
    for (int i = 0; i < lf->count; i++) {
        const char *src = lf->packages[i].source;
        if (strncmp(src, key, klen) == 0 && src[klen] == '#')
            return i;
    }
    return -1;
}

/* ---- 候选枚举（registry） ----------------------------------------------------- */

typedef struct {
    char **names;
    int count;
    int cap;
} CandidateList;

static void candidates_init(CandidateList *cl) {
    cl->names = NULL;
    cl->count = 0;
    cl->cap = 0;
}

static void candidates_free(CandidateList *cl) {
    for (int i = 0; i < cl->count; i++)
        free(cl->names[i]);
    free(cl->names);
    cl->names = NULL;
    cl->count = 0;
    cl->cap = 0;
}

static void candidates_add(CandidateList *cl, const char *name) {
    if (cl->count == cl->cap) {
        int ncap = cl->cap ? cl->cap * 2 : 8;
        char **nn = (char **)realloc(cl->names, (size_t)ncap * sizeof(char *));
        if (!nn)
            return;
        cl->names = nn;
        cl->cap = ncap;
    }
    cl->names[cl->count] = strdup(name);
    if (!cl->names[cl->count])
        return;
    cl->count++;
}

static int name_cmp(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

typedef struct {
    CandidateList *list;
} EnumCtx;

static int enum_cb(const char *name, int is_dir, int is_symlink, void *ctx) {
    EnumCtx *e = (EnumCtx *)ctx;
    if (!is_dir || is_symlink)
        return 1; /* 只收真实目录；文件/符号链接跳过 */
    SemVer v;
    if (!semver_parse(name, &v))
        return 1; /* 非版本形状目录忽略，不报错 */
    semver_free(&v);
    candidates_add(e->list, name);
    return 1;
}

/* 枚举 <regroot>/<id>/ 下一级子目录中形如 MAJOR.MINOR.PATCH[-pre] 的版本目录，
 * 按目录名 UTF-8 字节序升序返回。目录不存在/打不开时列表为空（调用方报「无合法版本」）。 */
static void enumerate_candidates(const char *regroot, const char *id, CandidateList *list) {
    char dir[RESOLVE_PATH_MAX];
    snprintf(dir, sizeof(dir), "%s/%s", regroot, id);
    EnumCtx ctx;
    ctx.list = list;
    if (!platform_list_dir(dir, enum_cb, &ctx))
        return;
    qsort(list->names, (size_t)list->count, sizeof(char *), name_cmp);
}

/* ---- 约束串（冲突诊断用，ADR-0043 D6：相同约束去重显示） --------------------- */

/* 把各成员的约束串拼成 "a, b, c"；相同约束只显示一次（求解仍按全集交集）。 */
static void join_constraints(DepSpec *const *members, int member_count, char *out, size_t cap) {
    size_t off = 0;
    out[0] = '\0';
    for (int i = 0; i < member_count; i++) {
        const char *req = members[i]->version_req ? members[i]->version_req : "*";
        int dup = 0;
        for (int k = 0; k < i; k++) {
            const char *prev = members[k]->version_req ? members[k]->version_req : "*";
            if (strcmp(prev, req) == 0) {
                dup = 1;
                break;
            }
        }
        if (dup)
            continue;
        int n = snprintf(out + off, cap - off, "%s%s", off == 0 ? "" : ", ", req);
        if (n < 0 || (size_t)n >= cap - off) {
            out[cap - 1] = '\0';
            return;
        }
        off += (size_t)n;
    }
}

/* ---- 求解入口 ---------------------------------------------------------------- */

/* 求解一个 registry 分组：锁优先 → 约束求交 → 就高不就低。失败经 diag_error 报错返回 0。 */
int resolve_solve_registry(const char *package_id, DepSpec *const *members,
                            const DepOrigin *origins, int member_count,
                            const LockFile *lf, const char *regroot,
                            char *out_version, size_t version_cap,
                            char *out_checksum, size_t checksum_cap) {
    int n = member_count;
    const DepOrigin *first = &origins[0];

    /* 锁优先：锁含该 id 条目 → 锁版本须满足全部约束（「*」由锁钉住，恒满足）。 */
    if (lf) {
        char src_key[RESOLVE_KEY_MAX];
        snprintf(src_key, sizeof(src_key), "registry:%s", package_id);
        int li = resolve_lock_find(lf, src_key);
        if (li >= 0) {
            const char *lv = lf->packages[li].version;
            for (int k = 0; k < n; k++) {
                const DepSpec *s = members[k];
                if (!s->version_req || strcmp(s->version_req, "*") == 0)
                    continue;
                int sat = s->has_range
                              ? semver_range_accepts_exact(&s->range, lv)
                              : (strcmp(s->version_req, lv) == 0);
                if (!sat) {
                    diag_error(origins[k].path, origins[k].line, 0,
                               "locked version '%s' for '%s' does not satisfy constraint '%s'",
                               lv, package_id, s->version_req);
                    return 0;
                }
            }
            snprintf(out_version, version_cap, "%s", lv);
            snprintf(out_checksum, checksum_cap, "%s", lf->packages[li].checksum);
            return 1;
        }
    }

    /* 无锁：「*」无锁钉住即失败。 */
    for (int k = 0; k < n; k++) {
        const DepSpec *s = members[k];
        if (s->version_req && strcmp(s->version_req, "*") == 0) {
            diag_error(origins[k].path, origins[k].line, 0,
                       "cannot resolve version '*' without a lock entry for '%s'", package_id);
            return 0;
        }
    }

    /* 枚举候选。 */
    CandidateList cand;
    candidates_init(&cand);
    enumerate_candidates(regroot, package_id, &cand);
    if (cand.count == 0) {
        diag_error(first->path, first->line, 0, "no published version found for '%s'",
                   package_id);
        candidates_free(&cand);
        return 0;
    }

    /* 可行集（约束求交）内择优（就高不就低）。 */
    const char *best = NULL;
    for (int i = 0; i < cand.count; i++) {
        const char *cv = cand.names[i];
        int sat = 1;
        for (int k = 0; k < n && sat; k++) {
            const DepSpec *s = members[k];
            sat = s->has_range ? semver_range_accepts_exact(&s->range, cv)
                               : (strcmp(s->version_req, cv) == 0);
        }
        if (!sat)
            continue;
        if (!best) {
            best = cv;
            continue;
        }
        SemVer a, b;
        if (semver_parse(best, &a) && semver_parse(cv, &b)) {
            if (semver_compare(&b, &a) > 0)
                best = cv;
            semver_free(&a);
            semver_free(&b);
        }
    }

    if (!best) {
        if (n == 1) {
            const DepSpec *s = members[0];
            diag_error(first->path, first->line, 0,
                       "no candidate version for '%s' satisfies '%s'", package_id,
                       s->version_req);
        } else {
            char buf[RESOLVE_KEY_MAX];
            join_constraints(members, n, buf, sizeof(buf));
            diag_error(first->path, first->line, 0,
                       "version conflict for '%s': constraints [%s] have no common candidate",
                       package_id, buf);
        }
        candidates_free(&cand);
        return 0;
    }

    snprintf(out_version, version_cap, "%s", best);

    /* 无锁求解路径的 checksum 按 ADR-0019 D3 口径复算源树摘要。 */
    char vdir[RESOLVE_PATH_MAX];
    snprintf(vdir, sizeof(vdir), "%s/%s/%s", regroot, package_id, best);
    char hex[65];
    if (!checksum_tree(vdir, hex)) {
        candidates_free(&cand);
        return 0;
    }
    snprintf(out_checksum, checksum_cap, "sha256:%s", hex);

    candidates_free(&cand);
    return 1;
}
