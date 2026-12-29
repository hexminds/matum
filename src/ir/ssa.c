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

SsaValue ssa_value_float(SsaProgram *p, VarType type, int lit_index, const char *name) {
    SsaValue v = ssa_value_new(p, type, name);
    v.kind = IRV_FLOAT;
    v.lit_index = lit_index;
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
    blk->params = realloc(blk->params, (size_t)(blk->param_count + 1) * sizeof(SsaBlockArg));
    blk->params[blk->param_count].name = n;
    blk->params[blk->param_count].type = type;
    blk->param_count++;
    SsaValue v;
    memset(&v, 0, sizeof(v));
    v.id = p->next_value_id++;
    v.type = type;
    v.name = n;
    v.kind = IRV_TEMP;
    return v;
}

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

static void ssa_print_value(const SsaValue *v) { printf("%s", v->name ? v->name : "?"); }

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
                printf("%s: %s", entry->params[k].name, var_type_name(entry->params[k].type));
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
                    printf("%s: %s", blk->params[k].name, var_type_name(blk->params[k].type));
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
                        printf(" = %s%s%s", prefix, ins->text ? ins->text : "?", suffix);
                    } else {
                        printf("%s%s%s", prefix, ins->text ? ins->text : "?", suffix);
                    }
                    if (ins->has_rhs) {
                        printf(" ");
                        ssa_print_value(&ins->lhs);
                        printf(", ");
                        ssa_print_value(&ins->rhs);
                    } else if (ins->op == IR_UNOP || ins->op == IR_CAST || ins->op == IR_LOAD_IND ||
                               ins->op == IR_LEA) {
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

int ssa_validate_program(const SsaProgram *p, const char *src_path) {
    const char *path = (src_path && src_path[0]) ? src_path : "<input>";
    if (!p)
        return 0;

    int errs = 0;
    for (int fi = 0; fi < p->func_count; fi++) {
        const SsaFunc *f = &p->funcs[fi];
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

static void ssa_lower_emit_label(IrFunc *irf, const char *label_name) {
    IrInstr *in = ir_emit(irf, IR_LABEL);
    in->text = label_name ? safe_strdup(label_name) : NULL;
}

static void ssa_lower_emit_jmp(IrFunc *irf, const char *label_name) {
    IrInstr *in = ir_emit(irf, IR_JMP);
    in->text = label_name ? safe_strdup(label_name) : NULL;
}

static void ssa_lower_emit_edge_moves(IrFunc *irf, const SsaBlock *target, const SsaValue *args,
                                      int arg_count) {
    if (!target || arg_count <= 0)
        return;
    int n = arg_count < target->param_count ? arg_count : target->param_count;
    /* 并行赋值保护：先全部快照到新临时变量，再依次写入目标块参数 */
    IrOperand *snaps = (IrOperand *)malloc((size_t)n * sizeof(IrOperand));
    for (int i = 0; i < n; i++) {
        snaps[i] = ir_new_temp(irf, target->params[i].type);
        IrInstr *mv = ir_emit(irf, IR_MOVE);
        mv->dst = snaps[i];
        mv->a = ssa_val_to_ir(args[i]);
        mv->type = target->params[i].type;
    }
    for (int i = 0; i < n; i++) {
        IrInstr *mv = ir_emit(irf, IR_MOVE);
        mv->dst = ir_temp_op(target->params[i].name, target->params[i].type);
        mv->a = snaps[i];
        mv->type = target->params[i].type;
    }
    free(snaps);
}

IrProgram *ssa_lower_to_ir(const SsaProgram *p) {
    IrProgram *ir = (IrProgram *)calloc(1, sizeof(IrProgram));
    if (!ir || !p)
        return ir;

    for (int fi = 0; fi < p->func_count; fi++) {
        const SsaFunc *sf = &p->funcs[fi];
        IrFunc *irf = ir_new_func(ir);
        irf->name = sf->name ? safe_strdup(sf->name) : safe_strdup("?");
        irf->ret_type = sf->ret_type;
        irf->is_void = (sf->ret_type == TYPE_VOID);
        irf->from_input = 1;

        /* entry 块参数映射为函数形参 */
        if (sf->block_count > 0 && sf->blocks[0].param_count > 0) {
            const SsaBlock *entry = &sf->blocks[0];
            irf->param_count = entry->param_count;
            irf->params = (IrParam *)calloc((size_t)entry->param_count, sizeof(IrParam));
            for (int k = 0; k < entry->param_count; k++) {
                irf->params[k].name =
                    entry->params[k].name ? safe_strdup(entry->params[k].name) : safe_strdup("?");
                irf->params[k].type = entry->params[k].type;
            }
        }

        for (int bi = 0; bi < sf->block_count; bi++) {
            const SsaBlock *blk = &sf->blocks[bi];
            char blk_lbl[128];
            snprintf(blk_lbl, sizeof(blk_lbl), ".ssa_%s_b%d", sf->name ? sf->name : "fn", blk->id);
            ssa_lower_emit_label(irf, blk_lbl);

            for (int ii = 0; ii < blk->instr_count; ii++) {
                const SsaInstr *si = &blk->instrs[ii];
                IrInstr *in = ir_emit(irf, si->op);
                in->text = si->text ? safe_strdup(si->text) : NULL;
                in->type = si->type;
                in->imm = si->imm;
                in->flags = si->flags;
                in->line = si->line;
                if (si->has_result)
                    in->dst = ssa_val_to_ir(si->result);
                if (si->op == IR_CALL || si->op == IR_INTRINSIC || si->op == IR_STORE_ARR ||
                    si->op == IR_ATOMIC_CMPXCHG) {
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
                } else {
                    in->a = ssa_val_to_ir(si->lhs);
                    if (si->has_rhs)
                        in->b = ssa_val_to_ir(si->rhs);
                }
            }

            const SsaTerminator *t = &blk->term;
            switch (t->kind) {
            case SSA_TERM_JUMP: {
                const SsaBlock *dst = ssa_find_block(sf, t->jump_block);
                char dst_lbl[128];
                snprintf(dst_lbl, sizeof(dst_lbl), ".ssa_%s_b%d", sf->name ? sf->name : "fn",
                         t->jump_block);
                ssa_lower_emit_edge_moves(irf, dst, t->jump_args, t->jump_arg_count);
                ssa_lower_emit_jmp(irf, dst_lbl);
                break;
            }
            case SSA_TERM_BRANCH: {
                const SsaBlock *then_b = ssa_find_block(sf, t->then_block);
                const SsaBlock *else_b = ssa_find_block(sf, t->else_block);
                char then_lbl[128], else_lbl[128];
                snprintf(then_lbl, sizeof(then_lbl), ".ssa_%s_b%d", sf->name ? sf->name : "fn",
                         t->then_block);
                snprintf(else_lbl, sizeof(else_lbl), ".ssa_%s_b%d", sf->name ? sf->name : "fn",
                         t->else_block);
                if (t->then_arg_count == 0 && t->else_arg_count == 0) {
                    IrInstr *jz = ir_emit(irf, IR_JZ);
                    jz->a = ssa_val_to_ir(t->cond);
                    jz->text = safe_strdup(else_lbl);
                    ssa_lower_emit_jmp(irf, then_lbl);
                } else {
                    char else_edge[160];
                    snprintf(else_edge, sizeof(else_edge), ".ssa_%s_e%d_%d",
                             sf->name ? sf->name : "fn", blk->id, t->else_block);
                    IrInstr *jz = ir_emit(irf, IR_JZ);
                    jz->a = ssa_val_to_ir(t->cond);
                    jz->text = safe_strdup(else_edge);
                    ssa_lower_emit_edge_moves(irf, then_b, t->then_args, t->then_arg_count);
                    ssa_lower_emit_jmp(irf, then_lbl);
                    ssa_lower_emit_label(irf, else_edge);
                    ssa_lower_emit_edge_moves(irf, else_b, t->else_args, t->else_arg_count);
                    ssa_lower_emit_jmp(irf, else_lbl);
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
    }
    return ir;
}
