/* manifest.c — ADR-0018 / TC-0029 受限 TOML 清单解析
 *
 * 只处理 [package] 段与最小字段集；词法仅认节标题、key = value、双引号字符串、
 * # 行注释、空白与换行。拒绝数组/多行字符串/日期/浮点/布尔/嵌套表。
 * 自举前端不解析清单（ADR-0018 D2），本文件只属 C 前端编译驱动层。 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "manifest.h"
#include "depspec.h"
#include "utils.h"

void manifest_init(Manifest *m) {
    m->name = NULL;
    m->id = NULL;
    m->version = NULL;
    m->deps = NULL;
    m->dep_count = 0;
    m->dep_cap = 0;
}

void manifest_free(Manifest *m) {
    free(m->name);
    free(m->id);
    free(m->version);
    for (int i = 0; i < m->dep_count; i++) {
        free(m->deps[i].alias);
        free(m->deps[i].spec);
    }
    free(m->deps);
    manifest_init(m);
}

void manifest_print(const Manifest *m) {
    printf("name=%s\n", m->name ? m->name : "");
    printf("id=%s\n", m->id ? m->id : "");
    printf("version=%s\n", m->version ? m->version : "");
    printf("deps=%d\n", m->dep_count);
}

static char *skip_ws(char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r')
        p++;
    return p;
}

static int is_ident_char(char c) {
    return isalnum((unsigned char)c) || c == '-' || c == '_';
}

int manifest_valid_ident(const char *s) {
    if (!s || !*s || !isalpha((unsigned char)s[0]))
        return 0;
    for (const char *p = s; *p; p++) {
        if (!is_ident_char(*p))
            return 0;
    }
    return 1;
}

/* id 固定 `owner.name`：恰好一个点，两段各自满足标识符规则（ADR-0018 D1）。 */
int manifest_valid_package_id(const char *s) {
    if (!s)
        return 0;
    const char *dot = strchr(s, '.');
    if (!dot || strchr(dot + 1, '.'))
        return 0;
    size_t owner_len = (size_t)(dot - s);
    if (owner_len == 0 || owner_len >= 128)
        return 0;
    char owner[128];
    memcpy(owner, s, owner_len);
    owner[owner_len] = '\0';
    return manifest_valid_ident(owner) && manifest_valid_ident(dot + 1);
}

/* SemVer: MAJOR.MINOR.PATCH 三段十进制，可选 -prerelease（标识符字符）。 */
int manifest_valid_semver(const char *s) {
    if (!s || !*s)
        return 0;
    const char *p = s;
    for (int part = 0; part < 3; part++) {
        if (!isdigit((unsigned char)*p))
            return 0;
        while (isdigit((unsigned char)*p))
            p++;
        if (part < 2) {
            if (*p != '.')
                return 0;
            p++;
        }
    }
    if (*p == '-') {
        p++;
        if (!*p)
            return 0;
        for (; *p; p++) {
            if (!is_ident_char(*p))
                return 0;
        }
    }
    return *p == '\0';
}

/* 解析双引号字符串：返回 malloc 的值，失败置 err 供诊断。 */
static char *parse_string(char **pp, const char *path, int line, const char *field) {
    char *p = skip_ws(*pp);
    if (*p != '"') {
        diag_error(path, line, 0, "field '%s' must be a string", field);
        return NULL;
    }
    p++;
    size_t cap = 64, n = 0;
    char *out = (char *)malloc(cap);
    if (!out)
        return NULL;
    while (*p && *p != '"') {
        if (n + 1 >= cap) {
            cap *= 2;
            char *tmp = (char *)realloc(out, cap);
            if (!tmp) { free(out); return NULL; }
            out = tmp;
        }
        out[n++] = *p++;
    }
    if (*p != '"') {
        diag_error(path, line, 0, "unterminated string for field '%s'", field);
        free(out);
        return NULL;
    }
    p++;
    out[n] = '\0';
    *pp = p;
    return out;
}

/* 解析 dependencies 内联表 `{ alias = "spec", ... }`。
 * spec 只当字符串原样保存（ADR-0018 D1：语法留给后续 ADR）。 */
static int parse_deps(char **pp, const char *path, int line, Manifest *m) {
    char *p = skip_ws(*pp);
    if (*p != '{') {
        diag_error(path, line, 0, "field 'dependencies' must be an inline table");
        return 0;
    }
    p++;
    for (;;) {
        p = skip_ws(p);
        if (*p == '}') { p++; break; }
        if (!isalpha((unsigned char)*p)) {
            diag_error(path, line, 0, "invalid dependency alias in 'dependencies'");
            return 0;
        }
        char alias[128];
        size_t n = 0;
        while (is_ident_char(*p) && n + 1 < sizeof(alias))
            alias[n++] = *p++;
        alias[n] = '\0';
        p = skip_ws(p);
        if (*p != '=') {
            diag_error(path, line, 0, "expected '=' after dependency alias '%s'", alias);
            return 0;
        }
        p++;
        char *spec = parse_string(&p, path, line, alias);
        if (!spec)
            return 0;
        ManifestDep *tmp = (ManifestDep *)grow_array(m->deps, &m->dep_cap,
                                                       m->dep_count + 1,
                                                       sizeof(ManifestDep));
        if (!tmp) { free(spec); return 0; }
        m->deps = tmp;
        m->deps[m->dep_count].alias = safe_strdup(alias);
        m->deps[m->dep_count].spec = spec;
        m->deps[m->dep_count].line = line;
        m->dep_count++;
        p = skip_ws(p);
        if (*p == ',') { p++; continue; }
        if (*p == '}') { p++; break; }
        diag_error(path, line, 0, "expected ',' or '}' in 'dependencies'");
        return 0;
    }
    *pp = p;
    return 1;
}

int manifest_parse(const char *path, Manifest *m) {
    manifest_init(m);
    char *text = read_file(path);
    if (!text) {
        diag_error(path, 0, 0, "cannot read manifest file");
        return 0;
    }

    int in_package = 0, ok = 1;
    int deps_seen = 0;
    int name_line = 0, id_line = 0, version_line = 0;
    char *cursor = text;
    char *line_start = text;
    int line_no = 0;

    while (cursor && *cursor) {
        char *eol = strchr(cursor, '\n');
        if (eol) *eol = '\0';
        line_start = cursor;
        line_no++;
        char *p = skip_ws(line_start);

        if (*p && *p != '#' && *p != '[') {
            /* key = value */
            char key[128];
            size_t kn = 0;
            while (is_ident_char(*p) && kn + 1 < sizeof(key))
                key[kn++] = *p++;
            key[kn] = '\0';
            char *eq = skip_ws(p);
            if (!in_package) {
                diag_error(path, line_no, 0, "field '%s' outside [package] section", key);
                ok = 0;
                goto next_line;
            }
            if (*eq != '=') {
                diag_error(path, line_no, 0, "expected '=' after field '%s'", key);
                ok = 0;
                goto next_line;
            }
            p = eq + 1;

            if (strcmp(key, "dependencies") == 0) {
                if (deps_seen) {
                    diag_error(path, line_no, 0, "duplicate field 'dependencies'");
                    ok = 0;
                    goto next_line;
                }
                deps_seen = 1;
                if (!parse_deps(&p, path, line_no, m)) { ok = 0; goto next_line; }
            } else if (strcmp(key, "name") == 0 || strcmp(key, "id") == 0 ||
                       strcmp(key, "version") == 0) {
                char **slot = strcmp(key, "name") == 0 ? &m->name :
                              (strcmp(key, "id") == 0 ? &m->id : &m->version);
                if (*slot) {
                    diag_error(path, line_no, 0, "duplicate field '%s'", key);
                    ok = 0;
                    goto next_line;
                }
                *slot = parse_string(&p, path, line_no, key);
                if (!*slot) { ok = 0; goto next_line; }
                if (slot == &m->name) name_line = line_no;
                else if (slot == &m->id) id_line = line_no;
                else version_line = line_no;
            } else {
                diag_error(path, line_no, 0, "unknown field '%s'", key);
                ok = 0;
            }
        } else if (*p == '[') {
            char *close = strchr(p, ']');
            if (!close) {
                diag_error(path, line_no, 0, "unterminated section header");
                ok = 0;
                goto next_line;
            }
            size_t sec_len = (size_t)(close - p - 1);
            char section[128];
            if (sec_len >= sizeof(section)) sec_len = sizeof(section) - 1;
            memcpy(section, p + 1, sec_len);
            section[sec_len] = '\0';
            if (strcmp(section, "package") != 0) {
                diag_error(path, line_no, 0, "unknown section '[%s]'", section);
                ok = 0;
            } else if (in_package) {
                diag_error(path, line_no, 0, "duplicate section '[package]'");
                ok = 0;
            } else {
                in_package = 1;
            }
        }
        /* 其它情况：空行或 # 注释，跳过 */

    next_line:
        if (!eol) break;
        cursor = eol + 1;
    }

    if (ok) {
        if (!m->name) { diag_error(path, 0, 0, "missing required field 'name'"); ok = 0; }
        if (!m->id) { diag_error(path, 0, 0, "missing required field 'id'"); ok = 0; }
        if (!m->version) { diag_error(path, 0, 0, "missing required field 'version'"); ok = 0; }
    }
    if (ok && !manifest_valid_ident(m->name)) {
        diag_error(path, name_line, 0, "invalid package name '%s'", m->name);
        ok = 0;
    }
    if (ok && !manifest_valid_package_id(m->id)) {
        diag_error(path, id_line, 0, "invalid package id '%s'", m->id);
        ok = 0;
    }
    if (ok && !manifest_valid_semver(m->version)) {
        diag_error(path, version_line, 0, "invalid semantic version '%s'", m->version);
        ok = 0;
    }

    free(text);
    if (!ok) manifest_free(m);
    return ok;
}

int manifest_check_dep_specs(const Manifest *m, const char *path) {
    int ok = 1;
    for (int i = 0; i < m->dep_count; i++) {
        DepSpec spec;
        if (!depspec_parse(m->deps[i].spec, m->deps[i].alias, path, m->deps[i].line, &spec)) {
            ok = 0; /* 继续校验剩余条目，一次把非法 spec 报全 */
            continue;
        }
        depspec_print(m->deps[i].alias, &spec);
        depspec_free(&spec);
    }
    return ok;
}
