/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "lexer.h"
#include "utils.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Lexer *lexer_new(const char *source, const char *path) {
    Lexer *lex = (Lexer *)malloc(sizeof(Lexer));
    lex->source = strdup(source);
    lex->path = path;
    lex->pos = 0;
    lex->line = 1;
    lex->col = 1;
    lex->length = (int)strlen(source);

    /* 跳过 UTF-8 BOM */
    if (lex->length >= 3 && (unsigned char)lex->source[0] == 0xEF &&
        (unsigned char)lex->source[1] == 0xBB && (unsigned char)lex->source[2] == 0xBF) {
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
    while (lex->current_char != '\0' && (lex->current_char == ' ' || lex->current_char == '\t' ||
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

static int hex_value(int c);

static int digit_value_for_base(int c, int base) {
    if (base == 16)
        return hex_value(c);
    if (c >= '0' && c <= '9') {
        int value = c - '0';
        return value < base ? value : -1;
    }
    return -1;
}

static void strip_underscores(char *text) {
    char *write = text;
    for (char *read = text; *read; read++) {
        if (*read != '_')
            *write++ = *read;
    }
    *write = '\0';
}

static Token *invalid_number_token(Lexer *lex, char *buf, int i, const char *kind, int start_col) {
    while (lex->current_char != '\0' &&
           (isalnum((unsigned char)lex->current_char) || lex->current_char == '_')) {
        if (i < 63)
            buf[i++] = lex->current_char;
        advance(lex);
    }
    buf[i] = '\0';
    diag_error(lex->path, lex->line, start_col, "invalid %s literal '%s'", kind, buf);
    return token_new(TOK_ILLEGAL, buf, lex->line, start_col);
}

/* TC-0164 S2：读取整数后缀 i128 / u128（返回 1=i128, 2=u128, 0=无后缀） */
static int read_int128_suffix(Lexer *lex, char *buf, int i) {
    const char *p = lex->source + lex->pos;
    if (p[0] != 'i' && p[0] != 'u')
        return 0;
    if (strncmp(p + 1, "128", 3) != 0)
        return 0;
    if (isalnum((unsigned char)p[4]) || p[4] == '_')
        return 0;
    for (int k = 0; k < 4 && i < 63; k++) {
        buf[i++] = p[k];
        advance(lex);
    }
    buf[i] = '\0';
    return p[0] == 'i' ? 1 : 2;
}

static Token *read_number(Lexer *lex) {
    int start_col = lex->col;
    char buf[64];
    int i = 0;
    int is_float = 0;

    /* 0x / 0o / 0b 前缀整数，允许数字之间的 _ 分隔 */
    if (lex->current_char == '0' && (peek(lex) == 'x' || peek(lex) == 'X' || peek(lex) == 'o' ||
                                     peek(lex) == 'O' || peek(lex) == 'b' || peek(lex) == 'B')) {
        int base = (peek(lex) == 'x' || peek(lex) == 'X')   ? 16
                   : (peek(lex) == 'o' || peek(lex) == 'O') ? 8
                                                            : 2;
        const char *kind = base == 16 ? "hexadecimal" : base == 8 ? "octal" : "binary";
        buf[i++] = lex->current_char;
        advance(lex);
        buf[i++] = lex->current_char;
        advance(lex);

        int digits = 0;
        int last_separator = 0;
        int separator_error = 0;
        while (lex->current_char != '\0') {
            if (digit_value_for_base(lex->current_char, base) >= 0) {
                if (i < 63)
                    buf[i++] = lex->current_char;
                digits++;
                last_separator = 0;
                advance(lex);
            } else if (lex->current_char == '_') {
                if (digits == 0 || last_separator || digit_value_for_base(peek(lex), base) < 0) {
                    separator_error = 1;
                    if (i < 63)
                        buf[i++] = lex->current_char;
                    advance(lex);
                    break;
                }
                if (i < 63)
                    buf[i++] = lex->current_char;
                last_separator = 1;
                advance(lex);
            } else {
                break;
            }
        }

        /* 无有效数字，或后面紧跟非法标识符字符（如 0b102、0x1G、0o8） */
        int has_suffix = 0;
        if (digits == 0 || separator_error || last_separator ||
            isalnum((unsigned char)lex->current_char) || lex->current_char == '_') {
            if (digits == 0 || separator_error || last_separator)
                return invalid_number_token(lex, buf, i, kind, start_col);
            has_suffix = read_int128_suffix(lex, buf, i) != 0;
            if (!has_suffix)
                return invalid_number_token(lex, buf, i, kind, start_col);
        }
        if (!has_suffix)
            buf[i] = '\0';
        strip_underscores(buf);
        return token_new(TOK_NUMBER, buf, lex->line, start_col);
    }

    int digits = 0;
    int last_separator = 0;
    while (lex->current_char != '\0') {
        if (isdigit((unsigned char)lex->current_char)) {
            if (i < 63)
                buf[i++] = lex->current_char;
            digits++;
            last_separator = 0;
            advance(lex);
        } else if (lex->current_char == '_') {
            if (digits == 0 || last_separator || !isdigit((unsigned char)peek(lex))) {
                if (i < 63)
                    buf[i++] = lex->current_char;
                advance(lex);
                return invalid_number_token(lex, buf, i, "integer", start_col);
            }
            if (i < 63)
                buf[i++] = lex->current_char;
            last_separator = 1;
            advance(lex);
        } else {
            break;
        }
    }

    if (lex->current_char == '.' && peek(lex) != '\0' && isdigit((unsigned char)peek(lex))) {
        is_float = 1;
        buf[i++] = lex->current_char;
        advance(lex);
        int fraction_digits = 0;
        int fraction_separator = 0;
        while (lex->current_char != '\0') {
            if (isdigit((unsigned char)lex->current_char)) {
                if (i < 63)
                    buf[i++] = lex->current_char;
                fraction_digits++;
                fraction_separator = 0;
                advance(lex);
            } else if (lex->current_char == '_') {
                if (fraction_digits == 0 || fraction_separator ||
                    !isdigit((unsigned char)peek(lex))) {
                    if (i < 63)
                        buf[i++] = lex->current_char;
                    advance(lex);
                    return invalid_number_token(lex, buf, i, "floating-point", start_col);
                }
                if (i < 63)
                    buf[i++] = lex->current_char;
                fraction_separator = 1;
                advance(lex);
            } else {
                break;
            }
        }
        if (fraction_separator)
            return invalid_number_token(lex, buf, i, "floating-point", start_col);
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

    if (is_float && (isalnum((unsigned char)lex->current_char) || lex->current_char == '_'))
        return invalid_number_token(lex, buf, i, "floating-point", start_col);

    if (is_float || read_int128_suffix(lex, buf, i) == 0)
        buf[i] = '\0';
    strip_underscores(buf);
    return token_new(is_float ? TOK_FLOAT : TOK_NUMBER, buf, lex->line, start_col);
}

static int hex_value(int c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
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

static Token *read_string_kind(Lexer *lex, int is_cstr) {
    /* 字符串字面量 "..." / c"..."：内部统一保存为 UTF-8 */
    int start_line = lex->line;
    int start_col = lex->col;
    char buf[4096];
    int i = 0;
    int has_embedded_nul = 0;
    advance(lex); /* 跳过开头的 " */

    while (lex->current_char != '\0' && lex->current_char != '"') {
        if (lex->current_char == '\\' && peek(lex) != '\0') {
            advance(lex); /* 跳过 \ */
            switch (lex->current_char) {
            case '0':
                if (is_cstr)
                    has_embedded_nul = 1;
                if (i < (int)sizeof(buf) - 1)
                    buf[i++] = '\0';
                advance(lex);
                break;
            case 'n':
                if (i < (int)sizeof(buf) - 1)
                    buf[i++] = '\n';
                advance(lex);
                break;
            case 't':
                if (i < (int)sizeof(buf) - 1)
                    buf[i++] = '\t';
                advance(lex);
                break;
            case 'r':
                if (i < (int)sizeof(buf) - 1)
                    buf[i++] = '\r';
                advance(lex);
                break;
            case '"':
                if (i < (int)sizeof(buf) - 1)
                    buf[i++] = '"';
                advance(lex);
                break;
            case '\\':
                if (i < (int)sizeof(buf) - 1)
                    buf[i++] = '\\';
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
                if (n == want && cp == 0 && is_cstr)
                    has_embedded_nul = 1;
                if (n == want && i < (int)sizeof(buf) - 4)
                    i = append_utf8(buf, i, cp);
                break;
            }
            default:
                if (i < (int)sizeof(buf) - 1)
                    buf[i++] = lex->current_char;
                advance(lex);
                break;
            }
        } else {
            if (i < (int)sizeof(buf) - 1)
                buf[i++] = lex->current_char;
            advance(lex);
        }
    }

    if (lex->current_char == '"') {
        advance(lex); /* 跳过结尾的 " */
    }

    if (is_cstr && has_embedded_nul) {
        diag_error(lex->path, start_line, start_col,
                   "c-string literal cannot contain embedded NUL byte");
        return token_new(TOK_ILLEGAL, buf, start_line, start_col);
    }

    buf[i] = '\0';
    return token_new_len(is_cstr ? TOK_CSTRING : TOK_STRING, buf, i, lex->line, start_col);
}

static Token *read_string(Lexer *lex) { return read_string_kind(lex, 0); }

/* ADR-0065 S2: 单引号 rune 字符字面量，严格校验 Unicode 标量值。 */
static int is_unicode_scalar(unsigned int cp) {
    return (cp <= 0xD7FFu) || (cp >= 0xE000u && cp <= 0x10FFFFu);
}

static int hex_digit_val(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F')
        return 10 + (c - 'A');
    return -1;
}

static Token *read_rune_literal(Lexer *lex) {
    int start_line = lex->line;
    int start_col = lex->col;
    advance(lex); /* 跳过开头的 ' */

    if (lex->current_char == '\0' || lex->current_char == '\n' || lex->current_char == '\r') {
        diag_error(lex->path, start_line, start_col,
                   "invalid unicode scalar value in rune literal");
        return token_new(TOK_ILLEGAL, "'", start_line, start_col);
    }

    if (lex->current_char == '\'') {
        advance(lex);
        diag_error(lex->path, start_line, start_col,
                   "invalid unicode scalar value in rune literal");
        return token_new(TOK_ILLEGAL, "''", start_line, start_col);
    }

    unsigned int cp = 0;
    int valid = 1;

    if (lex->current_char == '\\') {
        advance(lex);
        switch (lex->current_char) {
        case 'n':
            cp = '\n';
            advance(lex);
            break;
        case 'r':
            cp = '\r';
            advance(lex);
            break;
        case 't':
            cp = '\t';
            advance(lex);
            break;
        case '0':
            cp = '\0';
            advance(lex);
            break;
        case '\\':
            cp = '\\';
            advance(lex);
            break;
        case '\'':
            cp = '\'';
            advance(lex);
            break;
        case '"':
            cp = '"';
            advance(lex);
            break;
        case 'u': {
            advance(lex);
            if (lex->current_char != '{') {
                valid = 0;
                break;
            }
            advance(lex);
            int digits = 0;
            unsigned int val = 0;
            while (lex->current_char != '\0' && lex->current_char != '}') {
                int hv = hex_digit_val(lex->current_char);
                if (hv < 0) {
                    valid = 0;
                    break;
                }
                digits++;
                if (digits > 6) {
                    valid = 0;
                } else {
                    val = (val << 4) | (unsigned int)hv;
                }
                advance(lex);
            }
            if (lex->current_char != '}' || digits == 0) {
                valid = 0;
            } else {
                advance(lex); /* 跳过 } */
            }
            cp = val;
            break;
        }
        default:
            valid = 0;
            if (lex->current_char != '\0' && lex->current_char != '\'' &&
                lex->current_char != '\n' && lex->current_char != '\r')
                advance(lex);
            break;
        }
    } else {
        unsigned char b0 = (unsigned char)lex->current_char;
        advance(lex);
        if (b0 < 0x80u) {
            cp = b0;
        } else if ((b0 & 0xE0u) == 0xC0u) {
            unsigned char b1 = (unsigned char)lex->current_char;
            if ((b1 & 0xC0u) != 0x80u) {
                valid = 0;
            } else {
                advance(lex);
                cp = ((unsigned int)(b0 & 0x1Fu) << 6) | (unsigned int)(b1 & 0x3Fu);
                if (cp < 0x80u)
                    valid = 0;
            }
        } else if ((b0 & 0xF0u) == 0xE0u) {
            unsigned char b1 = (unsigned char)lex->current_char;
            if ((b1 & 0xC0u) != 0x80u) {
                valid = 0;
            } else {
                advance(lex);
                unsigned char b2 = (unsigned char)lex->current_char;
                if ((b2 & 0xC0u) != 0x80u) {
                    valid = 0;
                } else {
                    advance(lex);
                    cp = ((unsigned int)(b0 & 0x0Fu) << 12) | ((unsigned int)(b1 & 0x3Fu) << 6) |
                         (unsigned int)(b2 & 0x3Fu);
                    if (cp < 0x800u)
                        valid = 0;
                }
            }
        } else if ((b0 & 0xF8u) == 0xF0u) {
            unsigned char b1 = (unsigned char)lex->current_char;
            if ((b1 & 0xC0u) != 0x80u) {
                valid = 0;
            } else {
                advance(lex);
                unsigned char b2 = (unsigned char)lex->current_char;
                if ((b2 & 0xC0u) != 0x80u) {
                    valid = 0;
                } else {
                    advance(lex);
                    unsigned char b3 = (unsigned char)lex->current_char;
                    if ((b3 & 0xC0u) != 0x80u) {
                        valid = 0;
                    } else {
                        advance(lex);
                        cp = ((unsigned int)(b0 & 0x07u) << 18) |
                             ((unsigned int)(b1 & 0x3Fu) << 12) |
                             ((unsigned int)(b2 & 0x3Fu) << 6) | (unsigned int)(b3 & 0x3Fu);
                        if (cp < 0x10000u || cp > 0x10FFFFu)
                            valid = 0;
                    }
                }
            }
        } else {
            valid = 0;
        }
    }

    if (lex->current_char != '\'') {
        valid = 0;
        while (lex->current_char != '\0' && lex->current_char != '\'' &&
               lex->current_char != '\n' && lex->current_char != '\r')
            advance(lex);
        if (lex->current_char == '\'')
            advance(lex);
    } else {
        advance(lex); /* 跳过结尾的 ' */
    }

    if (!valid || !is_unicode_scalar(cp)) {
        diag_error(lex->path, start_line, start_col,
                   "invalid unicode scalar value in rune literal");
        return token_new(TOK_ILLEGAL, "'", start_line, start_col);
    }

    char buf[32];
    snprintf(buf, sizeof(buf), "%u", cp);
    return token_new(TOK_RUNE_LIT, buf, start_line, start_col);
}

/* asm { ... }：把花括号内的文本原样捕获成一个 Token。
 * 花括号按深度配对，因此汇编代码里可以出现嵌套的 { }。
 * 未闭合或缺少 '{' 时报错并返回 TOK_ILLEGAL。 */
static Token *read_asm_body(Lexer *lex, const char *keyword, int line, int col) {
    skip_whitespace(lex);
    if (lex->current_char != '{') {
        diag_error(lex->path, line, col, "expected '{' after asm");
        return token_new(TOK_ILLEGAL, keyword, line, col);
    }
    advance(lex); /* 吞掉 '{' */

    int body_start = lex->pos;
    int depth = 1;
    while (lex->current_char != '\0' && depth > 0) {
        if (lex->current_char == '{') {
            depth++;
        } else if (lex->current_char == '}') {
            depth--;
            if (depth == 0)
                break;
        }
        advance(lex);
    }
    if (depth != 0) {
        diag_error(lex->path, line, col, "unterminated asm block");
        return token_new(TOK_ILLEGAL, keyword, line, col);
    }

    int body_len = lex->pos - body_start;
    char *text = (char *)malloc((size_t)body_len + 1);
    memcpy(text, lex->source + body_start, (size_t)body_len);
    text[body_len] = '\0';
    advance(lex); /* 吞掉 '}' */

    Token *tok = token_new(TOK_ASM, text, line, col);
    free(text);
    return tok;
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
    if (strcmp(buf, "asm") == 0)
        return read_asm_body(lex, buf, lex->line, start_col);
    if (strcmp(buf, "int") == 0)
        return token_new(TOK_INT, buf, lex->line, start_col);
    if (strcmp(buf, "char") == 0)
        return token_new(TOK_CHAR, buf, lex->line, start_col);
    if (strcmp(buf, "String") == 0 || strcmp(buf, "string") == 0)
        return token_new(TOK_STRING_TYPE, buf, lex->line, start_col);
    if (strcmp(buf, "str") == 0)
        return token_new(TOK_STR, buf, lex->line, start_col);
    if (strcmp(buf, "rune") == 0)
        return token_new(TOK_RUNE, buf, lex->line, start_col);
    if (strcmp(buf, "void") == 0)
        return token_new(TOK_VOID, buf, lex->line, start_col);
    if (strcmp(buf, "never") == 0)
        return token_new(TOK_NEVER, buf, lex->line, start_col);
    if (strcmp(buf, "bool") == 0)
        return token_new(TOK_BOOL, buf, lex->line, start_col);
    if (strcmp(buf, "i8") == 0)
        return token_new(TOK_I8, buf, lex->line, start_col);
    if (strcmp(buf, "i16") == 0)
        return token_new(TOK_I16, buf, lex->line, start_col);
    if (strcmp(buf, "i32") == 0)
        return token_new(TOK_I32, buf, lex->line, start_col);
    if (strcmp(buf, "i64") == 0 || strcmp(buf, "long") == 0)
        return token_new(TOK_I64, buf, lex->line, start_col);
    if (strcmp(buf, "i128") == 0)
        return token_new(TOK_I128, buf, lex->line, start_col);
    if (strcmp(buf, "u8") == 0)
        return token_new(TOK_U8, buf, lex->line, start_col);
    if (strcmp(buf, "u16") == 0 || strcmp(buf, "word") == 0)
        return token_new(TOK_U16, buf, lex->line, start_col);
    if (strcmp(buf, "u32") == 0 || strcmp(buf, "dword") == 0)
        return token_new(TOK_U32, buf, lex->line, start_col);
    if (strcmp(buf, "u64") == 0 || strcmp(buf, "qword") == 0)
        return token_new(TOK_U64, buf, lex->line, start_col);
    if (strcmp(buf, "u128") == 0)
        return token_new(TOK_U128, buf, lex->line, start_col);
    if (strcmp(buf, "f32") == 0)
        return token_new(TOK_F32, buf, lex->line, start_col);
    if (strcmp(buf, "f64") == 0)
        return token_new(TOK_F64, buf, lex->line, start_col);
    if (strcmp(buf, "byte") == 0)
        return token_new(TOK_BYTE, buf, lex->line, start_col);
    if (strcmp(buf, "short") == 0)
        return token_new(TOK_I16, buf, lex->line, start_col);
    if (strcmp(buf, "usize") == 0)
        return token_new(TOK_USIZE, buf, lex->line, start_col);
    if (strcmp(buf, "isize") == 0)
        return token_new(TOK_ISIZE, buf, lex->line, start_col);
    if (strcmp(buf, "pointer") == 0)
        return token_new(TOK_POINTER, buf, lex->line, start_col);
    if (strcmp(buf, "address") == 0)
        return token_new(TOK_ADDRESS, buf, lex->line, start_col);
    if (strcmp(buf, "dereference") == 0)
        return token_new(TOK_DEREFERENCE, buf, lex->line, start_col);
    if (strcmp(buf, "borrow") == 0)
        return token_new(TOK_BORROW, buf, lex->line, start_col);
    if (strcmp(buf, "borrow_mut") == 0)
        return token_new(TOK_BORROW_MUT, buf, lex->line, start_col);
    if (strcmp(buf, "cast") == 0)
        return token_new(TOK_CAST, buf, lex->line, start_col);
    if (strcmp(buf, "size_of") == 0)
        return token_new(TOK_SIZEOF, buf, lex->line, start_col);
    if (strcmp(buf, "align_of") == 0)
        return token_new(TOK_ALIGNOF, buf, lex->line, start_col);
    if (strcmp(buf, "offset_of") == 0)
        return token_new(TOK_OFFSETOF, buf, lex->line, start_col);
    if (strcmp(buf, "static_assert") == 0)
        return token_new(TOK_STATIC_ASSERT, buf, lex->line, start_col);
    if (strcmp(buf, "null") == 0)
        return token_new(TOK_NULL, buf, lex->line, start_col);
    if (strcmp(buf, "extern") == 0)
        return token_new(TOK_EXTERN, buf, lex->line, start_col);
    if (strcmp(buf, "import") == 0)
        return token_new(TOK_IMPORT, buf, lex->line, start_col);
    if (strcmp(buf, "export") == 0)
        return token_new(TOK_EXPORT, buf, lex->line, start_col);
    if (strcmp(buf, "public") == 0)
        return token_new(TOK_PUBLIC, buf, lex->line, start_col);
    if (strcmp(buf, "package") == 0)
        return token_new(TOK_PACKAGE, buf, lex->line, start_col);
    if (strcmp(buf, "private") == 0)
        return token_new(TOK_PRIVATE, buf, lex->line, start_col);
    if (strcmp(buf, "namespace") == 0)
        return token_new(TOK_NAMESPACE, buf, lex->line, start_col);
    if (strcmp(buf, "let") == 0)
        return token_new(TOK_LET, buf, lex->line, start_col);
    if (strcmp(buf, "function") == 0)
        return token_new(TOK_FUNCTION, buf, lex->line, start_col);
    if (strcmp(buf, "if") == 0)
        return token_new(TOK_IF, buf, lex->line, start_col);
    if (strcmp(buf, "else") == 0)
        return token_new(TOK_ELSE, buf, lex->line, start_col);
    if (strcmp(buf, "elseif") == 0)
        return token_new(TOK_ELSEIF, buf, lex->line, start_col);
    if (strcmp(buf, "while") == 0)
        return token_new(TOK_WHILE, buf, lex->line, start_col);
    if (strcmp(buf, "match") == 0)
        return token_new(TOK_MATCH, buf, lex->line, start_col);
    if (strcmp(buf, "return") == 0)
        return token_new(TOK_RETURN, buf, lex->line, start_col);
    if (strcmp(buf, "continue") == 0)
        return token_new(TOK_CONTINUE, buf, lex->line, start_col);
    if (strcmp(buf, "break") == 0)
        return token_new(TOK_BREAK, buf, lex->line, start_col);
    if (strcmp(buf, "defer") == 0)
        return token_new(TOK_DEFER, buf, lex->line, start_col);
    if (strcmp(buf, "errdefer") == 0)
        return token_new(TOK_ERRDEFER, buf, lex->line, start_col);
    if (strcmp(buf, "linear") == 0)
        return token_new(TOK_LINEAR, buf, lex->line, start_col);
    if (strcmp(buf, "struct") == 0)
        return token_new(TOK_STRUCT, buf, lex->line, start_col);
    if (strcmp(buf, "union") == 0)
        return token_new(TOK_UNION, buf, lex->line, start_col);
    if (strcmp(buf, "class") == 0)
        return token_new(TOK_CLASS, buf, lex->line, start_col);
    if (strcmp(buf, "enum") == 0)
        return token_new(TOK_ENUM, buf, lex->line, start_col);
    if (strcmp(buf, "type") == 0)
        return token_new(TOK_TYPE, buf, lex->line, start_col);
    if (strcmp(buf, "trait") == 0)
        return token_new(TOK_TRAIT, buf, lex->line, start_col);
    if (strcmp(buf, "dynamic") == 0)
        return token_new(TOK_DYNAMIC, buf, lex->line, start_col);
    if (strcmp(buf, "new") == 0)
        return token_new(TOK_NEW, buf, lex->line, start_col);
    if (strcmp(buf, "unsafe") == 0)
        return token_new(TOK_UNSAFE, buf, lex->line, start_col);
    if (strcmp(buf, "delete") == 0)
        return token_new(TOK_DELETE, buf, lex->line, start_col);
    if (strcmp(buf, "ref") == 0)
        return token_new(TOK_REF, buf, lex->line, start_col);
    if (strcmp(buf, "mut") == 0)
        return token_new(TOK_MUT, buf, lex->line, start_col);
    if (strcmp(buf, "immut") == 0)
        return token_new(TOK_IMMUT, buf, lex->line, start_col);
    if (strcmp(buf, "const") == 0)
        return token_new(TOK_CONST, buf, lex->line, start_col);
    if (strcmp(buf, "comptime") == 0)
        return token_new(TOK_COMPTIME, buf, lex->line, start_col);
    if (strcmp(buf, "build_const") == 0)
        return token_new(TOK_BUILD_CONST, buf, lex->line, start_col);
    return token_new(TOK_IDENT, buf, lex->line, start_col);
}

Token *lexer_next_token(Lexer *lex) {
    while (lex->current_char != '\0') {
        /* 跳过空白 */
        if (lex->current_char == ' ' || lex->current_char == '\t' || lex->current_char == '\r' ||
            lex->current_char == '\n') {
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

        /* C 字符串字面量 c"..." (ADR-0079) */
        if (lex->current_char == 'c' && peek(lex) == '"') {
            int start_col = lex->col;
            advance(lex); /* 跳过 'c' */
            Token *ct = read_string_kind(lex, 1);
            ct->col = start_col;
            return ct;
        }

        /* 字符串字面量 */
        if (lex->current_char == '"') {
            return read_string(lex);
        }

        /* 单引号 rune 字符字面量（ADR-0065 S2） */
        if (lex->current_char == '\'') {
            return read_rune_literal(lex);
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
        case '+':
            advance(lex);
            return token_new(TOK_PLUS, "+", lex->line, col);
        case '-':
            advance(lex);
            return token_new(TOK_MINUS, "-", lex->line, col);
        case '*':
            advance(lex);
            return token_new(TOK_STAR, "*", lex->line, col);
        case '/':
            advance(lex);
            return token_new(TOK_SLASH, "/", lex->line, col);
        case '%':
            advance(lex);
            return token_new(TOK_PERCENT, "%", lex->line, col);
        case '(':
            advance(lex);
            return token_new(TOK_LPAREN, "(", lex->line, col);
        case ')':
            advance(lex);
            return token_new(TOK_RPAREN, ")", lex->line, col);
        case '{':
            advance(lex);
            return token_new(TOK_LBRACE, "{", lex->line, col);
        case '}':
            advance(lex);
            return token_new(TOK_RBRACE, "}", lex->line, col);
        case '[':
            advance(lex);
            return token_new(TOK_LBRACKET, "[", lex->line, col);
        case ']':
            advance(lex);
            return token_new(TOK_RBRACKET, "]", lex->line, col);
        case ';':
            advance(lex);
            return token_new(TOK_SEMICOLON, ";", lex->line, col);
        case ':':
            if (peek(lex) == ':') {
                advance(lex);
                advance(lex);
                return token_new(TOK_SCOPE, "::", lex->line, col);
            }
            advance(lex);
            return token_new(TOK_COLON, ":", lex->line, col);
        case ',':
            advance(lex);
            return token_new(TOK_COMMA, ",", lex->line, col);
        case '.':
            if (peek(lex) == '.') {
                advance(lex);
                advance(lex);
                if (lex->current_char == '=') {
                    advance(lex);
                    return token_new(TOK_DOTDOTEQ, "..=", lex->line, col);
                }
                return token_new(TOK_DOTDOT, "..", lex->line, col);
            }
            advance(lex);
            return token_new(TOK_DOT, ".", lex->line, col);
        case '~':
            advance(lex);
            return token_new(TOK_TILDE, "~", lex->line, col);
        case '^':
            advance(lex);
            return token_new(TOK_CARET, "^", lex->line, col);
        case '?':
            advance(lex);
            return token_new(TOK_QUESTION, "?", lex->line, col);
        }

        /* 双字符 Token */
        if (c == '=' && peek(lex) == '>') {
            advance(lex);
            advance(lex);
            return token_new(TOK_FATARROW, "=>", lex->line, col);
        }
        if (c == '=' && peek(lex) == '=') {
            advance(lex);
            advance(lex);
            return token_new(TOK_EQ, "==", lex->line, col);
        }
        if (c == '=') {
            advance(lex);
            return token_new(TOK_ASSIGN, "=", lex->line, col);
        }
        if (c == '!' && peek(lex) == '=') {
            advance(lex);
            advance(lex);
            return token_new(TOK_NE, "!=", lex->line, col);
        }
        if (c == '<' && peek(lex) == '<') {
            advance(lex);
            advance(lex);
            return token_new(TOK_LSHIFT, "<<", lex->line, col);
        }
        if (c == '<' && peek(lex) == '=') {
            advance(lex);
            advance(lex);
            return token_new(TOK_LE, "<=", lex->line, col);
        }
        if (c == '<') {
            advance(lex);
            return token_new(TOK_LT, "<", lex->line, col);
        }
        if (c == '>' && peek(lex) == '>') {
            advance(lex);
            advance(lex);
            return token_new(TOK_RSHIFT, ">>", lex->line, col);
        }
        if (c == '>' && peek(lex) == '=') {
            advance(lex);
            advance(lex);
            return token_new(TOK_GE, ">=", lex->line, col);
        }
        if (c == '>') {
            advance(lex);
            return token_new(TOK_GT, ">", lex->line, col);
        }
        if (c == '&' && peek(lex) == '&') {
            advance(lex);
            advance(lex);
            return token_new(TOK_AND, "&&", lex->line, col);
        }
        if (c == '&') {
            advance(lex);
            return token_new(TOK_AMPERSAND, "&", lex->line, col);
        }
        if (c == '|' && peek(lex) == '|') {
            advance(lex);
            advance(lex);
            return token_new(TOK_OR, "||", lex->line, col);
        }
        if (c == '|') {
            advance(lex);
            return token_new(TOK_PIPE, "|", lex->line, col);
        }
        if (c == '#') {
            advance(lex);
            return token_new(TOK_HASH, "#", lex->line, col);
        }
        if (c == '!') {
            advance(lex);
            diag_error(lex->path, lex->line, col, "unexpected '!'");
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
        if (tok->type == TOK_EOF)
            break;
    }

    *count = n;
    return tokens;
}
