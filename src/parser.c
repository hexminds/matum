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

static int module_name_token(TokenType type) {
    return type == TOK_IDENT || type == TOK_NUMBER || type == TOK_FLOAT ||
           type == TOK_MINUS || type == TOK_DOT;
}

static int valid_module_name(const char *name) {
    int segment_has_char = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++) {
        if (*p == '.') {
            if (!segment_has_char)
                return 0;
            segment_has_char = 0;
        } else if ((*p >= 'a' && *p <= 'z') ||
                   (*p >= 'A' && *p <= 'Z') ||
                   (*p >= '0' && *p <= '9') ||
                   *p == '_' || *p == '-') {
            segment_has_char = 1;
        } else {
            return 0;
        }
    }
    return segment_has_char;
}

static char *parse_module_name(Parser *p) {
    size_t length = 0;
    int count = 0;
    for (int i = p->pos;
         i < p->count && module_name_token(p->tokens[i]->type);
         i++) {
        if (i > p->pos) {
            Token *previous = p->tokens[i - 1];
            Token *part = p->tokens[i];
            int previous_end_col = previous->col + (int)strlen(previous->literal);
            if (previous->line != part->line || previous_end_col != part->col)
                break;
        }
        length += strlen(p->tokens[i]->literal);
        count++;
    }
    if (count == 0) {
        expect(p, TOK_IDENT, "module name");
        return NULL;
    }

    char *name = (char *)malloc(length + 1);
    if (!name) {
        fprintf(stderr, "parse error: out of memory while reading module name\n");
        p->had_error = 1;
        return NULL;
    }
    size_t offset = 0;
    for (int i = 0; i < count; i++) {
        Token *part = advance(p);
        size_t part_length = strlen(part->literal);
        memcpy(name + offset, part->literal, part_length);
        offset += part_length;
    }
    name[offset] = '\0';

    if (!valid_module_name(name)) {
        fprintf(stderr,
                "parse error at line %d: invalid module name '%s'; use dot-separated segments containing only letters, digits, '_' or '-'\n",
                p->tokens[p->pos - count]->line, name);
        p->had_error = 1;
        free(name);
        return NULL;
    }
    return name;
}

static int is_struct_keyword(Parser *p) {
    return current(p)->type == TOK_IDENT &&
           strcmp(current(p)->literal, "struct") == 0;
}

static void skip_struct_decl(Parser *p) {
    advance(p);
    expect(p, TOK_IDENT, "struct name");
    expect(p, TOK_LBRACE, "{");
    int depth = 1;
    while (depth > 0 && current(p)->type != TOK_EOF) {
        TokenType type = advance(p)->type;
        if (type == TOK_LBRACE) depth++;
        if (type == TOK_RBRACE) depth--;
    }
}

/* ---- 前向声明 ---- */
static ASTNode *parse_expr(Parser *p);
static ASTNode *parse_block(Parser *p);
static ASTNode *parse_stmt(Parser *p);
static VarType parse_type_spec(Parser *p);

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

    if (tok->type == TOK_NULL) {
        advance(p);
        return ast_new_null();
    }

    if (tok->type == TOK_ADDRESS || tok->type == TOK_DEREFERENCE) {
        TokenType op = advance(p)->type;
        expect(p, TOK_LPAREN, "(");
        ASTNode *expr = parse_expr(p);
        expect(p, TOK_RPAREN, ")");
        return ast_new_unary(op == TOK_ADDRESS ? "address" : "dereference", expr);
    }

    if (tok->type == TOK_CAST) {
        advance(p);
        expect(p, TOK_LPAREN, "(");
        VarType target = parse_type_spec(p);
        expect(p, TOK_COMMA, ",");
        ASTNode *expr = parse_expr(p);
        expect(p, TOK_RPAREN, ")");
        if (!type_is_pointer(target) && !type_is_integer(target)) {
            fprintf(stderr, "parse error at line %d: cast target must be a pointer or integer type\n",
                    tok->line);
            p->had_error = 1;
        }
        return ast_new_cast(target, expr);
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
    if (t == TOK_POINTER) {
        Token *tok = advance(p);
        expect(p, TOK_LPAREN, "(");
        VarType pointee = parse_type_spec(p);
        expect(p, TOK_RPAREN, ")");
        VarType result = type_make_pointer(pointee);
        if (!type_is_pointer(result)) {
            fprintf(stderr, "parse error at line %d: pointer nesting exceeds the supported limit\n",
                    tok->line);
            p->had_error = 1;
        }
        return result;
    }
    if (t == TOK_INT)    { advance(p); return TYPE_I32; }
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
    if (t == TOK_BYTE)   { advance(p); return TYPE_U8; }
    if (t == TOK_USIZE)  { advance(p); return TYPE_USIZE; }
    if (t == TOK_ISIZE)  { advance(p); return TYPE_ISIZE; }
    fprintf(stderr, "parse error at line %d: expected type, got '%s'\n",
            current(p)->line, current(p)->literal);
    p->had_error = 1;
    advance(p);
    return TYPE_I32;
}

/* ---- 语句解析 ---- */

/* 变量声明: "let" IDENT ":" type [ "=" expr ] ";"
   数组声明: "let" IDENT ":" type "[" NUMBER "]" ";" */
static ASTNode *parse_var_decl(Parser *p) {
    advance(p); /* 吞掉 let */
    Token *name = expect(p, TOK_IDENT, "variable name");
    expect(p, TOK_COLON, ":");
    VarType type = parse_type_spec(p);

    /* 数组声明: let IDENT : type [N] */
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

static ASTNode *parse_deref_assign(Parser *p) {
    advance(p);
    expect(p, TOK_LPAREN, "(");
    ASTNode *target = parse_expr(p);
    expect(p, TOK_RPAREN, ")");
    expect(p, TOK_ASSIGN, "=");
    ASTNode *value = parse_expr(p);
    expect(p, TOK_SEMICOLON, ";");
    return ast_new_deref_assign(target, value);
}

/* if 语句 */
static ASTNode *parse_if(Parser *p) {
    advance(p); /* 吞掉 if */
    expect(p, TOK_LPAREN, "(");
    ASTNode *cond = parse_expr(p);
    expect(p, TOK_RPAREN, ")");
    ASTNode *body = parse_block(p);
    ASTNode *else_body = NULL;

    if (current(p)->type == TOK_ELSEIF) {
        else_body = parse_if(p);
    } else if (current(p)->type == TOK_ELSE) {
        advance(p); /* 吞掉 else */
        else_body = parse_block(p);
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
        case TOK_LET:
            return parse_var_decl(p);

        case TOK_IDENT:
            return parse_assign_or_call(p);

        case TOK_DEREFERENCE:
            return parse_deref_assign(p);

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

/* func_def = [ "extern" ] "function" IDENT "(" [params] ")" ":" type (block | ";") */
/* params = IDENT ":" type { "," IDENT ":" type } */
static ASTNode *parse_func_def(Parser *p, int is_exported) {
    int is_extern = 0;
    if (current(p)->type == TOK_EXTERN) {
        is_extern = 1;
        advance(p);
    }

    expect(p, TOK_FUNCTION, "function");
    Token *name = expect(p, TOK_IDENT, "function name");
    expect(p, TOK_LPAREN, "(");

    ASTNode **params = NULL;
    VarType *param_types = NULL;
    int *is_array_param = NULL;
    int param_count = 0;
    int param_cap = 0;

    if (current(p)->type == TOK_IDENT) {
        param_cap = 4;
        params = (ASTNode **)malloc(sizeof(ASTNode *) * param_cap);
        param_types = (VarType *)malloc(sizeof(VarType) * param_cap);
        is_array_param = (int *)malloc(sizeof(int) * param_cap);

        do {
            Token *pname = expect(p, TOK_IDENT, "parameter name");
            expect(p, TOK_COLON, ":");
            VarType ptype = parse_type_spec(p);
            if (param_count >= param_cap) {
                param_cap *= 2;
                params = (ASTNode **)realloc(params, sizeof(ASTNode *) * param_cap);
                param_types = (VarType *)realloc(param_types, sizeof(VarType) * param_cap);
                is_array_param = (int *)realloc(is_array_param, sizeof(int) * param_cap);
            }
            param_types[param_count] = ptype;
            params[param_count] = ast_new_ident(pname->literal);
            is_array_param[param_count] = 0;
            /* 检查数组参数: name: type[] */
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
    expect(p, TOK_COLON, ":");
    VarType ret_type = parse_type_spec(p);

    if (is_extern || current(p)->type == TOK_SEMICOLON) {
        /* extern 声明或前向声明（没有函数体） */
        expect(p, TOK_SEMICOLON, ";");
        ASTNode *decl = ast_new_extern_decl(ret_type, name->literal, params,
                                            param_types, param_count,
                                            is_array_param, is_extern);
        decl->is_exported = is_exported;
        return decl;
    }

    ASTNode *body = parse_block(p);
    ASTNode *decl = ast_new_func_def(ret_type, name->literal, params,
                                     param_types, param_count,
                                     is_array_param, body);
    decl->is_exported = is_exported;
    return decl;
}

/* program = [module_decl] { import | [export] (func_def | let_decl) } */
ASTNode *parser_parse_program(Parser *p) {
    ASTNode *program = ast_new_program();
    int module_declaration_allowed = 1;

    while (current(p)->type != TOK_EOF && !p->had_error) {
        TokenType t = current(p)->type;

        if (t == TOK_MODULE) {
            Token *module_token = advance(p);
            if (!module_declaration_allowed || program->module_name) {
                fprintf(stderr,
                        "parse error at line %d: module declaration must appear once at the beginning of the file\n",
                        module_token->line);
                p->had_error = 1;
                break;
            }
            char *name = parse_module_name(p);
            expect(p, TOK_SEMICOLON, ";");
            if (!p->had_error)
                program->module_name = name;
            else
                free(name);
        } else if (t == TOK_IMPORT) {
            module_declaration_allowed = 0;
            advance(p);
            Token *path = expect(p, TOK_STRING, "module path string");
            expect(p, TOK_SEMICOLON, ";");
            ast_add_stmt(program, ast_new_import(path->literal));
        } else if (t == TOK_EXPORT) {
            module_declaration_allowed = 0;
            advance(p);
            if (current(p)->type != TOK_FUNCTION && current(p)->type != TOK_LET) {
                fprintf(stderr,
                        "parse error at line %d: export must precede a function or global variable\n",
                        current(p)->line);
                p->had_error = 1;
                advance(p);
                continue;
            }
            if (current(p)->type == TOK_FUNCTION) {
                ASTNode *func = parse_func_def(p, 1);
                if (func) ast_add_stmt(program, func);
                continue;
            }
            advance(p); /* export let */
            Token *var_name = expect(p, TOK_IDENT, "variable name");
            expect(p, TOK_COLON, ":");
            VarType vtype = parse_type_spec(p);
            ASTNode *decl = NULL;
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
                decl = ast_new_array_decl(vtype, var_name->literal,
                                          atoi(size_token->literal));
            } else {
                ASTNode *init = NULL;
                if (current(p)->type == TOK_ASSIGN) {
                    advance(p);
                    init = parse_expr(p);
                }
                decl = ast_new_var_decl(vtype, var_name->literal, init);
            }
            decl->is_exported = 1;
            ast_add_stmt(program, decl);
            expect(p, TOK_SEMICOLON, ";");
        } else if (is_struct_keyword(p)) {
            module_declaration_allowed = 0;
            skip_struct_decl(p);
        } else if (t == TOK_FUNCTION || t == TOK_EXTERN) {
            module_declaration_allowed = 0;
            ASTNode *func = parse_func_def(p, 0);
            if (func) ast_add_stmt(program, func);
        } else if (t == TOK_LET) {
            module_declaration_allowed = 0;
            /* 全局变量或数组声明: let IDENT : type [ "[" NUMBER "]" ] [ "=" expr ] ";" */
            advance(p); /* 吞掉 let */
            Token *var_name = expect(p, TOK_IDENT, "variable name");
            expect(p, TOK_COLON, ":");
            VarType vtype = parse_type_spec(p);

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
                ASTNode *adecl = ast_new_array_decl(vtype, var_name->literal,
                                                    atoi(size_token->literal));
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
            expect(p, TOK_SEMICOLON, ";");
        } else {
            fprintf(stderr, "parse error at line %d col %d: unexpected token '%s' at top level\n",
                    current(p)->line, current(p)->col, current(p)->literal);
            p->had_error = 1;
            advance(p);
        }
    }

    return program;
}
