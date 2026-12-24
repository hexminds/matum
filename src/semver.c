/* semver.c — ADR-0042 D1/D2 SemVer 比较器与版本范围表达式解析（TC-0136）
 * 接口见 src/semver.h。只做纯解析/匹配，不枚举候选、不求解、不碰文件系统。 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "semver.h"
#include "utils.h"

/* ---- 诊断文案（ADR-0042 D1）：depspec 层再加前缀 "registry version range is invalid: "。 */
static const char *ERR_PARTIAL = "expected three-part version MAJOR.MINOR.PATCH";
static const char *ERR_BUILD   = "build metadata ('+') is not supported";
static const char *ERR_VERSION = "expected a version like 1.2.3";

static void set_detail(char *detail, size_t cap, const char *msg) {
    if (detail && cap > 0)
        snprintf(detail, cap, "%s", msg);
}

/* SemVer 2.0.0 预发布标识符字符：[0-9A-Za-z-]。 */
static int is_pre_char(char c) {
    return isalnum((unsigned char)c) || c == '-';
}

/* ---- SemVer 解析 ---- */

void semver_free(SemVer *v) {
    free(v->prerelease);
    v->prerelease = NULL;
    v->major = v->minor = v->patch = 0;
}

/* 在 *pp 处解析 MAJOR.MINOR.PATCH[-prerelease]；成功推进 *pp 并填充 out。
 * 失败返回 0（detail 写入原因），out 不被修改。 */
static int parse_version_at(const char **pp, SemVer *out, char *detail, size_t cap) {
    const char *p = *pp;
    unsigned long long major = 0, minor = 0, patch = 0;

    if (!isdigit((unsigned char)*p)) { set_detail(detail, cap, ERR_VERSION); return 0; }
    while (isdigit((unsigned char)*p)) { major = major * 10 + (unsigned)(*p - '0'); p++; }
    if (*p != '.') { set_detail(detail, cap, ERR_PARTIAL); return 0; }
    p++;
    if (!isdigit((unsigned char)*p)) { set_detail(detail, cap, ERR_PARTIAL); return 0; }
    while (isdigit((unsigned char)*p)) { minor = minor * 10 + (unsigned)(*p - '0'); p++; }
    if (*p != '.') { set_detail(detail, cap, ERR_PARTIAL); return 0; }
    p++;
    if (!isdigit((unsigned char)*p)) { set_detail(detail, cap, ERR_PARTIAL); return 0; }
    while (isdigit((unsigned char)*p)) { patch = patch * 10 + (unsigned)(*p - '0'); p++; }

    char *pre = NULL;
    if (*p == '-') {
        p++;
        if (!is_pre_char(*p)) { set_detail(detail, cap, ERR_VERSION); return 0; }
        const char *start = p;
        while (is_pre_char(*p)) p++;
        while (*p == '.') {
            p++;
            if (!is_pre_char(*p)) { set_detail(detail, cap, ERR_VERSION); return 0; }
            while (is_pre_char(*p)) p++;
        }
        size_t len = (size_t)(p - start);
        pre = (char *)malloc(len + 1);
        if (!pre) { set_detail(detail, cap, ERR_VERSION); return 0; }
        memcpy(pre, start, len);
        pre[len] = '\0';
    }

    out->major = (unsigned)major;
    out->minor = (unsigned)minor;
    out->patch = (unsigned)patch;
    out->prerelease = pre;
    *pp = p;
    return 1;
}

int semver_parse(const char *text, SemVer *out) {
    if (!text || !*text)
        return 0;
    const char *p = text;
    SemVer v;
    if (!parse_version_at(&p, &v, NULL, 0))
        return 0;
    if (*p != '\0') { semver_free(&v); return 0; }
    *out = v;
    return 1;
}

/* ---- SemVer 2.0.0 优先级比较 ---- */

/* 单个预发布标识符比较：数字段 < 字母段；数字段按数值；字母段按 ASCII。 */
static int compare_ident(const char *a, const char *b) {
    int a_num = isdigit((unsigned char)*a);
    int b_num = isdigit((unsigned char)*b);
    if (a_num && !b_num) return -1;
    if (!a_num && b_num) return 1;
    if (a_num && b_num) {
        while (*a == '0') a++;
        while (*b == '0') b++;
        size_t la = strlen(a), lb = strlen(b);
        if (la != lb) return la < lb ? -1 : 1;
        return strcmp(a, b);
    }
    return strcmp(a, b);
}

/* 逐段比较预发布标识（两侧均非 NULL）。 */
static int compare_prerelease(const char *a, const char *b) {
    for (;;) {
        const char *a_end = strchr(a, '.');
        const char *b_end = strchr(b, '.');
        size_t a_len = a_end ? (size_t)(a_end - a) : strlen(a);
        size_t b_len = b_end ? (size_t)(b_end - b) : strlen(b);

        char abuf[256], bbuf[256];
        if (a_len >= sizeof(abuf) || b_len >= sizeof(bbuf))
            return strcmp(a, b); /* 极端长标识：退化为整串比较 */
        memcpy(abuf, a, a_len); abuf[a_len] = '\0';
        memcpy(bbuf, b, b_len); bbuf[b_len] = '\0';

        int c = compare_ident(abuf, bbuf);
        if (c != 0) return c;

        if (!a_end && !b_end) return 0;
        if (!a_end) return -1;
        if (!b_end) return 1;
        a = a_end + 1;
        b = b_end + 1;
    }
}

int semver_compare(const SemVer *a, const SemVer *b) {
    if (a->major != b->major) return a->major < b->major ? -1 : 1;
    if (a->minor != b->minor) return a->minor < b->minor ? -1 : 1;
    if (a->patch != b->patch) return a->patch < b->patch ? -1 : 1;
    if (a->prerelease == NULL && b->prerelease == NULL) return 0;
    if (a->prerelease == NULL) return 1;   /* 正式版 > 预发布版 */
    if (b->prerelease == NULL) return -1;
    return compare_prerelease(a->prerelease, b->prerelease);
}

/* ---- 范围结构 ---- */

void semver_range_init(SemRange *r) {
    r->comparators = NULL;
    r->comparator_count = 0;
    r->comparator_cap = 0;
    r->clause_sizes = NULL;
    r->clause_count = 0;
    r->clause_cap = 0;
}

void semver_range_free(SemRange *r) {
    for (int i = 0; i < r->comparator_count; i++)
        semver_free(&r->comparators[i].ver);
    free(r->comparators);
    free(r->clause_sizes);
    semver_range_init(r);
}

/* 追加比较符：接管 ver 的所有权（ver->prerelease 移入，调用方不再持有）。 */
static void add_comparator(SemRange *r, SemOp op, SemVer *ver) {
    int n = r->comparator_count;
    SemComparator *tmp = (SemComparator *)grow_array(r->comparators, &r->comparator_cap,
                                                    n + 1, sizeof(SemComparator));
    r->comparators = tmp;
    r->comparators[n].op = op;
    r->comparators[n].ver = *ver;
    ver->prerelease = NULL;
    r->comparator_count = n + 1;
}

static void add_clause(SemRange *r, int size) {
    int n = r->clause_count;
    int *tmp = (int *)grow_array(r->clause_sizes, &r->clause_cap, n + 1, sizeof(int));
    r->clause_sizes = tmp;
    r->clause_sizes[n] = size;
    r->clause_count = n + 1;
}

/* 失败出口：detail 已由 parse_version_at / parse_op 写入时用（不再覆盖）。 */
static int range_fail(SemRange *r) {
    semver_range_free(r);
    return 0;
}

static int range_fail_msg(SemRange *r, char *detail, size_t cap, const char *msg) {
    set_detail(detail, cap, msg);
    semver_range_free(r);
    return 0;
}

static SemOp parse_op(const char **pp, char *detail, size_t cap) {
    const char *p = *pp;
    if (*p == '=') { *pp = p + 1; return SEMOP_EQ; }
    if (*p == '>') {
        if (p[1] == '=') { *pp = p + 2; return SEMOP_GTE; }
        *pp = p + 1; return SEMOP_GT;
    }
    if (*p == '<') {
        if (p[1] == '=') { *pp = p + 2; return SEMOP_LTE; }
        *pp = p + 1; return SEMOP_LT;
    }
    set_detail(detail, cap, ERR_VERSION);
    return SEMOP_INVALID;
}

/* 展开 `^`/`~` 为比较符，返回添加的比较符数（1 或 2）。base 所有权视情况移入。 */
static int expand_caret_tilde(SemRange *r, char kind, SemVer *base) {
    if (kind == '^' && base->major == 0 && base->minor == 0) {
        add_comparator(r, SEMOP_EQ, base); /* ^0.0.x ≡ =0.0.x */
        return 1;
    }
    SemVer up;
    up.prerelease = NULL;
    if (kind == '^') {
        if (base->major > 0) { up.major = base->major + 1; up.minor = 0; up.patch = 0; }
        else { up.major = 0; up.minor = base->minor + 1; up.patch = 0; }
    } else { /* ~ */
        up.major = base->major; up.minor = base->minor + 1; up.patch = 0;
    }
    add_comparator(r, SEMOP_GTE, base); /* >=base */
    add_comparator(r, SEMOP_LT, &up);   /* <up */
    return 2;
}

int semver_range_parse(const char *text, SemRange *out, char *detail, size_t detail_cap) {
    semver_range_init(out);
    if (!text || !*text)
        return range_fail_msg(out, detail, detail_cap, ERR_VERSION);
    if (strchr(text, '+'))
        return range_fail_msg(out, detail, detail_cap, ERR_BUILD);

    int clause_comps = 0;
    const char *p = text;

    for (;;) {
        if (*p == '\0' || *p == '|') {
            if (clause_comps == 0)
                return range_fail_msg(out, detail, detail_cap, ERR_VERSION);
            add_clause(out, clause_comps);
            if (*p == '\0') break;
            if (p[0] != '|' || p[1] != '|')
                return range_fail_msg(out, detail, detail_cap, ERR_VERSION);
            p += 2;
            if (*p == '\0' || *p == '|')
                return range_fail_msg(out, detail, detail_cap, ERR_VERSION);
            clause_comps = 0;
            continue;
        }

        if (*p == '^' || *p == '~') {
            char kind = *p++;
            SemVer base;
            if (!parse_version_at(&p, &base, detail, detail_cap))
                return range_fail(out);
            clause_comps += expand_caret_tilde(out, kind, &base);
            semver_free(&base);
        } else {
            SemOp op;
            if (*p == '=' || *p == '>' || *p == '<') {
                op = parse_op(&p, detail, detail_cap);
                if (op == SEMOP_INVALID)
                    return range_fail(out);
            } else if (isdigit((unsigned char)*p)) {
                op = SEMOP_EQ;
            } else {
                return range_fail_msg(out, detail, detail_cap, ERR_VERSION);
            }
            SemVer base;
            if (!parse_version_at(&p, &base, detail, detail_cap))
                return range_fail(out);
            add_comparator(out, op, &base);
            semver_free(&base);
            clause_comps += 1;
        }
    }
    return 1;
}

/* ---- 匹配 ---- */

static int cmp_matches(const SemComparator *cmp, const SemVer *v) {
    int c = semver_compare(v, &cmp->ver);
    switch (cmp->op) {
    case SEMOP_EQ:  return c == 0;
    case SEMOP_GT:  return c > 0;
    case SEMOP_GTE: return c >= 0;
    case SEMOP_LT:  return c < 0;
    case SEMOP_LTE: return c <= 0;
    default: return 0;
    }
}

int semver_range_matches(const SemRange *r, const SemVer *v) {
    int idx = 0;
    int v_pre = (v->prerelease != NULL);
    for (int c = 0; c < r->clause_count; c++) {
        int count = r->clause_sizes[c];
        int all = 1;
        int has_pre = 0;
        for (int k = 0; k < count; k++) {
            const SemComparator *cmp = &r->comparators[idx + k];
            if (cmp->ver.prerelease) has_pre = 1;
            if (!cmp_matches(cmp, v)) { all = 0; break; }
        }
        if (all && (!v_pre || has_pre))
            return 1;
        idx += count;
    }
    return 0;
}

int semver_range_accepts_exact(const SemRange *r, const char *exact_version) {
    SemVer v;
    if (!semver_parse(exact_version, &v))
        return 0;
    int m = semver_range_matches(r, &v);
    semver_free(&v);
    return m;
}

/* ---- 归一化展开输出 ---- */

static const char *op_text(SemOp op) {
    switch (op) {
    case SEMOP_EQ:  return "=";
    case SEMOP_GT:  return ">";
    case SEMOP_GTE: return ">=";
    case SEMOP_LT:  return "<";
    case SEMOP_LTE: return "<=";
    default: return "";
    }
}

static int append_buf(char *buf, size_t cap, size_t *used, const char *s) {
    size_t n = strlen(s);
    if (*used + n + 1 > cap) return 0;
    memcpy(buf + *used, s, n);
    *used += n;
    buf[*used] = '\0';
    return 1;
}

static void write_ver(const SemVer *v, char *out, size_t cap) {
    if (v->prerelease)
        snprintf(out, cap, "%u.%u.%u-%s", v->major, v->minor, v->patch, v->prerelease);
    else
        snprintf(out, cap, "%u.%u.%u", v->major, v->minor, v->patch);
}

int semver_range_expand(const SemRange *r, char *buf, size_t cap) {
    size_t used = 0;
    int idx = 0;
    int ok = 1;
    if (cap > 0) buf[0] = '\0';
    for (int c = 0; c < r->clause_count; c++) {
        if (c > 0) ok = append_buf(buf, cap, &used, "||") && ok;
        int count = r->clause_sizes[c];
        for (int k = 0; k < count; k++) {
            if (k > 0) ok = append_buf(buf, cap, &used, ",") && ok;
            const SemComparator *cmp = &r->comparators[idx + k];
            ok = append_buf(buf, cap, &used, op_text(cmp->op)) && ok;
            char ver[256];
            write_ver(&cmp->ver, ver, sizeof(ver));
            ok = append_buf(buf, cap, &used, ver) && ok;
        }
        idx += count;
    }
    return ok;
}