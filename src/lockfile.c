/* lockfile.c — ADR-0019 / TC-0030 `matum.lock` v1 只读解析
 *
 * 只校验格式：`version = 1`、`[[package]]` 四字段、键顺序、条目排序、source 三型与
 * checksum 摘要格式。不获取依赖、不求解版本、不计算/比对校验和、不写锁文件。
 * 与 `matum.toml` 解析器相互独立（ADR-0019 D4）：不接受 `[package]`、不接受注释。 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "lockfile.h"
#include "manifest.h"
#include "utils.h"

static const char *const PACKAGE_KEYS[4] = {"name", "version", "source", "checksum"};

void lockfile_init(LockFile *lf) {
    lf->format_version = 0;
    lf->packages = NULL;
    lf->count = 0;
    lf->cap = 0;
}

void lockfile_free(LockFile *lf) {
    for (int i = 0; i < lf->count; i++) {
        free(lf->packages[i].name);
        free(lf->packages[i].version);
        free(lf->packages[i].source);
        free(lf->packages[i].checksum);
    }
    free(lf->packages);
    lockfile_init(lf);
}

void lockfile_print(const LockFile *lf) {
    printf("version=%d\n", lf->format_version);
    for (int i = 0; i < lf->count; i++) {
        printf("package=%s %s %s %s\n",
               lf->packages[i].name, lf->packages[i].version,
               lf->packages[i].source, lf->packages[i].checksum);
    }
}

static char *skip_ws(char *p) {
    while (*p == ' ' || *p == '\t')
        p++;
    return p;
}

static int is_key_char(char c) {
    return isalnum((unsigned char)c) || c == '-' || c == '_';
}

/* 解析双引号字符串；结束后只允许行尾空白。 */
static char *parse_quoted(char **pp, const char *path, int line, const char *field) {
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
    p = skip_ws(p);
    if (*p != '\0') {
        diag_error(path, line, 0, "unexpected trailing text after field '%s'", field);
        free(out);
        return NULL;
    }
    *pp = p;
    return out;
}

/* 64 位小写 hex 的 sha256 摘要。 */
static int valid_checksum(const char *s) {
    if (!s || strncmp(s, "sha256:", 7) != 0)
        return 0;
    const char *h = s + 7;
    if (strlen(h) != 64)
        return 0;
    for (const char *p = h; *p; p++) {
        if (!((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f')))
            return 0;
    }
    return 1;
}

/* 相对路径：非空、非绝对、无反斜杠/盘符、无空段、无空白。 */
static int valid_rel_path(const char *s) {
    if (!s || !*s || *s == '/' || strchr(s, '\\') || strchr(s, ':'))
        return 0;
    const char *seg = s;
    for (const char *p = s;; p++) {
        if (*p == '/' || *p == '\0') {
            if (p == seg)
                return 0;
            if (*p == '\0')
                break;
            seg = p + 1;
        } else if (isspace((unsigned char)*p)) {
            return 0;
        }
    }
    return 1;
}

/* 仅 https://，不得含 userinfo（scheme 后的第一个 '/' 之前不得出现 '@'）。 */
static int valid_https_url(const char *s, size_t len) {
    static const char prefix[] = "https://";
    if (len <= sizeof(prefix) - 1 || strncmp(s, prefix, sizeof(prefix) - 1) != 0)
        return 0;
    size_t host_start = sizeof(prefix) - 1;
    size_t slash = host_start;
    while (slash < len && s[slash] != '/')
        slash++;
    for (size_t i = host_start; i < slash; i++) {
        if (s[i] == '@' || isspace((unsigned char)s[i]))
            return 0;
    }
    return slash > host_start;
}

static int is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/* source 三型（ADR-0019 D3）。 */
static int valid_source(const char *s) {
    if (!s)
        return 0;
    if (strncmp(s, "local:", 6) == 0)
        return valid_rel_path(s + 6);
    if (strncmp(s, "registry:", 9) == 0) {
        const char *id = s + 9;
        return strchr(id, '@') == NULL && manifest_valid_package_id(id);
    }
    if (strncmp(s, "git:", 4) == 0) {
        const char *url = s + 4;
        const char *hash = strrchr(url, '#');
        if (!hash)
            return 0;
        if (!valid_https_url(url, (size_t)(hash - url)))
            return 0;
        const char *rev = hash + 1;
        if (strlen(rev) != 40)
            return 0;
        for (const char *p = rev; *p; p++) {
            if (!is_hex(*p))
                return 0;
        }
        return 1;
    }
    return 0;
}

/* 关闭当前块：四个字段必须齐全。 */
static int close_block(int key_index, const char *path, int block_line) {
    if (key_index >= 4)
        return 1;
    diag_error(path, block_line, 0, "field '%s' is missing in [[package]]",
               PACKAGE_KEYS[key_index]);
    return 0;
}

/* 第 i 个条目必须相对第 i-1 个按 (name, version) 字节序严格升序；相等视为重复包。 */
static int check_order(const LockFile *lf, int i, const char *path) {
    if (i == 0)
        return 1;
    const LockPackage *prev = &lf->packages[i - 1];
    const LockPackage *cur = &lf->packages[i];
    int cmp = strcmp(prev->name, cur->name);
    if (cmp > 0 || (cmp == 0 && strcmp(prev->version, cur->version) > 0)) {
        diag_error(path, 0, 0, "packages must be sorted by (name, version)");
        return 0;
    }
    if (cmp == 0 && strcmp(prev->version, cur->version) == 0) {
        diag_error(path, 0, 0, "duplicate package '%s' version '%s'",
                   cur->name, cur->version);
        return 0;
    }
    return 1;
}

int lockfile_parse(const char *path, LockFile *lf) {
    lockfile_init(lf);
    char *text = read_file(path);
    if (!text) {
        diag_error(path, 0, 0, "cannot read lock file");
        return 0;
    }

    int ok = 1;
    int seen_version = 0;
    int in_pkg = 0;
    int key_index = 0;
    int block_line = 0;
    int blanks = 0;
    int line_no = 0;
    char *cursor = text;

    while (cursor && *cursor) {
        char *eol = strchr(cursor, '\n');
        if (eol) *eol = '\0';
        char *line_end = cursor + strlen(cursor);
        while (line_end > cursor && (line_end[-1] == '\r' || line_end[-1] == ' ' ||
                                     line_end[-1] == '\t'))
            *--line_end = '\0';
        line_no++;
        char *p = skip_ws(cursor);

        if (*p == '\0') {
            if (in_pkg) {
                if (!close_block(key_index, path, block_line)) { ok = 0; goto next_line; }
                in_pkg = 0;
            }
            blanks++;
            goto next_line;
        }

        if (!seen_version) {
            char key[16];
            size_t kn = 0;
            while (is_key_char(*p) && kn + 1 < sizeof(key))
                key[kn++] = *p++;
            key[kn] = '\0';
            char *eq = skip_ws(p);
            if (strcmp(key, "version") != 0 || *eq != '=') {
                diag_error(path, line_no, 0, "lock file must start with 'version = 1'");
                ok = 0;
                goto next_line;
            }
            char *value = skip_ws(eq + 1);
            if (strcmp(value, "1") != 0) {
                diag_error(path, line_no, 0,
                           "unsupported lock format version '%s' (expected 1)", value);
                ok = 0;
                goto next_line;
            }
            lf->format_version = 1;
            seen_version = 1;
            blanks = 0;
            goto next_line;
        }

        if (*p == '#') {
            diag_error(path, line_no, 0, "comments are not allowed in lock file");
            ok = 0;
            goto next_line;
        }

        if (strncmp(p, "[[", 2) == 0) {
            if (strcmp(p, "[[package]]") != 0) {
                diag_error(path, line_no, 0, "unknown table header '%.32s'", p);
                ok = 0;
                goto next_line;
            }
            if (in_pkg) {
                diag_error(path, block_line, 0, "field '%s' is missing in [[package]]",
                           PACKAGE_KEYS[key_index]);
                ok = 0;
                goto next_line;
            }
            if (blanks != 1) {
                diag_error(path, line_no, 0,
                           "expected exactly one blank line before [[package]]");
                ok = 0;
                goto next_line;
            }
            LockPackage *tmp = (LockPackage *)grow_array(lf->packages, &lf->cap,
                                                         lf->count + 1,
                                                         sizeof(LockPackage));
            if (!tmp) { ok = 0; goto next_line; }
            lf->packages = tmp;
            lf->packages[lf->count].name = NULL;
            lf->packages[lf->count].version = NULL;
            lf->packages[lf->count].source = NULL;
            lf->packages[lf->count].checksum = NULL;
            lf->packages[lf->count].line = line_no;
            lf->count++;
            in_pkg = 1;
            key_index = 0;
            block_line = line_no;
            blanks = 0;
            goto next_line;
        }

        if (*p == '[') {
            diag_error(path, line_no, 0, "unknown table header '%.32s'", p);
            ok = 0;
            goto next_line;
        }

        if (!in_pkg) {
            diag_error(path, line_no, 0, "unexpected line outside [[package]]");
            ok = 0;
            goto next_line;
        }

        {
            char key[32];
            size_t kn = 0;
            while (is_key_char(*p) && kn + 1 < sizeof(key))
                key[kn++] = *p++;
            key[kn] = '\0';
            char *eq = skip_ws(p);
            if (*eq != '=') {
                diag_error(path, line_no, 0, "expected '=' after field '%s'", key);
                ok = 0;
                goto next_line;
            }
            if (key_index >= 4) {
                diag_error(path, line_no, 0, "unexpected field '%s' in [[package]]", key);
                ok = 0;
                goto next_line;
            }
            int found = -1;
            for (int i = 0; i < 4; i++) {
                if (strcmp(key, PACKAGE_KEYS[i]) == 0) { found = i; break; }
            }
            if (found < 0) {
                diag_error(path, line_no, 0, "unknown field '%s' in [[package]]", key);
                ok = 0;
                goto next_line;
            }
            if (found < key_index) {
                diag_error(path, line_no, 0, "duplicate field '%s' in [[package]]", key);
                ok = 0;
                goto next_line;
            }
            if (found > key_index) {
                diag_error(path, line_no, 0, "field '%s' out of order (expected '%s')",
                           key, PACKAGE_KEYS[key_index]);
                ok = 0;
                goto next_line;
            }
            char *vp = skip_ws(eq + 1);
            char *value = parse_quoted(&vp, path, line_no, key);
            if (!value) { ok = 0; goto next_line; }
            LockPackage *pkg = &lf->packages[lf->count - 1];
            if (found == 0) pkg->name = value;
            else if (found == 1) pkg->version = value;
            else if (found == 2) pkg->source = value;
            else pkg->checksum = value;
            key_index++;
        }

    next_line:
        if (!eol) break;
        cursor = eol + 1;
    }

    if (in_pkg && ok) {
        if (!close_block(key_index, path, block_line)) ok = 0;
        in_pkg = 0;
    }
    if (ok && !seen_version) {
        diag_error(path, 0, 0, "lock file must start with 'version = 1'");
        ok = 0;
    }

    if (ok) {
        for (int i = 0; i < lf->count; i++) {
            LockPackage *pkg = &lf->packages[i];
            if (!manifest_valid_package_id(pkg->name)) {
                diag_error(path, 0, 0, "invalid package name '%s'", pkg->name);
                ok = 0;
                break;
            }
            if (!manifest_valid_semver(pkg->version)) {
                diag_error(path, 0, 0, "invalid package version '%s'", pkg->version);
                ok = 0;
                break;
            }
            if (!valid_source(pkg->source)) {
                diag_error(path, 0, 0, "invalid source '%s'", pkg->source);
                ok = 0;
                break;
            }
            if (!valid_checksum(pkg->checksum)) {
                diag_error(path, 0, 0, "invalid checksum '%s'", pkg->checksum);
                ok = 0;
                break;
            }
            if (!check_order(lf, i, path)) { ok = 0; break; }
        }
    }

    free(text);
    if (!ok) lockfile_free(lf);
    return ok;
}
