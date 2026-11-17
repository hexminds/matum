#ifndef PARSER_H
#define PARSER_H

#include "tokens.h"
#include "ast.h"

#define PARSER_MAX_IMPORT_ALIASES 64

typedef struct {
    Token **tokens;     /* Token 数组 */
    const char *path;   /* 源文件路径，仅用于诊断定位（不拥有） */
    int     pos;        /* 当前位置 */
    int     count;      /* Token 总数 */
    int     had_error;  /* 是否发生错误 */

    /* 本文件中已解析的 import 别名，用于识别 `alias.name` 限定访问。 */
    char   *import_aliases[PARSER_MAX_IMPORT_ALIASES];
    int     import_alias_count;
} Parser;

/* 创建语法分析器。path 为源文件路径（诊断定位用，可为 NULL） */
Parser *parser_new(Token **tokens, int count, const char *path);

/* 释放语法分析器 */
void parser_free(Parser *p);

/* 解析整个程序，返回 AST_PROGRAM 节点 */
ASTNode *parser_parse_program(Parser *p);

#endif /* PARSER_H */
