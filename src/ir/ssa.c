#include <stdio.h>
#include <stdlib.h>

#include "ssa.h"

/* ============================================================
 * 块参数 SSA 中间表示（ADR-0029，C1 第一切片）
 *
 * 本切片只落地「数据结构 + 打印 + 结构化探针」。探针构造一个受控的
 * if/else 形态（entry 块带函数参数、then/else 块带块参数、BRANCH 两侧
 * 显式传实参、merge 块带块参数并 return），作为 --ssa 观察器的可观察锚点。
 * irgen 直出 SSA（决策 2）与真实 lower（决策 3）属后续切片。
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
            free(blk->instrs);
            free(blk->term.then_args);
            free(blk->term.else_args);
            free(blk->term.jump_args);
        }
        free(f->blocks);
    }
    free(p->funcs);
    free(p);
}

/* 分配一个 SSA 值引用（唯一编号 + 类型 + 展示名） */
static SsaValue ssa_val(SsaProgram *p, VarType type, const char *name) {
    SsaValue v;
    v.id = p->next_value_id++;
    v.type = type;
    v.name = name;
    return v;
}

/* 构造一个带块参数的块，填充参数值到 values 输出数组 */
static void ssa_make_block(SsaBlock *blk, int id, const char *const *names,
                           const VarType *types, int param_count, SsaProgram *p,
                           SsaValue *out_values) {
    blk->id = id;
    blk->param_count = param_count;
    blk->params = NULL;
    blk->instrs = NULL;
    blk->instr_count = 0;
    blk->term.kind = SSA_TERM_UNREACHABLE;
    blk->term.cond = (SsaValue){0};
    blk->term.then_block = -1;
    blk->term.else_block = -1;
    blk->term.jump_block = -1;
    blk->term.has_ret_value = 0;

    if (param_count > 0) {
        blk->params = calloc((size_t)param_count, sizeof(SsaBlockArg));
        for (int i = 0; i < param_count; i++) {
            blk->params[i].name = names[i];
            blk->params[i].type = types[i];
            out_values[i] = ssa_val(p, types[i], names[i]);
        }
    }
}

/* 向块追加一条 SSA 指令 */
static void ssa_add_instr(SsaBlock *blk, IrOp op, const char *text, VarType type,
                          SsaValue result, int has_result, SsaValue lhs,
                          SsaValue rhs, int has_rhs) {
    blk->instrs = realloc(blk->instrs,
                          (size_t)(blk->instr_count + 1) * sizeof(SsaInstr));
    SsaInstr *ins = &blk->instrs[blk->instr_count++];
    ins->op = op;
    ins->text = text;
    ins->type = type;
    ins->result = result;
    ins->has_result = has_result;
    ins->lhs = lhs;
    ins->rhs = rhs;
    ins->has_rhs = has_rhs;
    ins->imm = 0;
    ins->line = 0;
}

SsaProgram *ssa_probe_structured(void) {
    SsaProgram *p = ssa_new_program();
    if (!p)
        return NULL;

    p->func_count = 1;
    p->funcs = calloc(1, sizeof(SsaFunc));
    SsaFunc *f = &p->funcs[0];
    f->name = "probe";
    f->ret_type = TYPE_I32;

    f->block_count = 4;
    f->blocks = calloc(4, sizeof(SsaBlock));
    SsaBlock *b0 = &f->blocks[0];  /* entry：接收函数参数，计算条件，br */
    SsaBlock *b1 = &f->blocks[1];  /* then：块参数 + add，jump merge */
    SsaBlock *b2 = &f->blocks[2];  /* else：块参数 + sub，jump merge */
    SsaBlock *b3 = &f->blocks[3];  /* merge：块参数 + ret */

    /* entry 块参数即函数参数 */
    {
        const char *names[2] = {"x", "y"};
        VarType types[2] = {TYPE_I32, TYPE_I32};
        SsaValue vals[2];
        ssa_make_block(b0, 0, names, types, 2, p, vals);
        SsaValue x = vals[0];
        SsaValue y = vals[1];

        SsaValue cond = ssa_val(p, TYPE_BOOL, "%t0");
        ssa_add_instr(b0, IR_BINOP, "cmp", TYPE_BOOL, cond, 1, x, y, 1);

        b0->term.kind = SSA_TERM_BRANCH;
        b0->term.cond = cond;
        b0->term.then_block = 1;
        b0->term.else_block = 2;
        b0->term.then_args = malloc(2 * sizeof(SsaValue));
        b0->term.then_args[0] = x;
        b0->term.then_args[1] = y;
        b0->term.then_arg_count = 2;
        b0->term.else_args = malloc(2 * sizeof(SsaValue));
        b0->term.else_args[0] = x;
        b0->term.else_args[1] = y;
        b0->term.else_arg_count = 2;
    }

    /* then 块 */
    {
        const char *names[2] = {"%arg0", "%arg1"};
        VarType types[2] = {TYPE_I32, TYPE_I32};
        SsaValue vals[2];
        ssa_make_block(b1, 1, names, types, 2, p, vals);

        SsaValue r = ssa_val(p, TYPE_I32, "%r0");
        ssa_add_instr(b1, IR_BINOP, "add", TYPE_I32, r, 1, vals[0], vals[1], 1);

        b1->term.kind = SSA_TERM_JUMP;
        b1->term.jump_block = 3;
        b1->term.jump_args = malloc(sizeof(SsaValue));
        b1->term.jump_args[0] = r;
        b1->term.jump_arg_count = 1;
    }

    /* else 块 */
    {
        const char *names[2] = {"%arg0", "%arg1"};
        VarType types[2] = {TYPE_I32, TYPE_I32};
        SsaValue vals[2];
        ssa_make_block(b2, 2, names, types, 2, p, vals);

        SsaValue r = ssa_val(p, TYPE_I32, "%r0");
        ssa_add_instr(b2, IR_BINOP, "sub", TYPE_I32, r, 1, vals[0], vals[1], 1);

        b2->term.kind = SSA_TERM_JUMP;
        b2->term.jump_block = 3;
        b2->term.jump_args = malloc(sizeof(SsaValue));
        b2->term.jump_args[0] = r;
        b2->term.jump_arg_count = 1;
    }

    /* merge 块 */
    {
        const char *names[1] = {"%arg0"};
        VarType types[1] = {TYPE_I32};
        SsaValue vals[1];
        ssa_make_block(b3, 3, names, types, 1, p, vals);

        b3->term.kind = SSA_TERM_RETURN;
        b3->term.ret_value = vals[0];
        b3->term.has_ret_value = 1;
    }

    return p;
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
                printf("    ");
                if (ins->has_result) {
                    ssa_print_value(&ins->result);
                    printf(" = %s", ins->text ? ins->text : "?");
                } else {
                    printf("%s", ins->text ? ins->text : "?");
                }
                if (ins->has_rhs) {
                    printf(" ");
                    ssa_print_value(&ins->lhs);
                    printf(", ");
                    ssa_print_value(&ins->rhs);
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
