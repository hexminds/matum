/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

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

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "checksum.h"
#include "depspec.h"
#include "platform/platform.h"
#include "resolve.h"
#include "semver.h"
#include "utils.h"

#define RESOLVE_PATH_MAX 2048
#define RESOLVE_KEY_MAX 1024

/* 检长格式化（TC-0146）：超限清空 dst 并经 diag_error 报错返回 0，禁止 snprintf 静默截断。 */
static int resolve_format_checked(char *dst, size_t cap, const char *what, const char *label,
                                  const char *path, int line, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(dst, cap, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= cap) {
        dst[0] = '\0';
        diag_error(path, line, 0, "%s for '%s' is too long (%d bytes, limit %zu bytes)", what,
                   label, n < 0 ? 0 : n, cap - 1);
        return 0;
    }
    return 1;
}

/* 版本串检长写入输出缓冲（BUG-046）：超限经 diag_error 报错并返回 0，禁止静默截断。 */
static int write_version_out(const char *package_id, const DepOrigin *origin, const char *ver,
                             char *out, size_t cap) {
    size_t len = strlen(ver);
    if (len >= cap) {
        diag_error(origin->path, origin->line, 0,
                   "version string for '%s' is too long (%zu bytes, limit %zu bytes)", package_id,
                   len, cap - 1);
        return 0;
    }
    memcpy(out, ver, len + 1);
    return 1;
}

/* ---- 锁查找 ----------------------------------------------------------------- */

/* 重复 source 的统一诊断（与 depverify.c 的 ADR-0019 D4 口径一致）。 */
static int dup_source_error(const LockFile *lf, int match_index, const char *key,
                            const char *lock_path) {
    int line = (lf && match_index >= 0) ? lf->packages[match_index].line : 0;
    diag_error(lock_path, line, 0, "two lock entries share source '%s'", key);
    return 0;
}

/* 在锁里按 source 精确查找，返回下标或 -1；重复 source 返回 -2（SL-05）。 */
int resolve_lock_find(const LockFile *lf, const char *key) {
    if (!lf)
        return -1;
    int hit = -1;
    for (int i = 0; i < lf->count; i++) {
        if (strcmp(lf->packages[i].source, key) == 0) {
            if (hit >= 0)
                return -2;
            hit = i;
        }
    }
    return hit;
}

/* 带诊断的锁查找：唯一命中或未找到返回 1，重复 source 报统一文案并返回 0。 */
int resolve_lock_find_checked(const LockFile *lf, const char *key, const char *lock_path,
                              int *out_index) {
    int hit = resolve_lock_find(lf, key);
    if (hit == -2) {
        int seen = 0, second = -1;
        for (int i = 0; lf && i < lf->count; i++) {
            if (strcmp(lf->packages[i].source, key) == 0 && ++seen == 2) {
                second = i;
                break;
            }
        }
        return dup_source_error(lf, second, key, lock_path);
    }
    if (out_index)
        *out_index = hit;
    return 1;
}

/* 构建 git:<url> 锁查找键；超限返回 0（不截断，由调用方决定诊断或按未命中处理）。 */
static int git_lock_key(const char *url, char *out, size_t cap) {
    int n = snprintf(out, cap, "git:%s", url);
    return n > 0 && (size_t)n < cap;
}

/* 在锁里按「git:<url> + '#'」前缀匹配；重复 source 返回 -2，找不到返回 -1。 */
static int lock_find_git_key(const LockFile *lf, const char *key) {
    if (!lf)
        return -1;
    size_t klen = strlen(key);
    int hit = -1;
    for (int i = 0; i < lf->count; i++) {
        const char *src = lf->packages[i].source;
        if (strncmp(src, key, klen) == 0 && src[klen] == '#') {
            if (hit >= 0)
                return -2;
            hit = i;
        }
    }
    return hit;
}

/* 锁条目查找：git:<url>#<40hex> 按「前缀 + 分隔符」匹配 URL；找不到返回 -1，
 * 重复返回 -2（SL-05）。键超限时返回 -1（不静默截断；带诊断版报长度错误）。 */
int resolve_lock_find_git(const LockFile *lf, const char *url) {
    char key[RESOLVE_KEY_MAX];
    if (!git_lock_key(url, key, sizeof(key)))
        return -1;
    return lock_find_git_key(lf, key);
}

/* git 锁查找带诊断版：键超限/重复 source 报错并返回 0，否则返回 1。 */
int resolve_lock_find_git_checked(const LockFile *lf, const char *url, const char *lock_path,
                                  int *out_index) {
    char key[RESOLVE_KEY_MAX];
    if (!resolve_format_checked(key, sizeof(key), "source key", url, lock_path, 0, "git:%s", url))
        return 0;
    int hit = lock_find_git_key(lf, key);
    if (hit == -2) {
        int seen = 0, second = -1;
        for (int i = 0; lf && i < lf->count; i++) {
            const char *src = lf->packages[i].source;
            if (strncmp(src, key, strlen(key)) == 0 && src[strlen(key)] == '#' && ++seen == 2) {
                second = i;
                break;
            }
        }
        return dup_source_error(lf, second, key, lock_path);
    }
    if (out_index)
        *out_index = hit;
    return 1;
}

/* ---- 候选枚举（registry） ----------------------------------------------------- */

typedef struct {
    char **items;
    int count;
    int cap;
} StrList;

/* SL-06：候选在枚举期只解析一次 SemVer，选择循环不再反复 semver_parse。 */
typedef struct {
    char *name;
    SemVer ver;
} Candidate;

typedef struct {
    Candidate *items;
    int count;
    int cap;
} CandidateList;

static void str_list_init(StrList *sl) {
    sl->items = NULL;
    sl->count = 0;
    sl->cap = 0;
}

static void str_list_free(StrList *sl) {
    for (int i = 0; i < sl->count; i++)
        free(sl->items[i]);
    free(sl->items);
    str_list_init(sl);
}

static void str_list_add(StrList *sl, const char *name) {
    if (sl->count == sl->cap) {
        int ncap = sl->cap ? sl->cap * 2 : 8;
        char **nn = (char **)realloc(sl->items, (size_t)ncap * sizeof(char *));
        if (!nn)
            return;
        sl->items = nn;
        sl->cap = ncap;
    }
    sl->items[sl->count] = strdup(name);
    if (!sl->items[sl->count])
        return;
    sl->count++;
}

static void candidates_init(CandidateList *cl) {
    cl->items = NULL;
    cl->count = 0;
    cl->cap = 0;
}

static void candidates_free(CandidateList *cl) {
    for (int i = 0; i < cl->count; i++) {
        free(cl->items[i].name);
        semver_free(&cl->items[i].ver);
    }
    free(cl->items);
    candidates_init(cl);
}

static void candidates_add(CandidateList *cl, const char *name, SemVer *ver) {
    if (cl->count == cl->cap) {
        int ncap = cl->cap ? cl->cap * 2 : 8;
        Candidate *nn = (Candidate *)realloc(cl->items, (size_t)ncap * sizeof(Candidate));
        if (!nn)
            return;
        cl->items = nn;
        cl->cap = ncap;
    }
    Candidate *dst = &cl->items[cl->count];
    dst->name = strdup(name);
    if (!dst->name)
        return;
    dst->ver = *ver;
    ver->prerelease = NULL; /* 所有权移入候选列表 */
    cl->count++;
}

static int name_cmp(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static int candidate_cmp(const void *a, const void *b) {
    const Candidate *x = (const Candidate *)a;
    const Candidate *y = (const Candidate *)b;
    return strcmp(x->name, y->name);
}

/* 把目录名列表格式化为 "[v1, v2, ...]"，供 ADR-0042 D8 诊断追加。 */
static void format_list(char **items, int count, char *out, size_t cap) {
    size_t off = 0;
    if (cap == 0)
        return;
    out[0] = '\0';
    for (int i = 0; i < count; i++) {
        int n = snprintf(out + off, cap - off, "%s%s", i ? ", " : "[", items[i]);
        if (n < 0 || (size_t)n >= cap - off) {
            out[cap - 1] = '\0';
            return;
        }
        off += (size_t)n;
    }
    int n = snprintf(out + off, cap - off, "]");
    if (n < 0 || (size_t)n >= cap - off)
        out[cap - 1] = '\0';
}

static void format_candidates(const CandidateList *cl, char *out, size_t cap) {
    if (cap == 0)
        return;
    size_t off = 0;
    out[0] = '\0';
    for (int i = 0; i < cl->count; i++) {
        int n = snprintf(out + off, cap - off, "%s%s", i ? ", " : "[", cl->items[i].name);
        if (n < 0 || (size_t)n >= cap - off) {
            out[cap - 1] = '\0';
            return;
        }
        off += (size_t)n;
    }
    int n = snprintf(out + off, cap - off, "]");
    if (n < 0 || (size_t)n >= cap - off)
        out[cap - 1] = '\0';
}

typedef struct {
    CandidateList *list;
    StrList *visible;
} EnumCtx;

static int enum_cb(const char *name, int is_dir, int is_symlink, void *ctx) {
    EnumCtx *e = (EnumCtx *)ctx;
    if (!is_dir)
        return 1;                   /* 只收目录；文件跳过 */
    str_list_add(e->visible, name); /* 全部可见目录名（含非版本目录），供 D8 诊断 */
    if (is_symlink)
        return 1; /* 候选只收真实目录 */
    SemVer v;
    if (!semver_parse(name, &v))
        return 1; /* 非版本形状目录忽略，不报错 */
    candidates_add(e->list, name, &v);
    semver_free(&v);
    return 1;
}

/* 枚举 <regroot>/<id>/ 下一级子目录中形如 MAJOR.MINOR.PATCH[-pre] 的版本目录，
 * 按目录名 UTF-8 字节序升序返回；visible 收集全部可见目录名（D8 诊断）。
 * 目录不存在/打不开时列表为空（调用方报「无合法版本」）；路径拼接超限报诊断并返回 0。 */
static int enumerate_candidates(const char *regroot, const char *id, CandidateList *list,
                                StrList *visible, const DepOrigin *origin) {
    char dir[RESOLVE_PATH_MAX];
    if (!resolve_format_checked(dir, sizeof(dir), "registry path", id, origin->path, origin->line,
                                "%s/%s", regroot, id))
        return 0;
    EnumCtx ctx;
    ctx.list = list;
    ctx.visible = visible;
    if (!platform_list_dir(dir, enum_cb, &ctx))
        return 1;
    qsort(list->items, (size_t)list->count, sizeof(Candidate), candidate_cmp);
    qsort(visible->items, (size_t)visible->count, sizeof(char *), name_cmp);
    return 1;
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
                           const DepOrigin *origins, int member_count, const LockFile *lf,
                           const char *regroot, char *out_version, size_t version_cap,
                           char *out_checksum, size_t checksum_cap) {
    int n = member_count;
    const DepOrigin *first = &origins[0];

    /* 锁优先：锁含该 id 条目 → 锁版本须满足全部约束（「*」由锁钉住，恒满足）。 */
    if (lf) {
        char src_key[RESOLVE_KEY_MAX];
        if (!resolve_format_checked(src_key, sizeof(src_key), "source key", package_id, first->path,
                                    first->line, "registry:%s", package_id))
            return 0;
        int li = -1;
        if (!resolve_lock_find_checked(lf, src_key, NULL, &li))
            return 0;
        if (li >= 0) {
            const char *lv = lf->packages[li].version;
            for (int k = 0; k < n; k++) {
                const DepSpec *s = members[k];
                if (!s->version_req || strcmp(s->version_req, "*") == 0)
                    continue;
                int sat = s->has_range ? semver_range_accepts_exact(&s->range, lv)
                                       : (strcmp(s->version_req, lv) == 0);
                if (!sat) {
                    diag_error(origins[k].path, origins[k].line, 0,
                               "locked version '%s' for '%s' does not satisfy constraint '%s'", lv,
                               package_id, s->version_req);
                    return 0;
                }
            }
            if (!write_version_out(package_id, first, lv, out_version, version_cap))
                return 0;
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

    /* 枚举候选与全部可见目录名（ADR-0042 D3 / D8）。 */
    CandidateList cand;
    StrList visible;
    candidates_init(&cand);
    str_list_init(&visible);
    if (!enumerate_candidates(regroot, package_id, &cand, &visible, first)) {
        str_list_free(&visible);
        candidates_free(&cand);
        return 0;
    }
    if (cand.count == 0) {
        char list_buf[RESOLVE_PATH_MAX];
        format_list(visible.items, visible.count, list_buf, sizeof(list_buf));
        diag_error(first->path, first->line, 0,
                   "no published version found for '%s'; visible entries: %s", package_id,
                   list_buf);
        str_list_free(&visible);
        candidates_free(&cand);
        return 0;
    }

    /* 可行集（约束求交）内择优（就高不就低），复用枚举期已解析的 SemVer。 */
    int best = -1;
    for (int i = 0; i < cand.count; i++) {
        int sat = 1;
        for (int k = 0; k < n && sat; k++) {
            const DepSpec *s = members[k];
            sat = s->has_range ? semver_range_matches(&s->range, &cand.items[i].ver)
                               : (strcmp(s->version_req, cand.items[i].name) == 0);
        }
        if (!sat)
            continue;
        if (best < 0 || semver_compare(&cand.items[i].ver, &cand.items[best].ver) > 0)
            best = i;
    }

    if (best < 0) {
        char list_buf[RESOLVE_PATH_MAX];
        format_candidates(&cand, list_buf, sizeof(list_buf));
        if (n == 1) {
            const DepSpec *s = members[0];
            diag_error(first->path, first->line, 0,
                       "no candidate version for '%s' satisfies '%s'; candidates: %s", package_id,
                       s->version_req, list_buf);
        } else {
            char buf[RESOLVE_KEY_MAX];
            join_constraints(members, n, buf, sizeof(buf));
            diag_error(first->path, first->line, 0,
                       "version conflict for '%s': constraints [%s] have no common candidate; "
                       "candidates: %s",
                       package_id, buf, list_buf);
        }
        str_list_free(&visible);
        candidates_free(&cand);
        return 0;
    }

    const char *chosen = cand.items[best].name;
    if (!write_version_out(package_id, first, chosen, out_version, version_cap)) {
        str_list_free(&visible);
        candidates_free(&cand);
        return 0;
    }

    /* 无锁求解路径的 checksum 按 ADR-0019 D3 口径复算源树摘要。 */
    char vdir[RESOLVE_PATH_MAX];
    if (!resolve_format_checked(vdir, sizeof(vdir), "package path", package_id, first->path,
                                first->line, "%s/%s/%s", regroot, package_id, chosen)) {
        str_list_free(&visible);
        candidates_free(&cand);
        return 0;
    }
    char hex[65];
    if (!checksum_tree(vdir, hex)) {
        str_list_free(&visible);
        candidates_free(&cand);
        return 0;
    }
    snprintf(out_checksum, checksum_cap, "sha256:%s", hex);

    str_list_free(&visible);
    candidates_free(&cand);
    return 1;
}
