#include <stdlib.h>
#include <string.h>
#include "tokens.h"
#include "utils.h"

const char *tok_type_name(TokenType type) {
    switch (type) {
        case TOK_INT:       return "INT";
        case TOK_CHAR:      return "CHAR";
        case TOK_STRING_TYPE: return "String";
        case TOK_VOID:      return "VOID";
        case TOK_EXTERN:    return "EXTERN";
        case TOK_IF:        return "IF";
        case TOK_ELSE:      return "ELSE";
        case TOK_WHILE:     return "WHILE";
        case TOK_RETURN:    return "RETURN";
        case TOK_CONTINUE:  return "CONTINUE";
        case TOK_BREAK:     return "BREAK";
        case TOK_IDENT:     return "IDENT";
        case TOK_NUMBER:    return "NUMBER";
        case TOK_STRING:    return "STRING";
        case TOK_PLUS:      return "+";
        case TOK_MINUS:     return "-";
        case TOK_STAR:      return "*";
        case TOK_SLASH:     return "/";
        case TOK_PERCENT:   return "%";
        case TOK_ASSIGN:    return "=";
        case TOK_EQ:        return "==";
        case TOK_NE:        return "!=";
        case TOK_LT:        return "<";
        case TOK_LE:        return "<=";
        case TOK_GT:        return ">";
        case TOK_GE:        return ">=";
        case TOK_AND:       return "&&";
        case TOK_OR:        return "||";
        case TOK_SEMICOLON: return ";";
        case TOK_COMMA:     return ",";
        case TOK_LPAREN:    return "(";
        case TOK_RPAREN:    return ")";
        case TOK_LBRACE:    return "{";
        case TOK_RBRACE:    return "}";
        case TOK_LBRACKET:  return "[";
        case TOK_RBRACKET:  return "]";
        case TOK_EOF:       return "EOF";
        case TOK_ILLEGAL:   return "ILLEGAL";
        default:            return "UNKNOWN";
    }
}

Token *token_new(TokenType type, const char *literal, int line, int col) {
    Token *tok = (Token *)malloc(sizeof(Token));
    tok->type = type;
    tok->literal = strdup(literal);
    tok->line = line;
    tok->col = col;
    return tok;
}

void token_free(Token *tok) {
    if (tok) {
        free(tok->literal);
        free(tok);
    }
}
