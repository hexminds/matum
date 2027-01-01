/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "tokens.h"
#include "utils.h"
#include <stdlib.h>
#include <string.h>

const char *tok_type_name(TokenType type) {
    switch (type) {
    case TOK_INT:
        return "INT";
    case TOK_CHAR:
        return "CHAR";
    case TOK_STRING_TYPE:
        return "String";
    case TOK_STR:
        return "STR";
    case TOK_RUNE:
        return "RUNE";
    case TOK_VOID:
        return "VOID";
    case TOK_NEVER:
        return "NEVER";
    case TOK_BOOL:
        return "BOOL";
    case TOK_I8:
        return "I8";
    case TOK_I16:
        return "I16";
    case TOK_I32:
        return "I32";
    case TOK_I64:
        return "I64";
    case TOK_U8:
        return "U8";
    case TOK_U16:
        return "U16";
    case TOK_U32:
        return "U32";
    case TOK_U64:
        return "U64";
    case TOK_F32:
        return "F32";
    case TOK_F64:
        return "F64";
    case TOK_BYTE:
        return "BYTE";
    case TOK_USIZE:
        return "USIZE";
    case TOK_ISIZE:
        return "ISIZE";
    case TOK_POINTER:
        return "POINTER";
    case TOK_ADDRESS:
        return "ADDRESS";
    case TOK_DEREFERENCE:
        return "DEREFERENCE";
    case TOK_BORROW:
        return "BORROW";
    case TOK_BORROW_MUT:
        return "BORROW_MUT";
    case TOK_CAST:
        return "CAST";
    case TOK_SIZEOF:
        return "SIZEOF";
    case TOK_ALIGNOF:
        return "ALIGNOF";
    case TOK_OFFSETOF:
        return "OFFSETOF";
    case TOK_STATIC_ASSERT:
        return "STATIC_ASSERT";
    case TOK_NULL:
        return "NULL";
    case TOK_LET:
        return "LET";
    case TOK_FUNCTION:
        return "FUNCTION";
    case TOK_EXTERN:
        return "EXTERN";
    case TOK_IMPORT:
        return "IMPORT";
    case TOK_EXPORT:
        return "EXPORT";
    case TOK_PUBLIC:
        return "PUBLIC";
    case TOK_PACKAGE:
        return "PACKAGE";
    case TOK_PRIVATE:
        return "PRIVATE";
    case TOK_NAMESPACE:
        return "NAMESPACE";
    case TOK_IF:
        return "IF";
    case TOK_ELSE:
        return "ELSE";
    case TOK_ELSEIF:
        return "ELSEIF";
    case TOK_WHILE:
        return "WHILE";
    case TOK_MATCH:
        return "MATCH";
    case TOK_RETURN:
        return "RETURN";
    case TOK_CONTINUE:
        return "CONTINUE";
    case TOK_BREAK:
        return "BREAK";
    case TOK_DEFER:
        return "DEFER";
    case TOK_ERRDEFER:
        return "ERRDEFER";
    case TOK_LINEAR:
        return "LINEAR";
    case TOK_STRUCT:
        return "STRUCT";
    case TOK_UNION:
        return "UNION";
    case TOK_CLASS:
        return "CLASS";
    case TOK_ENUM:
        return "ENUM";
    case TOK_TYPE:
        return "TYPE";
    case TOK_TRAIT:
        return "TRAIT";
    case TOK_DYNAMIC:
        return "DYNAMIC";
    case TOK_NEW:
        return "NEW";
    case TOK_DELETE:
        return "DELETE";
    case TOK_ASM:
        return "ASM";
    case TOK_UNSAFE:
        return "UNSAFE";
    case TOK_REF:
        return "REF";
    case TOK_MUT:
        return "MUT";
    case TOK_IMMUT:
        return "IMMUT";
    case TOK_CONST:
        return "CONST";
    case TOK_COMPTIME:
        return "COMPTIME";
    case TOK_BUILD_CONST:
        return "BUILD_CONST";
    case TOK_IDENT:
        return "IDENT";
    case TOK_NUMBER:
        return "NUMBER";
    case TOK_FLOAT:
        return "FLOAT";
    case TOK_STRING:
        return "STRING";
    case TOK_CSTRING:
        return "CSTRING";
    case TOK_RUNE_LIT:
        return "RUNE_LIT";
    case TOK_PLUS:
        return "+";
    case TOK_MINUS:
        return "-";
    case TOK_STAR:
        return "*";
    case TOK_SLASH:
        return "/";
    case TOK_PERCENT:
        return "%";
    case TOK_ASSIGN:
        return "=";
    case TOK_FATARROW:
        return "=>";
    case TOK_EQ:
        return "==";
    case TOK_NE:
        return "!=";
    case TOK_LT:
        return "<";
    case TOK_LE:
        return "<=";
    case TOK_GT:
        return ">";
    case TOK_GE:
        return ">=";
    case TOK_AND:
        return "&&";
    case TOK_OR:
        return "||";
    case TOK_AMPERSAND:
        return "&";
    case TOK_PIPE:
        return "|";
    case TOK_CARET:
        return "^";
    case TOK_TILDE:
        return "~";
    case TOK_LSHIFT:
        return "<<";
    case TOK_RSHIFT:
        return ">>";
    case TOK_SEMICOLON:
        return ";";
    case TOK_COLON:
        return ":";
    case TOK_SCOPE:
        return "SCOPE";
    case TOK_COMMA:
        return ",";
    case TOK_DOT:
        return ".";
    case TOK_DOTDOT:
        return "..";
    case TOK_DOTDOTEQ:
        return "..=";
    case TOK_LPAREN:
        return "(";
    case TOK_RPAREN:
        return ")";
    case TOK_LBRACE:
        return "{";
    case TOK_RBRACE:
        return "}";
    case TOK_LBRACKET:
        return "[";
    case TOK_RBRACKET:
        return "]";
    case TOK_HASH:
        return "#";
    case TOK_QUESTION:
        return "?";
    case TOK_EOF:
        return "EOF";
    case TOK_ILLEGAL:
        return "ILLEGAL";
    default:
        return "UNKNOWN";
    }
}

Token *token_new_len(TokenType type, const char *literal, int len, int line, int col) {
    Token *tok = (Token *)malloc(sizeof(Token));
    tok->type = type;
    if (len < 0)
        len = literal ? (int)strlen(literal) : 0;
    tok->literal = (char *)malloc((size_t)len + 1);
    if (literal && len > 0)
        memcpy(tok->literal, literal, (size_t)len);
    tok->literal[len] = '\0';
    tok->literal_len = len;
    tok->line = line;
    tok->col = col;
    return tok;
}

Token *token_new(TokenType type, const char *literal, int line, int col) {
    return token_new_len(type, literal, -1, line, col);
}

void token_free(Token *tok) {
    if (tok) {
        free(tok->literal);
        free(tok);
    }
}
