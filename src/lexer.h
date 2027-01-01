/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LEXER_H
#define LEXER_H

#include "tokens.h"

typedef struct {
    char *source;      /* 源代码字符串 */
    const char *path;  /* 源文件路径，仅用于诊断定位（不拥有） */
    int pos;           /* 当前字符索引 */
    int line;          /* 当前行号 */
    int col;           /* 当前列号 */
    int length;        /* 源代码长度 */
    char current_char; /* 当前字符 */
} Lexer;

/* 创建词法分析器。path 为源文件路径（诊断定位用，可为 NULL） */
Lexer *lexer_new(const char *source, const char *path);

/* 释放词法分析器 */
void lexer_free(Lexer *lex);

/* 获取下一个 Token */
Token *lexer_next_token(Lexer *lex);

/* 一次性获取所有 Token */
Token **lexer_tokenize(Lexer *lex, int *count);

#endif /* LEXER_H */
