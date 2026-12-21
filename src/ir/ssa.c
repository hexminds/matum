#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
            for (int i = 0; i < blk->instr_count; i++)
                free(blk->instrs[i].args);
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
    v.id = p->next_value_id++;
    v.type = type;
    v.name = ssa_intern(p, name);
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

SsaValue ssa_block_add_param(SsaProgram *p, SsaBlock *blk,
                             const char *name, VarType type) {
    const char *n = ssa_intern(p, name);
    blk->params = realloc(blk->params,
                          (size_t)(blk->param_count + 1) * sizeof(SsaBlockArg));
    blk->params[blk->param_count].name = n;
    blk->params[blk->param_count].type = type;
    blk->param_count++;
    SsaValue v;
    v.id = p->next_value_id++;
    v.type = type;
    v.name = n;
    return v;
}

void ssa_block_add_instr(SsaBlock *blk, IrOp op, const char *text, VarType type,
                         SsaValue result, int has_result, SsaValue lhs,
                         SsaValue rhs, int has_rhs, long long imm, int flags) {
    blk->instrs = realloc(blk->instrs,
                          (size_t)(blk->instr_count + 1) * sizeof(SsaInstr));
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
}

void ssa_block_add_call(SsaBlock *blk, const char *callee, VarType ret_type,
                        SsaValue result, int has_result,
                        const SsaValue *args, int arg_count) {
    blk->instrs = realloc(blk->instrs,
                          (size_t)(blk->instr_count + 1) * sizeof(SsaInstr));
    SsaInstr *ins = &blk->instrs[blk->instr_count++];
    memset(ins, 0, sizeof(*ins));
    ins->op = IR_CALL;
    ins->text = callee;
    ins->type = ret_type;
    ins->result = result;
    ins->has_result = has_result;
    ins->arg_count = arg_count;
    if (arg_count > 0) {
        ins->args = malloc((size_t)arg_count * sizeof(SsaValue));
        memcpy(ins->args, args, (size_t)arg_count * sizeof(SsaValue));
    }
}

void ssa_block_add_instr_args(SsaBlock *blk, IrOp op, const char *text, VarType type,
                              SsaValue result, int has_result,
                              const SsaValue *args, int arg_count) {
    blk->instrs = realloc(blk->instrs,
                          (size_t)(blk->instr_count + 1) * sizeof(SsaInstr));
    SsaInstr *ins = &blk->instrs[blk->instr_count++];
    memset(ins, 0, sizeof(*ins));
    ins->op = op;
    ins->text = text;
    ins->type = type;
    ins->result = result;
    ins->has_result = has_result;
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

void ssa_term_branch(SsaBlock *blk, SsaValue cond,
                     int then_block, const SsaValue *then_args, int then_arg_count,
                     int else_block, const SsaValue *else_args, int else_arg_count) {
    blk->term.kind = SSA_TERM_BRANCH;
    blk->term.cond = cond;
    blk->term.then_block = then_block;
    blk->term.else_block = else_block;
    blk->term.then_args = NULL;
    blk->term.then_arg_count = then_arg_count;
    if (then_arg_count > 0) {
        blk->term.then_args = malloc((size_t)then_arg_count * sizeof(SsaValue));
        memcpy(blk->term.then_args, then_args,
               (size_t)then_arg_count * sizeof(SsaValue));
    }
    blk->term.else_args = NULL;
    blk->term.else_arg_count = else_arg_count;
    if (else_arg_count > 0) {
        blk->term.else_args = malloc((size_t)else_arg_count * sizeof(SsaValue));
        memcpy(blk->term.else_args, else_args,
               (size_t)else_arg_count * sizeof(SsaValue));
    }
}

void ssa_term_return(SsaBlock *blk, SsaValue value, int has_value) {
    blk->term.kind = SSA_TERM_RETURN;
    blk->term.ret_value = value;
    blk->term.has_ret_value = has_value;
}

static void ssa_print_value(const SsaValue *v) {
    printf("%s", v->name ? v->name : "?");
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
                printf("%s: %s", entry->params[k].name,
                       var_type_name(entry->params[k].type));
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
                    printf("%s: %s", blk->params[k].name,
                           var_type_name(blk->params[k].type));
                }
                printf(")");
            }
            printf(":\n");

            for (int i = 0; i < blk->instr_count; i++) {
                const SsaInstr *ins = &blk->instrs[i];
                const char *prefix =
                    ((ins->op == IR_BINOP || ins->op == IR_UNOP) &&
                     (ins->flags & IRF_FLOAT)) ? "f" : "";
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
                } else if (ins->op == IR_DELETE) {
                    printf("delete ");
                    ssa_print_value(&ins->lhs);
                } else if (ins->op == IR_ATOMIC_CMPXCHG) {
                    if (ins->has_result) {
                        ssa_print_value(&ins->result);
                        printf(" = ");
                    }
                    printf("atomic_compare_exchange ");
                    ssa_print_value_list(ins->args, ins->arg_count);
                } else {
                    const char *suffix = "";
                    if (ins->flags & IRF_VOLATILE)
                        suffix = ".volatile";
                    else if (ins->flags & IRF_ATOMIC)
                        suffix = ".atomic";
                    if (ins->has_result) {
                        ssa_print_value(&ins->result);
                        printf(" = %s%s%s", prefix, ins->text ? ins->text : "?",
                               suffix);
                    } else {
                        printf("%s%s%s", prefix, ins->text ? ins->text : "?",
                               suffix);
                    }
                    if (ins->has_rhs) {
                        printf(" ");
                        ssa_print_value(&ins->lhs);
                        printf(", ");
                        ssa_print_value(&ins->rhs);
                    } else if (ins->op == IR_UNOP || ins->op == IR_CAST ||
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
