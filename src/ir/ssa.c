/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils.h"
#include "ssa.h"

/* ============================================================
 * 块参数 SSA 中间表示（ADR-0029，C1）
 *
 * 本文件只提供「数据结构 + 构造器 API + 打印」。真实 SSA 由 irgen
 * 在降级时同步双发射（TC-0103 第二切片），不再包含固定结构化探针。
 * ============================================================ */

SsaProgram *ssa_new_program(void) {
    SsaProgram *p = calloc(1, sizeof(SsaProgram));
    return p;
}

void ssa_free_program(SsaProgram *p) {
    if (!p)
        return;
    for (int i = 0; i < p->func_count; i++) {
        SsaFunc *f = &p->funcs[i];
        for (int b = 0; b < f->block_count; b++) {
            SsaBlock *blk = &f->blocks[b];
            free(blk->params);
            for (int ii = 0; ii < blk->instr_count; ii++) {
                free(blk->instrs[ii].args);
            }
            free(blk->instrs);
            free(blk->term.then_args);
            free(blk->term.else_args);
            free(blk->term.jump_args);
        }
        free(f->blocks);
    }
    free(p->funcs);
    for (int i = 0; i < p->name_count; i++)
        free(p->names[i]);
    free(p->names);
    free(p);
}

const char *ssa_intern(SsaProgram *p, const char *name) {
    if (!name)
        return NULL;
    for (int i = 0; i < p->name_count; i++) {
        if (strcmp(p->names[i], name) == 0)
            return p->names[i];
    }
    if (p->name_count >= p->name_cap) {
        p->name_cap = p->name_cap ? p->name_cap * 2 : 16;
        p->names = realloc(p->names, (size_t)p->name_cap * sizeof(char *));
    }
    char *copy = malloc(strlen(name) + 1);
    strcpy(copy, name);
    p->names[p->name_count++] = copy;
    return copy;
}

const char *ssa_temp_name(SsaProgram *p) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%%t%d", p->next_temp++);
    return ssa_intern(p, buf);
}

SsaValue ssa_value_new(SsaProgram *p, VarType type, const char *name) {
    SsaValue v;
    memset(&v, 0, sizeof(v));
    v.id = p->next_value_id++;
    v.type = type;
    v.name = ssa_intern(p, name);
    v.kind = IRV_TEMP;
    return v;
}

SsaValue ssa_value_imm(SsaProgram *p, VarType type, long long imm, const char *name) {
    SsaValue v = ssa_value_new(p, type, name);
    v.kind = IRV_IMM;
    v.imm = imm;
    return v;
}

SsaValue ssa_value_str(SsaProgram *p, int lit_index, const char *name) {
    SsaValue v = ssa_value_new(p, TYPE_STRING, name);
    v.kind = IRV_STR;
    v.lit_index = lit_index;
    v.is_string = 1;
    return v;
}

SsaValue ssa_value_cstr(SsaProgram *p, int lit_index, const char *name) {
    SsaValue v = ssa_value_new(p, TYPE_CSTR, name);
    v.kind = IRV_CSTR;
    v.lit_index = lit_index;
    return v;
}

SsaValue ssa_value_float(SsaProgram *p, VarType type, int lit_index, const char *name) {
    SsaValue v = ssa_value_new(p, type, name);
    v.kind = IRV_FLOAT;
    v.lit_index = lit_index;
    return v;
}

SsaValue ssa_value_global(SsaProgram *p, VarType type, const char *name, int is_array,
                          int is_string) {
    SsaValue v = ssa_value_new(p, type, name);
    v.kind = IRV_GLOBAL;
    v.is_array = is_array;
    v.is_string = is_string;
    return v;
}

SsaValue ssa_value_local(SsaProgram *p, VarType type, const char *name, int is_array, int is_param,
                         int is_string) {
    SsaValue v = ssa_value_new(p, type, name);
    v.kind = IRV_LOCAL;
    v.is_array = is_array;
    v.is_param = is_param;
    v.is_string = is_string;
    return v;
}

SsaFunc *ssa_program_add_func(SsaProgram *p, const char *name, VarType ret_type) {
    p->funcs = realloc(p->funcs, (size_t)(p->func_count + 1) * sizeof(SsaFunc));
    SsaFunc *f = &p->funcs[p->func_count++];
    memset(f, 0, sizeof(*f));
    f->name = ssa_intern(p, name);
    f->ret_type = ret_type;
    return f;
}

SsaBlock *ssa_func_add_block(SsaFunc *f, int id) {
    f->blocks = realloc(f->blocks, (size_t)(f->block_count + 1) * sizeof(SsaBlock));
    SsaBlock *blk = &f->blocks[f->block_count++];
    memset(blk, 0, sizeof(*blk));
    blk->id = id;
    blk->term.kind = SSA_TERM_UNREACHABLE;
    blk->term.then_block = -1;
    blk->term.else_block = -1;
    blk->term.jump_block = -1;
    return blk;
}

SsaValue ssa_block_add_param(SsaProgram *p, SsaBlock *blk, const char *name, VarType type) {
    const char *n = ssa_intern(p, name);
    int vid = p->next_value_id++;
    blk->params = realloc(blk->params, (size_t)(blk->param_count + 1) * sizeof(SsaBlockArg));
    blk->params[blk->param_count].name = n;
    blk->params[blk->param_count].type = type;
    blk->params[blk->param_count].value_id = vid;
    blk->params[blk->param_count].is_noalias = 0;
    blk->param_count++;
    SsaValue v;
    memset(&v, 0, sizeof(v));
    v.id = vid;
    v.type = type;
    v.name = n;
    v.kind = IRV_TEMP;
    return v;
}

static int g_ssa_cur_line = 0;

void ssa_set_cur_line(int line) { g_ssa_cur_line = line > 0 ? line : 0; }

void ssa_block_add_instr(SsaBlock *blk, IrOp op, const char *text, VarType type, SsaValue result,
                         int has_result, SsaValue lhs, SsaValue rhs, int has_rhs, long long imm,
                         int flags) {
    blk->instrs = realloc(blk->instrs, (size_t)(blk->instr_count + 1) * sizeof(SsaInstr));
    SsaInstr *ins = &blk->instrs[blk->instr_count++];
    memset(ins, 0, sizeof(*ins));
    ins->op = op;
    ins->text = text;
    ins->type = type;
    ins->result = result;
    ins->has_result = has_result;
    ins->lhs = lhs;
    ins->rhs = rhs;
    ins->has_rhs = has_rhs;
    ins->imm = imm;
    ins->flags = flags;
    ins->line = g_ssa_cur_line;
}

void ssa_block_add_call(SsaBlock *blk, const char *callee, VarType ret_type, SsaValue result,
                        int has_result, const SsaValue *args, int arg_count) {
    blk->instrs = realloc(blk->instrs, (size_t)(blk->instr_count + 1) * sizeof(SsaInstr));
    SsaInstr *ins = &blk->instrs[blk->instr_count++];
    memset(ins, 0, sizeof(*ins));
    ins->op = IR_CALL;
    ins->text = callee;
    ins->type = ret_type;
    ins->result = result;
    ins->has_result = has_result;
    ins->line = g_ssa_cur_line;
    ins->arg_count = arg_count;
    if (arg_count > 0) {
        ins->args = malloc((size_t)arg_count * sizeof(SsaValue));
        memcpy(ins->args, args, (size_t)arg_count * sizeof(SsaValue));
    }
}

void ssa_block_add_instr_args(SsaBlock *blk, IrOp op, const char *text, VarType type,
                              SsaValue result, int has_result, const SsaValue *args,
                              int arg_count) {
    blk->instrs = realloc(blk->instrs, (size_t)(blk->instr_count + 1) * sizeof(SsaInstr));
    SsaInstr *ins = &blk->instrs[blk->instr_count++];
    memset(ins, 0, sizeof(*ins));
    ins->op = op;
    ins->text = text;
    ins->type = type;
    ins->result = result;
    ins->has_result = has_result;
    ins->line = g_ssa_cur_line;
    ins->arg_count = arg_count;
    if (arg_count > 0) {
        ins->args = malloc((size_t)arg_count * sizeof(SsaValue));
        memcpy(ins->args, args, (size_t)arg_count * sizeof(SsaValue));
    }
}

void ssa_term_jump(SsaBlock *blk, int target, const SsaValue *args, int arg_count) {
    blk->term.kind = SSA_TERM_JUMP;
    blk->term.jump_block = target;
    blk->term.jump_args = NULL;
    blk->term.jump_arg_count = arg_count;
    if (arg_count > 0) {
        blk->term.jump_args = malloc((size_t)arg_count * sizeof(SsaValue));
        memcpy(blk->term.jump_args, args, (size_t)arg_count * sizeof(SsaValue));
    }
}

void ssa_term_branch(SsaBlock *blk, SsaValue cond, int then_block, const SsaValue *then_args,
                     int then_arg_count, int else_block, const SsaValue *else_args,
                     int else_arg_count) {
    blk->term.kind = SSA_TERM_BRANCH;
    blk->term.cond = cond;
    blk->term.then_block = then_block;
    blk->term.else_block = else_block;
    blk->term.then_args = NULL;
    blk->term.then_arg_count = then_arg_count;
    if (then_arg_count > 0) {
        blk->term.then_args = malloc((size_t)then_arg_count * sizeof(SsaValue));
        memcpy(blk->term.then_args, then_args, (size_t)then_arg_count * sizeof(SsaValue));
    }
    blk->term.else_args = NULL;
    blk->term.else_arg_count = else_arg_count;
    if (else_arg_count > 0) {
        blk->term.else_args = malloc((size_t)else_arg_count * sizeof(SsaValue));
        memcpy(blk->term.else_args, else_args, (size_t)else_arg_count * sizeof(SsaValue));
    }
}

void ssa_term_return(SsaBlock *blk, SsaValue value, int has_value) {
    blk->term.kind = SSA_TERM_RETURN;
    blk->term.ret_value = value;
    blk->term.has_ret_value = has_value;
}

static void ssa_print_value(const SsaValue *v) {
    if (v->name)
        printf("%s", v->name);
    else if (v->kind == IRV_IMM)
        printf("%lld", v->imm);
    else
        printf("?");
}

static void ssa_print_value_list(const SsaValue *args, int count) {
    for (int i = 0; i < count; i++) {
        if (i > 0)
            printf(", ");
        ssa_print_value(&args[i]);
    }
}

void ssa_print_program(const SsaProgram *p) {
    for (int fi = 0; fi < p->func_count; fi++) {
        const SsaFunc *f = &p->funcs[fi];
        printf("func @%s(", f->name ? f->name : "?");
        /* 函数参数即 entry 块的块参数 */
        if (f->block_count > 0) {
            const SsaBlock *entry = &f->blocks[0];
            for (int k = 0; k < entry->param_count; k++) {
                if (k > 0)
                    printf(", ");
                printf("%s: %s%s", entry->params[k].name, var_type_name(entry->params[k].type),
                       entry->params[k].is_noalias ? " [noalias]" : "");
            }
        }
        printf(") -> %s\n", var_type_name(f->ret_type));

        for (int b = 0; b < f->block_count; b++) {
            const SsaBlock *blk = &f->blocks[b];
            printf("  block%d", blk->id);
            if (blk->param_count > 0) {
                printf("(");
                for (int k = 0; k < blk->param_count; k++) {
                    if (k > 0)
                        printf(", ");
                    printf("%s: %s%s", blk->params[k].name, var_type_name(blk->params[k].type),
                           blk->params[k].is_noalias ? " [noalias]" : "");
                }
                printf(")");
            }
            printf(":\n");

            for (int i = 0; i < blk->instr_count; i++) {
                const SsaInstr *ins = &blk->instrs[i];
                const char *prefix =
                    ((ins->op == IR_BINOP || ins->op == IR_UNOP) && (ins->flags & IRF_FLOAT)) ? "f"
                                                                                              : "";
                printf("    ");
                if (ins->op == IR_CALL) {
                    if (ins->has_result) {
                        ssa_print_value(&ins->result);
                        printf(" = ");
                    }
                    printf("call @%s(", ins->text ? ins->text : "?");
                    ssa_print_value_list(ins->args, ins->arg_count);
                    printf(")");
                } else if (ins->op == IR_STORE_ARR) {
                    printf("store_arr ");
                    ssa_print_value_list(ins->args, ins->arg_count);
                } else if (ins->op == IR_ADD_IMM) {
                    if (ins->has_result) {
                        ssa_print_value(&ins->result);
                        printf(" = ");
                    }
                    printf("add_imm ");
                    ssa_print_value(&ins->lhs);
                    printf(", %lld", ins->imm);
                } else if (ins->op == IR_INTRINSIC) {
                    if (ins->has_result) {
                        ssa_print_value(&ins->result);
                        printf(" = ");
                    }
                    printf("%s(", ins->text ? ins->text : "?");
                    ssa_print_value_list(ins->args, ins->arg_count);
                    printf(")");
                } else if (ins->op == IR_ATOMIC_CMPXCHG) {
                    if (ins->has_result) {
                        ssa_print_value(&ins->result);
                        printf(" = ");
                    }
                    printf("atomic_compare_exchange ");
                    ssa_print_value_list(ins->args, ins->arg_count);
                } else if (ins->op == IR_BOUNDS_CHECK) {
                    printf("bounds_check ");
                    ssa_print_value(&ins->lhs);
                    printf(", ");
                    ssa_print_value(&ins->rhs);
                } else {
                    const char *suffix = "";
                    if (ins->flags & IRF_VOLATILE)
                        suffix = ".volatile";
                    else if (ins->flags & IRF_ATOMIC)
                        suffix = ".atomic";
                    else if (ins->flags & IRF_NOALIAS)
                        suffix = ".noalias";
                    if (ins->has_result) {
                        ssa_print_value(&ins->result);
                        printf(" = %s%s%s", prefix, ins->text ? ins->text : "?", suffix);
                    } else {
                        printf("%s%s%s", prefix, ins->text ? ins->text : "?", suffix);
                    }
                    if (ins->has_rhs) {
                        printf(" ");
                        ssa_print_value(&ins->lhs);
                        printf(", ");
                        ssa_print_value(&ins->rhs);
                    } else if (ins->op == IR_UNOP || ins->op == IR_CAST || ins->op == IR_LOAD ||
                               ins->op == IR_LOAD_IND || ins->op == IR_LEA) {
                        printf(" ");
                        ssa_print_value(&ins->lhs);
                    }
                }
                printf("\n");
            }

            const SsaTerminator *t = &blk->term;
            printf("    ");
            switch (t->kind) {
            case SSA_TERM_JUMP:
                printf("jump block%d", t->jump_block);
                if (t->jump_arg_count > 0) {
                    printf("(");
                    ssa_print_value_list(t->jump_args, t->jump_arg_count);
                    printf(")");
                }
                break;
            case SSA_TERM_BRANCH:
                printf("br ");
                ssa_print_value(&t->cond);
                printf(", block%d", t->then_block);
                if (t->then_arg_count > 0) {
                    printf("(");
                    ssa_print_value_list(t->then_args, t->then_arg_count);
                    printf(")");
                }
                printf(", block%d", t->else_block);
                if (t->else_arg_count > 0) {
                    printf("(");
                    ssa_print_value_list(t->else_args, t->else_arg_count);
                    printf(")");
                }
                break;
            case SSA_TERM_RETURN:
                if (t->has_ret_value) {
                    printf("ret ");
                    ssa_print_value(&t->ret_value);
                } else {
                    printf("ret");
                }
                break;
            case SSA_TERM_ASM:
                printf("asm %s", t->asm_text ? t->asm_text : "");
                break;
            case SSA_TERM_UNREACHABLE:
                printf("unreachable");
                break;
            }
            printf("\n");
        }
        printf("\n");
    }
}

/* ============================================================
 * 结构合法性校验器（ADR-0029 / TC-0241）
 * ============================================================ */

static const SsaBlock *ssa_find_block(const SsaFunc *f, int id) {
    for (int i = 0; i < f->block_count; i++) {
        if (f->blocks[i].id == id)
            return &f->blocks[i];
    }
    return NULL;
}

static int ssa_check_edge(const char *path, const SsaFunc *f, const SsaBlock *from,
                          const char *edge_name, int target_id, const SsaValue *args,
                          int arg_count) {
    int errs = 0;
    const SsaBlock *target = ssa_find_block(f, target_id);
    if (!target) {
        fprintf(stderr, "%s: error: ssa: %s/block%d: %s target block%d does not exist\n", path,
                f->name ? f->name : "?", from->id, edge_name, target_id);
        return 1;
    }
    if (arg_count != target->param_count) {
        fprintf(stderr, "%s: error: ssa: %s/block%d: %s to block%d passes %d arg(s), expected %d\n",
                path, f->name ? f->name : "?", from->id, edge_name, target_id, arg_count,
                target->param_count);
        errs++;
    }
    for (int i = 0; i < arg_count; i++) {
        if (args[i].id < 0) {
            fprintf(stderr, "%s: error: ssa: %s/block%d: %s arg %d to block%d is invalid\n", path,
                    f->name ? f->name : "?", from->id, edge_name, i, target_id);
            errs++;
        }
    }
    return errs;
}

static int ssa_find_block_idx(const SsaFunc *f, int id) {
    for (int i = 0; i < f->block_count; i++) {
        if (f->blocks[i].id == id)
            return i;
    }
    return -1;
}

typedef struct {
    int key;     /* SsaValue.id (-1 = empty) */
    int def_bi;  /* defining block index */
    int def_pos; /* -1 for block param, >= 0 for instr index */
} SsaDefSlot;

static int ssa_def_hash(int key, int mask) {
    unsigned int x = (unsigned int)key * 2654435761u;
    return (int)(x & (unsigned int)mask);
}

static void ssa_def_insert(SsaDefSlot *tab, int mask, int key, int bi, int pos) {
    if (key < 0)
        return;
    int idx = ssa_def_hash(key, mask);
    while (tab[idx].key >= 0 && tab[idx].key != key)
        idx = (idx + 1) & mask;
    if (tab[idx].key < 0) {
        tab[idx].key = key;
        tab[idx].def_bi = bi;
        tab[idx].def_pos = pos;
    }
}

static const SsaDefSlot *ssa_def_lookup(const SsaDefSlot *tab, int mask, int key) {
    if (key < 0)
        return NULL;
    int idx = ssa_def_hash(key, mask);
    while (tab[idx].key >= 0) {
        if (tab[idx].key == key)
            return &tab[idx];
        idx = (idx + 1) & mask;
    }
    return NULL;
}

typedef struct {
    int *items;
    int count;
    int cap;
} SsaPredList;

static void ssa_pred_push(SsaPredList *pl, int bi) {
    for (int i = 0; i < pl->count; i++) {
        if (pl->items[i] == bi)
            return;
    }
    if (pl->count >= pl->cap) {
        int ncap = pl->cap ? pl->cap * 2 : 4;
        int *ni = (int *)realloc(pl->items, sizeof(int) * (size_t)ncap);
        if (!ni)
            return;
        pl->items = ni;
        pl->cap = ncap;
    }
    pl->items[pl->count++] = bi;
}

typedef struct {
    int bi;
    int next_edge;
} SsaDfsFrame;

static int ssa_dom_intersect(const int *idom, const int *rpo_num, int b1, int b2) {
    int f1 = b1;
    int f2 = b2;
    while (f1 != f2) {
        while (rpo_num[f1] > rpo_num[f2]) {
            int next = idom[f1];
            if (next < 0 || next == f1)
                return 0;
            f1 = next;
        }
        while (rpo_num[f2] > rpo_num[f1]) {
            int next = idom[f2];
            if (next < 0 || next == f2)
                return 0;
            f2 = next;
        }
    }
    return f1;
}

static int ssa_dominates(const int *idom, int def_bi, int use_bi) {
    if (def_bi == use_bi || def_bi == 0)
        return 1;
    int cur = use_bi;
    while (cur != def_bi) {
        int next = idom[cur];
        if (next < 0 || next == cur)
            return 0;
        cur = next;
    }
    return 1;
}

static int ssa_check_temp_use(const char *path, const SsaFunc *f, const SsaDefSlot *defs, int mask,
                              const int *idom, int use_bi, int use_pos, const SsaValue *v,
                              const char *ctx) {
    if (!v || v->id < 0 || v->kind != IRV_TEMP)
        return 0;
    const SsaBlock *ub = &f->blocks[use_bi];
    const SsaDefSlot *d = ssa_def_lookup(defs, mask, v->id);
    if (!d) {
        fprintf(stderr, "%s: error: ssa: %s/block%d: %s uses undefined temp %s (id=%d)\n", path,
                f->name ? f->name : "?", ub->id, ctx, v->name ? v->name : "?", v->id);
        return 1;
    }
    if (d->def_bi == use_bi) {
        if (d->def_pos >= use_pos) {
            fprintf(stderr,
                    "%s: error: ssa: %s/block%d: %s uses temp %s (id=%d) before its definition\n",
                    path, f->name ? f->name : "?", ub->id, ctx, v->name ? v->name : "?", v->id);
            return 1;
        }
        return 0;
    }
    if (!ssa_dominates(idom, d->def_bi, use_bi)) {
        fprintf(stderr,
                "%s: error: ssa: %s/block%d: %s uses temp %s (id=%d) defined in non-dominating "
                "block%d\n",
                path, f->name ? f->name : "?", ub->id, ctx, v->name ? v->name : "?", v->id,
                f->blocks[d->def_bi].id);
        return 1;
    }
    return 0;
}

static int ssa_validate_temp_defs(const char *path, const SsaFunc *f) {
    int n = f->block_count;
    if (n <= 0)
        return 0;

    /* 1. Iterative DFS from entry block (0) to compute reachability, RPO, and preds. */
    int *visited = (int *)calloc((size_t)n, sizeof(int));
    int *post = (int *)malloc(sizeof(int) * (size_t)n);
    int *rpo = (int *)malloc(sizeof(int) * (size_t)n);
    int *rpo_num = (int *)malloc(sizeof(int) * (size_t)n);
    int *idom = (int *)malloc(sizeof(int) * (size_t)n);
    SsaPredList *preds = (SsaPredList *)calloc((size_t)n, sizeof(SsaPredList));
    SsaDfsFrame *stack = (SsaDfsFrame *)malloc(sizeof(SsaDfsFrame) * (size_t)n);
    if (!visited || !post || !rpo || !rpo_num || !idom || !preds || !stack) {
        free(visited);
        free(post);
        free(rpo);
        free(rpo_num);
        free(idom);
        free(preds);
        free(stack);
        return 0;
    }
    for (int i = 0; i < n; i++) {
        rpo_num[i] = -1;
        idom[i] = -1;
    }

    int post_count = 0;
    int sp = 0;
    visited[0] = 1;
    stack[sp].bi = 0;
    stack[sp].next_edge = 0;
    sp++;
    while (sp > 0) {
        SsaDfsFrame *fr = &stack[sp - 1];
        const SsaBlock *blk = &f->blocks[fr->bi];
        const SsaTerminator *t = &blk->term;
        int succ = -1;
        if (t->kind == SSA_TERM_JUMP && fr->next_edge == 0) {
            succ = ssa_find_block_idx(f, t->jump_block);
            fr->next_edge = 1;
        } else if (t->kind == SSA_TERM_BRANCH && fr->next_edge < 2) {
            succ = ssa_find_block_idx(f, fr->next_edge == 0 ? t->then_block : t->else_block);
            fr->next_edge++;
        } else {
            post[post_count++] = fr->bi;
            sp--;
            continue;
        }
        if (succ >= 0) {
            ssa_pred_push(&preds[succ], fr->bi);
            if (!visited[succ]) {
                visited[succ] = 1;
                stack[sp].bi = succ;
                stack[sp].next_edge = 0;
                sp++;
            }
        }
    }

    int rpo_count = post_count;
    for (int i = 0; i < rpo_count; i++) {
        int bi = post[rpo_count - 1 - i];
        rpo[i] = bi;
        rpo_num[bi] = i;
    }

    /* 2. Cooper-Harvey-Kennedy iterative dominators over reachable blocks. */
    idom[0] = 0;
    int changed = 1;
    while (changed) {
        changed = 0;
        for (int i = 1; i < rpo_count; i++) {
            int b = rpo[i];
            int new_idom = -1;
            for (int pi = 0; pi < preds[b].count; pi++) {
                int p = preds[b].items[pi];
                if (idom[p] < 0)
                    continue;
                if (new_idom < 0)
                    new_idom = p;
                else
                    new_idom = ssa_dom_intersect(idom, rpo_num, p, new_idom);
            }
            if (new_idom >= 0 && idom[b] != new_idom) {
                idom[b] = new_idom;
                changed = 1;
            }
        }
    }

    /* 3. Build IRV_TEMP def table over reachable blocks. */
    int def_est = 0;
    for (int i = 0; i < rpo_count; i++) {
        const SsaBlock *blk = &f->blocks[rpo[i]];
        def_est += blk->param_count + blk->instr_count;
    }
    int cap = 16;
    while (cap < def_est * 2 + 16)
        cap <<= 1;
    int mask = cap - 1;
    SsaDefSlot *defs = (SsaDefSlot *)malloc(sizeof(SsaDefSlot) * (size_t)cap);
    int errs = 0;
    if (defs) {
        for (int i = 0; i < cap; i++) {
            defs[i].key = -1;
            defs[i].def_bi = -1;
            defs[i].def_pos = -1;
        }
        for (int i = 0; i < rpo_count; i++) {
            int bi = rpo[i];
            const SsaBlock *blk = &f->blocks[bi];
            for (int pi = 0; pi < blk->param_count; pi++)
                ssa_def_insert(defs, mask, blk->params[pi].value_id, bi, -1);
            for (int ii = 0; ii < blk->instr_count; ii++) {
                const SsaInstr *ins = &blk->instrs[ii];
                if (ins->has_result && ins->result.kind == IRV_TEMP && ins->result.id >= 0)
                    ssa_def_insert(defs, mask, ins->result.id, bi, ii);
            }
        }

        /* 4. Validate every IRV_TEMP use in reachable blocks. */
        for (int i = 0; i < rpo_count; i++) {
            int bi = rpo[i];
            const SsaBlock *blk = &f->blocks[bi];
            for (int ii = 0; ii < blk->instr_count; ii++) {
                const SsaInstr *ins = &blk->instrs[ii];
                errs += ssa_check_temp_use(path, f, defs, mask, idom, bi, ii, &ins->lhs, "lhs");
                if (ins->has_rhs)
                    errs += ssa_check_temp_use(path, f, defs, mask, idom, bi, ii, &ins->rhs, "rhs");
                for (int ai = 0; ai < ins->arg_count; ai++)
                    errs += ssa_check_temp_use(path, f, defs, mask, idom, bi, ii, &ins->args[ai],
                                               "arg");
            }
            int term_pos = blk->instr_count;
            const SsaTerminator *t = &blk->term;
            switch (t->kind) {
            case SSA_TERM_JUMP:
                for (int ai = 0; ai < t->jump_arg_count; ai++)
                    errs += ssa_check_temp_use(path, f, defs, mask, idom, bi, term_pos,
                                               &t->jump_args[ai], "jump arg");
                break;
            case SSA_TERM_BRANCH:
                errs += ssa_check_temp_use(path, f, defs, mask, idom, bi, term_pos, &t->cond,
                                           "branch cond");
                for (int ai = 0; ai < t->then_arg_count; ai++)
                    errs += ssa_check_temp_use(path, f, defs, mask, idom, bi, term_pos,
                                               &t->then_args[ai], "branch then arg");
                for (int ai = 0; ai < t->else_arg_count; ai++)
                    errs += ssa_check_temp_use(path, f, defs, mask, idom, bi, term_pos,
                                               &t->else_args[ai], "branch else arg");
                break;
            case SSA_TERM_RETURN:
                if (t->has_ret_value)
                    errs += ssa_check_temp_use(path, f, defs, mask, idom, bi, term_pos,
                                               &t->ret_value, "return value");
                break;
            default:
                break;
            }
        }
        free(defs);
    }

    for (int i = 0; i < n; i++)
        free(preds[i].items);
    free(preds);
    free(visited);
    free(post);
    free(rpo);
    free(rpo_num);
    free(idom);
    free(stack);
    return errs;
}

int ssa_validate_program(const SsaProgram *p, const char *src_path) {
    const char *path = (src_path && src_path[0]) ? src_path : "<input>";
    if (!p)
        return 0;

    int errs = 0;
    for (int fi = 0; fi < p->func_count; fi++) {
        const SsaFunc *f = &p->funcs[fi];
        if (f->incomplete)
            continue;
        if (f->block_count <= 0) {
            fprintf(stderr, "%s: error: ssa: %s: function has no basic blocks\n", path,
                    f->name ? f->name : "?");
            errs++;
            continue;
        }
        /* 检查块 ID 唯一 */
        for (int i = 0; i < f->block_count; i++) {
            for (int j = i + 1; j < f->block_count; j++) {
                if (f->blocks[i].id == f->blocks[j].id) {
                    fprintf(stderr, "%s: error: ssa: %s: duplicate block id block%d\n", path,
                            f->name ? f->name : "?", f->blocks[i].id);
                    errs++;
                }
            }
        }
        /* 逐块检查终结符与边契约 */
        for (int bi = 0; bi < f->block_count; bi++) {
            const SsaBlock *blk = &f->blocks[bi];
            const SsaTerminator *t = &blk->term;
            switch (t->kind) {
            case SSA_TERM_JUMP:
                errs += ssa_check_edge(path, f, blk, "jump", t->jump_block, t->jump_args,
                                       t->jump_arg_count);
                break;
            case SSA_TERM_BRANCH:
                if (t->cond.id < 0) {
                    fprintf(stderr, "%s: error: ssa: %s/block%d: branch condition is invalid\n",
                            path, f->name ? f->name : "?", blk->id);
                    errs++;
                }
                errs += ssa_check_edge(path, f, blk, "branch then", t->then_block, t->then_args,
                                       t->then_arg_count);
                errs += ssa_check_edge(path, f, blk, "branch else", t->else_block, t->else_args,
                                       t->else_arg_count);
                break;
            case SSA_TERM_RETURN:
                if (t->has_ret_value && t->ret_value.id < 0) {
                    fprintf(stderr, "%s: error: ssa: %s/block%d: return value is invalid\n", path,
                            f->name ? f->name : "?", blk->id);
                    errs++;
                }
                break;
            case SSA_TERM_ASM:
            case SSA_TERM_UNREACHABLE:
                break;
            default:
                fprintf(stderr, "%s: error: ssa: %s/block%d: unknown terminator kind %d\n", path,
                        f->name ? f->name : "?", blk->id, (int)t->kind);
                errs++;
                break;
            }
        }
        errs += ssa_validate_temp_defs(path, f);
    }
    return errs;
}

/* ============================================================
 * 基础 Lowering：Block-Argument SSA -> 线性 IrProgram（ADR-0029 / TC-0241）
 * ============================================================ */

static IrOperand ssa_val_to_ir(SsaValue v) {
    if (v.id < 0)
        return ir_none();
    switch (v.kind) {
    case IRV_IMM:
        return ir_imm128((unsigned long long)v.imm, (unsigned long long)v.imm_hi, v.type);
    case IRV_STR: {
        IrOperand op = ir_none();
        op.kind = IRV_STR;
        op.type = v.type;
        op.lit_index = v.lit_index;
        op.is_string = 1;
        return op;
    }
    case IRV_CSTR: {
        IrOperand op = ir_none();
        op.kind = IRV_CSTR;
        op.type = v.type;
        op.lit_index = v.lit_index;
        return op;
    }
    case IRV_FLOAT: {
        IrOperand op = ir_none();
        op.kind = IRV_FLOAT;
        op.type = v.type;
        op.lit_index = v.lit_index;
        return op;
    }
    case IRV_GLOBAL:
        return ir_global_op(v.name, v.type, v.is_array, v.is_string);
    case IRV_LOCAL:
        return ir_local_op(v.name, v.type, v.is_array, v.is_param, v.is_string);
    case IRV_FUNC:
        return ir_func_op(v.name, v.type);
    case IRV_TEMP:
    default:
        if (!v.name)
            return ir_none();
        return ir_temp_op(v.name, v.type);
    }
}

static void ssa_lower_emit_label(IrFunc *irf, int label_id, const char *label_name) {
    IrInstr *in = ir_emit(irf, IR_LABEL);
    in->label = label_id;
    in->text = label_name ? safe_strdup(label_name) : NULL;
}

static void ssa_lower_emit_jmp(IrFunc *irf, int label_id, const char *label_name) {
    IrInstr *in = ir_emit(irf, IR_JMP);
    in->label = label_id;
    in->text = label_name ? safe_strdup(label_name) : NULL;
}

static int ssa_block_index(const SsaFunc *sf, int id) {
    if (!sf)
        return -1;
    for (int i = 0; i < sf->block_count; i++) {
        if (sf->blocks[i].id == id)
            return i;
    }
    return -1;
}

static const IrFunc *ssa_find_meta_func(const IrProgram *meta, const char *name,
                                        int sym_overload_index) {
    if (!meta || !name)
        return NULL;
    const IrFunc *fallback = NULL;
    for (int i = 0; i < meta->func_count; i++) {
        if (meta->funcs[i].name && strcmp(meta->funcs[i].name, name) == 0) {
            if (meta->funcs[i].sym_overload_index == sym_overload_index)
                return &meta->funcs[i];
            if (!fallback)
                fallback = &meta->funcs[i];
        }
    }
    return fallback;
}

static int ssa_intrinsic_id_from_name(const char *name) {
    if (!name)
        return -1;
    if (strcmp(name, "write_cp") == 0)
        return IRI_WRITE_CP;
    if (strcmp(name, "read_byte") == 0)
        return IRI_READ_BYTE;
    if (strcmp(name, "str_len") == 0)
        return IRI_STR_LEN;
    if (strcmp(name, "write_byte") == 0)
        return IRI_WRITE_BYTE;
    if (strcmp(name, "str_slice") == 0)
        return IRI_STR_SLICE;
    if (strcmp(name, "file_open") == 0)
        return IRI_FILE_OPEN;
    if (strcmp(name, "file_close") == 0)
        return IRI_FILE_CLOSE;
    if (strcmp(name, "file_read") == 0)
        return IRI_FILE_READ;
    if (strcmp(name, "file_write") == 0)
        return IRI_FILE_WRITE;
    if (strcmp(name, "panic_default") == 0)
        return IRI_PANIC_DEFAULT;
    if (strcmp(name, "trap") == 0)
        return IRI_TRAP;
    if (strcmp(name, "syscall6") == 0)
        return IRI_SYSCALL6;
    return -1;
}

static void ssa_apply_call_meta(IrInstr *in, const IrProgram *meta, const IrFunc *caller_mf,
                                const char *name, int sym_overload_index) {
    if (!in || !name)
        return;
    const IrFunc *callee_mf = ssa_find_meta_func(meta, name, sym_overload_index);
    if (callee_mf) {
        in->sym_overload_index = callee_mf->sym_overload_index;
        in->sym_overloaded = callee_mf->sym_overloaded;
        in->sym_is_user = callee_mf->sym_is_user;
        in->sym_plain_extern = callee_mf->sym_plain_extern;
        in->sym_export_name = callee_mf->export_name ? safe_strdup(callee_mf->export_name) : NULL;
        in->call_abi = callee_mf->call_abi;
        return;
    }
    if (!caller_mf)
        return;
    for (int k = 0; k < caller_mf->code_count; k++) {
        const IrInstr *ci = &caller_mf->code[k];
        if ((ci->op == IR_CALL || (ci->op == IR_LEA && ci->a.kind == IRV_FUNC)) && ci->sym_name &&
            strcmp(ci->sym_name, name) == 0 && ci->sym_overload_index == sym_overload_index) {
            in->sym_overload_index = ci->sym_overload_index;
            in->sym_overloaded = ci->sym_overloaded;
            in->sym_is_user = ci->sym_is_user;
            in->sym_plain_extern = ci->sym_plain_extern;
            in->sym_export_name = ci->sym_export_name ? safe_strdup(ci->sym_export_name) : NULL;
            in->call_abi = ci->call_abi;
            return;
        }
    }
}

static void ssa_lower_copy_program_meta(IrProgram *ir, const IrProgram *meta) {
    if (!ir || !meta)
        return;
    ir->need_src_buf = meta->need_src_buf;
    ir->need_out_buf = meta->need_out_buf;
    ir->need_src_name = meta->need_src_name;

    for (int i = 0; i < meta->string_count; i++) {
        int idx = ir_add_string_len(ir, meta->strings[i].value ? meta->strings[i].value : "",
                                    meta->strings[i].len);
        if (idx >= 0 && idx < ir->string_count)
            ir->strings[idx].is_f64 = meta->strings[i].is_f64;
    }
    for (int i = 0; i < meta->float_count; i++) {
        ir_add_float(ir, meta->floats[i].value ? meta->floats[i].value : "0.0",
                     meta->floats[i].is_f64);
    }
    for (int i = 0; i < meta->global_count; i++) {
        const IrGlobal *mg = &meta->globals[i];
        IrGlobal *g = ir_add_global(ir, mg->name ? mg->name : "?", mg->kind);
        g->type = mg->type;
        g->array_size = mg->array_size;
        g->is_string = mg->is_string;
        g->init_kind = mg->init_kind;
        g->init_int = mg->init_int;
        g->init_int_hi = mg->init_int_hi;
        g->init_float = mg->init_float ? safe_strdup(mg->init_float) : NULL;
        g->init_str = mg->init_str;
        g->init_arr = NULL;
        g->init_arr_len = mg->init_arr_len;
        if (mg->init_arr && mg->init_arr_len > 0) {
            size_t sz = (size_t)mg->init_arr_len * sizeof(long long);
            g->init_arr = (long long *)malloc(sz);
            if (g->init_arr)
                memcpy(g->init_arr, mg->init_arr, sz);
            else
                g->init_arr_len = 0;
        }
        g->init_syms = NULL;
        g->init_sym_count = mg->init_sym_count;
        if (mg->init_syms && mg->init_sym_count > 0) {
            g->init_syms = (IrSymInit *)calloc((size_t)mg->init_sym_count, sizeof(IrSymInit));
            if (g->init_syms) {
                for (int k = 0; k < mg->init_sym_count; k++) {
                    g->init_syms[k].name =
                        mg->init_syms[k].name ? safe_strdup(mg->init_syms[k].name) : NULL;
                    g->init_syms[k].export_name = mg->init_syms[k].export_name
                                                      ? safe_strdup(mg->init_syms[k].export_name)
                                                      : NULL;
                    g->init_syms[k].is_user = mg->init_syms[k].is_user;
                    g->init_syms[k].overloaded = mg->init_syms[k].overloaded;
                    g->init_syms[k].overload_index = mg->init_syms[k].overload_index;
                    g->init_syms[k].is_plain_extern = mg->init_syms[k].is_plain_extern;
                }
            } else {
                g->init_sym_count = 0;
            }
        }
        g->is_rodata = mg->is_rodata;
        g->from_input = mg->from_input;
        g->is_external = mg->is_external;
        g->is_extern = mg->is_extern;
        g->is_readonly = mg->is_readonly;
        g->is_linker_symbol = mg->is_linker_symbol;
        g->export_name = mg->export_name ? safe_strdup(mg->export_name) : NULL;
        g->section = mg->section ? safe_strdup(mg->section) : NULL;
    }
    for (int i = 0; i < meta->extern_count; i++) {
        ir_add_extern(ir, meta->externs[i]);
    }
}

static void ssa_lower_emit_edge_moves(IrFunc *irf, const SsaBlock *target, const SsaValue *args,
                                      int arg_count) {
    if (!target || arg_count <= 0)
        return;
    int n = arg_count < target->param_count ? arg_count : target->param_count;
    if (n <= 0)
        return;

    /* 1. Identify trivial self-copies (dst == src) and skip them completely. */
    unsigned char *skip = (unsigned char *)calloc((size_t)n, 1);
    unsigned char *need_snap = (unsigned char *)calloc((size_t)n, 1);
    IrOperand *snaps = (IrOperand *)calloc((size_t)n, sizeof(IrOperand));
    if (!skip || !need_snap || !snaps) {
        free(skip);
        free(need_snap);
        free(snaps);
        return;
    }

    int active = 0;
    for (int i = 0; i < n; i++) {
        const char *dst_name = target->params[i].name;
        if (args[i].kind == IRV_TEMP && args[i].name && dst_name &&
            strcmp(args[i].name, dst_name) == 0) {
            skip[i] = 1;
        } else {
            active++;
        }
    }
    if (active == 0) {
        free(skip);
        free(need_snap);
        free(snaps);
        return;
    }

    /* 2. Only snapshot src[i] if a preceding non-skipped write (j < i) overwrites src[i]. */
    for (int i = 0; i < n; i++) {
        if (skip[i] || args[i].kind != IRV_TEMP || !args[i].name)
            continue;
        for (int j = 0; j < i; j++) {
            if (skip[j] || !target->params[j].name)
                continue;
            if (strcmp(args[i].name, target->params[j].name) == 0) {
                need_snap[i] = 1;
                snaps[i] = ir_new_temp(irf, target->params[i].type);
                IrInstr *mv = ir_emit(irf, IR_MOVE);
                mv->dst = snaps[i];
                mv->a = ssa_val_to_ir(args[i]);
                mv->type = target->params[i].type;
                break;
            }
        }
    }

    /* 3. Emit final assignments in ascending order. */
    for (int i = 0; i < n; i++) {
        if (skip[i])
            continue;
        IrInstr *mv = ir_emit(irf, IR_MOVE);
        mv->dst = ir_temp_op(target->params[i].name, target->params[i].type);
        mv->a = need_snap[i] ? snaps[i] : ssa_val_to_ir(args[i]);
        mv->type = target->params[i].type;
    }

    free(skip);
    free(need_snap);
    free(snaps);
}

IrProgram *ssa_lower_to_ir(const SsaProgram *p) { return ssa_lower_to_ir_with_meta(p, NULL); }

IrProgram *ssa_lower_to_ir_with_meta(const SsaProgram *p, const IrProgram *meta) {
    IrProgram *ir = (IrProgram *)calloc(1, sizeof(IrProgram));
    if (!ir || !p)
        return ir;

    if (meta)
        ssa_lower_copy_program_meta(ir, meta);

    /* matum_L%d 在目标汇编中为全程序唯一标签空间，跨函数单调递增分配 */
    int next_global_label = 0;

    for (int fi = 0; fi < p->func_count; fi++) {
        const SsaFunc *sf = &p->funcs[fi];
        const IrFunc *mf = ssa_find_meta_func(meta, sf->name, sf->sym_overload_index);
        IrFunc *irf = ir_new_func(ir);
        irf->name = sf->name ? safe_strdup(sf->name) : safe_strdup("?");
        irf->ret_type = sf->ret_type;
        irf->is_void = (sf->ret_type == TYPE_VOID);
        irf->from_input = mf ? mf->from_input : 1;
        if (mf) {
            irf->sym_overload_index = mf->sym_overload_index;
            irf->sym_overloaded = mf->sym_overloaded;
            irf->sym_is_user = mf->sym_is_user;
            irf->sym_plain_extern = mf->sym_plain_extern;
            irf->is_exported = mf->is_exported;
            irf->is_naked = mf->is_naked;
            irf->is_interrupt = mf->is_interrupt;
            irf->is_panic_handler = mf->is_panic_handler;
            irf->export_name = mf->export_name ? safe_strdup(mf->export_name) : NULL;
            irf->section = mf->section ? safe_strdup(mf->section) : NULL;
            irf->call_abi = mf->call_abi;
            irf->sret = mf->sret;
            irf->sret_name = mf->sret_name;
        }

        /* entry 块参数映射为函数形参 */
        if (sf->block_count > 0 && sf->blocks[0].param_count > 0) {
            const SsaBlock *entry = &sf->blocks[0];
            irf->param_count = entry->param_count;
            irf->params = (IrParam *)calloc((size_t)entry->param_count, sizeof(IrParam));
            for (int k = 0; k < entry->param_count; k++) {
                irf->params[k].name =
                    entry->params[k].name ? safe_strdup(entry->params[k].name) : safe_strdup("?");
                irf->params[k].type = entry->params[k].type;
                if (mf && k < mf->param_count)
                    irf->params[k].is_array = mf->params[k].is_array;
            }
        }

        /* 复刻 mf 中的 IR_LOCAL_DECL 栈槽声明（局部数组/结构体/lea 目标），确保 x64_ir 分配完整栈帧
         */
        if (mf) {
            for (int k = 0; k < mf->code_count; k++) {
                const IrInstr *mi = &mf->code[k];
                if (mi->op != IR_LOCAL_DECL)
                    continue;
                IrInstr *ld = ir_emit(irf, IR_LOCAL_DECL);
                ld->a = mi->a;
                ld->a.name = mi->a.name ? safe_strdup(mi->a.name) : NULL;
                ld->imm = mi->imm;
                ld->type = mi->type;
                ld->flags = mi->flags;
            }
        }

        /* 为所有基本块预先分配全程序唯一的确定性整数 label 编号，匹配后端 matum_L%d */
        int *blk_labels = NULL;
        if (sf->block_count > 0) {
            blk_labels = (int *)malloc((size_t)sf->block_count * sizeof(int));
            for (int bi = 0; bi < sf->block_count; bi++)
                blk_labels[bi] = next_global_label++;
        }

        for (int bi = 0; bi < sf->block_count; bi++) {
            const SsaBlock *blk = &sf->blocks[bi];
            char blk_lbl[128];
            snprintf(blk_lbl, sizeof(blk_lbl), ".ssa_%s_b%d", sf->name ? sf->name : "fn", blk->id);
            ssa_lower_emit_label(irf, blk_labels[bi], blk_lbl);

            for (int ii = 0; ii < blk->instr_count; ii++) {
                const SsaInstr *si = &blk->instrs[ii];
                if (si->op == IR_BOUNDS_CHECK) {
                    IrOperand idx_op = ssa_val_to_ir(si->lhs);
                    IrOperand idx_u = ir_new_temp(irf, TYPE_U64);
                    IrInstr *cv = ir_emit(irf, IR_CAST);
                    cv->dst = idx_u;
                    cv->a = idx_op;
                    cv->type = TYPE_U64;
                    cv->flags = IRC_CAST;
                    IrOperand cmp = ir_new_temp(irf, TYPE_BOOL);
                    IrInstr *bc_cmp = ir_emit(irf, IR_BINOP);
                    bc_cmp->dst = cmp;
                    bc_cmp->text = safe_strdup(">=");
                    bc_cmp->a = idx_u;
                    bc_cmp->b = ssa_val_to_ir(si->rhs);
                    bc_cmp->type = TYPE_U64;
                    bc_cmp->flags = IRF_WIDE | IRF_UNSIGNED;
                    int ok_lbl = next_global_label++;
                    IrInstr *jz = ir_emit(irf, IR_JZ);
                    jz->a = cmp;
                    jz->label = ok_lbl;
                    /* 展开 panic 分支：优先复用 #[panic_handler]，否则 IRI_PANIC_DEFAULT */
                    const IrFunc *panic_mf = NULL;
                    if (meta) {
                        for (int mfi = 0; mfi < meta->func_count; mfi++) {
                            if (meta->funcs[mfi].is_panic_handler) {
                                panic_mf = &meta->funcs[mfi];
                                break;
                            }
                        }
                    }
                    int sidx = ir_add_string(ir, "index out of bounds");
                    IrOperand msg;
                    memset(&msg, 0, sizeof(msg));
                    msg.kind = IRV_STR;
                    msg.type = TYPE_STRING;
                    msg.lit_index = sidx;
                    if (panic_mf && panic_mf->name) {
                        IrInstr *pc = ir_emit(irf, IR_CALL);
                        pc->sym_name = safe_strdup(panic_mf->name);
                        pc->text = safe_strdup(panic_mf->name);
                        pc->sym_overload_index = panic_mf->sym_overload_index;
                        pc->sym_overloaded = panic_mf->sym_overloaded;
                        pc->sym_is_user = panic_mf->sym_is_user;
                        pc->sym_plain_extern = panic_mf->sym_plain_extern;
                        pc->sym_export_name =
                            panic_mf->export_name ? safe_strdup(panic_mf->export_name) : NULL;
                        pc->call_abi = panic_mf->call_abi;
                        pc->type = TYPE_VOID;
                        pc->args = (IrCallArg *)calloc(1, sizeof(IrCallArg));
                        pc->arg_count = 1;
                        pc->args[0].op = msg;
                        pc->args[0].pass_type = TYPE_STRING;
                        pc->args[0].mode = IR_ARG_GP;
                    } else {
                        IrInstr *pn = ir_emit(irf, IR_INTRINSIC);
                        pn->intrinsic = IRI_PANIC_DEFAULT;
                        pn->type = TYPE_VOID;
                        pn->line = si->line;
                        pn->args = (IrCallArg *)calloc(1, sizeof(IrCallArg));
                        pn->arg_count = 1;
                        pn->args[0].op = msg;
                        pn->args[0].pass_type = TYPE_STRING;
                        pn->args[0].mode = IR_ARG_GP;
                    }
                    IrInstr *tr = ir_emit(irf, IR_INTRINSIC);
                    tr->intrinsic = IRI_TRAP;
                    tr->type = TYPE_VOID;
                    tr->line = si->line;
                    char ok_name[64];
                    snprintf(ok_name, sizeof(ok_name), ".ssa_bc_ok_%d", ok_lbl);
                    ssa_lower_emit_label(irf, ok_lbl, ok_name);
                    continue;
                }
                IrInstr *in = ir_emit(irf, si->op);
                in->text = si->text ? safe_strdup(si->text) : NULL;
                in->type = si->type;
                in->imm = si->imm;
                in->flags = si->flags;
                in->line = si->line;
                in->atomic_order = si->atomic_order;
                in->atomic_fail_order = si->atomic_fail_order;
                if (si->has_result)
                    in->dst = ssa_val_to_ir(si->result);
                if (si->op == IR_CALL) {
                    in->sym_name = in->text;
                    ssa_apply_call_meta(in, meta, mf, si->text, si->sym_overload_index);
                    if (si->flags & IRF_SRET) {
                        in->flags |= IRF_SRET;
                        in->c = ssa_val_to_ir(si->lhs);
                    }
                    if (si->sym_plain_extern)
                        in->sym_plain_extern = si->sym_plain_extern;
                    if (si->sym_export_name && si->sym_export_name[0])
                        in->sym_export_name = safe_strdup(si->sym_export_name);
                    if (si->call_abi != CALL_ABI_DEFAULT)
                        in->call_abi = si->call_abi;
                    if (si->arg_count > 0) {
                        in->args = (IrCallArg *)calloc((size_t)si->arg_count, sizeof(IrCallArg));
                        in->arg_count = si->arg_count;
                        for (int a = 0; a < si->arg_count; a++) {
                            in->args[a].op = ssa_val_to_ir(si->args[a]);
                            in->args[a].pass_type = si->args[a].type;
                            in->args[a].mode =
                                (si->args[a].type == TYPE_F32 || si->args[a].type == TYPE_F64)
                                    ? IR_ARG_XMM
                                    : IR_ARG_GP;
                        }
                    }
                } else if (si->op == IR_INTRINSIC) {
                    int iid = ssa_intrinsic_id_from_name(si->text);
                    if (iid >= 0)
                        in->intrinsic = iid;
                    if (si->arg_count > 0) {
                        in->args = (IrCallArg *)calloc((size_t)si->arg_count, sizeof(IrCallArg));
                        in->arg_count = si->arg_count;
                        for (int a = 0; a < si->arg_count; a++) {
                            in->args[a].op = ssa_val_to_ir(si->args[a]);
                            in->args[a].pass_type = si->args[a].type;
                            in->args[a].mode =
                                (si->args[a].type == TYPE_F32 || si->args[a].type == TYPE_F64)
                                    ? IR_ARG_XMM
                                    : IR_ARG_GP;
                        }
                    }
                } else if (si->op == IR_STORE_ARR) {
                    if (si->arg_count >= 3) {
                        in->c = ssa_val_to_ir(si->args[0]);
                        in->a = ssa_val_to_ir(si->args[1]);
                        in->b = ssa_val_to_ir(si->args[2]);
                    }
                    if (si->arg_count > 0) {
                        in->args = (IrCallArg *)calloc((size_t)si->arg_count, sizeof(IrCallArg));
                        in->arg_count = si->arg_count;
                        for (int a = 0; a < si->arg_count; a++) {
                            in->args[a].op = ssa_val_to_ir(si->args[a]);
                            in->args[a].pass_type = si->args[a].type;
                            in->args[a].mode =
                                (si->args[a].type == TYPE_F32 || si->args[a].type == TYPE_F64)
                                    ? IR_ARG_XMM
                                    : IR_ARG_GP;
                        }
                    }
                } else if (si->op == IR_LOAD_ARR) {
                    in->c = ssa_val_to_ir(si->lhs);
                    if (si->has_rhs)
                        in->a = ssa_val_to_ir(si->rhs);
                } else if (si->op == IR_ELEM_ADDR) {
                    in->c = ssa_val_to_ir(si->lhs);
                    if (si->has_rhs)
                        in->a = ssa_val_to_ir(si->rhs);
                } else if (si->op == IR_STORE_IND) {
                    in->dst = ssa_val_to_ir(si->lhs);
                    if (si->has_rhs)
                        in->a = ssa_val_to_ir(si->rhs);
                } else if (si->op == IR_ATOMIC_CMPXCHG) {
                    if (si->arg_count >= 3) {
                        in->a = ssa_val_to_ir(si->args[0]);
                        in->b = ssa_val_to_ir(si->args[1]);
                        in->c = ssa_val_to_ir(si->args[2]);
                    }
                    if (si->arg_count > 0) {
                        in->args = (IrCallArg *)calloc((size_t)si->arg_count, sizeof(IrCallArg));
                        in->arg_count = si->arg_count;
                        for (int a = 0; a < si->arg_count; a++) {
                            in->args[a].op = ssa_val_to_ir(si->args[a]);
                            in->args[a].pass_type = si->args[a].type;
                            in->args[a].mode =
                                (si->args[a].type == TYPE_F32 || si->args[a].type == TYPE_F64)
                                    ? IR_ARG_XMM
                                    : IR_ARG_GP;
                        }
                    }
                } else if (si->op == IR_LEA && si->lhs.kind == IRV_FUNC) {
                    in->a = ssa_val_to_ir(si->lhs);
                    in->sym_name = si->lhs.name ? safe_strdup(si->lhs.name) : NULL;
                    ssa_apply_call_meta(in, meta, mf, si->lhs.name, si->sym_overload_index);
                } else {
                    in->a = ssa_val_to_ir(si->lhs);
                    if (si->has_rhs)
                        in->b = ssa_val_to_ir(si->rhs);
                }
            }

            const SsaTerminator *t = &blk->term;
            switch (t->kind) {
            case SSA_TERM_JUMP: {
                int dst_idx = ssa_block_index(sf, t->jump_block);
                const SsaBlock *dst = dst_idx >= 0 ? &sf->blocks[dst_idx] : NULL;
                int dst_lbl_id = dst_idx >= 0 ? blk_labels[dst_idx] : -1;
                char dst_lbl[128];
                snprintf(dst_lbl, sizeof(dst_lbl), ".ssa_%s_b%d", sf->name ? sf->name : "fn",
                         t->jump_block);
                ssa_lower_emit_edge_moves(irf, dst, t->jump_args, t->jump_arg_count);
                ssa_lower_emit_jmp(irf, dst_lbl_id, dst_lbl);
                break;
            }
            case SSA_TERM_BRANCH: {
                int then_idx = ssa_block_index(sf, t->then_block);
                int else_idx = ssa_block_index(sf, t->else_block);
                const SsaBlock *then_b = then_idx >= 0 ? &sf->blocks[then_idx] : NULL;
                const SsaBlock *else_b = else_idx >= 0 ? &sf->blocks[else_idx] : NULL;
                int then_lbl_id = then_idx >= 0 ? blk_labels[then_idx] : -1;
                int else_lbl_id = else_idx >= 0 ? blk_labels[else_idx] : -1;
                char then_lbl[128], else_lbl[128];
                snprintf(then_lbl, sizeof(then_lbl), ".ssa_%s_b%d", sf->name ? sf->name : "fn",
                         t->then_block);
                snprintf(else_lbl, sizeof(else_lbl), ".ssa_%s_b%d", sf->name ? sf->name : "fn",
                         t->else_block);
                if (t->then_arg_count == 0 && t->else_arg_count == 0) {
                    IrInstr *jz = ir_emit(irf, IR_JZ);
                    jz->a = ssa_val_to_ir(t->cond);
                    jz->label = else_lbl_id;
                    jz->text = safe_strdup(else_lbl);
                    ssa_lower_emit_jmp(irf, then_lbl_id, then_lbl);
                } else {
                    int else_edge_id = next_global_label++;
                    char else_edge[160];
                    snprintf(else_edge, sizeof(else_edge), ".ssa_%s_e%d_%d",
                             sf->name ? sf->name : "fn", blk->id, t->else_block);
                    IrInstr *jz = ir_emit(irf, IR_JZ);
                    jz->a = ssa_val_to_ir(t->cond);
                    jz->label = else_edge_id;
                    jz->text = safe_strdup(else_edge);
                    ssa_lower_emit_edge_moves(irf, then_b, t->then_args, t->then_arg_count);
                    ssa_lower_emit_jmp(irf, then_lbl_id, then_lbl);
                    ssa_lower_emit_label(irf, else_edge_id, else_edge);
                    ssa_lower_emit_edge_moves(irf, else_b, t->else_args, t->else_arg_count);
                    ssa_lower_emit_jmp(irf, else_lbl_id, else_lbl);
                }
                break;
            }
            case SSA_TERM_RETURN: {
                IrInstr *ret = ir_emit(irf, IR_RET);
                if (t->has_ret_value) {
                    ret->a = ssa_val_to_ir(t->ret_value);
                    ret->type = t->ret_value.type;
                    ret->flags |= IRF_RET_VAL;
                }
                break;
            }
            case SSA_TERM_ASM: {
                IrInstr *a = ir_emit(irf, IR_ASM);
                a->text = t->asm_text ? safe_strdup(t->asm_text) : NULL;
                break;
            }
            case SSA_TERM_UNREACHABLE:
                break;
            }
        }
        free(blk_labels);
        irf->next_label = next_global_label;
    }
    return ir;
}

/* ============================================================
 * 基础优化遍：常量传播/折叠 + 分支折叠 + 不可达块清理 + DCE
 * （ADR-0029 / NP-11 S2 / TC-0243）
 * ============================================================ */

static SsaValue ssa_make_folded_imm(SsaProgram *p, VarType type, long long imm, int is_unsigned,
                                    int is_wide) {
    long long norm = imm;
    char buf[32];
    if (is_wide) {
        if (is_unsigned)
            snprintf(buf, sizeof(buf), "%llu", (unsigned long long)norm);
        else
            snprintf(buf, sizeof(buf), "%lld", norm);
    } else if (is_unsigned) {
        norm = (long long)(unsigned int)imm;
        snprintf(buf, sizeof(buf), "%u", (unsigned int)norm);
    } else {
        norm = (long long)(int)imm;
        snprintf(buf, sizeof(buf), "%d", (int)norm);
    }
    SsaValue v = ssa_value_imm(p, type, norm, buf);
    return v;
}

static int ssa_eval_binop(const char *op, long long a, long long b, int flags, long long *out) {
    if (!op || (flags & IRF_FLOAT) || (flags & IRF_WIDE128))
        return 0;
    int wide = (flags & IRF_WIDE) != 0;
    int is_u = (flags & IRF_UNSIGNED) != 0;
    int width = wide ? 64 : 32;

    if (strcmp(op, "==") == 0) {
        *out = wide ? (is_u ? ((unsigned long long)a == (unsigned long long)b) : (a == b))
                    : (is_u ? ((unsigned int)a == (unsigned int)b) : ((int)a == (int)b));
        return 1;
    }
    if (strcmp(op, "!=") == 0) {
        *out = wide ? (is_u ? ((unsigned long long)a != (unsigned long long)b) : (a != b))
                    : (is_u ? ((unsigned int)a != (unsigned int)b) : ((int)a != (int)b));
        return 1;
    }
    if (strcmp(op, "<") == 0) {
        *out = wide ? (is_u ? ((unsigned long long)a < (unsigned long long)b) : (a < b))
                    : (is_u ? ((unsigned int)a < (unsigned int)b) : ((int)a < (int)b));
        return 1;
    }
    if (strcmp(op, "<=") == 0) {
        *out = wide ? (is_u ? ((unsigned long long)a <= (unsigned long long)b) : (a <= b))
                    : (is_u ? ((unsigned int)a <= (unsigned int)b) : ((int)a <= (int)b));
        return 1;
    }
    if (strcmp(op, ">") == 0) {
        *out = wide ? (is_u ? ((unsigned long long)a > (unsigned long long)b) : (a > b))
                    : (is_u ? ((unsigned int)a > (unsigned int)b) : ((int)a > (int)b));
        return 1;
    }
    if (strcmp(op, ">=") == 0) {
        *out = wide ? (is_u ? ((unsigned long long)a >= (unsigned long long)b) : (a >= b))
                    : (is_u ? ((unsigned int)a >= (unsigned int)b) : ((int)a >= (int)b));
        return 1;
    }

    if (strcmp(op, "+") == 0) {
        if (wide)
            *out = (long long)((unsigned long long)a + (unsigned long long)b);
        else if (is_u)
            *out = (long long)((unsigned int)a + (unsigned int)b);
        else
            *out = (long long)(int)((unsigned int)a + (unsigned int)b);
        return 1;
    }
    if (strcmp(op, "-") == 0) {
        if (wide)
            *out = (long long)((unsigned long long)a - (unsigned long long)b);
        else if (is_u)
            *out = (long long)((unsigned int)a - (unsigned int)b);
        else
            *out = (long long)(int)((unsigned int)a - (unsigned int)b);
        return 1;
    }
    if (strcmp(op, "*") == 0) {
        if (wide)
            *out = (long long)((unsigned long long)a * (unsigned long long)b);
        else if (is_u)
            *out = (long long)((unsigned int)a * (unsigned int)b);
        else
            *out = (long long)(int)((unsigned int)a * (unsigned int)b);
        return 1;
    }
    if (strcmp(op, "/") == 0) {
        if (wide) {
            if (is_u) {
                if ((unsigned long long)b == 0)
                    return 0;
                *out = (long long)((unsigned long long)a / (unsigned long long)b);
            } else {
                if (b == 0 || (a == (-9223372036854775807LL - 1) && b == -1))
                    return 0;
                *out = a / b;
            }
        } else if (is_u) {
            if ((unsigned int)b == 0)
                return 0;
            *out = (long long)((unsigned int)a / (unsigned int)b);
        } else {
            int ai = (int)a, bi = (int)b;
            if (bi == 0 || (ai == (-2147483647 - 1) && bi == -1))
                return 0;
            *out = (long long)(ai / bi);
        }
        return 1;
    }
    if (strcmp(op, "%") == 0) {
        if (wide) {
            if (is_u) {
                if ((unsigned long long)b == 0)
                    return 0;
                *out = (long long)((unsigned long long)a % (unsigned long long)b);
            } else {
                if (b == 0 || (a == (-9223372036854775807LL - 1) && b == -1))
                    return 0;
                *out = a % b;
            }
        } else if (is_u) {
            if ((unsigned int)b == 0)
                return 0;
            *out = (long long)((unsigned int)a % (unsigned int)b);
        } else {
            int ai = (int)a, bi = (int)b;
            if (bi == 0 || (ai == (-2147483647 - 1) && bi == -1))
                return 0;
            *out = (long long)(ai % bi);
        }
        return 1;
    }
    if (strcmp(op, "&") == 0) {
        *out = wide ? (a & b) : (long long)((unsigned int)a & (unsigned int)b);
        return 1;
    }
    if (strcmp(op, "|") == 0) {
        *out = wide ? (a | b) : (long long)((unsigned int)a | (unsigned int)b);
        return 1;
    }
    if (strcmp(op, "^") == 0) {
        *out = wide ? (a ^ b) : (long long)((unsigned int)a ^ (unsigned int)b);
        return 1;
    }
    if (strcmp(op, "<<") == 0) {
        long long sh = wide ? b : (long long)(int)b;
        if (sh < 0 || sh >= width)
            return 0;
        if (wide)
            *out = (long long)((unsigned long long)a << (unsigned int)sh);
        else
            *out = (long long)((unsigned int)a << (unsigned int)sh);
        return 1;
    }
    if (strcmp(op, ">>") == 0) {
        long long sh = wide ? b : (long long)(int)b;
        if (sh < 0 || sh >= width)
            return 0;
        if (wide)
            *out = is_u ? (long long)((unsigned long long)a >> (unsigned int)sh)
                        : (a >> (unsigned int)sh);
        else
            *out = is_u ? (long long)((unsigned int)a >> (unsigned int)sh)
                        : (long long)((int)a >> (unsigned int)sh);
        return 1;
    }
    return 0;
}

static int ssa_eval_unop(const char *op, long long a, int flags, long long *out) {
    if (!op || (flags & IRF_FLOAT) || (flags & IRF_WIDE128))
        return 0;
    int wide = (flags & IRF_WIDE) != 0;
    int is_u = (flags & IRF_UNSIGNED) != 0;
    if (strcmp(op, "-") == 0) {
        if (wide)
            *out = (long long)(0ULL - (unsigned long long)a);
        else if (is_u)
            *out = (long long)(0U - (unsigned int)a);
        else
            *out = (long long)(int)(0U - (unsigned int)a);
        return 1;
    }
    if (strcmp(op, "~") == 0) {
        *out = wide ? ~a : (long long)~(unsigned int)a;
        return 1;
    }
    if (strcmp(op, "!") == 0) {
        *out = wide ? (a == 0 ? 1 : 0) : ((unsigned int)a == 0 ? 1 : 0);
        return 1;
    }
    return 0;
}

static int ssa_replace_if_const(SsaValue *v, const unsigned char *has_const,
                                const SsaValue *const_map, int map_len) {
    if (v->id >= 0 && v->id < map_len && has_const[v->id]) {
        if (v->id != const_map[v->id].id || v->kind != const_map[v->id].kind ||
            v->imm != const_map[v->id].imm) {
            *v = const_map[v->id];
            return 1;
        }
    }
    return 0;
}

static int ssa_instr_has_side_effect(const SsaInstr *ins) {
    if (ins->flags & (IRF_VOLATILE | IRF_ATOMIC))
        return 1;
    switch (ins->op) {
    case IR_CALL:
    case IR_INTRINSIC:
    case IR_STORE:
    case IR_STORE_IND:
    case IR_STORE_ARR:
    case IR_STRUCT_COPY:
    case IR_ZERO_MEM:
    case IR_ATOMIC_FETCH_ADD:
    case IR_ATOMIC_EXCHANGE:
    case IR_ATOMIC_CMPXCHG:
    case IR_FENCE:
    case IR_BOUNDS_CHECK:
    case IR_ASM:
    case IR_LOCAL_DECL:
        return 1;
    case IR_CAST: {
        VarType dst_t = type_strip_const(ins->type);
        VarType src_t = type_strip_const(ins->lhs.type);
        int dst_128 = (dst_t == TYPE_I128 || dst_t == TYPE_U128);
        int src_128 = (src_t == TYPE_I128 || src_t == TYPE_U128);
        int dst_fp = (dst_t == TYPE_F32 || dst_t == TYPE_F64);
        int src_fp = (src_t == TYPE_F32 || src_t == TYPE_F64);
        if ((dst_128 && src_fp) || (dst_fp && src_128))
            return 1; /* Keep unsupported i128/u128 <-> float cast for backend error */
        return 0;
    }
    default:
        return 0;
    }
}

static void ssa_seed_const_block_params(const SsaFunc *f, unsigned char *has_const,
                                        SsaValue *const_map, int map_len) {
    /* 若非 entry 块所有入边的第 k 个实参均为同一个整数常量，则该块参数等价于该常量。 */
    for (int bi = 1; bi < f->block_count; bi++) {
        const SsaBlock *target = &f->blocks[bi];
        if (target->param_count <= 0)
            continue;
        for (int k = 0; k < target->param_count; k++) {
            int vid = target->params[k].value_id;
            if (vid < 0 || vid >= map_len)
                continue;
            int seen = 0;
            int uniform = 1;
            SsaValue common;
            memset(&common, 0, sizeof(common));

            for (int pi = 0; pi < f->block_count && uniform; pi++) {
                const SsaTerminator *t = &f->blocks[pi].term;
                const SsaValue *edges[2] = {NULL, NULL};
                int counts[2] = {0, 0};
                int edge_n = 0;
                if (t->kind == SSA_TERM_JUMP && t->jump_block == target->id) {
                    edges[edge_n] = t->jump_args;
                    counts[edge_n] = t->jump_arg_count;
                    edge_n++;
                } else if (t->kind == SSA_TERM_BRANCH) {
                    if (t->then_block == target->id) {
                        edges[edge_n] = t->then_args;
                        counts[edge_n] = t->then_arg_count;
                        edge_n++;
                    }
                    if (t->else_block == target->id) {
                        edges[edge_n] = t->else_args;
                        counts[edge_n] = t->else_arg_count;
                        edge_n++;
                    }
                }
                for (int e = 0; e < edge_n; e++) {
                    if (k >= counts[e]) {
                        uniform = 0;
                        break;
                    }
                    const SsaValue *arg = &edges[e][k];
                    if (arg->kind != IRV_IMM) {
                        uniform = 0;
                        break;
                    }
                    if (!seen) {
                        common = *arg;
                        seen = 1;
                    } else if (arg->imm != common.imm || arg->imm_hi != common.imm_hi ||
                               arg->type != common.type) {
                        uniform = 0;
                        break;
                    }
                }
            }
            if (seen && uniform) {
                has_const[vid] = 1;
                const_map[vid] = common;
            }
        }
    }
}

static int ssa_name_aliased(const char *const *names, int count, const char *name) {
    if (!names || !name)
        return 0;
    for (int i = 0; i < count; i++) {
        if (names[i] && strcmp(names[i], name) == 0)
            return 1;
    }
    return 0;
}

static const char **ssa_collect_aliased_names(const SsaFunc *f, int *out_count) {
    const char **names = NULL;
    int count = 0;
    int cap = 0;
    for (int bi = 0; bi < f->block_count; bi++) {
        const SsaBlock *blk = &f->blocks[bi];
        for (int ii = 0; ii < blk->instr_count; ii++) {
            const SsaInstr *ins = &blk->instrs[ii];
            if ((ins->op == IR_LEA || ins->op == IR_ELEM_ADDR) && ins->lhs.name &&
                ins->lhs.name[0]) {
                if (!ssa_name_aliased((const char *const *)names, count, ins->lhs.name)) {
                    if (count >= cap) {
                        int ncap = cap == 0 ? 16 : cap * 2;
                        const char **nn =
                            (const char **)realloc((void *)names, (size_t)ncap * sizeof(char *));
                        if (!nn)
                            break;
                        names = nn;
                        cap = ncap;
                    }
                    names[count++] = ins->lhs.name;
                }
            }
        }
    }
    *out_count = count;
    return names;
}

static int ssa_fold_constants_func(SsaProgram *p, SsaFunc *f) {
    int map_len = p->next_value_id;
    if (map_len <= 0)
        return 0;
    unsigned char *has_const = (unsigned char *)calloc((size_t)map_len, 1);
    SsaValue *const_map = (SsaValue *)calloc((size_t)map_len, sizeof(SsaValue));
    if (!has_const || !const_map) {
        free(has_const);
        free(const_map);
        return 0;
    }
    int aliased_n = 0;
    const char **aliased = ssa_collect_aliased_names(f, &aliased_n);

    ssa_seed_const_block_params(f, has_const, const_map, map_len);

    int changes = 0;
    for (int bi = 0; bi < f->block_count; bi++) {
        SsaBlock *blk = &f->blocks[bi];
        for (int ii = 0; ii < blk->instr_count; ii++) {
            SsaInstr *ins = &blk->instrs[ii];
            if (ins->op == IR_CALL || ins->op == IR_INTRINSIC || ins->op == IR_STORE_ARR ||
                ins->op == IR_ATOMIC_CMPXCHG) {
                for (int a = 0; a < ins->arg_count; a++)
                    changes += ssa_replace_if_const(&ins->args[a], has_const, const_map, map_len);
            } else if (ins->op == IR_LEA) {
                /* 绝不能把取址目标替换为常量 */
            } else {
                changes += ssa_replace_if_const(&ins->lhs, has_const, const_map, map_len);
                if (ins->op == IR_MOVE)
                    ins->text = ins->lhs.name;
                if (ins->has_rhs)
                    changes += ssa_replace_if_const(&ins->rhs, has_const, const_map, map_len);
            }

            if (!ins->has_result || ins->result.id < 0 || ins->result.id >= map_len)
                continue;
            if (ins->flags & (IRF_FLOAT | IRF_WIDE128 | IRF_VOLATILE | IRF_ATOMIC))
                continue;
            if (ins->result.kind == IRV_GLOBAL ||
                ssa_name_aliased((const char *const *)aliased, aliased_n, ins->result.name))
                continue;

            if (ins->op == IR_MOVE && ins->lhs.kind == IRV_IMM) {
                VarType mt = ins->type;
                if (mt == TYPE_I8 || mt == TYPE_I16 || mt == TYPE_I32 || mt == TYPE_I64 ||
                    mt == TYPE_U8 || mt == TYPE_U16 || mt == TYPE_U32 || mt == TYPE_U64 ||
                    mt == TYPE_BOOL) {
                    int is_u = (mt == TYPE_U8 || mt == TYPE_U16 || mt == TYPE_U32 ||
                                mt == TYPE_U64 || mt == TYPE_BOOL);
                    int is_w = (mt == TYPE_I64 || mt == TYPE_U64);
                    long long v = ins->lhs.imm;
                    if (mt == TYPE_I8)
                        v = (long long)(signed char)v;
                    else if (mt == TYPE_U8)
                        v = (long long)(unsigned char)v;
                    else if (mt == TYPE_I16)
                        v = (long long)(short)v;
                    else if (mt == TYPE_U16)
                        v = (long long)(unsigned short)v;
                    else if (mt == TYPE_I32)
                        v = (long long)(int)v;
                    else if (mt == TYPE_U32)
                        v = (long long)(unsigned int)v;
                    else if (mt == TYPE_BOOL)
                        v = (v != 0) ? 1 : 0;
                    has_const[ins->result.id] = 1;
                    const_map[ins->result.id] = ssa_make_folded_imm(p, mt, v, is_u, is_w);
                } else {
                    has_const[ins->result.id] = 1;
                    const_map[ins->result.id] = ins->lhs;
                }
            } else if (ins->op == IR_CAST && ins->lhs.kind == IRV_IMM &&
                       (ins->type == TYPE_I8 || ins->type == TYPE_I16 || ins->type == TYPE_I32 ||
                        ins->type == TYPE_I64 || ins->type == TYPE_U8 || ins->type == TYPE_U16 ||
                        ins->type == TYPE_U32 || ins->type == TYPE_U64 || ins->type == TYPE_BOOL)) {
                int is_u =
                    (ins->type == TYPE_U8 || ins->type == TYPE_U16 || ins->type == TYPE_U32 ||
                     ins->type == TYPE_U64 || ins->type == TYPE_BOOL);
                int is_w = (ins->type == TYPE_I64 || ins->type == TYPE_U64);
                long long v = ins->lhs.imm;
                if (ins->type == TYPE_I8)
                    v = (long long)(signed char)v;
                else if (ins->type == TYPE_U8)
                    v = (long long)(unsigned char)v;
                else if (ins->type == TYPE_I16)
                    v = (long long)(short)v;
                else if (ins->type == TYPE_U16)
                    v = (long long)(unsigned short)v;
                else if (ins->type == TYPE_I32)
                    v = (long long)(int)v;
                else if (ins->type == TYPE_U32)
                    v = (long long)(unsigned int)v;
                else if (ins->type == TYPE_BOOL)
                    v = (v != 0) ? 1 : 0;
                SsaValue cv = ssa_make_folded_imm(p, ins->type, v, is_u, is_w);
                has_const[ins->result.id] = 1;
                const_map[ins->result.id] = cv;
                changes++;
            } else if (ins->op == IR_BINOP && ins->has_rhs && ins->lhs.kind == IRV_IMM &&
                       ins->rhs.kind == IRV_IMM) {
                long long folded = 0;
                if (ssa_eval_binop(ins->text, ins->lhs.imm, ins->rhs.imm, ins->flags, &folded)) {
                    int is_u = (ins->flags & IRF_UNSIGNED) != 0;
                    int is_w = (ins->flags & IRF_WIDE) != 0;
                    SsaValue cv = ssa_make_folded_imm(p, ins->type, folded, is_u, is_w);
                    has_const[ins->result.id] = 1;
                    const_map[ins->result.id] = cv;
                    changes++;
                }
            } else if (ins->op == IR_UNOP && ins->lhs.kind == IRV_IMM) {
                long long folded = 0;
                if (ssa_eval_unop(ins->text, ins->lhs.imm, ins->flags, &folded)) {
                    int is_u = (ins->flags & IRF_UNSIGNED) != 0;
                    int is_w = (ins->flags & IRF_WIDE) != 0;
                    SsaValue cv = ssa_make_folded_imm(p, ins->type, folded, is_u, is_w);
                    has_const[ins->result.id] = 1;
                    const_map[ins->result.id] = cv;
                    changes++;
                }
            }
        }

        SsaTerminator *t = &blk->term;
        switch (t->kind) {
        case SSA_TERM_JUMP:
            for (int a = 0; a < t->jump_arg_count; a++)
                changes += ssa_replace_if_const(&t->jump_args[a], has_const, const_map, map_len);
            break;
        case SSA_TERM_BRANCH:
            changes += ssa_replace_if_const(&t->cond, has_const, const_map, map_len);
            for (int a = 0; a < t->then_arg_count; a++)
                changes += ssa_replace_if_const(&t->then_args[a], has_const, const_map, map_len);
            for (int a = 0; a < t->else_arg_count; a++)
                changes += ssa_replace_if_const(&t->else_args[a], has_const, const_map, map_len);
            if (t->cond.kind == IRV_IMM) {
                int take_then = (t->cond.imm != 0);
                int target = take_then ? t->then_block : t->else_block;
                SsaValue *keep_args = take_then ? t->then_args : t->else_args;
                int keep_count = take_then ? t->then_arg_count : t->else_arg_count;
                SsaValue *drop_args = take_then ? t->else_args : t->then_args;
                free(drop_args);
                t->kind = SSA_TERM_JUMP;
                t->jump_block = target;
                t->jump_args = keep_args;
                t->jump_arg_count = keep_count;
                t->then_args = NULL;
                t->then_arg_count = 0;
                t->else_args = NULL;
                t->else_arg_count = 0;
                t->then_block = -1;
                t->else_block = -1;
                changes++;
            }
            break;
        case SSA_TERM_RETURN:
            if (t->has_ret_value)
                changes += ssa_replace_if_const(&t->ret_value, has_const, const_map, map_len);
            break;
        case SSA_TERM_ASM:
        case SSA_TERM_UNREACHABLE:
            break;
        }
    }

    free(aliased);
    free(has_const);
    free(const_map);
    return changes;
}

static int ssa_find_block_index(const SsaFunc *f, int id) {
    for (int i = 0; i < f->block_count; i++) {
        if (f->blocks[i].id == id)
            return i;
    }
    return -1;
}

static int ssa_remove_unreachable_blocks_func(SsaFunc *f) {
    if (f->block_count <= 1)
        return 0;
    unsigned char *reach = (unsigned char *)calloc((size_t)f->block_count, 1);
    int *queue = (int *)malloc((size_t)f->block_count * sizeof(int));
    if (!reach || !queue) {
        free(reach);
        free(queue);
        return 0;
    }

    int qhead = 0, qtail = 0;
    reach[0] = 1;
    queue[qtail++] = 0;
    while (qhead < qtail) {
        int bi = queue[qhead++];
        const SsaTerminator *t = &f->blocks[bi].term;
        if (t->kind == SSA_TERM_JUMP) {
            int ti = ssa_find_block_index(f, t->jump_block);
            if (ti >= 0 && !reach[ti]) {
                reach[ti] = 1;
                queue[qtail++] = ti;
            }
        } else if (t->kind == SSA_TERM_BRANCH) {
            int ti = ssa_find_block_index(f, t->then_block);
            int ei = ssa_find_block_index(f, t->else_block);
            if (ti >= 0 && !reach[ti]) {
                reach[ti] = 1;
                queue[qtail++] = ti;
            }
            if (ei >= 0 && !reach[ei]) {
                reach[ei] = 1;
                queue[qtail++] = ei;
            }
        }
    }

    int removed = 0;
    int write = 0;
    for (int bi = 0; bi < f->block_count; bi++) {
        if (reach[bi]) {
            if (write != bi)
                f->blocks[write] = f->blocks[bi];
            write++;
        } else {
            SsaBlock *blk = &f->blocks[bi];
            free(blk->params);
            for (int ii = 0; ii < blk->instr_count; ii++)
                free(blk->instrs[ii].args);
            free(blk->instrs);
            free(blk->term.then_args);
            free(blk->term.else_args);
            free(blk->term.jump_args);
            removed++;
        }
    }
    f->block_count = write;

    free(reach);
    free(queue);
    return removed;
}

static void ssa_mark_use(int *uses, int map_len, const SsaValue *v) {
    if (v->id >= 0 && v->id < map_len)
        uses[v->id]++;
}

static int ssa_dce_func(SsaProgram *p, SsaFunc *f) {
    int map_len = p->next_value_id;
    if (map_len <= 0)
        return 0;
    int total_removed = 0;
    for (;;) {
        int *uses = (int *)calloc((size_t)map_len, sizeof(int));
        if (!uses)
            break;
        for (int bi = 0; bi < f->block_count; bi++) {
            const SsaBlock *blk = &f->blocks[bi];
            for (int ii = 0; ii < blk->instr_count; ii++) {
                const SsaInstr *ins = &blk->instrs[ii];
                if (ins->op == IR_CALL || ins->op == IR_INTRINSIC || ins->op == IR_STORE_ARR ||
                    ins->op == IR_ATOMIC_CMPXCHG) {
                    if (ins->op == IR_CALL && (ins->flags & IRF_SRET))
                        ssa_mark_use(uses, map_len, &ins->lhs);
                    for (int a = 0; a < ins->arg_count; a++)
                        ssa_mark_use(uses, map_len, &ins->args[a]);
                } else {
                    ssa_mark_use(uses, map_len, &ins->lhs);
                    if (ins->has_rhs)
                        ssa_mark_use(uses, map_len, &ins->rhs);
                }
            }
            const SsaTerminator *t = &blk->term;
            switch (t->kind) {
            case SSA_TERM_JUMP:
                for (int a = 0; a < t->jump_arg_count; a++)
                    ssa_mark_use(uses, map_len, &t->jump_args[a]);
                break;
            case SSA_TERM_BRANCH:
                ssa_mark_use(uses, map_len, &t->cond);
                for (int a = 0; a < t->then_arg_count; a++)
                    ssa_mark_use(uses, map_len, &t->then_args[a]);
                for (int a = 0; a < t->else_arg_count; a++)
                    ssa_mark_use(uses, map_len, &t->else_args[a]);
                break;
            case SSA_TERM_RETURN:
                if (t->has_ret_value)
                    ssa_mark_use(uses, map_len, &t->ret_value);
                break;
            case SSA_TERM_ASM:
            case SSA_TERM_UNREACHABLE:
                break;
            }
        }

        int aliased_n = 0;
        const char **aliased = ssa_collect_aliased_names(f, &aliased_n);
        int removed = 0;
        for (int bi = 0; bi < f->block_count; bi++) {
            SsaBlock *blk = &f->blocks[bi];
            int write = 0;
            for (int ii = 0; ii < blk->instr_count; ii++) {
                SsaInstr *ins = &blk->instrs[ii];
                int dead = 0;
                int keep_aliased =
                    (ins->has_result &&
                     (ins->result.kind == IRV_GLOBAL ||
                      ssa_name_aliased((const char *const *)aliased, aliased_n, ins->result.name)));
                if (!ssa_instr_has_side_effect(ins) && !keep_aliased) {
                    if (!ins->has_result)
                        dead = 1;
                    else if (ins->result.id >= 0 && ins->result.id < map_len &&
                             uses[ins->result.id] == 0)
                        dead = 1;
                }
                if (dead) {
                    free(ins->args);
                    removed++;
                } else {
                    if (write != ii)
                        blk->instrs[write] = blk->instrs[ii];
                    write++;
                }
            }
            blk->instr_count = write;
        }
        free(aliased);
        free(uses);
        total_removed += removed;
        if (removed == 0)
            break;
    }
    return total_removed;
}

static void ssa_compact_edge_args(SsaValue *args, int *arg_count, const unsigned char *keep,
                                  int orig_count) {
    if (!args || !arg_count)
        return;
    int w = 0;
    int n = *arg_count < orig_count ? *arg_count : orig_count;
    for (int k = 0; k < n; k++) {
        if (keep[k])
            args[w++] = args[k];
    }
    *arg_count = w;
}

static int ssa_remove_dead_block_params_func(SsaProgram *p, SsaFunc *f) {
    int map_len = p->next_value_id;
    if (map_len <= 0 || f->block_count <= 1)
        return 0;
    int *uses = (int *)calloc((size_t)map_len, sizeof(int));
    if (!uses)
        return 0;
    for (int bi = 0; bi < f->block_count; bi++) {
        const SsaBlock *blk = &f->blocks[bi];
        for (int ii = 0; ii < blk->instr_count; ii++) {
            const SsaInstr *ins = &blk->instrs[ii];
            if (ins->op == IR_CALL || ins->op == IR_INTRINSIC || ins->op == IR_STORE_ARR ||
                ins->op == IR_ATOMIC_CMPXCHG) {
                if (ins->op == IR_CALL && (ins->flags & IRF_SRET))
                    ssa_mark_use(uses, map_len, &ins->lhs);
                for (int a = 0; a < ins->arg_count; a++)
                    ssa_mark_use(uses, map_len, &ins->args[a]);
            } else {
                ssa_mark_use(uses, map_len, &ins->lhs);
                if (ins->has_rhs)
                    ssa_mark_use(uses, map_len, &ins->rhs);
            }
        }
        const SsaTerminator *t = &blk->term;
        switch (t->kind) {
        case SSA_TERM_JUMP:
            for (int a = 0; a < t->jump_arg_count; a++)
                ssa_mark_use(uses, map_len, &t->jump_args[a]);
            break;
        case SSA_TERM_BRANCH:
            ssa_mark_use(uses, map_len, &t->cond);
            for (int a = 0; a < t->then_arg_count; a++)
                ssa_mark_use(uses, map_len, &t->then_args[a]);
            for (int a = 0; a < t->else_arg_count; a++)
                ssa_mark_use(uses, map_len, &t->else_args[a]);
            break;
        case SSA_TERM_RETURN:
            if (t->has_ret_value)
                ssa_mark_use(uses, map_len, &t->ret_value);
            break;
        case SSA_TERM_ASM:
        case SSA_TERM_UNREACHABLE:
            break;
        }
    }

    int removed = 0;
    for (int bi = 1; bi < f->block_count; bi++) {
        SsaBlock *target = &f->blocks[bi];
        int orig_n = target->param_count;
        if (orig_n <= 0)
            continue;
        unsigned char *keep = (unsigned char *)calloc((size_t)orig_n, 1);
        if (!keep)
            continue;
        int dead_here = 0;
        for (int k = 0; k < orig_n; k++) {
            int vid = target->params[k].value_id;
            if (vid >= 0 && vid < map_len && uses[vid] == 0) {
                keep[k] = 0;
                dead_here++;
            } else {
                keep[k] = 1;
            }
        }
        if (dead_here > 0) {
            int w = 0;
            for (int k = 0; k < orig_n; k++) {
                if (keep[k])
                    target->params[w++] = target->params[k];
            }
            target->param_count = w;
            for (int pi = 0; pi < f->block_count; pi++) {
                SsaTerminator *t = &f->blocks[pi].term;
                if (t->kind == SSA_TERM_JUMP && t->jump_block == target->id) {
                    ssa_compact_edge_args(t->jump_args, &t->jump_arg_count, keep, orig_n);
                } else if (t->kind == SSA_TERM_BRANCH) {
                    if (t->then_block == target->id)
                        ssa_compact_edge_args(t->then_args, &t->then_arg_count, keep, orig_n);
                    if (t->else_block == target->id)
                        ssa_compact_edge_args(t->else_args, &t->else_arg_count, keep, orig_n);
                }
            }
            removed += dead_here;
        }
        free(keep);
    }

    free(uses);
    return removed;
}

static const SsaFunc *ssa_find_func(const SsaProgram *p, const char *name, int sym_overload_index) {
    if (!p || !name)
        return NULL;
    for (int i = 0; i < p->func_count; i++) {
        if (p->funcs[i].name && strcmp(p->funcs[i].name, name) == 0 &&
            p->funcs[i].sym_overload_index == sym_overload_index)
            return &p->funcs[i];
    }
    return NULL;
}

static int ssa_is_inlinable_leaf(const SsaFunc *caller, const SsaFunc *callee,
                                 const SsaInstr *call_ins) {
    if (!callee || callee == caller)
        return 0;
    if (callee->incomplete)
        return 0;
    if (call_ins->sym_plain_extern || call_ins->sym_export_name ||
        call_ins->call_abi != CALL_ABI_DEFAULT)
        return 0;
    if (callee->block_count != 1)
        return 0;
    const SsaBlock *cb = &callee->blocks[0];
    if (cb->term.kind != SSA_TERM_RETURN)
        return 0;
    if (cb->instr_count > 6)
        return 0;
    if (call_ins->arg_count != cb->param_count)
        return 0;
    if (call_ins->has_result && !cb->term.has_ret_value)
        return 0;
    for (int i = 0; i < cb->instr_count; i++) {
        if (cb->instrs[i].lhs.is_array || (cb->instrs[i].has_rhs && cb->instrs[i].rhs.is_array))
            return 0;
        switch (cb->instrs[i].op) {
        case IR_CALL:
        case IR_LOCAL_DECL:
        case IR_FENCE:
        case IR_BOUNDS_CHECK:
        case IR_ASM:
        case IR_LOAD_ARR:
        case IR_STORE_ARR:
        case IR_ELEM_ADDR:
            return 0;
        default:
            break;
        }
    }
    return 1;
}

static SsaValue ssa_remap_value(SsaValue v, const unsigned char *has_map, const SsaValue *val_map,
                                int map_len) {
    if (v.id >= 0 && v.id < map_len && has_map[v.id])
        return val_map[v.id];
    return v;
}

static int ssa_inline_func_calls(SsaProgram *p, SsaFunc *caller) {
    int inlined = 0;
    const int max_inlines_per_func = 16;

    for (int bi = 0; bi < caller->block_count && inlined < max_inlines_per_func; bi++) {
        SsaBlock *blk = &caller->blocks[bi];
        int ii = 0;
        while (ii < blk->instr_count && inlined < max_inlines_per_func) {
            SsaInstr *ins = &blk->instrs[ii];
            if (ins->op != IR_CALL || (ins->flags & (IRF_INDIRECT | IRF_SRET)) || !ins->text) {
                ii++;
                continue;
            }
            const SsaFunc *callee = ssa_find_func(p, ins->text, ins->sym_overload_index);
            if (!ssa_is_inlinable_leaf(caller, callee, ins)) {
                ii++;
                continue;
            }

            const SsaBlock *cb = &callee->blocks[0];
            int orig_map_len = p->next_value_id;
            if (orig_map_len <= 0) {
                ii++;
                continue;
            }
            unsigned char *has_map = (unsigned char *)calloc((size_t)orig_map_len, 1);
            SsaValue *val_map = (SsaValue *)calloc((size_t)orig_map_len, sizeof(SsaValue));
            if (!has_map || !val_map) {
                free(has_map);
                free(val_map);
                break;
            }

            /* 映射 callee entry 形参 -> 调用实参 */
            for (int k = 0; k < cb->param_count; k++) {
                int pid = cb->params[k].value_id;
                if (pid >= 0 && pid < orig_map_len) {
                    has_map[pid] = 1;
                    val_map[pid] = ins->args[k];
                }
            }

            int extra_ret = (ins->has_result && cb->term.has_ret_value) ? 1 : 0;
            int emit_n = cb->instr_count + extra_ret;
            int new_count = blk->instr_count - 1 + emit_n;
            SsaInstr *new_arr =
                new_count > 0 ? (SsaInstr *)calloc((size_t)new_count, sizeof(SsaInstr)) : NULL;
            if (new_count > 0 && !new_arr) {
                free(has_map);
                free(val_map);
                break;
            }

            /* 拷贝调用点之前的指令 */
            if (ii > 0)
                memcpy(new_arr, blk->instrs, (size_t)ii * sizeof(SsaInstr));

            int out = ii;
            for (int ci = 0; ci < cb->instr_count; ci++) {
                const SsaInstr *src = &cb->instrs[ci];
                SsaInstr dst = *src;
                dst.line = ins->line;
                dst.args = NULL;
                if (src->op == IR_INTRINSIC || src->op == IR_STORE_ARR ||
                    src->op == IR_ATOMIC_CMPXCHG) {
                    if (src->arg_count > 0 && src->args) {
                        dst.args = (SsaValue *)malloc((size_t)src->arg_count * sizeof(SsaValue));
                        for (int a = 0; a < src->arg_count; a++)
                            dst.args[a] =
                                ssa_remap_value(src->args[a], has_map, val_map, orig_map_len);
                    }
                } else {
                    dst.lhs = ssa_remap_value(src->lhs, has_map, val_map, orig_map_len);
                    if (dst.op == IR_MOVE)
                        dst.text = dst.lhs.name;
                    if (src->has_rhs)
                        dst.rhs = ssa_remap_value(src->rhs, has_map, val_map, orig_map_len);
                }
                if (src->has_result && src->result.id >= 0 && src->result.id < orig_map_len) {
                    SsaValue nv = ssa_value_new(p, src->result.type, ssa_temp_name(p));
                    has_map[src->result.id] = 1;
                    val_map[src->result.id] = nv;
                    dst.result = nv;
                }
                new_arr[out++] = dst;
            }

            if (extra_ret) {
                SsaValue rv = ssa_remap_value(cb->term.ret_value, has_map, val_map, orig_map_len);
                SsaInstr mv;
                memset(&mv, 0, sizeof(mv));
                mv.op = IR_MOVE;
                mv.text = rv.name;
                mv.type = ins->result.type;
                mv.result = ins->result;
                mv.has_result = 1;
                mv.lhs = rv;
                mv.line = ins->line;
                new_arr[out++] = mv;
            }

            /* 拷贝调用点之后的指令 */
            int tail = blk->instr_count - ii - 1;
            if (tail > 0)
                memcpy(&new_arr[out], &blk->instrs[ii + 1], (size_t)tail * sizeof(SsaInstr));

            free(ins->args);
            free(blk->instrs);
            blk->instrs = new_arr;
            blk->instr_count = new_count;

            free(has_map);
            free(val_map);
            inlined++;
            ii += emit_n;
        }
    }
    return inlined;
}

/* ---- ADR-0064 M4d-2 / TC-0277：保守边界检查消除与可观测统计 ---- */

static int ssa_val_same_key(const SsaValue *a, const SsaValue *b) {
    if (a->kind == IRV_IMM && b->kind == IRV_IMM)
        return a->imm == b->imm && a->imm_hi == b->imm_hi;
    return a->kind == b->kind && a->id >= 0 && a->id == b->id;
}

/* 在单函数内追踪 IR_MOVE / 整数 IR_CAST 别名，返回根 SsaValue id（带步数上限防环）。 */
static int ssa_resolve_int_root_id(const SsaFunc *f, SsaValue v) {
    int cur_id = v.id;
    for (int depth = 0; depth < 16 && cur_id >= 0; depth++) {
        int stepped = 0;
        for (int bi = 0; bi < f->block_count && !stepped; bi++) {
            const SsaBlock *blk = &f->blocks[bi];
            for (int ii = 0; ii < blk->instr_count; ii++) {
                const SsaInstr *ins = &blk->instrs[ii];
                if (!ins->has_result || ins->result.id != cur_id)
                    continue;
                if ((ins->op == IR_MOVE || ins->op == IR_CAST) &&
                    !(ins->flags & (IRF_FLOAT | IRF_WIDE128)) && ins->lhs.id >= 0) {
                    cur_id = ins->lhs.id;
                    stepped = 1;
                }
                break;
            }
        }
        if (!stepped)
            break;
    }
    return cur_id;
}

static const SsaInstr *ssa_find_def_instr(const SsaFunc *f, int vid) {
    if (vid < 0)
        return NULL;
    for (int bi = 0; bi < f->block_count; bi++) {
        const SsaBlock *blk = &f->blocks[bi];
        for (int ii = 0; ii < blk->instr_count; ii++) {
            const SsaInstr *ins = &blk->instrs[ii];
            if (ins->has_result && ins->result.id == vid)
                return ins;
        }
    }
    return NULL;
}

/* 规则 3（规范递增计数循环）：判断 body_blk 中的 IR_BOUNDS_CHECK(idx, len) 是否被
 * 单回边计数循环守卫严格证明 0 <= idx < len。宁可漏消，绝不误消。 */
static int ssa_bc_proven_by_counted_loop(const SsaFunc *f, int body_idx, const SsaInstr *bc) {
    const SsaBlock *body = &f->blocks[body_idx];
    int idx_root = ssa_resolve_int_root_id(f, bc->lhs);
    if (idx_root < 0)
        return 0;

    /* 找一个 header 块：其 branch 的 then_block == body->id，且包含 param value_id == idx_root */
    for (int hi = 0; hi < f->block_count; hi++) {
        const SsaBlock *hdr = &f->blocks[hi];
        if (hdr->term.kind != SSA_TERM_BRANCH || hdr->term.then_block != body->id)
            continue;
        int idx_hdr_id = idx_root;
        for (int bk = 0; bk < body->param_count; bk++) {
            if (body->params[bk].value_id == idx_root && bk < hdr->term.then_arg_count &&
                hdr->term.then_args) {
                idx_hdr_id = ssa_resolve_int_root_id(f, hdr->term.then_args[bk]);
                break;
            }
        }
        int param_idx = -1;
        for (int pk = 0; pk < hdr->param_count; pk++) {
            if (hdr->params[pk].value_id == idx_hdr_id) {
                param_idx = pk;
                break;
            }
        }
        if (param_idx < 0)
            continue;

        /* 核对 header 条件：cond 追溯为 (< 或 <=) (i_hdr, bound_val) */
        const SsaInstr *cond_ins = ssa_find_def_instr(f, hdr->term.cond.id);
        while (cond_ins && (cond_ins->op == IR_TOBOOL || cond_ins->op == IR_MOVE))
            cond_ins = ssa_find_def_instr(f, cond_ins->lhs.id);
        if (!cond_ins || cond_ins->op != IR_BINOP || !cond_ins->text || !cond_ins->has_rhs)
            continue;
        if (cond_ins->flags & (IRF_FLOAT | IRF_WIDE128))
            continue;
        int is_lt = (strcmp(cond_ins->text, "<") == 0);
        int is_le = (strcmp(cond_ins->text, "<=") == 0);
        if (!is_lt && !is_le)
            continue;
        if (ssa_resolve_int_root_id(f, cond_ins->lhs) != idx_hdr_id)
            continue;
        SsaValue bound_v = cond_ins->rhs;

        /* 核对上界关系：bound_v vs bc->rhs (len) */
        int upper_ok = 0;
        long long bound_imm = 0;
        int has_bound_imm = (bound_v.kind == IRV_IMM);
        if (has_bound_imm)
            bound_imm = bound_v.imm;
        if (is_lt) {
            if (bound_v.kind == IRV_IMM && bc->rhs.kind == IRV_IMM && bound_v.imm >= 0 &&
                bound_v.imm <= bc->rhs.imm)
                upper_ok = 1;
            else if (bound_v.kind != IRV_IMM && bc->rhs.kind != IRV_IMM &&
                     ssa_resolve_int_root_id(f, bound_v) == ssa_resolve_int_root_id(f, bc->rhs))
                upper_ok = 1;
        } else if (is_le) {
            if (bound_v.kind == IRV_IMM && bc->rhs.kind == IRV_IMM && bound_v.imm >= 0 &&
                bound_v.imm < bc->rhs.imm)
                upper_ok = 1;
        }
        if (!upper_ok)
            continue;

        /* 核对所有到达 header 的边：
         * - 至少 1 个非回边（来自循环外），传非负常量初值 init >= 0；
         * - 恰有 1 个来自 body 的回边，传 idx_root + step（step > 0 且无有符号溢出）。 */
        int entry_edges = 0;
        int back_edges = 0;
        int edges_ok = 1;
        for (int pi = 0; pi < f->block_count && edges_ok; pi++) {
            const SsaBlock *pred = &f->blocks[pi];
            const SsaTerminator *t = &pred->term;
            const SsaValue *eargs[2] = {NULL, NULL};
            int ecounts[2] = {0, 0};
            int en = 0;
            if (t->kind == SSA_TERM_JUMP && t->jump_block == hdr->id) {
                eargs[en] = t->jump_args;
                ecounts[en] = t->jump_arg_count;
                en++;
            } else if (t->kind == SSA_TERM_BRANCH) {
                if (t->then_block == hdr->id) {
                    eargs[en] = t->then_args;
                    ecounts[en] = t->then_arg_count;
                    en++;
                }
                if (t->else_block == hdr->id) {
                    eargs[en] = t->else_args;
                    ecounts[en] = t->else_arg_count;
                    en++;
                }
            }
            for (int e = 0; e < en; e++) {
                if (param_idx >= ecounts[e] || !eargs[e]) {
                    edges_ok = 0;
                    break;
                }
                SsaValue arg = eargs[e][param_idx];
                if (pred->id == body->id) {
                    back_edges++;
                    int arg_root = ssa_resolve_int_root_id(f, arg);
                    const SsaInstr *step_ins = ssa_find_def_instr(f, arg_root);
                    if (!step_ins || step_ins->op != IR_BINOP || !step_ins->text ||
                        strcmp(step_ins->text, "+") != 0 || !step_ins->has_rhs ||
                        (step_ins->flags & (IRF_FLOAT | IRF_WIDE128))) {
                        edges_ok = 0;
                        break;
                    }
                    SsaValue var_side = step_ins->lhs;
                    SsaValue imm_side = step_ins->rhs;
                    if (step_ins->lhs.kind == IRV_IMM && step_ins->rhs.kind != IRV_IMM) {
                        var_side = step_ins->rhs;
                        imm_side = step_ins->lhs;
                    }
                    int var_root = ssa_resolve_int_root_id(f, var_side);
                    if ((var_root != idx_root && var_root != idx_hdr_id) ||
                        imm_side.kind != IRV_IMM || imm_side.imm <= 0) {
                        edges_ok = 0;
                        break;
                    }
                    /* 防止 32 位有符号上溢：有常量上界时要求 bound + step <= INT32_MAX - 1 */
                    if (has_bound_imm) {
                        if (imm_side.imm > 0x7FFFFFFLL || bound_imm > 0x7FFFFFFELL - imm_side.imm) {
                            edges_ok = 0;
                            break;
                        }
                    } else if (imm_side.imm != 1) {
                        edges_ok = 0;
                        break;
                    }
                } else {
                    entry_edges++;
                    if (arg.kind != IRV_IMM || arg.imm < 0) {
                        edges_ok = 0;
                        break;
                    }
                    if (bc->rhs.kind == IRV_IMM && arg.imm >= bc->rhs.imm) {
                        edges_ok = 0;
                        break;
                    }
                }
            }
        }
        if (edges_ok && entry_edges >= 1 && back_edges == 1)
            return 1;
    }
    return 0;
}

static int ssa_elim_bounds_checks_func(SsaFunc *f) {
    int removed = 0;
    for (int bi = 0; bi < f->block_count; bi++) {
        SsaBlock *blk = &f->blocks[bi];
        int w = 0;
        for (int ii = 0; ii < blk->instr_count; ii++) {
            SsaInstr ins = blk->instrs[ii];
            if (ins.op == IR_BOUNDS_CHECK) {
                int elim = 0;
                /* 规则 1：常量证明 0 <= unsigned(lhs) < unsigned(rhs) */
                if (ins.lhs.kind == IRV_IMM && ins.rhs.kind == IRV_IMM) {
                    unsigned long long uv_idx = (unsigned long long)ins.lhs.imm;
                    unsigned long long uv_len = (unsigned long long)ins.rhs.imm;
                    if (uv_idx < uv_len)
                        elim = 1;
                }
                /* 规则 2：同块支配去重（先前已保留相同 (lhs, rhs) 的检查） */
                if (!elim) {
                    for (int prev = 0; prev < w; prev++) {
                        if (blk->instrs[prev].op == IR_BOUNDS_CHECK &&
                            ssa_val_same_key(&blk->instrs[prev].lhs, &ins.lhs) &&
                            ssa_val_same_key(&blk->instrs[prev].rhs, &ins.rhs)) {
                            elim = 1;
                            break;
                        }
                    }
                }
                /* 规则 3：规范递增计数循环证明 */
                if (!elim && ssa_bc_proven_by_counted_loop(f, bi, &ins))
                    elim = 1;
                if (elim) {
                    removed++;
                    continue;
                }
            }
            blk->instrs[w++] = ins;
        }
        blk->instr_count = w;
    }
    return removed;
}

int ssa_func_count_noalias(const SsaFunc *f) {
    if (!f)
        return 0;
    int count = 0;
    for (int bi = 0; bi < f->block_count; bi++) {
        const SsaBlock *blk = &f->blocks[bi];
        for (int pk = 0; pk < blk->param_count; pk++) {
            if (blk->params[pk].is_noalias)
                count++;
        }
        for (int ii = 0; ii < blk->instr_count; ii++) {
            if (blk->instrs[ii].has_result && blk->instrs[ii].result.is_noalias)
                count++;
        }
    }
    return count;
}

int ssa_func_count_bounds_checks(const SsaFunc *f) {
    if (!f)
        return 0;
    int count = 0;
    for (int bi = 0; bi < f->block_count; bi++) {
        const SsaBlock *blk = &f->blocks[bi];
        for (int ii = 0; ii < blk->instr_count; ii++) {
            if (blk->instrs[ii].op == IR_BOUNDS_CHECK)
                count++;
        }
    }
    return count;
}

int ssa_optimize_program(SsaProgram *p) {
    if (!p)
        return 0;
    int total = 0;
    for (int iter = 0; iter < 8; iter++) {
        int changed = 0;
        for (int fi = 0; fi < p->func_count; fi++) {
            SsaFunc *f = &p->funcs[fi];
            if (f->incomplete)
                continue;
            changed += ssa_inline_func_calls(p, f);
            changed += ssa_fold_constants_func(p, f);
            changed += ssa_elim_bounds_checks_func(f);
            changed += ssa_remove_unreachable_blocks_func(f);
            changed += ssa_dce_func(p, f);
            changed += ssa_remove_dead_block_params_func(p, f);
        }
        total += changed;
        if (changed == 0)
            break;
    }
    return total;
}

/* ============================================================
 * 平台无关活跃区间与线性扫描寄存器分配（ADR-0029 / NP-11 S3a / TC-0245）
 * ============================================================ */

static int ssa_interval_cmp(const void *a, const void *b) {
    const SsaLiveInterval *ia = (const SsaLiveInterval *)a;
    const SsaLiveInterval *ib = (const SsaLiveInterval *)b;
    if (ia->start != ib->start)
        return (ia->start < ib->start) ? -1 : 1;
    if (ia->value_id != ib->value_id)
        return (ia->value_id < ib->value_id) ? -1 : 1;
    return 0;
}

static void ssa_li_def(SsaLiveInterval *by_id, unsigned char *present, int max_id, int vid,
                       const char *name, VarType type, int pos) {
    if (vid < 0 || vid >= max_id)
        return;
    if (!present[vid]) {
        present[vid] = 1;
        by_id[vid].value_id = vid;
        by_id[vid].name = name;
        by_id[vid].is_float = (type == TYPE_F32 || type == TYPE_F64);
        by_id[vid].start = pos;
        by_id[vid].end = pos;
        by_id[vid].crosses_call = 0;
        by_id[vid].reg = -1;
        by_id[vid].spill_slot = -1;
    } else if (pos < by_id[vid].start) {
        by_id[vid].start = pos;
    }
}

static void ssa_li_use(SsaLiveInterval *by_id, unsigned char *present, int max_id,
                       const SsaValue *v, int pos) {
    if (!v || v->id < 0 || v->id >= max_id)
        return;
    if (v->kind == IRV_IMM || v->kind == IRV_STR || v->kind == IRV_CSTR || v->kind == IRV_FLOAT ||
        v->kind == IRV_GLOBAL)
        return;
    if (!present[v->id]) {
        ssa_li_def(by_id, present, max_id, v->id, v->name, v->type, pos);
    } else if (pos > by_id[v->id].end) {
        by_id[v->id].end = pos;
    }
}

static void ssa_scan_class(SsaLiveInterval *intervals, int count, int is_float, int budget,
                           int *out_regs_used, int *out_spills) {
    int max_reg_used = 0;
    int spill_next = 0;
    if (budget <= 0) {
        for (int i = 0; i < count; i++) {
            if (intervals[i].is_float != is_float)
                continue;
            intervals[i].reg = -1;
            intervals[i].spill_slot = spill_next++;
        }
        *out_regs_used = 0;
        *out_spills = spill_next;
        return;
    }

    int *active = (int *)malloc((size_t)budget * sizeof(int));
    unsigned char *in_use = (unsigned char *)calloc((size_t)budget, 1);
    int active_n = 0;
    if (!active || !in_use) {
        free(active);
        free(in_use);
        *out_regs_used = 0;
        *out_spills = 0;
        return;
    }

    for (int i = 0; i < count; i++) {
        SsaLiveInterval *cur = &intervals[i];
        if (cur->is_float != is_float)
            continue;

        /* 过期区间回收 */
        int w = 0;
        for (int k = 0; k < active_n; k++) {
            int ai = active[k];
            if (intervals[ai].end < cur->start) {
                int r = intervals[ai].reg;
                if (r >= 0 && r < budget)
                    in_use[r] = 0;
            } else {
                active[w++] = ai;
            }
        }
        active_n = w;

        /* 寻找最小编号空闲槽位 */
        int free_reg = -1;
        for (int r = 0; r < budget; r++) {
            if (!in_use[r]) {
                free_reg = r;
                break;
            }
        }
        if (free_reg >= 0) {
            cur->reg = free_reg;
            cur->spill_slot = -1;
            in_use[free_reg] = 1;
            active[active_n++] = i;
            if (free_reg + 1 > max_reg_used)
                max_reg_used = free_reg + 1;
        } else {
            /* 线性扫描溢出策略：淘汰结束位置最晚的活跃区间 */
            int victim_pos = 0;
            int victim_idx = active[0];
            for (int k = 1; k < active_n; k++) {
                int ai = active[k];
                if (intervals[ai].end > intervals[victim_idx].end ||
                    (intervals[ai].end == intervals[victim_idx].end &&
                     intervals[ai].value_id > intervals[victim_idx].value_id)) {
                    victim_pos = k;
                    victim_idx = ai;
                }
            }
            if (intervals[victim_idx].end > cur->end) {
                int stolen = intervals[victim_idx].reg;
                intervals[victim_idx].reg = -1;
                intervals[victim_idx].spill_slot = spill_next++;
                cur->reg = stolen;
                cur->spill_slot = -1;
                active[victim_pos] = i;
            } else {
                cur->reg = -1;
                cur->spill_slot = spill_next++;
            }
        }
    }

    free(active);
    free(in_use);
    *out_regs_used = max_reg_used;
    *out_spills = spill_next;
}

SsaRegAllocPlan *ssa_linear_scan_func(const SsaFunc *f, int max_value_id, int gp_budget,
                                      int fp_budget) {
    SsaRegAllocPlan *plan = (SsaRegAllocPlan *)calloc(1, sizeof(SsaRegAllocPlan));
    if (!plan || !f)
        return plan;
    plan->func_name = f->name;
    plan->gp_reg_budget = gp_budget;
    plan->fp_reg_budget = fp_budget;
    if (max_value_id <= 0 || f->block_count <= 0)
        return plan;

    SsaLiveInterval *by_id =
        (SsaLiveInterval *)calloc((size_t)max_value_id, sizeof(SsaLiveInterval));
    unsigned char *present = (unsigned char *)calloc((size_t)max_value_id, 1);
    int *blk_start = (int *)calloc((size_t)f->block_count, sizeof(int));
    int *blk_end = (int *)calloc((size_t)f->block_count, sizeof(int));
    int *call_positions = NULL;
    int call_count = 0, call_cap = 0;

    if (!by_id || !present || !blk_start || !blk_end) {
        free(by_id);
        free(present);
        free(blk_start);
        free(blk_end);
        return plan;
    }

    int pos = 0;
    for (int bi = 0; bi < f->block_count; bi++) {
        const SsaBlock *blk = &f->blocks[bi];
        blk_start[bi] = pos;
        for (int k = 0; k < blk->param_count; k++) {
            ssa_li_def(by_id, present, max_value_id, blk->params[k].value_id, blk->params[k].name,
                       blk->params[k].type, pos);
        }
        pos++;
        for (int ii = 0; ii < blk->instr_count; ii++) {
            const SsaInstr *ins = &blk->instrs[ii];
            if (ins->op == IR_CALL || ins->op == IR_INTRINSIC || ins->op == IR_STORE_ARR ||
                ins->op == IR_ATOMIC_CMPXCHG) {
                if (ins->op == IR_CALL && (ins->flags & IRF_SRET))
                    ssa_li_use(by_id, present, max_value_id, &ins->lhs, pos);
                for (int a = 0; a < ins->arg_count; a++)
                    ssa_li_use(by_id, present, max_value_id, &ins->args[a], pos);
            } else {
                ssa_li_use(by_id, present, max_value_id, &ins->lhs, pos);
                if (ins->has_rhs)
                    ssa_li_use(by_id, present, max_value_id, &ins->rhs, pos);
            }
            if (ins->op == IR_CALL) {
                if (call_count >= call_cap) {
                    call_cap = call_cap ? call_cap * 2 : 16;
                    call_positions = (int *)realloc(call_positions, (size_t)call_cap * sizeof(int));
                }
                call_positions[call_count++] = pos;
            }
            if (ins->has_result) {
                ssa_li_def(by_id, present, max_value_id, ins->result.id, ins->result.name,
                           ins->result.type, pos);
            }
            pos++;
        }
        const SsaTerminator *t = &blk->term;
        switch (t->kind) {
        case SSA_TERM_JUMP:
            for (int a = 0; a < t->jump_arg_count; a++)
                ssa_li_use(by_id, present, max_value_id, &t->jump_args[a], pos);
            break;
        case SSA_TERM_BRANCH:
            ssa_li_use(by_id, present, max_value_id, &t->cond, pos);
            for (int a = 0; a < t->then_arg_count; a++)
                ssa_li_use(by_id, present, max_value_id, &t->then_args[a], pos);
            for (int a = 0; a < t->else_arg_count; a++)
                ssa_li_use(by_id, present, max_value_id, &t->else_args[a], pos);
            break;
        case SSA_TERM_RETURN:
            if (t->has_ret_value)
                ssa_li_use(by_id, present, max_value_id, &t->ret_value, pos);
            break;
        case SSA_TERM_ASM:
        case SSA_TERM_UNREACHABLE:
            break;
        }
        blk_end[bi] = pos;
        pos++;
    }

    /* 循环回边保守扩展：回边目标入口活跃的值延伸到回边源块末尾 */
    for (int bi = 0; bi < f->block_count; bi++) {
        const SsaTerminator *t = &f->blocks[bi].term;
        int targets[2] = {-1, -1};
        int tn = 0;
        if (t->kind == SSA_TERM_JUMP) {
            targets[tn++] = ssa_find_block_index(f, t->jump_block);
        } else if (t->kind == SSA_TERM_BRANCH) {
            targets[tn++] = ssa_find_block_index(f, t->then_block);
            targets[tn++] = ssa_find_block_index(f, t->else_block);
        }
        for (int ti_k = 0; ti_k < tn; ti_k++) {
            int ti = targets[ti_k];
            if (ti >= 0 && ti <= bi) {
                int lstart = blk_start[ti];
                int lend = blk_end[bi];
                for (int vid = 0; vid < max_value_id; vid++) {
                    if (present[vid] && by_id[vid].start <= lstart && by_id[vid].end >= lstart &&
                        by_id[vid].end < lend) {
                        by_id[vid].end = lend;
                    }
                }
            }
        }
    }

    /* 压缩有效区间并标记 crosses_call */
    int count = 0;
    for (int vid = 0; vid < max_value_id; vid++) {
        if (present[vid])
            count++;
    }
    if (count > 0) {
        plan->intervals = (SsaLiveInterval *)malloc((size_t)count * sizeof(SsaLiveInterval));
        plan->interval_count = count;
        int w = 0;
        for (int vid = 0; vid < max_value_id; vid++) {
            if (!present[vid])
                continue;
            SsaLiveInterval li = by_id[vid];
            for (int c = 0; c < call_count; c++) {
                if (li.start < call_positions[c] && li.end > call_positions[c]) {
                    li.crosses_call = 1;
                    break;
                }
            }
            plan->intervals[w++] = li;
        }
        qsort(plan->intervals, (size_t)count, sizeof(SsaLiveInterval), ssa_interval_cmp);
        ssa_scan_class(plan->intervals, count, 0, gp_budget, &plan->gp_regs_used,
                       &plan->gp_spill_count);
        ssa_scan_class(plan->intervals, count, 1, fp_budget, &plan->fp_regs_used,
                       &plan->fp_spill_count);
    }

    free(call_positions);
    free(blk_start);
    free(blk_end);
    free(present);
    free(by_id);
    return plan;
}

void ssa_free_regalloc_plan(SsaRegAllocPlan *plan) {
    if (!plan)
        return;
    free(plan->intervals);
    free(plan);
}

void ssa_print_regalloc_program(const SsaProgram *p, int gp_budget, int fp_budget) {
    if (!p)
        return;
    for (int fi = 0; fi < p->func_count; fi++) {
        const SsaFunc *f = &p->funcs[fi];
        SsaRegAllocPlan *plan = ssa_linear_scan_func(f, p->next_value_id, gp_budget, fp_budget);
        printf("func @%s (gp_used=%d/%d gp_spills=%d fp_used=%d/%d fp_spills=%d)\n",
               plan->func_name ? plan->func_name : "?", plan->gp_regs_used, plan->gp_reg_budget,
               plan->gp_spill_count, plan->fp_regs_used, plan->fp_reg_budget, plan->fp_spill_count);
        for (int i = 0; i < plan->interval_count; i++) {
            const SsaLiveInterval *li = &plan->intervals[i];
            printf("  %s [%d..%d] -> ", li->name ? li->name : "?", li->start, li->end);
            if (li->reg >= 0) {
                printf("%s%d", li->is_float ? "fr" : "r", li->reg);
            } else {
                printf("spill%d", li->spill_slot);
            }
            if (li->crosses_call)
                printf(" (crosses_call)");
            printf("\n");
        }
        ssa_free_regalloc_plan(plan);
        printf("\n");
    }
}

/* ============================================================
 * Platform-independent f64 reduction loop vectorization analysis
 * (ADR-0084 S3 / TC-0376) — zero target register names or mnemonics.
 * ============================================================ */

typedef struct {
    int id;
    int is_iv;
    int is_red;
    int is_red_next;
    int is_iv_next;
    SsaVecSrc src;
} VecAlias;

static int vec_find_block_idx(const SsaFunc *f, int block_id) {
    for (int i = 0; i < f->block_count; i++) {
        if (f->blocks[i].id == block_id)
            return i;
    }
    return -1;
}

static VecAlias *vec_find_alias(VecAlias *map, int count, int id) {
    for (int i = count - 1; i >= 0; i--) {
        if (map[i].id == id)
            return &map[i];
    }
    return NULL;
}

static int vec_resolve_src(VecAlias *map, int count, const SsaValue *v, SsaVecSrc *out_src,
                           int *out_is_iv, int *out_is_red) {
    *out_is_iv = 0;
    *out_is_red = 0;
    if (v->kind == IRV_FLOAT) {
        out_src->kind = SSAVEC_SRC_FLOAT;
        out_src->idx = v->lit_index;
        return 1;
    }
    VecAlias *a = vec_find_alias(map, count, v->id);
    if (!a)
        return 0;
    if (a->is_iv) {
        *out_is_iv = 1;
        out_src->kind = SSAVEC_SRC_IV;
        out_src->idx = 0;
        return 1;
    }
    if (a->is_red) {
        *out_is_red = 1;
        out_src->kind = SSAVEC_SRC_NONE;
        out_src->idx = 0;
        return 1;
    }
    if (a->src.kind == SSAVEC_SRC_NONE)
        return 0;
    *out_src = a->src;
    return 1;
}

static void vec_fuse_fma(SsaVecLoop *vl) {
    if (vl->op_count <= 0)
        return;
    int uses[SSA_VEC_MAX_OPS];
    unsigned char dead[SSA_VEC_MAX_OPS];
    memset(uses, 0, sizeof(uses));
    memset(dead, 0, sizeof(dead));

    for (int i = 0; i < vl->op_count; i++) {
        const SsaVecOp *op = &vl->ops[i];
        if (op->a.kind == SSAVEC_SRC_TEMP && op->a.idx >= 0 && op->a.idx < vl->op_count)
            uses[op->a.idx]++;
        if (op->b.kind == SSAVEC_SRC_TEMP && op->b.idx >= 0 && op->b.idx < vl->op_count)
            uses[op->b.idx]++;
        if (op->c.kind == SSAVEC_SRC_TEMP && op->c.idx >= 0 && op->c.idx < vl->op_count)
            uses[op->c.idx]++;
    }
    if (vl->red_term.kind == SSAVEC_SRC_TEMP && vl->red_term.idx >= 0 &&
        vl->red_term.idx < vl->op_count) {
        uses[vl->red_term.idx]++;
    }

    int fused = 0;
    for (int i = 0; i < vl->op_count; i++) {
        SsaVecOp *op = &vl->ops[i];
        if (op->kind != SSAVEC_OP_ADD)
            continue;
        if (op->a.kind == SSAVEC_SRC_TEMP && !dead[op->a.idx] && uses[op->a.idx] == 1 &&
            vl->ops[op->a.idx].kind == SSAVEC_OP_MUL) {
            int m = op->a.idx;
            SsaVecSrc addend = op->b;
            op->kind = SSAVEC_OP_FMA;
            op->a = vl->ops[m].a;
            op->b = vl->ops[m].b;
            op->c = addend;
            dead[m] = 1;
            fused = 1;
        } else if (op->b.kind == SSAVEC_SRC_TEMP && !dead[op->b.idx] && uses[op->b.idx] == 1 &&
                   vl->ops[op->b.idx].kind == SSAVEC_OP_MUL) {
            int m = op->b.idx;
            SsaVecSrc addend = op->a;
            op->kind = SSAVEC_OP_FMA;
            op->a = vl->ops[m].a;
            op->b = vl->ops[m].b;
            op->c = addend;
            dead[m] = 1;
            fused = 1;
        }
    }
    if (!fused)
        return;

    int remap[SSA_VEC_MAX_OPS];
    SsaVecOp compact[SSA_VEC_MAX_OPS];
    int nw = 0;
    for (int i = 0; i < vl->op_count; i++) {
        if (dead[i]) {
            remap[i] = -1;
            continue;
        }
        remap[i] = nw;
        SsaVecOp c = vl->ops[i];
        if (c.a.kind == SSAVEC_SRC_TEMP)
            c.a.idx = remap[c.a.idx];
        if (c.b.kind == SSAVEC_SRC_TEMP)
            c.b.idx = remap[c.b.idx];
        if (c.c.kind == SSAVEC_SRC_TEMP)
            c.c.idx = remap[c.c.idx];
        compact[nw++] = c;
    }
    for (int i = 0; i < nw; i++)
        vl->ops[i] = compact[i];
    vl->op_count = nw;
    if (vl->red_term.kind == SSAVEC_SRC_TEMP)
        vl->red_term.idx = remap[vl->red_term.idx];
    vl->uses_fma = 1;
}

int ssa_analyze_f64_vec_loop(const SsaFunc *f, int enable_fma, SsaVecLoop *out) {
    if (!f || !out || f->incomplete || f->block_count < 3)
        return 0;
    memset(out, 0, sizeof(*out));

    /* Find a single-block counted loop: preheader -> hdr -> body -> hdr, hdr -> exit. */
    for (int hi = 1; hi < f->block_count; hi++) {
        const SsaBlock *hdr = &f->blocks[hi];
        if (hdr->term.kind != SSA_TERM_BRANCH || hdr->param_count < 2)
            continue;
        int bi = vec_find_block_idx(f, hdr->term.then_block);
        if (bi < 0 || bi == hi)
            continue;
        const SsaBlock *body = &f->blocks[bi];
        if (body->term.kind != SSA_TERM_JUMP || body->term.jump_block != hdr->id)
            continue;
        if (hdr->term.then_arg_count != hdr->param_count ||
            body->term.jump_arg_count != hdr->param_count)
            continue;
        if (body->param_count != hdr->param_count)
            continue;

        /* Find unique preheader block jumping to hdr->id (other than body). */
        int pre_idx = -1;
        int bad_pred = 0;
        for (int pi = 0; pi < f->block_count; pi++) {
            if (pi == bi)
                continue;
            const SsaBlock *pb = &f->blocks[pi];
            if (pb->term.kind == SSA_TERM_JUMP && pb->term.jump_block == hdr->id) {
                if (pre_idx >= 0) {
                    bad_pred = 1;
                    break;
                }
                pre_idx = pi;
            } else if (pb->term.kind == SSA_TERM_BRANCH &&
                       (pb->term.then_block == hdr->id || pb->term.else_block == hdr->id)) {
                bad_pred = 1;
                break;
            }
        }
        if (bad_pred || pre_idx < 0)
            continue;
        const SsaBlock *pre = &f->blocks[pre_idx];
        if (pre->term.jump_arg_count != hdr->param_count)
            continue;

        /* Header must have a single `i < bound` comparison driving the branch. */
        int cond_id = hdr->term.cond.id;
        const SsaInstr *cmp = NULL;
        if (hdr->instr_count != 1)
            continue;
        cmp = &hdr->instrs[0];
        if (cmp->op != IR_BINOP || !cmp->has_result || cmp->result.id != cond_id || !cmp->text ||
            !cmp->has_rhs || (cmp->flags & IRF_FLOAT))
            continue;

        int iv_param = -1;
        SsaValue bound;
        memset(&bound, 0, sizeof(bound));
        if (strcmp(cmp->text, "<") == 0 && cmp->lhs.type == TYPE_I64 && cmp->rhs.type == TYPE_I64) {
            for (int p = 0; p < hdr->param_count; p++) {
                if (hdr->params[p].value_id == cmp->lhs.id) {
                    iv_param = p;
                    bound = cmp->rhs;
                    break;
                }
            }
        } else if (strcmp(cmp->text, ">") == 0 && cmp->lhs.type == TYPE_I64 &&
                   cmp->rhs.type == TYPE_I64) {
            for (int p = 0; p < hdr->param_count; p++) {
                if (hdr->params[p].value_id == cmp->rhs.id) {
                    iv_param = p;
                    bound = cmp->lhs;
                    break;
                }
            }
        }
        if (iv_param < 0)
            continue;
        if (bound.kind != IRV_IMM) {
            int bound_is_param = 0;
            for (int p = 0; p < hdr->param_count; p++) {
                if (hdr->params[p].value_id == bound.id && p != iv_param) {
                    bound_is_param = 1;
                    break;
                }
            }
            if (!bound_is_param)
                continue;
        }

        /* Header must pass every param straight through to body in the same slot. */
        int pass_ok = 1;
        for (int p = 0; p < hdr->param_count; p++) {
            if (hdr->term.then_args[p].id != hdr->params[p].value_id) {
                pass_ok = 0;
                break;
            }
        }
        if (!pass_ok)
            continue;

        /* Identify the single f64 reduction param and invariant f64 params. */
        int red_param = -1;
        int inv_count = 0;
        int inv_value_ids[SSA_VEC_MAX_INV];
        VecAlias aliases[256];
        int alias_count = 0;
        int bad_param = 0;

        for (int p = 0; p < hdr->param_count; p++) {
            if (p == iv_param) {
                aliases[alias_count].id = body->params[p].value_id;
                aliases[alias_count].is_iv = 1;
                aliases[alias_count].is_red = 0;
                aliases[alias_count].is_red_next = 0;
                aliases[alias_count].is_iv_next = 0;
                aliases[alias_count].src.kind = SSAVEC_SRC_IV;
                aliases[alias_count].src.idx = 0;
                alias_count++;
                continue;
            }
            int is_backedge_same = (body->term.jump_args[p].id == body->params[p].value_id);
            VarType pt = type_strip_const(hdr->params[p].type);
            if (is_backedge_same) {
                if (pt == TYPE_F64 && inv_count < SSA_VEC_MAX_INV) {
                    int idx = inv_count++;
                    inv_value_ids[idx] = hdr->params[p].value_id;
                    aliases[alias_count].id = body->params[p].value_id;
                    aliases[alias_count].is_iv = 0;
                    aliases[alias_count].is_red = 0;
                    aliases[alias_count].is_red_next = 0;
                    aliases[alias_count].is_iv_next = 0;
                    aliases[alias_count].src.kind = SSAVEC_SRC_INV;
                    aliases[alias_count].src.idx = idx;
                    alias_count++;
                }
                continue;
            }
            if (pt == TYPE_F64 && red_param < 0) {
                red_param = p;
                aliases[alias_count].id = body->params[p].value_id;
                aliases[alias_count].is_iv = 0;
                aliases[alias_count].is_red = 1;
                aliases[alias_count].is_red_next = 0;
                aliases[alias_count].is_iv_next = 0;
                aliases[alias_count].src.kind = SSAVEC_SRC_NONE;
                aliases[alias_count].src.idx = 0;
                alias_count++;
            } else {
                bad_param = 1;
                break;
            }
        }
        if (bad_param || red_param < 0)
            continue;

        /* Walk body instructions to build pure f64 vector DAG. */
        SsaVecLoop cand;
        memset(&cand, 0, sizeof(cand));
        cand.valid = 1;
        cand.preheader_idx = pre_idx;
        cand.hdr_idx = hi;
        cand.body_idx = bi;
        cand.hdr_id = hdr->id;
        cand.body_id = body->id;
        cand.exit_id = hdr->term.else_block;
        cand.iv_value_id = hdr->params[iv_param].value_id;
        cand.red_value_id = hdr->params[red_param].value_id;
        cand.bound = bound;
        cand.inv_count = inv_count;
        memcpy(cand.inv_value_ids, inv_value_ids, sizeof(inv_value_ids));

        int iv_cast_op = -1;
        int red_update_id = -1;
        int iv_update_id = -1;
        int body_ok = 1;

        for (int k = 0; k < body->instr_count && body_ok; k++) {
            const SsaInstr *in = &body->instrs[k];
            if (!in->has_result || alias_count >= 250) {
                body_ok = 0;
                break;
            }
            VarType rt = type_strip_const(in->type);
            if (in->op == IR_MOVE || in->op == IR_LOAD) {
                VecAlias *src = vec_find_alias(aliases, alias_count, in->lhs.id);
                if (!src) {
                    body_ok = 0;
                    break;
                }
                VecAlias na = *src;
                na.id = in->result.id;
                aliases[alias_count++] = na;
            } else if (in->op == IR_CAST) {
                VarType lt = type_strip_const(in->lhs.type);
                if (rt == lt) {
                    VecAlias *src = vec_find_alias(aliases, alias_count, in->lhs.id);
                    if (!src) {
                        body_ok = 0;
                        break;
                    }
                    VecAlias na = *src;
                    na.id = in->result.id;
                    aliases[alias_count++] = na;
                } else if (lt == TYPE_I64 && rt == TYPE_F64) {
                    VecAlias *src = vec_find_alias(aliases, alias_count, in->lhs.id);
                    if (!src || !src->is_iv) {
                        body_ok = 0;
                        break;
                    }
                    if (iv_cast_op < 0) {
                        if (cand.op_count >= SSA_VEC_MAX_OPS) {
                            body_ok = 0;
                            break;
                        }
                        iv_cast_op = cand.op_count++;
                        cand.ops[iv_cast_op].kind = SSAVEC_OP_CAST_IV;
                        cand.ops[iv_cast_op].a.kind = SSAVEC_SRC_IV;
                        cand.ops[iv_cast_op].a.idx = 0;
                    }
                    VecAlias na;
                    memset(&na, 0, sizeof(na));
                    na.id = in->result.id;
                    na.src.kind = SSAVEC_SRC_TEMP;
                    na.src.idx = iv_cast_op;
                    aliases[alias_count++] = na;
                } else {
                    body_ok = 0;
                }
            } else if (in->op == IR_UNOP && rt == TYPE_F64 && in->text &&
                       strcmp(in->text, "-") == 0) {
                SsaVecSrc a;
                int a_iv = 0, a_red = 0;
                if (!vec_resolve_src(aliases, alias_count, &in->lhs, &a, &a_iv, &a_red) || a_iv ||
                    a_red || cand.op_count >= SSA_VEC_MAX_OPS) {
                    body_ok = 0;
                    break;
                }
                int opi = cand.op_count++;
                cand.ops[opi].kind = SSAVEC_OP_NEG;
                cand.ops[opi].a = a;
                VecAlias na;
                memset(&na, 0, sizeof(na));
                na.id = in->result.id;
                na.src.kind = SSAVEC_SRC_TEMP;
                na.src.idx = opi;
                aliases[alias_count++] = na;
            } else if (in->op == IR_BINOP && in->has_rhs && in->text && rt == TYPE_I64 &&
                       strcmp(in->text, "+") == 0) {
                VecAlias *la = vec_find_alias(aliases, alias_count, in->lhs.id);
                VecAlias *ra = vec_find_alias(aliases, alias_count, in->rhs.id);
                int ok_step = 0;
                if (la && la->is_iv && in->rhs.kind == IRV_IMM && in->rhs.imm == 1)
                    ok_step = 1;
                else if (ra && ra->is_iv && in->lhs.kind == IRV_IMM && in->lhs.imm == 1)
                    ok_step = 1;
                if (!ok_step || iv_update_id >= 0) {
                    body_ok = 0;
                    break;
                }
                iv_update_id = in->result.id;
                VecAlias na;
                memset(&na, 0, sizeof(na));
                na.id = in->result.id;
                na.is_iv_next = 1;
                aliases[alias_count++] = na;
            } else if (in->op == IR_BINOP && in->has_rhs && in->text && rt == TYPE_F64) {
                SsaVecSrc a, b;
                int a_iv = 0, a_red = 0, b_iv = 0, b_red = 0;
                if (!vec_resolve_src(aliases, alias_count, &in->lhs, &a, &a_iv, &a_red) ||
                    !vec_resolve_src(aliases, alias_count, &in->rhs, &b, &b_iv, &b_red) || a_iv ||
                    b_iv) {
                    body_ok = 0;
                    break;
                }
                if (a_red || b_red) {
                    if ((a_red && b_red) || strcmp(in->text, "+") != 0 || red_update_id >= 0) {
                        body_ok = 0;
                        break;
                    }
                    cand.red_term = a_red ? b : a;
                    red_update_id = in->result.id;
                    VecAlias na;
                    memset(&na, 0, sizeof(na));
                    na.id = in->result.id;
                    na.is_red_next = 1;
                    aliases[alias_count++] = na;
                    continue;
                }
                SsaVecOpKind kind;
                if (strcmp(in->text, "+") == 0)
                    kind = SSAVEC_OP_ADD;
                else if (strcmp(in->text, "-") == 0)
                    kind = SSAVEC_OP_SUB;
                else if (strcmp(in->text, "*") == 0)
                    kind = SSAVEC_OP_MUL;
                else if (strcmp(in->text, "/") == 0)
                    kind = SSAVEC_OP_DIV;
                else {
                    body_ok = 0;
                    break;
                }
                if (cand.op_count >= SSA_VEC_MAX_OPS) {
                    body_ok = 0;
                    break;
                }
                int opi = cand.op_count++;
                cand.ops[opi].kind = kind;
                cand.ops[opi].a = a;
                cand.ops[opi].b = b;
                VecAlias na;
                memset(&na, 0, sizeof(na));
                na.id = in->result.id;
                na.src.kind = SSAVEC_SRC_TEMP;
                na.src.idx = opi;
                aliases[alias_count++] = na;
            } else {
                body_ok = 0;
            }
        }

        if (!body_ok || iv_update_id < 0 || red_update_id < 0 ||
            cand.red_term.kind == SSAVEC_SRC_NONE)
            continue;

        VecAlias *iv_back = vec_find_alias(aliases, alias_count, body->term.jump_args[iv_param].id);
        VecAlias *red_back =
            vec_find_alias(aliases, alias_count, body->term.jump_args[red_param].id);
        if (!iv_back || !iv_back->is_iv_next || !red_back || !red_back->is_red_next)
            continue;

        if (enable_fma)
            vec_fuse_fma(&cand);

        *out = cand;
        return 1;
    }
    return 0;
}
