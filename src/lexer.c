#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include "lexer.h"
#include "utils.h"

Lexer *lexer_new(const char *source) {
    Lexer *lex = (Lexer *)malloc(sizeof(Lexer));
    lex->source = strdup(source);
    lex->pos = 0;
    lex->line = 1;
    lex->col = 1;
    lex->length = (int)strlen(source);

    /* 跳过 UTF-8 BOM */
    if (lex->length >= 3 &&
        (unsigned char)lex->source[0] == 0xEF &&
        (unsigned char)lex->source[1] == 0xBB &&
        (unsigned char)lex->source[2] == 0xBF) {
        lex->pos = 3;
    }

    lex->current_char = lex->pos < lex->length ? lex->source[lex->pos] : '\0';
    return lex;
}

void lexer_free(Lexer *lex) {
    if (lex) {
        free(lex->source);
        free(lex);
    }
}

static void advance(Lexer *lex) {
    if (lex->current_char == '\n') {
        lex->line++;
        lex->col = 1;
    } else {
        lex->col++;
    }
    lex->pos++;
    if (lex->pos < lex->length) {
        lex->current_char = lex->source[lex->pos];
    } else {
        lex->current_char = '\0';
    }
}

static char peek(Lexer *lex) {
    int peek_pos = lex->pos + 1;
    if (peek_pos < lex->length) {
        return lex->source[peek_pos];
    }
    return '\0';
}

static void skip_whitespace(Lexer *lex) {
    while (lex->current_char != '\0' &&
           (lex->current_char == ' ' || lex->current_char == '\t' ||
            lex->current_char == '\r' || lex->current_char == '\n')) {
        advance(lex);
    }
}

static void skip_comment(Lexer *lex) {
    while (lex->current_char != '\0' && lex->current_char != '\n') {
        advance(lex);
    }
}

static void skip_block_comment(Lexer *lex) {
    while (lex->current_char != '\0') {
        if (lex->current_char == '*' && peek(lex) == '/') {
            advance(lex);
            advance(lex);
            return;
        }
        advance(lex);
    }
}

static Token *read_number(Lexer *lex) {
    int start_col = lex->col;
    char buf[64];
    int i = 0;
    int is_float = 0;

    while (lex->current_char != '\0' && isdigit((unsigned char)lex->current_char)) {
        buf[i++] = lex->current_char;
        advance(lex);
    }

    if (lex->current_char == '.' && peek(lex) != '\0' && isdigit((unsigned char)peek(lex))) {
        is_float = 1;
        buf[i++] = lex->current_char;
        advance(lex);
        while (lex->current_char != '\0' && isdigit((unsigned char)lex->current_char)) {
            buf[i++] = lex->current_char;
            advance(lex);
        }
    }

    if (lex->current_char == 'e' || lex->current_char == 'E') {
        is_float = 1;
        buf[i++] = lex->current_char;
        advance(lex);
        if (lex->current_char == '+' || lex->current_char == '-') {
            buf[i++] = lex->current_char;
            advance(lex);
        }
        while (lex->current_char != '\0' && isdigit((unsigned char)lex->current_char)) {
            buf[i++] = lex->current_char;
            advance(lex);
        }
    }

    buf[i] = '\0';
    return token_new(is_float ? TOK_FLOAT : TOK_NUMBER, buf, lex->line, start_col);
}

static int hex_value(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* 把一个 Unicode 码点编码成 UTF-8，追加到 buf */
static int append_utf8(char *buf, int i, unsigned int cp) {
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
        cp = 0xFFFD;

    if (cp <= 0x7F) {
        buf[i++] = (char)cp;
    } else if (cp <= 0x7FF) {
        buf[i++] = (char)(0xC0 | (cp >> 6));
        buf[i++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp <= 0xFFFF) {
        buf[i++] = (char)(0xE0 | (cp >> 12));
        buf[i++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buf[i++] = (char)(0x80 | (cp & 0x3F));
    } else {
        buf[i++] = (char)(0xF0 | (cp >> 18));
        buf[i++] = (char)(0x80 | ((cp >> 12) & 0x3F));
        buf[i++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buf[i++] = (char)(0x80 | (cp & 0x3F));
    }
    return i;
}

static Token *read_string(Lexer *lex) {
    /* 字符串字面量 "..."：内部统一保存为 UTF-8 */
    int start_col = lex->col;
    char buf[4096];
    int i = 0;
    advance(lex); /* 跳过开头的 " */

    while (lex->current_char != '\0' && lex->current_char != '"') {
        if (lex->current_char == '\\' && peek(lex) != '\0') {
            advance(lex); /* 跳过 \ */
            switch (lex->current_char) {
                case 'n':
                    if (i < (int)sizeof(buf) - 1) buf[i++] = '\n';
                    advance(lex);
                    break;
                case 't':
                    if (i < (int)sizeof(buf) - 1) buf[i++] = '\t';
                    advance(lex);
                    break;
                case 'r':
                    if (i < (int)sizeof(buf) - 1) buf[i++] = '\r';
                    advance(lex);
                    break;
                case '"':
                    if (i < (int)sizeof(buf) - 1) buf[i++] = '"';
                    advance(lex);
                    break;
                case '\\':
                    if (i < (int)sizeof(buf) - 1) buf[i++] = '\\';
                    advance(lex);
                    break;
                case 'u':
                case 'U': {
                    int want = (lex->current_char == 'u') ? 4 : 8;
                    unsigned int cp = 0;
                    int n = 0;
                    advance(lex); /* 第一个十六进制数字 */
                    while (n < want && hex_value((unsigned char)lex->current_char) >= 0) {
                        cp = (cp << 4) | (unsigned int)hex_value((unsigned char)lex->current_char);
                        advance(lex);
                        n++;
                    }
                    if (n == want && i < (int)sizeof(buf) - 4)
                        i = append_utf8(buf, i, cp);
                    break;
                }
                default:
                    if (i < (int)sizeof(buf) - 1) buf[i++] = lex->current_char;
                    advance(lex);
                    break;
            }
        } else {
            if (i < (int)sizeof(buf) - 1) buf[i++] = lex->current_char;
            advance(lex);
        }
    }

    if (lex->current_char == '"') {
        advance(lex); /* 跳过结尾的 " */
    }

    buf[i] = '\0';
    return token_new(TOK_STRING, buf, lex->line, start_col);
}

static Token *read_ident(Lexer *lex) {
    int start_col = lex->col;
    char buf[256];
    int i = 0;
    while (lex->current_char != '\0' &&
           (isalnum((unsigned char)lex->current_char) || lex->current_char == '_')) {
        buf[i++] = lex->current_char;
        advance(lex);
    }
    buf[i] = '\0';

    /* 关键字映射 */
    if (strcmp(buf, "int") == 0)    return token_new(TOK_INT, buf, lex->line, start_col);
    if (strcmp(buf, "char") == 0)   return token_new(TOK_CHAR, buf, lex->line, start_col);
    if (strcmp(buf, "String") == 0 || strcmp(buf, "string") == 0)
        return token_new(TOK_STRING_TYPE, buf, lex->line, start_col);
    if (strcmp(buf, "void") == 0)   return token_new(TOK_VOID, buf, lex->line, start_col);
    if (strcmp(buf, "bool") == 0)   return token_new(TOK_BOOL, buf, lex->line, start_col);
    if (strcmp(buf, "i8") == 0)     return token_new(TOK_I8, buf, lex->line, start_col);
    if (strcmp(buf, "i16") == 0)    return token_new(TOK_I16, buf, lex->line, start_col);
    if (strcmp(buf, "i32") == 0)    return token_new(TOK_I32, buf, lex->line, start_col);
    if (strcmp(buf, "i64") == 0 || strcmp(buf, "long") == 0)
        return token_new(TOK_I64, buf, lex->line, start_col);
    if (strcmp(buf, "u8") == 0)     return token_new(TOK_U8, buf, lex->line, start_col);
    if (strcmp(buf, "u16") == 0 || strcmp(buf, "word") == 0)
        return token_new(TOK_U16, buf, lex->line, start_col);
    if (strcmp(buf, "u32") == 0 || strcmp(buf, "dword") == 0)
        return token_new(TOK_U32, buf, lex->line, start_col);
    if (strcmp(buf, "u64") == 0 || strcmp(buf, "qword") == 0)
        return token_new(TOK_U64, buf, lex->line, start_col);
    if (strcmp(buf, "f32") == 0)    return token_new(TOK_F32, buf, lex->line, start_col);
    if (strcmp(buf, "f64") == 0)    return token_new(TOK_F64, buf, lex->line, start_col);
    if (strcmp(buf, "byte") == 0)   return token_new(TOK_BYTE, buf, lex->line, start_col);
    if (strcmp(buf, "short") == 0)  return token_new(TOK_I16, buf, lex->line, start_col);
    if (strcmp(buf, "usize") == 0)  return token_new(TOK_USIZE, buf, lex->line, start_col);
    if (strcmp(buf, "isize") == 0)  return token_new(TOK_ISIZE, buf, lex->line, start_col);
    if (strcmp(buf, "pointer") == 0) return token_new(TOK_POINTER, buf, lex->line, start_col);
    if (strcmp(buf, "address") == 0) return token_new(TOK_ADDRESS, buf, lex->line, start_col);
    if (strcmp(buf, "dereference") == 0) return token_new(TOK_DEREFERENCE, buf, lex->line, start_col);
    if (strcmp(buf, "cast") == 0)    return token_new(TOK_CAST, buf, lex->line, start_col);
    if (strcmp(buf, "null") == 0)    return token_new(TOK_NULL, buf, lex->line, start_col);
    if (strcmp(buf, "extern") == 0) return token_new(TOK_EXTERN, buf, lex->line, start_col);
    if (strcmp(buf, "import") == 0) return token_new(TOK_IMPORT, buf, lex->line, start_col);
    if (strcmp(buf, "export") == 0) return token_new(TOK_EXPORT, buf, lex->line, start_col);
    if (strcmp(buf, "module") == 0) return token_new(TOK_MODULE, buf, lex->line, start_col);
    if (strcmp(buf, "let") == 0)    return token_new(TOK_LET, buf, lex->line, start_col);
    if (strcmp(buf, "function") == 0) return token_new(TOK_FUNCTION, buf, lex->line, start_col);
    if (strcmp(buf, "if") == 0)     return token_new(TOK_IF, buf, lex->line, start_col);
    if (strcmp(buf, "else") == 0)   return token_new(TOK_ELSE, buf, lex->line, start_col);
    if (strcmp(buf, "elseif") == 0) return token_new(TOK_ELSEIF, buf, lex->line, start_col);
    if (strcmp(buf, "while") == 0)  return token_new(TOK_WHILE, buf, lex->line, start_col);
    if (strcmp(buf, "return") == 0) return token_new(TOK_RETURN, buf, lex->line, start_col);
    if (strcmp(buf, "continue") == 0) return token_new(TOK_CONTINUE, buf, lex->line, start_col);
    if (strcmp(buf, "break") == 0) return token_new(TOK_BREAK, buf, lex->line, start_col);
    if (strcmp(buf, "struct") == 0) return token_new(TOK_STRUCT, buf, lex->line, start_col);
    if (strcmp(buf, "class") == 0) return token_new(TOK_CLASS, buf, lex->line, start_col);
    if (strcmp(buf, "enum") == 0)  return token_new(TOK_ENUM, buf, lex->line, start_col);
    if (strcmp(buf, "new") == 0)    return token_new(TOK_NEW, buf, lex->line, start_col);
    if (strcmp(buf, "delete") == 0) return token_new(TOK_DELETE, buf, lex->line, start_col);
    return token_new(TOK_IDENT, buf, lex->line, start_col);
}

Token *lexer_next_token(Lexer *lex) {
    while (lex->current_char != '\0') {
        /* 跳过空白 */
        if (lex->current_char == ' ' || lex->current_char == '\t' ||
            lex->current_char == '\r' || lex->current_char == '\n') {
            skip_whitespace(lex);
            continue;
        }

        /* 跳过注释 // */
        if (lex->current_char == '/' && peek(lex) == '/') {
            advance(lex);
            advance(lex);
            skip_comment(lex);
            continue;
        }

        /* 跳过注释 / * */
        if (lex->current_char == '/' && peek(lex) == '*') {
            advance(lex);
            advance(lex);
            skip_block_comment(lex);
            continue;
        }

        /* 字符串字面量 */
        if (lex->current_char == '"') {
            return read_string(lex);
        }

        /* 数字 */
        if (isdigit((unsigned char)lex->current_char)) {
            return read_number(lex);
        }

        /* 标识符或关键字 */
        if (isalpha((unsigned char)lex->current_char) || lex->current_char == '_') {
            return read_ident(lex);
        }

        /* 单字符 Token */
        int col = lex->col;
        char c = lex->current_char;

        switch (c) {
            case '+': advance(lex); return token_new(TOK_PLUS, "+", lex->line, col);
            case '-': advance(lex); return token_new(TOK_MINUS, "-", lex->line, col);
            case '*': advance(lex); return token_new(TOK_STAR, "*", lex->line, col);
            case '/': advance(lex); return token_new(TOK_SLASH, "/", lex->line, col);
            case '%': advance(lex); return token_new(TOK_PERCENT, "%", lex->line, col);
            case '(': advance(lex); return token_new(TOK_LPAREN, "(", lex->line, col);
            case ')': advance(lex); return token_new(TOK_RPAREN, ")", lex->line, col);
            case '{': advance(lex); return token_new(TOK_LBRACE, "{", lex->line, col);
            case '}': advance(lex); return token_new(TOK_RBRACE, "}", lex->line, col);
            case '[': advance(lex); return token_new(TOK_LBRACKET, "[", lex->line, col);
            case ']': advance(lex); return token_new(TOK_RBRACKET, "]", lex->line, col);
            case ';': advance(lex); return token_new(TOK_SEMICOLON, ";", lex->line, col);
            case ':': advance(lex); return token_new(TOK_COLON, ":", lex->line, col);
            case ',': advance(lex); return token_new(TOK_COMMA, ",", lex->line, col);
            case '.': advance(lex); return token_new(TOK_DOT, ".", lex->line, col);
            case '~': advance(lex); return token_new(TOK_TILDE, "~", lex->line, col);
            case '^': advance(lex); return token_new(TOK_CARET, "^", lex->line, col);
        }

        /* 双字符 Token */
        if (c == '=' && peek(lex) == '=') {
            advance(lex); advance(lex);
            return token_new(TOK_EQ, "==", lex->line, col);
        }
        if (c == '=') {
            advance(lex);
            return token_new(TOK_ASSIGN, "=", lex->line, col);
        }
        if (c == '!' && peek(lex) == '=') {
            advance(lex); advance(lex);
            return token_new(TOK_NE, "!=", lex->line, col);
        }
        if (c == '<' && peek(lex) == '<') {
            advance(lex); advance(lex);
            return token_new(TOK_LSHIFT, "<<", lex->line, col);
        }
        if (c == '<' && peek(lex) == '=') {
            advance(lex); advance(lex);
            return token_new(TOK_LE, "<=", lex->line, col);
        }
        if (c == '<') {
            advance(lex);
            return token_new(TOK_LT, "<", lex->line, col);
        }
        if (c == '>' && peek(lex) == '>') {
            advance(lex); advance(lex);
            return token_new(TOK_RSHIFT, ">>", lex->line, col);
        }
        if (c == '>' && peek(lex) == '=') {
            advance(lex); advance(lex);
            return token_new(TOK_GE, ">=", lex->line, col);
        }
        if (c == '>') {
            advance(lex);
            return token_new(TOK_GT, ">", lex->line, col);
        }
        if (c == '&' && peek(lex) == '&') {
            advance(lex); advance(lex);
            return token_new(TOK_AND, "&&", lex->line, col);
        }
        if (c == '&') {
            advance(lex);
            return token_new(TOK_AMPERSAND, "&", lex->line, col);
        }
        if (c == '|' && peek(lex) == '|') {
            advance(lex); advance(lex);
            return token_new(TOK_OR, "||", lex->line, col);
        }
        if (c == '|') {
            advance(lex);
            return token_new(TOK_PIPE, "|", lex->line, col);
        }
        if (c == '!') {
            advance(lex);
            fprintf(stderr, "lexer error: unexpected '!' at line %d col %d\n", lex->line, col);
            return token_new(TOK_ILLEGAL, "!", lex->line, col);
        }

        /* 非法字符 */
        advance(lex);
        return token_new(TOK_ILLEGAL, (char[]){c, '\0'}, lex->line, col);
    }

    return token_new(TOK_EOF, "", lex->line, lex->col);
}

Token **lexer_tokenize(Lexer *lex, int *count) {
    int cap = 64;
    Token **tokens = (Token **)malloc(sizeof(Token *) * cap);
    int n = 0;

    while (1) {
        if (n >= cap) {
            cap *= 2;
            tokens = (Token **)realloc(tokens, sizeof(Token *) * cap);
        }
        Token *tok = lexer_next_token(lex);
        tokens[n++] = tok;
        if (tok->type == TOK_EOF) break;
    }

    *count = n;
    return tokens;
}
