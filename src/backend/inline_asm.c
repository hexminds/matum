#include "inline_asm.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../utils.h"

/*
 * 内联汇编渲染器（ADR-0013）：把 `asm { ... }` 的文本按 tatum 汇编语法的
 * 受限子集解析，再按目标方言渲染。
 *
 * 子集：
 *   标签          `loop:`
 *   指令          `mov eax, 1234`（助记符不做白名单校验）
 *   注释          `//` 到行尾、块注释不嵌套
 *   语句分隔      `;`
 *   内存操作数    `[rbp - 8]`、`[rax + rcx*4 + 16]`、`[sym]`、`[sym + 8]`
 *   段超越        `[es:di]`、`[es:bx + si + 4]`（仅 8086-rom 目标，ADR-0013 §5）
 *   远立即数      `call 0C000h:0003h`（仅 8086-rom 目标）
 *   显式宽度      `byte|word|dword|qword`，无寄存器可推断宽度时必写
 *
 * 明确拒绝：`#` 元语句、数据/段伪指令、`ptr`、`%reg`、手写 `[rip + ...]`、
 * 未闭合的注释或方括号、绝对地址（既无寄存器也无符号）、符号与寄存器混用
 * （`[sym + rcx*4]`，Windows x64 下会 LNK2017）。
 * 拒绝都走诊断，不退回原文透传。
 */

/* 语句/操作数的定长缓冲。超长直接报错，不静默截断。 */
#define IA_STMT_MAX 512
#define IA_OP_MAX   256

/* ============================================================
 * 寄存器表
 * ============================================================ */

static const char *const k_reg64[] = {
    "rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "rsp",
    "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15", NULL
};
static const char *const k_reg32[] = {
    "eax", "ebx", "ecx", "edx", "esi", "edi", "ebp", "esp",
    "r8d", "r9d", "r10d", "r11d", "r12d", "r13d", "r14d", "r15d", NULL
};
static const char *const k_reg16[] = {
    "ax", "bx", "cx", "dx", "si", "di", "bp", "sp",
    "r8w", "r9w", "r10w", "r11w", "r12w", "r13w", "r14w", "r15w", NULL
};
static const char *const k_reg8[] = {
    "al", "bl", "cl", "dl", "ah", "bh", "ch", "dh",
    "sil", "dil", "bpl", "spl",
    "r8b", "r9b", "r10b", "r11b", "r12b", "r13b", "r14b", "r15b", NULL
};

/* 指令前缀：可以出现在助记符之前，不是独立指令 */
static const char *const k_prefixes[] = {
    "lock", "rep", "repe", "repne", "repz", "repnz", NULL
};

/* 段超越前缀名（8086 有且只有这四个段寄存器）。
 * 只对 `--target=8086-rom` 生效：长模式下段前缀被忽略，MASM/GAS 也不接受
 * 这套写法，与其让外部汇编器报错，不如在这里按目标拒绝（ADR-0013 §5）。 */
static const char *const k_segregs[] = {
    "es", "cs", "ss", "ds", NULL
};

/* 内联块里不允许出现的数据/段伪指令（ADR-0013 §1）。 */
static const char *const k_directives[] = {
    "db", "dw", "dd", "dq", "ddq", "float", "double",
    "resb", "resw", "resd", "resq", "align", "org",
    "section", "segment", "cpu", "global", "extern", "public",
    "proc", "endp", "end", "intel_syntax", "att_syntax",
    "macro", "endm", "include", "equ", NULL
};

static int ieq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int in_list(const char *name, const char *const *list) {
    for (int i = 0; list[i]; i++)
        if (ieq(name, list[i]))
            return 1;
    return 0;
}

static int ident_start(int ch) {
    return isalpha((unsigned char)ch) || ch == '_';
}

static int ident_char(int ch) {
    return isalnum((unsigned char)ch) || ch == '_';
}

/* 大小写不敏感地判断 s 是否以 word 开头，且其后是边界（空格/制表符/'['/结尾）。 */
static int starts_with_word(const char *s, const char *word) {
    while (*word) {
        if (tolower((unsigned char)*s) != (unsigned char)*word)
            return 0;
        s++;
        word++;
    }
    return *s == '\0' || *s == ' ' || *s == '\t' || *s == '[';
}

/* 寄存器字节宽度；0 = 不是寄存器。xmm 记 16，仅用于「宽度是否可推断」，
 * 渲染时不会据此补宽度前缀。 */
static int reg_width(const char *name) {
    if (in_list(name, k_reg64)) return 8;
    if (in_list(name, k_reg32)) return 4;
    if (in_list(name, k_reg16)) return 2;
    if (in_list(name, k_reg8))  return 1;
    if ((tolower((unsigned char)name[0]) == 'x') &&
        (tolower((unsigned char)name[1]) == 'm') &&
        (tolower((unsigned char)name[2]) == 'm')) {
        const char *p = name + 3;
        if (*p < '0' || *p > '9')
            return 0;
        int v = 0;
        while (*p >= '0' && *p <= '9') {
            v = v * 10 + (*p - '0');
            if (v > 15)
                return 0;
            p++;
        }
        return *p == '\0' ? 16 : 0;
    }
    return 0;
}

static const char *size_name(int size) {    switch (size) {
    case 1: return "byte";
    case 2: return "word";
    case 4: return "dword";
    case 8: return "qword";
    default: return NULL;
    }
}

/* ============================================================
 * 解析上下文与诊断
 * ============================================================ */

typedef struct {
    const char *path;    /* 输入文件路径（可空） */
    CodeBuf    *cb;
    CodegenTarget target;
    const char *p;
    const char *end;
    int  first_line;     /* 'asm' 关键字所在行 */
    int  line;           /* 块内相对行，0 = 关键字所在行 */
    int  failed;
} AsmCtx;

/* 行号按「块内相对行 + 关键字行」换算；形状与 TC-0013 一致。 */
static void asm_error(AsmCtx *c, int rel_line, const char *fmt, ...) {
    char msg[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    diag_error(c->path, c->first_line + rel_line, 0, "inline asm: %s", msg);
    c->failed = 1;
}

/* ============================================================
 * 词法：跳过空白、分隔符与注释；收集一条语句
 * ============================================================ */

static void skip_to_eol(AsmCtx *c) {
    while (c->p < c->end && *c->p != '\n')
        c->p++;
}

static void skip_block_comment(AsmCtx *c, int rel_line) {
    c->p += 2; /* 跳过 "/*" */
    while (c->p < c->end) {
        if (*c->p == '*' && c->p + 1 < c->end && c->p[1] == '/') {
            c->p += 2;
            return;
        }
        if (*c->p == '\n')
            c->line++;
        c->p++;
    }
    asm_error(c, rel_line, "unterminated block comment");
}

/* 返回 1 = 还有语句，0 = 到块尾 */
static int skip_filler(AsmCtx *c) {
    for (;;) {
        while (c->p < c->end &&
               (*c->p == ' ' || *c->p == '\t' || *c->p == '\r'))
            c->p++;
        if (c->p >= c->end)
            return 0;
        if (*c->p == '\n') {
            c->line++;
            c->p++;
            continue;
        }
        if (*c->p == ';') { /* 语句分隔符，不是注释 */
            c->p++;
            continue;
        }
        if (*c->p == '/' && c->p + 1 < c->end && c->p[1] == '/') {
            skip_to_eol(c);
            continue;
        }
        if (*c->p == '/' && c->p + 1 < c->end && c->p[1] == '*') {
            int rel = c->line;
            skip_block_comment(c, rel);
            if (c->failed)
                return 0;
            continue;
        }
        return 1;
    }
}

/* 收集到下一次换行或 ';'（方括号内不切分）。 */
static int collect_statement(AsmCtx *c, char *buf, size_t cap, int rel_line) {
    size_t n = 0;
    int depth = 0;
    while (c->p < c->end) {
        char ch = *c->p;
        if (ch == '/' && c->p + 1 < c->end && c->p[1] == '/') {
            skip_to_eol(c);
            break;
        }
        if (ch == '/' && c->p + 1 < c->end && c->p[1] == '*') {
            skip_block_comment(c, c->line);
            if (c->failed)
                return -1;
            if (n > 0 && buf[n - 1] != ' ') {
                if (n + 1 >= cap) {
                    asm_error(c, rel_line, "statement too long");
                    return -1;
                }
                buf[n++] = ' ';
            }
            continue;
        }
        if (ch == '\n' || ch == ';') {
            if (depth > 0) {
                asm_error(c, rel_line, "unterminated '[' in memory operand");
                return -1;
            }
            break;
        }
        if (ch == '[') {
            depth++;
        } else if (ch == ']') {
            if (depth == 0) {
                asm_error(c, rel_line, "unexpected ']'");
                return -1;
            }
            depth--;
        }
        if (n + 1 >= cap) {
            asm_error(c, rel_line, "statement too long");
            return -1;
        }
        buf[n++] = ch;
        c->p++;
    }
    if (depth > 0) {
        asm_error(c, rel_line, "unterminated '[' in memory operand");
        return -1;
    }
    buf[n] = '\0';
    return 0;
}

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\r')
        s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r'))
        *--e = '\0';
    return s;
}

/* ============================================================
 * 操作数
 * ============================================================ */

typedef enum {
    OP_REG,
    OP_IMM,
    OP_SYM,
    OP_MEM,
    OP_FAR      /* `段:偏移` 立即数（远调用/远跳转），仅 8086-rom */
} OpKind;

typedef struct {
    OpKind kind;
    int    size;        /* 显式宽度（字节），0 = 未写 */
    int    mem_symbol;  /* 内存操作数含符号且不含寄存器 → Tatum 目标加 rel */
    char   seg[4];      /* 段超越前缀（"es"/"cs"/"ss"/"ds"），空串 = 无 */
    char   text[IA_OP_MAX];
} AsmOperand;

static void lower_copy(char *dst, const char *src, size_t cap) {
    size_t n = 0;
    while (*src && n + 1 < cap) {
        dst[n++] = (char)tolower((unsigned char)*src);
        src++;
    }
    dst[n] = '\0';
}

/* 内存操作数：`[base ± disp]`、`[base + index*scale + disp]`、`[sym]`、`[sym ± disp]` */
static int parse_memory(AsmCtx *c, const char *s, AsmOperand *op, int rel_line) {
    size_t len = strlen(s);
    if (len < 3 || s[len - 1] != ']') {
        asm_error(c, rel_line, "unterminated '[' in memory operand");
        return -1;
    }
    for (size_t k = 0; k + 1 < len; k++) {
        if (s[k] == ']') {
            asm_error(c, rel_line, "unexpected ']'");
            return -1;
        }
        if (s[k] == '(' || s[k] == ')') {
            asm_error(c, rel_line, "parentheses are not supported in memory operands");
            return -1;
        }
    }

    char inner[IA_OP_MAX];
    if (len - 2 >= sizeof(inner)) {
        asm_error(c, rel_line, "memory operand too long");
        return -1;
    }
    memcpy(inner, s + 1, len - 2);
    inner[len - 2] = '\0';

    const char *p = inner;
    int has_reg = 0;
    int has_symbol = 0;
    int first_term = 1;
    char segpart[4] = "";
    char out[IA_OP_MAX];
    size_t on = 0;
    out[0] = '\0';

    for (;;) {
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '\0')
            break;

        int negative = 0;
        if (*p == '+' || *p == '-') {
            negative = (*p == '-');
            p++;
            while (*p == ' ' || *p == '\t')
                p++;
        }

        char term_buf[128];
        char *term = term_buf;
        size_t tn = 0;
        while (*p && *p != '+' && *p != '-' && *p != ' ' && *p != '\t') {
            if (tn + 1 >= sizeof(term_buf)) {
                asm_error(c, rel_line, "memory term too long");
                return -1;
            }
            term[tn++] = *p++;
        }
        term[tn] = '\0';
        if (tn == 0) {
            asm_error(c, rel_line, "missing term in memory operand");
            return -1;
        }

        /* 段超越前缀 `es:`（ADR-0013 §5）：只允许作为地址表达式的第一项。
         * 长模式下段前缀被忽略，MASM/GAS 也不接受这套写法，故按目标拒绝。 */
        char *colon = strchr(term, ':');
        if (colon) {
            size_t sn = (size_t)(colon - term);
            if (sn == 0 || sn > 2) {
                asm_error(c, rel_line, "invalid segment override '%.*s'",
                          (int)sn, term);
                return -1;
            }
            char seg[4];
            memcpy(seg, term, sn);
            seg[sn] = '\0';
            for (char *q = seg; *q; q++)
                *q = (char)tolower((unsigned char)*q);
            if (!in_list(seg, k_segregs)) {
                asm_error(c, rel_line,
                          "unknown segment '%s'; expected es, cs, ss or ds", seg);
                return -1;
            }
            if (!first_term) {
                asm_error(c, rel_line,
                          "a segment override must come first in a memory operand");
                return -1;
            }
            if (negative) {
                asm_error(c, rel_line, "a segment override cannot be negated");
                return -1;
            }
            if (c->target != CODEGEN_NASM16) {
                asm_error(c, rel_line,
                          "segment override '%s:' is only supported on the 8086-rom target",
                          seg);
                return -1;
            }
            snprintf(segpart, sizeof(segpart), "%s", seg);
            term = colon + 1;
            if (*term == '\0') {
                asm_error(c, rel_line, "missing operand after '%s:'", seg);
                return -1;
            }
        }

        char base[128];
        char *star = strchr(term, '*');
        if (star) {
            *star = '\0';
            const char *scale = star + 1;
            if (reg_width(term) == 0) {
                asm_error(c, rel_line,
                          "only a register may be scaled in a memory operand");
                return -1;
            }
            if (*scale == '\0') {
                asm_error(c, rel_line, "missing scale after '*'");
                return -1;
            }
            int v = 0;
            for (const char *q = scale; *q; q++) {
                if (*q < '0' || *q > '9') {
                    asm_error(c, rel_line, "invalid scale '%s'", scale);
                    return -1;
                }
                v = v * 10 + (*q - '0');
                if (v > 8)
                    break;
            }
            if (v != 1 && v != 2 && v != 4 && v != 8) {
                asm_error(c, rel_line, "invalid scale '%s' (expected 1, 2, 4 or 8)", scale);
                return -1;
            }
            char regpart[64];
            lower_copy(regpart, term, sizeof(regpart));
            snprintf(base, sizeof(base), "%s*%d", regpart, v);
            has_reg = 1;
        } else if (reg_width(term) > 0) {
            lower_copy(base, term, sizeof(base));
            has_reg = 1;
        } else if (ieq(term, "rip")) {
            asm_error(c, rel_line,
                      "do not write 'rip' explicitly; '[sym]' is RIP-relative on GAS");
            return -1;
        } else if (ieq(term, "ptr")) {
            asm_error(c, rel_line,
                      "'ptr' is not part of the inline asm syntax; write the size prefix before the operand (e.g. dword [sym])");
            return -1;
        } else if (ident_start(term[0])) {
            for (const char *q = term; *q; q++) {
                if (!ident_char(*q)) {
                    asm_error(c, rel_line, "invalid symbol '%s' in memory operand", term);
                    return -1;
                }
            }
            snprintf(base, sizeof(base), "%s", term);
            has_symbol = 1;
        } else {
            for (const char *q = term; *q; q++) {
                if (!isalnum((unsigned char)*q) && *q != 'x' && *q != 'X' && *q != '_') {
                    asm_error(c, rel_line, "invalid term '%s' in memory operand", term);
                    return -1;
                }
            }
            snprintf(base, sizeof(base), "%s", term);
        }

        char norm[128];
        if (segpart[0])
            snprintf(norm, sizeof(norm), "%s:%s", segpart, base);
        else
            snprintf(norm, sizeof(norm), "%s", base);

        int need = (int)strlen(norm) + 4;
        if (on + (size_t)need >= sizeof(out)) {
            asm_error(c, rel_line, "memory operand too long");
            return -1;
        }
        if (first_term) {
            if (negative)
                out[on++] = '-';
            first_term = 0;
        } else {
            const char *sep = negative ? " - " : " + ";
            for (const char *q = sep; *q; q++)
                out[on++] = *q;
        }
        for (const char *q = norm; *q; q++)
            out[on++] = *q;
        out[on] = '\0';
    }

    if (!has_reg && !has_symbol) {
        /* 8086 段内直接寻址：`[es:0]`、`[es:0x40]` 是合法且常用的形态
         * （IVT 表项就在 0x0000 段的低端），段前缀本身就是地址基址。 */
        if (!(c->target == CODEGEN_NASM16 && segpart[0])) {
            asm_error(c, rel_line,
                      "memory operand needs a register or a symbol base");
            return -1;
        }
    }
    /* 符号与寄存器混用会生成 ADDR32 重定位，Windows x64 默认链接设置下
     * 直接 LNK2017 失败（实测 [sym + rcx*4] 与 [rax + sym] 都中招）。
     * 与其让错误沉到链接器，不如在这里拒绝并给出写法。 */
    if (has_reg && has_symbol) {
        asm_error(c, rel_line,
                  "a symbol cannot be combined with registers in a memory operand; load its address into a register first (e.g. lea rdx, sym)");
        return -1;
    }

    op->kind = OP_MEM;
    op->mem_symbol = (has_symbol && !has_reg);
    snprintf(op->seg, sizeof(op->seg), "%s", segpart);
    snprintf(op->text, sizeof(op->text), "%s", out);
    return 0;
}

/* 立即数 token：数字开头，只含字母数字与 '_'（`0x1F`、`0C000h`、`0F000h`）。 */
static int is_imm_token(const char *s) {
    if (s[0] == '\0' || !isdigit((unsigned char)s[0]))
        return 0;
    for (const char *q = s; *q; q++) {
        if (!isalnum((unsigned char)*q) && *q != '_')
            return 0;
    }
    return 1;
}

static int parse_operand(AsmCtx *c, const char *raw, AsmOperand *op, int rel_line) {
    char buf[IA_OP_MAX];
    snprintf(buf, sizeof(buf), "%s", raw);
    char *s = trim(buf);

    memset(op, 0, sizeof(*op));
    if (*s == '\0') {
        asm_error(c, rel_line, "missing operand");
        return -1;
    }

    /* 显式宽度前缀：byte|word|dword|qword */
    static const struct { const char *name; int size; } k_widths[] = {
        {"byte", 1}, {"word", 2}, {"dword", 4}, {"qword", 8}
    };
    for (int i = 0; i < 4; i++) {
        if (!starts_with_word(s, k_widths[i].name))
            continue;
        op->size = k_widths[i].size;
        s = trim(s + strlen(k_widths[i].name));
        break;
    }

    /* `dword ptr [...]`：宽度前缀后面跟了 MASM 的 ptr */
    if (op->size != 0 && starts_with_word(s, "ptr")) {
        asm_error(c, rel_line,
                  "'ptr' is not part of the inline asm syntax; write the size prefix before the operand (e.g. dword [sym])");
        return -1;
    }

    if (*s == '[') {
        return parse_memory(c, s, op, rel_line);
    }
    if (op->size != 0) {
        asm_error(c, rel_line, "size prefix must be followed by a memory operand");
        return -1;
    }

    /* `段:偏移` 立即数（远调用 / 远跳转），仅 8086-rom：
     * 16 位实模式下调用 ROM 例程要写 `call 0C000h:0003h`。 */
    const char *fcolon = strchr(s, ':');
    if (fcolon) {
        size_t ln = (size_t)(fcolon - s);
        char left[64];
        char right[64];
        if (ln == 0 || ln >= sizeof(left) || strlen(fcolon + 1) >= sizeof(right)) {
            asm_error(c, rel_line, "invalid far operand '%s'", s);
            return -1;
        }
        memcpy(left, s, ln);
        left[ln] = '\0';
        snprintf(right, sizeof(right), "%s", fcolon + 1);
        if (!is_imm_token(left) || !is_imm_token(right)) {
            asm_error(c, rel_line,
                      "':' in an operand must be a far pointer written as 'segment:offset' with two integer literals (e.g. call 0C000h:0003h)");
            return -1;
        }
        if (c->target != CODEGEN_NASM16) {
            asm_error(c, rel_line,
                      "far pointer operands are only supported on the 8086-rom target");
            return -1;
        }
        op->kind = OP_FAR;
        snprintf(op->text, sizeof(op->text), "%s", s);
        return 0;
    }

    if (reg_width(s) > 0) {
        op->kind = OP_REG;
        lower_copy(op->text, s, sizeof(op->text));
        return 0;
    }
    if (ieq(s, "ptr")) {
        asm_error(c, rel_line,
                  "'ptr' is not part of the inline asm syntax; write the size prefix before the operand (e.g. dword [sym])");
        return -1;
    }
    if (s[0] == '%') {
        asm_error(c, rel_line,
                  "'%%' register syntax is not allowed; write 'rax' instead of '%s'", s);
        return -1;
    }

    int is_imm = isdigit((unsigned char)s[0]) ||
                 ((s[0] == '-' || s[0] == '+') && isdigit((unsigned char)s[1]));
    if (is_imm) {
        for (const char *q = s; *q; q++) {
            if (!isalnum((unsigned char)*q) && *q != '+' && *q != '-' && *q != '_') {
                asm_error(c, rel_line, "invalid immediate '%s'", s);
                return -1;
            }
        }
        op->kind = OP_IMM;
        snprintf(op->text, sizeof(op->text), "%s", s);
        return 0;
    }

    if (ident_start(s[0])) {
        for (const char *q = s; *q; q++) {
            if (!ident_char(*q)) {
                asm_error(c, rel_line, "invalid operand '%s'", s);
                return -1;
            }
        }
        op->kind = OP_SYM;
        snprintf(op->text, sizeof(op->text), "%s", s);
        return 0;
    }

    asm_error(c, rel_line, "invalid operand '%s'", s);
    return -1;
}

static int is_tatum_target(CodegenTarget target) {
    return target == CODEGEN_GAS || target == CODEGEN_DARWIN;
}

/* POSIX 后端（backend_gas / backend_darwin）的全局变量标签由 gas_mangle_global
 * 保持原名（如 value），而内联汇编源沿用可移植写法 matum_g_<名字>（Windows MASM
 * 的导出名）。只在 Tatum 目标上剥掉前缀映射到实际标签，MASM/NASM 路径原样输出。 */
static void map_tatum_symbols(const char *text, CodegenTarget target, char *out, size_t cap) {
    if (!is_tatum_target(target)) {
        snprintf(out, cap, "%s", text);
        return;
    }
    size_t o = 0;
    const char *p = text;
    while (*p && o + 1 < cap) {
        if (ident_start((unsigned char)*p)) {
            const char *s = p;
            while (*p && ident_char((unsigned char)*p))
                p++;
            size_t n = (size_t)(p - s);
            if (n > 8 && memcmp(s, "matum_g_", 8) == 0) {
                s += 8;
                n -= 8;
            }
            if (o + n + 1 > cap)
                break;
            memcpy(out + o, s, n);
            o += n;
        } else {
            out[o++] = *p++;
        }
    }
    out[o] = '\0';
}

static void format_operand(const AsmOperand *op, CodegenTarget target,
                           char *out, size_t cap) {
    if (op->kind != OP_MEM) {
        if (op->kind == OP_SYM && is_tatum_target(target)) {
            char mapped[IA_OP_MAX + 32];
            map_tatum_symbols(op->text, target, mapped, sizeof(mapped));
            snprintf(out, cap, "%s", mapped);
        } else {
            snprintf(out, cap, "%s", op->text);
        }
        return;
    }
    const char *sz = size_name(op->size);

    /* NASM（16 位 ROM 目标）：内存操作数写作 `word [sym]`，
     * 没有 `ptr` 关键字，也不做 rip 相对寻址。 */
    if (target == CODEGEN_NASM16) {
        if (sz)
            snprintf(out, cap, "%s [%s]", sz, op->text);
        else
            snprintf(out, cap, "[%s]", op->text);
        return;
    }

    /* Tatum 原生语法（Linux ELF64 / macOS Mach-O）：宽度限定不带 `ptr`，
     * 符号内存操作数明显式 `rel`（等价于 Tatum 默认的 RIP-relative）。 */
    if (is_tatum_target(target)) {
        char mapped[IA_OP_MAX + 32];
        map_tatum_symbols(op->text, target, mapped, sizeof(mapped));
        const char *rel = op->mem_symbol ? "rel " : "";
        if (sz)
            snprintf(out, cap, "%s [%s%s]", sz, rel, mapped);
        else
            snprintf(out, cap, "[%s%s]", rel, mapped);
        return;
    }

    if (sz)
        snprintf(out, cap, "%s ptr [%s]", sz, op->text);
    else
        snprintf(out, cap, "[%s]", op->text);
}

/* ============================================================
 * 语句
 * ============================================================ */

/* 取标签 `name:`：返回 1 = 取到，0 = 不是标签，-1 = 标签过长 */
static int take_label(char **ps, char *label, size_t cap) {
    char *s = *ps;
    if (!ident_start(s[0]))
        return 0;
    char *q = s + 1;
    while (ident_char(*q))
        q++;
    if (*q != ':')
        return 0;
    size_t n = (size_t)(q - s);
    if (n + 1 > cap)
        return -1;
    memcpy(label, s, n);
    label[n] = '\0';
    *ps = q + 1;
    return 1;
}

static int check_mnemonic(AsmCtx *c, const char *mn, int rel_line) {
    if (mn[0] == '\0') {
        asm_error(c, rel_line, "missing mnemonic");
        return -1;
    }
    if (mn[0] == '.') {
        asm_error(c, rel_line, "directive '%s' is not allowed in inline asm", mn);
        return -1;
    }
    if (ieq(mn, "ptr")) {
        asm_error(c, rel_line,
                  "'ptr' is not part of the inline asm syntax; write the size prefix before the operand (e.g. dword [sym])");
        return -1;
    }
    if (mn[0] == '%') {
        asm_error(c, rel_line,
                  "'%%' register syntax is not allowed; write 'rax' instead of '%s'", mn);
        return -1;
    }
    for (const char *q = mn; *q; q++) {
        if (!ident_char(*q)) {
            if ((unsigned char)*q >= 0x80)
                asm_error(c, rel_line,
                          "invalid mnemonic '%s'; ';' separates statements and comments start with '//'", mn);
            else
                asm_error(c, rel_line, "invalid mnemonic '%s'", mn);
            return -1;
        }
    }
    if (in_list(mn, k_directives)) {
        asm_error(c, rel_line, "directive '%s' is not allowed in inline asm", mn);
        return -1;
    }
    return 0;
}

static void parse_statement(AsmCtx *c, char *stmt, int rel_line) {
    char *s = trim(stmt);
    if (*s == '\0')
        return;

    if (s[0] == '#') {
        asm_error(c, rel_line, "preprocessor directives are not allowed in inline asm");
        return;
    }

    char label[128];
    int rc = take_label(&s, label, sizeof(label));
    if (rc < 0) {
        asm_error(c, rel_line, "label name too long");
        return;
    }
    if (rc > 0) {
        buf_appendf(c->cb, "%s:\n", label);
        s = trim(s);
        if (*s == '\0')
            return;
    }
    /* 冒号不再在这里一刀切拒绝：段超越（`[es:di]`）与远立即数
     * （`call 0C000h:0003h`）都是合法形态，由操作数解析器按目标判定。 */

    /* 助记符（可带 lock/rep 前缀） */
    char prefix[16];
    prefix[0] = '\0';
    char mn[64];
    char *p = s;
    for (;;) {
        while (*p == ' ' || *p == '\t')
            p++;
        size_t n = 0;
        while (*p && *p != ' ' && *p != '\t') {
            if (n + 1 >= sizeof(mn)) {
                asm_error(c, rel_line, "mnemonic too long");
                return;
            }
            mn[n++] = *p++;
        }
        mn[n] = '\0';
        if (check_mnemonic(c, mn, rel_line) != 0)
            return;
        if (in_list(mn, k_prefixes) && prefix[0] == '\0') {
            snprintf(prefix, sizeof(prefix), "%s", mn);
            if (*p == '\0') {
                asm_error(c, rel_line, "missing instruction after '%s'", mn);
                return;
            }
            continue;
        }
        break;
    }

    /* 操作数：按顶层逗号切分 */
    AsmOperand ops[4];
    int op_count = 0;
    char rest[IA_STMT_MAX];
    snprintf(rest, sizeof(rest), "%s", p);
    char *q = rest;
    for (;;) {
        char *end = q;
        int depth = 0;
        while (*end) {
            if (*end == '[') depth++;
            else if (*end == ']') depth--;
            else if (*end == ',' && depth == 0) break;
            end++;
        }
        int last = (*end == '\0');
        char saved = *end;
        *end = '\0';
        if (*trim(q) != '\0' || !last) {
            if (op_count >= 4) {
                asm_error(c, rel_line, "too many operands");
                return;
            }
            if (parse_operand(c, q, &ops[op_count], rel_line) != 0)
                return;
            op_count++;
        }
        if (last)
            break;
        *end = saved;
        q = end + 1;
    }

    /* 宽度推断：显式前缀优先，其次取寄存器；两者都没有则报歧义 */
    int has_reg_operand = 0;
    for (int i = 0; i < op_count; i++)
        if (ops[i].kind == OP_REG)
            has_reg_operand = 1;
    for (int i = 0; i < op_count; i++) {
        if (ops[i].kind == OP_MEM && ops[i].size == 0 && !has_reg_operand) {
            asm_error(c, rel_line,
                      "operand size is ambiguous; add byte|word|dword|qword");
            return;
        }
    }

    /* 渲染 */
    char mn_lower[64];
    lower_copy(mn_lower, mn, sizeof(mn_lower));

    /* Tatum 目标上 `mem_sym + imm` 形式的指令：Tatum 的 Mach-O 目标文件写入器
     * 未把重定位 addend 回写到节字节（`src/lang_obj_macho.c` 只写 reloc 表，
     * 链接器按节内字段算 addend），`[rel sym]` 后跟立即数时目标会偏移 tail 字节
     * （`add dword [sym], 1` 实测写到 `sym + 1`）。matum 侧先把符号地址装进
     * 临时寄存器再以 `[r11]` 访问，避开带尾随立即数的 RIP 相对重定位；push/pop
     * 与 lea 均不改写标志位，r11 前后恢复。已按红线 11 向 tatum 提交交接单，
     * 对方修复后应移除此规避。 */
    if (is_tatum_target(c->target) && op_count == 2 && ops[0].kind == OP_MEM &&
        ops[0].mem_symbol && ops[1].kind == OP_IMM) {
        char mapped[IA_OP_MAX + 32];
        map_tatum_symbols(ops[0].text, c->target, mapped, sizeof(mapped));
        buf_append(c->cb, "    push r11\n");
        buf_appendf(c->cb, "    lea r11, [rel %s]\n", mapped);
        buf_append(c->cb, "    ");
        if (prefix[0]) {
            buf_append(c->cb, prefix);
            buf_append(c->cb, " ");
        }
        buf_append(c->cb, mn_lower);
        char memreg[IA_OP_MAX + 32];
        const char *msz = size_name(ops[0].size);
        if (msz)
            snprintf(memreg, sizeof(memreg), "%s [r11]", msz);
        else
            snprintf(memreg, sizeof(memreg), "[r11]");
        char imm[IA_OP_MAX + 32];
        format_operand(&ops[1], c->target, imm, sizeof(imm));
        buf_appendf(c->cb, " %s, %s\n", memreg, imm);
        buf_append(c->cb, "    pop r11\n");
        return;
    }

    buf_append(c->cb, "    ");
    if (prefix[0]) {
        buf_append(c->cb, prefix);
        buf_append(c->cb, " ");
    }
    buf_append(c->cb, mn_lower);
    for (int i = 0; i < op_count; i++) {
        char text[IA_OP_MAX + 32];
        /* Tatum 的 lea 要求第二操作数是内存操作数：源写法 `lea reg, sym` 渲染为
         * `lea reg, [rel sym]`（MASM/NASM 仍保留裸符号）。 */
        if (i == 1 && strcmp(mn_lower, "lea") == 0 && ops[i].kind == OP_SYM &&
            is_tatum_target(c->target)) {
            char sym[IA_OP_MAX + 32];
            map_tatum_symbols(ops[i].text, c->target, sym, sizeof(sym));
            snprintf(text, sizeof(text), "[rel %s]", sym);
        } else {
            format_operand(&ops[i], c->target, text, sizeof(text));
        }
        buf_append(c->cb, i == 0 ? " " : ", ");
        buf_append(c->cb, text);
    }
    buf_append(c->cb, "\n");
}

/* ============================================================
 * 入口
 * ============================================================ */

int inline_asm_render(CodeBuf *cb, const char *text, int first_line,
                      const char *path, CodegenTarget target) {
    AsmCtx c;
    memset(&c, 0, sizeof(c));
    c.path = path;
    c.cb = cb;
    c.target = target;
    c.first_line = first_line > 0 ? first_line : 0;
    c.p = text ? text : "";
    c.end = c.p + strlen(c.p);

    while (!c.failed) {
        if (!skip_filler(&c))
            break;
        int rel_line = c.line;
        char stmt[IA_STMT_MAX];
        if (collect_statement(&c, stmt, sizeof(stmt), rel_line) != 0)
            break;
        parse_statement(&c, stmt, rel_line);
    }
    return c.failed ? -1 : 0;
}
