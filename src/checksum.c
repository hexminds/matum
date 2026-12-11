/* checksum.c — ADR-0019 D3 源文件树规范化摘要（TC-0032）
 *
 * 口径（ADR-0019 D3 原文）：
 *   对 Package 根目录下每个普通文件（不含目录、不含符号链接）：
 *     相对路径（POSIX 形式，UTF-8 字节） 0x00
 *     文件字节数的十进制 ASCII 0x00
 *     文件内容的 SHA-256（64 位小写 hex） 0x0A
 *   按「相对路径字节序升序」拼接，对整段字节流再求一次 SHA-256。
 *
 * 排除项只有两条：根目录下的 matum.lock；任一路径段以 '.' 开头的文件或目录。
 * 符号链接不跟随、不参与，遇到即报错（避免摘要随链接目标漂移）。
 *
 * 平台分支（Win32 FindFirstFileA / POSIX opendir+lstat）留在本文件内，未抽到
 * src/platform/：该目录目前只抽象「汇编 + 链接」两件事，目录遍历不是那条契约的一部分
 * （见 TC-0032 卡偏离项 2）。 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "checksum.h"
#include "sha256.h"
#include "utils.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

#define CK_PATH_MAX 2048

typedef struct {
    char *rel;
    unsigned long long size;
    char hex[65];
} Entry;

typedef struct {
    Entry *items;
    int count;
    int cap;
} EntryList;

typedef struct {
    EntryList list;
    int ok;
} Walk;

static int list_add(EntryList *l, const char *rel, unsigned long long size, const char *hex) {
    if (l->count == l->cap) {
        int cap = l->cap ? l->cap * 2 : 16;
        Entry *tmp = (Entry *)realloc(l->items, (size_t)cap * sizeof(Entry));
        if (!tmp)
            return 0;
        l->items = tmp;
        l->cap = cap;
    }
    size_t n = strlen(rel);
    char *copy = (char *)malloc(n + 1);
    if (!copy)
        return 0;
    memcpy(copy, rel, n + 1);
    l->items[l->count].rel = copy;
    l->items[l->count].size = size;
    memcpy(l->items[l->count].hex, hex, 65);
    l->count++;
    return 1;
}

/* 整文件二进制读入；不假设文本，也不依赖 read_file 的 NUL 结尾约定。 */
static unsigned char *read_bytes(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long size = ftell(f);
    if (size < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    unsigned char *buf = (unsigned char *)malloc((size_t)size + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    if (got != (size_t)size) {
        free(buf);
        return NULL;
    }
    *out_len = got;
    return buf;
}

/* rel_dir 为空表示根层；统一用 '/' 分隔，符合 ADR 的「POSIX 形式」。 */
static void join_rel(char *out, size_t cap, const char *rel_dir, const char *name) {
    if (rel_dir[0] == '\0')
        snprintf(out, cap, "%s", name);
    else
        snprintf(out, cap, "%s/%s", rel_dir, name);
}

#ifdef _WIN32

static void walk_dir(Walk *w, const char *abs_dir, const char *rel_dir) {
    char pattern[CK_PATH_MAX];
    snprintf(pattern, sizeof(pattern), "%s\\*", abs_dir);

    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        diag_error(NULL, 0, 0, "cannot read directory '%s'", abs_dir);
        w->ok = 0;
        return;
    }

    do {
        if (!w->ok)
            break;
        const char *name = fd.cFileName;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;
        if (name[0] == '.')
            continue; /* 任一路径段以 '.' 开头即排除（覆盖 .git/、.workbuddy/） */

        char rel[CK_PATH_MAX], abs[CK_PATH_MAX];
        join_rel(rel, sizeof(rel), rel_dir, name);
        snprintf(abs, sizeof(abs), "%s\\%s", abs_dir, name);

        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            diag_error(NULL, 0, 0, "symbolic link '%s' is not allowed in a package tree", rel);
            w->ok = 0;
            break;
        }
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            walk_dir(w, abs, rel);
            continue;
        }
        if (rel_dir[0] == '\0' && strcmp(name, "matum.lock") == 0)
            continue; /* 锁文件自身不参与摘要 */

        size_t len = 0;
        unsigned char *data = read_bytes(abs, &len);
        if (!data) {
            diag_error(NULL, 0, 0, "cannot read file '%s'", rel);
            w->ok = 0;
            break;
        }
        char hex[65];
        sha256_hex(data, len, hex);
        free(data);
        if (!list_add(&w->list, rel, (unsigned long long)len, hex)) {
            w->ok = 0;
            break;
        }
    } while (FindNextFileA(h, &fd));

    FindClose(h);
}

#else /* POSIX */

static void walk_dir(Walk *w, const char *abs_dir, const char *rel_dir) {
    DIR *d = opendir(abs_dir);
    if (!d) {
        diag_error(NULL, 0, 0, "cannot read directory '%s'", abs_dir);
        w->ok = 0;
        return;
    }

    struct dirent *ent;
    while (w->ok && (ent = readdir(d)) != NULL) {
        const char *name = ent->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;
        if (name[0] == '.')
            continue;

        char rel[CK_PATH_MAX], abs[CK_PATH_MAX];
        join_rel(rel, sizeof(rel), rel_dir, name);
        snprintf(abs, sizeof(abs), "%s/%s", abs_dir, name);

        struct stat st;
        if (lstat(abs, &st) != 0) {
            diag_error(NULL, 0, 0, "cannot read file '%s'", rel);
            w->ok = 0;
            break;
        }
        if (S_ISLNK(st.st_mode)) {
            diag_error(NULL, 0, 0, "symbolic link '%s' is not allowed in a package tree", rel);
            w->ok = 0;
            break;
        }
        if (S_ISDIR(st.st_mode)) {
            walk_dir(w, abs, rel);
            continue;
        }
        if (!S_ISREG(st.st_mode))
            continue;
        if (rel_dir[0] == '\0' && strcmp(name, "matum.lock") == 0)
            continue;

        size_t len = 0;
        unsigned char *data = read_bytes(abs, &len);
        if (!data) {
            diag_error(NULL, 0, 0, "cannot read file '%s'", rel);
            w->ok = 0;
            break;
        }
        char hex[65];
        sha256_hex(data, len, hex);
        free(data);
        if (!list_add(&w->list, rel, (unsigned long long)len, hex)) {
            w->ok = 0;
            break;
        }
    }

    closedir(d);
}

#endif /* _WIN32 */

static int cmp_entry(const void *a, const void *b) {
    const Entry *x = (const Entry *)a;
    const Entry *y = (const Entry *)b;
    return strcmp(x->rel, y->rel); /* 相对路径的 UTF-8 字节序 */
}

int checksum_is_dir(const char *path) {
    if (!path || !*path)
        return 0;
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES)
        return 0;
    return (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat st;
    if (stat(path, &st) != 0)
        return 0;
    return S_ISDIR(st.st_mode) ? 1 : 0;
#endif
}

int checksum_tree(const char *root, char out_hex[65]) {
    if (!root || !*root) {
        diag_error(NULL, 0, 0, "cannot read directory '%s'", root ? root : "");
        return 0;
    }

    /* 与 checksum_is_dir 同源判定，但这里要分「不存在」与「不是目录」两句话 */
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(root);
    if (attr == INVALID_FILE_ATTRIBUTES) {
        diag_error(NULL, 0, 0, "cannot read directory '%s'", root);
        return 0;
    }
    if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        diag_error(NULL, 0, 0, "'%s' is not a directory", root);
        return 0;
    }
#else
    struct stat st;
    if (stat(root, &st) != 0) {
        diag_error(NULL, 0, 0, "cannot read directory '%s'", root);
        return 0;
    }
    if (!S_ISDIR(st.st_mode)) {
        diag_error(NULL, 0, 0, "'%s' is not a directory", root);
        return 0;
    }
#endif

    Walk w;
    memset(&w, 0, sizeof(w));
    w.ok = 1;
    walk_dir(&w, root, "");

    int rc = 0;
    if (w.ok) {
        if (w.list.count > 1)
            qsort(w.list.items, (size_t)w.list.count, sizeof(Entry), cmp_entry);

        Sha256Ctx ctx;
        sha256_init(&ctx);
        for (int i = 0; i < w.list.count; i++) {
            char size_buf[32];
            int n = snprintf(size_buf, sizeof(size_buf), "%llu", w.list.items[i].size);
            sha256_update(&ctx, w.list.items[i].rel, strlen(w.list.items[i].rel));
            sha256_update(&ctx, "\0", 1);
            sha256_update(&ctx, size_buf, (size_t)n);
            sha256_update(&ctx, "\0", 1);
            sha256_update(&ctx, w.list.items[i].hex, 64);
            sha256_update(&ctx, "\n", 1);
        }

        unsigned char digest[32];
        sha256_final(&ctx, digest);
        static const char digits[] = "0123456789abcdef";
        for (int i = 0; i < 32; i++) {
            out_hex[i * 2] = digits[digest[i] >> 4];
            out_hex[i * 2 + 1] = digits[digest[i] & 0x0f];
        }
        out_hex[64] = '\0';
        rc = 1;
    }

    for (int i = 0; i < w.list.count; i++)
        free(w.list.items[i].rel);
    free(w.list.items);
    return rc;
}
