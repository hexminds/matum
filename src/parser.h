/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef PARSER_H
#define PARSER_H

#include "ast.h"
#include "platform/platform.h"
#include "tokens.h"

#define PARSER_MAX_IMPORT_ALIASES 64
#define PARSER_MAX_TYPE_PARAMS 16
#define PARSER_MAX_TRAITS 64

typedef struct {
    Token **tokens;   /* Token 数组 */
    const char *path; /* 源文件路径，仅用于诊断定位（不拥有） */
    int pos;          /* 当前位置 */
    int count;        /* Token 总数 */
    int had_error;    /* 是否发生错误 */

    /* 本文件中已解析的 import 别名，用于识别 `alias.name` 限定访问。 */
    char *import_aliases[PARSER_MAX_IMPORT_ALIASES];
    int import_alias_count;

    /* 当前作用域的类型参数名列表（泛型模板体解析用，栈式保存/恢复）。 */
    char *type_param_names[PARSER_MAX_TYPE_PARAMS];
    int type_param_count;

    /* 本文件已声明的 trait 名，用于阻止 trait 被当类型用（ADR-0035）。 */
    char *trait_names[PARSER_MAX_TRAITS];
    int trait_name_count;
} Parser;

/* 创建语法分析器。path 为源文件路径（诊断定位用，可为 NULL） */
Parser *parser_new(Token **tokens, int count, const char *path);

/* 释放语法分析器 */
void parser_free(Parser *p);

/* 解析整个程序，返回 AST_PROGRAM 节点 */
ASTNode *parser_parse_program(Parser *p);

/* ADR-0056: inject target snapshot before parsing root program */
void parser_set_cfg_target(CfgTargetInfo info);

#endif /* PARSER_H */
