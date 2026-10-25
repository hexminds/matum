#ifndef LEXER_H
#define LEXER_H

#include "tokens.h"

typedef struct {
    char   *source;         /* 源代码字符串 */
    int     pos;            /* 当前字符索引 */
    int     line;           /* 当前行号 */
    int     col;            /* 当前列号 */
    int     length;         /* 源代码长度 */
    char    current_char;   /* 当前字符 */
} Lexer;

/* 创建词法分析器 */
Lexer *lexer_new(const char *source);

/* 释放词法分析器 */
void lexer_free(Lexer *lex);

/* 获取下一个 Token */
Token *lexer_next_token(Lexer *lex);

/* 一次性获取所有 Token */
Token **lexer_tokenize(Lexer *lex, int *count);

#endif /* LEXER_H */
