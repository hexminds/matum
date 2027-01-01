/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* manifest.c — ADR-0018 / TC-0029 受限 TOML 清单解析
 *
 * 只处理 [package] 段与最小字段集；词法仅认节标题、key = value、双引号字符串、
 * # 行注释、空白与换行。拒绝数组/多行字符串/日期/浮点/布尔/嵌套表。
 * 自举前端不解析清单（ADR-0018 D2），本文件只属 C 前端编译驱动层。 */

#include "manifest.h"
#include "depspec.h"
#include "semver.h"
#include "utils.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void manifest_init(Manifest *m) {
    m->name = NULL;
    m->id = NULL;
    m->version = NULL;
    m->deps = NULL;
    m->dep_count = 0;
    m->dep_cap = 0;
    m->modules = NULL;
    m->module_count = 0;
    m->module_cap = 0;
    m->id_line = 0;
    m->version_line = 0;
}

static void free_str_array(char **arr, int count) {
    for (int i = 0; i < count; i++)
        free(arr[i]);
    free(arr);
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
    for (int i = 0; i < m->module_count; i++) {
        free(m->modules[i].name);
        free(m->modules[i].layer);
        free_str_array(m->modules[i].sources, m->modules[i].source_count);
        free_str_array(m->modules[i].deps, m->modules[i].dep_count);
    }
    free(m->modules);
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

static int is_ident_char(char c) { return isalnum((unsigned char)c) || c == '-' || c == '_'; }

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

/* SL-04：全仓唯一 SemVer 合法性校验实现为 semver_parse()，此处直接转发，
 * 避免 manifest/lockfile/resolve/depverify 双套校验器漂移。 */
int manifest_valid_semver(const char *s) {
    SemVer v;
    if (!semver_parse(s, &v))
        return 0;
    semver_free(&v);
    return 1;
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
            if (!tmp) {
                free(out);
                return NULL;
            }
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
        if (*p == '}') {
            p++;
            break;
        }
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
        ManifestDep *tmp =
            (ManifestDep *)grow_array(m->deps, &m->dep_cap, m->dep_count + 1, sizeof(ManifestDep));
        if (!tmp) {
            free(spec);
            return 0;
        }
        m->deps = tmp;
        m->deps[m->dep_count].alias = safe_strdup(alias);
        m->deps[m->dep_count].spec = spec;
        m->deps[m->dep_count].line = line;
        m->dep_count++;
        p = skip_ws(p);
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p == '}') {
            p++;
            break;
        }
        diag_error(path, line, 0, "expected ',' or '}' in 'dependencies'");
        return 0;
    }
    *pp = p;
    return 1;
}

/* 解析字符串数组 `["a", "b"]`：返回 1 成功 / 0 失败。 */
static int parse_string_array(char **pp, const char *path, int line, const char *field,
                              char ***items, int *count, int *cap) {
    char *p = skip_ws(*pp);
    if (*p != '[') {
        diag_error(path, line, 0, "field '%s' must be an array", field);
        return 0;
    }
    p++;
    for (;;) {
        p = skip_ws(p);
        if (*p == ']') {
            p++;
            break;
        }
        char *val = parse_string(&p, path, line, field);
        if (!val)
            return 0;
        char **tmp = (char **)grow_array(*items, cap, *count + 1, sizeof(char *));
        if (!tmp) {
            free(val);
            return 0;
        }
        *items = tmp;
        (*items)[(*count)++] = val;
        p = skip_ws(p);
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p == ']') {
            p++;
            break;
        }
        diag_error(path, line, 0, "expected ',' or ']' in field '%s'", field);
        return 0;
    }
    *pp = p;
    return 1;
}

static int find_module_index(const Manifest *m, const char *name) {
    for (int i = 0; i < m->module_count; i++) {
        if (m->modules[i].name && strcmp(m->modules[i].name, name) == 0)
            return i;
    }
    return -1;
}

static const char *strip_dot_slash(const char *s) {
    while (s[0] == '.' && (s[1] == '/' || s[1] == '\\'))
        s += 2;
    return s;
}

static int dfs_check_cycle(const Manifest *m, const char *path, int idx, int *color) {
    color[idx] = 1; /* visiting */
    const ManifestModule *mod = &m->modules[idx];
    for (int j = 0; j < mod->dep_count; j++) {
        int dep_idx = find_module_index(m, mod->deps[j]);
        if (dep_idx < 0)
            continue;
        if (color[dep_idx] == 1) {
            diag_error(path, mod->deps_line ? mod->deps_line : mod->line, 0,
                       "cyclic module dependency involving '%s'", mod->deps[j]);
            return 0;
        }
        if (color[dep_idx] == 0 && !dfs_check_cycle(m, path, dep_idx, color))
            return 0;
    }
    color[idx] = 2; /* visited */
    return 1;
}

int manifest_validate_modules(const Manifest *m, const char *path) {
    int ok = 1;
    for (int i = 0; i < m->module_count; i++) {
        const ManifestModule *mod = &m->modules[i];
        if (!mod->name || !*mod->name) {
            diag_error(path, mod->line, 0, "[[module]] missing required field 'name'");
            ok = 0;
        } else if (!manifest_valid_ident(mod->name)) {
            diag_error(path, mod->name_line ? mod->name_line : mod->line, 0,
                       "invalid module name '%s'", mod->name);
            ok = 0;
        } else {
            for (int k = 0; k < i; k++) {
                if (m->modules[k].name && strcmp(m->modules[k].name, mod->name) == 0) {
                    diag_error(path, mod->name_line ? mod->name_line : mod->line, 0,
                               "duplicate module name '%s'", mod->name);
                    ok = 0;
                    break;
                }
            }
        }
        if (mod->source_count == 0) {
            diag_error(path, mod->sources_line ? mod->sources_line : mod->line, 0,
                       "[[module]] '%s' must specify at least one source",
                       mod->name ? mod->name : "");
            ok = 0;
        }
        for (int s = 0; s < mod->source_count; s++) {
            const char *cur = strip_dot_slash(mod->sources[s]);
            for (int pi = 0; pi <= i; pi++) {
                int limit = (pi == i) ? s : m->modules[pi].source_count;
                for (int ps = 0; ps < limit; ps++) {
                    if (strcmp(cur, strip_dot_slash(m->modules[pi].sources[ps])) == 0) {
                        diag_error(path, mod->sources_line ? mod->sources_line : mod->line, 0,
                                   "duplicate source '%s' across modules", mod->sources[s]);
                        ok = 0;
                    }
                }
            }
        }
        for (int d = 0; d < mod->dep_count; d++) {
            if (find_module_index(m, mod->deps[d]) < 0) {
                diag_error(path, mod->deps_line ? mod->deps_line : mod->line, 0,
                           "unknown module dependency '%s' in module '%s'", mod->deps[d],
                           mod->name ? mod->name : "");
                ok = 0;
            }
        }
    }
    if (ok && m->module_count > 0) {
        int *color = (int *)calloc((size_t)m->module_count, sizeof(int));
        if (!color)
            return 0;
        for (int i = 0; i < m->module_count; i++) {
            if (color[i] == 0 && !dfs_check_cycle(m, path, i, color)) {
                ok = 0;
                break;
            }
        }
        free(color);
    }
    return ok;
}

int manifest_parse(const char *path, Manifest *m) {
    manifest_init(m);
    char *text = read_file(path);
    if (!text) {
        diag_error(path, 0, 0, "cannot read manifest file");
        return 0;
    }

    enum { SEC_NONE = 0, SEC_PACKAGE = 1, SEC_MODULE = 2 } sec = SEC_NONE;
    int seen_package = 0, ok = 1;
    int deps_seen = 0;
    int name_line = 0;
    char *cursor = text;
    char *line_start = text;
    int line_no = 0;

    while (cursor && *cursor) {
        char *eol = strchr(cursor, '\n');
        if (eol)
            *eol = '\0';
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
            if (sec == SEC_NONE) {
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

            if (sec == SEC_MODULE) {
                ManifestModule *cur_mod = &m->modules[m->module_count - 1];
                if (strcmp(key, "name") == 0) {
                    if (cur_mod->name) {
                        diag_error(path, line_no, 0, "duplicate field 'name'");
                        ok = 0;
                        goto next_line;
                    }
                    cur_mod->name = parse_string(&p, path, line_no, key);
                    if (!cur_mod->name) {
                        ok = 0;
                        goto next_line;
                    }
                    cur_mod->name_line = line_no;
                } else if (strcmp(key, "layer") == 0) {
                    if (cur_mod->layer) {
                        diag_error(path, line_no, 0, "duplicate field 'layer'");
                        ok = 0;
                        goto next_line;
                    }
                    cur_mod->layer = parse_string(&p, path, line_no, key);
                    if (!cur_mod->layer) {
                        ok = 0;
                        goto next_line;
                    }
                    if (strcmp(cur_mod->layer, "core") != 0 &&
                        strcmp(cur_mod->layer, "alloc") != 0 &&
                        strcmp(cur_mod->layer, "std") != 0) {
                        diag_error(path, line_no, 0,
                                   "invalid module layer '%s' (expected core, alloc, or std)",
                                   cur_mod->layer);
                        ok = 0;
                        goto next_line;
                    }
                    cur_mod->layer_line = line_no;
                } else if (strcmp(key, "sources") == 0) {
                    if (cur_mod->sources_line) {
                        diag_error(path, line_no, 0, "duplicate field 'sources'");
                        ok = 0;
                        goto next_line;
                    }
                    cur_mod->sources_line = line_no;
                    if (!parse_string_array(&p, path, line_no, key, &cur_mod->sources,
                                            &cur_mod->source_count, &cur_mod->source_cap)) {
                        ok = 0;
                        goto next_line;
                    }
                } else if (strcmp(key, "deps") == 0) {
                    if (cur_mod->deps_line) {
                        diag_error(path, line_no, 0, "duplicate field 'deps'");
                        ok = 0;
                        goto next_line;
                    }
                    cur_mod->deps_line = line_no;
                    if (!parse_string_array(&p, path, line_no, key, &cur_mod->deps,
                                            &cur_mod->dep_count, &cur_mod->dep_cap)) {
                        ok = 0;
                        goto next_line;
                    }
                } else {
                    diag_error(path, line_no, 0, "unknown field '%s'", key);
                    ok = 0;
                }
            } else if (strcmp(key, "dependencies") == 0) {
                if (deps_seen) {
                    diag_error(path, line_no, 0, "duplicate field 'dependencies'");
                    ok = 0;
                    goto next_line;
                }
                deps_seen = 1;
                if (!parse_deps(&p, path, line_no, m)) {
                    ok = 0;
                    goto next_line;
                }
            } else if (strcmp(key, "name") == 0 || strcmp(key, "id") == 0 ||
                       strcmp(key, "version") == 0) {
                char **slot = strcmp(key, "name") == 0
                                  ? &m->name
                                  : (strcmp(key, "id") == 0 ? &m->id : &m->version);
                if (*slot) {
                    diag_error(path, line_no, 0, "duplicate field '%s'", key);
                    ok = 0;
                    goto next_line;
                }
                *slot = parse_string(&p, path, line_no, key);
                if (!*slot) {
                    ok = 0;
                    goto next_line;
                }
                if (slot == &m->name)
                    name_line = line_no;
                else if (slot == &m->id)
                    m->id_line = line_no;
                else
                    m->version_line = line_no;
            } else {
                diag_error(path, line_no, 0, "unknown field '%s'", key);
                ok = 0;
            }
        } else if (p[0] == '[' && p[1] == '[') {
            char *close = strstr(p + 2, "]]");
            if (!close) {
                diag_error(path, line_no, 0, "unterminated section header");
                ok = 0;
                goto next_line;
            }
            size_t sec_len = (size_t)(close - (p + 2));
            char section[128];
            if (sec_len >= sizeof(section))
                sec_len = sizeof(section) - 1;
            memcpy(section, p + 2, sec_len);
            section[sec_len] = '\0';
            if (strcmp(section, "module") != 0) {
                diag_error(path, line_no, 0, "unknown section '[[%s]]'", section);
                ok = 0;
            } else {
                ManifestModule *tmp = (ManifestModule *)grow_array(
                    m->modules, &m->module_cap, m->module_count + 1, sizeof(ManifestModule));
                if (!tmp) {
                    ok = 0;
                    goto next_line;
                }
                m->modules = tmp;
                memset(&m->modules[m->module_count], 0, sizeof(ManifestModule));
                m->modules[m->module_count].line = line_no;
                m->module_count++;
                sec = SEC_MODULE;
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
            if (sec_len >= sizeof(section))
                sec_len = sizeof(section) - 1;
            memcpy(section, p + 1, sec_len);
            section[sec_len] = '\0';
            if (strcmp(section, "package") != 0) {
                diag_error(path, line_no, 0, "unknown section '[%s]'", section);
                ok = 0;
            } else if (seen_package) {
                diag_error(path, line_no, 0, "duplicate section '[package]'");
                ok = 0;
            } else {
                seen_package = 1;
                sec = SEC_PACKAGE;
            }
        }
        /* 其它情况：空行或 # 注释，跳过 */

    next_line:
        if (!eol)
            break;
        cursor = eol + 1;
    }

    if (ok) {
        if (!m->name) {
            diag_error(path, 0, 0, "missing required field 'name'");
            ok = 0;
        }
        if (!m->id) {
            diag_error(path, 0, 0, "missing required field 'id'");
            ok = 0;
        }
        if (!m->version) {
            diag_error(path, 0, 0, "missing required field 'version'");
            ok = 0;
        }
    }
    if (ok && !manifest_valid_ident(m->name)) {
        diag_error(path, name_line, 0, "invalid package name '%s'", m->name);
        ok = 0;
    }
    if (ok && !manifest_valid_package_id(m->id)) {
        diag_error(path, m->id_line, 0, "invalid package id '%s'", m->id);
        ok = 0;
    }
    if (ok && !manifest_valid_semver(m->version)) {
        diag_error(path, m->version_line, 0, "invalid semantic version '%s'", m->version);
        ok = 0;
    }
    if (ok && m->module_count > 0 && !manifest_validate_modules(m, path)) {
        ok = 0;
    }

    free(text);
    if (!ok)
        manifest_free(m);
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
