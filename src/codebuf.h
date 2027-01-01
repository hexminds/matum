/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef CODEBUF_H
#define CODEBUF_H

/* 汇编文本输出缓冲：codegen 与目标后端共享 */
typedef struct {
    char *buf;
    int len;
    int cap;
} CodeBuf;

void buf_init(CodeBuf *cb);
void buf_append(CodeBuf *cb, const char *str);
void buf_appendf(CodeBuf *cb, const char *fmt, ...);

#endif /* CODEBUF_H */
