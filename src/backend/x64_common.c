/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "x64_common.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int type_size(VarType t) {
    t = type_strip_const(t);
    if (type_is_pointer(t))
        return 8;
    if (type_is_fn(t))
        return 8; /* 函数指针（ADR-0026）：x64 下与指针同宽 */
    if (type_is_dyn_trait(t))
        return 16; /* dynamic(Trait) 胖指针：{data_ptr, vtable_ptr}（ADR-0077） */
    switch (t) {
    case TYPE_VOID:
    case TYPE_UNIT:
    case TYPE_NEVER:
        return 0;
    case TYPE_BOOL:
    case TYPE_I8:
    case TYPE_U8:
    case TYPE_BYTE:
    case TYPE_CHAR:
        return 1;
    case TYPE_I16:
    case TYPE_U16:
        return 2;
    case TYPE_I32:
    case TYPE_U32:
    case TYPE_F32:
    case TYPE_INT:
        return 4;
    case TYPE_I64:
    case TYPE_U64:
    case TYPE_F64:
    case TYPE_USIZE:
    case TYPE_ISIZE:
    case TYPE_CSTR:
        return 8;
    case TYPE_I128:
    case TYPE_U128:
    case TYPE_STRING:
    case TYPE_STR:
        return 16;
    case TYPE_RUNE:
        return 4;
    case TYPE_ENUM:
        return 4;
    default:
        return 4;
    }
}

/* 带结构体名的尺寸查询：TYPE_STRUCT 需要结构体/类名才能查到真实大小 */
int type_size_named(VarType t, const char *struct_name) {
    if (type_is_struct(t) && struct_name && struct_name[0]) {
        int sz = struct_registry_total_size(struct_name);
        if (sz > 0)
            return sz;
    }
    if (type_is_enum(t) && struct_name && struct_name[0]) {
        EnumDef *edef = enum_registry_lookup(struct_name);
        if (edef && edef->total_size > 0)
            return edef->total_size;
    }
    return type_size(t);
}

int is_string_type(VarType t) {
    VarType b = type_strip_const(t);
    return b == TYPE_STRING || b == TYPE_STR;
}

/* TC-0164：128 位整数在 x64 上占 16 字节，rax=low / rdx=high */
int is_128bit_type(VarType t) {
    t = type_strip_const(t);
    return t == TYPE_I128 || t == TYPE_U128;
}

int is_64bit_type(VarType t) {
    t = type_strip_const(t);
    if (type_is_pointer(t))
        return 1;
    if (type_is_fn(t))
        return 1; /* 函数指针（ADR-0026）：按 64 位整数载入/存储 */
    switch (t) {
    case TYPE_I64:
    case TYPE_U64:
    case TYPE_F64:
    case TYPE_CSTR:
        return 1;
    /* usize/isize 的语义是「指针宽度」，按实际宽度判断，
     * 这样即便将来引入 32 位后端（usize = 4 字节）也不会被当成 64 位处理 */
    case TYPE_USIZE:
    case TYPE_ISIZE:
        return type_size(t) == 8;
    default:
        return 0;
    }
}

int is_float_type(VarType t) {
    t = type_strip_const(t);
    return t == TYPE_F32 || t == TYPE_F64;
}

int is_1byte_type(VarType t) {
    t = type_strip_const(t);
    switch (t) {
    case TYPE_BOOL:
    case TYPE_I8:
    case TYPE_U8:
    case TYPE_BYTE:
    case TYPE_CHAR:
        return 1;
    default:
        return 0;
    }
}

int is_2byte_type(VarType t) {
    return type_strip_const(t) == TYPE_I16 || type_strip_const(t) == TYPE_U16;
}

int is_signed_integer_type(VarType t) {
    t = type_strip_const(t);
    switch (t) {
    case TYPE_INT:
    case TYPE_CHAR:
    case TYPE_I8:
    case TYPE_I16:
    case TYPE_I32:
    case TYPE_I64:
    case TYPE_I128:
    case TYPE_ISIZE:
        return 1;
    default:
        return 0;
    }
}

/* 「无符号 32 位」按宽度判定，而不是只认 TYPE_U32：
 * usize 若与 32 位指针同宽，也归入这一类。 */
int is_unsigned_32_type(VarType t) {
    t = type_strip_const(t);
    return t == TYPE_U32 || t == TYPE_RUNE || (t == TYPE_USIZE && type_size(t) == 4);
}

int is_unsigned_64_type(VarType t) {
    t = type_strip_const(t);
    return t == TYPE_U64 || (t == TYPE_USIZE && type_size(t) == 8);
}

void emit_load_narrow_typed(CodeBuf *cb, VarType type, const char *addr) {
    int is_signed = is_signed_integer_type(type);
    if (type_size(type) == 1)
        buf_appendf(cb, is_signed ? "    movsx rax, byte ptr %s\n" : "    movzx eax, byte ptr %s\n",
                    addr);
    else
        buf_appendf(cb, is_signed ? "    movsx rax, word ptr %s\n" : "    movzx eax, word ptr %s\n",
                    addr);
}

void emit_struct_copy_regs(CodeBuf *cb, int sz) {
    int off = 0;
    while (off < sz) {
        int chunk = sz - off;
        if (chunk >= 8) {
            if (off == 0) {
                buf_append(cb, "    mov r10, qword ptr [rax]\n");
                buf_append(cb, "    mov qword ptr [r11], r10\n");
            } else {
                buf_appendf(cb, "    mov r10, qword ptr [rax + %d]\n", off);
                buf_appendf(cb, "    mov qword ptr [r11 + %d], r10\n", off);
            }
            off += 8;
        } else if (chunk >= 4) {
            if (off == 0) {
                buf_append(cb, "    mov r10d, dword ptr [rax]\n");
                buf_append(cb, "    mov dword ptr [r11], r10d\n");
            } else {
                buf_appendf(cb, "    mov r10d, dword ptr [rax + %d]\n", off);
                buf_appendf(cb, "    mov dword ptr [r11 + %d], r10d\n", off);
            }
            off += 4;
        } else if (chunk >= 2) {
            if (off == 0) {
                buf_append(cb, "    mov r10w, word ptr [rax]\n");
                buf_append(cb, "    mov word ptr [r11], r10w\n");
            } else {
                buf_appendf(cb, "    mov r10w, word ptr [rax + %d]\n", off);
                buf_appendf(cb, "    mov word ptr [r11 + %d], r10w\n", off);
            }
            off += 2;
        } else {
            if (off == 0) {
                buf_append(cb, "    mov r10b, byte ptr [rax]\n");
                buf_append(cb, "    mov byte ptr [r11], r10b\n");
            } else {
                buf_appendf(cb, "    mov r10b, byte ptr [rax + %d]\n", off);
                buf_appendf(cb, "    mov byte ptr [r11 + %d], r10b\n", off);
            }
            off += 1;
        }
    }
}

/* ---- NP-11 S3b / TC-0246：x86-64 ABI 感知的 SSA 物理寄存器映射与溢出槽布局 ---- */

static int x64_find_free_pool_reg(int *end_arr, int count, int cur_start) {
    for (int i = 0; i < count; i++) {
        if (end_arr[i] < cur_start)
            return i;
    }
    return -1;
}

X64SsaRegAllocMap *x64_ssa_map_regalloc(const SsaRegAllocPlan *plan, const BackendAbi *abi) {
    X64SsaRegAllocMap *map = (X64SsaRegAllocMap *)calloc(1, sizeof(X64SsaRegAllocMap));
    if (!map || !plan || !abi)
        return map;

    map->func_name = plan->func_name;
    map->abi_name = abi->is_sysv ? "sysv" : "win64";
    if (plan->interval_count <= 0)
        return map;

    map->bindings =
        (X64SsaRegBinding *)calloc((size_t)plan->interval_count, sizeof(X64SsaRegBinding));
    map->binding_count = plan->interval_count;

    int gp_callee_n = abi->alloc_gp_callee_count;
    int gp_caller_n = abi->alloc_gp_caller_count;
    int xmm_callee_n = abi->alloc_xmm_callee_count;
    int xmm_caller_n = abi->alloc_xmm_caller_count;

    int *gp_callee_end = gp_callee_n > 0 ? (int *)malloc((size_t)gp_callee_n * sizeof(int)) : NULL;
    int *gp_caller_end = gp_caller_n > 0 ? (int *)malloc((size_t)gp_caller_n * sizeof(int)) : NULL;
    int *xmm_callee_end =
        xmm_callee_n > 0 ? (int *)malloc((size_t)xmm_callee_n * sizeof(int)) : NULL;
    int *xmm_caller_end =
        xmm_caller_n > 0 ? (int *)malloc((size_t)xmm_caller_n * sizeof(int)) : NULL;
    unsigned char *gp_callee_used =
        gp_callee_n > 0 ? (unsigned char *)calloc((size_t)gp_callee_n, 1) : NULL;
    unsigned char *xmm_callee_used =
        xmm_callee_n > 0 ? (unsigned char *)calloc((size_t)xmm_callee_n, 1) : NULL;

    for (int i = 0; i < gp_callee_n; i++)
        gp_callee_end[i] = -1;
    for (int i = 0; i < gp_caller_n; i++)
        gp_caller_end[i] = -1;
    for (int i = 0; i < xmm_callee_n; i++)
        xmm_callee_end[i] = -1;
    for (int i = 0; i < xmm_caller_n; i++)
        xmm_caller_end[i] = -1;

    int spill_count = 0;
    for (int i = 0; i < plan->interval_count; i++) {
        const SsaLiveInterval *li = &plan->intervals[i];
        X64SsaRegBinding *b = &map->bindings[i];
        b->value_id = li->value_id;
        b->name = li->name;
        b->is_float = li->is_float;
        b->start = li->start;
        b->end = li->end;
        b->crosses_call = li->crosses_call;
        b->abstract_reg = li->reg;

        if (li->reg < 0) {
            b->spill_rbp_off = (++spill_count) * 8;
            continue;
        }

        const char **callee_regs = li->is_float ? abi->alloc_xmm_callee : abi->alloc_gp_callee;
        int callee_n = li->is_float ? xmm_callee_n : gp_callee_n;
        int *callee_end = li->is_float ? xmm_callee_end : gp_callee_end;
        unsigned char *callee_used = li->is_float ? xmm_callee_used : gp_callee_used;

        const char **caller_regs = li->is_float ? abi->alloc_xmm_caller : abi->alloc_gp_caller;
        int caller_n = li->is_float ? xmm_caller_n : gp_caller_n;
        int *caller_end = li->is_float ? xmm_caller_end : gp_caller_end;

        int picked = -1;
        if (li->crosses_call) {
            picked = x64_find_free_pool_reg(callee_end, callee_n, li->start);
            if (picked >= 0) {
                callee_end[picked] = li->end;
                callee_used[picked] = 1;
                b->phys = callee_regs[picked];
                b->is_callee = 1;
            }
        } else {
            picked = x64_find_free_pool_reg(caller_end, caller_n, li->start);
            if (picked >= 0) {
                caller_end[picked] = li->end;
                b->phys = caller_regs[picked];
                b->is_callee = 0;
            } else {
                picked = x64_find_free_pool_reg(callee_end, callee_n, li->start);
                if (picked >= 0) {
                    callee_end[picked] = li->end;
                    callee_used[picked] = 1;
                    b->phys = callee_regs[picked];
                    b->is_callee = 1;
                }
            }
        }

        if (!b->phys) {
            b->spill_rbp_off = (++spill_count) * 8;
            b->demoted_spill = 1;
            map->demoted_count++;
        }
    }

    if (gp_callee_n > 0) {
        int n = 0;
        for (int i = 0; i < gp_callee_n; i++) {
            if (gp_callee_used[i])
                n++;
        }
        if (n > 0) {
            map->save_gp = (const char **)malloc((size_t)n * sizeof(const char *));
            int w = 0;
            for (int i = 0; i < gp_callee_n; i++) {
                if (gp_callee_used[i])
                    map->save_gp[w++] = abi->alloc_gp_callee[i];
            }
            map->save_gp_count = n;
        }
    }

    if (xmm_callee_n > 0) {
        int n = 0;
        for (int i = 0; i < xmm_callee_n; i++) {
            if (xmm_callee_used[i])
                n++;
        }
        if (n > 0) {
            map->save_xmm = (const char **)malloc((size_t)n * sizeof(const char *));
            int w = 0;
            for (int i = 0; i < xmm_callee_n; i++) {
                if (xmm_callee_used[i])
                    map->save_xmm[w++] = abi->alloc_xmm_callee[i];
            }
            map->save_xmm_count = n;
        }
    }

    map->spill_slot_count = spill_count;
    map->spill_frame_bytes = spill_count > 0 ? (((spill_count * 8) + 15) & ~15) : 0;

    free(gp_callee_end);
    free(gp_caller_end);
    free(xmm_callee_end);
    free(xmm_caller_end);
    free(gp_callee_used);
    free(xmm_callee_used);
    return map;
}

void x64_ssa_free_regalloc_map(X64SsaRegAllocMap *map) {
    if (!map)
        return;
    free(map->bindings);
    free(map->save_gp);
    free(map->save_xmm);
    free(map);
}

void x64_ssa_print_regalloc_map(const SsaProgram *p, const BackendAbi *abi) {
    if (!p || !abi)
        return;
    int gp_budget = abi->alloc_gp_callee_count + abi->alloc_gp_caller_count;
    int fp_budget = abi->alloc_xmm_callee_count + abi->alloc_xmm_caller_count;
    if (gp_budget <= 0)
        gp_budget = 8;
    if (fp_budget <= 0)
        fp_budget = 8;

    for (int fi = 0; fi < p->func_count; fi++) {
        const SsaFunc *f = &p->funcs[fi];
        SsaRegAllocPlan *plan = ssa_linear_scan_func(f, p->next_value_id, gp_budget, fp_budget);
        X64SsaRegAllocMap *map = x64_ssa_map_regalloc(plan, abi);

        printf("func @%s (abi=%s spills=%d spill_frame=%d demoted=%d)\n",
               map->func_name ? map->func_name : "?", map->abi_name, map->spill_slot_count,
               map->spill_frame_bytes, map->demoted_count);

        if (map->save_gp_count > 0 || map->save_xmm_count > 0) {
            printf("  save:");
            for (int i = 0; i < map->save_gp_count; i++)
                printf(" %s", map->save_gp[i]);
            for (int i = 0; i < map->save_xmm_count; i++)
                printf(" %s", map->save_xmm[i]);
            printf("\n");
        }

        for (int i = 0; i < map->binding_count; i++) {
            const X64SsaRegBinding *b = &map->bindings[i];
            printf("  %s [%d..%d] -> ", b->name ? b->name : "?", b->start, b->end);
            if (b->phys) {
                printf("%s (%s)", b->phys, b->is_callee ? "callee-saved" : "caller-saved");
            } else {
                printf("[rbp - %d]%s", b->spill_rbp_off,
                       b->demoted_spill ? " (demoted-spill)" : " (spill)");
            }
            if (b->crosses_call)
                printf(" [crosses_call]");
            printf("\n");
        }

        x64_ssa_free_regalloc_map(map);
        ssa_free_regalloc_plan(plan);
        printf("\n");
    }
}

/* ---- NP-11 S3c / TC-0247：序言/尾声保存恢复助手与优化/分配前后统计 ---- */

void x64_ssa_emit_prologue_saves(CodeBuf *cb, const X64SsaRegAllocMap *map) {
    if (!cb || !map)
        return;
    for (int i = 0; i < map->save_gp_count; i++)
        buf_appendf(cb, "    push %s\n", map->save_gp[i]);
    if (map->save_xmm_count > 0) {
        int xmm_bytes = map->save_xmm_count * 16;
        buf_appendf(cb, "    sub rsp, %d\n", xmm_bytes);
        for (int i = 0; i < map->save_xmm_count; i++)
            buf_appendf(cb, "    movdqu [rsp + %d], %s\n", i * 16, map->save_xmm[i]);
    }
}

void x64_ssa_emit_epilogue_restores(CodeBuf *cb, const X64SsaRegAllocMap *map) {
    if (!cb || !map)
        return;
    if (map->save_xmm_count > 0) {
        int xmm_bytes = map->save_xmm_count * 16;
        for (int i = map->save_xmm_count - 1; i >= 0; i--)
            buf_appendf(cb, "    movdqu %s, [rsp + %d]\n", map->save_xmm[i], i * 16);
        buf_appendf(cb, "    add rsp, %d\n", xmm_bytes);
    }
    for (int i = map->save_gp_count - 1; i >= 0; i--)
        buf_appendf(cb, "    pop %s\n", map->save_gp[i]);
}

X64SsaFuncStat *x64_ssa_collect_stats(const SsaProgram *p, const BackendAbi *abi, int *out_count) {
    if (out_count)
        *out_count = 0;
    if (!p || !abi || p->func_count <= 0)
        return NULL;

    int gp_budget = abi->alloc_gp_callee_count + abi->alloc_gp_caller_count;
    int fp_budget = abi->alloc_xmm_callee_count + abi->alloc_xmm_caller_count;
    if (gp_budget <= 0)
        gp_budget = 8;
    if (fp_budget <= 0)
        fp_budget = 8;

    X64SsaFuncStat *stats = (X64SsaFuncStat *)calloc((size_t)p->func_count, sizeof(X64SsaFuncStat));
    if (!stats)
        return NULL;

    for (int fi = 0; fi < p->func_count; fi++) {
        const SsaFunc *f = &p->funcs[fi];
        X64SsaFuncStat *st = &stats[fi];
        st->func_name = f->name ? f->name : "?";
        st->blocks = f->block_count;
        int total_instrs = 0;
        for (int bi = 0; bi < f->block_count; bi++)
            total_instrs += f->blocks[bi].instr_count;
        st->instrs = total_instrs;
        st->noalias_values = ssa_func_count_noalias(f);
        st->bounds_checks = ssa_func_count_bounds_checks(f);

        SsaRegAllocPlan *plan = ssa_linear_scan_func(f, p->next_value_id, gp_budget, fp_budget);
        X64SsaRegAllocMap *map = x64_ssa_map_regalloc(plan, abi);
        if (map) {
            st->spills = map->spill_slot_count;
            st->spill_frame_bytes = map->spill_frame_bytes;
            st->save_gp_count = map->save_gp_count;
            st->save_xmm_count = map->save_xmm_count;
            st->demoted_count = map->demoted_count;
        }
        x64_ssa_free_regalloc_map(map);
        ssa_free_regalloc_plan(plan);
    }

    if (out_count)
        *out_count = p->func_count;
    return stats;
}

static const X64SsaFuncStat *x64_find_stat(const X64SsaFuncStat *arr, int count, const char *name) {
    if (!arr || !name)
        return NULL;
    for (int i = 0; i < count; i++) {
        if (arr[i].func_name && strcmp(arr[i].func_name, name) == 0)
            return &arr[i];
    }
    return NULL;
}

void x64_ssa_print_stats_diff(const X64SsaFuncStat *before, int before_count,
                              const X64SsaFuncStat *after, int after_count, const BackendAbi *abi) {
    if (!abi)
        return;
    printf("=== SSA STATS (x64 %s) ===\n", abi->is_sysv ? "sysv" : "win64");
    int tot_b0 = 0, tot_b1 = 0;
    int tot_i0 = 0, tot_i1 = 0;
    int tot_s0 = 0, tot_s1 = 0;
    int tot_f0 = 0, tot_f1 = 0;
    int tot_save0 = 0, tot_save1 = 0;
    int tot_noalias = 0, tot_bc0 = 0, tot_bc1 = 0;

    for (int i = 0; i < before_count; i++) {
        const X64SsaFuncStat *b = &before[i];
        const X64SsaFuncStat *a = x64_find_stat(after, after_count, b->func_name);
        int b1 = a ? a->blocks : 0;
        int i1 = a ? a->instrs : 0;
        int s1 = a ? a->spills : 0;
        int f1 = a ? a->spill_frame_bytes : 0;
        int save0 = b->save_gp_count + b->save_xmm_count;
        int save1 = a ? (a->save_gp_count + a->save_xmm_count) : 0;
        int na = a ? a->noalias_values : b->noalias_values;
        int bc0 = b->bounds_checks;
        int bc1 = a ? a->bounds_checks : 0;
        int bc_removed = bc0 - bc1;

        tot_b0 += b->blocks;
        tot_b1 += b1;
        tot_i0 += b->instrs;
        tot_i1 += i1;
        tot_s0 += b->spills;
        tot_s1 += s1;
        tot_f0 += b->spill_frame_bytes;
        tot_f1 += f1;
        tot_save0 += save0;
        tot_save1 += save1;
        tot_noalias += na;
        tot_bc0 += bc0;
        tot_bc1 += bc1;

        if (b->blocks != b1 || b->instrs != i1 || b->spills != s1 || b->spill_frame_bytes != f1 ||
            save0 != save1 || na > 0 || bc0 > 0 || bc1 > 0) {
            printf("func @%s blocks=%d->%d instrs=%d->%d (%+d) spills=%d->%d "
                   "spill_frame=%d->%d (%+d) save=%d->%d noalias_values=%d "
                   "bounds_checks_before=%d bounds_checks_after=%d bounds_checks_removed=%d\n",
                   b->func_name, b->blocks, b1, b->instrs, i1, i1 - b->instrs, b->spills, s1,
                   b->spill_frame_bytes, f1, f1 - b->spill_frame_bytes, save0, save1, na, bc0, bc1,
                   bc_removed);
        }
    }

    printf("TOTAL funcs=%d->%d blocks=%d->%d (%+d) instrs=%d->%d (%+d) "
           "spills=%d->%d (%+d) spill_frame=%d->%d (%+d) save=%d->%d (%+d) "
           "noalias_values=%d bounds_checks_before=%d bounds_checks_after=%d "
           "bounds_checks_removed=%d\n",
           before_count, after_count, tot_b0, tot_b1, tot_b1 - tot_b0, tot_i0, tot_i1,
           tot_i1 - tot_i0, tot_s0, tot_s1, tot_s1 - tot_s0, tot_f0, tot_f1, tot_f1 - tot_f0,
           tot_save0, tot_save1, tot_save1 - tot_save0, tot_noalias, tot_bc0, tot_bc1,
           tot_bc0 - tot_bc1);
}

/* ---- CM-09b：C11 x86-64 局部汇编窥孔优化 ---- */

static int ph_is_gpr64(const char *s, int len) {
    static const char *const regs[] = {
        "rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "rsp",
        "r8",  "r9",  "r10", "r11", "r12", "r13", "r14", "r15",
    };
    for (int i = 0; i < (int)(sizeof(regs) / sizeof(regs[0])); i++) {
        if ((int)strlen(regs[i]) == len && strncmp(s, regs[i], (size_t)len) == 0)
            return 1;
    }
    return 0;
}

static int ph_is_gpr_any(const char *s, int len) {
    static const char *const regs[] = {
        "rax",  "rbx",  "rcx",  "rdx",  "rsi",  "rdi",  "rbp",  "rsp",  "r8",   "r9",   "r10",
        "r11",  "r12",  "r13",  "r14",  "r15",  "eax",  "ebx",  "ecx",  "edx",  "esi",  "edi",
        "ebp",  "esp",  "r8d",  "r9d",  "r10d", "r11d", "r12d", "r13d", "r14d", "r15d", "ax",
        "bx",   "cx",   "dx",   "si",   "di",   "bp",   "sp",   "r8w",  "r9w",  "r10w", "r11w",
        "r12w", "r13w", "r14w", "r15w", "al",   "bl",   "cl",   "dl",   "sil",  "dil",  "bpl",
        "spl",  "r8b",  "r9b",  "r10b", "r11b", "r12b", "r13b", "r14b", "r15b",
    };
    for (int i = 0; i < (int)(sizeof(regs) / sizeof(regs[0])); i++) {
        if ((int)strlen(regs[i]) == len && strncmp(s, regs[i], (size_t)len) == 0)
            return 1;
    }
    return 0;
}

static int ph_is_xmm(const char *s, int len) {
    if (len < 4 || len > 5 || strncmp(s, "xmm", 3) != 0)
        return 0;
    if (len == 4)
        return s[3] >= '0' && s[3] <= '9';
    return s[3] == '1' && s[4] >= '0' && s[4] <= '5';
}

static int ph_contains_lit(const char *t, int len, const char *lit) {
    int n = (int)strlen(lit);
    if (n <= 0 || len < n)
        return 0;
    for (int i = 0; i + n <= len; i++) {
        if (memcmp(t + i, lit, (size_t)n) == 0)
            return 1;
    }
    return 0;
}

static int ph_is_barrier(const char *t, int len) {
    if (len <= 0)
        return 1;
    if (t[len - 1] == ':')
        return 1;
    if (t[0] == ';' || t[0] == '.' || t[0] == 'j' || t[0] == '%')
        return 1;
    if ((len >= 5 && strncmp(t, "call ", 5) == 0) || (len >= 3 && strncmp(t, "ret", 3) == 0) ||
        (len >= 5 && strncmp(t, "lock ", 5) == 0) || (len >= 6 && strncmp(t, "mfence", 6) == 0) ||
        (len >= 6 && strncmp(t, "lfence", 6) == 0) || (len >= 6 && strncmp(t, "sfence", 6) == 0) ||
        (len >= 7 && strncmp(t, "EXTERN ", 7) == 0) ||
        (len >= 7 && strncmp(t, "PUBLIC ", 7) == 0) || (len == 3 && strncmp(t, "END", 3) == 0))
        return 1;
    if (ph_contains_lit(t, len, " PROC") || ph_contains_lit(t, len, " ENDP"))
        return 1;
    return 0;
}

static int ph_parse_binop(const char *t, int len, const char *prefix, const char **dst,
                          int *dst_len, const char **src, int *src_len) {
    int plen = (int)strlen(prefix);
    if (len <= plen || strncmp(t, prefix, (size_t)plen) != 0)
        return 0;
    const char *p = t + plen;
    const char *end = t + len;
    const char *comma = memchr(p, ',', (size_t)(end - p));
    if (!comma)
        return 0;
    const char *d0 = p;
    const char *d1 = comma;
    while (d0 < d1 && (*d0 == ' ' || *d0 == '\t'))
        d0++;
    while (d1 > d0 && (d1[-1] == ' ' || d1[-1] == '\t'))
        d1--;
    const char *s0 = comma + 1;
    const char *s1 = end;
    while (s0 < s1 && (*s0 == ' ' || *s0 == '\t'))
        s0++;
    while (s1 > s0 && (s1[-1] == ' ' || s1[-1] == '\t' || s1[-1] == '\r'))
        s1--;
    if (d0 >= d1 || s0 >= s1)
        return 0;
    *dst = d0;
    *dst_len = (int)(d1 - d0);
    *src = s0;
    *src_len = (int)(s1 - s0);
    return 1;
}

static int ph_is_mem(const char *s, int len) {
    return len > 2 && memchr(s, '[', (size_t)len) != NULL;
}

static int ph_span_eq(const char *a, int alen, const char *b, int blen) {
    return alen == blen && memcmp(a, b, (size_t)alen) == 0;
}

static int ph_contains_reg(const char *mem, int mem_len, const char *reg, int reg_len) {
    for (int i = 0; i + reg_len <= mem_len; i++) {
        if (memcmp(mem + i, reg, (size_t)reg_len) == 0) {
            int before_ok = (i == 0 || !isalnum((unsigned char)mem[i - 1]));
            int after_ok = (i + reg_len == mem_len || !isalnum((unsigned char)mem[i + reg_len]));
            if (before_ok && after_ok)
                return 1;
        }
    }
    return 0;
}

void x64_emit_debug_line(CodeBuf *cb, const char *path, int line, int *io_last_line) {
    if (!cb || !path || !*path || !io_last_line || line <= 0 || line == *io_last_line)
        return;
    char norm[512];
    size_t j = 0;
    for (size_t i = 0; path[i] && j + 1 < sizeof(norm); i++) {
        char ch = path[i];
        if (ch == '\\')
            ch = '/';
        else if (ch == '"')
            continue;
        norm[j++] = ch;
    }
    norm[j] = '\0';
    if (j > 0) {
        buf_appendf(cb, "%%line %d \"%s\"\n", line, norm);
        *io_last_line = line;
    }
}

void x64_peephole_optimize(CodeBuf *cb) {
    if (!cb || !cb->buf || cb->len <= 0)
        return;

    CodeBuf out;
    buf_init(&out);
    if (out.cap < cb->len + 1) {
        char *nb = (char *)realloc(out.buf, (size_t)cb->len + 1);
        if (!nb)
            return;
        out.buf = nb;
        out.cap = cb->len + 1;
    }

    int has_prev = 0;
    int prev_op = 0; /* 1=mov, 2=movsd, 3=movss */
    const char *prev_dst = NULL;
    int prev_dst_len = 0;
    const char *prev_src = NULL;
    int prev_src_len = 0;

    int pos = 0;
    while (pos < cb->len) {
        int line_start = pos;
        while (pos < cb->len && cb->buf[pos] != '\n')
            pos++;
        int line_end = pos;
        int has_nl = (pos < cb->len && cb->buf[pos] == '\n');
        if (has_nl)
            pos++;

        const char *ls = cb->buf + line_start;
        int llen = line_end - line_start;

        const char *t = ls;
        int tlen = llen;
        while (tlen > 0 && (*t == ' ' || *t == '\t')) {
            t++;
            tlen--;
        }
        while (tlen > 0 && (t[tlen - 1] == ' ' || t[tlen - 1] == '\t' || t[tlen - 1] == '\r'))
            tlen--;

        /* Check if this line is a barrier (reset state and copy verbatim). */
        if (ph_is_barrier(t, tlen)) {
            has_prev = 0;
            buf_appendf(&out, "%.*s%s", llen, ls, has_nl ? "\n" : "");
            continue;
        }

        /* Rule 1: Self-move elimination (64-bit GPR or XMM). */
        const char *d = NULL, *s = NULL;
        int dlen = 0, slen = 0;
        int cur_op = 0;
        if (ph_parse_binop(t, tlen, "mov ", &d, &dlen, &s, &slen))
            cur_op = 1;
        else if (ph_parse_binop(t, tlen, "movsd ", &d, &dlen, &s, &slen))
            cur_op = 2;
        else if (ph_parse_binop(t, tlen, "movss ", &d, &dlen, &s, &slen))
            cur_op = 3;
        else if (ph_parse_binop(t, tlen, "movaps ", &d, &dlen, &s, &slen))
            cur_op = 4;

        if (cur_op == 1 && ph_is_gpr64(d, dlen) && ph_span_eq(d, dlen, s, slen))
            continue;
        if ((cur_op == 2 || cur_op == 3 || cur_op == 4) && ph_is_xmm(d, dlen) &&
            ph_span_eq(d, dlen, s, slen))
            continue;

        /* Rule 2: cmp reg, 0 -> test reg, reg */
        const char *cd = NULL, *cs = NULL;
        int cdlen = 0, cslen = 0;
        if (ph_parse_binop(t, tlen, "cmp ", &cd, &cdlen, &cs, &cslen) && ph_is_gpr_any(cd, cdlen) &&
            cslen == 1 && cs[0] == '0') {
            has_prev = 0;
            buf_appendf(&out, "    test %.*s, %.*s%s", cdlen, cd, cdlen, cd, has_nl ? "\n" : "");
            continue;
        }

        /* Rule 3: Redundant store-then-load (mem<-reg; reg<-mem or r64<-r64; r64<-r64). */
        if (cur_op >= 1 && cur_op <= 3 && has_prev && prev_op == cur_op &&
            ((ph_is_mem(prev_dst, prev_dst_len) && !ph_is_mem(prev_src, prev_src_len)) ||
             (cur_op == 1 && ph_is_gpr64(prev_dst, prev_dst_len) &&
              ph_is_gpr64(prev_src, prev_src_len))) &&
            ph_span_eq(d, dlen, prev_src, prev_src_len) &&
            ph_span_eq(s, slen, prev_dst, prev_dst_len)) {
            continue;
        }

        /* Rule 4: Identical consecutive load (only when dst is not modified inside src). */
        if (cur_op >= 1 && cur_op <= 3 && has_prev && prev_op == cur_op && !ph_is_mem(d, dlen) &&
            ph_is_mem(s, slen) && ph_span_eq(d, dlen, prev_dst, prev_dst_len) &&
            ph_span_eq(s, slen, prev_src, prev_src_len) && !ph_contains_reg(s, slen, d, dlen)) {
            continue;
        }

        if (cur_op >= 1 && cur_op <= 3) {
            has_prev = 1;
            prev_op = cur_op;
            prev_dst = d;
            prev_dst_len = dlen;
            prev_src = s;
            prev_src_len = slen;
        } else {
            has_prev = 0;
        }

        buf_appendf(&out, "%.*s%s", llen, ls, has_nl ? "\n" : "");
    }

    free(cb->buf);
    *cb = out;
}
