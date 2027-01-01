/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef TOKENS_H
#define TOKENS_H

/* matum 源文件后缀 */
#define MATUM_SRC_EXT "mtm"

/* Token 类型 */
typedef enum {
    /* 关键字 - legacy aliases */
    TOK_INT,
    TOK_CHAR,
    TOK_STRING_TYPE,
    TOK_STR,
    TOK_RUNE,
    TOK_VOID,
    TOK_NEVER,
    /* 关键字 - primitive types */
    TOK_BOOL,
    TOK_I8,
    TOK_I16,
    TOK_I32,
    TOK_I64,
    TOK_I128,
    TOK_U8,
    TOK_U16,
    TOK_U32,
    TOK_U64,
    TOK_U128,
    TOK_F32,
    TOK_F64,
    TOK_BYTE,
    TOK_USIZE,
    TOK_ISIZE,
    TOK_POINTER,
    TOK_ADDRESS,
    TOK_DEREFERENCE,
    TOK_BORROW,
    TOK_BORROW_MUT,
    TOK_CAST,
    TOK_SIZEOF,
    TOK_ALIGNOF,
    TOK_OFFSETOF,
    TOK_STATIC_ASSERT,
    TOK_NULL,
    /* 关键字 - other */
    TOK_LET,
    TOK_FUNCTION,
    TOK_EXTERN,
    TOK_IMPORT,
    TOK_EXPORT,
    TOK_PUBLIC,
    TOK_PACKAGE,
    TOK_PRIVATE,
    TOK_NAMESPACE,
    TOK_IF,
    TOK_ELSE,
    TOK_ELSEIF,
    TOK_WHILE,
    TOK_MATCH, /* match 表达式（ADR-0038 S2） */
    TOK_RETURN,
    TOK_CONTINUE,
    TOK_BREAK,
    TOK_DEFER,
    TOK_ERRDEFER,
    TOK_LINEAR,
    TOK_STRUCT,
    TOK_UNION, /* 非标签联合体（ADR-0068） */
    TOK_CLASS,
    TOK_ENUM,
    TOK_TYPE,    /* type 别名/参数化类型声明（ADR-0028） */
    TOK_TRAIT,   /* trait 声明（ADR-0035，显式分配器 v1 第一刀） */
    TOK_DYNAMIC, /* dynamic(Trait) 动态 trait 对象（ADR-0077 / CM-15） */
    TOK_NEW,
    TOK_DELETE,
    TOK_ASM,         /* 内联汇编: asm { ... } */
    TOK_UNSAFE,      /* unsafe block / unsafe function marker (ADR-0032) */
    TOK_REF,         /* ref(T)：只读引用（ADR-0033） */
    TOK_MUT,         /* mut ref(T)：可变引用（ADR-0033） */
    TOK_IMMUT,       /* pointer(immut T)：只读原始指针（ADR-0033） */
    TOK_CONST,       /* const T：不可重赋值绑定（ADR-0033） */
    TOK_COMPTIME,    /* comptime function / comptime { ... }（ADR-0075） */
    TOK_BUILD_CONST, /* build_const("KEY") 构建输入常量（ADR-0082 / FR-38） */

    /* 标识符和字面量 */
    TOK_IDENT,
    TOK_NUMBER,
    TOK_FLOAT,    /* 浮点字面量 */
    TOK_STRING,   /* 字符串字面量 */
    TOK_CSTRING,  /* C 字符串字面量 c"..." (ADR-0079) */
    TOK_RUNE_LIT, /* 单引号 rune 字符字面量（ADR-0065 S2） */

    /* 运算符 */
    TOK_PLUS,      /* + */
    TOK_MINUS,     /* - */
    TOK_STAR,      /* * */
    TOK_SLASH,     /* / */
    TOK_PERCENT,   /* % */
    TOK_ASSIGN,    /* = */
    TOK_FATARROW,  /* => （ADR-0038 S2） */
    TOK_EQ,        /* == */
    TOK_NE,        /* != */
    TOK_LT,        /* < */
    TOK_LE,        /* <= */
    TOK_GT,        /* > */
    TOK_GE,        /* >= */
    TOK_AND,       /* && */
    TOK_OR,        /* || */
    TOK_AMPERSAND, /* & */
    TOK_PIPE,      /* | */
    TOK_CARET,     /* ^ */
    TOK_TILDE,     /* ~ */
    TOK_LSHIFT,    /* << */
    TOK_RSHIFT,    /* >> */

    /* 分隔符 */
    TOK_SEMICOLON, /* ; */
    TOK_COLON,     /* : */
    TOK_SCOPE,     /* :: （目标态限定名分隔符，ADR-0017；本卡只加 token，解析由 TC-0025 承接） */
    TOK_COMMA,     /* , */
    TOK_DOT,       /* . */
    TOK_DOTDOT,    /* .. （半开范围，ADR-0069） */
    TOK_DOTDOTEQ,  /* ..= （闭区间范围，ADR-0069） */
    TOK_LPAREN,    /* ( */
    TOK_RPAREN,    /* ) */
    TOK_LBRACE,    /* { */
    TOK_RBRACE,    /* } */
    TOK_LBRACKET,  /* [ */
    TOK_RBRACKET,  /* ] */
    TOK_HASH,      /* # */
    TOK_QUESTION,  /* ? （后缀错误传播运算符，ADR-0039 S3） */

    /* 特殊 */
    TOK_EOF,
    TOK_ILLEGAL
} TokenType;

typedef struct {
    TokenType type;
    char *literal;   /* 字符串值（标识符名或数字文本等） */
    int literal_len; /* 字节长度（含内嵌 '\0'，-1 = 使用 strlen(literal)） */
    int line;
    int col;
} Token;

/* 返回 TokenType 的名称字符串 */
const char *tok_type_name(TokenType type);

/* 创建一个 Token */
Token *token_new(TokenType type, const char *literal, int line, int col);
Token *token_new_len(TokenType type, const char *literal, int len, int line, int col);

/* 释放 Token */
void token_free(Token *tok);

#endif /* TOKENS_H */
