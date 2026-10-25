#ifndef PARSER_H
#define PARSER_H

#include "tokens.h"
#include "ast.h"

typedef struct {
    Token **tokens;     /* Token 数组 */
    int     pos;        /* 当前位置 */
    int     count;      /* Token 总数 */
    int     had_error;  /* 是否发生错误 */
} Parser;

/* 创建语法分析器 */
Parser *parser_new(Token **tokens, int count);

/* 释放语法分析器 */
void parser_free(Parser *p);

/* 解析整个程序，返回 AST_PROGRAM 节点 */
ASTNode *parser_parse_program(Parser *p);

#endif /* PARSER_H */
