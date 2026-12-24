/* resolve.c — ADR-0042 D3–D7 依赖求解器与 --resolve 只读输出（TC-0137）
 *
 * 本文件做三件事：
 *   1. registry: 依赖按「锁优先 → 约束求交 → 就高不就低」三层求解选定版本
 *      （候选来自本地镜像 `<root>/<id>/<ver>/` 的版本目录，按目录名 UTF-8 字节序升序）；
 *   2. path:/git: 依赖不参与版本求解，按其 spec 解析结果原样列为已选定；
 *   3. 逐条打印选定结果（resolved=…），只打印、不写任何文件（不写 matum.lock）。
 *
 * 不做的事：写锁（ADR-0019 D5 / ADR-0020 D7）、获取源码、校验源码、依赖树递归
 * （D9）。checksum 无锁求解时按 ADR-0019 D3 口径复算（源树摘要），锁命中时取锁值。 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "resolve.h"
#include "checksum.h"
#include "depspec.h"
#include "semver.h"
#include "utils.h"
#include "platform/platform.h"

#define RESOLVE_PATH_MAX 2048
#define RESOLVE_KEY_MAX 1024

/* ---- 路径与锁查找辅助（与 fetch.c 同口径） ---------------------------------- */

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

/* 在锁里按 source 精确查找，返回下标或 -1（path:/registry: 的 source 在锁里是原形）。 */
static int lock_find(const LockFile *lf, const char *key) {
    for (int i = 0; i < lf->count; i++) {
        if (strcmp(lf->packages[i].source, key) == 0)
            return i;
    }
    return -1;
}

/* git: 清单 source 是 git:<url>，锁里是 git:<url>#<40hex>，按前缀+分隔符匹配。 */
static int lock_find_git(const LockFile *lf, const char *url) {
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

static int candidates_add(CandidateList *cl, const char *name) {
    if (cl->count == cl->cap) {
        int ncap = cl->cap ? cl->cap * 2 : 8;
        char **nn = (char **)realloc(cl->names, (size_t)ncap * sizeof(char *));
        if (!nn)
            return 0;
        cl->names = nn;
        cl->cap = ncap;
    }
    cl->names[cl->count] = strdup(name);
    if (!cl->names[cl->count])
        return 0;
    cl->count++;
    return 1;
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

/* ---- 分组与求解 -------------------------------------------------------------- */

typedef struct {
    char *package_id;             /* owned */
    char src_key[RESOLVE_KEY_MAX]; /* registry:<id> */
    int *members;                  /* m->deps 下标，按清单顺序 */
    int member_count;
    int member_cap;
    int resolved;                  /* 1 = 已成功求解 */
    char version[128];
    char checksum[80];
} RegGroup;

/* 每个依赖的选定结果（path:/git: 直接填；registry: 分组求解后回填）。 */
typedef struct {
    char id[RESOLVE_KEY_MAX];
    char version[128];
    char checksum[80];
    char src_key[RESOLVE_KEY_MAX];
    int ok;
} ResolvedInfo;

/* 求解一个 registry 分组：锁优先 → 约束求交 → 就高不就低。失败经 diag_error 报错返回 0。 */
static int solve_registry_group(RegGroup *g, const Manifest *m, const DepSpec *specs,
                                const LockFile *lf, const char *manifest_path,
                                const char *regroot) {
    int n = g->member_count;
    int first = g->members[0];

    /* 锁优先：锁含该 id 条目 → 锁版本须满足全部约束（`*` 由锁钉住，恒满足）。 */
    if (lf) {
        int li = lock_find(lf, g->src_key);
        if (li >= 0) {
            const char *lv = lf->packages[li].version;
            for (int k = 0; k < n; k++) {
                int di = g->members[k];
                const DepSpec *s = &specs[di];
                if (strcmp(s->version_req, "*") == 0)
                    continue;
                int sat = s->has_range
                              ? semver_range_accepts_exact(&s->range, lv)
                              : (strcmp(s->version_req, lv) == 0);
                if (!sat) {
                    diag_error(manifest_path, m->deps[di].line, 0,
                               "locked version '%s' for '%s' does not satisfy constraint '%s'",
                               lv, g->package_id, s->version_req);
                    return 0;
                }
            }
            snprintf(g->version, sizeof(g->version), "%s", lv);
            snprintf(g->checksum, sizeof(g->checksum), "%s", lf->packages[li].checksum);
            g->resolved = 1;
            return 1;
        }
    }

    /* 无锁：`*` 无锁钉住即失败。 */
    for (int k = 0; k < n; k++) {
        int di = g->members[k];
        const DepSpec *s = &specs[di];
        if (strcmp(s->version_req, "*") == 0) {
            diag_error(manifest_path, m->deps[di].line, 0,
                       "cannot resolve version '*' without a lock entry for '%s'",
                       g->package_id);
            return 0;
        }
    }

    /* 枚举候选。 */
    CandidateList cand;
    candidates_init(&cand);
    enumerate_candidates(regroot, g->package_id, &cand);
    if (cand.count == 0) {
        diag_error(manifest_path, m->deps[first].line, 0,
                   "no published version found for '%s'", g->package_id);
        candidates_free(&cand);
        return 0;
    }

    /* 可行集（约束求交）内择优（就高不就低）。 */
    const char *best = NULL;
    for (int i = 0; i < cand.count; i++) {
        const char *cv = cand.names[i];
        int sat = 1;
        for (int k = 0; k < n && sat; k++) {
            const DepSpec *s = &specs[g->members[k]];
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
            const DepSpec *s = &specs[g->members[0]];
            diag_error(manifest_path, m->deps[g->members[0]].line, 0,
                       "no candidate version for '%s' satisfies '%s'",
                       g->package_id, s->version_req);
        } else {
            char buf[RESOLVE_KEY_MAX];
            size_t off = 0;
            for (int k = 0; k < n; k++) {
                const DepSpec *s = &specs[g->members[k]];
                int r = snprintf(buf + off, sizeof(buf) - off, "%s%s",
                                 k == 0 ? "" : ", ", s->version_req);
                if (r < 0 || (size_t)r >= sizeof(buf) - off) {
                    off = sizeof(buf) - 1;
                    break;
                }
                off += (size_t)r;
            }
            diag_error(manifest_path, m->deps[first].line, 0,
                       "version conflict for '%s': constraints [%s] have no common candidate",
                       g->package_id, buf);
        }
        candidates_free(&cand);
        return 0;
    }

    snprintf(g->version, sizeof(g->version), "%s", best);

    /* 无锁求解路径的 checksum 按 ADR-0019 D3 口径复算源树摘要。 */
    char vdir[RESOLVE_PATH_MAX];
    snprintf(vdir, sizeof(vdir), "%s/%s/%s", regroot, g->package_id, best);
    char hex[65];
    if (!checksum_tree(vdir, hex)) {
        candidates_free(&cand);
        return 0;
    }
    snprintf(g->checksum, sizeof(g->checksum), "sha256:%s", hex);

    g->resolved = 1;
    candidates_free(&cand);
    return 1;
}

/* ---- path:/git: 直填结果 ----------------------------------------------------- */

static void resolve_path_dep(const DepSpec *s, const LockFile *lf, const char *base,
                             ResolvedInfo *out) {
    depspec_source_key(s, out->src_key, sizeof(out->src_key));
    snprintf(out->id, sizeof(out->id), "%s", s->path);
    snprintf(out->version, sizeof(out->version), "-");
    int li = lf ? lock_find(lf, out->src_key) : -1;
    if (li >= 0) {
        snprintf(out->checksum, sizeof(out->checksum), "%s", lf->packages[li].checksum);
    } else {
        char full[RESOLVE_PATH_MAX];
        char hex[65];
        if (join_path(full, sizeof(full), base, s->path) && checksum_is_dir(full) &&
            checksum_tree(full, hex))
            snprintf(out->checksum, sizeof(out->checksum), "sha256:%s", hex);
        else
            snprintf(out->checksum, sizeof(out->checksum), "-");
    }
    out->ok = 1;
}

static void resolve_git_dep(const DepSpec *s, const LockFile *lf, ResolvedInfo *out) {
    depspec_source_key(s, out->src_key, sizeof(out->src_key));
    snprintf(out->id, sizeof(out->id), "%s", s->url);
    int li = lf ? lock_find_git(lf, s->url) : -1;
    if (s->rev)
        snprintf(out->version, sizeof(out->version), "%s", s->rev);
    else if (li >= 0)
        snprintf(out->version, sizeof(out->version), "%s", lf->packages[li].version);
    else
        snprintf(out->version, sizeof(out->version), "-");
    if (li >= 0)
        snprintf(out->checksum, sizeof(out->checksum), "%s", lf->packages[li].checksum);
    else
        snprintf(out->checksum, sizeof(out->checksum), "-");
    out->ok = 1;
}

/* ---- 入口 -------------------------------------------------------------------- */

int resolve_deps(const Manifest *m, const LockFile *lf, const char *manifest_path,
                 const char *registry_root) {
    int ok = 1;
    int n = m->dep_count;
    int result = 0;

    char base[RESOLVE_PATH_MAX];
    manifest_dir(manifest_path, base, sizeof(base));

    char regroot[RESOLVE_PATH_MAX];
    if (registry_root && *registry_root)
        snprintf(regroot, sizeof(regroot), "%s", registry_root);
    else
        join_path(regroot, sizeof(regroot), base, "registry");

    DepSpec *specs = (DepSpec *)calloc((size_t)(n > 0 ? n : 1), sizeof(DepSpec));
    int *parsed = (int *)calloc((size_t)(n > 0 ? n : 1), sizeof(int));
    int *dep_group = (int *)malloc((size_t)(n > 0 ? n : 1) * sizeof(int));
    ResolvedInfo *out = (ResolvedInfo *)calloc((size_t)(n > 0 ? n : 1), sizeof(ResolvedInfo));
    RegGroup *groups = NULL;
    int group_count = 0, group_cap = 0;

    if (!specs || !parsed || !dep_group || !out)
        goto done;

    for (int i = 0; i < n; i++) {
        depspec_init(&specs[i]);
        dep_group[i] = -1;
        parsed[i] = depspec_parse(m->deps[i].spec, m->deps[i].alias, manifest_path,
                                  m->deps[i].line, &specs[i]);
        if (!parsed[i])
            ok = 0;
    }

    for (int i = 0; i < n; i++) {
        if (!parsed[i])
            continue;
        DepSpec *s = &specs[i];
        if (s->scheme == DEPSPEC_REGISTRY) {
            int g = -1;
            for (int k = 0; k < group_count; k++) {
                if (strcmp(groups[k].package_id, s->package_id) == 0) {
                    g = k;
                    break;
                }
            }
            if (g < 0) {
                if (group_count == group_cap) {
                    int ncap = group_cap ? group_cap * 2 : 8;
                    RegGroup *ng = (RegGroup *)realloc(groups, (size_t)ncap * sizeof(RegGroup));
                    if (!ng) {
                        ok = 0;
                        goto done;
                    }
                    groups = ng;
                    group_cap = ncap;
                }
                g = group_count++;
                RegGroup *grp = &groups[g];
                memset(grp, 0, sizeof(*grp));
                grp->package_id = strdup(s->package_id);
                if (!grp->package_id) {
                    ok = 0;
                    goto done;
                }
                if (!depspec_source_key(s, grp->src_key, sizeof(grp->src_key))) {
                    ok = 0;
                    goto done;
                }
            }
            RegGroup *grp = &groups[g];
            if (grp->member_count == grp->member_cap) {
                int ncap = grp->member_cap ? grp->member_cap * 2 : 4;
                int *nm = (int *)realloc(grp->members, (size_t)ncap * sizeof(int));
                if (!nm) {
                    ok = 0;
                    goto done;
                }
                grp->members = nm;
                grp->member_cap = ncap;
            }
            grp->members[grp->member_count++] = i;
            dep_group[i] = g;
        } else if (s->scheme == DEPSPEC_PATH) {
            resolve_path_dep(s, lf, base, &out[i]);
        } else if (s->scheme == DEPSPEC_GIT) {
            resolve_git_dep(s, lf, &out[i]);
        }
    }

    for (int g = 0; g < group_count; g++) {
        if (!solve_registry_group(&groups[g], m, specs, lf, manifest_path, regroot))
            ok = 0;
    }

    /* registry 结果回填（分组求解后）。 */
    for (int i = 0; i < n; i++) {
        if (!parsed[i])
            continue;
        DepSpec *s = &specs[i];
        if (s->scheme != DEPSPEC_REGISTRY)
            continue;
        RegGroup *grp = &groups[dep_group[i]];
        snprintf(out[i].id, sizeof(out[i].id), "%s", s->package_id);
        snprintf(out[i].src_key, sizeof(out[i].src_key), "%s", grp->src_key);
        if (grp->resolved) {
            snprintf(out[i].version, sizeof(out[i].version), "%s", grp->version);
            snprintf(out[i].checksum, sizeof(out[i].checksum), "%s", grp->checksum);
            out[i].ok = 1;
        }
    }

    {
        int printed = 0;
        for (int i = 0; i < n; i++) {
            if (!parsed[i] || !out[i].ok)
                continue;
            printf("resolved=%s id=%s version=%s source=%s checksum=%s\n",
                   m->deps[i].alias, out[i].id, out[i].version, out[i].src_key,
                   out[i].checksum);
            printed++;
        }
        if (ok)
            printf("resolved=%d\n", printed);
    }

    result = ok;

done:
    for (int g = 0; g < group_count; g++) {
        free(groups[g].package_id);
        free(groups[g].members);
    }
    free(groups);
    if (specs) {
        for (int i = 0; i < n; i++)
            depspec_free(&specs[i]);
    }
    free(specs);
    free(parsed);
    free(dep_group);
    free(out);
    return result;
}