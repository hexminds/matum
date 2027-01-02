/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "parser.h"
#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Parser *parser_new(Token **tokens, int count, const char *path) {
    Parser *p = (Parser *)malloc(sizeof(Parser));
    p->tokens = tokens;
    p->path = path;
    p->pos = 0;
    p->count = count;
    p->had_error = 0;
    p->import_alias_count = 0;
    for (int i = 0; i < PARSER_MAX_IMPORT_ALIASES; i++)
        p->import_aliases[i] = NULL;
    p->type_param_count = 0;
    for (int i = 0; i < PARSER_MAX_TYPE_PARAMS; i++)
        p->type_param_names[i] = NULL;
    p->trait_name_count = 0;
    for (int i = 0; i < PARSER_MAX_TRAITS; i++)
        p->trait_names[i] = NULL;
    return p;
}

void parser_free(Parser *p) {
    if (!p)
        return;
    for (int i = 0; i < p->import_alias_count; i++)
        free(p->import_aliases[i]);
    for (int i = 0; i < p->type_param_count; i++)
        free(p->type_param_names[i]);
    for (int i = 0; i < p->trait_name_count; i++)
        free(p->trait_names[i]);
    free(p);
}

/* ---- 辅助函数 ---- */

static Token *current(Parser *p) { return p->tokens[p->pos]; }

static Token *peek_token(Parser *p) {
    if (p->pos + 1 < p->count)
        return p->tokens[p->pos + 1];
    return p->tokens[p->count - 1];
}

static Token *peek_token_at(Parser *p, int offset) {
    int index = p->pos + offset;
    if (index >= p->count)
        index = p->count - 1;
    return p->tokens[index];
}

/* 从 offset 起（offset=0 为当前 token）是否是一个函数声明/定义的起始序列：
 *   function | unsafe function | extern ["<abi>"] [unsafe] function
 * 供属性目标校验（#[section]/#[export_name]/#[naked] 等）与可见性分支识别
 * `extern "<abi>"` 函数（ADR-0053 S2）。 */
static int token_starts_function_at(Parser *p, int offset) {
    int pos = p->pos + offset;
    if (pos >= p->count)
        return 0;
    TokenType t = p->tokens[pos]->type;
    if (t == TOK_FUNCTION)
        return 1;
    if (t == TOK_UNSAFE)
        return pos + 1 < p->count && p->tokens[pos + 1]->type == TOK_FUNCTION;
    if (t == TOK_EXTERN) {
        pos++;
        if (pos < p->count && p->tokens[pos]->type == TOK_STRING)
            pos++;
        if (pos < p->count && p->tokens[pos]->type == TOK_UNSAFE)
            pos++;
        return pos < p->count && p->tokens[pos]->type == TOK_FUNCTION;
    }
    return 0;
}

/* `extern "<abi>" ...` 形态（区别于裸 extern 与 extern let）。 */
static int token_starts_tagged_extern_at(Parser *p, int offset) {
    int pos = p->pos + offset;
    if (pos + 1 >= p->count)
        return 0;
    if (p->tokens[pos]->type != TOK_EXTERN || p->tokens[pos + 1]->type != TOK_STRING)
        return 0;
    return token_starts_function_at(p, offset);
}

/* 给刚创建的节点打上源码行号。0 表示未知，诊断时省略行号而不是猜一个。 */
static ASTNode *at_line(ASTNode *node, int line) {
    if (node)
        node->line = line;
    return node;
}

/* 默认导入别名：取文件名，去掉 .mtm，其余非字母数字下划线字符替换为 '_'。
 * module.c 使用同一规则解析默认别名。 */
static char *default_import_alias(const char *path) {
    const char *base = path;
    for (const char *q = path; *q; q++) {
        if (*q == '/' || *q == '\\')
            base = q + 1;
    }
    size_t length = strlen(base);
    if (length > 4 && strcmp(base + length - 4, ".mtm") == 0)
        length -= 4;

    char *alias = (char *)malloc(length + 3);
    if (!alias)
        return NULL;
    size_t out = 0;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)base[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')
            alias[out++] = (char)c;
        else
            alias[out++] = '_';
    }
    alias[out] = '\0';
    if (out == 0 || (alias[0] >= '0' && alias[0] <= '9')) {
        char *fixed = (char *)malloc(out + 3);
        if (fixed)
            snprintf(fixed, out + 3, "m_%s", alias);
        free(alias);
        return fixed;
    }
    return alias;
}

static int parser_is_import_alias(const Parser *p, const char *name) {
    for (int i = 0; i < p->import_alias_count; i++) {
        if (strcmp(p->import_aliases[i], name) == 0)
            return 1;
    }
    return 0;
}

static void parser_record_import_alias(Parser *p, char *alias) {
    if (!alias)
        return;
    if (p->import_alias_count < PARSER_MAX_IMPORT_ALIASES)
        p->import_aliases[p->import_alias_count++] = alias;
    else
        free(alias);
}

/* 在当前类型参数作用域内按名字查找类型参数下标（ADR-0028），未找到返回 -1。 */
static int parser_type_param_index(Parser *p, const char *name) {
    for (int i = 0; i < p->type_param_count; i++) {
        if (strcmp(p->type_param_names[i], name) == 0)
            return i;
    }
    return -1;
}

static void parser_push_type_param(Parser *p, const char *name) {
    if (p->type_param_count >= PARSER_MAX_TYPE_PARAMS)
        return;
    p->type_param_names[p->type_param_count++] = strdup(name);
}

/* 弹出并释放自 saved_count 之后压入的类型参数（模板体解析结束后恢复外层作用域）。 */
static void parser_pop_type_params(Parser *p, int saved_count) {
    while (p->type_param_count > saved_count) {
        p->type_param_count--;
        free(p->type_param_names[p->type_param_count]);
        p->type_param_names[p->type_param_count] = NULL;
    }
}

static char *join_qualified_name(const char *left, const char *right) {
    size_t size = strlen(left) + strlen(right) + 2;
    char *name = (char *)malloc(size);
    if (name)
        snprintf(name, size, "%s.%s", left, right);
    return name;
}

/* TC-0025 (ADR-0017 D3): 兼容期旧 `a.value` 别名限定写法的迁移提示。
 * TC-0028 兼容退出：升为 error（设 had_error、退出码非 0），文案沿用冻结措辞，
 * 仅前缀 warning: → error:。TC-0027/0028 的断言逐字引用本格式。 */
static void error_alias_dot(Parser *p, const char *left, const char *right, int line) {
    fprintf(stderr,
            "%s:%d: error: '%s.%s' uses deprecated '.' for module alias; "
            "use '%s::%s' instead (ADR-0017)\n",
            p->path ? p->path : "", line > 0 ? line : 0, left, right, left, right);
    p->had_error = 1;
}

static void error_enum_dot(Parser *p, const char *left, const char *right, int line) {
    fprintf(stderr,
            "%s:%d: error: '%s.%s' uses deprecated '.' for enum variant; "
            "use '%s::%s' instead (ADR-0017)\n",
            p->path ? p->path : "", line > 0 ? line : 0, left, right, left, right);
    p->had_error = 1;
}

/* TC-0025: :: 的左侧必须是静态名字（枚举名 / 导入别名 / 已归一化的跨模块名）。
 * 值/实例（局部变量、字段访问链）只允许用 '.' 做成员访问。 */
static int is_static_qualifier(const Parser *p, const ASTNode *n) {
    if (!n || n->type != AST_IDENT)
        return 0;
    if (n->value && !strchr(n->value, '.'))
        return 1;
    if (enum_registry_lookup(n->value))
        return 1;
    if (parser_is_import_alias(p, n->value))
        return 1;
    if (strchr(n->value, '.'))
        return 1;
    return 0;
}

static Token *advance(Parser *p) {
    Token *tok = current(p);
    if (p->pos < p->count - 1)
        p->pos++;
    return tok;
}

/* ---- ADR-0056 / FR-37: #[cfg] conditional compilation ---- */

static CfgTargetInfo g_cfg_target = {CFG_OS_WINDOWS, CFG_ARCH_X86_64, 0, TARGET_FEAT_SSE2};

void parser_set_cfg_target(CfgTargetInfo info) { g_cfg_target = info; }

static Token *cfg_tok_at(Parser *p, int idx) {
    if (idx < 0)
        idx = 0;
    if (idx >= p->count)
        idx = p->count - 1;
    return p->tokens[idx];
}

static void cfg_step(Parser *p) {
    if (p->pos < p->count - 1)
        p->pos++;
}

static void cfg_set_err(Parser *p, int line, const char *msg) {
    diag_error(p->path, line, 0, "%s", msg);
    p->had_error = 1;
}

static void cfg_skip_to_rbracket(Parser *p) {
    int sq = 0;
    while (current(p)->type != TOK_EOF) {
        TokenType t = current(p)->type;
        if (t == TOK_LBRACKET)
            sq++;
        else if (t == TOK_RBRACKET) {
            if (sq == 0) {
                cfg_step(p);
                return;
            }
            sq--;
        }
        cfg_step(p);
    }
}

static int cfg_key_value_ok(const char *key, const char *val, int *out_id) {
    if (strcmp(key, "target_os") == 0) {
        if (strcmp(val, "windows") == 0) {
            *out_id = CFG_OS_WINDOWS;
            return 1;
        }
        if (strcmp(val, "linux") == 0) {
            *out_id = CFG_OS_LINUX;
            return 1;
        }
        if (strcmp(val, "darwin") == 0) {
            *out_id = CFG_OS_DARWIN;
            return 1;
        }
        if (strcmp(val, "uefi") == 0) {
            *out_id = CFG_OS_UEFI;
            return 1;
        }
        if (strcmp(val, "none") == 0) {
            *out_id = CFG_OS_NONE;
            return 1;
        }
        return 0;
    }
    if (strcmp(key, "target_arch") == 0) {
        if (strcmp(val, "x86_64") == 0) {
            *out_id = CFG_ARCH_X86_64;
            return 1;
        }
        if (strcmp(val, "x86") == 0) {
            *out_id = CFG_ARCH_X86;
            return 1;
        }
        return 0;
    }
    if (strcmp(key, "target_feature") == 0) {
        if (strcmp(val, "sse2") == 0) {
            *out_id = TARGET_FEAT_SSE2;
            return 1;
        }
        if (strcmp(val, "sse4.2") == 0) {
            *out_id = TARGET_FEAT_SSE4_2;
            return 1;
        }
        if (strcmp(val, "popcnt") == 0) {
            *out_id = TARGET_FEAT_POPCNT;
            return 1;
        }
        if (strcmp(val, "bmi1") == 0) {
            *out_id = TARGET_FEAT_BMI1;
            return 1;
        }
        if (strcmp(val, "bmi2") == 0) {
            *out_id = TARGET_FEAT_BMI2;
            return 1;
        }
        if (strcmp(val, "lzcnt") == 0) {
            *out_id = TARGET_FEAT_LZCNT;
            return 1;
        }
        if (strcmp(val, "avx") == 0) {
            *out_id = TARGET_FEAT_AVX;
            return 1;
        }
        if (strcmp(val, "avx2") == 0) {
            *out_id = TARGET_FEAT_AVX2;
            return 1;
        }
        if (strcmp(val, "fma") == 0) {
            *out_id = TARGET_FEAT_FMA;
            return 1;
        }
        return 0;
    }
    return 0;
}

static int eval_cfg_predicate(Parser *p, int depth) {
    if (depth > 64) {
        cfg_set_err(p, current(p)->line, "invalid cfg predicate operator arguments");
        return -1;
    }
    if (current(p)->type != TOK_IDENT) {
        cfg_set_err(p, current(p)->line, "invalid cfg predicate operator arguments");
        return -1;
    }
    Token *tok = advance(p);
    char name[64];
    size_t nl = strlen(tok->literal);
    if (nl >= sizeof(name))
        nl = sizeof(name) - 1;
    memcpy(name, tok->literal, nl);
    name[nl] = '\0';
    int tline = tok->line;

    if (strcmp(name, "target_os") == 0 || strcmp(name, "target_arch") == 0 ||
        strcmp(name, "target_feature") == 0) {
        if (current(p)->type != TOK_ASSIGN) {
            cfg_set_err(p, tline, "cfg key predicate expects a string value");
            return -1;
        }
        advance(p); /* = */
        if (current(p)->type != TOK_STRING) {
            cfg_set_err(p, tline, "cfg key predicate expects a string value");
            return -1;
        }
        Token *stok = advance(p);
        int target_id = 0;
        if (!cfg_key_value_ok(name, stok->literal, &target_id)) {
            diag_error(p->path, tline, 0, "invalid value '%s' for cfg predicate '%s'",
                       stok->literal, name);
            p->had_error = 1;
            return -1;
        }
        if (strcmp(name, "target_feature") == 0)
            return (g_cfg_target.target_features & target_id) != 0 ? 1 : 0;
        return target_id ==
                       (strcmp(name, "target_os") == 0 ? g_cfg_target.os_id : g_cfg_target.arch_id)
                   ? 1
                   : 0;
    }

    if (strcmp(name, "freestanding") == 0) {
        return g_cfg_target.freestanding ? 1 : 0;
    }

    if (strcmp(name, "all") == 0 || strcmp(name, "any") == 0 || strcmp(name, "not") == 0) {
        if (current(p)->type != TOK_LPAREN) {
            cfg_set_err(p, tline, "invalid cfg predicate operator arguments");
            return -1;
        }
        advance(p); /* ( */
        if (strcmp(name, "not") == 0) {
            int r = eval_cfg_predicate(p, depth + 1);
            if (r < 0)
                return -1;
            if (current(p)->type != TOK_RPAREN) {
                cfg_set_err(p, tline, "invalid cfg predicate operator arguments");
                return -1;
            }
            advance(p); /* ) */
            return r ? 0 : 1;
        }
        int is_all = (strcmp(name, "all") == 0);
        int acc = eval_cfg_predicate(p, depth + 1);
        if (acc < 0)
            return -1;
        while (current(p)->type == TOK_COMMA) {
            advance(p); /* , */
            int r = eval_cfg_predicate(p, depth + 1);
            if (r < 0)
                return -1;
            acc = is_all ? (acc & r) : (acc | r);
        }
        if (current(p)->type != TOK_RPAREN) {
            cfg_set_err(p, tline, "invalid cfg predicate operator arguments");
            return -1;
        }
        advance(p); /* ) */
        return acc;
    }

    diag_error(p->path, tline, 0, "unknown cfg predicate '%s'", name);
    p->had_error = 1;
    return -1;
}

/* Parse (predicate) ] starting just after the `cfg` ident. Returns 0/1, or -1 on error. */
static int parse_cfg_attr_body(Parser *p, int cfg_line) {
    if (current(p)->type != TOK_LPAREN) {
        cfg_set_err(p, cfg_line, "cfg attribute requires a predicate in parentheses");
        cfg_skip_to_rbracket(p);
        return -1;
    }
    advance(p); /* ( */
    int r = eval_cfg_predicate(p, 0);
    if (r < 0) {
        if (current(p)->type != TOK_EOF)
            cfg_skip_to_rbracket(p);
        return -1;
    }
    if (current(p)->type == TOK_COMMA) {
        cfg_set_err(p, cfg_line,
                    "top-level cfg predicate cannot be a comma list; use all(...) or any(...)");
        cfg_skip_to_rbracket(p);
        return -1;
    }
    if (current(p)->type != TOK_RPAREN) {
        cfg_set_err(p, cfg_line, "invalid cfg predicate operator arguments");
        cfg_skip_to_rbracket(p);
        return -1;
    }
    advance(p); /* ) */
    if (current(p)->type != TOK_RBRACKET) {
        cfg_set_err(p, cfg_line, "invalid cfg predicate operator arguments");
        cfg_skip_to_rbracket(p);
        return -1;
    }
    advance(p); /* ] */
    return r;
}

static int cfg_is_mod_tok(TokenType t) {
    return t == TOK_EXPORT || t == TOK_PUBLIC || t == TOK_PACKAGE || t == TOK_PRIVATE ||
           t == TOK_UNSAFE || t == TOK_CONST || t == TOK_EXTERN || t == TOK_COMPTIME;
}

static int cfg_first_item_tok_idx(Parser *p, int idx) {
    while (cfg_is_mod_tok(cfg_tok_at(p, idx)->type)) {
        int was_ext = (cfg_tok_at(p, idx)->type == TOK_EXTERN);
        idx++;
        if (was_ext && cfg_tok_at(p, idx)->type == TOK_STRING)
            idx++;
    }
    return idx;
}

/* 1 = brace-body item kind, 2 = semicolon-terminated item kind, 0 = not a whitelist start */
static int cfg_classify_item_start(Parser *p, int idx) {
    int k = cfg_first_item_tok_idx(p, idx);
    TokenType t = cfg_tok_at(p, k)->type;
    if (t == TOK_FUNCTION || t == TOK_STRUCT || t == TOK_UNION || t == TOK_CLASS || t == TOK_ENUM ||
        t == TOK_TRAIT)
        return 1;
    if (t == TOK_TYPE || t == TOK_LET || t == TOK_IMPORT)
        return 2;
    if (t == TOK_IDENT && strcmp(cfg_tok_at(p, k)->literal, "use") == 0)
        return 2;
    return 0;
}

/* Skip tokens of one cfg-excluded top-level item starting at p->pos. Returns 1 ok, -1 error. */
static int skip_cfg_excluded_item(Parser *p, int kind, int cfg_line) {
    int k = cfg_first_item_tok_idx(p, p->pos);
    p->pos = k;
    int par = 0, sq = 0, br = 0, seen_brace = 0;
    if (kind == 1) {
        while (current(p)->type != TOK_EOF) {
            TokenType t = current(p)->type;
            if (t == TOK_LPAREN)
                par++;
            else if (t == TOK_RPAREN) {
                if (par == 0) {
                    cfg_set_err(p, cfg_line, "unexpected closing bracket in cfg-excluded item");
                    return -1;
                }
                par--;
            } else if (t == TOK_LBRACKET)
                sq++;
            else if (t == TOK_RBRACKET) {
                if (sq == 0) {
                    cfg_set_err(p, cfg_line, "unexpected closing bracket in cfg-excluded item");
                    return -1;
                }
                sq--;
            } else if (t == TOK_LBRACE) {
                br++;
                seen_brace = 1;
            } else if (t == TOK_RBRACE) {
                if (br == 0) {
                    cfg_set_err(p, cfg_line, "unexpected closing bracket in cfg-excluded item");
                    return -1;
                }
                br--;
                if (br == 0 && seen_brace) {
                    cfg_step(p);
                    return 1;
                }
            } else if (t == TOK_SEMICOLON && !seen_brace && br == 0 && par == 0 && sq == 0) {
                cfg_step(p);
                return 1;
            }
            cfg_step(p);
        }
        cfg_set_err(p, cfg_line, "unclosed cfg-excluded item");
        return -1;
    }
    while (current(p)->type != TOK_EOF) {
        TokenType t = current(p)->type;
        if (t == TOK_LPAREN)
            par++;
        else if (t == TOK_RPAREN) {
            if (par == 0) {
                cfg_set_err(p, cfg_line, "unexpected closing bracket in cfg-excluded item");
                return -1;
            }
            par--;
        } else if (t == TOK_LBRACKET)
            sq++;
        else if (t == TOK_RBRACKET) {
            if (sq == 0) {
                cfg_set_err(p, cfg_line, "unexpected closing bracket in cfg-excluded item");
                return -1;
            }
            sq--;
        } else if (t == TOK_LBRACE)
            br++;
        else if (t == TOK_RBRACE) {
            if (br == 0) {
                cfg_set_err(p, cfg_line, "unexpected closing bracket in cfg-excluded item");
                return -1;
            }
            br--;
        } else if (t == TOK_SEMICOLON && par == 0 && sq == 0 && br == 0) {
            cfg_step(p);
            return 1;
        }
        cfg_step(p);
    }
    cfg_set_err(p, cfg_line, "unclosed cfg-excluded item");
    return -1;
}

/* Pre-scan a consecutive run of top-level #[...] attributes when the current
 * token starts a `#[cfg...]` attribute. Returns:
 *  0 = current attribute is not cfg (normal per-attribute loop handles it),
 *  1 = active cfg attribute consumed (caller continues),
 *  2 = inactive cfg: remaining attrs and the following item skipped
 *      (caller clears pending attribute state and continues),
 * -1 = error (p->had_error set).
 */
static int handle_top_cfg_block(Parser *p) {
    if (cfg_tok_at(p, p->pos)->type != TOK_HASH ||
        cfg_tok_at(p, p->pos + 1)->type != TOK_LBRACKET ||
        cfg_tok_at(p, p->pos + 2)->type != TOK_IDENT ||
        strcmp(cfg_tok_at(p, p->pos + 2)->literal, "cfg") != 0)
        return 0;
    int start = p->pos;
    int sp_h[128], sp_e[128];
    int n_sp = 0;
    int pos = start;
    while (pos < p->count && cfg_tok_at(p, pos)->type == TOK_HASH) {
        if (pos + 1 >= p->count || cfg_tok_at(p, pos + 1)->type != TOK_LBRACKET)
            break;
        int k = pos + 2, sq = 1;
        while (k < p->count && sq > 0) {
            TokenType t = cfg_tok_at(p, k)->type;
            if (t == TOK_LBRACKET)
                sq++;
            else if (t == TOK_RBRACKET)
                sq--;
            k++;
        }
        if (sq != 0)
            break; /* unclosed attribute bracket: let normal loop report */
        if (n_sp >= 128)
            break;
        sp_h[n_sp] = pos;
        sp_e[n_sp] = k - 1;
        n_sp++;
        pos = k;
    }
    if (n_sp == 0)
        return 0;

    int cfg_idx[128], n_cfg = 0;
    for (int i = 0; i < n_sp; i++) {
        int aidx = sp_h[i] + 2;
        if (aidx < sp_e[i] && cfg_tok_at(p, aidx)->type == TOK_IDENT &&
            strcmp(cfg_tok_at(p, aidx)->literal, "cfg") == 0) {
            cfg_idx[n_cfg++] = i;
        }
    }
    if (n_cfg == 0)
        return 0;

    int all_active = 1;
    int had_err = 0;
    int first_cfg_line = cfg_tok_at(p, sp_h[cfg_idx[0]] + 2)->line;
    int save_pos = p->pos;
    for (int j = 0; j < n_cfg; j++) {
        int si = cfg_idx[j];
        int cfg_line = cfg_tok_at(p, sp_h[si] + 2)->line;
        p->pos = sp_h[si] + 3; /* token right after `cfg` ident */
        int r = parse_cfg_attr_body(p, cfg_line);
        if (r < 0 || p->had_error) {
            had_err = 1;
            break;
        }
        if (r != 1)
            all_active = 0;
    }
    p->pos = save_pos;
    if (had_err)
        return -1;

    int scan_end = sp_e[n_sp - 1] + 1;
    int kind = cfg_classify_item_start(p, scan_end);
    if (kind == 0) {
        cfg_set_err(p, first_cfg_line,
                    "cfg attribute must precede a top-level declaration or import");
        p->pos = scan_end;
        return -1;
    }
    if (all_active) {
        /* Consume only this cfg attribute; the remaining attributes of the run
         * are validated by the normal top-level attribute loop. */
        p->pos = sp_e[0] + 1;
        return 1;
    }

    /* At least one cfg in the consecutive run is false: skip the remaining
     * attrs (without running their handlers) and the following item. */
    p->pos = scan_end;
    if (skip_cfg_excluded_item(p, kind, first_cfg_line) < 0)
        return -1;
    return 2;
}

/* Non-whitelist position check: #[cfg...] appearing where statements/fields/etc. begin. */
static int handle_misplaced_cfg(Parser *p) {
    if (cfg_tok_at(p, p->pos)->type != TOK_HASH ||
        cfg_tok_at(p, p->pos + 1)->type != TOK_LBRACKET ||
        cfg_tok_at(p, p->pos + 2)->type != TOK_IDENT ||
        strcmp(cfg_tok_at(p, p->pos + 2)->literal, "cfg") != 0)
        return 0;
    int line = cfg_tok_at(p, p->pos + 2)->line;
    cfg_set_err(p, line, "cfg attribute must precede a top-level declaration or import");
    cfg_skip_to_rbracket(p);
    return 1;
}

static Token *expect(Parser *p, TokenType type, const char *msg) {
    Token *tok = current(p);
    if (tok->type != type) {
        diag_error(p->path, tok->line, tok->col, "expected %s, got '%s' (%s)", msg, tok->literal,
                   tok_type_name(tok->type));
        p->had_error = 1;
        if (tok->type != TOK_EOF)
            advance(p);
        return tok;
    }
    return advance(p);
}

static int is_struct_keyword(Parser *p) {
    return current(p)->type == TOK_STRUCT || current(p)->type == TOK_UNION ||
           current(p)->type == TOK_CLASS;
}

static int is_struct_or_enum_keyword(Parser *p) {
    return current(p)->type == TOK_STRUCT || current(p)->type == TOK_UNION ||
           current(p)->type == TOK_CLASS || current(p)->type == TOK_ENUM;
}

/* ---- 前向声明 ---- */
static ASTNode *parse_expr(Parser *p);
static ASTNode *parse_match(Parser *p);
static ASTNode *parse_block(Parser *p);
static ASTNode *parse_stmt(Parser *p);
static ASTNode *parse_func_def(Parser *p, int is_exported);
static VarType parse_type_spec(Parser *p);
static VarType parse_type_spec(Parser *p);
static ASTNode *parse_method(Parser *p, const char *class_name);
static void parse_struct_body(Parser *p, ASTNode *decl, const char *owner_name);
static ASTNode *parse_type_decl(Parser *p);
static ASTNode *parse_trait_decl(Parser *p);
static ASTNode *parse_impl_trait(Parser *p);
static void parse_type_arg_list(Parser *p, TypeArg **args_out, int *count_out);
static void free_type_args(TypeArg **args, int count);

static ASTNode *parse_struct_decl(Parser *p) {
    Token *keyword = advance(p); /* 吞掉 struct/union/class */
    int is_class = (keyword->type == TOK_CLASS);
    int is_union = (keyword->type == TOK_UNION);
    Token *name = expect(p, TOK_IDENT, is_union ? "union name" : "struct name");

    ASTNode *decl = ast_new_struct_decl(name->literal);
    decl->is_class = is_class;
    decl->is_union = is_union;
    decl->line = keyword->line;

    /* 单继承: class Derived : Base { ... } */
    if (current(p)->type == TOK_COLON) {
        if (!is_class) {
            diag_error(p->path, keyword->line, 0, "only class supports inheritance");
            p->had_error = 1;
        }
        advance(p); /* 吞掉 : */
        Token *base = expect(p, TOK_IDENT, "base class name");
        if (base) {
            char *base_name = strdup(base->literal);
            /* 跨模块基类：alias::Base（目标态）或兼容的 alias.Base */
            if ((current(p)->type == TOK_SCOPE || current(p)->type == TOK_DOT) &&
                peek_token(p)->type == TOK_IDENT) {
                int old_dot = current(p)->type == TOK_DOT;
                advance(p);
                Token *member = expect(p, TOK_IDENT, "base class name after separator");
                if (old_dot)
                    error_alias_dot(p, base->literal, member->literal, base->line);
                char *qualified = join_qualified_name(base->literal, member->literal);
                free(base_name);
                base_name = qualified;
            }
            decl->base_name = base_name;
        }
    }

    parse_struct_body(p, decl, name->literal);
    /* 延迟到调用方应用 pending #[layout]/#[packed]/#[align]/#[must_use] 与 linear
     * 后再注册（BUG-161）。 */
    return decl;
}

/* 解析 struct/class 体（从 { 到 }），不注册 registry；owner_name 用于类内方法归属。 */
static void parse_struct_body(Parser *p, ASTNode *decl, const char *owner_name) {
    int is_class = decl->is_class;
    expect(p, TOK_LBRACE, "{");

    while (current(p)->type != TOK_RBRACE && current(p)->type != TOK_EOF) {
        if (handle_misplaced_cfg(p))
            break;
        if (current(p)->type == TOK_HASH) {
            Token *htok = advance(p);
            expect(p, TOK_LBRACKET, "[");
            Token *attr = expect(p, TOK_IDENT, "attribute name");
            int method_must_use = 0;
            if (attr && strcmp(attr->literal, "must_use") == 0) {
                if (current(p)->type == TOK_LPAREN) {
                    advance(p);
                    expect(p, TOK_STRING, "must_use reason string");
                    expect(p, TOK_RPAREN, ")");
                }
                expect(p, TOK_RBRACKET, "]");
                method_must_use = 1;
            } else {
                diag_error(p->path, attr ? attr->line : htok->line, 0, "unknown attribute '%s'",
                           attr ? attr->literal : "");
                p->had_error = 1;
                while (current(p)->type != TOK_RBRACKET && current(p)->type != TOK_EOF)
                    advance(p);
                if (current(p)->type == TOK_RBRACKET)
                    advance(p);
            }
            if (method_must_use && current(p)->type != TOK_FUNCTION &&
                current(p)->type != TOK_UNSAFE) {
                diag_error(p->path, htok->line, 0, "must_use attribute must precede a method");
                p->had_error = 1;
                continue;
            }
            if (method_must_use) {
                if (!is_class) {
                    diag_error(p->path, current(p)->line, 0, "methods are only allowed in class");
                    p->had_error = 1;
                }
                ASTNode *method = parse_method(p, owner_name);
                if (method) {
                    if (method->func_ret_type == TYPE_VOID) {
                        diag_error(p->path, method->line, 0,
                                   "must_use attribute cannot be applied to void function");
                        p->had_error = 1;
                    }
                    method->is_must_use = 1;
                    ast_struct_add_method(decl, method);
                }
                continue;
            }
            continue;
        }
        if (current(p)->type == TOK_FUNCTION || current(p)->type == TOK_UNSAFE) {
            if (!is_class) {
                diag_error(p->path, current(p)->line, 0, "methods are only allowed in class");
                p->had_error = 1;
            }
            ASTNode *method = parse_method(p, owner_name);
            if (method)
                ast_struct_add_method(decl, method);
            continue;
        }

        Token *field_name = expect(p, TOK_IDENT, "field name");
        expect(p, TOK_COLON, ":");
        VarType field_type = parse_type_spec(p);

        /* 数组字段: type[] 或 type[N]，按指向元素的指针处理（8 字节） */
        if (current(p)->type == TOK_LBRACKET) {
            advance(p); /* 吞掉 [ */
            if (current(p)->type == TOK_NUMBER)
                advance(p); /* 吞掉 N（尺寸忽略） */
            expect(p, TOK_RBRACKET, "]");
            field_type = type_make_pointer(field_type);
        }

        int has_bitfield = 0;
        int bit_width = 0;
        if (current(p)->type == TOK_COLON) {
            has_bitfield = 1;
            advance(p); /* 吞掉 : */
            ASTNode *wexpr = parse_expr(p);
            if (wexpr && wexpr->type == AST_NUMBER && wexpr->value) {
                char *endp = NULL;
                long long wv = strtoll(wexpr->value, &endp, 0);
                if (endp && *endp == '\0') {
                    bit_width = (wv > 0 && wv <= 1024) ? (int)wv : -2;
                } else {
                    bit_width = -1;
                }
            } else if (wexpr && wexpr->type == AST_UNARY && wexpr->unary_op &&
                       strcmp(wexpr->unary_op, "-") == 0 && wexpr->unary_expr &&
                       wexpr->unary_expr->type == AST_NUMBER) {
                bit_width = -2;
            } else {
                bit_width = -1;
            }
            ast_free(wexpr);
        }

        expect(p, TOK_SEMICOLON, ";");

        ast_struct_add_field(decl, field_name->literal, field_type);
        if (has_bitfield)
            ast_struct_set_last_field_bitfield(decl, bit_width);
    }

    expect(p, TOK_RBRACE, "}");
}

/* 解析圆括号类型实参列表 (T1, T2, ...)（ADR-0028），括号须已在当前位置。 */
static void parse_type_arg_list(Parser *p, TypeArg **args_out, int *count_out) {
    *args_out = NULL;
    *count_out = 0;
    expect(p, TOK_LPAREN, "(");
    int cap = 0, count = 0;
    TypeArg *args = NULL;
    if (current(p)->type != TOK_RPAREN) {
        for (;;) {
            VarType t = parse_type_spec(p);
            if (type_is_struct(t)) {
                const char *sname = type_struct_name(t);
                if (!sname)
                    sname = "";
                EnumDef *edef = enum_registry_lookup(sname);
                if (!edef) {
                    const char *dot = strchr(sname, '.');
                    if (dot) {
                        edef = enum_registry_lookup(dot + 1);
                        if (!edef) {
                            size_t plen = (size_t)(dot - sname);
                            char *prefix = malloc(plen + 1);
                            if (prefix) {
                                memcpy(prefix, sname, plen);
                                prefix[plen] = '\0';
                            }
                            if (prefix && parser_is_import_alias(p, prefix))
                                t = type_make_enum(sname);
                            free(prefix);
                        }
                    } else if (strcmp(sname, "AllocError") == 0 &&
                               parser_is_import_alias(p, "core")) {
                        t = type_make_enum(sname);
                    } else if (strcmp(sname, "StringError") == 0 &&
                               parser_is_import_alias(p, "core")) {
                        t = type_make_enum(sname);
                    }
                }
                if (edef)
                    t = type_make_enum(sname);
            }
            char *sname = NULL;
            if (type_is_param(t) || type_is_param_ptr(t)) {
                diag_error(p->path, current(p)->line, 0, "type argument must be a concrete type");
                p->had_error = 1;
                t = TYPE_VOID;
            }
            if (type_is_aggregate(t)) {
                const char *an = type_agg_name_deep(t);
                sname = an ? strdup(an) : NULL;
            }
            if (type_is_struct(t) && sname && struct_registry_lookup(sname) == NULL) {
                diag_error(p->path, current(p)->line, 0, "unknown type '%s'", sname);
                p->had_error = 1;
                free(sname);
                sname = NULL;
                t = TYPE_VOID;
            }
            if (count >= cap) {
                cap = cap ? cap * 2 : 4;
                args = (TypeArg *)realloc(args, sizeof(TypeArg) * (size_t)cap);
            }
            args[count].type = t;
            args[count].type_name = sname;
            count++;
            if (current(p)->type != TOK_COMMA)
                break;
            advance(p);
        }
    }
    expect(p, TOK_RPAREN, ")");
    *args_out = args;
    *count_out = count;
}

static void free_type_args(TypeArg **args, int count) {
    if (!args || !*args)
        return;
    for (int i = 0; i < count; i++)
        free((*args)[i].type_name);
    free(*args);
    *args = NULL;
}

/* type Name(T1,...) = <type-expr> （ADR-0028）：
 * 体为 struct { ... } 时是参数化模板；否则为普通别名（含别名实例 Other(U)）。 */
static ASTNode *parse_type_decl(Parser *p) {
    Token *kw = advance(p); /* 吞掉 type */
    Token *name = expect(p, TOK_IDENT, "type alias name");
    if (!name || name->type != TOK_IDENT)
        return NULL;

    ASTNode *decl = ast_new_type_decl(name->literal);
    decl->line = kw->line;

    int saved = p->type_param_count;
    if (current(p)->type == TOK_LPAREN) {
        advance(p); /* 吞掉 ( */
        if (current(p)->type != TOK_RPAREN) {
            for (;;) {
                Token *tp = expect(p, TOK_IDENT, "type parameter name");
                if (!tp || tp->type != TOK_IDENT)
                    break;
                if (parser_type_param_index(p, tp->literal) >= 0) {
                    diag_error(p->path, tp->line, 0, "duplicate type parameter '%s'", tp->literal);
                    p->had_error = 1;
                }
                if (decl->type_param_count < PARSER_MAX_TYPE_PARAMS) {
                    if (decl->type_param_count == 0)
                        decl->type_params =
                            (char **)malloc(sizeof(char *) * PARSER_MAX_TYPE_PARAMS);
                    decl->type_params[decl->type_param_count++] = strdup(tp->literal);
                    parser_push_type_param(p, tp->literal);
                } else {
                    diag_error(p->path, tp->line, 0, "too many type parameters");
                    p->had_error = 1;
                }
                if (current(p)->type != TOK_COMMA)
                    break;
                advance(p);
            }
        }
        expect(p, TOK_RPAREN, ")");
    }
    expect(p, TOK_ASSIGN, "=");

    if (current(p)->type == TOK_STRUCT || current(p)->type == TOK_UNION) {
        Token *skw = advance(p); /* 吞掉 struct / union */
        int is_union = (skw->type == TOK_UNION);
        Token *sname = NULL;
        if (current(p)->type == TOK_IDENT)
            sname = advance(p);
        ASTNode *body = ast_new_struct_decl(sname ? sname->literal : name->literal);
        body->is_union = is_union;
        body->line = skw->line;
        parse_struct_body(p, body, name->literal);
        decl->type_body = body;
        if (decl->type_param_count == 0) {
            /* 无参 type Alias = struct/union { ... }; 直接注册为类型并指向该结构（BUG-107） */
            struct_registry_register(body, p->path);
            decl->alias_target_type = type_make_struct(body->struct_name);
        }
    } else {
        VarType t = parse_type_spec(p);
        if (type_is_param(t) || type_is_param_ptr(t)) {
            diag_error(p->path, kw->line, 0, "type alias target cannot be a bare type parameter");
            p->had_error = 1;
            t = TYPE_VOID;
        }
        decl->alias_target_type = t;
    }

    expect(p, TOK_SEMICOLON, ";");

    parser_pop_type_params(p, saved);
    type_alias_register(decl);
    return decl;
}

/* trait Name { function m(params): R; ... }（ADR-0035）
 * 方法签名以分号结尾、无函数体；存为 AST_EXTERN_DECL 形状，参数首项在一致性检查时
 * 由具体类型替换。trait 名不是类型，不得出现在类型位置。 */
static ASTNode *parse_trait_decl(Parser *p) {
    Token *kw = advance(p); /* 吞掉 trait */
    Token *name = expect(p, TOK_IDENT, "trait name");
    if (!name || name->type != TOK_IDENT)
        return NULL;

    ASTNode *decl = ast_new_trait_decl(name->literal);
    decl->line = kw->line;

    /* ADR-0035 决策 7：重复 trait 名报 compile_error；不重复登记。 */
    int duplicate_trait = 0;
    for (int ti = 0; ti < p->trait_name_count; ti++) {
        if (strcmp(p->trait_names[ti], name->literal) == 0) {
            duplicate_trait = 1;
            break;
        }
    }
    if (duplicate_trait) {
        diag_error(p->path, name->line, 0, "duplicate trait '%s'", name->literal);
        p->had_error = 1;
    } else if (p->trait_name_count < PARSER_MAX_TRAITS) {
        p->trait_names[p->trait_name_count++] = strdup(name->literal);
    } else {
        diag_error(p->path, name->line, 0, "too many traits");
        p->had_error = 1;
    }

    /* ADR-0062: 可选父 trait 继承列表 `: Super1, Super2` */
    if (current(p)->type == TOK_COLON) {
        advance(p); /* 吞掉 : */
        do {
            Token *sname = expect(p, TOK_IDENT, "supertrait name");
            if (!sname || sname->type != TOK_IDENT)
                break;
            decl->trait_supers = (char **)realloc(decl->trait_supers,
                                                  sizeof(char *) * (decl->trait_super_count + 1));
            decl->trait_supers[decl->trait_super_count++] = strdup(sname->literal);
        } while (current(p)->type == TOK_COMMA && advance(p));
    }

    expect(p, TOK_LBRACE, "{");
    while (current(p)->type != TOK_RBRACE && current(p)->type != TOK_EOF) {
        if (handle_misplaced_cfg(p))
            break;
        if (current(p)->type != TOK_FUNCTION) {
            diag_error(p->path, current(p)->line, 0, "trait body only accepts function signatures");
            p->had_error = 1;
            advance(p);
            continue;
        }
        Token *fnkw = advance(p); /* 吞掉 function */
        Token *mname = expect(p, TOK_IDENT, "trait method name");
        if (!mname || mname->type != TOK_IDENT)
            break;

        /* ADR-0077 / CM-15: 解析可选泛型参数列表 [T, ...] 以供对象安全校验 */
        char **m_type_params = NULL;
        int m_type_param_count = 0;
        int saved_tp_count = p->type_param_count;
        if (current(p)->type == TOK_LBRACKET) {
            advance(p); /* 吞掉 [ */
            if (current(p)->type != TOK_RBRACKET) {
                do {
                    Token *tp = expect(p, TOK_IDENT, "type parameter name");
                    if (!tp || tp->type != TOK_IDENT)
                        break;
                    if (m_type_param_count == 0) {
                        m_type_params = (char **)malloc(sizeof(char *) * PARSER_MAX_TYPE_PARAMS);
                    }
                    if (m_type_param_count < PARSER_MAX_TYPE_PARAMS) {
                        m_type_params[m_type_param_count++] = strdup(tp->literal);
                    }
                    if (p->type_param_count < PARSER_MAX_TYPE_PARAMS) {
                        p->type_param_names[p->type_param_count++] = strdup(tp->literal);
                    }
                    if (current(p)->type == TOK_COLON) {
                        advance(p); /* skip optional bound */
                        expect(p, TOK_IDENT, "trait bound");
                        if ((current(p)->type == TOK_SCOPE || current(p)->type == TOK_DOT) &&
                            peek_token(p)->type == TOK_IDENT) {
                            advance(p);
                            advance(p);
                        }
                    }
                } while (current(p)->type == TOK_COMMA && advance(p));
            }
            expect(p, TOK_RBRACKET, "]");
        }

        expect(p, TOK_LPAREN, "(");
        ASTNode **params = NULL;
        VarType *param_types = NULL;
        int *is_array_param = NULL;
        int param_count = 0, param_cap = 0;
        if (current(p)->type == TOK_IDENT) {
            param_cap = 4;
            params = (ASTNode **)malloc(sizeof(ASTNode *) * param_cap);
            param_types = (VarType *)malloc(sizeof(VarType) * param_cap);
            is_array_param = (int *)malloc(sizeof(int) * param_cap);
            do {
                Token *pname = expect(p, TOK_IDENT, "parameter name");
                expect(p, TOK_COLON, ":");
                VarType pt = parse_type_spec(p);
                if (param_count >= param_cap) {
                    param_cap *= 2;
                    params = (ASTNode **)realloc(params, sizeof(ASTNode *) * param_cap);
                    param_types = (VarType *)realloc(param_types, sizeof(VarType) * param_cap);
                    is_array_param = (int *)realloc(is_array_param, sizeof(int) * param_cap);
                }
                params[param_count] = at_line(ast_new_ident(pname->literal), pname->line);
                param_types[param_count] = pt;
                is_array_param[param_count] = 0;
                param_count++;
            } while (current(p)->type == TOK_COMMA && advance(p));
        }
        expect(p, TOK_RPAREN, ")");
        expect(p, TOK_COLON, ":");
        VarType rt = parse_type_spec(p);

        ASTNode *sig = ast_new_extern_decl(rt, mname->literal, params, param_types, param_count,
                                           is_array_param, 0);
        sig->line = fnkw->line;
        sig->func_type_params = m_type_params;
        sig->func_type_param_count = m_type_param_count;
        while (p->type_param_count > saved_tp_count) {
            p->type_param_count--;
            free(p->type_param_names[p->type_param_count]);
            p->type_param_names[p->type_param_count] = NULL;
        }
        if (current(p)->type == TOK_LBRACE) {
            diag_error(p->path, current(p)->line, 0, "trait method cannot have a body");
            p->had_error = 1;
            /* 跳过函数体，尽量继续解析其余签名 */
            int depth = 0;
            do {
                if (current(p)->type == TOK_LBRACE)
                    depth++;
                else if (current(p)->type == TOK_RBRACE)
                    depth--;
                if (current(p)->type == TOK_EOF)
                    break;
                advance(p);
            } while (depth > 0);
        } else {
            expect(p, TOK_SEMICOLON, ";");
        }

        decl->trait_methods = (ASTNode **)realloc(
            decl->trait_methods, sizeof(ASTNode *) * (decl->trait_method_count + 1));
        decl->trait_methods[decl->trait_method_count++] = sig;
    }
    expect(p, TOK_RBRACE, "}");
    return decl;
}

/* impl Trait for Type;（ADR-0062）：上下文关键字 impl 与 for */
static ASTNode *parse_impl_trait(Parser *p) {
    Token *kw = advance(p); /* 吞掉 impl */
    Token *tname = expect(p, TOK_IDENT, "trait name");
    if (!tname || tname->type != TOK_IDENT)
        return NULL;
    if (current(p)->type != TOK_IDENT || strcmp(current(p)->literal, "for") != 0) {
        diag_error(p->path, current(p)->line, 0, "expected 'for' after trait name in impl");
        p->had_error = 1;
        return NULL;
    }
    advance(p); /* 吞掉 for */
    Token *target = expect(p, TOK_IDENT, "target type name");
    if (!target || target->type != TOK_IDENT)
        return NULL;
    expect(p, TOK_SEMICOLON, ";");
    ASTNode *node = ast_new_impl_trait(tname->literal, target->literal);
    node->line = kw->line;
    return node;
}

static void skip_struct_decl(Parser *p) {
    advance(p);
    expect(p, TOK_IDENT, "struct name");
    expect(p, TOK_LBRACE, "{");
    int depth = 1;
    while (depth > 0 && current(p)->type != TOK_EOF) {
        TokenType type = advance(p)->type;
        if (type == TOK_LBRACE)
            depth++;
        if (type == TOK_RBRACE)
            depth--;
    }
}

static ASTNode *parse_enum_decl(Parser *p) {
    advance(p); /* 吞掉 enum */
    Token *name = expect(p, TOK_IDENT, "enum name");

    ASTNode *decl = ast_new_enum_decl(name->literal);
    decl->line = name->line;

    /* 泛型类型参数表 (T1, T2, ...)（ADR-0037），与 type 别名语法一致 */
    int saved = p->type_param_count;
    int tp_count = 0;
    char **tp_names = NULL;
    if (current(p)->type == TOK_LPAREN) {
        advance(p); /* 吞掉 ( */
        if (current(p)->type != TOK_RPAREN) {
            tp_names = (char **)malloc(sizeof(char *) * PARSER_MAX_TYPE_PARAMS);
            for (;;) {
                Token *tp = expect(p, TOK_IDENT, "type parameter name");
                if (!tp || tp->type != TOK_IDENT)
                    break;
                if (parser_type_param_index(p, tp->literal) >= 0) {
                    diag_error(p->path, tp->line, 0, "duplicate type parameter '%s'", tp->literal);
                    p->had_error = 1;
                }
                if (tp_count < PARSER_MAX_TYPE_PARAMS) {
                    tp_names[tp_count++] = strdup(tp->literal);
                    parser_push_type_param(p, tp->literal);
                } else {
                    diag_error(p->path, tp->line, 0, "too many type parameters");
                    p->had_error = 1;
                }
                if (current(p)->type != TOK_COMMA)
                    break;
                advance(p);
            }
        }
        expect(p, TOK_RPAREN, ")");
    }
    if (tp_count > 0)
        ast_enum_set_type_params(decl, tp_names, tp_count);
    for (int i = 0; i < tp_count; i++)
        free(tp_names[i]);
    free(tp_names);

    expect(p, TOK_LBRACE, "{");

    int next_value = 0;

    while (current(p)->type != TOK_RBRACE && current(p)->type != TOK_EOF) {
        if (handle_misplaced_cfg(p))
            break;
        Token *variant_name = expect(p, TOK_IDENT, "variant name");

        int value = next_value;

        if (current(p)->type == TOK_ASSIGN) {
            advance(p); /* 吞掉 = */
            Token *val_tok = current(p);
            if (val_tok->type == TOK_NUMBER) {
                advance(p);
                value = (int)parse_int_literal(val_tok->literal);
            } else if (val_tok->type == TOK_MINUS && peek_token(p)->type == TOK_NUMBER) {
                Token *minus = advance(p); /* 吞掉负号 */
                val_tok = expect(p, TOK_NUMBER, "number after -");
                if (val_tok->literal[0] == '0' &&
                    (val_tok->literal[1] == 'x' || val_tok->literal[1] == 'X' ||
                     val_tok->literal[1] == 'o' || val_tok->literal[1] == 'O' ||
                     val_tok->literal[1] == 'b' || val_tok->literal[1] == 'B')) {
                    diag_error(p->path, minus->line, 0,
                               "'-' cannot prefix a hexadecimal, octal or binary literal '%s'",
                               val_tok->literal);
                    p->had_error = 1;
                }
                value = -(int)parse_int_literal(val_tok->literal);
            } else {
                diag_error(p->path, val_tok->line, 0, "expected integer value for enum variant");
                p->had_error = 1;
                free(decl);
                return NULL;
            }
        }

        int variant_index = decl->enum_variant_count;
        ast_enum_add_variant(decl, variant_name->literal, value);

        /* 变体负载 (T1, T2, ...)（ADR-0037） */
        if (current(p)->type == TOK_LPAREN) {
            advance(p); /* 吞掉 ( */
            int pc = 0, pcap = 0;
            VarType *ptypes = NULL;
            if (current(p)->type != TOK_RPAREN) {
                for (;;) {
                    VarType t = parse_type_spec(p);
                    if (t == TYPE_VOID) {
                        diag_error(p->path, variant_name->line, 0, "payload type cannot be 'void'");
                        p->had_error = 1;
                    }
                    if (pc >= pcap) {
                        pcap = pcap ? pcap * 2 : 4;
                        ptypes = (VarType *)realloc(ptypes, sizeof(VarType) * (size_t)pcap);
                    }
                    ptypes[pc] = t;
                    pc++;
                    if (current(p)->type != TOK_COMMA)
                        break;
                    advance(p);
                }
            }
            expect(p, TOK_RPAREN, ")");
            ast_enum_set_variant_payload(decl, variant_index, ptypes, pc);
            free(ptypes);
        }

        next_value = value + 1;

        if (current(p)->type == TOK_COMMA) {
            advance(p); /* 吞掉逗号 */
            if (current(p)->type == TOK_RBRACE) {
                diag_error(p->path, current(p)->line, 0, "trailing comma not allowed in enum");
                p->had_error = 1;
                free(decl);
                return NULL;
            }
        }
    }

    expect(p, TOK_RBRACE, "}");
    parser_pop_type_params(p, saved);
    enum_registry_register(decl);
    return decl;
}

static void skip_enum_decl(Parser *p) {
    advance(p);
    expect(p, TOK_IDENT, "enum name");
    expect(p, TOK_LBRACE, "{");
    int depth = 1;
    while (depth > 0 && current(p)->type != TOK_EOF) {
        TokenType type = advance(p)->type;
        if (type == TOK_LBRACE)
            depth++;
        if (type == TOK_RBRACE)
            depth--;
    }
}

/* 类内方法：把 self 作为第 0 个参数（pointer(class)），函数名改写为 Class_method */
static ASTNode *parse_method(Parser *p, const char *class_name) {
    ASTNode *fn = parse_func_def(p, 0);
    if (!fn)
        return NULL;
    if (fn->type != AST_FUNC_DEF) {
        diag_error(p->path, 0, 0, "method must have a body");
        p->had_error = 1;
        ast_free(fn);
        return NULL;
    }

    int count = fn->param_count;
    ASTNode **params = (ASTNode **)malloc(sizeof(ASTNode *) * (count + 1));
    VarType *param_types = (VarType *)malloc(sizeof(VarType) * (count + 1));
    int *is_array_param = (int *)malloc(sizeof(int) * (count + 1));
    params[0] = at_line(ast_new_ident("self"), fn->line);
    param_types[0] = type_make_pointer(type_make_struct(class_name));
    is_array_param[0] = 0;
    for (int i = 0; i < count; i++) {
        params[i + 1] = fn->params[i];
        param_types[i + 1] = fn->param_types[i];
        is_array_param[i + 1] = fn->is_array_param[i];
    }
    free(fn->params);
    free(fn->param_types);
    free(fn->is_array_param);
    fn->params = params;
    fn->param_types = param_types;
    fn->is_array_param = is_array_param;
    fn->param_count = count + 1;

    char mangled[160];
    snprintf(mangled, sizeof(mangled), "%s_%s", class_name, fn->func_name);
    free(fn->func_name);
    fn->func_name = strdup(mangled);
    fn->owner_class = strdup(class_name);
    return fn;
}

/* ---- 表达式解析 ---- */

/* 显式整数转换：to_i8(expr)、to_u32(expr)……
 * 使用 to_ 前缀而不是 i8(expr)，避免与 pointer(T) 等类型语法混淆。 */
static int parse_to_cast_type(const char *name, VarType *out) {
    static const struct {
        const char *name;
        VarType type;
    } table[] = {
        {"to_i8", TYPE_I8},       {"to_i16", TYPE_I16},   {"to_i32", TYPE_I32},
        {"to_i64", TYPE_I64},     {"to_u8", TYPE_U8},     {"to_u16", TYPE_U16},
        {"to_u32", TYPE_U32},     {"to_u64", TYPE_U64},   {"to_usize", TYPE_USIZE},
        {"to_isize", TYPE_ISIZE}, {"to_int", TYPE_INT},   {"to_number", TYPE_INT},
        {"to_byte", TYPE_BYTE},   {"to_char", TYPE_CHAR},
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (strcmp(name, table[i].name) == 0) {
            *out = table[i].type;
            return 1;
        }
    }
    return 0;
}

/* match 表达式（ADR-0038 S2）：match <enum-var> { pat => expr, ... [,_] } */
/* ADR-0066 S2：解析元组/解构模式：IDENT | _ | NUMBER | "(" pattern { "," pattern } [","] ")" */
static ASTNode *parse_pattern(Parser *p) {
    Token *tok = current(p);
    if (tok->type == TOK_LPAREN) {
        advance(p); /* ( */
        if (current(p)->type == TOK_RPAREN) {
            advance(p); /* ) */
            return at_line(ast_new_unit(), tok->line);
        }
        ASTNode **elems = NULL;
        int count = 0, cap = 0;
        for (;;) {
            ASTNode *el = parse_pattern(p);
            if (count >= cap) {
                cap = cap ? cap * 2 : 4;
                elems = (ASTNode **)realloc(elems, sizeof(ASTNode *) * cap);
            }
            elems[count++] = el;
            if (current(p)->type == TOK_COMMA) {
                advance(p);
                if (current(p)->type == TOK_RPAREN)
                    break;
                continue;
            }
            break;
        }
        expect(p, TOK_RPAREN, ")");
        ASTNode *pat = at_line(ast_new_tuple_lit(elems, count), tok->line);
        free(elems);
        return pat;
    }
    if (tok->type == TOK_NUMBER) {
        advance(p);
        return at_line(ast_new_number(tok->literal), tok->line);
    }
    if (tok->type == TOK_MINUS && peek_token(p)->type == TOK_NUMBER) {
        advance(p); /* - */
        Token *nt = advance(p);
        size_t nl = strlen(nt->literal) + 2;
        char *buf = (char *)malloc(nl);
        snprintf(buf, nl, "-%s", nt->literal);
        ASTNode *num = at_line(ast_new_number(buf), tok->line);
        free(buf);
        return num;
    }
    Token *bt = expect(p, TOK_IDENT, "binding name");
    return at_line(ast_new_ident(bt && bt->literal ? bt->literal : "_"), bt ? bt->line : tok->line);
}

/* ADR-0066 S2：解析 ".0" / ".1.0"（TOK_FLOAT 拆分为两个索引） */
static int consume_dot_tuple_index(Parser *p, ASTNode **result_io) {
    if (current(p)->type != TOK_DOT)
        return 0;
    TokenType nt = peek_token(p)->type;
    if (nt == TOK_NUMBER) {
        advance(p); /* . */
        Token *num = advance(p);
        char fname[64];
        snprintf(fname, sizeof(fname), "_%s", num->literal);
        *result_io = at_line(ast_new_field_access(*result_io, fname), num->line);
        return 1;
    }
    if (nt == TOK_FLOAT) {
        advance(p); /* . */
        Token *flt = advance(p);
        const char *dot = strchr(flt->literal, '.');
        if (dot) {
            char f1[64], f2[64];
            size_t l1 = (size_t)(dot - flt->literal);
            if (l1 >= sizeof(f1) - 2)
                l1 = sizeof(f1) - 2;
            f1[0] = '_';
            memcpy(f1 + 1, flt->literal, l1);
            f1[1 + l1] = '\0';
            snprintf(f2, sizeof(f2), "_%s", dot + 1);
            *result_io = at_line(ast_new_field_access(*result_io, f1), flt->line);
            *result_io = at_line(ast_new_field_access(*result_io, f2), flt->line);
            return 1;
        }
        char fname[64];
        snprintf(fname, sizeof(fname), "_%s", flt->literal);
        *result_io = at_line(ast_new_field_access(*result_io, fname), flt->line);
        return 1;
    }
    return 0;
}

static ASTNode *parse_match(Parser *p) {
    Token *kw = advance(p); /* 吞掉 match */
    ASTNode *scrut = parse_expr(p);
    ASTNode *node = at_line(ast_new_match(scrut), kw->line);
    expect(p, TOK_LBRACE, "{");
    if (current(p)->type == TOK_RBRACE) {
        diag_error(p->path, current(p)->line, current(p)->col, "match requires at least one arm");
        p->had_error = 1;
    }
    while (current(p)->type != TOK_RBRACE && current(p)->type != TOK_EOF) {
        Token *vt = current(p);
        if (vt->type == TOK_LPAREN) {
            /* 直接匹配元组：(0, y) => ..., (x, _) => ...（ADR-0066 Q3=B） */
            ASTNode *pat = parse_pattern(p);
            expect(p, TOK_FATARROW, "=>");
            ASTNode *body = parse_expr(p);
            ASTNode *arm = at_line(ast_new_match_arm("__tuple__", NULL, 0, body), vt->line);
            arm->match_pattern = pat;
            ast_match_add_arm(node, arm);
            if (current(p)->type == TOK_COMMA) {
                advance(p);
                continue;
            }
            break;
        }
        if (vt->type != TOK_IDENT) {
            diag_error(p->path, vt->line, vt->col, "expected match pattern");
            p->had_error = 1;
            break;
        }
        advance(p); /* 吞掉变体名或通配符 _ */
        ASTNode **bindings = NULL;
        int bcount = 0, bcap = 0;
        if (current(p)->type == TOK_LPAREN) {
            advance(p); /* 吞掉 ( */
            if (current(p)->type != TOK_RPAREN) {
                for (;;) {
                    ASTNode *bp = NULL;
                    if (current(p)->type == TOK_LPAREN) {
                        bp = parse_pattern(p);
                    } else {
                        Token *bt = expect(p, TOK_IDENT, "binding name");
                        if (bt && bt->type == TOK_IDENT)
                            bp = at_line(ast_new_ident(bt->literal), bt->line);
                    }
                    if (bp) {
                        if (bcount >= bcap) {
                            bcap = bcap ? bcap * 2 : 4;
                            bindings = (ASTNode **)realloc(bindings, sizeof(ASTNode *) * bcap);
                        }
                        bindings[bcount++] = bp;
                    }
                    if (current(p)->type == TOK_COMMA) {
                        advance(p);
                        continue;
                    }
                    break;
                }
            }
            expect(p, TOK_RPAREN, ")");
        }
        expect(p, TOK_FATARROW, "=>");
        ASTNode *body = parse_expr(p);
        ASTNode *arm = at_line(ast_new_match_arm(vt->literal, bindings, bcount, body), vt->line);
        free(bindings);
        ast_match_add_arm(node, arm);
        if (current(p)->type == TOK_COMMA) {
            advance(p);
            continue;
        }
        break;
    }
    expect(p, TOK_RBRACE, "}");
    return node;
}

/* primary = NUMBER | STRING | IDENT [ "[" expr "]" | "(" args ")" ] | "(" expr ")" */
static int build_const_key_valid(const char *key, int len) {
    if (!key || len < 1 || len > 64)
        return 0;
    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)key[i];
        int alpha = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
        int digit = c >= '0' && c <= '9';
        if (i == 0 && !alpha)
            return 0;
        if (i > 0 && !alpha && !digit)
            return 0;
    }
    return 1;
}

static ASTNode *parse_primary(Parser *p) {
    if (handle_misplaced_cfg(p))
        return NULL;
    Token *tok = current(p);

    if (tok->type == TOK_MATCH)
        return parse_match(p);

    if (tok->type == TOK_NUMBER) {
        advance(p);
        return at_line(ast_new_number(tok->literal), tok->line);
    }

    if (tok->type == TOK_FLOAT) {
        advance(p);
        return at_line(ast_new_float(tok->literal), tok->line);
    }

    if (tok->type == TOK_STRING) {
        advance(p);
        return at_line(ast_new_string_len(tok->literal, tok->literal_len), tok->line);
    }

    if (tok->type == TOK_CSTRING) {
        advance(p);
        return at_line(ast_new_cstring(tok->literal), tok->line);
    }

    if (tok->type == TOK_RUNE_LIT) {
        advance(p);
        return at_line(ast_new_rune(tok->literal), tok->line);
    }

    if (tok->type == TOK_NULL) {
        advance(p);
        return at_line(ast_new_null(), tok->line);
    }

    if (tok->type == TOK_NEW) {
        diag_error(p->path, tok->line, 0,
                   "new/delete are removed; use explicit Allocator (alloc_raw/free_raw or Arena)");
        p->had_error = 1;
        advance(p); /* 吞掉 new */
        while (current(p)->type != TOK_SEMICOLON && current(p)->type != TOK_RPAREN &&
               current(p)->type != TOK_RBRACE && current(p)->type != TOK_EOF) {
            advance(p);
        }
        return at_line(ast_new_null(), tok->line);
    }

    if (tok->type == TOK_ADDRESS || tok->type == TOK_DEREFERENCE) {
        TokenType op = advance(p)->type;
        expect(p, TOK_LPAREN, "(");
        ASTNode *expr = parse_expr(p);
        expect(p, TOK_RPAREN, ")");
        return at_line(ast_new_unary(op == TOK_ADDRESS ? "address" : "dereference", expr),
                       tok->line);
    }

    if (tok->type == TOK_BORROW || tok->type == TOK_BORROW_MUT) {
        TokenType op = advance(p)->type;
        expect(p, TOK_LPAREN, "(");
        ASTNode *expr = parse_expr(p);
        expect(p, TOK_RPAREN, ")");
        return at_line(ast_new_unary(op == TOK_BORROW ? "borrow" : "borrow_mut", expr), tok->line);
    }

    if (tok->type == TOK_COMPTIME) {
        int line = tok->line;
        advance(p);
        ASTNode *body = parse_block(p);
        return at_line(ast_new_comptime_block(body), line);
    }

    if (tok->type == TOK_BUILD_CONST) {
        int line = tok->line;
        advance(p);
        if (current(p)->type != TOK_LPAREN) {
            diag_error(p->path, line, 0, "expected '(' after build_const");
            p->had_error = 1;
            return at_line(ast_new_string(""), line);
        }
        advance(p);
        if (current(p)->type != TOK_STRING) {
            diag_error(p->path, line, 0, "build_const requires a string literal key");
            p->had_error = 1;
            while (current(p)->type != TOK_RPAREN && current(p)->type != TOK_SEMICOLON &&
                   current(p)->type != TOK_EOF) {
                advance(p);
            }
            if (current(p)->type == TOK_RPAREN)
                advance(p);
            return at_line(ast_new_string(""), line);
        }
        Token *key_tok = advance(p);
        if (current(p)->type != TOK_RPAREN) {
            diag_error(p->path, line, 0, "expected ')' after build_const");
            p->had_error = 1;
            return at_line(ast_new_string(""), line);
        }
        advance(p);
        if (!build_const_key_valid(key_tok->literal, key_tok->literal_len)) {
            char msg[600];
            int klen = key_tok->literal_len;
            if (klen > 480)
                klen = 480;
            snprintf(msg, sizeof(msg), "invalid build_const key '%.*s'", klen,
                     key_tok->literal ? key_tok->literal : "");
            diag_error(p->path, line, 0, "%s", msg);
            p->had_error = 1;
            return at_line(ast_new_string(""), line);
        }
        return at_line(ast_new_build_const(key_tok->literal, key_tok->literal_len), line);
    }

    if (tok->type == TOK_SIZEOF || tok->type == TOK_ALIGNOF) {
        TokenType kind = tok->type;
        advance(p);
        expect(p, TOK_LPAREN, "(");
        VarType target = parse_type_spec(p);
        expect(p, TOK_RPAREN, ")");
        ASTNode *node = at_line(
            kind == TOK_SIZEOF ? ast_new_sizeof(target) : ast_new_alignof(target), tok->line);
        return node;
    }

    if (tok->type == TOK_OFFSETOF) {
        advance(p);
        expect(p, TOK_LPAREN, "(");
        VarType target = parse_type_spec(p);
        const char *sname = type_struct_name(target);
        expect(p, TOK_COMMA, ",");
        Token *fld = expect(p, TOK_IDENT, "field name");
        expect(p, TOK_RPAREN, ")");
        if (!type_is_struct(target) || !sname) {
            diag_error(p->path, tok->line, 0, "offset_of requires a struct type");
            p->had_error = 1;
        }
        ASTNode *node = at_line(ast_new_offsetof(target, fld ? fld->literal : NULL), tok->line);
        return node;
    }

    if (tok->type == TOK_CAST) {
        advance(p);
        expect(p, TOK_LPAREN, "(");
        VarType target = parse_type_spec(p);
        expect(p, TOK_COMMA, ",");
        ASTNode *expr = parse_expr(p);
        expect(p, TOK_RPAREN, ")");
        if (!type_is_pointer(target) && !type_is_integer(target) && !type_is_fn(target) &&
            type_strip_const(target) != TYPE_RUNE && type_strip_const(target) != TYPE_CSTR) {
            diag_error(p->path, tok->line, 0,
                       "cast target must be a pointer, function, or integer type");
            p->had_error = 1;
        }
        return at_line(ast_new_cast(target, expr), tok->line);
    }

    if (tok->type == TOK_IDENT) {
        Token *ident_tok = advance(p);
        VarType cast_type;
        if (parse_to_cast_type(ident_tok->literal, &cast_type) && current(p)->type == TOK_LPAREN) {
            advance(p); /* 吞掉 ( */
            ASTNode *expr = parse_expr(p);
            expect(p, TOK_RPAREN, ")");
            return at_line(ast_new_cast(cast_type, expr), ident_tok->line);
        }
        char *base_name = strdup(ident_tok->literal);

        /* 跨模块限定访问：alias::member（目标态）或兼容的 alias.member；
         * 后续静态链交给下面的枚举变体分支，字段链交给 module.c 判定。 */
        if (parser_is_import_alias(p, ident_tok->literal) &&
            (current(p)->type == TOK_SCOPE || current(p)->type == TOK_DOT) &&
            peek_token(p)->type == TOK_IDENT) {
            int old_dot = current(p)->type == TOK_DOT;
            advance(p); /* 吞掉分隔符 */
            Token *member = expect(p, TOK_IDENT, "name after separator");
            if (old_dot)
                error_alias_dot(p, ident_tok->literal, member->literal, ident_tok->line);
            char *qualified = join_qualified_name(ident_tok->literal, member->literal);
            free(base_name);
            base_name = qualified;
        }

        ASTNode *result = at_line(ast_new_ident(base_name), ident_tok->line);

        /* field access chain: ident.field[.field...]（成员访问，仅 '.')
           or static chain: EnumName::VariantName / Alias::Type::Variant（ADR-0017）
           '::' 只在左侧仍是静态名字时被接受；值/实例的成员访问只认 '.'。 */
        while (current(p)->type == TOK_DOT ||
               (current(p)->type == TOK_SCOPE && peek_token(p)->type != TOK_LPAREN &&
                is_static_qualifier(p, result))) {
            /* 元组位置访问：ident.0 / ident.1.0（ADR-0066 S2） */
            if (consume_dot_tuple_index(p, &result))
                continue;
            /* Built-in cstr::from_ptr(ptr) constructor (ADR-0079) */
            if (result->type == AST_IDENT && strcmp(result->value, "cstr") == 0 &&
                current(p)->type == TOK_SCOPE && peek_token(p)->type == TOK_IDENT &&
                strcmp(peek_token(p)->literal, "from_ptr") == 0) {
                advance(p);             /* :: */
                Token *fn = advance(p); /* from_ptr */
                if (current(p)->type == TOK_LPAREN) {
                    advance(p); /* ( */
                    ASTNode **args = NULL;
                    int argc = 0, cap = 0;
                    while (current(p)->type != TOK_RPAREN && current(p)->type != TOK_EOF) {
                        ASTNode *a = parse_expr(p);
                        if (argc >= cap) {
                            cap = cap ? cap * 2 : 4;
                            args = (ASTNode **)realloc(args, sizeof(ASTNode *) * cap);
                        }
                        args[argc++] = a;
                        if (current(p)->type == TOK_COMMA)
                            advance(p);
                        else
                            break;
                    }
                    expect(p, TOK_RPAREN, ")");
                    ast_free(result);
                    return at_line(ast_new_func_call("cstr::from_ptr", args, argc), fn->line);
                }
            }
            /* 检查是否是 enum 变体访问；具体枚举由 module.c 在命名空间解析后校验 */
            if (result->type == AST_IDENT &&
                (enum_registry_lookup(result->value) || current(p)->type == TOK_SCOPE)) {
                int old_enum_dot = current(p)->type == TOK_DOT;
                advance(p); /* 吞掉 . 或 :: */
                Token *variant = expect(p, TOK_IDENT, "variant name");
                if (old_enum_dot)
                    error_enum_dot(p, result->value, variant->literal, variant->line);
                ASTNode *ev =
                    at_line(ast_new_enum_variant(result->value, variant->literal), variant->line);
                ast_free(result);
                result = ev;
                continue;
            }

            /* 左侧是跨模块限定名（已归一为 a.Color）：'::' 与旧 '.' 产生同样的
               field_access，交给 module.c 判定它是枚举变体还是结构体字段。 */
            advance(p); /* 吞掉 . 或 :: */
            Token *field = expect(p, TOK_IDENT, "field name");
            result = at_line(ast_new_field_access(result, field->literal), field->line);
        }

        /* turbofish（ADR-0028）：值位置禁用 `expr::(T)` 显式类型实参，
         * 泛型实参一律从实参推断；需显式指定时用局部类型标注。 */
        if (current(p)->type == TOK_SCOPE) {
            Token *st = advance(p); /* 吞掉 :: */
            diag_error(p->path, st->line, 0,
                       "turbofish syntax ('::(type)') is not supported; annotate the variable type "
                       "instead");
            p->had_error = 1;
            if (current(p)->type == TOK_LPAREN) {
                int depth = 1;
                advance(p);
                while (depth > 0 && current(p)->type != TOK_EOF) {
                    TokenType bt = current(p)->type;
                    if (bt == TOK_LPAREN)
                        depth++;
                    else if (bt == TOK_RPAREN)
                        depth--;
                    if (depth == 0) {
                        advance(p);
                        break;
                    }
                    advance(p);
                }
            }
        }

        /* 数组访问: expr[expression_index] */
        if (current(p)->type == TOK_LBRACKET) {
            advance(p); /* 吞掉 [ */
            ASTNode *index = parse_expr(p);
            expect(p, TOK_RBRACKET, "]");
            /* if result is already a field_access chain, wrap correctly */
            if (result->type == AST_FIELD_ACCESS) {
                /* array access on a field: obj.arr[idx] */
                result = at_line(ast_new_array_access(NULL, index), ident_tok->line);
                result->array_access_name = NULL;
                /* attach field_object to preserve the access chain - we handle this differently */
                /* Actually, wrap as: array access on the field_object */
                /* For now just create array access using the ident name */
                /* This needs special handling - create the array access from the ident part */
                /* Better approach: peel back to the last IDENT for the name */
                ASTNode *chain = result;
                while (chain->field_object && chain->field_object->type == AST_FIELD_ACCESS)
                    chain = chain->field_object;
                if (chain->field_object && chain->field_object->type == AST_IDENT) {
                    ast_free(result);
                    result = at_line(ast_new_array_access(chain->field_object->value, index),
                                     ident_tok->line);
                } else {
                    ast_free(result);
                    result = at_line(ast_new_array_access("?", index), ident_tok->line);
                }
            } else if (result->type == AST_IDENT) {
                ast_free(result);
                result = ast_new_array_access(base_name, index);
            } else {
                ast_free(result);
                result = ast_new_array_access(base_name, index);
            }

            /* 数组访问后的字段访问链：arr[i].field[.field...]（BUG-036） */
            while (current(p)->type == TOK_DOT) {
                advance(p); /* 吞掉 . */
                Token *field = expect(p, TOK_IDENT, "field name");
                result = at_line(ast_new_field_access(result, field->literal), field->line);
            }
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

            /* obj.method(args): 方法调用，result 是 FieldAccess 链 */
            if (result->type == AST_FIELD_ACCESS) {
                ASTNode *receiver = result->field_object;
                ASTNode *call =
                    at_line(ast_new_method_call(receiver, result->field_name, args, arg_count),
                            ident_tok->line);
                free(result->field_name);
                free(result);
                free(base_name);
                return call;
            }

            /* 带负载枚举变体构造: Enum::Variant(args)（ADR-0037） */
            if (result->type == AST_ENUM_VARIANT) {
                result->args = args;
                result->arg_count = arg_count;
                free(base_name);
                return result;
            }

            /* 普通函数调用 */
            ast_free(result);
            ASTNode *call = at_line(ast_new_func_call(base_name, args, arg_count), ident_tok->line);
            free(base_name);
            return call;
        }

        free(base_name);
        return result;
    }

    if (tok->type == TOK_LPAREN) {
        advance(p); /* 吞掉 ( */
        if (current(p)->type == TOK_RPAREN) {
            advance(p); /* 吞掉 ) */
            return at_line(ast_new_unit(), tok->line);
        }
        ASTNode *first = parse_expr(p);
        if (current(p)->type == TOK_COMMA) {
            advance(p); /* 吞掉 , —— 1 元及以上元组字面量（ADR-0066 Q2=A） */
            ASTNode **elems = NULL;
            int count = 0, cap = 4;
            elems = (ASTNode **)malloc(sizeof(ASTNode *) * cap);
            elems[count++] = first;
            while (current(p)->type != TOK_RPAREN && current(p)->type != TOK_EOF) {
                ASTNode *el = parse_expr(p);
                if (count >= cap) {
                    cap *= 2;
                    elems = (ASTNode **)realloc(elems, sizeof(ASTNode *) * cap);
                }
                elems[count++] = el;
                if (current(p)->type == TOK_COMMA) {
                    advance(p);
                    continue;
                }
                break;
            }
            expect(p, TOK_RPAREN, ")");
            ASTNode *tup = at_line(ast_new_tuple_lit(elems, count), tok->line);
            free(elems);
            while (consume_dot_tuple_index(p, &tup)) {
            }
            return tup;
        }
        expect(p, TOK_RPAREN, ")");
        while (consume_dot_tuple_index(p, &first)) {
        }
        return first;
    }

    diag_error(p->path, tok->line, tok->col, "unexpected token '%s'", tok->literal);
    p->had_error = 1;
    advance(p);
    return ast_new_number("0");
}

/* postfix = primary { "?" } （ADR-0039 S3） */
static ASTNode *parse_postfix(Parser *p) {
    ASTNode *expr = parse_primary(p);
    while (current(p)->type == TOK_QUESTION) {
        Token *q = advance(p);
        expr = at_line(ast_new_question(expr), q->line);
    }
    return expr;
}

/* unary = "-" unary | "~" unary | postfix */
static ASTNode *parse_unary(Parser *p) {
    if (current(p)->type == TOK_MINUS) {
        Token *minus = advance(p);
        ASTNode *expr = parse_unary(p);
        if (expr && expr->type == AST_NUMBER && expr->value && expr->value[0] == '0' &&
            (expr->value[1] == 'x' || expr->value[1] == 'X' || expr->value[1] == 'o' ||
             expr->value[1] == 'O' || expr->value[1] == 'b' || expr->value[1] == 'B')) {
            diag_error(p->path, minus->line, 0,
                       "'-' cannot prefix a hexadecimal, octal or binary literal '%s'; write '0 - "
                       "%s' instead",
                       expr->value, expr->value);
            p->had_error = 1;
        }
        return at_line(ast_new_unary("-", expr), minus->line);
    }
    if (current(p)->type == TOK_TILDE) {
        Token *tilde = advance(p);
        ASTNode *expr = parse_unary(p);
        return at_line(ast_new_unary("~", expr), tilde->line);
    }
    return parse_postfix(p);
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
        left = at_line(ast_new_binary(op_str, left, right), op->line);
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
        left = at_line(ast_new_binary(op_str, left, right), op->line);
    }

    return left;
}

/* shift = addsub { ("<<" | ">>") addsub } */
static ASTNode *parse_shift(Parser *p) {
    ASTNode *left = parse_addsub(p);

    while (current(p)->type == TOK_LSHIFT || current(p)->type == TOK_RSHIFT) {
        Token *op = advance(p);
        ASTNode *right = parse_addsub(p);
        left = at_line(ast_new_binary(op->literal, left, right), op->line);
    }

    return left;
}

/* comparison = shift { ("==" | "!=" | "<" | "<=" | ">" | ">=") shift } */
static ASTNode *parse_comparison(Parser *p) {
    ASTNode *left = parse_shift(p);

    TokenType type = current(p)->type;
    while (type == TOK_EQ || type == TOK_NE || type == TOK_LT || type == TOK_LE || type == TOK_GT ||
           type == TOK_GE) {
        Token *op = advance(p);
        ASTNode *right = parse_shift(p);
        left = at_line(ast_new_binary(op->literal, left, right), op->line);
        type = current(p)->type;
    }

    return left;
}

/* bitwise_and = comparison { "&" comparison } */
static ASTNode *parse_bitwise_and(Parser *p) {
    ASTNode *left = parse_comparison(p);
    while (current(p)->type == TOK_AMPERSAND) {
        Token *op = advance(p);
        ASTNode *right = parse_comparison(p);
        left = at_line(ast_new_binary("&", left, right), op->line);
    }
    return left;
}

/* bitwise_xor = bitwise_and { "^" bitwise_and } */
static ASTNode *parse_bitwise_xor(Parser *p) {
    ASTNode *left = parse_bitwise_and(p);
    while (current(p)->type == TOK_CARET) {
        Token *op = advance(p);
        ASTNode *right = parse_bitwise_and(p);
        left = at_line(ast_new_binary("^", left, right), op->line);
    }
    return left;
}

/* bitwise_or = bitwise_xor { "|" bitwise_xor } */
static ASTNode *parse_bitwise_or(Parser *p) {
    ASTNode *left = parse_bitwise_xor(p);
    while (current(p)->type == TOK_PIPE) {
        Token *op = advance(p);
        ASTNode *right = parse_bitwise_xor(p);
        left = at_line(ast_new_binary("|", left, right), op->line);
    }
    return left;
}

/* and_expr = bitwise_or { "&&" bitwise_or } */
static ASTNode *parse_and(Parser *p) {
    ASTNode *left = parse_bitwise_or(p);
    while (current(p)->type == TOK_AND) {
        Token *op = advance(p);
        ASTNode *right = parse_bitwise_or(p);
        left = at_line(ast_new_binary("&&", left, right), op->line);
    }
    return left;
}

/* or_expr = and_expr { "||" and_expr } */
static ASTNode *parse_or(Parser *p) {
    ASTNode *left = parse_and(p);
    while (current(p)->type == TOK_OR) {
        Token *op = advance(p);
        ASTNode *right = parse_and(p);
        left = at_line(ast_new_binary("||", left, right), op->line);
    }
    return left;
}

/* range_expr = or_expr [ (".." | "..=") or_expr ]（ADR-0069，非结合） */
static ASTNode *parse_range(Parser *p) {
    ASTNode *left = parse_or(p);
    if (current(p)->type == TOK_DOTDOT || current(p)->type == TOK_DOTDOTEQ) {
        Token *op = advance(p);
        int is_inc = (op->type == TOK_DOTDOTEQ);
        ASTNode *right = parse_or(p);
        if (current(p)->type == TOK_DOTDOT || current(p)->type == TOK_DOTDOTEQ) {
            Token *bad = current(p);
            diag_error(p->path, bad->line, bad->col, "chained range expressions are not allowed");
        }
        return at_line(ast_new_range(is_inc, left, right), op->line);
    }
    return left;
}

/* expr = range_expr */
static ASTNode *parse_expr(Parser *p) { return parse_range(p); }

/* ---- 类型解析 ---- */

static VarType parse_function_type(Parser *p);

/* type_spec = "int" | "char" | "void" | "bool" | "i8" | ... | "usize" | "isize" */
static VarType parse_type_spec(Parser *p) {
    TokenType t = current(p)->type;
    if (t == TOK_CONST) {
        Token *tok = advance(p);
        VarType inner = parse_type_spec(p);
        if (type_is_const(inner)) {
            diag_error(p->path, tok->line, 0, "duplicate const qualifier");
            p->had_error = 1;
            return type_strip_const(inner);
        }
        return type_make_const(inner);
    }
    if (t == TOK_REF) {
        Token *tok = advance(p);
        expect(p, TOK_LPAREN, "(");
        VarType pointee = parse_type_spec(p);
        expect(p, TOK_RPAREN, ")");
        if (type_is_fn(pointee)) {
            diag_error(p->path, tok->line, 0,
                       "reference to function type is not supported (nested function type)");
            p->had_error = 1;
            return TYPE_VOID;
        }
        return type_make_ref(pointee);
    }
    if (t == TOK_MUT) {
        Token *tok = advance(p);
        if (current(p)->type == TOK_REF) {
            advance(p);
            expect(p, TOK_LPAREN, "(");
            VarType pointee = parse_type_spec(p);
            expect(p, TOK_RPAREN, ")");
            if (type_is_fn(pointee)) {
                diag_error(p->path, tok->line, 0,
                           "reference to function type is not supported (nested function type)");
                p->had_error = 1;
                return TYPE_VOID;
            }
            return type_make_mref(pointee);
        }
        diag_error(p->path, tok->line, 0, "expected ref after mut");
        p->had_error = 1;
        return TYPE_VOID;
    }
    if (t == TOK_IMMUT) {
        Token *tok = advance(p);
        diag_error(p->path, tok->line, 0, "immut is only allowed inside pointer(...)");
        p->had_error = 1;
        /* 继续解析以尽可能恢复，但类型无效 */
        return parse_type_spec(p);
    }
    if (t == TOK_POINTER) {
        Token *tok = advance(p);
        expect(p, TOK_LPAREN, "(");
        if (current(p)->type == TOK_IMMUT) {
            Token *immut_tok = advance(p);
            if (current(p)->type == TOK_IMMUT) {
                diag_error(p->path, immut_tok->line, 0, "duplicate immut qualifier");
                p->had_error = 1;
                advance(p);
            }
            /* 透传结构体名：pointer(immut ClassName) 记录指向的类名 */
            VarType pointee = parse_type_spec(p);
            expect(p, TOK_RPAREN, ")");
            if (type_is_fn(pointee)) {
                diag_error(p->path, tok->line, 0,
                           "pointer to function type is not supported (nested function type)");
                p->had_error = 1;
                return TYPE_VOID;
            }
            return type_make_pimmut(pointee);
        }
        /* 透传结构体名：pointer(ClassName) 记录指向的类名，便于 p.field 自动解引用 */
        VarType pointee = parse_type_spec(p);
        expect(p, TOK_RPAREN, ")");
        if (type_is_fn(pointee)) {
            diag_error(p->path, tok->line, 0,
                       "pointer to function type is not supported (nested function type)");
            p->had_error = 1;
            return TYPE_VOID;
        }
        VarType result = type_make_pointer(pointee);
        if (!type_is_pointer(result)) {
            diag_error(p->path, tok->line, 0, "pointer nesting exceeds the supported limit");
            p->had_error = 1;
        }
        return result;
    }
    if (t == TOK_FUNCTION) {
        return parse_function_type(p);
    }
    if (t == TOK_DYNAMIC) {
        advance(p); /* 吞掉 dynamic */
        expect(p, TOK_LPAREN, "(");
        Token *tfirst = expect(p, TOK_IDENT, "trait name");
        if (!tfirst || tfirst->type != TOK_IDENT) {
            expect(p, TOK_RPAREN, ")");
            return TYPE_VOID;
        }
        char *tname = strdup(tfirst->literal);
        if ((current(p)->type == TOK_SCOPE || current(p)->type == TOK_DOT) &&
            peek_token(p)->type == TOK_IDENT) {
            int old_dot = current(p)->type == TOK_DOT;
            advance(p);
            Token *tmem = expect(p, TOK_IDENT, "trait name after separator");
            if (old_dot)
                error_alias_dot(p, tfirst->literal, tmem->literal, tfirst->line);
            char *qual = join_qualified_name(tfirst->literal, tmem->literal);
            free(tname);
            tname = qual;
        }
        expect(p, TOK_RPAREN, ")");
        VarType dt = type_make_dyn_trait(tname);
        free(tname);
        return dt;
    }
    if (t == TOK_INT) {
        advance(p);
        return TYPE_I32;
    }
    if (t == TOK_CHAR) {
        advance(p);
        return TYPE_CHAR;
    }
    if (t == TOK_STRING_TYPE) {
        advance(p);
        return TYPE_STRING;
    }
    if (t == TOK_STR) {
        advance(p);
        return TYPE_STR;
    }
    if (t == TOK_RUNE) {
        advance(p);
        return TYPE_RUNE;
    }
    if (t == TOK_IDENT && strcmp(current(p)->literal, "cstr") == 0) {
        advance(p);
        return TYPE_CSTR;
    }
    if (t == TOK_LPAREN) {
        if (peek_token(p)->type == TOK_RPAREN) {
            advance(p); /* ( */
            advance(p); /* ) */
            return TYPE_UNIT;
        }
        advance(p); /* ( */
        VarType first = parse_type_spec(p);
        if (current(p)->type == TOK_COMMA) {
            advance(p); /* , */
            VarType *elems = NULL;
            int count = 0, cap = 4;
            elems = (VarType *)malloc(sizeof(VarType) * cap);
            elems[count++] = first;
            while (current(p)->type != TOK_RPAREN && current(p)->type != TOK_EOF) {
                VarType et = parse_type_spec(p);
                if (count >= cap) {
                    cap *= 2;
                    elems = (VarType *)realloc(elems, sizeof(VarType) * cap);
                }
                elems[count++] = et;
                if (current(p)->type == TOK_COMMA) {
                    advance(p);
                    continue;
                }
                break;
            }
            expect(p, TOK_RPAREN, ")");
            VarType tup_t = tuple_register_type(elems, count);
            free(elems);
            return tup_t;
        }
        expect(p, TOK_RPAREN, ")");
        return first;
    }
    if (t == TOK_VOID) {
        advance(p);
        return TYPE_VOID;
    }
    if (t == TOK_NEVER) {
        advance(p);
        return TYPE_NEVER;
    }
    if (t == TOK_BOOL) {
        advance(p);
        return TYPE_BOOL;
    }
    if (t == TOK_I8) {
        advance(p);
        return TYPE_I8;
    }
    if (t == TOK_I16) {
        advance(p);
        return TYPE_I16;
    }
    if (t == TOK_I32) {
        advance(p);
        return TYPE_I32;
    }
    if (t == TOK_I64) {
        advance(p);
        return TYPE_I64;
    }
    if (t == TOK_I128) {
        advance(p);
        return TYPE_I128;
    }
    if (t == TOK_U8) {
        advance(p);
        return TYPE_U8;
    }
    if (t == TOK_U16) {
        advance(p);
        return TYPE_U16;
    }
    if (t == TOK_U32) {
        advance(p);
        return TYPE_U32;
    }
    if (t == TOK_U64) {
        advance(p);
        return TYPE_U64;
    }
    if (t == TOK_U128) {
        advance(p);
        return TYPE_U128;
    }
    if (t == TOK_F32) {
        advance(p);
        return TYPE_F32;
    }
    if (t == TOK_F64) {
        advance(p);
        return TYPE_F64;
    }
    if (t == TOK_BYTE) {
        advance(p);
        return TYPE_U8;
    }
    if (t == TOK_USIZE) {
        advance(p);
        return TYPE_USIZE;
    }
    if (t == TOK_ISIZE) {
        advance(p);
        return TYPE_ISIZE;
    }

    /* struct / enum type names，支持跨模块限定名 alias.Type */
    if (t == TOK_IDENT) {
        Token *first = advance(p);
        char *name = strdup(first->literal);
        if ((current(p)->type == TOK_SCOPE || current(p)->type == TOK_DOT) &&
            peek_token(p)->type == TOK_IDENT) {
            int old_dot = current(p)->type == TOK_DOT;
            advance(p); /* 吞掉分隔符 */
            Token *member = expect(p, TOK_IDENT, "type name after separator");
            if (old_dot)
                error_alias_dot(p, first->literal, member->literal, first->line);
            char *qualified = join_qualified_name(first->literal, member->literal);
            free(name);
            name = qualified;
        }
        /* 类型参数（ADR-0028）：模板体内的 T 直接解析为类型参数。 */
        int tp = parser_type_param_index(p, name);
        if (tp >= 0) {
            free(name);
            return type_make_param(tp);
        }

        /* trait 名不是类型（ADR-0035）：只能出现在 A: Trait 约束里。 */
        int is_trait_name = 0;
        for (int ti = 0; ti < p->trait_name_count; ti++) {
            if (strcmp(p->trait_names[ti], name) == 0) {
                is_trait_name = 1;
                break;
            }
        }
        if (is_trait_name) {
            diag_error(p->path, first->line, 0, "trait '%s' cannot be used as a type", name);
            p->had_error = 1;
            free(name);
            return TYPE_VOID;
        }

        if (parser_is_import_alias(p, "core") &&
            (strcmp(name, "AllocError") == 0 || strcmp(name, "StringError") == 0 ||
             strcmp(name, "core.AllocError") == 0 || strcmp(name, "core.StringError") == 0)) {
            VarType et = type_make_enum(name);
            free(name);
            return et;
        }

        /* type 别名（ADR-0028）：参数化别名需圆括号类型实参触发实例化；
         * 无参别名直接展开为目标类型。 */
        TypeAliasDef *alias = type_alias_lookup(name);
        if (alias) {
            if (alias->param_count == 0) {
                free(name);
                return alias->alias_type;
            }
            if (current(p)->type == TOK_LPAREN) {
                TypeArg *args = NULL;
                int arg_count = 0;
                parse_type_arg_list(p, &args, &arg_count);
                char *inst_name = generic_struct_instantiate(alias, args, arg_count);
                free_type_args(&args, arg_count);
                free(name);
                if (!inst_name) {
                    diag_error(p->path, first->line, 0,
                               "type alias '%s' expects %d type argument(s), got %d",
                               first->literal, alias->param_count, arg_count);
                    p->had_error = 1;
                    return TYPE_VOID;
                }
                VarType st = type_make_struct(inst_name);
                free(inst_name);
                return st;
            }
            /* 共存回退（TC-0160）：参数化别名（如 core 的 Slice(T)）与同名非泛型 struct
             * （如 core.memory 的 Slice）并存时，无圆括号写法解析为非泛型 struct。 */
            {
                StructDef *co_sd = struct_registry_lookup(name);
                if (!co_sd) {
                    const char *dot = strchr(name, '.');
                    if (dot)
                        co_sd = struct_registry_lookup(dot + 1);
                }
                if (co_sd) {
                    VarType st = type_make_struct(name);
                    free(name);
                    return st;
                }
            }
            diag_error(p->path, first->line, 0, "type alias '%s' requires %d type argument(s)",
                       first->literal, alias->param_count);
            p->had_error = 1;
            free(name);
            return TYPE_VOID;
        }

        EnumDef *edef = enum_registry_lookup(name);
        if (!edef) {
            const char *dot = strchr(name, '.');
            if (dot)
                edef = enum_registry_lookup(dot + 1);
        }
        if (edef) {
            if (edef->param_count > 0) {
                if (current(p)->type == TOK_LPAREN) {
                    TypeArg *args = NULL;
                    int arg_count = 0;
                    parse_type_arg_list(p, &args, &arg_count);
                    char *inst_name = generic_enum_instantiate(edef, args, arg_count);
                    free_type_args(&args, arg_count);
                    free(name);
                    if (!inst_name) {
                        diag_error(p->path, first->line, 0,
                                   "enum '%s' expects %d type argument(s), got %d", first->literal,
                                   edef->param_count, arg_count);
                        p->had_error = 1;
                        return TYPE_VOID;
                    }
                    VarType et = type_make_enum(inst_name);
                    free(inst_name);
                    return et;
                }
                diag_error(p->path, first->line, 0, "enum '%s' requires %d type argument(s)",
                           first->literal, edef->param_count);
                p->had_error = 1;
                free(name);
                return TYPE_VOID;
            }
            VarType et = type_make_enum(name);
            free(name);
            return et;
        }
        if (current(p)->type == TOK_LPAREN) {
            TypeArg *args = NULL;
            int arg_count = 0;
            parse_type_arg_list(p, &args, &arg_count);
            char *inst_name = generic_mangled_name(name, args, arg_count);
            free_type_args(&args, arg_count);
            free(name);
            if (!inst_name)
                return TYPE_VOID;
            VarType et = type_make_enum(inst_name);
            free(inst_name);
            return et;
        }
        VarType st = type_make_struct(name);
        free(name);
        return st;
    }

    diag_error(p->path, current(p)->line, 0, "expected type, got '%s'", current(p)->literal);
    p->had_error = 1;
    advance(p);
    return TYPE_I32;
}

/* function(param_types...): ret_type —— 受限函数指针类型（ADR-0026）。
 * 无参数名、无闭包、无嵌套函数类型；参数/返回值仅允许基础标量、struct、pointer。 */
static VarType parse_function_type(Parser *p) {
    Token *tok = advance(p); /* 吞掉 'function' */
    expect(p, TOK_LPAREN, "(");

    VarType *param_types = NULL;
    int param_count = 0, param_cap = 0;

    if (current(p)->type != TOK_RPAREN) {
        for (;;) {
            VarType pt = parse_type_spec(p);
            if (type_is_fn(pt)) {
                diag_error(p->path, tok->line, 0, "nested function types are not supported");
                p->had_error = 1;
                pt = TYPE_VOID;
            }
            if (param_count >= param_cap) {
                param_cap = param_cap ? param_cap * 2 : 4;
                param_types = (VarType *)realloc(param_types, sizeof(VarType) * (size_t)param_cap);
            }
            param_types[param_count++] = pt;
            if (current(p)->type != TOK_COMMA)
                break;
            advance(p);
        }
    }
    expect(p, TOK_RPAREN, ")");
    expect(p, TOK_COLON, ":");

    VarType ret_type = parse_type_spec(p);
    if (type_is_fn(ret_type)) {
        diag_error(p->path, tok->line, 0, "nested function types are not supported (return type)");
        p->had_error = 1;
        ret_type = TYPE_VOID;
    }

    int sig = fn_sig_register(ret_type, param_types, param_count);
    free(param_types);
    return type_make_fn(sig);
}

/* ---- 语句解析 ---- */

/* 变量声明: "let" IDENT ":" type [ "=" expr ] ";"
   数组声明: "let" IDENT ":" type "[" NUMBER "]" ";" */
static ASTNode *parse_var_decl(Parser *p) {
    Token *kw = advance(p); /* 吞掉 let */
    /* ADR-0066 S2：let (a, b) = expr; 解构绑定 */
    if (current(p)->type == TOK_LPAREN) {
        ASTNode *pat = parse_pattern(p);
        expect(p, TOK_ASSIGN, "=");
        ASTNode *init = parse_expr(p);
        expect(p, TOK_SEMICOLON, ";");
        ASTNode *vd = at_line(ast_new_var_decl(TYPE_VOID, "__tuple_destruct", init), kw->line);
        vd->match_pattern = pat;
        return vd;
    }
    Token *name = expect(p, TOK_IDENT, "variable name");
    if (name && strcmp(name->literal, "_") == 0 && current(p)->type == TOK_ASSIGN) {
        advance(p); /* 吞掉 = */
        ASTNode *init = parse_expr(p);
        expect(p, TOK_SEMICOLON, ";");
        return at_line(ast_new_var_decl(TYPE_VOID, "_", init), name->line);
    }
    expect(p, TOK_COLON, ":");
    VarType type = parse_type_spec(p);
    if (type == TYPE_VOID) {
        diag_error(p->path, name ? name->line : 0, 0, "void cannot be used as a variable type");
        p->had_error = 1;
    }

    /* 数组声明: let IDENT : type [N] */
    if (current(p)->type == TOK_LBRACKET) {
        if (type == TYPE_STRING) {
            diag_error(p->path, current(p)->line, 0, "String arrays are not supported");
            p->had_error = 1;
            return NULL;
        }
        advance(p); /* 吞掉 [ */
        Token *size_tok = expect(p, TOK_NUMBER, "array size");
        int size = (int)parse_int_literal(size_tok->literal);
        expect(p, TOK_RBRACKET, "]");
        ASTNode *init = NULL;
        if (current(p)->type == TOK_ASSIGN) {
            advance(p); /* 吞掉 = */
            init = parse_expr(p);
        }
        expect(p, TOK_SEMICOLON, ";");
        ASTNode *decl = at_line(ast_new_array_decl(type, name->literal, size), name->line);
        decl->array_init = init;
        return decl;
    }

    /* 普通变量声明 */
    ASTNode *init = NULL;
    if (current(p)->type == TOK_ASSIGN) {
        advance(p); /* 吞掉 = */
        init = parse_expr(p);
    }

    expect(p, TOK_SEMICOLON, ";");
    return at_line(ast_new_var_decl(type, name->literal, init), name->line);
}

/* extern let: "extern" "let" IDENT ":" type [ "[" NUMBER "]" ] ";"（ADR-0047，仅顶层） */
static ASTNode *parse_extern_let(Parser *p, Visibility vis, int has_vis, int is_linker_symbol) {
    Token *kw = current(p);
    advance(p); /* extern */
    expect(p, TOK_LET, "let");
    int is_immut = 0;
    if (current(p)->type == TOK_IMMUT) {
        advance(p);
        is_immut = 1;
    }
    Token *name = expect(p, TOK_IDENT, "variable name");
    expect(p, TOK_COLON, ":");
    VarType type = parse_type_spec(p);
    ASTNode *decl = NULL;

    if (current(p)->type == TOK_LBRACKET) {
        advance(p); /* [ */
        Token *size_tok = expect(p, TOK_NUMBER, "array size");
        int size = size_tok ? (int)parse_int_literal(size_tok->literal) : 0;
        expect(p, TOK_RBRACKET, "]");
        if (current(p)->type == TOK_ASSIGN) {
            diag_error(p->path, current(p)->line, current(p)->col,
                       "extern let cannot have an initializer");
            p->had_error = 1;
            advance(p);
            (void)parse_expr(p);
        }
        decl = at_line(ast_new_array_decl(type, name ? name->literal : "_", size), kw->line);
    } else {
        if (current(p)->type == TOK_ASSIGN) {
            diag_error(p->path, current(p)->line, current(p)->col,
                       "extern let cannot have an initializer");
            p->had_error = 1;
            advance(p);
            (void)parse_expr(p);
        }
        decl = at_line(ast_new_var_decl(type, name ? name->literal : "_", NULL), kw->line);
    }
    expect(p, TOK_SEMICOLON, ";");
    if (type == TYPE_VOID) {
        diag_error(p->path, kw->line, kw->col, "extern let type must have a computable size");
        p->had_error = 1;
    }
    if (decl) {
        decl->is_extern_let = 1;
        decl->is_extern_immut = is_immut;
        decl->is_linker_symbol = is_linker_symbol;
        decl->visibility = vis;
        decl->has_explicit_vis = has_vis;
        decl->is_exported = (has_vis && vis != VIS_PRIVATE);
    }
    return decl;
}

/* 赋值或数组赋值或函数调用: IDENT ( "=" expr | "[" expr "]" "=" expr | "(" args ")" ) ";" */
static ASTNode *parse_assign_or_call(Parser *p) {
    Token *name = current(p);

    /* 跨模块函数调用语句: alias::func(args);（目标态）或兼容的 alias.func(args); */
    if ((peek_token(p)->type == TOK_SCOPE || peek_token(p)->type == TOK_DOT) &&
        parser_is_import_alias(p, name->literal) && peek_token_at(p, 2)->type == TOK_IDENT &&
        peek_token_at(p, 3)->type == TOK_LPAREN) {
        int old_dot = peek_token(p)->type == TOK_DOT;
        advance(p);             /* 吞掉 alias */
        advance(p);             /* 吞掉分隔符 */
        Token *fn = advance(p); /* 函数名 */
        if (old_dot)
            error_alias_dot(p, name->literal, fn->literal, name->line);
        char *qualified = join_qualified_name(name->literal, fn->literal);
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
        expect(p, TOK_SEMICOLON, ";");
        ASTNode *call = at_line(ast_new_func_call(qualified, args, arg_count), name->line);
        free(qualified);
        return ast_new_expr_stmt(call);
    }

    /* 数组元素赋值: arr[idx] = expr
       数组元素字段赋值: arr[i].field[.field...] = expr（BUG-036） */
    if (peek_token(p)->type == TOK_LBRACKET) {
        advance(p); /* 吞掉 IDENT */
        advance(p); /* 吞掉 [ */
        ASTNode *index = parse_expr(p);
        expect(p, TOK_RBRACKET, "]");

        /* 数组元素后的字段访问链 */
        if (current(p)->type == TOK_DOT) {
            ASTNode *obj = at_line(ast_new_array_access(name->literal, index), name->line);
            while (current(p)->type == TOK_DOT) {
                advance(p); /* 吞掉 . */
                Token *field = expect(p, TOK_IDENT, "field name");
                if (current(p)->type != TOK_DOT) {
                    /* 最终字段赋值: arr[i].field = expr */
                    expect(p, TOK_ASSIGN, "=");
                    ASTNode *expr = parse_expr(p);
                    expect(p, TOK_SEMICOLON, ";");
                    return at_line(ast_new_field_assign(obj, field->literal, expr), field->line);
                }
                obj = at_line(ast_new_field_access(obj, field->literal), field->line);
            }
        }

        expect(p, TOK_ASSIGN, "=");
        ASTNode *expr = parse_expr(p);
        expect(p, TOK_SEMICOLON, ";");
        return at_line(ast_new_array_assign(name->literal, index, expr), name->line);
    }

    /* 字段访问链: obj.field[.field...] = expr  或  obj.method(args);
       别名静态赋值: alias::member = expr 走同一条链（归一为 a.member），
       由 module.c 判定 alias 指向的模块导出变量。 */
    if (peek_token(p)->type == TOK_DOT ||
        (peek_token(p)->type == TOK_SCOPE && parser_is_import_alias(p, name->literal))) {
        advance(p); /* 吞掉 obj */
        ASTNode *obj = ast_new_ident(name->literal);

        /* 不允许对 enum 变体赋值 */
        if (enum_registry_lookup(name->literal)) {
            diag_error(p->path, name->line, 0, "cannot assign to enum variant '%s'", name->literal);
            p->had_error = 1;
            ast_free(obj);
            return NULL;
        }

        while (current(p)->type == TOK_DOT ||
               (current(p)->type == TOK_SCOPE && is_static_qualifier(p, obj))) {
            advance(p); /* 吞掉 . 或 :: */
            Token *field = expect(p, TOK_IDENT, "field name");

            if (current(p)->type == TOK_LPAREN) {
                /* 方法调用语句: obj.method(args); */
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
                expect(p, TOK_SEMICOLON, ";");
                return ast_new_expr_stmt(at_line(
                    ast_new_method_call(obj, field->literal, args, arg_count), field->line));
            }

            if (current(p)->type != TOK_DOT &&
                !(current(p)->type == TOK_SCOPE && is_static_qualifier(p, obj))) {
                /* 最终字段赋值: obj.a.b = expr 或 alias::member = expr */
                expect(p, TOK_ASSIGN, "=");
                ASTNode *val = parse_expr(p);
                expect(p, TOK_SEMICOLON, ";");
                return at_line(ast_new_field_assign(obj, field->literal, val), field->line);
            }

            obj = at_line(ast_new_field_access(obj, field->literal), field->line);
        }
    }

    /* 普通赋值: x = expr */
    if (peek_token(p)->type == TOK_ASSIGN) {
        advance(p); /* 吞掉 IDENT */
        advance(p); /* 吞掉 = */
        ASTNode *expr = parse_expr(p);
        expect(p, TOK_SEMICOLON, ";");
        return at_line(ast_new_assign(name->literal, expr), name->line);
    }

    /* 函数调用 */
    if (peek_token(p)->type == TOK_LPAREN) {
        ASTNode *call = parse_primary(p); /* 返回 AST_FUNC_CALL */
        expect(p, TOK_SEMICOLON, ";");
        return ast_new_expr_stmt(call);
    }

    diag_error(p->path, name->line, name->col, "unexpected token after '%s'", name->literal);
    p->had_error = 1;
    advance(p);
    return NULL;
}

static ASTNode *parse_deref_assign(Parser *p) {
    Token *kw = advance(p);
    expect(p, TOK_LPAREN, "(");
    ASTNode *target = parse_expr(p);
    expect(p, TOK_RPAREN, ")");
    expect(p, TOK_ASSIGN, "=");
    ASTNode *value = parse_expr(p);
    expect(p, TOK_SEMICOLON, ";");
    return at_line(ast_new_deref_assign(target, value), kw->line);
}

/* if 语句 */
static ASTNode *parse_if(Parser *p) {
    Token *kw = advance(p); /* 吞掉 if */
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

    return at_line(ast_new_if(cond, body, else_body), kw->line);
}

/* while 语句 */
static ASTNode *parse_while(Parser *p) {
    Token *kw = advance(p); /* 吞掉 while */
    expect(p, TOK_LPAREN, "(");
    ASTNode *cond = parse_expr(p);
    expect(p, TOK_RPAREN, ")");
    ASTNode *body = parse_block(p);
    return at_line(ast_new_while(cond, body), kw->line);
}

/* return 语句 */
static ASTNode *parse_return(Parser *p) {
    Token *kw = advance(p); /* 吞掉 return */
    ASTNode *expr = NULL;
    /* void 函数可能 return; 没有表达式 */
    if (current(p)->type != TOK_SEMICOLON) {
        expr = parse_expr(p);
    }
    expect(p, TOK_SEMICOLON, ";");
    return at_line(ast_new_return(expr), kw->line);
}

/* continue 语句 */
static ASTNode *parse_continue(Parser *p) {
    Token *kw = advance(p); /* 吞掉 continue */
    expect(p, TOK_SEMICOLON, ";");
    return at_line(ast_new_continue(), kw->line);
}

/* break 语句 */
static ASTNode *parse_break(Parser *p) {
    Token *kw = advance(p); /* 吞掉 break */
    expect(p, TOK_SEMICOLON, ";");
    return at_line(ast_new_break(), kw->line);
}

/* asm { ... } [;] —— 汇编文本已在词法阶段原样捕获 */
static ASTNode *parse_asm(Parser *p) {
    Token *tok = current(p);
    ASTNode *node = at_line(ast_new_asm(tok->literal), tok->line);
    advance(p);
    if (current(p)->type == TOK_SEMICOLON) {
        advance(p);
    }
    return node;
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

/* unsafe { ... } -- unsafe block (ADR-0032) */
static ASTNode *parse_unsafe_block(Parser *p) {
    Token *kw = advance(p); /* consume unsafe */
    ASTNode *block = parse_block(p);
    block->is_unsafe = 1;
    block->line = kw->line;
    return block;
}

static ASTNode *parse_static_assert(Parser *p) {
    Token *tok = advance(p);
    expect(p, TOK_LPAREN, "(");
    ASTNode *cond = parse_expr(p);
    const char *msg = NULL;
    if (current(p)->type == TOK_COMMA) {
        advance(p);
        if (current(p)->type != TOK_STRING) {
            Token *mt = current(p);
            diag_error(p->path, mt->line, mt->col,
                       "static_assert message must be a string literal");
            p->had_error = 1;
            return NULL;
        }
        msg = advance(p)->literal;
    }
    expect(p, TOK_RPAREN, ")");
    expect(p, TOK_SEMICOLON, ";");
    ASTNode *node = ast_new_static_assert(cond, msg);
    node->line = tok->line;
    return node;
}

static ASTNode *parse_defer(Parser *p) {
    Token *tok = advance(p);
    ASTNode *body = (current(p)->type == TOK_LBRACE) ? parse_block(p) : parse_stmt(p);
    ASTNode *node = ast_new_defer(body);
    node->line = tok->line;
    return node;
}

static ASTNode *parse_errdefer(Parser *p) {
    Token *tok = advance(p);
    ASTNode *body = (current(p)->type == TOK_LBRACE) ? parse_block(p) : parse_stmt(p);
    ASTNode *node = ast_new_errdefer(body);
    node->line = tok->line;
    return node;
}

/* stmt */
static ASTNode *parse_stmt(Parser *p) {
    if (handle_misplaced_cfg(p))
        return NULL;
    TokenType type = current(p)->type;

    switch (type) {
    case TOK_LET:
        return parse_var_decl(p);

    case TOK_EXTERN:
        if (peek_token(p)->type == TOK_LET) {
            diag_error(p->path, current(p)->line, current(p)->col,
                       "extern let is only allowed at top level");
            p->had_error = 1;
            advance(p); /* extern */
            (void)parse_var_decl(p);
            return NULL;
        }
        diag_error(p->path, current(p)->line, current(p)->col, "unexpected token '%s'",
                   current(p)->literal);
        p->had_error = 1;
        advance(p);
        return NULL;

    case TOK_IDENT:
        return parse_assign_or_call(p);

    case TOK_DEREFERENCE:
        return parse_deref_assign(p);

    case TOK_DELETE: {
        Token *kw = advance(p);
        diag_error(p->path, kw->line, 0,
                   "new/delete are removed; use explicit Allocator (alloc_raw/free_raw or Arena)");
        p->had_error = 1;
        while (current(p)->type != TOK_SEMICOLON && current(p)->type != TOK_RBRACE &&
               current(p)->type != TOK_EOF) {
            advance(p);
        }
        if (current(p)->type == TOK_SEMICOLON)
            advance(p);
        return at_line(ast_new_expr_stmt(ast_new_null()), kw->line);
    }

    case TOK_IF:
        return parse_if(p);

    case TOK_WHILE:
        return parse_while(p);

    case TOK_MATCH: {
        ASTNode *e = parse_expr(p);
        expect(p, TOK_SEMICOLON, ";");
        return ast_new_expr_stmt(e);
    }

    case TOK_RETURN:
        return parse_return(p);

    case TOK_CONTINUE:
        return parse_continue(p);

    case TOK_BREAK:
        return parse_break(p);

    case TOK_DEFER:
        return parse_defer(p);

    case TOK_ERRDEFER:
        return parse_errdefer(p);

    case TOK_STATIC_ASSERT:
        return parse_static_assert(p);

    case TOK_ASM:
        return parse_asm(p);

    case TOK_UNSAFE:
        return parse_unsafe_block(p);

    case TOK_RBRACE:
    case TOK_EOF:
        return NULL;

    default:
        diag_error(p->path, current(p)->line, current(p)->col, "unexpected token '%s'",
                   current(p)->literal);
        p->had_error = 1;
        advance(p);
        return NULL;
    }
}

/* func_def = [ "extern" [ "<abi>" ] ] [ "unsafe" ] "function" IDENT [ "[" type-params "]"
 *            "(" [params] ")" ":" type (block | ";") */
/* params = IDENT ":" type { "," IDENT ":" type } */
static ASTNode *parse_func_def(Parser *p, int is_exported) {
    int is_extern = 0;
    int call_abi = CALL_ABI_DEFAULT;
    if (current(p)->type == TOK_EXTERN) {
        is_extern = 1;
        advance(p);
        /* ADR-0053 决策 1.2：extern 后允许一个字符串字面量调用约定标签，
         * 合法值仅 C / win64 / sysv64 / efiapi（大小写敏感）。 */
        if (current(p)->type == TOK_STRING) {
            Token *abi = current(p);
            advance(p);
            if (strcmp(abi->literal, "C") == 0)
                call_abi = CALL_ABI_C;
            else if (strcmp(abi->literal, "win64") == 0)
                call_abi = CALL_ABI_WIN64;
            else if (strcmp(abi->literal, "sysv64") == 0)
                call_abi = CALL_ABI_SYSV64;
            else if (strcmp(abi->literal, "efiapi") == 0)
                call_abi = CALL_ABI_EFIAPI;
            else {
                diag_error(p->path, abi->line, 0, "unknown ABI '%s'", abi->literal);
                p->had_error = 1;
            }
        }
    }
    int is_unsafe = 0;
    int is_comptime = 0;
    if (current(p)->type == TOK_COMPTIME) {
        is_comptime = 1;
        advance(p);
    }
    if (current(p)->type == TOK_UNSAFE) {
        is_unsafe = 1;
        advance(p);
    }
    if (is_comptime && is_unsafe) {
        diag_error(p->path, current(p)->line, 0, "unsafe is not allowed in comptime context");
        p->had_error = 1;
    }

    expect(p, TOK_FUNCTION, "function");
    Token *name = expect(p, TOK_IDENT, "function name");

    /* 泛型函数类型参数（ADR-0028）：function name[T1, ...](...) —— 类型参数用方括号
     * 置于函数名之后，与值参数圆括号 (name: type) 无歧义。 */
    int saved = p->type_param_count;
    char **func_type_params = NULL;
    char **func_type_bounds = NULL; /* ADR-0035: 各类型参数的 trait 约束名 */
    int func_type_param_count = 0;
    if (current(p)->type == TOK_LBRACKET) {
        advance(p); /* 吞掉 [ */
        if (current(p)->type != TOK_RBRACKET) {
            for (;;) {
                Token *tp = expect(p, TOK_IDENT, "type parameter name");
                if (!tp || tp->type != TOK_IDENT)
                    break;
                if (parser_type_param_index(p, tp->literal) >= 0) {
                    diag_error(p->path, tp->line, 0, "duplicate type parameter '%s'", tp->literal);
                    p->had_error = 1;
                }
                if (func_type_param_count < PARSER_MAX_TYPE_PARAMS) {
                    if (func_type_param_count == 0) {
                        func_type_params = (char **)malloc(sizeof(char *) * PARSER_MAX_TYPE_PARAMS);
                        func_type_bounds = (char **)calloc(PARSER_MAX_TYPE_PARAMS, sizeof(char *));
                    }
                    func_type_params[func_type_param_count] = strdup(tp->literal);
                    /* ADR-0035 / BUG-123: 可选 `: TraitName` 或 `: ns::TraitName` 约束 */
                    if (current(p)->type == TOK_COLON) {
                        advance(p);
                        Token *bound = expect(p, TOK_IDENT, "trait bound name");
                        if (bound && bound->type == TOK_IDENT) {
                            char *bname = strdup(bound->literal);
                            while (current(p)->type == TOK_SCOPE) {
                                advance(p);
                                Token *seg = expect(p, TOK_IDENT, "trait bound name after '::'");
                                if (!seg || seg->type != TOK_IDENT) {
                                    p->had_error = 1;
                                    break;
                                }
                                char *qualified = join_qualified_name(bname, seg->literal);
                                free(bname);
                                bname = qualified;
                            }
                            func_type_bounds[func_type_param_count] = bname;
                        } else {
                            p->had_error = 1;
                        }
                    }
                    func_type_param_count++;
                    parser_push_type_param(p, tp->literal);
                } else {
                    diag_error(p->path, tp->line, 0, "too many type parameters");
                    p->had_error = 1;
                }
                if (current(p)->type != TOK_COMMA)
                    break;
                advance(p);
            }
        }
        expect(p, TOK_RBRACKET, "]");
    }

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
            params[param_count] = at_line(ast_new_ident(pname->literal), pname->line);
            is_array_param[param_count] = 0;
            /* 检查数组参数: name: type[] */
            if (current(p)->type == TOK_LBRACKET) {
                if (ptype == TYPE_STRING) {
                    diag_error(p->path, current(p)->line, 0,
                               "String[] parameters are not supported");
                    p->had_error = 1;
                    parser_pop_type_params(p, saved);
                    for (int fi = 0; fi < func_type_param_count; fi++) {
                        free(func_type_params[fi]);
                        if (func_type_bounds)
                            free(func_type_bounds[fi]);
                    }
                    free(func_type_params);
                    free(func_type_bounds);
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

    if ((is_extern && call_abi == CALL_ABI_DEFAULT) || current(p)->type == TOK_SEMICOLON) {
        /* 裸 extern 或前向声明（没有函数体）；带标签 extern 允许只写 ';' 声明 */
        expect(p, TOK_SEMICOLON, ";");
        ASTNode *decl = ast_new_extern_decl(ret_type, name->literal, params, param_types,
                                            param_count, is_array_param, is_extern);
        decl->line = name->line;
        decl->is_exported = is_exported;
        decl->is_unsafe = is_unsafe;
        decl->call_abi = call_abi;
        decl->func_type_params = func_type_params;
        decl->func_type_param_count = func_type_param_count;
        decl->func_type_bounds = func_type_bounds;
        parser_pop_type_params(p, saved);
        return decl;
    }

    ASTNode *body = parse_block(p);
    ASTNode *decl = ast_new_func_def(ret_type, name->literal, params, param_types, param_count,
                                     is_array_param, body);
    decl->line = name->line;
    decl->is_exported = is_exported;
    decl->is_unsafe = is_unsafe;
    decl->is_comptime = is_comptime;
    decl->call_abi = call_abi;
    decl->func_type_params = func_type_params;
    decl->func_type_param_count = func_type_param_count;
    decl->func_type_bounds = func_type_bounds;
    parser_pop_type_params(p, saved);
    return decl;
}

static char *parse_ns_path(Parser *p, const char *what) {
    Token *first = expect(p, TOK_IDENT, what);
    if (!first)
        return NULL;
    size_t cap = strlen(first->literal) + 32;
    char *buf = (char *)malloc(cap);
    if (!buf)
        return NULL;
    strcpy(buf, first->literal);
    while (current(p)->type == TOK_SCOPE) {
        advance(p);
        Token *seg = expect(p, TOK_IDENT, what);
        if (!seg)
            break;
        size_t need = strlen(buf) + 2 + strlen(seg->literal) + 1;
        if (need > cap) {
            cap = need * 2;
            char *tmp = (char *)realloc(buf, cap);
            if (!tmp) {
                free(buf);
                return NULL;
            }
            buf = tmp;
        }
        strcat(buf, "::");
        strcat(buf, seg->literal);
    }
    return buf;
}

static char *default_use_alias(const char *ns_path) {
    const char *last = strrchr(ns_path, ':');
    return strdup(last ? last + 1 : ns_path);
}

static int validate_section_name(Parser *p, const char *s, int line) {
    if (!s || !s[0]) {
        diag_error(p->path, line, 0, "invalid section name ''");
        p->had_error = 1;
        return 0;
    }
    size_t len = strlen(s);
    if (len > 127) {
        diag_error(p->path, line, 0, "invalid section name '%s' (max 127 bytes)", s);
        p->had_error = 1;
        return 0;
    }
    if (strcmp(s, ".text") == 0 || strcmp(s, ".data") == 0 || strcmp(s, ".bss") == 0 ||
        strcmp(s, ".rodata") == 0 || strcmp(s, ".rdata") == 0 || strcmp(s, ".const") == 0) {
        diag_error(p->path, line, 0, "cannot use default section '%s' in #[section]", s);
        p->had_error = 1;
        return 0;
    }
    size_t i = (s[0] == '.') ? 1 : 0;
    if (i >= len ||
        !((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z') || s[i] == '_')) {
        diag_error(p->path, line, 0, "invalid section name '%s'", s);
        p->had_error = 1;
        return 0;
    }
    for (i++; i < len; i++) {
        char c = s[i];
        if (c == '.') {
            if (i + 1 >= len || s[i + 1] == '.') {
                diag_error(p->path, line, 0, "invalid section name '%s'", s);
                p->had_error = 1;
                return 0;
            }
            continue;
        }
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '_')) {
            diag_error(p->path, line, 0, "invalid section name '%s'", s);
            p->had_error = 1;
            return 0;
        }
    }
    return 1;
}

static int validate_export_name(Parser *p, const char *s, int line) {
    if (!s || !s[0]) {
        diag_error(p->path, line, 0, "invalid export_name ''");
        p->had_error = 1;
        return 0;
    }
    size_t len = strlen(s);
    if (len > 127 ||
        !((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z') || s[0] == '_')) {
        diag_error(p->path, line, 0, "invalid export_name '%s'", s);
        p->had_error = 1;
        return 0;
    }
    for (size_t i = 1; i < len; i++) {
        char c = s[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '_')) {
            diag_error(p->path, line, 0, "invalid export_name '%s'", s);
            p->had_error = 1;
            return 0;
        }
    }
    return 1;
}

/* ADR-0053 决策 1.2/1.3：带 extern "<abi>" 标签的函数收尾。
 * - 显式写 private / package 报错（未写可见性视为合法，按公开导出处理）；
 * - 带标签的定义总是公开导出，未显式给 #[export_name] 时以源函数名作为对外符号名
 *   （复用 S1 的 export_name 链接名与重复导出检查单点路径）。 */
static void finalize_extern_abi_func(Parser *p, ASTNode *func) {
    if (!func || func->call_abi == CALL_ABI_DEFAULT)
        return;
    if (func->has_explicit_vis &&
        (func->visibility == VIS_PRIVATE || func->visibility == VIS_PACKAGE)) {
        diag_error(p->path, func->line, 0, "extern ABI function cannot be private or package");
        p->had_error = 1;
        return;
    }
    if (func->type != AST_FUNC_DEF)
        return;
    func->is_exported = 1;
    func->visibility = VIS_PUBLIC;
    if (!func->export_name)
        func->export_name = strdup(func->func_name);
}

/* program = [module_decl] { import | use | [export] (func_def | let_decl) } */
ASTNode *parser_parse_program(Parser *p) {
    ASTNode *program = ast_new_program();
    int module_declaration_allowed = 1;
    int has_pending_layout = 0;
    StructLayout pending_layout = LAYOUT_DEFAULT;
    int pending_layout_line = 0;
    int has_pending_align = 0;
    int pending_align = 0;
    int pending_align_line = 0;
    int has_pending_must_use = 0;
    int pending_must_use_line = 0;
    int has_pending_naked = 0;
    int pending_naked_line = 0;
    int has_pending_interrupt = 0;
    int pending_interrupt_line = 0;
    int has_pending_panic_handler = 0;
    int pending_panic_handler_line = 0;
    int has_pending_linker_symbol = 0;
    int pending_linker_symbol_line = 0;
    int has_pending_section = 0;
    char *pending_section = NULL;
    int pending_section_line = 0;
    int has_pending_export_name = 0;
    char *pending_export_name = NULL;
    int pending_export_name_line = 0;

    while (current(p)->type != TOK_EOF && !p->had_error) {
        TokenType t = current(p)->type;

        if (t == TOK_HASH) {
            int cfg_r = handle_top_cfg_block(p);
            if (cfg_r < 0)
                continue;
            if (cfg_r == 2) {
                /* Inactive #[cfg] item: drop any pending attribute state of the skipped item. */
                has_pending_layout = 0;
                pending_layout = LAYOUT_DEFAULT;
                pending_layout_line = 0;
                has_pending_align = 0;
                pending_align = 0;
                pending_align_line = 0;
                has_pending_must_use = 0;
                pending_must_use_line = 0;
                has_pending_naked = 0;
                pending_naked_line = 0;
                has_pending_interrupt = 0;
                pending_interrupt_line = 0;
                has_pending_panic_handler = 0;
                pending_panic_handler_line = 0;
                has_pending_linker_symbol = 0;
                pending_linker_symbol_line = 0;
                free(pending_section);
                pending_section = NULL;
                has_pending_section = 0;
                pending_section_line = 0;
                free(pending_export_name);
                pending_export_name = NULL;
                has_pending_export_name = 0;
                pending_export_name_line = 0;
            }
            if (cfg_r != 0)
                continue;
        }

        if (t == TOK_HASH) {
            module_declaration_allowed = 0;
            Token *htok = advance(p);
            expect(p, TOK_LBRACKET, "[");
            Token *attr = expect(p, TOK_IDENT, "attribute name");
            if (attr && strcmp(attr->literal, "layout") == 0) {
                expect(p, TOK_LPAREN, "(");
                Token *mode = expect(p, TOK_IDENT, "layout mode");
                expect(p, TOK_RPAREN, ")");
                expect(p, TOK_RBRACKET, "]");
                if (mode) {
                    if (strcmp(mode->literal, "auto") == 0)
                        pending_layout = LAYOUT_AUTO;
                    else if (strcmp(mode->literal, "C") == 0)
                        pending_layout = LAYOUT_C;
                    else if (strcmp(mode->literal, "packed") == 0)
                        pending_layout = LAYOUT_PACKED;
                    else {
                        diag_error(p->path, mode->line, 0, "unknown layout '%s'", mode->literal);
                        p->had_error = 1;
                    }
                }
                has_pending_layout = 1;
                pending_layout_line = htok->line;
            } else if (attr && strcmp(attr->literal, "packed") == 0) {
                expect(p, TOK_RBRACKET, "]");
                pending_layout = LAYOUT_PACKED;
                has_pending_layout = 1;
                pending_layout_line = htok->line;
            } else if (attr && strcmp(attr->literal, "align") == 0) {
                expect(p, TOK_LPAREN, "(");
                Token *ntok = current(p);
                long nval = 0;
                int valid_n = 0;
                if (ntok->type == TOK_NUMBER) {
                    char *endp = NULL;
                    nval = strtol(ntok->literal, &endp, 0);
                    if (endp && *endp == '\0' &&
                        (nval == 1 || nval == 2 || nval == 4 || nval == 8 || nval == 16))
                        valid_n = 1;
                }
                if (!valid_n) {
                    diag_error(p->path, ntok->line, 0,
                               "align attribute requires N to be a power of two between 1 and 16");
                    p->had_error = 1;
                }
                if (ntok->type != TOK_RPAREN && ntok->type != TOK_RBRACKET && ntok->type != TOK_EOF)
                    advance(p);
                expect(p, TOK_RPAREN, ")");
                expect(p, TOK_RBRACKET, "]");
                if (valid_n) {
                    pending_align = (int)nval;
                    has_pending_align = 1;
                    pending_align_line = htok->line;
                }
            } else if (attr && strcmp(attr->literal, "must_use") == 0) {
                if (current(p)->type == TOK_LPAREN) {
                    advance(p);
                    expect(p, TOK_STRING, "must_use reason string");
                    expect(p, TOK_RPAREN, ")");
                }
                expect(p, TOK_RBRACKET, "]");
                has_pending_must_use = 1;
                pending_must_use_line = htok->line;
            } else if (attr && strcmp(attr->literal, "naked") == 0) {
                expect(p, TOK_RBRACKET, "]");
                has_pending_naked = 1;
                pending_naked_line = htok->line;
            } else if (attr && strcmp(attr->literal, "interrupt") == 0) {
                expect(p, TOK_RBRACKET, "]");
                has_pending_interrupt = 1;
                pending_interrupt_line = htok->line;
            } else if (attr && strcmp(attr->literal, "panic_handler") == 0) {
                expect(p, TOK_RBRACKET, "]");
                has_pending_panic_handler = 1;
                pending_panic_handler_line = htok->line;
            } else if (attr && strcmp(attr->literal, "linker_symbol") == 0) {
                expect(p, TOK_RBRACKET, "]");
                has_pending_linker_symbol = 1;
                pending_linker_symbol_line = htok->line;
            } else if (attr && strcmp(attr->literal, "section") == 0) {
                expect(p, TOK_LPAREN, "(");
                Token *stok = current(p);
                if (stok->type != TOK_STRING) {
                    diag_error(p->path, stok->line, 0,
                               "section attribute requires a string literal");
                    p->had_error = 1;
                } else {
                    advance(p);
                    if (has_pending_section) {
                        diag_error(p->path, htok->line, 0, "duplicate section attribute");
                        p->had_error = 1;
                    } else if (validate_section_name(p, stok->literal, stok->line)) {
                        pending_section = strdup(stok->literal);
                        has_pending_section = 1;
                        pending_section_line = htok->line;
                    }
                }
                expect(p, TOK_RPAREN, ")");
                expect(p, TOK_RBRACKET, "]");
            } else if (attr && strcmp(attr->literal, "export_name") == 0) {
                expect(p, TOK_LPAREN, "(");
                Token *stok = current(p);
                if (stok->type != TOK_STRING) {
                    diag_error(p->path, stok->line, 0,
                               "export_name attribute requires a string literal");
                    p->had_error = 1;
                } else {
                    advance(p);
                    if (has_pending_export_name) {
                        diag_error(p->path, htok->line, 0, "duplicate export_name attribute");
                        p->had_error = 1;
                    } else if (validate_export_name(p, stok->literal, stok->line)) {
                        pending_export_name = strdup(stok->literal);
                        has_pending_export_name = 1;
                        pending_export_name_line = htok->line;
                    }
                }
                expect(p, TOK_RPAREN, ")");
                expect(p, TOK_RBRACKET, "]");
            } else {
                diag_error(p->path, attr ? attr->line : htok->line, 0, "unknown attribute '%s'",
                           attr ? attr->literal : "");
                p->had_error = 1;
                while (current(p)->type != TOK_RBRACKET && current(p)->type != TOK_EOF)
                    advance(p);
                if (current(p)->type == TOK_RBRACKET)
                    advance(p);
            }
            continue;
        }

        if (has_pending_layout && t != TOK_HASH) {
            int ok_target = (t == TOK_STRUCT || t == TOK_UNION || t == TOK_CLASS);
            if (!ok_target && (t == TOK_PUBLIC || t == TOK_PACKAGE || t == TOK_PRIVATE) &&
                p->pos + 1 < p->count &&
                (p->tokens[p->pos + 1]->type == TOK_STRUCT ||
                 p->tokens[p->pos + 1]->type == TOK_UNION ||
                 p->tokens[p->pos + 1]->type == TOK_CLASS)) {
                ok_target = 1;
            }
            if (!ok_target) {
                diag_error(p->path, pending_layout_line, 0,
                           "layout attribute must precede a struct or class");
                p->had_error = 1;
                has_pending_layout = 0;
                pending_layout = LAYOUT_DEFAULT;
            }
        }
        if (has_pending_align && t != TOK_HASH) {
            int ok_target = (t == TOK_STRUCT || t == TOK_UNION || t == TOK_CLASS);
            if (!ok_target && (t == TOK_PUBLIC || t == TOK_PACKAGE || t == TOK_PRIVATE) &&
                p->pos + 1 < p->count &&
                (p->tokens[p->pos + 1]->type == TOK_STRUCT ||
                 p->tokens[p->pos + 1]->type == TOK_UNION ||
                 p->tokens[p->pos + 1]->type == TOK_CLASS)) {
                ok_target = 1;
            }
            if (!ok_target) {
                diag_error(p->path, pending_align_line, 0,
                           "align attribute must precede a struct or class");
                p->had_error = 1;
                has_pending_align = 0;
                pending_align = 0;
            }
        }
        if (has_pending_must_use && t != TOK_HASH) {
            int ok_target = (t == TOK_FUNCTION || t == TOK_EXTERN || t == TOK_STRUCT ||
                             t == TOK_UNION || t == TOK_CLASS);
            if (!ok_target &&
                (t == TOK_EXPORT || t == TOK_PUBLIC || t == TOK_PACKAGE || t == TOK_PRIVATE) &&
                p->pos + 1 < p->count) {
                TokenType nt = p->tokens[p->pos + 1]->type;
                ok_target = (nt == TOK_FUNCTION || nt == TOK_EXTERN || nt == TOK_STRUCT ||
                             nt == TOK_UNION || nt == TOK_CLASS);
            }
            if (!ok_target) {
                diag_error(p->path, pending_must_use_line, 0,
                           "must_use attribute must precede a function, extern, struct, or class");
                p->had_error = 1;
                has_pending_must_use = 0;
            }
        }
        if ((has_pending_naked || has_pending_interrupt) && t != TOK_HASH) {
            int ok_target = (t == TOK_FUNCTION || t == TOK_UNSAFE ||
                             (t == TOK_EXTERN && token_starts_tagged_extern_at(p, 0)));
            if (!ok_target &&
                (t == TOK_EXPORT || t == TOK_PUBLIC || t == TOK_PACKAGE || t == TOK_PRIVATE) &&
                p->pos + 1 < p->count &&
                (p->tokens[p->pos + 1]->type == TOK_FUNCTION ||
                 p->tokens[p->pos + 1]->type == TOK_UNSAFE ||
                 (p->tokens[p->pos + 1]->type == TOK_EXTERN &&
                  token_starts_tagged_extern_at(p, 1)))) {
                ok_target = 1;
            }
            if (!ok_target) {
                diag_error(p->path, has_pending_naked ? pending_naked_line : pending_interrupt_line,
                           0,
                           has_pending_naked ? "naked attribute must precede a function"
                                             : "interrupt attribute must precede a function");
                p->had_error = 1;
                has_pending_naked = 0;
                has_pending_interrupt = 0;
            }
        }
        if (has_pending_panic_handler && t != TOK_HASH) {
            int ok_target = (t == TOK_FUNCTION || t == TOK_UNSAFE ||
                             (t == TOK_EXTERN && token_starts_tagged_extern_at(p, 0)));
            if (!ok_target &&
                (t == TOK_EXPORT || t == TOK_PUBLIC || t == TOK_PACKAGE || t == TOK_PRIVATE) &&
                p->pos + 1 < p->count &&
                (p->tokens[p->pos + 1]->type == TOK_FUNCTION ||
                 p->tokens[p->pos + 1]->type == TOK_UNSAFE ||
                 (p->tokens[p->pos + 1]->type == TOK_EXTERN &&
                  token_starts_tagged_extern_at(p, 1)))) {
                ok_target = 1;
            }
            if (!ok_target) {
                diag_error(p->path, pending_panic_handler_line, 0,
                           "panic_handler attribute must precede a function");
                p->had_error = 1;
                has_pending_panic_handler = 0;
            }
        }
        if (has_pending_linker_symbol && t != TOK_HASH) {
            int ok_target = (t == TOK_EXTERN && peek_token(p)->type == TOK_LET);
            if (!ok_target &&
                (t == TOK_EXPORT || t == TOK_PUBLIC || t == TOK_PACKAGE || t == TOK_PRIVATE) &&
                p->pos + 1 < p->count && p->tokens[p->pos + 1]->type == TOK_EXTERN &&
                peek_token_at(p, 2)->type == TOK_LET) {
                ok_target = 1;
            }
            if (!ok_target) {
                diag_error(p->path, pending_linker_symbol_line, 0,
                           "linker_symbol attribute must precede an extern let declaration");
                p->had_error = 1;
                has_pending_linker_symbol = 0;
            }
        }
        if (has_pending_section && t != TOK_HASH) {
            int ok_target = (t == TOK_FUNCTION || t == TOK_UNSAFE || t == TOK_LET ||
                             (t == TOK_EXTERN && token_starts_tagged_extern_at(p, 0)));
            if (!ok_target &&
                (t == TOK_EXPORT || t == TOK_PUBLIC || t == TOK_PACKAGE || t == TOK_PRIVATE) &&
                p->pos + 1 < p->count) {
                TokenType nt = p->tokens[p->pos + 1]->type;
                ok_target = (nt == TOK_FUNCTION || nt == TOK_UNSAFE || nt == TOK_LET ||
                             (nt == TOK_EXTERN && token_starts_tagged_extern_at(p, 1)));
            }
            if (!ok_target) {
                diag_error(p->path, pending_section_line, 0,
                           "section attribute must precede a function definition or a global "
                           "variable definition");
                p->had_error = 1;
                has_pending_section = 0;
                free(pending_section);
                pending_section = NULL;
            }
        }
        if (has_pending_export_name && t != TOK_HASH) {
            int ok_target = (t == TOK_FUNCTION || t == TOK_UNSAFE || t == TOK_LET ||
                             (t == TOK_EXTERN && token_starts_tagged_extern_at(p, 0)));
            if (!ok_target &&
                (t == TOK_EXPORT || t == TOK_PUBLIC || t == TOK_PACKAGE || t == TOK_PRIVATE) &&
                p->pos + 1 < p->count) {
                TokenType nt = p->tokens[p->pos + 1]->type;
                ok_target = (nt == TOK_FUNCTION || nt == TOK_UNSAFE || nt == TOK_LET ||
                             (nt == TOK_EXTERN && token_starts_tagged_extern_at(p, 1)));
            }
            if (!ok_target) {
                diag_error(p->path, pending_export_name_line, 0,
                           "export_name attribute must precede a function definition or a global "
                           "variable definition");
                p->had_error = 1;
                has_pending_export_name = 0;
                free(pending_export_name);
                pending_export_name = NULL;
            }
        }

        if (t == TOK_NAMESPACE) {
            Token *ns_token = advance(p);
            if (!module_declaration_allowed || program->namespace_name) {
                diag_error(p->path, ns_token->line, 0,
                           "namespace declaration must appear once at the beginning of the file");
                p->had_error = 1;
                break;
            }
            char *name = parse_ns_path(p, "namespace name");
            expect(p, TOK_SEMICOLON, ";");
            if (!p->had_error) {
                program->namespace_name = name;
                program->namespace_line = ns_token->line;
            } else
                free(name);
        } else if (t == TOK_IMPORT) {
            module_declaration_allowed = 0;
            Token *import_token = advance(p);
            Token *path = expect(p, TOK_STRING, "module path string");
            char *alias = NULL;
            /* import "x" as alias; （不用保留字 as，避免破坏既有标识符） */
            if (current(p)->type == TOK_IDENT && strcmp(current(p)->literal, "as") == 0) {
                advance(p);
                Token *alias_token = expect(p, TOK_IDENT, "import alias");
                alias = strdup(alias_token->literal);
            }
            expect(p, TOK_SEMICOLON, ";");
            ASTNode *import_node = ast_new_import(path->literal);
            import_node->line = import_token->line;
            import_node->import_alias = alias;
            ast_add_stmt(program, import_node);
            parser_record_import_alias(p,
                                       alias ? strdup(alias) : default_import_alias(path->literal));
        } else if (t == TOK_IDENT && strcmp(current(p)->literal, "use") == 0 &&
                   p->pos + 1 < p->count && p->tokens[p->pos + 1]->type == TOK_IDENT) {
            module_declaration_allowed = 0;
            Token *use_token = advance(p);
            char *path = parse_ns_path(p, "namespace path");
            char *alias = NULL;
            if (current(p)->type == TOK_IDENT && strcmp(current(p)->literal, "as") == 0) {
                advance(p);
                Token *alias_token = expect(p, TOK_IDENT, "use alias");
                alias = alias_token ? strdup(alias_token->literal) : NULL;
            }
            expect(p, TOK_SEMICOLON, ";");
            if (path && !p->had_error) {
                ASTNode *use_node = ast_new_use(path);
                use_node->line = use_token->line;
                use_node->import_alias = alias;
                ast_add_stmt(program, use_node);
                parser_record_import_alias(p, alias ? strdup(alias) : default_use_alias(path));
            } else {
                free(alias);
            }
            free(path);
        } else if (t == TOK_EXPORT || t == TOK_PUBLIC || t == TOK_PACKAGE || t == TOK_PRIVATE) {
            module_declaration_allowed = 0;
            Visibility vis = VIS_PUBLIC;
            if (t == TOK_PACKAGE)
                vis = VIS_PACKAGE;
            else if (t == TOK_PRIVATE)
                vis = VIS_PRIVATE;
            const char *kw = current(p)->literal;
            advance(p);
            TokenType nt = current(p)->type;
            int is_extern_let_tok = (nt == TOK_EXTERN && peek_token(p)->type == TOK_LET);
            int is_tagged_extern_tok = (nt == TOK_EXTERN && token_starts_tagged_extern_at(p, 0));
            if (nt != TOK_FUNCTION && nt != TOK_UNSAFE && nt != TOK_COMPTIME && nt != TOK_LET &&
                nt != TOK_LINEAR && !is_extern_let_tok && !is_tagged_extern_tok &&
                !is_struct_or_enum_keyword(p)) {
                diag_error(p->path, current(p)->line, 0,
                           "%s must precede a function, type, or global variable", kw);
                p->had_error = 1;
                advance(p);
                continue;
            }
            if (is_extern_let_tok) {
                ASTNode *decl = parse_extern_let(p, vis, 1, has_pending_linker_symbol);
                has_pending_linker_symbol = 0;
                if (decl)
                    ast_add_stmt(program, decl);
                continue;
            }
            if (nt == TOK_FUNCTION || nt == TOK_UNSAFE || nt == TOK_COMPTIME ||
                is_tagged_extern_tok) {
                ASTNode *func = parse_func_def(p, vis != VIS_PRIVATE);
                if (func) {
                    func->visibility = vis;
                    func->has_explicit_vis = 1;
                    if (has_pending_must_use) {
                        if (func->func_ret_type == TYPE_VOID) {
                            diag_error(p->path, pending_must_use_line, 0,
                                       "must_use attribute cannot be applied to void function");
                            p->had_error = 1;
                        }
                        func->is_must_use = 1;
                        has_pending_must_use = 0;
                    }
                    if (has_pending_naked && has_pending_interrupt) {
                        diag_error(p->path, pending_naked_line, 0,
                                   "function cannot be both naked and interrupt");
                        p->had_error = 1;
                    }
                    if (has_pending_naked) {
                        if (func->func_ret_type != TYPE_VOID) {
                            diag_error(p->path, pending_naked_line, 0,
                                       "naked attribute requires void return type");
                            p->had_error = 1;
                        }
                        func->is_naked = 1;
                        has_pending_naked = 0;
                    }
                    if (has_pending_interrupt) {
                        if (func->param_count != 0 ||
                            (func->func_ret_type != TYPE_VOID && func->func_ret_type != TYPE_UNIT &&
                             func->func_ret_type != TYPE_NEVER)) {
                            diag_error(p->path, pending_interrupt_line, 0,
                                       "'#[interrupt]' function must take no parameters and return "
                                       "void, (), or never");
                            p->had_error = 1;
                        }
                        func->is_interrupt = 1;
                        has_pending_interrupt = 0;
                    }
                    if (has_pending_panic_handler) {
                        func->is_panic_handler = 1;
                        has_pending_panic_handler = 0;
                    }
                    if (has_pending_section) {
                        if (func->type != AST_FUNC_DEF) {
                            diag_error(p->path, pending_section_line, 0,
                                       "section attribute must precede a function definition or a "
                                       "global variable definition");
                            p->had_error = 1;
                            free(pending_section);
                        } else {
                            func->section_name = pending_section;
                        }
                        pending_section = NULL;
                        has_pending_section = 0;
                    }
                    if (has_pending_export_name) {
                        if (func->type != AST_FUNC_DEF) {
                            diag_error(p->path, pending_export_name_line, 0,
                                       "export_name attribute must precede a function definition "
                                       "or a global variable definition");
                            p->had_error = 1;
                            free(pending_export_name);
                        } else if (vis == VIS_PRIVATE || vis == VIS_PACKAGE) {
                            diag_error(p->path, pending_export_name_line, 0,
                                       "export_name cannot be private or package");
                            p->had_error = 1;
                            free(pending_export_name);
                        } else {
                            func->export_name = pending_export_name;
                            func->is_exported = 1;
                        }
                        pending_export_name = NULL;
                        has_pending_export_name = 0;
                    }
                    finalize_extern_abi_func(p, func);
                    ast_add_stmt(program, func);
                }
                continue;
            }
            if (nt == TOK_LINEAR) {
                Token *lkw = advance(p);
                TokenType lt = current(p)->type;
                if (lt == TOK_ENUM) {
                    ASTNode *decl = parse_enum_decl(p);
                    if (decl) {
                        decl->is_linear = 1;
                        {
                            EnumDef *ed = enum_registry_lookup(decl->enum_name);
                            if (ed)
                                ed->is_linear = 1;
                        }
                        decl->visibility = vis;
                        decl->has_explicit_vis = 1;
                        decl->is_exported = (vis != VIS_PRIVATE);
                        ast_add_stmt(program, decl);
                    }
                    continue;
                }
                if (lt == TOK_STRUCT || lt == TOK_CLASS) {
                    ASTNode *decl = parse_struct_decl(p);
                    if (decl) {
                        decl->is_linear = 1;
                        {
                            StructDef *sd = struct_registry_lookup(decl->struct_name);
                            if (sd)
                                sd->is_linear = 1;
                        }
                        decl->visibility = vis;
                        decl->has_explicit_vis = 1;
                        decl->is_exported = (vis != VIS_PRIVATE);
                        if (has_pending_layout) {
                            decl->struct_layout = pending_layout;
                            has_pending_layout = 0;
                            pending_layout = LAYOUT_DEFAULT;
                        }
                        if (has_pending_align) {
                            decl->explicit_align = pending_align;
                            has_pending_align = 0;
                            pending_align = 0;
                        }
                        if (has_pending_must_use) {
                            decl->is_must_use = 1;
                            has_pending_must_use = 0;
                        }
                        struct_registry_register(decl, p->path);
                        ast_add_stmt(program, decl);
                    }
                    continue;
                }
                if (lt == TOK_TYPE) {
                    ASTNode *tdecl = parse_type_decl(p);
                    if (tdecl) {
                        tdecl->is_linear = 1;
                        if (tdecl->type_body) {
                            tdecl->type_body->is_linear = 1;
                            {
                                StructDef *sd =
                                    struct_registry_lookup(tdecl->type_body->struct_name);
                                if (sd)
                                    sd->is_linear = 1;
                            }
                        }
                        tdecl->visibility = vis;
                        tdecl->has_explicit_vis = 1;
                        tdecl->is_exported = (vis != VIS_PRIVATE);
                        ast_add_stmt(program, tdecl);
                    }
                    continue;
                }
                diag_error(p->path, lkw->line, 0, "expected struct, enum, or type after linear");
                p->had_error = 1;
                continue;
            }
            if (is_struct_or_enum_keyword(p)) {
                ASTNode *decl = (nt == TOK_ENUM) ? parse_enum_decl(p) : parse_struct_decl(p);
                if (decl) {
                    decl->visibility = vis;
                    decl->has_explicit_vis = 1;
                    decl->is_exported = (vis != VIS_PRIVATE);
                    if (nt != TOK_ENUM && has_pending_layout) {
                        decl->struct_layout = pending_layout;
                        has_pending_layout = 0;
                        pending_layout = LAYOUT_DEFAULT;
                    }
                    if (nt != TOK_ENUM && has_pending_align) {
                        decl->explicit_align = pending_align;
                        has_pending_align = 0;
                        pending_align = 0;
                    }
                    if (nt != TOK_ENUM && has_pending_must_use) {
                        decl->is_must_use = 1;
                        has_pending_must_use = 0;
                    }
                    if (nt != TOK_ENUM)
                        struct_registry_register(decl, p->path);
                    ast_add_stmt(program, decl);
                }
                continue;
            }
            advance(p); /* <vis> let */
            Token *var_name = expect(p, TOK_IDENT, "variable name");
            expect(p, TOK_COLON, ":");
            VarType vtype = parse_type_spec(p);
            ASTNode *decl = NULL;
            if (current(p)->type == TOK_LBRACKET) {
                if (vtype == TYPE_STRING) {
                    diag_error(p->path, current(p)->line, 0, "String arrays are not supported");
                    p->had_error = 1;
                    return program;
                }
                advance(p);
                Token *size_token = expect(p, TOK_NUMBER, "array size");
                expect(p, TOK_RBRACKET, "]");
                decl = at_line(ast_new_array_decl(vtype, var_name->literal,
                                                  (int)parse_int_literal(size_token->literal)),
                               var_name->line);
                if (current(p)->type == TOK_ASSIGN) {
                    advance(p);
                    decl->array_init = parse_expr(p);
                }
            } else {
                ASTNode *init = NULL;
                if (current(p)->type == TOK_ASSIGN) {
                    advance(p);
                    init = parse_expr(p);
                }
                decl = at_line(ast_new_var_decl(vtype, var_name->literal, init), var_name->line);
            }
            decl->is_exported = (vis != VIS_PRIVATE);
            decl->visibility = vis;
            decl->has_explicit_vis = 1;
            if (has_pending_section) {
                decl->section_name = pending_section;
                pending_section = NULL;
                has_pending_section = 0;
            }
            if (has_pending_export_name) {
                if (vis == VIS_PRIVATE || vis == VIS_PACKAGE) {
                    diag_error(p->path, pending_export_name_line, 0,
                               "export_name cannot be private or package");
                    p->had_error = 1;
                    free(pending_export_name);
                } else {
                    decl->export_name = pending_export_name;
                    decl->is_exported = 1;
                }
                pending_export_name = NULL;
                has_pending_export_name = 0;
            }
            ast_add_stmt(program, decl);
            expect(p, TOK_SEMICOLON, ";");
        } else if (t == TOK_LINEAR) {
            module_declaration_allowed = 0;
            Token *lkw = advance(p);
            TokenType lt = current(p)->type;
            if (lt == TOK_ENUM) {
                ASTNode *decl = parse_enum_decl(p);
                if (decl) {
                    decl->is_linear = 1;
                    {
                        EnumDef *ed = enum_registry_lookup(decl->enum_name);
                        if (ed)
                            ed->is_linear = 1;
                    }
                    ast_add_stmt(program, decl);
                }
            } else if (lt == TOK_STRUCT || lt == TOK_CLASS) {
                ASTNode *decl = parse_struct_decl(p);
                if (decl) {
                    decl->is_linear = 1;
                    {
                        StructDef *sd = struct_registry_lookup(decl->struct_name);
                        if (sd)
                            sd->is_linear = 1;
                    }
                    if (has_pending_layout) {
                        decl->struct_layout = pending_layout;
                        has_pending_layout = 0;
                        pending_layout = LAYOUT_DEFAULT;
                    }
                    if (has_pending_align) {
                        decl->explicit_align = pending_align;
                        has_pending_align = 0;
                        pending_align = 0;
                    }
                    if (has_pending_must_use) {
                        decl->is_must_use = 1;
                        has_pending_must_use = 0;
                    }
                    struct_registry_register(decl, p->path);
                    ast_add_stmt(program, decl);
                }
            } else if (lt == TOK_TYPE) {
                ASTNode *tdecl = parse_type_decl(p);
                if (tdecl) {
                    tdecl->is_linear = 1;
                    if (tdecl->type_body) {
                        tdecl->type_body->is_linear = 1;
                        {
                            StructDef *sd = struct_registry_lookup(tdecl->type_body->struct_name);
                            if (sd)
                                sd->is_linear = 1;
                        }
                    }
                    tdecl->is_exported = 1;
                    ast_add_stmt(program, tdecl);
                }
            } else {
                diag_error(p->path, lkw->line, 0, "expected struct, enum, or type after linear");
                p->had_error = 1;
            }
        } else if (t == TOK_TYPE) {
            module_declaration_allowed = 0;
            ASTNode *tdecl = parse_type_decl(p);
            if (tdecl) {
                tdecl->is_exported = 1;
                ast_add_stmt(program, tdecl);
            }
        } else if (t == TOK_TRAIT) {
            module_declaration_allowed = 0;
            ASTNode *tdecl = parse_trait_decl(p);
            if (tdecl) {
                tdecl->is_exported = 1;
                ast_add_stmt(program, tdecl);
            }
        } else if (t == TOK_IDENT && strcmp(current(p)->literal, "impl") == 0) {
            module_declaration_allowed = 0;
            ASTNode *idecl = parse_impl_trait(p);
            if (idecl)
                ast_add_stmt(program, idecl);
        } else if (is_struct_or_enum_keyword(p)) {
            module_declaration_allowed = 0;
            if (current(p)->type == TOK_ENUM) {
                ASTNode *decl = parse_enum_decl(p);
                if (decl)
                    ast_add_stmt(program, decl);
            } else {
                ASTNode *decl = parse_struct_decl(p);
                if (decl) {
                    if (has_pending_layout) {
                        decl->struct_layout = pending_layout;
                        has_pending_layout = 0;
                        pending_layout = LAYOUT_DEFAULT;
                    }
                    if (has_pending_align) {
                        decl->explicit_align = pending_align;
                        has_pending_align = 0;
                        pending_align = 0;
                    }
                    if (has_pending_must_use) {
                        decl->is_must_use = 1;
                        has_pending_must_use = 0;
                    }
                    struct_registry_register(decl, p->path);
                    ast_add_stmt(program, decl);
                }
            }
        } else if (t == TOK_STATIC_ASSERT) {
            module_declaration_allowed = 0;
            ASTNode *sa = parse_static_assert(p);
            if (sa)
                ast_add_stmt(program, sa);
        } else if (t == TOK_EXTERN && peek_token(p)->type == TOK_LET) {
            module_declaration_allowed = 0;
            ASTNode *decl = parse_extern_let(p, VIS_PUBLIC, 0, has_pending_linker_symbol);
            has_pending_linker_symbol = 0;
            if (decl)
                ast_add_stmt(program, decl);
        } else if (t == TOK_FUNCTION || t == TOK_EXTERN || t == TOK_UNSAFE || t == TOK_COMPTIME) {
            module_declaration_allowed = 0;
            ASTNode *func = parse_func_def(p, 0);
            if (func) {
                if (has_pending_must_use) {
                    if (func->func_ret_type == TYPE_VOID) {
                        diag_error(p->path, pending_must_use_line, 0,
                                   "must_use attribute cannot be applied to void function");
                        p->had_error = 1;
                    }
                    func->is_must_use = 1;
                    has_pending_must_use = 0;
                }
                if (has_pending_naked && has_pending_interrupt) {
                    diag_error(p->path, pending_naked_line, 0,
                               "function cannot be both naked and interrupt");
                    p->had_error = 1;
                }
                if (has_pending_naked) {
                    if (func->func_ret_type != TYPE_VOID) {
                        diag_error(p->path, pending_naked_line, 0,
                                   "naked attribute requires void return type");
                        p->had_error = 1;
                    }
                    func->is_naked = 1;
                    has_pending_naked = 0;
                }
                if (has_pending_interrupt) {
                    if (func->param_count != 0 ||
                        (func->func_ret_type != TYPE_VOID && func->func_ret_type != TYPE_UNIT &&
                         func->func_ret_type != TYPE_NEVER)) {
                        diag_error(p->path, pending_interrupt_line, 0,
                                   "'#[interrupt]' function must take no parameters and return "
                                   "void, (), or never");
                        p->had_error = 1;
                    }
                    func->is_interrupt = 1;
                    has_pending_interrupt = 0;
                }
                if (has_pending_panic_handler) {
                    func->is_panic_handler = 1;
                    has_pending_panic_handler = 0;
                }
                if (has_pending_section) {
                    if (func->type != AST_FUNC_DEF) {
                        diag_error(p->path, pending_section_line, 0,
                                   "section attribute must precede a function definition or a "
                                   "global variable definition");
                        p->had_error = 1;
                        free(pending_section);
                    } else {
                        func->section_name = pending_section;
                    }
                    pending_section = NULL;
                    has_pending_section = 0;
                }
                if (has_pending_export_name) {
                    if (func->type != AST_FUNC_DEF) {
                        diag_error(p->path, pending_export_name_line, 0,
                                   "export_name attribute must precede a function definition or a "
                                   "global variable definition");
                        p->had_error = 1;
                        free(pending_export_name);
                    } else {
                        func->export_name = pending_export_name;
                        func->is_exported = 1;
                        func->visibility = VIS_PUBLIC;
                    }
                    pending_export_name = NULL;
                    has_pending_export_name = 0;
                }
                finalize_extern_abi_func(p, func);
                ast_add_stmt(program, func);
            }
        } else if (t == TOK_LET) {
            module_declaration_allowed = 0;
            /* 全局变量或数组声明: let IDENT : type [ "[" NUMBER "]" ] [ "=" expr ] ";" */
            advance(p); /* 吞掉 let */
            Token *var_name = expect(p, TOK_IDENT, "variable name");
            expect(p, TOK_COLON, ":");
            VarType vtype = parse_type_spec(p);

            if (current(p)->type == TOK_LBRACKET) {
                if (vtype == TYPE_STRING) {
                    diag_error(p->path, current(p)->line, 0, "String arrays are not supported");
                    p->had_error = 1;
                    return program;
                }
                advance(p);
                Token *size_token = expect(p, TOK_NUMBER, "array size");
                expect(p, TOK_RBRACKET, "]");
                ASTNode *adecl =
                    at_line(ast_new_array_decl(vtype, var_name->literal,
                                               (int)parse_int_literal(size_token->literal)),
                            var_name->line);
                if (current(p)->type == TOK_ASSIGN) {
                    advance(p);
                    adecl->array_init = parse_expr(p);
                }
                if (has_pending_section) {
                    adecl->section_name = pending_section;
                    pending_section = NULL;
                    has_pending_section = 0;
                }
                if (has_pending_export_name) {
                    adecl->export_name = pending_export_name;
                    adecl->is_exported = 1;
                    adecl->visibility = VIS_PUBLIC;
                    pending_export_name = NULL;
                    has_pending_export_name = 0;
                }
                ast_add_stmt(program, adecl);
            } else {
                ASTNode *init = NULL;
                if (current(p)->type == TOK_ASSIGN) {
                    advance(p);
                    init = parse_expr(p);
                }
                ASTNode *decl =
                    at_line(ast_new_var_decl(vtype, var_name->literal, init), var_name->line);
                if (has_pending_section) {
                    decl->section_name = pending_section;
                    pending_section = NULL;
                    has_pending_section = 0;
                }
                if (has_pending_export_name) {
                    decl->export_name = pending_export_name;
                    decl->is_exported = 1;
                    decl->visibility = VIS_PUBLIC;
                    pending_export_name = NULL;
                    has_pending_export_name = 0;
                }
                ast_add_stmt(program, decl);
            }
            expect(p, TOK_SEMICOLON, ";");
        } else {
            diag_error(p->path, current(p)->line, current(p)->col,
                       "unexpected token '%s' at top level", current(p)->literal);
            p->had_error = 1;
            advance(p);
        }
    }

    free(pending_section);
    free(pending_export_name);
    return program;
}
