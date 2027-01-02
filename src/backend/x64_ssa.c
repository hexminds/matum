/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "x64_ssa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"
#include "x64_common.h"

/* ADR-0084 S3: target feature bitmask forwarded from x64_emit_set_target_features(). */
static int g_ssa_target_features = TARGET_FEAT_SSE2;

void x64_ssa_set_target_features(int mask) { g_ssa_target_features = mask; }

/*
 * CM-08 / TC-0294: Register-allocated x86-64 emitter driven by
 * ssa_linear_scan_func() and x64_ssa_map_regalloc().
 *
 * Guarantees:
 * - Zero partial output on fallback (whole-function preflight check).
 * - Scratch register `rax` is never part of either Win64 or SysV alloc pools.
 * - Parallel block-argument edge copies and call argument staging use dedicated
 *   frame slots so live physical registers can never clobber one another.
 * - Strict 16-byte stack alignment before every `call` (accounting for
 *   `push rbp`, callee-saved pushes, XMM saves, spills, and shadow space).
 */

typedef struct {
    const X64SsaRegAllocMap *map;
    const Backend *be;
    const BackendAbi *abi;
    const IrProgram *prog;
    const IrFunc *fn;
    const SsaFunc *sf;
    int save_bytes;    /* Bytes occupied by pushed GP + saved XMM below rbp */
    int spill_base;    /* First spill slot sits at [rbp - (spill_base + off)] */
    int edge_tmp_base; /* Parallel copy scratch slots start at [rbp - (edge_tmp_base + 8*(k+1))] */
    int call_tmp_base; /* Call arg staging slots start at [rbp - (call_tmp_base + 8*(k+1))] */
    int frame_alloc;   /* Exact value passed to `sub rsp, frame_alloc` */
    int label_base;    /* Base label id for this function's basic blocks */
    int has_call;
    int debug_info;
    const char *debug_path;
    int last_debug_line;
} SsaEmitCtx;

static int align16(int n) { return (n + 15) & ~15; }

static int type_is_int_scalar(VarType t) {
    if (is_string_type(t) || is_float_type(t) || is_128bit_type(t))
        return 0;
    if (type_is_pointer(t) || type_is_ref(t) || type_is_mref(t))
        return 1;
    if (type_is_struct(t) || type_is_enum(t) || type_is_tuple(t) || type_is_dyn_trait(t))
        return 0;
    return t == TYPE_I8 || t == TYPE_I16 || t == TYPE_I32 || t == TYPE_I64 || t == TYPE_U8 ||
           t == TYPE_U16 || t == TYPE_U32 || t == TYPE_U64 || t == TYPE_BOOL || t == TYPE_CHAR ||
           t == TYPE_RUNE || t == TYPE_VOID || t == TYPE_NEVER || t == TYPE_UNIT;
}

static int type_is_supported_scalar(VarType t) { return type_is_int_scalar(t) || is_float_type(t); }

static int ssa_float_binop_supported(const char *op) {
    return strcmp(op, "+") == 0 || strcmp(op, "-") == 0 || strcmp(op, "*") == 0 ||
           strcmp(op, "/") == 0 || strcmp(op, "==") == 0 || strcmp(op, "!=") == 0 ||
           strcmp(op, "<") == 0 || strcmp(op, "<=") == 0 || strcmp(op, ">") == 0 ||
           strcmp(op, ">=") == 0;
}

static int ssa_op_supported(const SsaInstr *in) {
    switch (in->op) {
    case IR_MOVE:
    case IR_LOAD:
        return type_is_supported_scalar(in->type);
    case IR_BINOP:
        if (!in->text)
            return 0;
        if ((in->flags & IRF_FLOAT) || is_float_type(in->lhs.type) ||
            (in->has_rhs && is_float_type(in->rhs.type))) {
            if (!ssa_float_binop_supported(in->text))
                return 0;
            return is_float_type(in->lhs.type) && in->has_rhs && is_float_type(in->rhs.type) &&
                   in->lhs.type == in->rhs.type &&
                   (is_float_type(in->type) || type_is_int_scalar(in->type));
        }
        if (!type_is_int_scalar(in->type))
            return 0;
        return strcmp(in->text, "+") == 0 || strcmp(in->text, "-") == 0 ||
               strcmp(in->text, "*") == 0 || strcmp(in->text, "/") == 0 ||
               strcmp(in->text, "%") == 0 || strcmp(in->text, "&") == 0 ||
               strcmp(in->text, "|") == 0 || strcmp(in->text, "^") == 0 ||
               strcmp(in->text, "<<") == 0 || strcmp(in->text, ">>") == 0 ||
               strcmp(in->text, "==") == 0 || strcmp(in->text, "!=") == 0 ||
               strcmp(in->text, "<") == 0 || strcmp(in->text, "<=") == 0 ||
               strcmp(in->text, ">") == 0 || strcmp(in->text, ">=") == 0;
    case IR_UNOP:
        if (!in->text)
            return 0;
        if (is_float_type(in->type))
            return strcmp(in->text, "-") == 0;
        if (!type_is_int_scalar(in->type))
            return 0;
        return strcmp(in->text, "-") == 0 || strcmp(in->text, "!") == 0 ||
               strcmp(in->text, "~") == 0;
    case IR_CAST:
        return type_is_supported_scalar(in->type) && type_is_supported_scalar(in->lhs.type);
    case IR_CALL:
        if (!in->text || !in->text[0])
            return 0;
        if (in->flags & (IRF_INDIRECT | IRF_SRET))
            return 0;
        if (in->has_result && !type_is_supported_scalar(in->type))
            return 0;
        for (int i = 0; i < in->arg_count; i++) {
            if (!type_is_supported_scalar(in->args[i].type) || in->args[i].is_array)
                return 0;
            if (in->args[i].kind != IRV_TEMP && in->args[i].kind != IRV_IMM &&
                in->args[i].kind != IRV_LOCAL && in->args[i].kind != IRV_FLOAT)
                return 0;
        }
        return 1;
    default:
        return 0;
    }
}

static int ssa_val_operand_supported(const SsaValue *v) {
    if (!type_is_supported_scalar(v->type))
        return 0;
    if (v->is_array)
        return 0;
    return v->kind == IRV_TEMP || v->kind == IRV_IMM || v->kind == IRV_LOCAL ||
           v->kind == IRV_FLOAT;
}

static int resolve_call_target(const IrProgram *prog, const Backend *be, const SsaInstr *in,
                               char *out, size_t out_size) {
    if (in->call_abi != CALL_ABI_DEFAULT)
        return 0;
    for (int i = 0; i < prog->func_count; i++) {
        const IrFunc *f = &prog->funcs[i];
        if (f->name && strcmp(f->name, in->text) == 0 &&
            f->sym_overload_index == in->sym_overload_index) {
            if (f->call_abi != CALL_ABI_DEFAULT)
                return 0;
            if (f->export_name && f->export_name[0]) {
                snprintf(out, out_size, "%s", f->export_name);
            } else {
                be->mangle_func(f->name, f->sym_is_user, f->sym_overloaded, f->sym_overload_index,
                                f->sym_plain_extern, out, out_size);
            }
            return 1;
        }
    }
    if (in->sym_export_name && in->sym_export_name[0]) {
        snprintf(out, out_size, "%s", in->sym_export_name);
        return 1;
    }
    if (in->sym_plain_extern && in->text && in->text[0]) {
        be->mangle_func(in->text, 0, 0, 0, 1, out, out_size);
        return 1;
    }
    return 0;
}

static int x64_ssa_func_supported(const IrProgram *prog, const IrFunc *fn, const SsaFunc *sf,
                                  const Backend *be, int *out_has_call, int *out_max_edge_args,
                                  int *out_max_call_args) {
    if (!fn || !sf || sf->incomplete || !fn->from_input)
        return 0;
    if (fn->sret || fn->is_naked || fn->is_interrupt || fn->is_panic_handler || fn->sym_overloaded)
        return 0;
    if (fn->call_abi != CALL_ABI_DEFAULT || fn->section || fn->export_name)
        return 0;
    if (strcmp(fn->name, "main") == 0)
        return 0; /* Keep main's implicit xor eax, eax epilogue on standard path for slice 1 */
    if (!type_is_supported_scalar(sf->ret_type))
        return 0;
    if (sf->block_count <= 0)
        return 0;
    if (sf->blocks[0].param_count != fn->param_count)
        return 0;
    for (int i = 0; i < fn->param_count; i++) {
        if (fn->params[i].is_array || !type_is_supported_scalar(fn->params[i].type))
            return 0;
    }

    int has_call = 0;
    int max_edge = 0;
    int max_call = 0;

    for (int b = 0; b < sf->block_count; b++) {
        const SsaBlock *blk = &sf->blocks[b];
        for (int p = 0; p < blk->param_count; p++) {
            if (!type_is_supported_scalar(blk->params[p].type))
                return 0;
        }
        for (int k = 0; k < blk->instr_count; k++) {
            const SsaInstr *in = &blk->instrs[k];
            if (!ssa_op_supported(in))
                return 0;
            if (in->op == IR_CALL) {
                char sym[160];
                if (!resolve_call_target(prog, be, in, sym, sizeof(sym)))
                    return 0;
                has_call = 1;
                if (in->arg_count > max_call)
                    max_call = in->arg_count;
            } else {
                if (in->lhs.id >= 0 && !ssa_val_operand_supported(&in->lhs))
                    return 0;
                if (in->has_rhs && !ssa_val_operand_supported(&in->rhs))
                    return 0;
            }
        }
        switch (blk->term.kind) {
        case SSA_TERM_JUMP:
            if (blk->term.jump_arg_count > max_edge)
                max_edge = blk->term.jump_arg_count;
            for (int i = 0; i < blk->term.jump_arg_count; i++) {
                if (!ssa_val_operand_supported(&blk->term.jump_args[i]))
                    return 0;
            }
            break;
        case SSA_TERM_BRANCH:
            if (!ssa_val_operand_supported(&blk->term.cond))
                return 0;
            if (blk->term.then_arg_count > max_edge)
                max_edge = blk->term.then_arg_count;
            if (blk->term.else_arg_count > max_edge)
                max_edge = blk->term.else_arg_count;
            for (int i = 0; i < blk->term.then_arg_count; i++) {
                if (!ssa_val_operand_supported(&blk->term.then_args[i]))
                    return 0;
            }
            for (int i = 0; i < blk->term.else_arg_count; i++) {
                if (!ssa_val_operand_supported(&blk->term.else_args[i]))
                    return 0;
            }
            break;
        case SSA_TERM_RETURN:
            if (blk->term.has_ret_value && !ssa_val_operand_supported(&blk->term.ret_value))
                return 0;
            break;
        case SSA_TERM_UNREACHABLE:
            break;
        default:
            return 0;
        }
    }

    *out_has_call = has_call;
    *out_max_edge_args = max_edge;
    *out_max_call_args = max_call;
    return 1;
}

static const X64SsaRegBinding *find_binding(const SsaEmitCtx *cx, int value_id) {
    for (int i = 0; i < cx->map->binding_count; i++) {
        if (cx->map->bindings[i].value_id == value_id)
            return &cx->map->bindings[i];
    }
    return NULL;
}

static const SsaBlock *find_block(const SsaFunc *sf, int id) {
    for (int i = 0; i < sf->block_count; i++) {
        if (sf->blocks[i].id == id)
            return &sf->blocks[i];
    }
    return NULL;
}

static int block_label_id(const SsaEmitCtx *cx, int block_id) { return cx->label_base + block_id; }

static int is_narrow_int_type(VarType t) {
    VarType b = type_strip_const(t);
    return b == TYPE_BOOL || b == TYPE_I8 || b == TYPE_U8 || b == TYPE_I16 || b == TYPE_U16 ||
           b == TYPE_I32 || b == TYPE_U32;
}

static void emit_normalize_int_rax(CodeBuf *cb, VarType t) {
    VarType b = type_strip_const(t);
    if (b == TYPE_BOOL) {
        buf_append(cb, "    test eax, eax\n    setne al\n    movzx rax, al\n");
    } else if (b == TYPE_I8) {
        buf_append(cb, "    movsx rax, al\n");
    } else if (b == TYPE_U8) {
        buf_append(cb, "    movzx rax, al\n");
    } else if (b == TYPE_I16) {
        buf_append(cb, "    movsx rax, ax\n");
    } else if (b == TYPE_U16) {
        buf_append(cb, "    movzx rax, ax\n");
    } else if (b == TYPE_I32) {
        buf_append(cb, "    movsxd rax, eax\n");
    } else if (b == TYPE_U32) {
        buf_append(cb, "    mov eax, eax\n");
    }
}

/* Emit `mov rax, <value>` without clobbering any allocated GP register. */
static void emit_load_rax(CodeBuf *cb, const SsaEmitCtx *cx, const SsaValue *v) {
    if (v->kind == IRV_IMM) {
        if (v->imm == 0)
            buf_append(cb, "    xor eax, eax\n");
        else
            buf_appendf(cb, "    mov rax, %lld\n", v->imm);
        return;
    }
    const X64SsaRegBinding *b = find_binding(cx, v->id);
    if (!b) {
        buf_append(cb, "    xor eax, eax\n");
        return;
    }
    if (b->phys) {
        if (strcmp(b->phys, "rax") != 0)
            buf_appendf(cb, "    mov rax, %s\n", b->phys);
    } else {
        buf_appendf(cb, "    mov rax, qword ptr [rbp - %d]\n", cx->spill_base + b->spill_rbp_off);
    }
}

/* Emit `mov <dst_value>, rax`. */
static void emit_store_from_rax(CodeBuf *cb, const SsaEmitCtx *cx, int value_id) {
    const X64SsaRegBinding *b = find_binding(cx, value_id);
    if (!b)
        return;
    if (b->phys) {
        if (strcmp(b->phys, "rax") != 0)
            buf_appendf(cb, "    mov %s, rax\n", b->phys);
    } else {
        buf_appendf(cb, "    mov qword ptr [rbp - %d], rax\n", cx->spill_base + b->spill_rbp_off);
    }
}

/* Emit `movsd/movss xmm0, <value>` without clobbering any allocated XMM register. */
static void emit_load_xmm0(CodeBuf *cb, const SsaEmitCtx *cx, const SsaValue *v) {
    int is_f64 = (type_strip_const(v->type) == TYPE_F64);
    if (v->kind == IRV_FLOAT) {
        if (v->lit_index >= 0 && v->lit_index < cx->prog->float_count) {
            const IrLit *lit = &cx->prog->floats[v->lit_index];
            cx->be->emit_load_float_literal(cb, lit->label, lit->is_f64);
            if (lit->is_f64 && !is_f64)
                buf_append(cb, "    cvtsd2ss xmm0, xmm0\n");
            else if (!lit->is_f64 && is_f64)
                buf_append(cb, "    cvtss2sd xmm0, xmm0\n");
        } else {
            buf_append(cb, "    pxor xmm0, xmm0\n");
        }
        return;
    }
    if (v->kind == IRV_IMM) {
        if (v->imm == 0) {
            buf_append(cb, "    pxor xmm0, xmm0\n");
        } else {
            buf_appendf(cb, "    mov rax, %lld\n", v->imm);
            buf_append(cb, is_f64 ? "    cvtsi2sd xmm0, rax\n" : "    cvtsi2ss xmm0, rax\n");
        }
        return;
    }
    const X64SsaRegBinding *b = find_binding(cx, v->id);
    if (!b) {
        buf_append(cb, "    pxor xmm0, xmm0\n");
        return;
    }
    if (b->phys) {
        if (strcmp(b->phys, "xmm0") != 0)
            buf_appendf(cb, "    movaps xmm0, %s\n", b->phys);
    } else {
        buf_appendf(cb,
                    is_f64 ? "    movsd xmm0, qword ptr [rbp - %d]\n"
                           : "    movss xmm0, dword ptr [rbp - %d]\n",
                    cx->spill_base + b->spill_rbp_off);
    }
}

/* Emit `movsd/movss <dst_value>, xmm0`. */
static void emit_store_from_xmm0(CodeBuf *cb, const SsaEmitCtx *cx, int value_id, VarType t) {
    int is_f64 = (type_strip_const(t) == TYPE_F64);
    const X64SsaRegBinding *b = find_binding(cx, value_id);
    if (!b)
        return;
    if (b->phys) {
        if (strcmp(b->phys, "xmm0") != 0)
            buf_appendf(cb, "    movaps %s, xmm0\n", b->phys);
    } else {
        buf_appendf(cb,
                    is_f64 ? "    movsd qword ptr [rbp - %d], xmm0\n"
                           : "    movss dword ptr [rbp - %d], xmm0\n",
                    cx->spill_base + b->spill_rbp_off);
    }
}

static void emit_move_val_to_id(CodeBuf *cb, const SsaEmitCtx *cx, const SsaValue *src, int dst_id,
                                VarType dst_type) {
    const X64SsaRegBinding *db = find_binding(cx, dst_id);
    if (!db)
        return;
    if (db->is_float || is_float_type(dst_type)) {
        if (src->kind == IRV_TEMP || src->kind == IRV_LOCAL) {
            const X64SsaRegBinding *sb = find_binding(cx, src->id);
            if (sb && sb->phys && db->phys && strcmp(sb->phys, db->phys) == 0)
                return;
            if (sb && !sb->phys && !db->phys && sb->spill_rbp_off == db->spill_rbp_off)
                return;
            if (sb && sb->phys && db->phys) {
                buf_appendf(cb, "    movaps %s, %s\n", db->phys, sb->phys);
                return;
            }
        }
        emit_load_xmm0(cb, cx, src);
        emit_store_from_xmm0(cb, cx, dst_id, dst_type);
        return;
    }
    if (src->kind == IRV_IMM) {
        if (db->phys) {
            if (src->imm == 0)
                buf_appendf(cb, "    mov %s, 0\n", db->phys);
            else
                buf_appendf(cb, "    mov %s, %lld\n", db->phys, src->imm);
        } else {
            buf_appendf(cb, "    mov rax, %lld\n", src->imm);
            buf_appendf(cb, "    mov qword ptr [rbp - %d], rax\n",
                        cx->spill_base + db->spill_rbp_off);
        }
        return;
    }
    const X64SsaRegBinding *sb = find_binding(cx, src->id);
    if (!sb)
        return;
    if (sb->phys && db->phys && strcmp(sb->phys, db->phys) == 0)
        return;
    if (!sb->phys && !db->phys && sb->spill_rbp_off == db->spill_rbp_off)
        return;
    if (sb->phys && db->phys) {
        buf_appendf(cb, "    mov %s, %s\n", db->phys, sb->phys);
        return;
    }
    emit_load_rax(cb, cx, src);
    emit_store_from_rax(cb, cx, dst_id);
}

typedef enum {
    PC_LOC_NONE = 0,
    PC_LOC_PHYS,
    PC_LOC_SPILL,
    PC_LOC_CALLER,
    PC_LOC_TMP,
    PC_LOC_VAL,
} PCopyLocKind;

typedef struct {
    PCopyLocKind kind;
    const char *reg;
    int off; /* Positive offset from rbp (subtracted for SPILL/TMP, added for CALLER) */
    SsaValue val;
    int is_float;
    int is_f64;
} PCopyLoc;

typedef struct {
    PCopyLoc src;
    PCopyLoc dst;
    int done;
} PCopy;

static int pc_loc_same(const PCopyLoc *a, const PCopyLoc *b) {
    if (a->kind != b->kind)
        return 0;
    if (a->kind == PC_LOC_PHYS)
        return a->reg && b->reg && strcmp(a->reg, b->reg) == 0;
    if (a->kind == PC_LOC_SPILL || a->kind == PC_LOC_CALLER)
        return a->off == b->off;
    if (a->kind == PC_LOC_TMP)
        return 1;
    return 0;
}

/* Emit a single scheduled copy src -> dst.
 * When `is_param_phase` is non-zero, `xmm0` may hold a live incoming parameter
 * and is therefore never used as a scratch register (only `rax` is used). */
static void emit_pcopy_move(CodeBuf *cb, const SsaEmitCtx *cx, const PCopyLoc *src,
                            const PCopyLoc *dst, int is_param_phase) {
    int is_flt = dst->is_float || src->is_float;
    int is_f64 = dst->is_f64 || src->is_f64;

    if (src->kind == PC_LOC_VAL) {
        if (is_flt) {
            emit_load_xmm0(cb, cx, &src->val);
            if (dst->kind == PC_LOC_PHYS)
                buf_appendf(cb, "    movaps %s, xmm0\n", dst->reg);
            else if (dst->kind == PC_LOC_SPILL || dst->kind == PC_LOC_TMP)
                buf_appendf(cb,
                            is_f64 ? "    movsd qword ptr [rbp - %d], xmm0\n"
                                   : "    movss dword ptr [rbp - %d], xmm0\n",
                            dst->off);
        } else {
            if (src->val.kind == IRV_IMM && dst->kind == PC_LOC_PHYS) {
                if (src->val.imm == 0)
                    buf_appendf(cb, "    mov %s, 0\n", dst->reg);
                else
                    buf_appendf(cb, "    mov %s, %lld\n", dst->reg, src->val.imm);
            } else {
                emit_load_rax(cb, cx, &src->val);
                if (dst->kind == PC_LOC_PHYS)
                    buf_appendf(cb, "    mov %s, rax\n", dst->reg);
                else if (dst->kind == PC_LOC_SPILL || dst->kind == PC_LOC_TMP)
                    buf_appendf(cb, "    mov qword ptr [rbp - %d], rax\n", dst->off);
            }
        }
        return;
    }

    if (src->kind == PC_LOC_PHYS && dst->kind == PC_LOC_PHYS) {
        if (strcmp(src->reg, dst->reg) == 0)
            return;
        if (is_flt)
            buf_appendf(cb, "    movaps %s, %s\n", dst->reg, src->reg);
        else
            buf_appendf(cb, "    mov %s, %s\n", dst->reg, src->reg);
        return;
    }

    if (src->kind == PC_LOC_PHYS) {
        /* PHYS -> SPILL / TMP */
        if (is_flt)
            buf_appendf(cb,
                        is_f64 ? "    movsd qword ptr [rbp - %d], %s\n"
                               : "    movss dword ptr [rbp - %d], %s\n",
                        dst->off, src->reg);
        else
            buf_appendf(cb, "    mov qword ptr [rbp - %d], %s\n", dst->off, src->reg);
        return;
    }

    if (dst->kind == PC_LOC_PHYS) {
        /* SPILL / TMP / CALLER -> PHYS */
        const char *sign = (src->kind == PC_LOC_CALLER) ? "+" : "-";
        if (is_flt)
            buf_appendf(cb,
                        is_f64 ? "    movsd %s, qword ptr [rbp %s %d]\n"
                               : "    movss %s, dword ptr [rbp %s %d]\n",
                        dst->reg, sign, src->off);
        else
            buf_appendf(cb, "    mov %s, qword ptr [rbp %s %d]\n", dst->reg, sign, src->off);
        return;
    }

    /* MEM -> MEM: use rax when in param phase (never clobber live incoming xmm0),
     * or xmm0/rax otherwise. */
    const char *src_sign = (src->kind == PC_LOC_CALLER) ? "+" : "-";
    if (is_flt && !is_param_phase) {
        buf_appendf(cb,
                    is_f64 ? "    movsd xmm0, qword ptr [rbp %s %d]\n"
                           : "    movss xmm0, dword ptr [rbp %s %d]\n",
                    src_sign, src->off);
        buf_appendf(cb,
                    is_f64 ? "    movsd qword ptr [rbp - %d], xmm0\n"
                           : "    movss dword ptr [rbp - %d], xmm0\n",
                    dst->off);
    } else if (is_flt && !is_f64) {
        buf_appendf(cb, "    mov eax, dword ptr [rbp %s %d]\n", src_sign, src->off);
        buf_appendf(cb, "    mov dword ptr [rbp - %d], eax\n", dst->off);
    } else {
        buf_appendf(cb, "    mov rax, qword ptr [rbp %s %d]\n", src_sign, src->off);
        buf_appendf(cb, "    mov qword ptr [rbp - %d], rax\n", dst->off);
    }
}

static void emit_parallel_copies(CodeBuf *cb, const SsaEmitCtx *cx, PCopy *copies, int count,
                                 int is_param_phase) {
    int tmp_off = cx->edge_tmp_base + 8;
    int remaining = 0;

    for (int i = 0; i < count; i++) {
        if (copies[i].dst.kind == PC_LOC_NONE || pc_loc_same(&copies[i].src, &copies[i].dst)) {
            copies[i].done = 1;
        } else {
            copies[i].done = 0;
            remaining++;
        }
    }

    while (remaining > 0) {
        int ready = -1;
        for (int i = 0; i < count; i++) {
            if (copies[i].done)
                continue;
            int blocked = 0;
            for (int j = 0; j < count; j++) {
                if (j == i || copies[j].done)
                    continue;
                if (pc_loc_same(&copies[j].src, &copies[i].dst)) {
                    blocked = 1;
                    break;
                }
            }
            if (!blocked) {
                ready = i;
                break;
            }
        }

        if (ready >= 0) {
            emit_pcopy_move(cb, cx, &copies[ready].src, &copies[ready].dst, is_param_phase);
            copies[ready].done = 1;
            remaining--;
            continue;
        }

        /* All remaining copies are blocked in cycle(s). Break one cycle using the
         * single scratch slot [rbp - (edge_tmp_base + 8)]. */
        int k = -1;
        for (int i = 0; i < count; i++) {
            if (!copies[i].done) {
                k = i;
                break;
            }
        }
        if (k < 0)
            break;

        PCopyLoc tmp;
        memset(&tmp, 0, sizeof(tmp));
        tmp.kind = PC_LOC_TMP;
        tmp.off = tmp_off;
        tmp.is_float = copies[k].dst.is_float;
        tmp.is_f64 = copies[k].dst.is_f64;

        emit_pcopy_move(cb, cx, &copies[k].dst, &tmp, is_param_phase);
        for (int j = 0; j < count; j++) {
            if (!copies[j].done && pc_loc_same(&copies[j].src, &copies[k].dst)) {
                copies[j].src.kind = PC_LOC_TMP;
                copies[j].src.reg = NULL;
                copies[j].src.off = tmp_off;
            }
        }
    }
}

static void emit_edge_copies(CodeBuf *cb, const SsaEmitCtx *cx, int target_block_id,
                             const SsaValue *args, int arg_count) {
    const SsaBlock *tb = find_block(cx->sf, target_block_id);
    if (!tb || arg_count <= 0)
        return;

    PCopy stack_copies[16];
    PCopy *copies = (arg_count <= 16) ? stack_copies : malloc((size_t)arg_count * sizeof(PCopy));
    if (!copies)
        return;
    memset(copies, 0, (size_t)arg_count * sizeof(PCopy));

    for (int i = 0; i < arg_count; i++) {
        VarType ptype = tb->params[i].type;
        int is_flt = is_float_type(ptype);
        int is_f64 = (type_strip_const(ptype) == TYPE_F64);
        const X64SsaRegBinding *db = find_binding(cx, tb->params[i].value_id);
        if (!db)
            continue;

        copies[i].dst.is_float = is_flt || db->is_float;
        copies[i].dst.is_f64 = is_f64;
        if (db->phys) {
            copies[i].dst.kind = PC_LOC_PHYS;
            copies[i].dst.reg = db->phys;
        } else {
            copies[i].dst.kind = PC_LOC_SPILL;
            copies[i].dst.off = cx->spill_base + db->spill_rbp_off;
        }

        copies[i].src.is_float = is_flt || is_float_type(args[i].type);
        copies[i].src.is_f64 = is_f64 || (type_strip_const(args[i].type) == TYPE_F64);
        if (args[i].kind == IRV_TEMP || args[i].kind == IRV_LOCAL) {
            const X64SsaRegBinding *sb = find_binding(cx, args[i].id);
            if (sb && sb->phys) {
                copies[i].src.kind = PC_LOC_PHYS;
                copies[i].src.reg = sb->phys;
            } else if (sb) {
                copies[i].src.kind = PC_LOC_SPILL;
                copies[i].src.off = cx->spill_base + sb->spill_rbp_off;
            } else {
                copies[i].dst.kind = PC_LOC_NONE;
            }
        } else {
            copies[i].src.kind = PC_LOC_VAL;
            copies[i].src.val = args[i];
        }
    }

    emit_parallel_copies(cb, cx, copies, arg_count, 0);
    if (copies != stack_copies)
        free(copies);
}

static void emit_epilogue(CodeBuf *cb, const SsaEmitCtx *cx) {
    if (cx->save_bytes > 0)
        buf_appendf(cb, "    lea rsp, [rbp - %d]\n", cx->save_bytes);
    else
        buf_append(cb, "    mov rsp, rbp\n");
    x64_ssa_emit_epilogue_restores(cb, cx->map);
    buf_append(cb, "    pop rbp\n    ret\n");
}

static const char *cmp_setcc(const char *op, int is_unsigned) {
    if (strcmp(op, "==") == 0)
        return "sete";
    if (strcmp(op, "!=") == 0)
        return "setne";
    if (strcmp(op, "<") == 0)
        return is_unsigned ? "setb" : "setl";
    if (strcmp(op, "<=") == 0)
        return is_unsigned ? "setbe" : "setle";
    if (strcmp(op, ">") == 0)
        return is_unsigned ? "seta" : "setg";
    if (strcmp(op, ">=") == 0)
        return is_unsigned ? "setae" : "setge";
    return NULL;
}

static void emit_float_binop(CodeBuf *cb, const SsaEmitCtx *cx, const SsaInstr *in) {
    const char *op = in->text;
    int is_f64 = (type_strip_const(in->lhs.type) == TYPE_F64);
    int tmp_slot = cx->edge_tmp_base + 8; /* Safe scratch slot, never clobbers xmm1 */

    emit_load_xmm0(cb, cx, &in->rhs);
    buf_appendf(cb,
                is_f64 ? "    movsd qword ptr [rbp - %d], xmm0\n"
                       : "    movss dword ptr [rbp - %d], xmm0\n",
                tmp_slot);
    emit_load_xmm0(cb, cx, &in->lhs);

    if (strcmp(op, "+") == 0) {
        buf_appendf(cb,
                    is_f64 ? "    addsd xmm0, qword ptr [rbp - %d]\n"
                           : "    addss xmm0, dword ptr [rbp - %d]\n",
                    tmp_slot);
        if (in->has_result)
            emit_store_from_xmm0(cb, cx, in->result.id, in->type);
        return;
    }
    if (strcmp(op, "-") == 0) {
        buf_appendf(cb,
                    is_f64 ? "    subsd xmm0, qword ptr [rbp - %d]\n"
                           : "    subss xmm0, dword ptr [rbp - %d]\n",
                    tmp_slot);
        if (in->has_result)
            emit_store_from_xmm0(cb, cx, in->result.id, in->type);
        return;
    }
    if (strcmp(op, "*") == 0) {
        buf_appendf(cb,
                    is_f64 ? "    mulsd xmm0, qword ptr [rbp - %d]\n"
                           : "    mulss xmm0, dword ptr [rbp - %d]\n",
                    tmp_slot);
        if (in->has_result)
            emit_store_from_xmm0(cb, cx, in->result.id, in->type);
        return;
    }
    if (strcmp(op, "/") == 0) {
        buf_appendf(cb,
                    is_f64 ? "    divsd xmm0, qword ptr [rbp - %d]\n"
                           : "    divss xmm0, dword ptr [rbp - %d]\n",
                    tmp_slot);
        if (in->has_result)
            emit_store_from_xmm0(cb, cx, in->result.id, in->type);
        return;
    }

    /* Comparisons: match x64_ir.c NaN semantics exactly. */
    if (strcmp(op, "==") == 0) {
        buf_appendf(cb,
                    is_f64 ? "    ucomisd xmm0, qword ptr [rbp - %d]\n"
                           : "    ucomiss xmm0, dword ptr [rbp - %d]\n",
                    tmp_slot);
        buf_append(cb, "    sete al\n    setnp ah\n    and al, ah\n    movzx rax, al\n");
    } else if (strcmp(op, "!=") == 0) {
        buf_appendf(cb,
                    is_f64 ? "    ucomisd xmm0, qword ptr [rbp - %d]\n"
                           : "    ucomiss xmm0, dword ptr [rbp - %d]\n",
                    tmp_slot);
        buf_append(cb, "    setne al\n    setp ah\n    or al, ah\n    movzx rax, al\n");
    } else if (strcmp(op, ">") == 0) {
        buf_appendf(cb,
                    is_f64 ? "    ucomisd xmm0, qword ptr [rbp - %d]\n"
                           : "    ucomiss xmm0, dword ptr [rbp - %d]\n",
                    tmp_slot);
        buf_append(cb, "    seta al\n    movzx rax, al\n");
    } else if (strcmp(op, ">=") == 0) {
        buf_appendf(cb,
                    is_f64 ? "    ucomisd xmm0, qword ptr [rbp - %d]\n"
                           : "    ucomiss xmm0, dword ptr [rbp - %d]\n",
                    tmp_slot);
        buf_append(cb, "    setae al\n    movzx rax, al\n");
    } else if (strcmp(op, "<") == 0 || strcmp(op, "<=") == 0) {
        /* For lhs < rhs: load rhs into xmm0, compare against lhs in tmp_slot. */
        buf_appendf(cb,
                    is_f64 ? "    movsd qword ptr [rbp - %d], xmm0\n"
                           : "    movss dword ptr [rbp - %d], xmm0\n",
                    tmp_slot);
        emit_load_xmm0(cb, cx, &in->rhs);
        buf_appendf(cb,
                    is_f64 ? "    ucomisd xmm0, qword ptr [rbp - %d]\n"
                           : "    ucomiss xmm0, dword ptr [rbp - %d]\n",
                    tmp_slot);
        buf_append(cb, strcmp(op, "<") == 0 ? "    seta al\n    movzx rax, al\n"
                                            : "    setae al\n    movzx rax, al\n");
    }
    if (in->has_result)
        emit_store_from_rax(cb, cx, in->result.id);
}

static int ssa_pow2_shift(long long v) {
    if (v <= 0 || (v & (v - 1)) != 0)
        return -1;
    int s = 0;
    while (v > 1) {
        v >>= 1;
        s++;
    }
    return s;
}

static void emit_binop(CodeBuf *cb, const SsaEmitCtx *cx, const SsaInstr *in) {
    if ((in->flags & IRF_FLOAT) || is_float_type(in->lhs.type)) {
        emit_float_binop(cb, cx, in);
        return;
    }
    const char *op = in->text;
    int is_unsigned = (in->flags & IRF_UNSIGNED) != 0;
    const char *setcc = cmp_setcc(op, is_unsigned);
    int div_slot = cx->edge_tmp_base + 8; /* Safe scratch slot if rdx/rcx must be preserved */

    /* Shifts need count in CL unless constant. */
    if (strcmp(op, "<<") == 0 || strcmp(op, ">>") == 0) {
        if (in->rhs.kind == IRV_IMM && in->rhs.imm >= 0 && in->rhs.imm < 64) {
            emit_load_rax(cb, cx, &in->lhs);
            if (in->rhs.imm > 0) {
                const char *mn = (strcmp(op, "<<") == 0) ? "shl" : (is_unsigned ? "shr" : "sar");
                buf_appendf(cb, "    %s rax, %lld\n", mn, in->rhs.imm);
            }
            if (in->has_result) {
                emit_normalize_int_rax(cb, in->type);
                emit_store_from_rax(cb, cx, in->result.id);
            }
            return;
        }
        if (cx->abi->is_sysv)
            buf_append(cb, "    push rcx\n");
        emit_load_rax(cb, cx, &in->rhs);
        buf_append(cb, "    mov rcx, rax\n");
        emit_load_rax(cb, cx, &in->lhs);
        if (strcmp(op, "<<") == 0)
            buf_append(cb, "    shl rax, cl\n");
        else if (is_unsigned)
            buf_append(cb, "    shr rax, cl\n");
        else
            buf_append(cb, "    sar rax, cl\n");
        if (cx->abi->is_sysv)
            buf_append(cb, "    pop rcx\n");
        if (in->has_result) {
            emit_normalize_int_rax(cb, in->type);
            emit_store_from_rax(cb, cx, in->result.id);
        }
        return;
    }

    /* Strength reduction for multiply by 0 / 1 / power of 2. */
    if (strcmp(op, "*") == 0 && in->rhs.kind == IRV_IMM) {
        long long imm = in->rhs.imm;
        if (imm == 0) {
            buf_append(cb, "    xor eax, eax\n");
            if (in->has_result)
                emit_store_from_rax(cb, cx, in->result.id);
            return;
        }
        int sh = ssa_pow2_shift(imm);
        if (sh >= 0 && sh < 64) {
            emit_load_rax(cb, cx, &in->lhs);
            if (sh > 0)
                buf_appendf(cb, "    shl rax, %d\n", sh);
            if (in->has_result) {
                emit_normalize_int_rax(cb, in->type);
                emit_store_from_rax(cb, cx, in->result.id);
            }
            return;
        }
    }

    /* Strength reduction for division / modulo by 1 or positive power of 2. */
    if ((strcmp(op, "/") == 0 || strcmp(op, "%") == 0) && in->rhs.kind == IRV_IMM) {
        int sh = ssa_pow2_shift(in->rhs.imm);
        if (sh == 0) {
            /* x / 1 == x, x % 1 == 0 */
            if (strcmp(op, "/") == 0)
                emit_load_rax(cb, cx, &in->lhs);
            else
                buf_append(cb, "    xor eax, eax\n");
            if (in->has_result) {
                emit_normalize_int_rax(cb, in->type);
                emit_store_from_rax(cb, cx, in->result.id);
            }
            return;
        }
        if (sh > 0 && is_unsigned) {
            emit_load_rax(cb, cx, &in->lhs);
            if (strcmp(op, "/") == 0) {
                buf_appendf(cb, "    shr rax, %d\n", sh);
            } else {
                long long mask = in->rhs.imm - 1;
                if (mask <= 2147483647LL) {
                    buf_appendf(cb, "    and rax, %lld\n", mask);
                } else {
                    buf_appendf(cb, "    mov rcx, %lld\n    and rax, rcx\n", mask);
                }
            }
            if (in->has_result) {
                emit_normalize_int_rax(cb, in->type);
                emit_store_from_rax(cb, cx, in->result.id);
            }
            return;
        }
        if (sh > 0 && sh <= 31 && !is_unsigned && strcmp(op, "/") == 0) {
            /* Exact signed division toward zero: (x + ((x >> 63) & (2^s - 1))) >> s */
            int save_rdx = cx->abi->is_sysv;
            if (save_rdx)
                buf_append(cb, "    push rdx\n");
            emit_load_rax(cb, cx, &in->lhs);
            buf_append(cb, "    cqo\n");
            buf_appendf(cb, "    and edx, %lld\n", in->rhs.imm - 1);
            buf_append(cb, "    add rax, rdx\n");
            buf_appendf(cb, "    sar rax, %d\n", sh);
            if (save_rdx)
                buf_append(cb, "    pop rdx\n");
            if (in->has_result) {
                emit_normalize_int_rax(cb, in->type);
                emit_store_from_rax(cb, cx, in->result.id);
            }
            return;
        }
    }

    /* Division / modulo use rdx:rax. */
    if (strcmp(op, "/") == 0 || strcmp(op, "%") == 0) {
        int save_rdx = cx->abi->is_sysv;
        if (save_rdx)
            buf_append(cb, "    push rdx\n");
        /* Stage divisor in a frame slot via rax so we never clobber live regs. */
        emit_load_rax(cb, cx, &in->rhs);
        buf_appendf(cb, "    mov qword ptr [rbp - %d], rax\n", div_slot);
        emit_load_rax(cb, cx, &in->lhs);
        if (is_unsigned) {
            buf_append(cb, "    xor edx, edx\n");
            buf_appendf(cb, "    div qword ptr [rbp - %d]\n", div_slot);
        } else {
            buf_append(cb, "    cqo\n");
            buf_appendf(cb, "    idiv qword ptr [rbp - %d]\n", div_slot);
        }
        if (strcmp(op, "%") == 0)
            buf_append(cb, "    mov rax, rdx\n");
        if (save_rdx)
            buf_append(cb, "    pop rdx\n");
        if (in->has_result) {
            emit_normalize_int_rax(cb, in->type);
            emit_store_from_rax(cb, cx, in->result.id);
        }
        return;
    }

    /* General ALU / compare: rax = lhs, then operate with rhs directly when possible. */
    const X64SsaRegBinding *rb = (in->rhs.kind != IRV_IMM) ? find_binding(cx, in->rhs.id) : NULL;
    char rhs_op[64];
    int use_imm =
        (in->rhs.kind == IRV_IMM && in->rhs.imm >= -2147483648LL && in->rhs.imm <= 2147483647LL);
    if (use_imm) {
        snprintf(rhs_op, sizeof(rhs_op), "%lld", in->rhs.imm);
    } else if (rb && rb->phys) {
        snprintf(rhs_op, sizeof(rhs_op), "%s", rb->phys);
    } else if (rb) {
        snprintf(rhs_op, sizeof(rhs_op), "qword ptr [rbp - %d]",
                 cx->spill_base + rb->spill_rbp_off);
    } else {
        /* 64-bit immediate outside signed 32-bit range: stage in frame slot. */
        buf_appendf(cb, "    mov rax, %lld\n", in->rhs.imm);
        buf_appendf(cb, "    mov qword ptr [rbp - %d], rax\n", div_slot);
        snprintf(rhs_op, sizeof(rhs_op), "qword ptr [rbp - %d]", div_slot);
    }

    emit_load_rax(cb, cx, &in->lhs);
    if (setcc) {
        if (use_imm && in->rhs.imm == 0)
            buf_append(cb, "    test rax, rax\n");
        else
            buf_appendf(cb, "    cmp rax, %s\n", rhs_op);
        buf_appendf(cb, "    %s al\n", setcc);
        buf_append(cb, "    movzx rax, al\n");
    } else if (strcmp(op, "+") == 0) {
        buf_appendf(cb, "    add rax, %s\n", rhs_op);
    } else if (strcmp(op, "-") == 0) {
        buf_appendf(cb, "    sub rax, %s\n", rhs_op);
    } else if (strcmp(op, "*") == 0) {
        if (use_imm)
            buf_appendf(cb, "    imul rax, rax, %s\n", rhs_op);
        else
            buf_appendf(cb, "    imul rax, %s\n", rhs_op);
    } else if (strcmp(op, "&") == 0) {
        buf_appendf(cb, "    and rax, %s\n", rhs_op);
    } else if (strcmp(op, "|") == 0) {
        buf_appendf(cb, "    or rax, %s\n", rhs_op);
    } else if (strcmp(op, "^") == 0) {
        buf_appendf(cb, "    xor rax, %s\n", rhs_op);
    }

    if (in->has_result) {
        if (!setcc)
            emit_normalize_int_rax(cb, in->type);
        emit_store_from_rax(cb, cx, in->result.id);
    }
}

static void emit_cast(CodeBuf *cb, const SsaEmitCtx *cx, const SsaInstr *in) {
    VarType src = type_strip_const(in->lhs.type);
    VarType dst = type_strip_const(in->type);
    int src_f = is_float_type(src);
    int dst_f = is_float_type(dst);

    if (src_f && dst_f) {
        if (src == dst) {
            if (in->has_result)
                emit_move_val_to_id(cb, cx, &in->lhs, in->result.id, dst);
            return;
        }
        emit_load_xmm0(cb, cx, &in->lhs);
        if (src == TYPE_F32 && dst == TYPE_F64)
            buf_append(cb, "    cvtss2sd xmm0, xmm0\n");
        else if (src == TYPE_F64 && dst == TYPE_F32)
            buf_append(cb, "    cvtsd2ss xmm0, xmm0\n");
        if (in->has_result)
            emit_store_from_xmm0(cb, cx, in->result.id, dst);
        return;
    }
    if (!src_f && dst_f) {
        emit_load_rax(cb, cx, &in->lhs);
        buf_append(cb, dst == TYPE_F64 ? "    cvtsi2sd xmm0, rax\n" : "    cvtsi2ss xmm0, rax\n");
        if (in->has_result)
            emit_store_from_xmm0(cb, cx, in->result.id, dst);
        return;
    }
    if (src_f && !dst_f) {
        emit_load_xmm0(cb, cx, &in->lhs);
        buf_append(cb, src == TYPE_F64 ? "    cvttsd2si rax, xmm0\n" : "    cvttss2si rax, xmm0\n");
        if (dst == TYPE_BOOL) {
            buf_append(cb, "    test rax, rax\n    setne al\n    movzx rax, al\n");
        } else if (dst == TYPE_I8) {
            buf_append(cb, "    movsx rax, al\n");
        } else if (dst == TYPE_U8) {
            buf_append(cb, "    movzx rax, al\n");
        } else if (dst == TYPE_I16) {
            buf_append(cb, "    movsx rax, ax\n");
        } else if (dst == TYPE_U16) {
            buf_append(cb, "    movzx rax, ax\n");
        } else if (dst == TYPE_I32) {
            buf_append(cb, "    movsxd rax, eax\n");
        } else if (dst == TYPE_U32) {
            buf_append(cb, "    mov eax, eax\n");
        }
        if (in->has_result)
            emit_store_from_rax(cb, cx, in->result.id);
        return;
    }

    emit_load_rax(cb, cx, &in->lhs);
    if (dst == TYPE_BOOL) {
        buf_append(cb, "    test rax, rax\n    setne al\n    movzx rax, al\n");
    } else if (dst == TYPE_I8) {
        buf_append(cb, "    movsx rax, al\n");
    } else if (dst == TYPE_U8) {
        buf_append(cb, "    movzx rax, al\n");
    } else if (dst == TYPE_I16) {
        buf_append(cb, "    movsx rax, ax\n");
    } else if (dst == TYPE_U16) {
        buf_append(cb, "    movzx rax, ax\n");
    } else if (dst == TYPE_I32) {
        buf_append(cb, "    movsxd rax, eax\n");
    } else if (dst == TYPE_U32) {
        buf_append(cb, "    mov eax, eax\n");
    }
    if (in->has_result)
        emit_store_from_rax(cb, cx, in->result.id);
}

static void emit_call(CodeBuf *cb, const SsaEmitCtx *cx, const SsaInstr *in) {
    char sym[160];
    resolve_call_target(cx->prog, cx->be, in, sym, sizeof(sym));

    /* Stage all arguments in frame slots so argument registers never clobber
     * caller-saved physical registers still being read for later arguments. */
    for (int i = 0; i < in->arg_count; i++) {
        int slot_off = cx->call_tmp_base + (i + 1) * 8;
        if (is_float_type(in->args[i].type)) {
            int is_f64 = (type_strip_const(in->args[i].type) == TYPE_F64);
            emit_load_xmm0(cb, cx, &in->args[i]);
            buf_appendf(cb,
                        is_f64 ? "    movsd qword ptr [rbp - %d], xmm0\n"
                               : "    movss dword ptr [rbp - %d], xmm0\n",
                        slot_off);
        } else {
            emit_load_rax(cb, cx, &in->args[i]);
            buf_appendf(cb, "    mov qword ptr [rbp - %d], rax\n", slot_off);
        }
    }

    int gp_idx = 0;
    int xmm_idx = 0;
    int stack_slot = 0;
    for (int i = 0; i < in->arg_count; i++) {
        int slot_off = cx->call_tmp_base + (i + 1) * 8;
        int is_flt = is_float_type(in->args[i].type);
        int is_f64 = (type_strip_const(in->args[i].type) == TYPE_F64);
        /* Match x64_ir.c's internal calling convention: independent gp/xmm counters. */
        if (is_flt) {
            if (xmm_idx < cx->abi->call_max_xmm) {
                buf_appendf(cb,
                            is_f64 ? "    movsd %s, qword ptr [rbp - %d]\n"
                                   : "    movss %s, dword ptr [rbp - %d]\n",
                            cx->abi->call_xmm_regs[xmm_idx++], slot_off);
            } else {
                buf_appendf(cb, "    mov rax, qword ptr [rbp - %d]\n", slot_off);
                buf_appendf(cb, "    mov qword ptr [rsp + %d], rax\n",
                            cx->abi->call_spill_base + (stack_slot++) * 8);
            }
        } else {
            if (gp_idx < cx->abi->call_max_gp) {
                buf_appendf(cb, "    mov %s, qword ptr [rbp - %d]\n",
                            cx->abi->call_gp_regs[gp_idx++], slot_off);
            } else {
                buf_appendf(cb, "    mov rax, qword ptr [rbp - %d]\n", slot_off);
                buf_appendf(cb, "    mov qword ptr [rsp + %d], rax\n",
                            cx->abi->call_spill_base + (stack_slot++) * 8);
            }
        }
    }
    buf_appendf(cb, "    call %s\n", sym);
    if (in->has_result) {
        if (is_float_type(in->type)) {
            emit_store_from_xmm0(cb, cx, in->result.id, in->type);
        } else {
            emit_normalize_int_rax(cb, in->type);
            emit_store_from_rax(cb, cx, in->result.id);
        }
    }
}

static void emit_params(CodeBuf *cb, const SsaEmitCtx *cx) {
    const SsaBlock *entry = &cx->sf->blocks[0];
    int n = cx->fn->param_count;
    if (n <= 0)
        return;

    PCopy stack_copies[16];
    PCopy *copies = (n <= 16) ? stack_copies : malloc((size_t)n * sizeof(PCopy));
    if (!copies)
        return;
    memset(copies, 0, (size_t)n * sizeof(PCopy));

    /* Schedule ABI incoming registers/stack slots -> allocated parameter locations
     * via parallel copy so no live incoming register (including xmm0) is clobbered. */
    int gp_idx = 0;
    int xmm_idx = 0;
    int stack_idx = 0;
    for (int i = 0; i < n; i++) {
        VarType ptype = cx->fn->params[i].type;
        int is_flt = is_float_type(ptype);
        int is_f64 = (type_strip_const(ptype) == TYPE_F64);
        const X64SsaRegBinding *b = find_binding(cx, entry->params[i].value_id);

        PCopyLoc src;
        memset(&src, 0, sizeof(src));
        src.is_float = is_flt;
        src.is_f64 = is_f64;

        /* Match x64_ir.c's internal calling convention: independent gp/xmm counters. */
        if (is_flt) {
            if (xmm_idx < cx->abi->call_max_xmm) {
                src.kind = PC_LOC_PHYS;
                src.reg = cx->abi->call_xmm_regs[xmm_idx++];
            } else if (cx->abi->read_stack_params) {
                src.kind = PC_LOC_CALLER;
                src.off = cx->abi->stack_param_base + (stack_idx++) * 8;
            }
        } else {
            if (gp_idx < cx->abi->max_param_slots) {
                src.kind = PC_LOC_PHYS;
                src.reg = cx->abi->param_regs64[gp_idx++];
            } else if (cx->abi->read_stack_params) {
                src.kind = PC_LOC_CALLER;
                src.off = cx->abi->stack_param_base + (stack_idx++) * 8;
            }
        }

        if (!b || src.kind == PC_LOC_NONE)
            continue;

        copies[i].src = src;
        copies[i].dst.is_float = is_flt || b->is_float;
        copies[i].dst.is_f64 = is_f64;
        if (b->phys) {
            copies[i].dst.kind = PC_LOC_PHYS;
            copies[i].dst.reg = b->phys;
        } else {
            copies[i].dst.kind = PC_LOC_SPILL;
            copies[i].dst.off = cx->spill_base + b->spill_rbp_off;
        }
    }

    emit_parallel_copies(cb, cx, copies, n, 1);
    for (int i = 0; i < n; i++) {
        VarType ptype = cx->fn->params[i].type;
        if (is_float_type(ptype) || !is_narrow_int_type(ptype))
            continue;
        const X64SsaRegBinding *b = find_binding(cx, entry->params[i].value_id);
        if (!b)
            continue;
        if (b->phys) {
            buf_appendf(cb, "    mov rax, %s\n", b->phys);
            emit_normalize_int_rax(cb, ptype);
            buf_appendf(cb, "    mov %s, rax\n", b->phys);
        } else {
            int off = cx->spill_base + b->spill_rbp_off;
            buf_appendf(cb, "    mov rax, qword ptr [rbp - %d]\n", off);
            emit_normalize_int_rax(cb, ptype);
            buf_appendf(cb, "    mov qword ptr [rbp - %d], rax\n", off);
        }
    }
    if (copies != stack_copies)
        free(copies);
}

/* ============================================================
 * ADR-0084 S3 (TC-0376): 4-wide AVX2 (optional FMA) emitter for
 * pure counted f64 additive-reduction loops.
 *
 * Frame layout anchored at 32-byte aligned `rsp` (original saved in `r12`):
 *   [rsp + 0   .. 255]  saved xmm0..xmm15 (16 x 16 bytes)
 *   [rsp + 256]         updated i64 iv
 *   [rsp + 264]         trip count `bound - iv` (8 bytes)
 *   [rsp + 272]         scratch f64 (8 bytes)
 *   [rsp + 288 .. 319]  init iv_vec buffer (4 x f64 = 32 bytes)
 *   [rsp + 320 .. 320 + 32*inv_count - 1]  broadcast invariant f64 slots
 *   [rsp + float_base .. float_base + 32*lit_count - 1]  broadcast float literals
 *   [rsp + ops_base .. ops_base + 32*op_count - 1]  spilled op vector slots
 *
 * Register assignment inside the hot 4-wide loop:
 *   ymm15 = reduction accumulator [acc0, acc1, acc2, acc3]
 *   ymm14 = induction variable vector [iv, iv+1, iv+2, iv+3]
 *   ymm13 = step vector [4.0, 4.0, 4.0, 4.0]
 *   ymm6..ymm12 = first 7 broadcasted invariant f64 values
 *   ymm0..ymm5  = first 6 vector temp results (ymm0..ymm4 double as staging)
 * ============================================================ */

static int parse_xmm_reg_index(const char *phys) {
    if (!phys || phys[0] != 'x' || phys[1] != 'm' || phys[2] != 'm')
        return -1;
    int idx = atoi(phys + 3);
    if (idx >= 0 && idx <= 15)
        return idx;
    return -1;
}

static void vec_format_src_mem_or_reg(const SsaVecLoop *vl, SsaVecSrc src, int inv_base,
                                      int ops_base, int *out_reg, int *out_off) {
    *out_reg = -1;
    *out_off = -1;
    if (src.kind == SSAVEC_SRC_INV) {
        if (src.idx < 7)
            *out_reg = 6 + src.idx;
        else
            *out_off = inv_base + src.idx * 32;
    } else if (src.kind == SSAVEC_SRC_TEMP) {
        if (vl->op_count <= 6 && src.idx < 6)
            *out_reg = src.idx;
        else
            *out_off = ops_base + src.idx * 32;
    } else if (src.kind == SSAVEC_SRC_IV) {
        *out_reg = 14;
    }
}

static int vec_find_lit_slot(const int *lits, int lit_count, int lit_idx) {
    for (int i = 0; i < lit_count; i++) {
        if (lits[i] == lit_idx)
            return i;
    }
    return -1;
}

static int vec_load_src_ymm(CodeBuf *out, const SsaVecLoop *vl, SsaVecSrc src, int scratch_reg,
                            int inv_base, int ops_base, int float_base, const int *lit_ids,
                            int lit_count) {
    if (src.kind == SSAVEC_SRC_FLOAT) {
        int slot = vec_find_lit_slot(lit_ids, lit_count, src.idx);
        buf_appendf(out, "    vmovapd ymm%d, [rsp + %d]\n", scratch_reg, float_base + slot * 32);
        return scratch_reg;
    }
    int r = -1, off = -1;
    vec_format_src_mem_or_reg(vl, src, inv_base, ops_base, &r, &off);
    if (r >= 0)
        return r;
    buf_appendf(out, "    vmovapd ymm%d, [rsp + %d]\n", scratch_reg, off);
    return scratch_reg;
}

static void emit_f64_vec_loop(CodeBuf *out, const SsaEmitCtx *cx, const SsaVecLoop *vl,
                              int *io_label_counter) {
    /* Collect unique float literals used in ops / red_term. */
    int lit_ids[64];
    int lit_count = 0;
    for (int i = 0; i < vl->op_count; i++) {
        SsaVecSrc srcs[3] = {vl->ops[i].a, vl->ops[i].b, vl->ops[i].c};
        for (int j = 0; j < 3; j++) {
            if (srcs[j].kind == SSAVEC_SRC_FLOAT &&
                vec_find_lit_slot(lit_ids, lit_count, srcs[j].idx) < 0 && lit_count < 64) {
                lit_ids[lit_count++] = srcs[j].idx;
            }
        }
    }
    if (vl->red_term.kind == SSAVEC_SRC_FLOAT &&
        vec_find_lit_slot(lit_ids, lit_count, vl->red_term.idx) < 0 && lit_count < 64) {
        lit_ids[lit_count++] = vl->red_term.idx;
    }

    int inv_base = 320;
    int float_base = inv_base + vl->inv_count * 32;
    int ops_base = float_base + lit_count * 32;
    int frame_bytes = ops_base + vl->op_count * 32 + 32;
    frame_bytes = (frame_bytes + 31) & ~31;

    int lbl_loop = (*io_label_counter)++;
    int lbl_skip = (*io_label_counter)++;

    /* Load iv -> r10 and bound -> r11 using scalar cx locations before touching rsp/xmm. */
    SsaValue iv_val;
    memset(&iv_val, 0, sizeof(iv_val));
    iv_val.id = vl->iv_value_id;
    iv_val.type = TYPE_I64;
    iv_val.kind = IRV_TEMP;
    emit_load_rax(out, cx, &iv_val);
    buf_append(out, "    mov r10, rax\n");
    emit_load_rax(out, cx, &vl->bound);
    buf_append(out, "    mov r11, rax\n");

    /* Fast skip if trip count < 4 (signed comparison matching `i < bound`). */
    buf_append(out, "    mov rax, r11\n");
    buf_append(out, "    sub rax, r10\n");
    buf_append(out, "    cmp rax, 4\n");
    buf_appendf(out, "    jl matum_L%d\n", lbl_skip);

    /* Save r12 and establish 32-byte aligned vector scratch area at rsp. */
    buf_append(out, "    push r12\n");
    buf_append(out, "    mov r12, rsp\n");
    buf_appendf(out, "    sub rsp, %d\n", frame_bytes);
    buf_append(out, "    and rsp, -32\n");

    /* Snapshot all xmm0..xmm15 so scalar live values survive bit-exact. */
    for (int r = 0; r < 16; r++)
        buf_appendf(out, "    movdqu [rsp + %d], xmm%d\n", r * 16, r);

    /* Save initial iv in [rsp + 256] and trip count `bound - iv` in [rsp + 264]. */
    buf_append(out, "    mov [rsp + 256], r10\n");
    buf_append(out, "    mov [rsp + 264], rax\n");

    /* Broadcast unique float literals via backend dialect helper into [rsp + float_base + ...]. */
    for (int i = 0; i < lit_count; i++) {
        int li = lit_ids[i];
        if (li >= 0 && li < cx->prog->float_count) {
            const IrLit *lit = &cx->prog->floats[li];
            cx->be->emit_load_float_literal(out, lit->label, lit->is_f64);
            if (!lit->is_f64)
                buf_append(out, "    cvtss2sd xmm0, xmm0\n");
        } else {
            buf_append(out, "    pxor xmm0, xmm0\n");
        }
        buf_append(out, "    movsd qword ptr [rsp + 272], xmm0\n");
        buf_append(out, "    vbroadcastsd ymm0, qword ptr [rsp + 272]\n");
        buf_appendf(out, "    vmovapd [rsp + %d], ymm0\n", float_base + i * 32);
    }

    /* Broadcast invariant f64 params into ymm6..ymm12 (or stack slots for >= 7). */
    for (int i = 0; i < vl->inv_count; i++) {
        const X64SsaRegBinding *b = find_binding(cx, vl->inv_value_ids[i]);
        int dst_r = (i < 7) ? (6 + i) : 0;
        if (b && b->phys) {
            int xr = parse_xmm_reg_index(b->phys);
            buf_appendf(out, "    vbroadcastsd ymm%d, qword ptr [rsp + %d]\n", dst_r, xr * 16);
        } else if (b && b->spill_rbp_off > 0) {
            buf_appendf(out, "    vbroadcastsd ymm%d, qword ptr [rbp - %d]\n", dst_r,
                        cx->spill_base + b->spill_rbp_off);
        } else {
            buf_appendf(out, "    vxorpd ymm%d, ymm%d, ymm%d\n", dst_r, dst_r, dst_r);
        }
        if (i >= 7)
            buf_appendf(out, "    vmovapd [rsp + %d], ymm0\n", inv_base + i * 32);
    }

    /* Initialize ymm14 = [iv+0.0, iv+1.0, iv+2.0, iv+3.0]. */
    for (int lane = 0; lane < 4; lane++) {
        buf_appendf(out, "    lea rax, [r10 + %d]\n", lane);
        buf_append(out, "    vcvtsi2sd xmm0, xmm0, rax\n");
        buf_appendf(out, "    vmovsd qword ptr [rsp + %d], xmm0\n", 288 + lane * 8);
    }
    buf_append(out, "    vmovapd ymm14, [rsp + 288]\n");

    /* Initialize ymm13 = [4.0, 4.0, 4.0, 4.0] and ymm15 = [0.0, 0.0, 0.0, 0.0]. */
    buf_append(out, "    mov eax, 4\n");
    buf_append(out, "    vcvtsi2sd xmm0, xmm0, rax\n");
    buf_append(out, "    vmovsd qword ptr [rsp + 272], xmm0\n");
    buf_append(out, "    vbroadcastsd ymm13, qword ptr [rsp + 272]\n");
    buf_append(out, "    vxorpd ymm15, ymm15, ymm15\n");

    /* Load vector iteration count `rcx = (bound - iv) / 4`, advance `r10 += rcx * 4`. */
    buf_append(out, "    mov rcx, [rsp + 264]\n");
    buf_append(out, "    shr rcx, 2\n");
    buf_append(out, "    lea r10, [r10 + rcx * 4]\n");
    buf_append(out, "    mov [rsp + 256], r10\n");

    /* Hot 4-wide AVX2 loop. */
    buf_appendf(out, "matum_L%d:\n", lbl_loop);
    int use_regs = (vl->op_count <= 6);
    for (int i = 0; i < vl->op_count; i++) {
        const SsaVecOp *op = &vl->ops[i];
        int dst_r = use_regs ? i : 0;
        switch (op->kind) {
        case SSAVEC_OP_CAST_IV:
            buf_appendf(out, "    vmovapd ymm%d, ymm14\n", dst_r);
            break;
        case SSAVEC_OP_NEG: {
            int ar = vec_load_src_ymm(out, vl, op->a, 1, inv_base, ops_base, float_base, lit_ids,
                                      lit_count);
            buf_append(out, "    vxorpd ymm2, ymm2, ymm2\n");
            buf_appendf(out, "    vsubpd ymm%d, ymm2, ymm%d\n", dst_r, ar);
            break;
        }
        case SSAVEC_OP_ADD:
        case SSAVEC_OP_SUB:
        case SSAVEC_OP_MUL:
        case SSAVEC_OP_DIV: {
            const char *mnem = (op->kind == SSAVEC_OP_ADD)   ? "vaddpd"
                               : (op->kind == SSAVEC_OP_SUB) ? "vsubpd"
                               : (op->kind == SSAVEC_OP_MUL) ? "vmulpd"
                                                             : "vdivpd";
            int ar = vec_load_src_ymm(out, vl, op->a, 1, inv_base, ops_base, float_base, lit_ids,
                                      lit_count);
            int br = vec_load_src_ymm(out, vl, op->b, 2, inv_base, ops_base, float_base, lit_ids,
                                      lit_count);
            buf_appendf(out, "    %s ymm%d, ymm%d, ymm%d\n", mnem, dst_r, ar, br);
            break;
        }
        case SSAVEC_OP_FMA: {
            int ar = vec_load_src_ymm(out, vl, op->a, 1, inv_base, ops_base, float_base, lit_ids,
                                      lit_count);
            int br = vec_load_src_ymm(out, vl, op->b, 2, inv_base, ops_base, float_base, lit_ids,
                                      lit_count);
            int cr = vec_load_src_ymm(out, vl, op->c, 3, inv_base, ops_base, float_base, lit_ids,
                                      lit_count);
            int tr = dst_r;
            if (tr == br || tr == cr) {
                buf_appendf(out, "    vmovapd ymm4, ymm%d\n", ar);
                buf_appendf(out, "    vfmadd213pd ymm4, ymm%d, ymm%d\n", br, cr);
                buf_appendf(out, "    vmovapd ymm%d, ymm4\n", dst_r);
            } else {
                if (tr != ar)
                    buf_appendf(out, "    vmovapd ymm%d, ymm%d\n", tr, ar);
                buf_appendf(out, "    vfmadd213pd ymm%d, ymm%d, ymm%d\n", tr, br, cr);
            }
            break;
        }
        }
        if (!use_regs)
            buf_appendf(out, "    vmovapd [rsp + %d], ymm0\n", ops_base + i * 32);
    }

    int tr = vec_load_src_ymm(out, vl, vl->red_term, 0, inv_base, ops_base, float_base, lit_ids,
                              lit_count);
    buf_appendf(out, "    vaddpd ymm15, ymm15, ymm%d\n", tr);
    buf_append(out, "    vaddpd ymm14, ymm14, ymm13\n");
    buf_append(out, "    dec rcx\n");
    buf_appendf(out, "    jnz matum_L%d\n", lbl_loop);

    /* Horizontal reduction of ymm15 -> scalar xmm0, then vzeroupper. */
    buf_append(out, "    vextractf128 xmm1, ymm15, 1\n");
    buf_append(out, "    vaddpd xmm0, xmm15, xmm1\n");
    buf_append(out, "    vunpckhpd xmm1, xmm0, xmm0\n");
    buf_append(out, "    vaddsd xmm0, xmm0, xmm1\n");
    buf_append(out, "    vzeroupper\n");

    /* Accumulate horizontal sum into saved scalar reduction location before restoring xmm regs. */
    const X64SsaRegBinding *rb = find_binding(cx, vl->red_value_id);
    if (rb && rb->phys) {
        int rxr = parse_xmm_reg_index(rb->phys);
        buf_appendf(out, "    addsd xmm0, qword ptr [rsp + %d]\n", rxr * 16);
        buf_appendf(out, "    movsd qword ptr [rsp + %d], xmm0\n", rxr * 16);
    } else if (rb && rb->spill_rbp_off > 0) {
        buf_appendf(out, "    addsd xmm0, qword ptr [rbp - %d]\n",
                    cx->spill_base + rb->spill_rbp_off);
        buf_appendf(out, "    movsd qword ptr [rbp - %d], xmm0\n",
                    cx->spill_base + rb->spill_rbp_off);
    }

    /* Restore xmm0..xmm15, write updated iv, and unwind aligned stack area. */
    for (int r = 0; r < 16; r++)
        buf_appendf(out, "    movdqu xmm%d, [rsp + %d]\n", r, r * 16);
    buf_append(out, "    mov rax, [rsp + 256]\n");
    emit_store_from_rax(out, cx, vl->iv_value_id);
    buf_append(out, "    mov rsp, r12\n");
    buf_append(out, "    pop r12\n");

    buf_appendf(out, "matum_L%d:\n", lbl_skip);
}

int x64_ssa_try_emit_func(CodeBuf *out, const IrProgram *prog, const IrFunc *fn,
                          const SsaProgram *ssa, const SsaFunc *sf, const Backend *be,
                          const BackendAbi *abi, const char *fname, int *io_label_counter,
                          int debug_info, const char *debug_path) {
    int has_call = 0;
    int max_edge_args = 0;
    int max_call_args = 0;
    if (!x64_ssa_func_supported(prog, fn, sf, be, &has_call, &max_edge_args, &max_call_args))
        return 0;

    int gp_budget = abi->alloc_gp_callee_count + abi->alloc_gp_caller_count;
    int fp_budget = abi->alloc_xmm_callee_count + abi->alloc_xmm_caller_count;
    if (gp_budget <= 0)
        gp_budget = 8;
    if (fp_budget <= 0)
        fp_budget = 8;

    SsaRegAllocPlan *plan = ssa_linear_scan_func(sf, ssa->next_value_id, gp_budget, fp_budget);
    if (!plan)
        return 0;
    X64SsaRegAllocMap *map = x64_ssa_map_regalloc(plan, abi);
    if (!map) {
        ssa_free_regalloc_plan(plan);
        return 0;
    }

    int save_bytes = map->save_gp_count * 8 + map->save_xmm_count * 16;
    int spill_bytes = map->spill_slot_count * 8;
    int edge_slots = 1; /* Single scratch slot shared by cycle-break, div, float rhs, 64-bit imm */
    (void)max_edge_args;
    int edge_bytes = edge_slots * 8;
    int call_bytes = max_call_args * 8;
    int outgoing_stack_args =
        (max_call_args > abi->call_max_gp) ? (max_call_args - abi->call_max_gp) * 8 : 0;
    int call_area = has_call ? (abi->call_shadow_space + align16(outgoing_stack_args)) : 0;

    int local_bytes = spill_bytes + edge_bytes + call_bytes + call_area;
    int total_aligned = align16(save_bytes + local_bytes);
    int frame_alloc = total_aligned - save_bytes;

    SsaEmitCtx cx;
    memset(&cx, 0, sizeof(cx));
    cx.map = map;
    cx.be = be;
    cx.abi = abi;
    cx.prog = prog;
    cx.fn = fn;
    cx.sf = sf;
    cx.save_bytes = save_bytes;
    cx.spill_base = save_bytes;
    cx.edge_tmp_base = save_bytes + spill_bytes;
    cx.call_tmp_base = save_bytes + spill_bytes + edge_bytes;
    cx.frame_alloc = frame_alloc;
    cx.label_base = *io_label_counter;
    cx.has_call = has_call;
    cx.debug_info = debug_info;
    cx.debug_path = debug_path;
    cx.last_debug_line = 0;

    int max_blk_id = 0;
    for (int i = 0; i < sf->block_count; i++) {
        if (sf->blocks[i].id > max_blk_id)
            max_blk_id = sf->blocks[i].id;
    }
    *io_label_counter += max_blk_id + 2;

    be->emit_func_label(out, fname);
    buf_append(out, "    push rbp\n    mov rbp, rsp\n");
    x64_ssa_emit_prologue_saves(out, map);
    if (frame_alloc > 0)
        buf_appendf(out, "    sub rsp, %d\n", frame_alloc);

    emit_params(out, &cx);

    /* ADR-0084 S3: analyze pure counted f64 reduction loop when +avx2 is enabled. */
    SsaVecLoop vec_loop;
    memset(&vec_loop, 0, sizeof(vec_loop));
    int has_vec_loop = 0;
    if (g_ssa_target_features & TARGET_FEAT_AVX2) {
        int enable_fma = (g_ssa_target_features & TARGET_FEAT_FMA) ? 1 : 0;
        has_vec_loop = ssa_analyze_f64_vec_loop(sf, enable_fma, &vec_loop);
    }

    for (int b = 0; b < sf->block_count; b++) {
        const SsaBlock *blk = &sf->blocks[b];
        if (b > 0)
            buf_appendf(out, "matum_L%d:\n", block_label_id(&cx, blk->id));

        for (int k = 0; k < blk->instr_count; k++) {
            const SsaInstr *in = &blk->instrs[k];
            if (cx.debug_info)
                x64_emit_debug_line(out, cx.debug_path, in->line, &cx.last_debug_line);
            switch (in->op) {
            case IR_MOVE:
            case IR_LOAD:
                if (in->has_result)
                    emit_move_val_to_id(out, &cx, &in->lhs, in->result.id, in->type);
                break;
            case IR_BINOP:
                emit_binop(out, &cx, in);
                break;
            case IR_UNOP:
                if (is_float_type(in->type)) {
                    int is_f64 = (type_strip_const(in->type) == TYPE_F64);
                    int tmp_slot = cx.edge_tmp_base + 8;
                    emit_load_xmm0(out, &cx, &in->lhs);
                    buf_appendf(out,
                                is_f64 ? "    movsd qword ptr [rbp - %d], xmm0\n"
                                       : "    movss dword ptr [rbp - %d], xmm0\n",
                                tmp_slot);
                    buf_append(out, "    pxor xmm0, xmm0\n");
                    buf_appendf(out,
                                is_f64 ? "    subsd xmm0, qword ptr [rbp - %d]\n"
                                       : "    subss xmm0, dword ptr [rbp - %d]\n",
                                tmp_slot);
                    if (in->has_result)
                        emit_store_from_xmm0(out, &cx, in->result.id, in->type);
                } else {
                    emit_load_rax(out, &cx, &in->lhs);
                    if (strcmp(in->text, "-") == 0)
                        buf_append(out, "    neg rax\n");
                    else if (strcmp(in->text, "~") == 0)
                        buf_append(out, "    not rax\n");
                    else if (strcmp(in->text, "!") == 0)
                        buf_append(out, "    test rax, rax\n    sete al\n    movzx rax, al\n");
                    if (in->has_result) {
                        if (strcmp(in->text, "!") != 0)
                            emit_normalize_int_rax(out, in->type);
                        emit_store_from_rax(out, &cx, in->result.id);
                    }
                }
                break;
            case IR_CAST:
                emit_cast(out, &cx, in);
                break;
            case IR_CALL:
                emit_call(out, &cx, in);
                break;
            default:
                break;
            }
        }

        switch (blk->term.kind) {
        case SSA_TERM_JUMP:
            emit_edge_copies(out, &cx, blk->term.jump_block, blk->term.jump_args,
                             blk->term.jump_arg_count);
            if (has_vec_loop && b == vec_loop.preheader_idx &&
                blk->term.jump_block == vec_loop.hdr_id) {
                emit_f64_vec_loop(out, &cx, &vec_loop, io_label_counter);
            }
            buf_appendf(out, "    jmp matum_L%d\n", block_label_id(&cx, blk->term.jump_block));
            break;
        case SSA_TERM_BRANCH: {
            /* ADR-0084 S2: opportunistic baseline x86-64 cmovne for single-value
             * scalar diamond selects (direct or through an empty forwarding block). */
            int tb = blk->term.then_block;
            int eb = blk->term.else_block;
            int merge = -1;
            const SsaValue *t_val = NULL;
            const SsaValue *e_val = NULL;
            if (tb == eb && blk->term.then_arg_count == 1 && blk->term.else_arg_count == 1) {
                merge = tb;
                t_val = &blk->term.then_args[0];
                e_val = &blk->term.else_args[0];
            } else if (tb >= 0 && tb < sf->block_count && eb >= 0 && eb < sf->block_count) {
                const SsaBlock *tblk = &sf->blocks[tb];
                const SsaBlock *eblk = &sf->blocks[eb];
                if (tblk->term.kind == SSA_TERM_JUMP && tblk->term.jump_block == eb &&
                    tblk->term.jump_arg_count == 1 && blk->term.else_arg_count == 1) {
                    int ok_fwd = 1;
                    int cur_id = tblk->term.jump_args[0].id;
                    for (int k = tblk->instr_count - 1; k >= 0; k--) {
                        const SsaInstr *si = &tblk->instrs[k];
                        if ((si->op == IR_MOVE || si->op == IR_CAST || si->op == IR_STORE ||
                             si->op == IR_LOAD) &&
                            si->has_result && si->result.id == cur_id && !is_float_type(si->type) &&
                            !is_float_type(si->lhs.type) &&
                            type_size(si->type) == type_size(si->lhs.type)) {
                            cur_id = si->lhs.id;
                        } else if (si->has_result && si->result.id == cur_id) {
                            ok_fwd = 0;
                            break;
                        }
                    }
                    if (ok_fwd) {
                        if (tblk->param_count == 1 && blk->term.then_arg_count == 1 &&
                            cur_id == tblk->params[0].value_id) {
                            merge = eb;
                            t_val = &blk->term.then_args[0];
                            e_val = &blk->term.else_args[0];
                        } else if (tblk->instr_count == 0 && tblk->param_count == 0) {
                            merge = eb;
                            t_val = &tblk->term.jump_args[0];
                            e_val = &blk->term.else_args[0];
                        }
                    }
                } else if (eblk->instr_count == 0 && eblk->term.kind == SSA_TERM_JUMP &&
                           eblk->term.jump_block == tb && eblk->term.jump_arg_count == 1 &&
                           blk->term.then_arg_count == 1 && eblk->param_count == 0) {
                    merge = tb;
                    t_val = &blk->term.then_args[0];
                    e_val = &eblk->term.jump_args[0];
                }
            }
            if (merge >= 0 && merge < sf->block_count && t_val && e_val &&
                sf->blocks[merge].param_count == 1 &&
                !is_float_type(sf->blocks[merge].params[0].type) &&
                !is_float_type(blk->term.cond.type) && !is_float_type(t_val->type) &&
                !is_float_type(e_val->type)) {
                buf_append(out, "    sub rsp, 16\n");
                emit_load_rax(out, &cx, e_val);
                buf_append(out, "    mov qword ptr [rsp], rax\n");
                emit_load_rax(out, &cx, t_val);
                buf_append(out, "    mov qword ptr [rsp + 8], rax\n");
                emit_load_rax(out, &cx, &blk->term.cond);
                buf_append(out, "    test rax, rax\n");
                buf_append(out, "    mov rax, qword ptr [rsp]\n");
                buf_append(out, "    mov r11, qword ptr [rsp + 8]\n");
                buf_append(out, "    cmovne rax, r11\n");
                buf_append(out, "    add rsp, 16\n");
                emit_store_from_rax(out, &cx, sf->blocks[merge].params[0].value_id);
                buf_appendf(out, "    jmp matum_L%d\n", block_label_id(&cx, merge));
                break;
            }
            int else_copy_lbl = (*io_label_counter)++;
            emit_load_rax(out, &cx, &blk->term.cond);
            buf_append(out, "    test rax, rax\n");
            buf_appendf(out, "    je matum_L%d\n", else_copy_lbl);
            emit_edge_copies(out, &cx, blk->term.then_block, blk->term.then_args,
                             blk->term.then_arg_count);
            buf_appendf(out, "    jmp matum_L%d\n", block_label_id(&cx, blk->term.then_block));
            buf_appendf(out, "matum_L%d:\n", else_copy_lbl);
            emit_edge_copies(out, &cx, blk->term.else_block, blk->term.else_args,
                             blk->term.else_arg_count);
            buf_appendf(out, "    jmp matum_L%d\n", block_label_id(&cx, blk->term.else_block));
            break;
        }
        case SSA_TERM_RETURN:
            if (blk->term.has_ret_value) {
                if (is_float_type(sf->ret_type))
                    emit_load_xmm0(out, &cx, &blk->term.ret_value);
                else
                    emit_load_rax(out, &cx, &blk->term.ret_value);
            }
            emit_epilogue(out, &cx);
            break;
        case SSA_TERM_UNREACHABLE:
            buf_append(out, "    ud2\n");
            break;
        default:
            break;
        }
    }

    be->emit_func_end(out, fname);

    x64_ssa_free_regalloc_map(map);
    ssa_free_regalloc_plan(plan);
    return 1;
}
