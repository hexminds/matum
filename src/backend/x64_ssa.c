#include "x64_ssa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "x64_common.h"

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
} SsaEmitCtx;

static int align16(int n) { return (n + 15) & ~15; }

static int type_is_int_scalar(VarType t) {
    if (is_string_type(t) || is_float_type(t) || is_128bit_type(t))
        return 0;
    if (type_is_pointer(t) || type_is_ref(t) || type_is_mref(t))
        return 1;
    if (type_is_struct(t) || type_is_enum(t) || type_is_tuple(t))
        return 0;
    return t == TYPE_I8 || t == TYPE_I16 || t == TYPE_I32 || t == TYPE_I64 || t == TYPE_U8 ||
           t == TYPE_U16 || t == TYPE_U32 || t == TYPE_U64 || t == TYPE_BOOL || t == TYPE_CHAR ||
           t == TYPE_RUNE || t == TYPE_VOID || t == TYPE_NEVER || t == TYPE_UNIT;
}

static int ssa_op_supported(const SsaInstr *in) {
    switch (in->op) {
    case IR_MOVE:
    case IR_LOAD:
        return type_is_int_scalar(in->type);
    case IR_BINOP:
        if (!in->text || !type_is_int_scalar(in->type))
            return 0;
        if (in->flags & IRF_FLOAT)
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
        if (!in->text || !type_is_int_scalar(in->type))
            return 0;
        return strcmp(in->text, "-") == 0 || strcmp(in->text, "!") == 0 ||
               strcmp(in->text, "~") == 0;
    case IR_CAST:
        return type_is_int_scalar(in->type) && type_is_int_scalar(in->lhs.type);
    case IR_CALL:
        if (!in->text || !in->text[0])
            return 0;
        if (in->flags & IRF_INDIRECT)
            return 0;
        if (in->has_result && !type_is_int_scalar(in->type))
            return 0;
        for (int i = 0; i < in->arg_count; i++) {
            if (!type_is_int_scalar(in->args[i].type))
                return 0;
            if (in->args[i].kind != IRV_TEMP && in->args[i].kind != IRV_IMM &&
                in->args[i].kind != IRV_LOCAL)
                return 0;
        }
        return 1;
    default:
        return 0;
    }
}

static int ssa_val_operand_supported(const SsaValue *v) {
    if (!type_is_int_scalar(v->type))
        return 0;
    return v->kind == IRV_TEMP || v->kind == IRV_IMM || v->kind == IRV_LOCAL;
}

static int resolve_call_target(const IrProgram *prog, const Backend *be, const SsaInstr *in,
                               char *out, size_t out_size) {
    for (int i = 0; i < prog->func_count; i++) {
        const IrFunc *f = &prog->funcs[i];
        if (f->name && strcmp(f->name, in->text) == 0 &&
            f->sym_overload_index == in->sym_overload_index) {
            if (f->export_name && f->export_name[0]) {
                snprintf(out, out_size, "%s", f->export_name);
            } else {
                be->mangle_func(f->name, f->sym_is_user, f->sym_overloaded, f->sym_overload_index,
                                f->sym_plain_extern, out, out_size);
            }
            return 1;
        }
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
    if (strcmp(fn->name, "main") == 0)
        return 0; /* Keep main's implicit xor eax, eax epilogue on standard path for slice 1 */
    if (!type_is_int_scalar(sf->ret_type))
        return 0;
    if (sf->block_count <= 0)
        return 0;
    if (sf->blocks[0].param_count != fn->param_count)
        return 0;
    for (int i = 0; i < fn->param_count; i++) {
        if (fn->params[i].is_array || !type_is_int_scalar(fn->params[i].type))
            return 0;
    }

    int has_call = 0;
    int max_edge = 0;
    int max_call = 0;

    for (int b = 0; b < sf->block_count; b++) {
        const SsaBlock *blk = &sf->blocks[b];
        for (int p = 0; p < blk->param_count; p++) {
            if (!type_is_int_scalar(blk->params[p].type))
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

static void emit_move_val_to_id(CodeBuf *cb, const SsaEmitCtx *cx, const SsaValue *src,
                                int dst_id) {
    const X64SsaRegBinding *db = find_binding(cx, dst_id);
    if (!db)
        return;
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

static void emit_edge_copies(CodeBuf *cb, const SsaEmitCtx *cx, int target_block_id,
                             const SsaValue *args, int arg_count) {
    const SsaBlock *tb = find_block(cx->sf, target_block_id);
    if (!tb || arg_count <= 0)
        return;
    if (arg_count == 1) {
        emit_move_val_to_id(cb, cx, &args[0], tb->params[0].value_id);
        return;
    }
    /* Snapshot all edge sources into dedicated frame slots to guarantee
     * parallel copy semantics (e.g. swap(a, b) in loops) without clobbering. */
    for (int i = 0; i < arg_count; i++) {
        emit_load_rax(cb, cx, &args[i]);
        buf_appendf(cb, "    mov qword ptr [rbp - %d], rax\n", cx->edge_tmp_base + (i + 1) * 8);
    }
    for (int i = 0; i < arg_count; i++) {
        buf_appendf(cb, "    mov rax, qword ptr [rbp - %d]\n", cx->edge_tmp_base + (i + 1) * 8);
        emit_store_from_rax(cb, cx, tb->params[i].value_id);
    }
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

static void emit_binop(CodeBuf *cb, const SsaEmitCtx *cx, const SsaInstr *in) {
    const char *op = in->text;
    int is_unsigned = (in->flags & IRF_UNSIGNED) != 0;
    const char *setcc = cmp_setcc(op, is_unsigned);
    int div_slot = cx->edge_tmp_base + 8; /* Safe scratch slot if rdx/rcx must be preserved */

    /* Shifts need count in CL; preserve rcx if it may hold a live SysV caller reg. */
    if (strcmp(op, "<<") == 0 || strcmp(op, ">>") == 0) {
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
        if (in->has_result)
            emit_store_from_rax(cb, cx, in->result.id);
        return;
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
        if (in->has_result)
            emit_store_from_rax(cb, cx, in->result.id);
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

    if (in->has_result)
        emit_store_from_rax(cb, cx, in->result.id);
}

static void emit_cast(CodeBuf *cb, const SsaEmitCtx *cx, const SsaInstr *in) {
    emit_load_rax(cb, cx, &in->lhs);
    VarType dst = in->type;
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
        emit_load_rax(cb, cx, &in->args[i]);
        buf_appendf(cb, "    mov qword ptr [rbp - %d], rax\n", cx->call_tmp_base + (i + 1) * 8);
    }
    for (int i = 0; i < in->arg_count; i++) {
        buf_appendf(cb, "    mov rax, qword ptr [rbp - %d]\n", cx->call_tmp_base + (i + 1) * 8);
        if (i < cx->abi->call_max_gp) {
            buf_appendf(cb, "    mov %s, rax\n", cx->abi->call_gp_regs[i]);
        } else {
            int spill_off = cx->abi->call_spill_base + (i - cx->abi->call_max_gp) * 8;
            buf_appendf(cb, "    mov qword ptr [rsp + %d], rax\n", spill_off);
        }
    }
    buf_appendf(cb, "    call %s\n", sym);
    if (in->has_result)
        emit_store_from_rax(cb, cx, in->result.id);
}

static void emit_params(CodeBuf *cb, const SsaEmitCtx *cx) {
    const SsaBlock *entry = &cx->sf->blocks[0];
    for (int i = 0; i < cx->fn->param_count; i++) {
        const X64SsaRegBinding *b = find_binding(cx, entry->params[i].value_id);
        if (!b)
            continue;
        if (i < cx->abi->max_param_slots) {
            const char *preg = cx->abi->param_regs64[i];
            if (b->phys) {
                if (strcmp(b->phys, preg) != 0)
                    buf_appendf(cb, "    mov %s, %s\n", b->phys, preg);
            } else {
                buf_appendf(cb, "    mov qword ptr [rbp - %d], %s\n",
                            cx->spill_base + b->spill_rbp_off, preg);
            }
        } else if (cx->abi->read_stack_params) {
            int caller_off = cx->abi->stack_param_base + (i - cx->abi->max_param_slots) * 8;
            buf_appendf(cb, "    mov rax, qword ptr [rbp + %d]\n", caller_off);
            emit_store_from_rax(cb, cx, entry->params[i].value_id);
        }
    }
}

int x64_ssa_try_emit_func(CodeBuf *out, const IrProgram *prog, const IrFunc *fn,
                          const SsaProgram *ssa, const SsaFunc *sf, const Backend *be,
                          const BackendAbi *abi, const char *fname, int *io_label_counter) {
    int has_call = 0;
    int max_edge_args = 0;
    int max_call_args = 0;
    if (!x64_ssa_func_supported(prog, fn, sf, be, &has_call, &max_edge_args, &max_call_args))
        return 0;

    SsaRegAllocPlan *plan = ssa_linear_scan_func(sf, ssa->next_value_id, 8, 8);
    if (!plan)
        return 0;
    X64SsaRegAllocMap *map = x64_ssa_map_regalloc(plan, abi);
    if (!map) {
        ssa_free_regalloc_plan(plan);
        return 0;
    }

    int save_bytes = map->save_gp_count * 8 + map->save_xmm_count * 16;
    int spill_bytes = map->spill_slot_count * 8;
    int edge_slots = max_edge_args > 0 ? max_edge_args : 1; /* Always >= 1 for 64-bit imm / div */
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

    for (int b = 0; b < sf->block_count; b++) {
        const SsaBlock *blk = &sf->blocks[b];
        if (b > 0)
            buf_appendf(out, "matum_L%d:\n", block_label_id(&cx, blk->id));

        for (int k = 0; k < blk->instr_count; k++) {
            const SsaInstr *in = &blk->instrs[k];
            switch (in->op) {
            case IR_MOVE:
            case IR_LOAD:
                if (in->has_result)
                    emit_move_val_to_id(out, &cx, &in->lhs, in->result.id);
                break;
            case IR_BINOP:
                emit_binop(out, &cx, in);
                break;
            case IR_UNOP:
                emit_load_rax(out, &cx, &in->lhs);
                if (strcmp(in->text, "-") == 0)
                    buf_append(out, "    neg rax\n");
                else if (strcmp(in->text, "~") == 0)
                    buf_append(out, "    not rax\n");
                else if (strcmp(in->text, "!") == 0)
                    buf_append(out, "    test rax, rax\n    sete al\n    movzx rax, al\n");
                if (in->has_result)
                    emit_store_from_rax(out, &cx, in->result.id);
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
            buf_appendf(out, "    jmp matum_L%d\n", block_label_id(&cx, blk->term.jump_block));
            break;
        case SSA_TERM_BRANCH: {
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
            if (blk->term.has_ret_value)
                emit_load_rax(out, &cx, &blk->term.ret_value);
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
