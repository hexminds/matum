/* depclosure.c — ADR-0043 D1–D8 依赖闭包展开与 --resolve 闭包化输出（TC-0138）
 *
 * 闭包语义（ADR-0043 原文要点）：
 *   D1 清单可选双态：依赖包源码树根有 matum.toml → 身份以清单为准（id/version 取清单值）
 *      并强制一致性校验；无 matum.toml → 叶子，身份沿用 spec 归一化串，行为与 TC-0137 逐字节相同。
 *   D2 声明序 BFS 逐层展开；某包身份出现在当前节点的祖先链上 → circular dependency detected。
 *   D3 逐层求解：同层同 id 的约束取交集（ADR-0042 D4 三层算法）；跨层新约束必须满足已选定
 *      版本，否则报闭包冲突，**不回溯改选**。
 *   D4 身份一致性：registry 引用 id 必须等于清单 id；清单 version 必须等于选定版本。
 *   D5 同 id 单 source：同一包身份被不同 source 形态引用 → 报错。
 *   D6 闭包冲突在冲突行之后追加来源行：required by <alias-or-id> (<file>:<line>), ...
 *   D7 输出每包一行 resolved=<alias-or-id> id=<id> version=<v> source=<key> checksum=<c>，
 *      末尾 resolved=<n> 计闭包包数；只打印不落盘。
 *
 * TC-0139 扩展 --fetch 闭包；--verify-lock 在 depverify.c 校验已有清单。
 * TC-0141 扩展 --update-lock 闭包快照写入（ADR-0045 / ADR-0046）。属 C 前端编译驱动层；
 * 自举前端不参与（ADR-0043 C6 / ADR-0045 C6）。 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "checksum.h"
#include "depclosure.h"
#include "depgraph.h"
#include "depspec.h"
#include "fetch.h"
#include "manifest.h"
#include "resolve.h"
#include "semver.h"
#include "sha256.h"
#include "utils.h"
#include "platform/platform.h"

#define CL_PATH_MAX 2048
#define CL_KEY_MAX 1024
#define CL_ID_MAX 256
#define CL_VER_MAX 1024 /* BUG-046：与 CL_KEY_MAX 同量级；超限走诊断，禁止静默截断 */

/* 检长（BUG-046 / TC-0146）：超限经 diag_error 报错并返回 0，成功返回 1。
 * 文案统一 `<what> for '<label>' is too long (<n> bytes, limit <cap-1> bytes)`；
 * label 为 NULL 时省去 `for '<label>'`（全局参数类错误）。 */
static int cl_check_len(const char *src, size_t cap, const char *what, const char *label,
                        const char *path, int line) {
    size_t len = strlen(src);
    if (len >= cap) {
        if (label)
            diag_error(path, line, 0, "%s for '%s' is too long (%zu bytes, limit %zu bytes)",
                       what, label, len, cap - 1);
        else
            diag_error(path, line, 0, "%s is too long (%zu bytes, limit %zu bytes)", what, len,
                       cap - 1);
        return 0;
    }
    return 1;
}

/* 检长拷贝（BUG-046 / TC-0146）：源码里任何固定缓冲都不得用 snprintf 静默截断。 */
static int cl_copy_checked(char *dst, size_t cap, const char *src, const char *what,
                           const char *label, const char *path, int line) {
    if (!cl_check_len(src, cap, what, label, path, line))
        return 0;
    memcpy(dst, src, strlen(src) + 1);
    return 1;
}

/* 检长格式化：超限清空 dst 并按同文案诊断。 */
static int cl_format_checked(char *dst, size_t cap, const char *what, const char *label,
                             const char *path, int line, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(dst, cap, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= cap) {
        dst[0] = '\0';
        if (label)
            diag_error(path, line, 0, "%s for '%s' is too long (%d bytes, limit %zu bytes)",
                       what, label, n < 0 ? 0 : n, cap - 1);
        else
            diag_error(path, line, 0, "%s is too long (%d bytes, limit %zu bytes)", what,
                       n < 0 ? 0 : n, cap - 1);
        return 0;
    }
    return 1;
}

/* 版本串检长写入（BUG-046）：文案 `version string for '<label>' ...` 逐字节不变。 */
static int cl_copy_version(char *dst, size_t cap, const char *src, const char *label,
                           const char *path, int line) {
    return cl_copy_checked(dst, cap, src, "version string", label, path, line);
}

/* 闭包中的一个包实例。identity 是 D1 的「包身份」，id 是输出用的包 id
 * （有清单时等于清单 id，否则是 spec 的目标串），key 是实例去重键。 */
typedef struct {
    char key[CL_KEY_MAX];
    char identity[CL_KEY_MAX];
    char id[CL_ID_MAX];
    char src_key[CL_KEY_MAX];
    char lock_name[CL_KEY_MAX];   /* ADR-0045 D2：锁 name */
    char lock_source[CL_KEY_MAX]; /* ADR-0045 D3：锁 source（git 带 #<40hex>） */
    char lock_version[CL_VER_MAX]; /* ADR-0046 D2：锁 version（无清单叶子为 "-"） */
    char version[CL_VER_MAX];
    char checksum[80];
    char alias[CL_ID_MAX];
    int parent;
    char decl_path[CL_PATH_MAX];
    int decl_line;
    char pkg_dir[CL_PATH_MAX];
} ClNode;

typedef struct {
    ClNode *items;
    int count;
    int cap;
} ClNodes;

/* 队列里的一条依赖声明（尚未求解）。spec 的所有权归本结构。 */
typedef struct {
    DepSpec spec;
    char origin_path[CL_PATH_MAX];
    int origin_line;
    char origin_alias[CL_ID_MAX];
    int parent;
    char base_dir[CL_PATH_MAX];
} ClPending;

/* 本层的 registry 分组：同 id 的多条约束在此汇合（D3）。 */
typedef struct {
    char package_id[CL_ID_MAX];
    int *members;
    int member_count;
    int member_cap;
    int done;
} LayerGroup;

typedef struct {
    const LockFile *lf;
    const char *regroot;
    const char *root_path;
    int fetching;
    int writing;
    const char *lock_path;
    LockFile out;
    DepGraph graph;
    ClNodes nodes;
    ClPending *next;
    int next_count;
    int next_cap;
    int ok;
} Ctx;

/* ---- 基础工具 --------------------------------------------------------------- */

static void cl_manifest_dir(const char *manifest_path, char *out, size_t cap) {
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

static int cl_join(char *out, size_t cap, const char *dir, const char *rel) {
    int n = snprintf(out, cap, "%s/%s", dir, rel);
    return n > 0 && (size_t)n < cap;
}

/* 约束是否被给定版本满足：'*' 恒满足（版本已由更早的一层选定）；
 * 范围用 ADR-0042 的判定；精确版本要求相等。 */
static int cl_satisfies(const DepSpec *s, const char *version) {
    if (!s->version_req || strcmp(s->version_req, "*") == 0)
        return 1;
    if (s->has_range)
        return semver_range_accepts_exact(&s->range, version);
    return strcmp(s->version_req, version) == 0;
}

/* ---- 节点表 ----------------------------------------------------------------- */

static int cl_node_add(ClNodes *ns, const ClNode *node) {
    if (ns->count == ns->cap) {
        int ncap = ns->cap ? ns->cap * 2 : 8;
        ClNode *tmp = (ClNode *)realloc(ns->items, (size_t)ncap * sizeof(ClNode));
        if (!tmp)
            return -1;
        ns->items = tmp;
        ns->cap = ncap;
    }
    ns->items[ns->count] = *node;
    return ns->count++;
}

/* 按输出用的包 id 找已有节点（D5 的判定依据是「包身份」，此处按 id 命中后
 * 再比对 source 形态）。 */
static int cl_find_by_id(const ClNodes *ns, const char *id) {
    for (int i = 0; i < ns->count; i++) {
        if (strcmp(ns->items[i].id, id) == 0)
            return i;
    }
    return -1;
}

static int cl_find_by_key(const ClNodes *ns, const char *key) {
    for (int i = 0; i < ns->count; i++) {
        if (strcmp(ns->items[i].key, key) == 0)
            return i;
    }
    return -1;
}

/* 依赖声明入口检长（TC-0146）：作为包 id 使用的 spec 目标串与源键不得超限。
 * 通过后，后续节点字段（id/src_key/identity/key/lock_source）由入口上界可证有界。 */
static int cl_validate_spec(const DepSpec *s, const char *alias, const char *path, int line) {
    if (s->scheme == DEPSPEC_REGISTRY) {
        if (s->package_id &&
            !cl_check_len(s->package_id, CL_ID_MAX, "package id", alias, path, line))
            return 0;
    } else if (s->scheme == DEPSPEC_PATH) {
        if (s->path && !cl_check_len(s->path, CL_ID_MAX, "dependency path", alias, path, line))
            return 0;
    } else if (s->scheme == DEPSPEC_GIT) {
        if (s->url && !cl_check_len(s->url, CL_ID_MAX, "git url", alias, path, line))
            return 0;
    }
    char key[CL_KEY_MAX];
    if (!depspec_source_key(s, key, sizeof(key))) {
        diag_error(path, line, 0, "source key for '%s' is too long", alias);
        return 0;
    }
    return 1;
}

/* ---- 队列 ------------------------------------------------------------------- */

static int cl_pending_push(ClPending **arr, int *count, int *cap, const DepSpec *spec,
                            const char *origin_path, int origin_line,
                            const char *origin_alias, int parent, const char *base_dir) {
    if (!cl_validate_spec(spec, origin_alias, origin_path, origin_line))
        return 0;
    if (*count == *cap) {
        int ncap = *cap ? *cap * 2 : 8;
        ClPending *tmp = (ClPending *)realloc(*arr, (size_t)ncap * sizeof(ClPending));
        if (!tmp)
            return 0;
        *arr = tmp;
        *cap = ncap;
    }
    ClPending *p = &(*arr)[*count];
    memset(p, 0, sizeof(*p));
    p->spec = *spec; /* 接管所有权 */
    snprintf(p->origin_path, sizeof(p->origin_path), "%s", origin_path);
    p->origin_line = origin_line;
    snprintf(p->origin_alias, sizeof(p->origin_alias), "%s", origin_alias);
    p->parent = parent;
    snprintf(p->base_dir, sizeof(p->base_dir), "%s", base_dir);
    (*count)++;
    return 1;
}

static void cl_pending_free(ClPending *arr, int count) {
    for (int i = 0; i < count; i++)
        depspec_free(&arr[i].spec);
    free(arr);
}

/* ---- 依赖包清单 ------------------------------------------------------------- */

/* 读依赖包源码树根的 matum.toml。返回 1 = 有清单且解析成功；0 = 无清单（叶子）；
 * -1 = 有清单但解析失败或路径超限（诊断已由 manifest_parse / cl_format_checked 给出）。 */
static int cl_load_manifest(const char *pkg_dir, char *out_path, size_t path_cap,
                             Manifest *out, const char *label, const char *path, int line) {
    if (!cl_format_checked(out_path, path_cap, "manifest path", label, path, line,
                           "%s/matum.toml", pkg_dir))
        return -1;
    if (platform_path_kind(out_path) != 2)
        return 0;
    if (!manifest_parse(out_path, out))
        return -1;
    return 1;
}

/* 把依赖包清单的 dependencies 变成下一层条目（声明方 = 该包自己）。 */
static int cl_push_pkg_deps(Ctx *ctx, int node_idx, const Manifest *pm, const char *pm_path) {
    ClNode *n = &ctx->nodes.items[node_idx];
    for (int i = 0; i < pm->dep_count; i++) {
        DepSpec spec;
        depspec_init(&spec);
        if (!depspec_parse(pm->deps[i].spec, pm->deps[i].alias, pm_path, pm->deps[i].line,
                           &spec)) {
            ctx->ok = 0;
            continue;
        }
        if (!cl_pending_push(&ctx->next, &ctx->next_count, &ctx->next_cap, &spec, pm_path,
                             pm->deps[i].line, n->id, node_idx, n->pkg_dir)) {
            depspec_free(&spec);
            ctx->ok = 0;
            return 0;
        }
    }
    return 1;
}

/* ---- 环检测（D2） ----------------------------------------------------------- */

/* 身份是否已在 node 的祖先链上；命中返回该祖先下标，否则 -1。 */
static int cl_chain_find(const ClNodes *ns, int node, const char *identity) {
    for (int i = node; i >= 0; i = ns->items[i].parent) {
        if (strcmp(ns->items[i].identity, identity) == 0)
            return i;
    }
    return -1;
}

/* node 的祖先链上是否出现 target 节点（跨层复用分支的环检测）。 */
static int cl_chain_has(const ClNodes *ns, int node, int target) {
    for (int i = node; i >= 0; i = ns->items[i].parent) {
        if (i == target)
            return 1;
    }
    return 0;
}

/* 环诊断文案：<id1> -> <id2> -> ... -> <id1>（首尾同包）。 */
static void cl_cycle_text(const ClNodes *ns, int ancestor, int node, char *out, size_t cap) {
    int chain[64];
    int n = 0;
    for (int i = node; i >= 0 && n < 64; i = ns->items[i].parent)
        chain[n++] = i;
    int k = -1;
    for (int i = 0; i < n; i++) {
        if (chain[i] == ancestor) {
            k = i;
            break;
        }
    }
    size_t off = 0;
    out[0] = '\0';
    if (k < 0)
        return;
    for (int i = k; i >= 0; i--) {
        int w = snprintf(out + off, cap - off, "%s%s", i == k ? "" : " -> ",
                         ns->items[chain[i]].id);
        if (w < 0 || (size_t)w >= cap - off)
            break;
        off += (size_t)w;
    }
    int w = snprintf(out + off, cap - off, " -> %s", ns->items[chain[k]].id);
    if (w > 0 && (size_t)w < cap - off)
        off += (size_t)w;
    out[off] = '\0';
}

/* ---- 冲突诊断（D3 / D6） ---------------------------------------------------- */

/* 闭包跨层冲突：已选版本与新约束无公共候选。 */
static void cl_cross_layer_conflict(Ctx *ctx, const ClNode *solved, const char *package_id,
                                    const DepSpec *spec, const ClPending *p) {
    char constraints[CL_KEY_MAX];
    snprintf(constraints, sizeof(constraints), "%s", solved->version);
    int w = snprintf(constraints + strlen(constraints), sizeof(constraints) - strlen(constraints),
                     ", %s", spec->version_req ? spec->version_req : "*");
    (void)w;

    diag_error(p->origin_path, p->origin_line, 0,
               "version conflict for '%s': constraints [%s] have no common candidate",
               package_id, constraints);
    diag_error(p->origin_path, p->origin_line, 0, "required by %s (%s:%d), %s (%s:%d)",
               solved->alias, solved->decl_path, solved->decl_line, p->origin_alias,
               p->origin_path, p->origin_line);
    ctx->ok = 0;
}

/* ---- 节点建立 --------------------------------------------------------------- */

static int cl_add_edge(Ctx *ctx, const ClPending *p, int target) {
    int *path = NULL, count = 0;
    int result = depgraph_add(&ctx->graph, p->parent, target, ctx->nodes.count, &path, &count);
    if (result < 0) {
        ctx->ok = 0;
        return 0;
    }
    if (result == 0) {
        char text[CL_KEY_MAX];
        size_t off = 0;
        text[0] = '\0';
        for (int i = 0; i < count; i++) {
            int n = snprintf(text + off, sizeof(text) - off, "%s%s",
                             i ? " -> " : "", ctx->nodes.items[path[i]].id);
            if (n < 0 || (size_t)n >= sizeof(text) - off)
                break;
            off += (size_t)n;
        }
        diag_error(p->origin_path, p->origin_line, 0, "circular dependency detected: %s", text);
        free(path);
        ctx->ok = 0;
        return 0;
    }
    return 1;
}

/* 校验并建立节点：环检测 → 同 id 多 source → 建节点。
 * 返回节点下标；失败返回 -1（诊断已报，ctx->ok 已清零）。 */
static int cl_commit_node(Ctx *ctx, const ClPending *p, const ClNode *candidate) {
    int anc = cl_chain_find(&ctx->nodes, p->parent, candidate->identity);
    if (anc >= 0) {
        char text[CL_KEY_MAX];
        cl_cycle_text(&ctx->nodes, anc, p->parent, text, sizeof(text));
        diag_error(p->origin_path, p->origin_line, 0, "circular dependency detected: %s", text);
        ctx->ok = 0;
        return -1;
    }

    int same = cl_find_by_id(&ctx->nodes, candidate->id);
    if (same >= 0 && strcmp(ctx->nodes.items[same].src_key, candidate->src_key) != 0) {
        diag_error(p->origin_path, p->origin_line, 0,
                   "package '%s' is resolved from multiple sources: '%s' vs '%s'", candidate->id,
                   ctx->nodes.items[same].src_key, candidate->src_key);
        ctx->ok = 0;
        return -1;
    }

    if (same >= 0) {
        cl_add_edge(ctx, p, same);
        return -2; /* 已展开的身份无需再次入队。 */
    }

    ClNode node = *candidate;
    snprintf(node.alias, sizeof(node.alias), "%s", p->origin_alias);
    node.parent = p->parent;
    snprintf(node.decl_path, sizeof(node.decl_path), "%s", p->origin_path);
    node.decl_line = p->origin_line;

    int idx = cl_node_add(&ctx->nodes, &node);
    if (idx < 0) {
        ctx->ok = 0;
        return -1;
    }
    if (!cl_add_edge(ctx, p, idx))
        return -1;
    return idx;
}

/* ---- 各类依赖的处理 --------------------------------------------------------- */

/* registry: 分组求解 + 身份校验（D3/D4）。 */
static void cl_handle_registry(Ctx *ctx, LayerGroup *g, ClPending *layer) {
    ClPending *first = &layer[g->members[0]];
    char src_key[CL_KEY_MAX];
    if (!cl_format_checked(src_key, sizeof(src_key), "source key", first->origin_alias,
                           first->origin_path, first->origin_line, "registry:%s",
                           g->package_id)) {
        ctx->ok = 0;
        return;
    }

    /* 跨层：闭包里已有同 id 的包？同 source 则复用（并校验约束），不同 source 则 D5 报错。 */
    int existing = cl_find_by_id(&ctx->nodes, g->package_id);
    if (existing >= 0) {
        ClPending *p = &layer[g->members[0]];

        /* 环检测（D2）：被引用的包已在当前节点的祖先链上。 */
        if (cl_chain_has(&ctx->nodes, p->parent, existing)) {
            char text[CL_KEY_MAX];
            cl_cycle_text(&ctx->nodes, existing, p->parent, text, sizeof(text));
            diag_error(p->origin_path, p->origin_line, 0, "circular dependency detected: %s",
                       text);
            ctx->ok = 0;
            return;
        }

        if (strcmp(ctx->nodes.items[existing].src_key, src_key) != 0) {
            diag_error(p->origin_path, p->origin_line, 0,
                       "package '%s' is resolved from multiple sources: '%s' vs '%s'",
                       g->package_id, ctx->nodes.items[existing].src_key, src_key);
            ctx->ok = 0;
            return;
        }
        for (int i = 0; i < g->member_count; i++) {
            ClPending *mp = &layer[g->members[i]];
            if (!cl_satisfies(&mp->spec, ctx->nodes.items[existing].version)) {
                cl_cross_layer_conflict(ctx, &ctx->nodes.items[existing], g->package_id,
                                        &mp->spec, mp);
                return;
            }
        }
        for (int i = 0; i < g->member_count; i++)
            if (!cl_add_edge(ctx, &layer[g->members[i]], existing))
                return;
        return; /* 复用已解节点。 */
    }

    /* 同层求解：约束取交集（ADR-0042 D4）。 */
    int n = g->member_count;
    DepSpec **members = (DepSpec **)calloc((size_t)(n > 0 ? n : 1), sizeof(DepSpec *));
    DepOrigin *origins = (DepOrigin *)calloc((size_t)(n > 0 ? n : 1), sizeof(DepOrigin));
    char version[CL_VER_MAX];
    char checksum[80];
    if (!members || !origins) {
        free(members);
        free(origins);
        ctx->ok = 0;
        return;
    }
    for (int i = 0; i < n; i++) {
        ClPending *p = &layer[g->members[i]];
        members[i] = &p->spec;
        origins[i].path = p->origin_path;
        origins[i].line = p->origin_line;
        origins[i].alias = p->origin_alias;
    }

    int li = -1;
    if (!resolve_lock_find_checked(ctx->lf, src_key, ctx->lock_path, &li)) {
        free(members);
        free(origins);
        ctx->ok = 0;
        return;
    }
    if (ctx->fetching && n == 1 && members[0]->version_req &&
        strcmp(members[0]->version_req, "*") == 0 && li < 0) {
        fetch_closure_item(&first->spec, "*", first->origin_alias, first->origin_path,
                           first->origin_line, ctx->root_path, ctx->regroot, ctx->lf, NULL);
        free(members);
        free(origins);
        ctx->ok = 0;
        return;
    }
    int solved;
    if (ctx->fetching && n == 1 && !members[0]->has_range &&
        members[0]->version_req && strcmp(members[0]->version_req, "*") != 0 &&
        li < 0) {
        /* 精确版本直接交给获取层，保留缺失源目录的既有诊断。 */
        if (!cl_copy_version(version, sizeof(version), members[0]->version_req,
                             g->package_id, layer[g->members[0]].origin_path,
                             layer[g->members[0]].origin_line)) {
            free(members);
            free(origins);
            ctx->ok = 0;
            return;
        }
        snprintf(checksum, sizeof(checksum), "-");
        solved = 1;
    } else {
        solved = resolve_solve_registry(g->package_id, members, origins, n, ctx->lf,
                                        ctx->regroot, version, sizeof(version), checksum,
                                        sizeof(checksum));
    }
    free(members);
    free(origins);
    if (!solved) {
        ctx->ok = 0;
        return;
    }

    if (ctx->fetching &&
        !fetch_closure_item(&first->spec, version, first->origin_alias, first->origin_path,
                            first->origin_line, ctx->root_path, ctx->regroot, ctx->lf, NULL)) {
        ctx->ok = 0;
        return;
    }

    /* 定位源码树并读清单（有清单则身份以清单为准，D4 强校验）。 */
    char pkg_dir[CL_PATH_MAX];
    if (!cl_format_checked(pkg_dir, sizeof(pkg_dir), "package path", g->package_id,
                           first->origin_path, first->origin_line, "%s/%s/%s", ctx->regroot,
                           g->package_id, version)) {
        ctx->ok = 0;
        return;
    }
    char pm_path[CL_PATH_MAX];
    Manifest pm;
    int has_manifest = cl_load_manifest(pkg_dir, pm_path, sizeof(pm_path), &pm, g->package_id,
                                        first->origin_path, first->origin_line);
    if (has_manifest < 0) {
        ctx->ok = 0;
        return;
    }
    if (has_manifest) {
        if (strcmp(pm.id, g->package_id) != 0) {
            diag_error(pm_path, pm.id_line, 0,
                       "referenced package id '%s' does not match manifest id '%s' (%s:%d)",
                       g->package_id, pm.id, pm_path, pm.id_line);
            ctx->ok = 0;
            manifest_free(&pm);
            return;
        }
        if (strcmp(pm.version, version) != 0) {
            diag_error(pm_path, pm.version_line, 0,
                       "manifest version '%s' does not match resolved version '%s' for '%s' (%s:%d)",
                       pm.version, version, g->package_id, pm_path, pm.version_line);
            ctx->ok = 0;
            manifest_free(&pm);
            return;
        }
    }

    ClPending *p0 = &layer[g->members[0]];
    /* id 已在入口检长（< CL_ID_MAX），registry 组合键上界 'spec:' + 'registry:' + 255 < CL_KEY_MAX。 */
    char id[CL_ID_MAX];
    char identity[CL_KEY_MAX];
    char key[CL_KEY_MAX];
    if (has_manifest) {
        snprintf(id, sizeof(id), "%s", pm.id);
        snprintf(identity, sizeof(identity), "id:%s", pm.id);
        snprintf(key, sizeof(key), "id:%s", pm.id);
    } else {
        snprintf(id, sizeof(id), "%s", g->package_id);
        snprintf(identity, sizeof(identity), "spec:%s", src_key);
        snprintf(key, sizeof(key), "spec:%s", src_key);
    }

    ClNode node;
    memset(&node, 0, sizeof(node));
    snprintf(node.key, sizeof(node.key), "%s", key);
    snprintf(node.identity, sizeof(node.identity), "%s", identity);
    snprintf(node.id, sizeof(node.id), "%s", id);
    snprintf(node.src_key, sizeof(node.src_key), "%s", src_key);
    snprintf(node.lock_name, sizeof(node.lock_name), "%s", id);
    snprintf(node.lock_source, sizeof(node.lock_source), "%s", src_key);
    snprintf(node.lock_version, sizeof(node.lock_version), "%s", version);
    snprintf(node.version, sizeof(node.version), "%s", version);
    snprintf(node.checksum, sizeof(node.checksum), "%s", checksum);
    snprintf(node.pkg_dir, sizeof(node.pkg_dir), "%s", pkg_dir);

    int idx = cl_commit_node(ctx, p0, &node);
    if (idx < 0) {
        if (has_manifest)
            manifest_free(&pm);
        return;
    }
    for (int i = 1; i < g->member_count; i++)
        if (!cl_add_edge(ctx, &layer[g->members[i]], idx)) {
            if (has_manifest)
                manifest_free(&pm);
            return;
        }
    if (has_manifest) {
        if (!cl_push_pkg_deps(ctx, idx, &pm, pm_path))
            manifest_free(&pm);
        else
            manifest_free(&pm);
    }
}

/* path: 依赖：原地引用，摘要复算；清单可选（D1）。 */
static void cl_handle_path(Ctx *ctx, ClPending *p) {
    char full[CL_PATH_MAX];
    if (!cl_join(full, sizeof(full), p->base_dir, p->spec.path)) {
        diag_error(p->origin_path, p->origin_line, 0, "dependency path '%s' is too long",
                   p->spec.path);
        ctx->ok = 0;
        return;
    }
    if (!checksum_is_dir(full)) {
        diag_error(p->origin_path, p->origin_line, 0, "dependency '%s': path '%s' is not a directory",
                   p->origin_alias, p->spec.path);
        ctx->ok = 0;
        return;
    }

    char hex[65];
    if (!checksum_tree(full, hex)) {
        ctx->ok = 0;
        return;
    }
    char checksum[80];
    snprintf(checksum, sizeof(checksum), "sha256:%s", hex);

    char src_key[CL_KEY_MAX];
    if (!depspec_source_key(&p->spec, src_key, sizeof(src_key))) {
        diag_error(p->origin_path, p->origin_line, 0, "source key for '%s' is too long",
                   p->origin_alias);
        ctx->ok = 0;
        return;
    }
    int li = -1;
    if (!resolve_lock_find_checked(ctx->lf, src_key, ctx->lock_path, &li)) {
        ctx->ok = 0;
        return;
    }
    if (li >= 0)
        snprintf(checksum, sizeof(checksum), "%s", ctx->lf->packages[li].checksum);

    char pm_path[CL_PATH_MAX];
    Manifest pm;
    int has_manifest = cl_load_manifest(full, pm_path, sizeof(pm_path), &pm, p->origin_alias,
                                        p->origin_path, p->origin_line);
    if (has_manifest < 0) {
        ctx->ok = 0;
        return;
    }

    char id[CL_ID_MAX];
    char identity[CL_KEY_MAX];
    char key[CL_KEY_MAX];
    char version[CL_VER_MAX];
    if (has_manifest) {
        if (!cl_copy_checked(id, sizeof(id), pm.id, "package id", p->origin_alias, pm_path,
                             pm.id_line) ||
            !cl_format_checked(identity, sizeof(identity), "package identity", p->origin_alias,
                               pm_path, pm.id_line, "id:%s", pm.id) ||
            !cl_format_checked(key, sizeof(key), "package key", p->origin_alias, pm_path,
                               pm.id_line, "id:%s@%s", pm.id, full)) {
            ctx->ok = 0;
            manifest_free(&pm);
            return;
        }
        if (!cl_copy_version(version, sizeof(version), pm.version, pm.id, pm_path,
                             pm.version_line)) {
            ctx->ok = 0;
            manifest_free(&pm);
            return;
        }
    } else {
        /* spec.path 已在入口检长（< CL_ID_MAX）；full/src_key 由 cl_join / 入口上界可证有界。 */
        snprintf(id, sizeof(id), "%s", p->spec.path);
        if (!cl_format_checked(identity, sizeof(identity), "package identity", p->origin_alias,
                               p->origin_path, p->origin_line, "spec:%s", src_key) ||
            !cl_format_checked(key, sizeof(key), "package key", p->origin_alias,
                               p->origin_path, p->origin_line, "spec:%s@%s", src_key, full)) {
            ctx->ok = 0;
            return;
        }
        memcpy(version, "-", 2);
    }

    ClNode node;
    memset(&node, 0, sizeof(node));
    snprintf(node.key, sizeof(node.key), "%s", key);
    snprintf(node.identity, sizeof(node.identity), "%s", identity);
    snprintf(node.id, sizeof(node.id), "%s", id);
    snprintf(node.src_key, sizeof(node.src_key), "%s", src_key);
    /* ADR-0045 D2：有清单取清单 id；无清单叶子取 spec 归一化串（local:<rel>）。 */
    snprintf(node.lock_name, sizeof(node.lock_name), "%s", has_manifest ? pm.id : src_key);
    snprintf(node.lock_source, sizeof(node.lock_source), "%s", src_key);
    snprintf(node.lock_version, sizeof(node.lock_version), "%s", version);
    snprintf(node.version, sizeof(node.version), "%s", version);
    snprintf(node.checksum, sizeof(node.checksum), "%s", checksum);
    snprintf(node.pkg_dir, sizeof(node.pkg_dir), "%s", full);

    int idx = cl_commit_node(ctx, p, &node);
    if (idx < 0) {
        if (has_manifest)
            manifest_free(&pm);
        return;
    }
    if (ctx->fetching &&
        !fetch_closure_item(&p->spec, NULL, p->origin_alias, p->origin_path, p->origin_line,
                            ctx->root_path, ctx->regroot, ctx->lf, NULL)) {
        ctx->ok = 0;
        if (has_manifest)
            manifest_free(&pm);
        return;
    }
    if (has_manifest) {
        cl_push_pkg_deps(ctx, idx, &pm, pm_path);
        manifest_free(&pm);
    }
}

/* git: 依赖：版本取清单 rev 或锁里的 commit；清单只在已缓存的工作树里可读（D1）。 */
static void cl_handle_git(Ctx *ctx, ClPending *p) {
    char src_key[CL_KEY_MAX];
    if (!depspec_source_key(&p->spec, src_key, sizeof(src_key))) {
        diag_error(p->origin_path, p->origin_line, 0, "source key for '%s' is too long",
                   p->origin_alias);
        ctx->ok = 0;
        return;
    }

    for (int i = 0; i < ctx->nodes.count; i++) {
        ClNode *existing = &ctx->nodes.items[i];
        if (strcmp(existing->src_key, src_key) == 0) {
            ClNode candidate = *existing;
            cl_commit_node(ctx, p, &candidate);
            return;
        }
    }

    char commit[64];
    commit[0] = '\0';
    if (ctx->fetching &&
        !fetch_closure_item(&p->spec, NULL, p->origin_alias, p->origin_path, p->origin_line,
                            ctx->root_path, ctx->regroot, ctx->lf, commit)) {
        ctx->ok = 0;
        return;
    }
    int li = -1;
    if (!resolve_lock_find_git_checked(ctx->lf, p->spec.url, ctx->lock_path, &li)) {
        ctx->ok = 0;
        return;
    }
    if (li >= 0 && !commit[0]) {
        const char *src = ctx->lf->packages[li].source;
        const char *hash = strchr(src + 4, '#');
        if (hash)
            snprintf(commit, sizeof(commit), "%s", hash + 1);
    }
    if (!commit[0] && p->spec.rev && strlen(p->spec.rev) == 40)
        snprintf(commit, sizeof(commit), "%s", p->spec.rev);

    char version[CL_VER_MAX];
    const char *ver_label = p->spec.url ? p->spec.url : p->origin_alias;
    if (p->spec.rev) {
        if (!cl_copy_version(version, sizeof(version), p->spec.rev, ver_label,
                             p->origin_path, p->origin_line)) {
            ctx->ok = 0;
            return;
        }
    } else if (li >= 0) {
        if (!cl_copy_version(version, sizeof(version), ctx->lf->packages[li].version,
                             ver_label, ctx->lock_path, ctx->lf->packages[li].line)) {
            ctx->ok = 0;
            return;
        }
    } else {
        memcpy(version, "-", 2);
    }

    char checksum[80];
    if (li >= 0)
        snprintf(checksum, sizeof(checksum), "%s", ctx->lf->packages[li].checksum);
    else
        snprintf(checksum, sizeof(checksum), "-");

    /* 缓存工作树：<base>/.matum/deps/git-<key>/（key 与 ADR-0020 D2 的缓存键同口径）。 */
    char pkg_dir[CL_PATH_MAX];
    pkg_dir[0] = '\0';
    if (commit[0]) {
        char seed[CL_KEY_MAX];
        snprintf(seed, sizeof(seed), "%s\n%s", src_key, commit);
        char key_hex[65];
        sha256_hex((const unsigned char *)seed, strlen(seed), key_hex);
        char cache_key[CL_KEY_MAX];
        snprintf(cache_key, sizeof(cache_key), "git-%.16s", key_hex);
        char cache_dir[CL_PATH_MAX];
        char cache_base[CL_PATH_MAX];
        cl_manifest_dir(ctx->root_path, cache_base, sizeof(cache_base));
        if (!cl_format_checked(cache_dir, sizeof(cache_dir), "package path", p->origin_alias,
                               p->origin_path, p->origin_line, "%s/.matum/deps/%s",
                               cache_base, cache_key)) {
            ctx->ok = 0;
            return;
        }
        if (platform_path_kind(cache_dir) == 1)
            snprintf(pkg_dir, sizeof(pkg_dir), "%s", cache_dir);
    }

    char pm_path[CL_PATH_MAX];
    Manifest pm;
    int has_manifest = 0;
    pm.id = NULL;
    pm.version = NULL;
    pm.deps = NULL;
    pm.dep_count = 0;
    pm.dep_cap = 0;
    pm.modules = NULL;
    pm.module_count = 0;
    pm.module_cap = 0;
    pm.name = NULL;
    pm.id_line = 0;
    pm.version_line = 0;
    if (pkg_dir[0]) {
        has_manifest = cl_load_manifest(pkg_dir, pm_path, sizeof(pm_path), &pm, p->origin_alias,
                                        p->origin_path, p->origin_line);
        if (has_manifest < 0) {
            ctx->ok = 0;
            return;
        }
    }

    char id[CL_ID_MAX];
    char identity[CL_KEY_MAX];
    char key[CL_KEY_MAX];
    if (has_manifest) {
        if (!cl_copy_checked(id, sizeof(id), pm.id, "package id", p->origin_alias, pm_path,
                             pm.id_line) ||
            !cl_format_checked(identity, sizeof(identity), "package identity", p->origin_alias,
                               pm_path, pm.id_line, "id:%s", pm.id) ||
            !cl_format_checked(key, sizeof(key), "package key", p->origin_alias, pm_path,
                               pm.id_line, "id:%s@%s", pm.id, pkg_dir)) {
            ctx->ok = 0;
            manifest_free(&pm);
            return;
        }
        if (pm.version &&
            !cl_copy_version(version, sizeof(version), pm.version, pm.id, pm_path,
                             pm.version_line)) {
            ctx->ok = 0;
            manifest_free(&pm);
            return;
        }
    } else {
        /* url 已在入口检长（< CL_ID_MAX），commit 恒 ≤ 40 字节：组合键上界 308 < CL_KEY_MAX。 */
        snprintf(id, sizeof(id), "%s", p->spec.url);
        snprintf(identity, sizeof(identity), "spec:%s", src_key);
        snprintf(key, sizeof(key), "spec:%s@%s", src_key, commit);
    }

    /* ADR-0045 D3：写锁需要完整 40 位 commit 且缓存已就位；不隐式联网。 */
    if (ctx->writing && (strlen(commit) != 40 || !pkg_dir[0])) {
        diag_error(p->origin_path, p->origin_line, 0,
                   "cannot compute checksum for '%s': run --fetch first", id);
        ctx->ok = 0;
        if (has_manifest)
            manifest_free(&pm);
        return;
    }

    char lock_source[CL_KEY_MAX];
    snprintf(lock_source, sizeof(lock_source), "%s", src_key);
    if (strlen(commit) == 40) {
        size_t n = strlen(lock_source);
        snprintf(lock_source + n, sizeof(lock_source) - n, "#%s", commit);
    }
    char lock_version[CL_VER_MAX];
    snprintf(lock_version, sizeof(lock_version), "%s",
             has_manifest ? (pm.version ? pm.version : version) : "-");

    ClNode node;
    memset(&node, 0, sizeof(node));
    snprintf(node.key, sizeof(node.key), "%s", key);
    snprintf(node.identity, sizeof(node.identity), "%s", identity);
    snprintf(node.id, sizeof(node.id), "%s", id);
    snprintf(node.src_key, sizeof(node.src_key), "%s", src_key);
    /* ADR-0045 D2：有清单取清单 id；无清单叶子取 spec 归一化串（git:<url>）。 */
    snprintf(node.lock_name, sizeof(node.lock_name), "%s", has_manifest ? pm.id : src_key);
    snprintf(node.lock_source, sizeof(node.lock_source), "%s", lock_source);
    snprintf(node.lock_version, sizeof(node.lock_version), "%s", lock_version);
    snprintf(node.version, sizeof(node.version), "%s", version);
    snprintf(node.checksum, sizeof(node.checksum), "%s", checksum);
    snprintf(node.pkg_dir, sizeof(node.pkg_dir), "%s", pkg_dir);

    int idx = cl_commit_node(ctx, p, &node);
    if (idx < 0) {
        if (has_manifest)
            manifest_free(&pm);
        return;
    }
    if (has_manifest) {
        cl_push_pkg_deps(ctx, idx, &pm, pm_path);
        manifest_free(&pm);
    }
}

/* ---- 层推进 ----------------------------------------------------------------- */

static int cl_group_index(LayerGroup *groups, int group_count, const char *package_id) {
    for (int i = 0; i < group_count; i++) {
        if (strcmp(groups[i].package_id, package_id) == 0)
            return i;
    }
    return -1;
}

static void cl_process_layer(Ctx *ctx, ClPending *layer, int layer_count) {
    LayerGroup *groups = NULL;
    int group_count = 0, group_cap = 0;

    /* 同层 registry 依赖按 id 分组（约束在此汇合）。 */
    for (int i = 0; i < layer_count; i++) {
        if (layer[i].spec.scheme != DEPSPEC_REGISTRY)
            continue;
        const char *pid = layer[i].spec.package_id;
        int g = cl_group_index(groups, group_count, pid);
        if (g < 0) {
            if (group_count == group_cap) {
                int ncap = group_cap ? group_cap * 2 : 8;
                LayerGroup *tmp = (LayerGroup *)realloc(groups, (size_t)ncap * sizeof(LayerGroup));
                if (!tmp) {
                    ctx->ok = 0;
                    break;
                }
                groups = tmp;
                group_cap = ncap;
            }
            g = group_count++;
            memset(&groups[g], 0, sizeof(groups[g]));
            snprintf(groups[g].package_id, sizeof(groups[g].package_id), "%s", pid);
        }
        if (groups[g].member_count == groups[g].member_cap) {
            int ncap = groups[g].member_cap ? groups[g].member_cap * 2 : 4;
            int *tmp = (int *)realloc(groups[g].members, (size_t)ncap * sizeof(int));
            if (!tmp) {
                ctx->ok = 0;
                break;
            }
            groups[g].members = tmp;
            groups[g].member_cap = ncap;
        }
        groups[g].members[groups[g].member_count++] = i;
    }

    /* 按声明序处理：节点创建序 = 声明序（与 TC-0137 的输出一致）。 */
    for (int i = 0; i < layer_count; i++) {
        ClPending *p = &layer[i];
        if (p->spec.scheme == DEPSPEC_REGISTRY) {
            int g = cl_group_index(groups, group_count, p->spec.package_id);
            if (g < 0 || groups[g].done)
                continue;
            groups[g].done = 1;
            cl_handle_registry(ctx, &groups[g], layer);
        } else if (p->spec.scheme == DEPSPEC_PATH) {
            cl_handle_path(ctx, p);
        } else if (p->spec.scheme == DEPSPEC_GIT) {
            cl_handle_git(ctx, p);
        }
    }

    for (int i = 0; i < group_count; i++)
        free(groups[i].members);
    free(groups);
}

/* ---- 入口 ------------------------------------------------------------------- */

static int depclosure_run(const Manifest *root, const LockFile *lf, const char *manifest_path,
                          const char *registry_root, int fetching, int writing,
                          const char *lock_path) {
    Ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    lockfile_init(&ctx.out);
    ctx.lf = lf;
    ctx.root_path = manifest_path;
    ctx.fetching = fetching;
    ctx.writing = writing;
    ctx.lock_path = lock_path;
    ctx.ok = 1;

    char base[CL_PATH_MAX];
    if (!cl_check_len(manifest_path, sizeof(base), "manifest path", NULL, NULL, 0)) {
        lockfile_free(&ctx.out);
        return 0;
    }
    cl_manifest_dir(manifest_path, base, sizeof(base));
    char regroot[CL_PATH_MAX];
    if (registry_root && *registry_root) {
        if (!cl_copy_checked(regroot, sizeof(regroot), registry_root, "registry root", NULL,
                             NULL, 0)) {
            lockfile_free(&ctx.out);
            return 0;
        }
    } else if (!cl_join(regroot, sizeof(regroot), base, "registry")) {
        diag_error(NULL, 0, 0, "registry root is too long");
        lockfile_free(&ctx.out);
        return 0;
    }
    ctx.regroot = regroot;

    /* 第 0 层：根清单的直接依赖。 */
    ClPending *layer = NULL;
    int layer_count = 0, layer_cap = 0;
    for (int i = 0; i < root->dep_count; i++) {
        DepSpec spec;
        depspec_init(&spec);
        if (!depspec_parse(root->deps[i].spec, root->deps[i].alias, manifest_path,
                           root->deps[i].line, &spec)) {
            ctx.ok = 0;
            continue;
        }
        if (!cl_pending_push(&layer, &layer_count, &layer_cap, &spec, manifest_path,
                             root->deps[i].line, root->deps[i].alias, -1, base)) {
            depspec_free(&spec);
            ctx.ok = 0;
            break;
        }
    }

    /* 逐层 BFS 展开。 */
    while (layer_count > 0) {
        ctx.next = NULL;
        ctx.next_count = 0;
        ctx.next_cap = 0;
        cl_process_layer(&ctx, layer, layer_count);
        cl_pending_free(layer, layer_count);
        layer = ctx.next;
        layer_count = ctx.next_count;
        ctx.next = NULL;
        ctx.next_count = 0;
        ctx.next_cap = 0;
        if (!ctx.ok)
            break;
    }

    /* ADR-0045 D1/D3：闭包全集 → 逐包复算 checksum → 锁条目集合（全量快照）。 */
    if (writing && ctx.ok) {
        ctx.out.format_version = 1;
        for (int i = 0; i < ctx.nodes.count; i++) {
            ClNode *n = &ctx.nodes.items[i];
            char hex[65];
            if (!checksum_tree(n->pkg_dir, hex)) {
                ctx.ok = 0;
                break;
            }
            LockPackage *grown = (LockPackage *)grow_array(ctx.out.packages, &ctx.out.cap,
                                                           ctx.out.count + 1,
                                                           sizeof(LockPackage));
            if (!grown) {
                ctx.ok = 0;
                break;
            }
            ctx.out.packages = grown;
            LockPackage *lp = &grown[ctx.out.count];
            char csum[80];
            snprintf(csum, sizeof(csum), "sha256:%s", hex);
            memset(lp, 0, sizeof(*lp));
            lp->name = safe_strdup(n->lock_name[0] ? n->lock_name : n->id);
            lp->version = safe_strdup(n->lock_version[0] ? n->lock_version : n->version);
            lp->source = safe_strdup(n->lock_source[0] ? n->lock_source : n->src_key);
            lp->checksum = safe_strdup(csum);
            if (!lp->name || !lp->version || !lp->source || !lp->checksum) {
                ctx.ok = 0;
                break;
            }
            ctx.out.count++;
        }
        if (ctx.ok && !lockfile_write(lock_path, &ctx.out)) {
            ctx.ok = 0;
        } else if (ctx.ok) {
            printf("updated=%d\n", ctx.out.count);
        }
    }

    /* 只打印（D7）：每包一行，末尾汇总计闭包包数；写锁与获取模式不打印 resolved=。 */
    for (int i = 0; !fetching && !writing && i < ctx.nodes.count; i++) {
        ClNode *n = &ctx.nodes.items[i];
        printf("resolved=%s id=%s version=%s source=%s checksum=%s\n", n->alias, n->id,
               n->version, n->src_key, n->checksum);
    }
    if (ctx.ok && !fetching && !writing)
        printf("resolved=%d\n", ctx.nodes.count);

    cl_pending_free(layer, layer_count);
    lockfile_free(&ctx.out);
    free(ctx.nodes.items);
    free(ctx.graph.edges);
    return ctx.ok;
}

int depclosure_resolve(const Manifest *root, const LockFile *lf, const char *manifest_path,
                       const char *registry_root) {
    return depclosure_run(root, lf, manifest_path, registry_root, 0, 0, NULL);
}

int depclosure_fetch(const Manifest *root, const LockFile *lf, const char *manifest_path,
                     const char *registry_root) {
    return depclosure_run(root, lf, manifest_path, registry_root, 1, 0, NULL);
}

int depclosure_write_lock(const Manifest *root, const LockFile *lf, const char *manifest_path,
                          const char *registry_root, const char *lock_path) {
    return depclosure_run(root, lf, manifest_path, registry_root, 0, 1, lock_path);
}
