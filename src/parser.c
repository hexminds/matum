#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "parser.h"

Parser *parser_new(Token **tokens, int count) {
    Parser *p = (Parser *)malloc(sizeof(Parser));
    p->tokens = tokens;
    p->pos = 0;
    p->count = count;
    p->had_error = 0;
    return p;
}

void parser_free(Parser *p) {
    free(p);
}

/* ---- 辅助函数 ---- */

static Token *current(Parser *p) {
    return p->tokens[p->pos];
}

static Token *peek_token(Parser *p) {
    if (p->pos + 1 < p->count)
        return p->tokens[p->pos + 1];
    return p->tokens[p->count - 1];
}

static Token *advance(Parser *p) {
    Token *tok = current(p);
    if (p->pos < p->count - 1)
        p->pos++;
    return tok;
}

static Token *expect(Parser *p, TokenType type, const char *msg) {
    Token *tok = current(p);
    if (tok->type != type) {
        fprintf(stderr, "parse error at line %d col %d: expected %s, got '%s' (%s)\n",
                tok->line, tok->col, msg, tok->literal, tok_type_name(tok->type));
        p->had_error = 1;
        if (tok->type != TOK_EOF)
            advance(p);
        return tok;
    }
    return advance(p);
}

/* ---- 前向声明 ---- */
static ASTNode *parse_expr(Parser *p);
static ASTNode *parse_block(Parser *p);
static ASTNode *parse_stmt(Parser *p);

/* ---- 表达式解析 ---- */

/* primary = NUMBER | STRING | IDENT [ "[" expr "]" | "(" args ")" ] | "(" expr ")" */
static ASTNode *parse_primary(Parser *p) {
    Token *tok = current(p);

    if (tok->type == TOK_NUMBER) {
        advance(p);
        return ast_new_number(tok->literal);
    }

    if (tok->type == TOK_FLOAT) {
        advance(p);
        return ast_new_float(tok->literal);
    }

    if (tok->type == TOK_STRING) {
        advance(p);
        return ast_new_string(tok->literal);
    }

    if (tok->type == TOK_IDENT) {
        Token *ident_tok = advance(p);

        /* 数组访问: arr[expr] */
        if (current(p)->type == TOK_LBRACKET) {
            advance(p); /* 吞掉 [ */
            ASTNode *index = parse_expr(p);
            expect(p, TOK_RBRACKET, "]");
            return ast_new_array_access(ident_tok->literal, index);
        }

        /* 函数调用: func(args) */
        if (current(p)->type == TOK_LPAREN) {
            advance(p); /* 吞掉 ( */

            ASTNode **args = NULL;
            int arg_count = 0;
            int arg_cap = 0;

            if (current(p)->type != TOK_RPAREN) {
                arg_cap = 4;
                args = (ASTNode **)malloc(sizeof(ASTNode *) * arg_cap);

                do {
                    if (arg_count >= arg_cap) {
                        arg_cap *= 2;
                        args = (ASTNode **)realloc(args, sizeof(ASTNode *) * arg_cap);
                    }
                    args[arg_count++] = parse_expr(p);
                } while (current(p)->type == TOK_COMMA && advance(p));
            }

            expect(p, TOK_RPAREN, ")");
            return ast_new_func_call(ident_tok->literal, args, arg_count);
        }

        return ast_new_ident(ident_tok->literal);
    }

    if (tok->type == TOK_LPAREN) {
        advance(p); /* 吞掉 ( */
        ASTNode *expr = parse_expr(p);
        expect(p, TOK_RPAREN, ")");
        return expr;
    }

    fprintf(stderr, "parse error at line %d col %d: unexpected token '%s'\n",
            tok->line, tok->col, tok->literal);
    p->had_error = 1;
    advance(p);
    return ast_new_number("0");
}

/* unary = "-" unary | primary */
static ASTNode *parse_unary(Parser *p) {
    if (current(p)->type == TOK_MINUS) {
        advance(p);
        ASTNode *expr = parse_unary(p);
        return ast_new_unary("-", expr);
    }
    return parse_primary(p);
}

/* muldiv = unary { ("*" | "/" | "%") unary } */
static ASTNode *parse_muldiv(Parser *p) {
    ASTNode *left = parse_unary(p);

    while (current(p)->type == TOK_STAR || current(p)->type == TOK_SLASH ||
           current(p)->type == TOK_PERCENT) {
        char op_str[2];
        Token *op = current(p);
        op_str[0] = op->literal[0];
        op_str[1] = '\0';
        advance(p);
        ASTNode *right = parse_unary(p);
        left = ast_new_binary(op_str, left, right);
    }

    return left;
}

/* addsub = muldiv { ("+" | "-") muldiv } */
static ASTNode *parse_addsub(Parser *p) {
    ASTNode *left = parse_muldiv(p);

    while (current(p)->type == TOK_PLUS || current(p)->type == TOK_MINUS) {
        char op_str[2];
        Token *op = current(p);
        op_str[0] = op->literal[0];
        op_str[1] = '\0';
        advance(p);
        ASTNode *right = parse_muldiv(p);
        left = ast_new_binary(op_str, left, right);
    }

    return left;
}

/* comparison = addsub { ("==" | "!=" | "<" | "<=" | ">" | ">=") addsub } */
static ASTNode *parse_comparison(Parser *p) {
    ASTNode *left = parse_addsub(p);

    TokenType type = current(p)->type;
    while (type == TOK_EQ || type == TOK_NE ||
           type == TOK_LT || type == TOK_LE ||
           type == TOK_GT || type == TOK_GE) {
        Token *op = advance(p);
        ASTNode *right = parse_addsub(p);
        left = ast_new_binary(op->literal, left, right);
        type = current(p)->type;
    }

    return left;
}

/* and_expr = comparison { "&&" comparison } */
static ASTNode *parse_and(Parser *p) {
    ASTNode *left = parse_comparison(p);
    while (current(p)->type == TOK_AND) {
        advance(p);
        ASTNode *right = parse_comparison(p);
        left = ast_new_binary("&&", left, right);
    }
    return left;
}

/* or_expr = and_expr { "||" and_expr } */
static ASTNode *parse_or(Parser *p) {
    ASTNode *left = parse_and(p);
    while (current(p)->type == TOK_OR) {
        advance(p);
        ASTNode *right = parse_and(p);
        left = ast_new_binary("||", left, right);
    }
    return left;
}

/* expr = or_expr */
static ASTNode *parse_expr(Parser *p) {
    return parse_or(p);
}

/* ---- 类型解析 ---- */

/* type_spec = "int" | "char" | "void" | "bool" | "i8" | ... | "usize" | "isize" */
static VarType parse_type_spec(Parser *p) {
    TokenType t = current(p)->type;
    if (t == TOK_INT)    { advance(p); return TYPE_INT; }
    if (t == TOK_CHAR)   { advance(p); return TYPE_CHAR; }
    if (t == TOK_STRING_TYPE) { advance(p); return TYPE_STRING; }
    if (t == TOK_VOID)   { advance(p); return TYPE_VOID; }
    if (t == TOK_BOOL)   { advance(p); return TYPE_BOOL; }
    if (t == TOK_I8)     { advance(p); return TYPE_I8; }
    if (t == TOK_I16)    { advance(p); return TYPE_I16; }
    if (t == TOK_I32)    { advance(p); return TYPE_I32; }
    if (t == TOK_I64)    { advance(p); return TYPE_I64; }
    if (t == TOK_U8)     { advance(p); return TYPE_U8; }
    if (t == TOK_U16)    { advance(p); return TYPE_U16; }
    if (t == TOK_U32)    { advance(p); return TYPE_U32; }
    if (t == TOK_U64)    { advance(p); return TYPE_U64; }
    if (t == TOK_F32)    { advance(p); return TYPE_F32; }
    if (t == TOK_F64)    { advance(p); return TYPE_F64; }
    if (t == TOK_BYTE)   { advance(p); return TYPE_BYTE; }
    if (t == TOK_USIZE)  { advance(p); return TYPE_USIZE; }
    if (t == TOK_ISIZE)  { advance(p); return TYPE_ISIZE; }
    fprintf(stderr, "parse error at line %d: expected type, got '%s'\n",
            current(p)->line, current(p)->literal);
    p->had_error = 1;
    advance(p);
    return TYPE_I32;
}

static int is_type_token(TokenType t) {
    return t == TOK_INT || t == TOK_CHAR || t == TOK_STRING_TYPE || t == TOK_VOID ||
           t == TOK_BOOL || t == TOK_I8 || t == TOK_I16 || t == TOK_I32 || t == TOK_I64 ||
           t == TOK_U8 || t == TOK_U16 || t == TOK_U32 || t == TOK_U64 ||
           t == TOK_F32 || t == TOK_F64 || t == TOK_BYTE || t == TOK_USIZE || t == TOK_ISIZE;
}

/* ---- 语句解析 ---- */

/* 变量声明或数组声明: type IDENT [ "[" NUMBER "]" ] [ "=" expr ] ";" */
static ASTNode *parse_var_decl(Parser *p) {
    VarType type = parse_type_spec(p);
    Token *name = expect(p, TOK_IDENT, "variable name");

    /* 数组声明: type IDENT "[" NUMBER "]" */
    if (current(p)->type == TOK_LBRACKET) {
        if (type == TYPE_STRING) {
            fprintf(stderr, "parse error at line %d: String arrays are not supported\n",
                    current(p)->line);
            p->had_error = 1;
            return NULL;
        }
        advance(p); /* 吞掉 [ */
        Token *size_tok = expect(p, TOK_NUMBER, "array size");
        int size = atoi(size_tok->literal);
        expect(p, TOK_RBRACKET, "]");
        expect(p, TOK_SEMICOLON, ";");
        return ast_new_array_decl(type, name->literal, size);
    }

    /* 普通变量声明 */
    ASTNode *init = NULL;
    if (current(p)->type == TOK_ASSIGN) {
        advance(p); /* 吞掉 = */
        init = parse_expr(p);
    }

    expect(p, TOK_SEMICOLON, ";");
    return ast_new_var_decl(type, name->literal, init);
}

/* 赋值或数组赋值或函数调用: IDENT ( "=" expr | "[" expr "]" "=" expr | "(" args ")" ) ";" */
static ASTNode *parse_assign_or_call(Parser *p) {
    Token *name = current(p);

    /* 数组元素赋值: arr[idx] = expr */
    if (peek_token(p)->type == TOK_LBRACKET) {
        advance(p); /* 吞掉 IDENT */
        advance(p); /* 吞掉 [ */
        ASTNode *index = parse_expr(p);
        expect(p, TOK_RBRACKET, "]");
        expect(p, TOK_ASSIGN, "=");
        ASTNode *expr = parse_expr(p);
        expect(p, TOK_SEMICOLON, ";");
        return ast_new_array_assign(name->literal, index, expr);
    }

    /* 普通赋值: x = expr */
    if (peek_token(p)->type == TOK_ASSIGN) {
        advance(p); /* 吞掉 IDENT */
        advance(p); /* 吞掉 = */
        ASTNode *expr = parse_expr(p);
        expect(p, TOK_SEMICOLON, ";");
        return ast_new_assign(name->literal, expr);
    }

    /* 函数调用 */
    if (peek_token(p)->type == TOK_LPAREN) {
        ASTNode *call = parse_primary(p); /* 返回 AST_FUNC_CALL */
        expect(p, TOK_SEMICOLON, ";");
        return ast_new_expr_stmt(call);
    }

    fprintf(stderr, "parse error at line %d col %d: unexpected token after '%s'\n",
            name->line, name->col, name->literal);
    p->had_error = 1;
    advance(p);
    return NULL;
}

/* if 语句 */
static ASTNode *parse_if(Parser *p) {
    advance(p); /* 吞掉 if */
    expect(p, TOK_LPAREN, "(");
    ASTNode *cond = parse_expr(p);
    expect(p, TOK_RPAREN, ")");
    ASTNode *body = parse_block(p);
    ASTNode *else_body = NULL;

    if (current(p)->type == TOK_ELSE) {
        advance(p); /* 吞掉 else */
        if (current(p)->type == TOK_IF) {
            else_body = ast_new_block();
            ast_add_stmt(else_body, parse_if(p));
        } else {
            else_body = parse_block(p);
        }
    }

    return ast_new_if(cond, body, else_body);
}

/* while 语句 */
static ASTNode *parse_while(Parser *p) {
    advance(p); /* 吞掉 while */
    expect(p, TOK_LPAREN, "(");
    ASTNode *cond = parse_expr(p);
    expect(p, TOK_RPAREN, ")");
    ASTNode *body = parse_block(p);
    return ast_new_while(cond, body);
}

/* return 语句 */
static ASTNode *parse_return(Parser *p) {
    advance(p); /* 吞掉 return */
    ASTNode *expr = NULL;
    /* void 函数可能 return; 没有表达式 */
    if (current(p)->type != TOK_SEMICOLON) {
        expr = parse_expr(p);
    }
    expect(p, TOK_SEMICOLON, ";");
    return ast_new_return(expr);
}

/* continue 语句 */
static ASTNode *parse_continue(Parser *p) {
    advance(p); /* 吞掉 continue */
    expect(p, TOK_SEMICOLON, ";");
    return ast_new_continue();
}

/* break 语句 */
static ASTNode *parse_break(Parser *p) {
    advance(p); /* 吞掉 break */
    expect(p, TOK_SEMICOLON, ";");
    return ast_new_break();
}

/* block = "{" { stmt } "}" */
static ASTNode *parse_block(Parser *p) {
    ASTNode *block = ast_new_block();
    expect(p, TOK_LBRACE, "{");

    while (current(p)->type != TOK_RBRACE && current(p)->type != TOK_EOF) {
        ASTNode *stmt = parse_stmt(p);
        if (stmt) {
            ast_add_stmt(block, stmt);
        }
    }

    expect(p, TOK_RBRACE, "}");
    return block;
}

/* stmt */
static ASTNode *parse_stmt(Parser *p) {
    TokenType type = current(p)->type;

    switch (type) {
        case TOK_INT:
        case TOK_CHAR:
        case TOK_STRING_TYPE:
        case TOK_VOID:
        case TOK_BOOL:
        case TOK_I8:
        case TOK_I16:
        case TOK_I32:
        case TOK_I64:
        case TOK_U8:
        case TOK_U16:
        case TOK_U32:
        case TOK_U64:
        case TOK_F32:
        case TOK_F64:
        case TOK_BYTE:
        case TOK_USIZE:
        case TOK_ISIZE:
            return parse_var_decl(p);

        case TOK_IDENT:
            return parse_assign_or_call(p);

        case TOK_IF:
            return parse_if(p);

        case TOK_WHILE:
            return parse_while(p);

        case TOK_RETURN:
            return parse_return(p);

        case TOK_CONTINUE:
            return parse_continue(p);

        case TOK_BREAK:
            return parse_break(p);

        case TOK_RBRACE:
        case TOK_EOF:
            return NULL;

        default:
            fprintf(stderr, "parse error at line %d col %d: unexpected token '%s'\n",
                    current(p)->line, current(p)->col, current(p)->literal);
            p->had_error = 1;
            advance(p);
            return NULL;
    }
}

/* func_def = [ "extern" ] type IDENT "(" [params] ")" block */
/* params = type IDENT { "," type IDENT } */
static ASTNode *parse_func_def(Parser *p) {
    int is_extern = 0;
    if (current(p)->type == TOK_EXTERN) {
        is_extern = 1;
        advance(p);
    }

    VarType ret_type = parse_type_spec(p);
    Token *name = expect(p, TOK_IDENT, "function name");
    expect(p, TOK_LPAREN, "(");

    ASTNode **params = NULL;
    VarType *param_types = NULL;
    int *is_array_param = NULL;
    int param_count = 0;
    int param_cap = 0;

    TokenType t = current(p)->type;
    if (is_type_token(t)) {
        param_cap = 4;
        params = (ASTNode **)malloc(sizeof(ASTNode *) * param_cap);
        param_types = (VarType *)malloc(sizeof(VarType) * param_cap);
        is_array_param = (int *)malloc(sizeof(int) * param_cap);

        do {
            VarType ptype = parse_type_spec(p);
            Token *pname = expect(p, TOK_IDENT, "parameter name");
            if (param_count >= param_cap) {
                param_cap *= 2;
                params = (ASTNode **)realloc(params, sizeof(ASTNode *) * param_cap);
                param_types = (VarType *)realloc(param_types, sizeof(VarType) * param_cap);
                is_array_param = (int *)realloc(is_array_param, sizeof(int) * param_cap);
            }
            param_types[param_count] = ptype;
            params[param_count] = ast_new_ident(pname->literal);
            is_array_param[param_count] = 0;
            /* 检查数组参数: int arr[] */
            if (current(p)->type == TOK_LBRACKET) {
                if (ptype == TYPE_STRING) {
                    fprintf(stderr,
                            "parse error at line %d: String[] parameters are not supported\n",
                            current(p)->line);
                    p->had_error = 1;
                    return NULL;
                }
                advance(p);
                expect(p, TOK_RBRACKET, "]");
                is_array_param[param_count] = 1;
            }
            param_count++;
        } while (current(p)->type == TOK_COMMA && advance(p));
    }

    expect(p, TOK_RPAREN, ")");

    if (is_extern || current(p)->type == TOK_SEMICOLON) {
        /* extern 声明或前向声明（没有函数体） */
        expect(p, TOK_SEMICOLON, ";");
        return ast_new_extern_decl(ret_type, name->literal, params, param_types, param_count, is_array_param, is_extern);
    }

    ASTNode *body = parse_block(p);
    return ast_new_func_def(ret_type, name->literal, params, param_types, param_count, is_array_param, body);
}

/* program = { func_def } */
ASTNode *parser_parse_program(Parser *p) {
    ASTNode *program = ast_new_program();

    while (current(p)->type != TOK_EOF && !p->had_error) {
        TokenType t = current(p)->type;

        if (is_type_token(t) || t == TOK_EXTERN) {
            /* 函数定义、extern 声明或全局变量声明 */
            int lookahead = p->pos;
            if (p->tokens[lookahead]->type == TOK_EXTERN) lookahead++;
            if (lookahead + 2 < p->count &&
                is_type_token(p->tokens[lookahead]->type) &&
                p->tokens[lookahead + 1]->type == TOK_IDENT) {

                int after_ident = lookahead + 2;
                /* 函数: type ident ( ...  或  extern type ident ( ... */
                if (after_ident < p->count && p->tokens[after_ident]->type == TOK_LPAREN) {
                    ASTNode *func = parse_func_def(p);
                    if (func) ast_add_stmt(program, func);
                    continue;
                }
                /* 全局变量或数组声明: type ident [N] ;  或  type ident ;
                   或一行声明多个: type a, b, c; */
                VarType vtype = parse_type_spec(p);
                do {
                    Token *var_name = expect(p, TOK_IDENT, "variable name");
                    if (current(p)->type == TOK_LBRACKET) {
                        if (vtype == TYPE_STRING) {
                            fprintf(stderr,
                                    "parse error at line %d: String arrays are not supported\n",
                                    current(p)->line);
                            p->had_error = 1;
                            return program;
                        }
                        advance(p);
                        Token *size_token = expect(p, TOK_NUMBER, "array size");
                        expect(p, TOK_RBRACKET, "]");
                        ASTNode *adecl = ast_new_array_decl(vtype, var_name->literal, atoi(size_token->literal));
                        ast_add_stmt(program, adecl);
                    } else {
                        ASTNode *init = NULL;
                        if (current(p)->type == TOK_ASSIGN) {
                            advance(p);
                            init = parse_expr(p);
                        }
                        ASTNode *decl = ast_new_var_decl(vtype, var_name->literal, init);
                        ast_add_stmt(program, decl);
                    }
                } while (current(p)->type == TOK_COMMA && advance(p));
                expect(p, TOK_SEMICOLON, ";");
            } else {
                fprintf(stderr, "parse error at line %d: only function definitions allowed at top level\n",
                        current(p)->line);
                p->had_error = 1;
                advance(p);
            }
        } else {
            fprintf(stderr, "parse error at line %d col %d: unexpected token '%s' at top level\n",
                    current(p)->line, current(p)->col, current(p)->literal);
            p->had_error = 1;
            advance(p);
        }
    }

    return program;
}
