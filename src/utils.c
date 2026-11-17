#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "utils.h"

int g_verbose = 0;

void diag_error(const char *file, int line, int col, const char *fmt, ...)
{
    if (file && *file)
        fprintf(stderr, "%s:", file);
    if (line > 0)
        fprintf(stderr, "%d:", line);
    if (line > 0 && col > 0)
        fprintf(stderr, "%d:", col);
    fprintf(stderr, " error: ");

    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);

    fputc('\n', stderr);
}

char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "error: cannot open file '%s'\n", path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *buf = (char *)malloc(size + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    fread(buf, 1, size, f);
    buf[size] = '\0';
    fclose(f);
    return buf;
}

long long parse_int_literal(const char *text) {
    char clean[128];
    size_t out = 0;
    if (!text)
        return 0;
    for (const char *p = text; *p && out < sizeof(clean) - 1; p++) {
        if (*p != '_')
            clean[out++] = *p;
    }
    clean[out] = '\0';

    int base = 10;
    const char *digits = clean;
    if (clean[0] == '0' && (clean[1] == 'x' || clean[1] == 'X')) {
        base = 16;
        digits = clean + 2;
    } else if (clean[0] == '0' && (clean[1] == 'o' || clean[1] == 'O')) {
        base = 8;
        digits = clean + 2;
    } else if (clean[0] == '0' && (clean[1] == 'b' || clean[1] == 'B')) {
        base = 2;
        digits = clean + 2;
    }
    return strtoll(digits, NULL, base);
}

char *safe_strdup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s) + 1;
    char *copy = (char *)malloc(len);
    if (!copy) return NULL;
    memcpy(copy, s, len);
    return copy;
}

int write_file(const char *path, const char *content) {
    FILE *f = fopen(path, "w");
    if (!f) {
        fprintf(stderr, "error: cannot write file '%s'\n", path);
        return 0;
    }
    fprintf(f, "%s", content);
    fclose(f);
    return 1;
}

/* 符号表动态扩容：容量按 2 倍增长，保证任何规模都不再受固定上限约束。
 * 分配失败视为致命错误（继续运行只会产生错误输出）。 */
void *grow_array(void *array, int *capacity, int needed, size_t element_size) {
    if (array != NULL && needed <= *capacity) return array;
    int cap = *capacity > 0 ? *capacity : 16;
    while (cap < needed) cap *= 2;
    void *next = realloc(array, (size_t)cap * element_size);
    if (!next) {
        fprintf(stderr, "fatal: out of memory growing symbol table\n");
        exit(1);
    }
    *capacity = cap;
    return next;
}

