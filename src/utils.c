/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "utils.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int g_verbose = 0;
static int g_diag_error_count = 0;

void diag_error(const char *file, int line, int col, const char *fmt, ...) {
    g_diag_error_count++;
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

int diag_error_count(void) { return g_diag_error_count; }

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

int literal_has_int128_suffix(const char *text) {
    if (!text)
        return 0;
    size_t n = strlen(text);
    if (n < 4)
        return 0;
    if (strcmp(text + n - 4, "i128") == 0 || strcmp(text + n - 4, "u128") == 0)
        return 1;
    return 0;
}

/* 64x64 -> 高 64 位，避免依赖编译器 __int128 扩展 */
static unsigned long long mul_hi64(unsigned long long a, unsigned long long b) {
    unsigned long long a0 = (unsigned int)a, a1 = a >> 32;
    unsigned long long b0 = (unsigned int)b, b1 = b >> 32;
    unsigned long long p00 = a0 * b0, p01 = a0 * b1;
    unsigned long long p10 = a1 * b0, p11 = a1 * b1;
    unsigned long long mid = (p00 >> 32) + (unsigned int)p01 + (unsigned int)p10;
    return p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
}

int parse_int128_literal(const char *text, unsigned long long *out_lo, unsigned long long *out_hi,
                         int *is_unsigned) {
    if (!text || !out_lo || !out_hi)
        return 0;
    char clean[128];
    size_t out = 0;
    for (const char *p = text; *p && out < sizeof(clean) - 1; p++) {
        if (*p != '_')
            clean[out++] = *p;
    }
    clean[out] = '\0';
    int uns = 0;
    size_t n = strlen(clean);
    if (n >= 4 && strcmp(clean + n - 4, "i128") == 0) {
        clean[n - 4] = '\0';
        uns = 0;
    } else if (n >= 4 && strcmp(clean + n - 4, "u128") == 0) {
        clean[n - 4] = '\0';
        uns = 1;
    }
    if (is_unsigned)
        *is_unsigned = uns;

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
    if (*digits == '\0')
        return 0;

    unsigned long long hi = 0, lo = 0;
    for (const char *p = digits; *p; p++) {
        int d;
        if (*p >= '0' && *p <= '9')
            d = *p - '0';
        else if (*p >= 'a' && *p <= 'f')
            d = 10 + (*p - 'a');
        else if (*p >= 'A' && *p <= 'F')
            d = 10 + (*p - 'A');
        else
            return 0;
        if (d >= base)
            return 0;

        unsigned long long lo_hi_part = mul_hi64(lo, (unsigned long long)base);
        unsigned long long hi_part = hi * (unsigned long long)base;
        if (hi != 0 && hi_part / (unsigned long long)base != hi)
            return 0;
        unsigned long long next_hi = lo_hi_part + hi_part;
        if (next_hi < lo_hi_part)
            return 0;
        unsigned long long lo_prod = lo * (unsigned long long)base;
        unsigned long long next_lo = lo_prod + (unsigned long long)d;
        if (next_lo < lo_prod) {
            next_hi++;
            if (next_hi == 0)
                return 0;
        }
        hi = next_hi;
        lo = next_lo;
    }
    if (!uns && (hi >> 63) != 0)
        return 0;
    *out_lo = lo;
    *out_hi = hi;
    return 1;
}

char *safe_strdup(const char *s) {
    if (!s)
        return NULL;
    size_t len = strlen(s) + 1;
    char *copy = (char *)malloc(len);
    if (!copy)
        return NULL;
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
    if (array != NULL && needed <= *capacity)
        return array;
    int cap = *capacity > 0 ? *capacity : 16;
    while (cap < needed)
        cap *= 2;
    void *next = realloc(array, (size_t)cap * element_size);
    if (!next) {
        fprintf(stderr, "fatal: out of memory growing symbol table\n");
        exit(1);
    }
    *capacity = cap;
    return next;
}
