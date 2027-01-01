/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils.h"
#include "ir.h"

/* ---- 操作数构造 ---- */

IrOperand ir_none(void) {
    IrOperand op;
    memset(&op, 0, sizeof(op));
    op.kind = IRV_NONE;
    op.type = TYPE_VOID;
    return op;
}

IrOperand ir_imm(long long value, VarType type) {
    IrOperand op = ir_none();
    op.kind = IRV_IMM;
    op.type = type;
    op.imm = value;
    return op;
}

/* TC-0164 S2：128 位立即数（双 64 位字） */
IrOperand ir_imm128(unsigned long long lo, unsigned long long hi, VarType type) {
    IrOperand op = ir_none();
    op.kind = IRV_IMM;
    op.type = type;
    op.imm = (long long)lo;
    op.imm_hi = (long long)hi;
    return op;
}

IrOperand ir_null(void) {
    IrOperand op = ir_none();
    op.kind = IRV_IMM;
    op.type = type_make_pointer(TYPE_VOID);
    op.imm = 0;
    return op;
}

IrOperand ir_temp_op(const char *name, VarType type) {
    IrOperand op = ir_none();
    op.kind = IRV_TEMP;
    op.name = name ? safe_strdup(name) : NULL;
    op.type = type;
    return op;
}

IrOperand ir_local_op(const char *name, VarType type, int is_array, int is_param, int is_string) {
    IrOperand op = ir_none();
    op.kind = IRV_LOCAL;
    op.name = name ? safe_strdup(name) : NULL;
    op.type = type;
    op.is_array = is_array;
    op.is_param = is_param;
    op.is_string = is_string;
    return op;
}

IrOperand ir_global_op(const char *name, VarType type, int is_array, int is_string) {
    IrOperand op = ir_none();
    op.kind = IRV_GLOBAL;
    op.name = name ? safe_strdup(name) : NULL;
    op.type = type;
    op.is_array = is_array;
    op.is_string = is_string;
    return op;
}

IrOperand ir_func_op(const char *name, VarType type) {
    IrOperand op = ir_none();
    op.kind = IRV_FUNC;
    op.name = name ? safe_strdup(name) : NULL;
    op.type = type;
    return op;
}

/* ---- 程序构造 ---- */

IrFunc *ir_new_func(IrProgram *p) {
    if (p->func_count >= p->func_cap)
        p->funcs = (IrFunc *)grow_array(p->funcs, &p->func_cap, p->func_count + 1, sizeof(IrFunc));
    IrFunc *f = &p->funcs[p->func_count++];
    memset(f, 0, sizeof(*f));
    f->ret_type = TYPE_VOID;
    f->is_void = 1;
    f->stack_size = 0;
    return f;
}

IrInstr *ir_emit(IrFunc *f, IrOp op) {
    if (f->code_count >= f->code_cap)
        f->code = (IrInstr *)grow_array(f->code, &f->code_cap, f->code_count + 1, sizeof(IrInstr));
    IrInstr *in = &f->code[f->code_count++];
    memset(in, 0, sizeof(*in));
    in->op = op;
    in->dst = ir_none();
    in->a = ir_none();
    in->b = ir_none();
    in->c = ir_none();
    in->type = TYPE_VOID;
    in->line = f->cur_line;
    return in;
}

IrOperand ir_new_temp(IrFunc *f, VarType type) {
    char name[32];
    snprintf(name, sizeof(name), "##t%d", f->next_temp++);
    return ir_temp_op(name, type);
}

int ir_new_label(IrFunc *f) { return f->next_label++; }

int ir_add_string_len(IrProgram *p, const char *value, int len) {
    if (len < 0)
        len = value ? (int)strlen(value) : 0;
    for (int i = 0; i < p->string_count; i++) {
        if (p->strings[i].len == len &&
            (len == 0 || memcmp(p->strings[i].value, value, (size_t)len) == 0))
            return i;
    }
    if (p->string_count >= p->string_cap)
        p->strings =
            (IrLit *)grow_array(p->strings, &p->string_cap, p->string_count + 1, sizeof(IrLit));
    IrLit *lit = &p->strings[p->string_count];
    char label[32];
    snprintf(label, sizeof(label), "matum_str%d", p->string_count);
    lit->label = safe_strdup(label);
    lit->value = (char *)malloc((size_t)len + 1);
    if (value && len > 0)
        memcpy(lit->value, value, (size_t)len);
    lit->value[len] = '\0';
    lit->len = len;
    lit->is_f64 = 0;
    return p->string_count++;
}

int ir_add_string(IrProgram *p, const char *value) { return ir_add_string_len(p, value, -1); }

int ir_add_float(IrProgram *p, const char *value, int is_f64) {
    for (int i = 0; i < p->float_count; i++) {
        if (p->floats[i].is_f64 == is_f64 && strcmp(p->floats[i].value, value) == 0)
            return i;
    }
    if (p->float_count >= p->float_cap)
        p->floats =
            (IrLit *)grow_array(p->floats, &p->float_cap, p->float_count + 1, sizeof(IrLit));
    IrLit *lit = &p->floats[p->float_count];
    char label[32];
    snprintf(label, sizeof(label), "matum_flt%d", p->float_count);
    lit->label = safe_strdup(label);
    lit->value = safe_strdup(value);
    lit->len = lit->value ? (int)strlen(lit->value) : 0;
    lit->is_f64 = is_f64;
    return p->float_count++;
}

IrGlobal *ir_add_global(IrProgram *p, const char *name, IrGlobalKind kind) {
    for (int i = 0; i < p->global_count; i++) {
        if (strcmp(p->globals[i].name, name) == 0)
            return &p->globals[i];
    }
    if (p->global_count >= p->global_cap)
        p->globals = (IrGlobal *)grow_array(p->globals, &p->global_cap, p->global_count + 1,
                                            sizeof(IrGlobal));
    IrGlobal *g = &p->globals[p->global_count++];
    memset(g, 0, sizeof(*g));
    g->name = safe_strdup(name);
    g->kind = kind;
    g->init_kind = IR_INIT_NONE;
    return g;
}

void ir_add_extern(IrProgram *p, const char *name) {
    for (int i = 0; i < p->extern_count; i++) {
        if (strcmp(p->externs[i], name) == 0)
            return;
    }
    p->externs = (char (*)[64])grow_array(p->externs, &p->extern_cap, p->extern_count + 1, 64);
    snprintf(p->externs[p->extern_count], 64, "%s", name);
    p->extern_count++;
}

/* ---- 释放 ---- */

/* 操作数名字由操作数持有（构造时复制）。同一个名字指针可能被多条指令
 * 共享（操作数按值复制），因此释放时按指针去重，避免重复释放。 */
static void collect_operand_name(const IrOperand *op, char ***names, int *count, int *cap) {
    if (!op->name)
        return;
    if (op->kind != IRV_TEMP && op->kind != IRV_LOCAL && op->kind != IRV_GLOBAL &&
        op->kind != IRV_FUNC)
        return;
    for (int i = 0; i < *count; i++) {
        if ((*names)[i] == op->name)
            return;
    }
    if (*count >= *cap)
        *names = (char **)grow_array(*names, cap, *count + 1, sizeof(char *));
    (*names)[(*count)++] = (char *)op->name;
}

void ir_free_program(IrProgram *p) {
    if (!p)
        return;
    char **names = NULL;
    int name_count = 0, name_cap = 0;

    for (int i = 0; i < p->func_count; i++) {
        IrFunc *f = &p->funcs[i];
        free(f->name);
        free((char *)f->export_name);
        free((char *)f->section);
        for (int k = 0; k < f->param_count; k++)
            free(f->params[k].name);
        free(f->params);
        for (int k = 0; k < f->code_count; k++) {
            IrInstr *in = &f->code[k];
            collect_operand_name(&in->dst, &names, &name_count, &name_cap);
            collect_operand_name(&in->a, &names, &name_count, &name_cap);
            collect_operand_name(&in->b, &names, &name_count, &name_cap);
            collect_operand_name(&in->c, &names, &name_count, &name_cap);
            for (int n = 0; n < in->arg_count; n++) {
                collect_operand_name(&in->args[n].op, &names, &name_count, &name_cap);
            }
            free(in->args);
        }
        free(f->code);
    }
    for (int i = 0; i < name_count; i++)
        free(names[i]);
    free(names);
    for (int i = 0; i < p->global_count; i++) {
        free((char *)p->globals[i].name);
        free((char *)p->globals[i].init_float);
        free(p->globals[i].init_arr);
        free((char *)p->globals[i].export_name);
        free((char *)p->globals[i].section);
    }
    for (int i = 0; i < p->string_count; i++) {
        free(p->strings[i].label);
        free(p->strings[i].value);
    }
    for (int i = 0; i < p->float_count; i++) {
        free(p->floats[i].label);
        free(p->floats[i].value);
    }
    free(p->funcs);
    free(p->globals);
    free(p->strings);
    free(p->floats);
    free(p->externs);
    free(p);
}

/* ============================================================
 * 调试输出（--ir）：把三地址码打印为可读文本
 * ============================================================ */

static const char *ir_op_name(IrOp op) {
    switch (op) {
    case IR_MOVE:
        return "move";
    case IR_LOAD:
        return "load";
    case IR_STORE:
        return "store";
    case IR_LEA:
        return "lea";
    case IR_LOAD_IND:
        return "load_ind";
    case IR_STORE_IND:
        return "store_ind";
    case IR_LOAD_ARR:
        return "load_arr";
    case IR_STORE_ARR:
        return "store_arr";
    case IR_ELEM_ADDR:
        return "elem_addr";
    case IR_ADD_IMM:
        return "add_imm";
    case IR_PTR_ADD:
        return "ptr_add";
    case IR_PTR_SUB:
        return "ptr_sub";
    case IR_PTR_DIFF:
        return "ptr_diff";
    case IR_BINOP:
        return "binop";
    case IR_UNOP:
        return "unop";
    case IR_CAST:
        return "cast";
    case IR_TOBOOL:
        return "tobool";
    case IR_STRUCT_COPY:
        return "struct_copy";
    case IR_ZERO_MEM:
        return "zero_mem";
    case IR_CALL:
        return "call";
    case IR_INTRINSIC:
        return "intrinsic";
    case IR_ATOMIC_FETCH_ADD:
        return "atomic_fetch_add";
    case IR_ATOMIC_EXCHANGE:
        return "atomic_exchange";
    case IR_ATOMIC_CMPXCHG:
        return "atomic_compare_exchange";
    case IR_FENCE:
        return "fence";
    case IR_BOUNDS_CHECK:
        return "bounds_check";
    case IR_LABEL:
        return "label";
    case IR_JMP:
        return "jmp";
    case IR_JZ:
        return "jz";
    case IR_RET:
        return "ret";
    case IR_ASM:
        return "asm";
    case IR_LOCAL_DECL:
        return "local_decl";
    default:
        return "nop";
    }
}

static void ir_print_operand(const IrOperand *op) {
    switch (op->kind) {
    case IRV_NONE:
        printf("-");
        break;
    case IRV_TEMP:
        /* 临时变量名以 "##" 前缀保存，输出时还原为 %tN */
        printf("%%%s", (op->name && op->name[0] == '#' && op->name[1] == '#')
                           ? op->name + 2
                           : (op->name ? op->name : "?"));
        break;
    case IRV_LOCAL:
        printf("%%%s", op->name ? op->name : "?");
        break;
    case IRV_GLOBAL:
        printf("@%s", op->name ? op->name : "?");
        break;
    case IRV_IMM:
        if (op->type == TYPE_I128 || op->type == TYPE_U128)
            printf("0x%llx%016llx", (unsigned long long)op->imm_hi, (unsigned long long)op->imm);
        else
            printf("%lld", op->imm);
        break;
    case IRV_FLOAT:
        printf("f%d", op->lit_index);
        break;
    case IRV_STR:
        printf("str%d", op->lit_index);
        break;
    case IRV_CSTR:
        printf("cstr%d", op->lit_index);
        break;
    case IRV_FUNC:
        printf("func:%s", op->name ? op->name : "?");
        break;
    case IRV_LABEL:
        printf("L%d", op->lit_index);
        break;
    }
}

static void ir_print_operand_list(const IrInstr *in) {
    if (in->a.kind != IRV_NONE) {
        printf(", ");
        ir_print_operand(&in->a);
    }
    if (in->b.kind != IRV_NONE) {
        printf(", ");
        ir_print_operand(&in->b);
    }
    if (in->c.kind != IRV_NONE) {
        printf(", ");
        ir_print_operand(&in->c);
    }
}

static const char *ir_ord_suffix(int ord) {
    switch (ord) {
    case IR_ORD_RELAXED:
        return ".relaxed";
    case IR_ORD_ACQUIRE:
        return ".acquire";
    case IR_ORD_RELEASE:
        return ".release";
    case IR_ORD_ACQ_REL:
        return ".acq_rel";
    default:
        return "";
    }
}

static const char *ir_ord_name(int ord) {
    switch (ord) {
    case IR_ORD_RELAXED:
        return "relaxed";
    case IR_ORD_ACQUIRE:
        return "acquire";
    case IR_ORD_RELEASE:
        return "release";
    case IR_ORD_ACQ_REL:
        return "acq_rel";
    default:
        return "seq_cst";
    }
}

static void ir_print_instr(const IrInstr *in) {
    switch (in->op) {
    case IR_LABEL:
        printf("L%d:\n", in->label);
        return;
    case IR_JMP:
        printf("    jmp L%d\n", in->label);
        return;
    case IR_JZ:
        printf("    jz L%d, ", in->label);
        ir_print_operand(&in->a);
        printf("\n");
        return;
    case IR_RET:
        if (in->flags & IRF_RET_VAL) {
            printf("    ret ");
            ir_print_operand(&in->a);
            printf("\n");
        } else {
            printf("    ret\n");
        }
        return;
    default:
        break;
    }

    printf("    ");
    if (in->dst.kind != IRV_NONE) {
        ir_print_operand(&in->dst);
        printf(" <- ");
    }
    switch (in->op) {
    case IR_MOVE:
        ir_print_operand(&in->a);
        break;
    case IR_BINOP:
        ir_print_operand(&in->a);
        printf(" %s ", in->text ? in->text : "?");
        ir_print_operand(&in->b);
        break;
    case IR_UNOP:
        printf("%s ", in->text ? in->text : "?");
        ir_print_operand(&in->a);
        break;
    case IR_CAST:
        printf("cast(");
        ir_print_operand(&in->a);
        printf(") : %s", var_type_name(in->type));
        break;
    case IR_TOBOOL:
        printf("tobool(");
        ir_print_operand(&in->a);
        printf(")");
        break;
    case IR_CALL:
        if (in->flags & IRF_INDIRECT) {
            printf("call.indirect(");
            ir_print_operand(&in->a);
            printf(")(");
        } else {
            printf("call %s(", in->sym_name ? in->sym_name : "?");
        }
        for (int i = 0; i < in->arg_count; i++) {
            if (i > 0)
                printf(", ");
            ir_print_operand(&in->args[i].op);
        }
        printf(")");
        break;
    case IR_INTRINSIC:
        printf("intrinsic#%d(", in->intrinsic);
        ir_print_operand(&in->a);
        if (in->b.kind != IRV_NONE) {
            printf(", ");
            ir_print_operand(&in->b);
        }
        if (in->c.kind != IRV_NONE) {
            printf(", ");
            ir_print_operand(&in->c);
        }
        printf(")");
        break;
    case IR_ADD_IMM:
        ir_print_operand(&in->a);
        printf(" + %lld", in->imm);
        break;
    case IR_ELEM_ADDR:
        ir_print_operand(&in->a);
        printf("[");
        ir_print_operand(&in->b);
        printf(" * %lld]", in->imm);
        break;
    case IR_STRUCT_COPY:
    case IR_ZERO_MEM:
        ir_print_operand(&in->a);
        printf(" (size %lld)", in->imm);
        break;
    default:
        /* 其余指令：按 dst <- a, b, c 的通用形式输出 */
        printf("%s", ir_op_name(in->op));
        if ((in->op == IR_LOAD_IND || in->op == IR_STORE_IND) && (in->flags & IRF_VOLATILE))
            printf(".volatile");
        if ((in->op == IR_LOAD_IND || in->op == IR_STORE_IND) && (in->flags & IRF_ATOMIC))
            printf(".atomic%s", ir_ord_suffix(in->atomic_order));
        else if (in->op == IR_ATOMIC_FETCH_ADD || in->op == IR_ATOMIC_EXCHANGE ||
                 in->op == IR_ATOMIC_CMPXCHG || in->op == IR_FENCE)
            printf("%s", ir_ord_suffix(in->atomic_order));
        ir_print_operand_list(in);
        if (in->op == IR_ATOMIC_CMPXCHG && in->atomic_order != IR_ORD_SEQ_CST) {
            int def_fail = in->atomic_order;
            if (in->atomic_order == IR_ORD_ACQ_REL)
                def_fail = IR_ORD_ACQUIRE;
            else if (in->atomic_order == IR_ORD_RELEASE)
                def_fail = IR_ORD_RELAXED;
            if (in->atomic_fail_order != def_fail)
                printf(", fail=%s", ir_ord_name(in->atomic_fail_order));
        }
        break;
    }
    if (in->text && (in->op == IR_ASM || in->op == IR_LOCAL_DECL))
        printf("  ; %s", in->text);
    printf("\n");
}

void ir_print_program(const IrProgram *p, int input_only) {
    for (int i = 0; i < p->global_count; i++) {
        const IrGlobal *g = &p->globals[i];
        if (input_only && !g->from_input)
            continue;
        printf("global @%s : %s", g->name, var_type_name(g->type));
        if (g->kind == IRG_ARRAY)
            printf("[%d]", g->array_size);
        if (g->is_string)
            printf("  ; String");
        printf("\n");
    }
    for (int i = 0; i < p->func_count; i++) {
        const IrFunc *f = &p->funcs[i];
        if (input_only && !f->from_input)
            continue;
        printf("\nfunc %s(", f->name ? f->name : "?");
        for (int k = 0; k < f->param_count; k++) {
            if (k > 0)
                printf(", ");
            printf("%s: %s", f->params[k].name ? f->params[k].name : "?",
                   var_type_name(f->params[k].type));
        }
        printf(") -> %s%s\n", var_type_name(f->ret_type), f->sret ? " (sret)" : "");
        for (int k = 0; k < f->code_count; k++)
            ir_print_instr(&f->code[k]);
    }
}
