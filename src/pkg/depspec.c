/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* depspec.c — ADR-0019 D1 依赖 spec 语法解析（TC-0031）
 *
 * 语法（ADR-0019 D1 原文）：
 *   spec        := "path:" rel-path
 *                | "registry:" package-id [ "@" version-req ]
 *                | "git:" https-url [ "#" rev ]
 *   rel-path    := 1*( unreserved / "/" / "." / ".." )   ; 相对路径，禁绝对路径与反斜杠
 *   package-id  := ident "." ident
 *   version-req := "*" | range-expr
 *   range-expr  := clause *( "||" clause )         ; 分句取并
 *   clause      := comparator *( comparator )      ; 分句内取交
 *   comparator  := [ "^" | "~" | ">=" | ">" | "<=" | "<" | "=" ] semver
 *   rev         := 7*40HEXDIG
 *   https-url   := "https://" 1*( unreserved / "/" / "." / "-" / "_" / "~" / "?" / "=" / "&" )
 *
 * 只做语法判定与范围解析（SemVer 语义见 ADR-0042），不获取依赖（ADR-0019 D5）。 */

#include "depspec.h"
#include "manifest.h"
#include "utils.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void depspec_init(DepSpec *s) {
    s->scheme = DEPSPEC_NONE;
    s->path = NULL;
    s->package_id = NULL;
    s->version_req = NULL;
    s->url = NULL;
    s->rev = NULL;
    semver_range_init(&s->range);
    s->has_range = 0;
}

void depspec_free(DepSpec *s) {
    free(s->path);
    free(s->package_id);
    free(s->version_req);
    free(s->url);
    free(s->rev);
    semver_range_free(&s->range);
    depspec_init(s);
}

/* 统一诊断出口：detail 由调用方给（不带前缀），前缀只在此处拼一次，
 * 保证所有 spec 错误文本同形，测试可断言固定子串。 */
static int spec_error(const char *spec, const char *alias, const char *path, int line,
                      const char *fmt, ...) {
    char detail[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(detail, sizeof(detail), fmt, ap);
    va_end(ap);
    diag_error(path, line, 0, "invalid dependency spec '%s' for alias '%s': %s", spec ? spec : "",
               alias ? alias : "", detail);
    return 0;
}

/* RFC 3986 unreserved：ALPHA / DIGIT / "-" / "." / "_" / "~"。
 * 先由调用方保证整条 spec 是 ASCII，故这里不必关心多字节字符。 */
static int is_unreserved(char c) {
    return isalnum((unsigned char)c) || c == '-' || c == '.' || c == '_' || c == '~';
}

static int is_path_char(char c) { return is_unreserved(c) || c == '/'; }

static int is_url_char(char c) {
    return is_unreserved(c) || c == '/' || c == '?' || c == '=' || c == '&';
}

static int is_hex_digit(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static char *dup_body(const char *body, size_t len) {
    char *out = (char *)malloc(len + 1);
    if (!out)
        return NULL;
    memcpy(out, body, len);
    out[len] = '\0';
    return out;
}

/* path: 相对路径。基准是清单文件所在目录（解析期不展开，ADR-0019 D1）。 */
static int parse_path(const char *spec, const char *body, const char *alias, const char *path_file,
                      int line, DepSpec *out) {
    if (!*body)
        return spec_error(spec, alias, path_file, line, "path must not be empty");
    if (body[0] == '/')
        return spec_error(spec, alias, path_file, line, "path must be relative, not absolute");
    /* 反斜杠与 '#' 各有专门诊断：否则 'C:\src\math' 会先撞上 ':' 的通用字符错，
     * 报错指向性差。两者都先于字符集检查。 */
    if (strchr(body, '\\'))
        return spec_error(spec, alias, path_file, line, "path must not contain a backslash");
    if (strchr(body, '#'))
        return spec_error(spec, alias, path_file, line, "path must not contain '#'");
    for (const char *p = body; *p; p++) {
        if (!is_path_char(*p))
            return spec_error(spec, alias, path_file, line, "path contains invalid character '%c'",
                              *p);
    }
    out->path = dup_body(body, strlen(body));
    if (!out->path)
        return 0;
    out->scheme = DEPSPEC_PATH;
    return 1;
}

/* registry: package-id [@version-req]；省略 @version 归一化为 "*"（ADR-0019 D1 显式规则）。 */
static int parse_registry(const char *spec, const char *body, const char *alias,
                          const char *path_file, int line, DepSpec *out) {
    if (strchr(body, '#'))
        return spec_error(spec, alias, path_file, line, "registry spec must not contain '#'");
    const char *at = strchr(body, '@');
    if (at && strchr(at + 1, '@'))
        return spec_error(spec, alias, path_file, line,
                          "registry spec must not contain more than one '@'");

    size_t id_len = at ? (size_t)(at - body) : strlen(body);
    if (id_len == 0 || id_len >= 256)
        return spec_error(spec, alias, path_file, line,
                          "registry id must be of the form owner.name");
    char id[256];
    memcpy(id, body, id_len);
    id[id_len] = '\0';
    if (!manifest_valid_package_id(id))
        return spec_error(spec, alias, path_file, line,
                          "registry id must be of the form owner.name");

    const char *ver = at ? at + 1 : "*";
    if (strcmp(ver, "*") != 0) {
        char detail[256];
        if (!semver_range_parse(ver, &out->range, detail, sizeof(detail)))
            return spec_error(spec, alias, path_file, line, "registry version range is invalid: %s",
                              detail);
        if (strpbrk(ver, "^~><=|"))
            out->has_range = 1;
        else
            semver_range_free(&out->range); /* 精确版本：丢弃解析结果 */
    }

    out->package_id = dup_body(id, id_len);
    out->version_req = dup_body(ver, strlen(ver));
    if (!out->package_id || !out->version_req) {
        depspec_free(out);
        return 0;
    }
    out->scheme = DEPSPEC_REGISTRY;
    return 1;
}

/* git: 只接受 https://，无 userinfo；# 之后是 7～40 位 hex rev（原样保留，不补齐）。 */
static int parse_git(const char *spec, const char *body, const char *alias, const char *path_file,
                     int line, DepSpec *out) {
    if (strncmp(body, "https://", 8) != 0)
        return spec_error(spec, alias, path_file, line, "git url must start with https://");

    const char *hash = strchr(body, '#');
    size_t url_len = hash ? (size_t)(hash - body) : strlen(body);
    if (url_len == 8)
        return spec_error(spec, alias, path_file, line, "git url must not be empty");
    if (memchr(body, '@', url_len))
        return spec_error(spec, alias, path_file, line, "git url must not contain userinfo");
    for (size_t i = 8; i < url_len; i++) {
        if (!is_url_char(body[i]))
            return spec_error(spec, alias, path_file, line,
                              "git url contains invalid character '%c'", body[i]);
    }

    const char *rev = NULL;
    if (hash) {
        rev = hash + 1;
        size_t rev_len = strlen(rev);
        if (rev_len < 7 || rev_len > 40)
            return spec_error(spec, alias, path_file, line,
                              "git revision must be 7 to 40 hex digits");
        for (size_t i = 0; i < rev_len; i++) {
            if (!is_hex_digit(rev[i]))
                return spec_error(spec, alias, path_file, line,
                                  "git revision must be 7 to 40 hex digits");
        }
    }

    out->url = dup_body(body, url_len);
    if (!out->url) {
        depspec_free(out);
        return 0;
    }
    if (rev) {
        out->rev = dup_body(rev, strlen(rev));
        if (!out->rev) {
            depspec_free(out);
            return 0;
        }
    }
    out->scheme = DEPSPEC_GIT;
    return 1;
}

int depspec_parse(const char *spec, const char *alias, const char *path, int line, DepSpec *out) {
    depspec_init(out);
    if (!spec || !*spec)
        return spec_error(spec, alias, path, line,
                          "empty spec (expected 'path:', 'registry:' or 'git:')");

    /* 整条 spec 必须是单行 ASCII 且不含空白（ADR-0019 D1）。 */
    for (const char *p = spec; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c >= 0x80 || c == ' ' || c == '\t' || c == '\r' || c == '\n')
            return spec_error(spec, alias, path, line, "spec must be ASCII without spaces or tabs");
    }

    if (strncmp(spec, "path:", 5) == 0)
        return parse_path(spec, spec + 5, alias, path, line, out);
    if (strncmp(spec, "registry:", 9) == 0)
        return parse_registry(spec, spec + 9, alias, path, line, out);
    if (strncmp(spec, "git:", 4) == 0)
        return parse_git(spec, spec + 4, alias, path, line, out);

    const char *colon = strchr(spec, ':');
    if (!colon)
        return spec_error(spec, alias, path, line,
                          "missing scheme (expected 'path:', 'registry:' or 'git:')");

    char scheme[32];
    size_t n = (size_t)(colon - spec);
    if (n >= sizeof(scheme))
        n = sizeof(scheme) - 1;
    memcpy(scheme, spec, n);
    scheme[n] = '\0';
    return spec_error(spec, alias, path, line,
                      "unknown scheme '%s' (expected 'path:', 'registry:' or 'git:')", scheme);
}

void depspec_print(const char *alias, const DepSpec *s) {
    const char *scheme = "none";
    const char *target = "";
    const char *version = "-";
    const char *rev = "-";
    switch (s->scheme) {
    case DEPSPEC_PATH:
        scheme = "path";
        target = s->path ? s->path : "";
        break;
    case DEPSPEC_REGISTRY:
        scheme = "registry";
        target = s->package_id ? s->package_id : "";
        version = s->version_req ? s->version_req : "*";
        break;
    case DEPSPEC_GIT:
        scheme = "git";
        target = s->url ? s->url : "";
        rev = s->rev ? s->rev : "-";
        break;
    default:
        break;
    }
    printf("spec=%s scheme=%s target=%s version=%s rev=%s\n", alias ? alias : "", scheme, target,
           version, rev);
    if (s->has_range)
        depspec_print_range(alias, s);
}

void depspec_print_range(const char *alias, const DepSpec *s) {
    char expanded[512];
    if (!semver_range_expand(&s->range, expanded, sizeof(expanded)))
        return; /* 不应发生：已通过解析的范围必可展开 */
    printf("range=%s req=%s expanded=%s\n", alias ? alias : "",
           s->version_req ? s->version_req : "", expanded);
}

int depspec_source_key(const DepSpec *s, char *out, size_t cap) {
    const char *kind = NULL;
    const char *value = NULL;
    switch (s->scheme) {
    case DEPSPEC_PATH:
        kind = "local";
        value = s->path;
        break;
    case DEPSPEC_REGISTRY:
        kind = "registry";
        value = s->package_id;
        break;
    case DEPSPEC_GIT:
        kind = "git";
        value = s->url;
        break;
    default:
        return 0;
    }
    if (!value)
        return 0;
    int n = snprintf(out, cap, "%s:%s", kind, value);
    return n > 0 && (size_t)n < cap;
}
