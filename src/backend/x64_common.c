#include "x64_common.h"
#include <stdio.h>
#include <stdlib.h>

int type_size(VarType t) {
    t = type_strip_const(t);
    if (type_is_pointer(t))
        return 8;
    if (type_is_fn(t))
        return 8; /* 函数指针（ADR-0026）：x64 下与指针同宽 */
    switch (t) {
    case TYPE_VOID:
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
        return 8;
    case TYPE_I128:
    case TYPE_U128:
    case TYPE_STRING:
        return 16;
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

int is_string_type(VarType t) { return type_strip_const(t) == TYPE_STRING; }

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
    return t == TYPE_U32 || (t == TYPE_USIZE && type_size(t) == 4);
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
    for (int k = 0; k < sz;) {
        int chunk = sz - k;
        if (chunk >= 8) {
            buf_append(cb, "    mov r10, qword ptr [rax]\n");
            buf_append(cb, "    mov qword ptr [r11], r10\n");
            buf_append(cb, "    add rax, 8\n    add r11, 8\n");
            k += 8;
        } else if (chunk >= 4) {
            buf_append(cb, "    mov r10d, dword ptr [rax]\n");
            buf_append(cb, "    mov dword ptr [r11], r10d\n");
            buf_append(cb, "    add rax, 4\n    add r11, 4\n");
            k += 4;
        } else if (chunk >= 2) {
            buf_append(cb, "    mov r10w, word ptr [rax]\n");
            buf_append(cb, "    mov word ptr [r11], r10w\n");
            buf_append(cb, "    add rax, 2\n    add r11, 2\n");
            k += 2;
        } else {
            buf_append(cb, "    mov r10b, byte ptr [rax]\n");
            buf_append(cb, "    mov byte ptr [r11], r10b\n");
            buf_append(cb, "    inc rax\n    inc r11\n");
            k += 1;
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
