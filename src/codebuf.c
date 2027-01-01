/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "codebuf.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BUF_INIT_SIZE 4096

void buf_init(CodeBuf *cb) {
    cb->cap = BUF_INIT_SIZE;
    cb->buf = (char *)malloc(cb->cap);
    cb->buf[0] = '\0';
    cb->len = 0;
}

void buf_append(CodeBuf *cb, const char *str) {
    int slen = (int)strlen(str);
    if (cb->len + slen + 1 > cb->cap) {
        while (cb->len + slen + 1 > cb->cap)
            cb->cap *= 2;
        cb->buf = (char *)realloc(cb->buf, cb->cap);
    }

    snprintf(cb->buf + cb->len, cb->cap - cb->len, "%s", str);
    cb->len += slen;
}

void buf_appendf(CodeBuf *cb, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char tmp[512];
    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    buf_append(cb, tmp);
}
