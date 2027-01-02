/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../ir/ir.h"
#include "../platform/platform.h"
#include "../utils.h"
#include "backend.h"
#include "inline_asm.h"
#include "x64_common.h"
#include "x64_ir.h"
#include "x64_ssa.h"

/*
 * 目标后端：以三地址码（IR）为输入，发射 x86-64 汇编文本。
 *
 * 栈帧模型与旧版 codegen 保持一致：
 *   - 所有局部变量、临时变量都分配在 [rbp - offset] 的栈槽中；
 *   - 整数/指针值使用 rax，浮点值使用 xmm0，String 使用 rax(ptr)+rdx(len)；
 *   - 调用约定由 Backend 描述，本文件不硬编码寄存器名。
 */

static int g_is_library_unit = 0;
static int g_emit_package_publics = 0;
static int g_freestanding = 0;
static int g_win64_tatum = 0;
static int g_user_program = 0;
static int g_debug_info = 0;
static int g_target_features = TARGET_FEAT_SSE2;
static int g_opt_level = 1;
static const SsaProgram *g_ssa_regalloc_prog = NULL;
void x64_emit_set_user_program(int enabled) { g_user_program = enabled; }
void x64_emit_set_debug_info(int enabled) { g_debug_info = enabled ? 1 : 0; }
void x64_emit_set_target_features(int mask) {
    g_target_features = mask;
    x64_ssa_set_target_features(mask);
}
void x64_emit_set_opt_level(int level) { g_opt_level = level; }
void x64_emit_set_ssa_regalloc_program(const SsaProgram *ssa) { g_ssa_regalloc_prog = ssa; }

void x64_emit_set_win64_tatum(int enabled) { g_win64_tatum = enabled; }
static const char *g_freestanding_entry = NULL;

/* ============================================================
 * 栈槽
 * ============================================================ */

typedef struct {
    const char *name;
    int off;     /* 相对 rbp 的负偏移 */
    int len_off; /* String 的 len 偏移 */
    VarType type;
    const char *struct_name;
    int is_array;
    int is_param; /* 数组形参：槽中保存指针 */
    int is_string;
    int is_sret;
    int size;
} Slot;

/* 槽位池条目：一个曾经分配给临时值的栈槽。
 * free_at 是它当前持有者最后一次被读取的指令序号；新临时值只要在自己的
 * 定义位置之前看到 free_at（free_at < def_pos），就可以接管这个槽位。 */
typedef struct {
    int off;
    int size;
    int free_at;
} SlotPoolEntry;

/* 临时值的活跃区间。def_pos / last_use 都是指令序号（从 1 开始），
 * 区间不重叠即可共用槽位。见 TC-0012 的可行性说明。 */
typedef struct {
    const char *name;
    VarType type;
    const char *struct_name;
    int is_string;
    int def_pos;
    int last_use;
    int seen;
} TempLive;

typedef struct {
    Slot *slots;
    int count;
    int cap;
    /* 可复用槽位池（TC-0012）。每个条目记录一个由临时值占据的槽位、
     * 它的字节大小，以及它的持有者何时死亡（free_at = 最后使用的指令序号）。
     * 只有 size 相同、且 free_at < 新临时值的定义位置时才能复用。 */
    SlotPoolEntry *pool;
    int pool_count;
    int pool_cap;
    /* 临时值的活跃区间，按 ##tN 的 N 直接索引（编号单调递增，天然按定义排序） */
    TempLive *tmps;
    int tmps_cap;
    int stack_size;
    IrFunc *fn;
    const IrProgram *prog;
    CodeBuf *cb;
    int last_debug_line;
    int error;
} EmitCtx;

static const Backend *g_be = NULL;
/* 输入文件路径：内联汇编渲染器的诊断需要它（形状同 TC-0013/TC-0014）。 */
static const char *g_emit_path = NULL;
/* 内联汇编渲染失败标记；x64_emit_program 入口清零。 */
static int g_emit_error = 0;
/* 当前目标方言。MSVC 的栈按需提交（guard page 逐页扩展），一次性
 * `sub rsp, N` 跳过整页会让深处写入落进未提交页而触发 AV；
 * Linux 由内核在缺页时扩展栈，不需要探测。 */
static CodegenTarget g_target = CODEGEN_MASM;
/* 栈探测标签的全局计数器（同 g_extra_label，保证跨函数唯一）。 */
static int g_probe_label = 0;
/* 汇编层辅助标签（UTF-8 编码、清零循环）的全局计数器，
 * 保证跨函数唯一（GAS 的标号作用域是文件级）。 */
static int g_extra_label = 0;

static Slot *slot_find(EmitCtx *cx, const char *name) {
    for (int i = 0; i < cx->count; i++) {
        if (strcmp(cx->slots[i].name, name) == 0)
            return &cx->slots[i];
    }
    return NULL;
}

static int align_to(int n, int a) { return (n + a - 1) & ~(a - 1); }

static int slot_size_for(VarType type, const char *struct_name, int is_string, int is_array,
                         int is_param, int array_size) {
    if (is_string)
        return 16;
    if (is_array) {
        if (is_param)
            return 8;
        int elem = struct_name && (type_is_struct(type) || type_is_enum(type))
                       ? type_size_named(type, struct_name)
                       : type_size(type);
        return elem * (array_size > 0 ? array_size : 1);
    }
    if (type_is_struct(type) || type_is_enum(type))
        return type_size_named(type, struct_name);
    return type_size(type);
}

/* 建一条槽位记录。调用方负责保证名字未出现过。 */
static Slot *slot_record(EmitCtx *cx, const char *name, int size, int off) {
    if (cx->count >= cx->cap) {
        cx->cap = cx->cap ? cx->cap * 2 : 32;
        cx->slots = (Slot *)realloc(cx->slots, sizeof(Slot) * cx->cap);
    }
    Slot *s = &cx->slots[cx->count++];
    memset(s, 0, sizeof(*s));
    s->name = name;
    s->size = size;
    s->off = off;
    s->len_off = off + 8;
    return s;
}

/* ADR-0049 D4：struct 变量/struct 数组槽位按其 total_align（≤16）对齐。 */
static int slot_struct_align(VarType type, const char *struct_name, int is_string) {
    if (is_128bit_type(type))
        return 16;
    if (is_string || type_is_pointer(type) || !type_is_struct(type_strip_const(type)) ||
        !struct_name)
        return 1;
    StructDef *def = struct_registry_lookup(struct_name);
    int a = def ? def->total_align : 1;
    if (a < 1)
        a = 1;
    if (a > 16)
        a = 16;
    return a;
}

/* 全程存活的槽位（参数、sret、local_decl）：从帧顶依次追加，不参与复用。 */
static Slot *slot_add(EmitCtx *cx, const char *name, VarType type, const char *struct_name,
                      int is_array, int is_param, int is_string, int array_size, int is_sret) {
    Slot *existing = slot_find(cx, name);
    if (existing)
        return existing;

    int size =
        is_sret ? 8 : slot_size_for(type, struct_name, is_string, is_array, is_param, array_size);
    size = align_to(size, 8);
    if (size < 8)
        size = 8;
    if (!is_sret)
        cx->stack_size = align_to(cx->stack_size, slot_struct_align(type, struct_name, is_string));
    cx->stack_size += size;
    Slot *s = slot_record(cx, name, size, -cx->stack_size);
    s->type = type;
    s->struct_name = struct_name;
    s->is_array = is_array;
    s->is_param = is_param;
    s->is_string = is_string;
    s->is_sret = is_sret;
    return s;
}

/* 临时值的槽位（TC-0012）：优先接管「持有者已死亡」的同 size 槽位，
 * 否则在帧顶新开一个。def_pos / last_use 是活跃区间端点（指令序号）。
 *
 * 复用只发生在 size 完全相同的槽位之间：String 占 16 字节（ptr + len 两槽）、
 * struct 值槽可能是几十字节，和 8 字节标量混用会破坏各自的语义。 */
static Slot *slot_add_reusable(EmitCtx *cx, const char *name, VarType type, const char *struct_name,
                               int is_string, int def_pos, int last_use) {
    Slot *existing = slot_find(cx, name);
    if (existing)
        return existing;

    int size = slot_size_for(type, struct_name, is_string, 0, 0, 0);
    size = align_to(size, 8);
    if (size < 8)
        size = 8;

    int salign = slot_struct_align(type, struct_name, is_string);
    int off = 0;
    int reused = 0;
    if (salign <= 8) {
        for (int i = 0; i < cx->pool_count; i++) {
            if (cx->pool[i].size == size && cx->pool[i].free_at < def_pos) {
                off = cx->pool[i].off;
                cx->pool[i].free_at = last_use;
                reused = 1;
                break;
            }
        }
    }
    if (!reused) {
        cx->stack_size = align_to(cx->stack_size, salign);
        cx->stack_size += size;
        off = -cx->stack_size;
        if (salign <= 8) {
            if (cx->pool_count >= cx->pool_cap) {
                cx->pool_cap = cx->pool_cap ? cx->pool_cap * 2 : 64;
                cx->pool = (SlotPoolEntry *)realloc(cx->pool,
                                                    sizeof(SlotPoolEntry) * (size_t)cx->pool_cap);
            }
            cx->pool[cx->pool_count].off = off;
            cx->pool[cx->pool_count].size = size;
            cx->pool[cx->pool_count].free_at = last_use;
            cx->pool_count++;
        }
    }

    Slot *s = slot_record(cx, name, size, off);
    s->type = type;
    s->struct_name = struct_name;
    s->is_string = is_string;
    return s;
}

/* ============================================================
 * 操作数载入 / 存储
 * ============================================================ */

static const char *gp32(VarType t);
static const char *gp64(VarType t);

static const IrGlobal *find_ir_global(const IrProgram *prog, const char *name) {
    if (!prog || !name)
        return NULL;
    for (int i = 0; i < prog->global_count; i++) {
        const IrGlobal *g = &prog->globals[i];
        if (strcmp(g->name, name) == 0)
            return g;
    }
    return NULL;
}

static int global_is_extern_link(const IrProgram *prog, const char *name) {
    const IrGlobal *g = find_ir_global(prog, name);
    return (g && g->is_extern) ? 1 : 0;
}

static void resolve_func_link_name(const char *export_name, const char *name, int is_user,
                                   int overloaded, int overload_index, int is_plain_extern,
                                   char *out, size_t out_size) {
    if (export_name && export_name[0]) {
        snprintf(out, out_size, "%s", export_name);
        return;
    }
    g_be->mangle_func(name, is_user, overloaded, overload_index, is_plain_extern, out, out_size);
}

static void resolve_global_link_name(const IrProgram *prog, const char *name, char *out, size_t n) {
    const IrGlobal *g = find_ir_global(prog, name);
    if (g && g->export_name && g->export_name[0]) {
        snprintf(out, n, "%s", g->export_name);
        return;
    }
    if (g && g->is_extern) {
        snprintf(out, n, "%s", name);
        return;
    }
    g_be->mangle_global(name, out, n);
}

static void mangle_global_name(EmitCtx *cx, const char *name, char *out, size_t n) {
    resolve_global_link_name(cx->prog, name, out, n);
}

static void emit_load_scalar(EmitCtx *cx, IrOperand op) {
    CodeBuf *cb = cx->cb;
    switch (op.kind) {
    case IRV_IMM:
        if (is_128bit_type(op.type)) {
            if (op.imm == 0 && op.imm_hi == 0) {
                buf_append(cb, "    xor eax, eax\n    xor edx, edx\n");
            } else {
                buf_appendf(cb, "    mov rax, %lld\n", op.imm);
                buf_appendf(cb, "    mov rdx, %lld\n", op.imm_hi);
            }
        } else if (op.imm == 0) {
            buf_append(cb, "    xor eax, eax\n");
        } else if (op.imm > 2147483647LL || op.imm < -2147483648LL ||
                   (op.imm < 0 && is_64bit_type(op.type))) {
            buf_appendf(cb, "    mov rax, %lld\n", op.imm);
        } else {
            buf_appendf(cb, "    mov eax, %lld\n", op.imm);
        }
        break;
    case IRV_STR: {
        const char *label = cx->prog->strings[op.lit_index].label;
        g_be->emit_symbol_lea(cb, "rax", label);
        buf_appendf(cb, "    mov edx, %d\n", cx->prog->strings[op.lit_index].len);
        break;
    }
    case IRV_CSTR: {
        const char *label = cx->prog->strings[op.lit_index].label;
        g_be->emit_symbol_lea(cb, "rax", label);
        break;
    }
    case IRV_FLOAT: {
        const IrLit *lit = &cx->prog->floats[op.lit_index];
        g_be->emit_load_float_literal(cb, lit->label, lit->is_f64);
        break;
    }
    case IRV_TEMP:
    case IRV_LOCAL: {
        Slot *s = slot_find(cx, op.name);
        if (!s) {
            buf_append(cb, "    xor eax, eax\n");
            break;
        }
        if (s->is_string || is_string_type(op.type) || is_128bit_type(op.type)) {
            buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", s->off);
            buf_appendf(cb, "    mov rdx, qword ptr [rbp %d]\n", s->len_off);
        } else if (s->is_array) {
            if (s->is_param)
                buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", s->off);
            else
                buf_appendf(cb, "    lea rax, [rbp %d]\n", s->off);
        } else if (type_is_pointer(op.type) || is_64bit_type(op.type)) {
            buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", s->off);
        } else if (is_1byte_type(op.type) || is_2byte_type(op.type)) {
            char addr[64];
            snprintf(addr, sizeof(addr), "[rbp %d]", s->off);
            emit_load_narrow_typed(cb, op.type, addr);
        } else {
            buf_appendf(cb, "    mov eax, dword ptr [rbp %d]\n", s->off);
        }
        break;
    }
    case IRV_GLOBAL: {
        char sym[128];
        mangle_global_name(cx, op.name, sym, sizeof(sym));
        if (op.is_string) {
            g_be->emit_load_global_string(cb, sym);
        } else if (op.is_array) {
            g_be->emit_symbol_lea(cb, "rax", sym);
        } else {
            g_be->emit_load_global(cb, sym, op.type);
        }
        break;
    }
    default:
        buf_append(cb, "    xor eax, eax\n");
        break;
    }
}

static void emit_store_scalar(EmitCtx *cx, IrOperand dst) {
    CodeBuf *cb = cx->cb;
    switch (dst.kind) {
    case IRV_TEMP:
    case IRV_LOCAL: {
        Slot *s = slot_find(cx, dst.name);
        if (!s) {
            break;
        }
        if (s->is_string || is_string_type(dst.type) || is_128bit_type(dst.type)) {
            buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", s->off);
            buf_appendf(cb, "    mov qword ptr [rbp %d], rdx\n", s->len_off);
        } else if (type_is_pointer(dst.type) || is_64bit_type(dst.type)) {
            buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", s->off);
        } else if (is_1byte_type(dst.type)) {
            buf_appendf(cb, "    mov byte ptr [rbp %d], al\n", s->off);
        } else if (is_2byte_type(dst.type)) {
            buf_appendf(cb, "    mov word ptr [rbp %d], ax\n", s->off);
        } else {
            buf_appendf(cb, "    mov dword ptr [rbp %d], eax\n", s->off);
        }
        break;
    }
    case IRV_GLOBAL: {
        char sym[128];
        mangle_global_name(cx, dst.name, sym, sizeof(sym));
        if (dst.is_string)
            g_be->emit_store_global_string(cb, sym);
        else
            g_be->emit_store_global(cb, sym, dst.type);
        break;
    }
    default:
        break;
    }
}

static void emit_store_string_zero(EmitCtx *cx, IrOperand dst) {
    CodeBuf *cb = cx->cb;
    if (dst.kind == IRV_LOCAL || dst.kind == IRV_TEMP) {
        Slot *s = slot_find(cx, dst.name);
        if (!s)
            return;
        buf_appendf(cb, "    mov qword ptr [rbp %d], 0\n", s->off);
        buf_appendf(cb, "    mov qword ptr [rbp %d], 0\n", s->len_off);
    } else if (dst.kind == IRV_GLOBAL) {
        char sym[128];
        mangle_global_name(cx, dst.name, sym, sizeof(sym));
        buf_append(cb, "    xor eax, eax\n    xor edx, edx\n");
        g_be->emit_store_global_string(cb, sym);
    }
}

static void emit_load_float(EmitCtx *cx, IrOperand op) {
    CodeBuf *cb = cx->cb;
    int is_f64 = op.type == TYPE_F64;
    switch (op.kind) {
    case IRV_FLOAT: {
        const IrLit *lit = &cx->prog->floats[op.lit_index];
        g_be->emit_load_float_literal(cb, lit->label, lit->is_f64);
        break;
    }
    case IRV_TEMP:
    case IRV_LOCAL: {
        Slot *s = slot_find(cx, op.name);
        if (!s) {
            buf_append(cb, "    pxor xmm0, xmm0\n");
            break;
        }
        buf_appendf(cb,
                    is_f64 ? "    movsd xmm0, qword ptr [rbp %d]\n"
                           : "    movss xmm0, dword ptr [rbp %d]\n",
                    s->off);
        break;
    }
    case IRV_GLOBAL: {
        char sym[128];
        mangle_global_name(cx, op.name, sym, sizeof(sym));
        g_be->emit_load_global_float(cb, sym, is_f64);
        break;
    }
    case IRV_IMM:
        buf_append(cb, "    pxor xmm0, xmm0\n");
        break;
    default:
        buf_append(cb, "    pxor xmm0, xmm0\n");
        break;
    }
}

static void emit_store_float(EmitCtx *cx, IrOperand dst, int is_f64) {
    CodeBuf *cb = cx->cb;
    if (dst.kind == IRV_TEMP || dst.kind == IRV_LOCAL) {
        Slot *s = slot_find(cx, dst.name);
        if (!s)
            return;
        buf_appendf(cb,
                    is_f64 ? "    movsd qword ptr [rbp %d], xmm0\n"
                           : "    movss dword ptr [rbp %d], xmm0\n",
                    s->off);
    } else if (dst.kind == IRV_GLOBAL) {
        char sym[128];
        mangle_global_name(cx, dst.name, sym, sizeof(sym));
        g_be->emit_store_global_float(cb, sym, is_f64);
    }
}

static void emit_store_result(EmitCtx *cx, IrOperand dst, VarType type) {
    if (type == TYPE_VOID || type == TYPE_UNIT || type == TYPE_NEVER)
        return;
    if (is_string_type(type))
        emit_store_scalar(cx, dst);
    else if (is_float_type(type))
        emit_store_float(cx, dst, type == TYPE_F64);
    else
        emit_store_scalar(cx, dst);
}

static void emit_load_result(EmitCtx *cx, IrOperand src, VarType type) {
    if (is_string_type(type))
        emit_load_scalar(cx, src);
    else if (is_float_type(type))
        emit_load_float(cx, src);
    else
        emit_load_scalar(cx, src);
}

/* 载入变量的地址到 rax */
static void emit_address_of(EmitCtx *cx, const IrInstr *in) {
    CodeBuf *cb = cx->cb;
    IrOperand place = in->a;
    if (place.kind == IRV_LOCAL || place.kind == IRV_TEMP) {
        Slot *s = slot_find(cx, place.name);
        if (!s) {
            buf_append(cb, "    xor eax, eax\n");
            return;
        }
        if (s->is_string) {
            buf_appendf(cb, "    lea rax, [rbp %d]\n", s->off);
        } else if (s->is_array) {
            if (s->is_param)
                buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", s->off);
            else
                buf_appendf(cb, "    lea rax, [rbp %d]\n", s->off);
        } else {
            buf_appendf(cb, "    lea rax, [rbp %d]\n", s->off);
        }
    } else if (place.kind == IRV_GLOBAL) {
        char sym[128];
        mangle_global_name(cx, place.name, sym, sizeof(sym));
        g_be->emit_symbol_lea(cb, "rax", sym);
    } else if (place.kind == IRV_FUNC) {
        char fname[160];
        resolve_func_link_name(in->sym_export_name, in->sym_name ? in->sym_name : "?",
                               in->sym_is_user, in->sym_overloaded, in->sym_overload_index,
                               in->sym_plain_extern, fname, sizeof(fname));
        g_be->emit_symbol_lea(cb, "rax", fname);
    } else {
        buf_append(cb, "    xor eax, eax\n");
    }
}

/* 数组基址载入 rdx */
static void emit_array_base(EmitCtx *cx, IrOperand place) {
    CodeBuf *cb = cx->cb;
    if (place.kind == IRV_LOCAL || place.kind == IRV_TEMP) {
        Slot *s = slot_find(cx, place.name);
        if (!s) {
            buf_append(cb, "    xor edx, edx\n");
            return;
        }
        if (s->is_string || place.is_string)
            buf_appendf(cb, "    mov rdx, qword ptr [rbp %d]\n", s->off);
        else if (s->is_array) {
            if (s->is_param)
                buf_appendf(cb, "    mov rdx, qword ptr [rbp %d]\n", s->off);
            else
                buf_appendf(cb, "    lea rdx, [rbp %d]\n", s->off);
        } else if (type_is_pointer(s->type)) {
            buf_appendf(cb, "    mov rdx, qword ptr [rbp %d]\n", s->off);
        } else {
            buf_appendf(cb, "    lea rdx, [rbp %d]\n", s->off);
        }
    } else if (place.kind == IRV_GLOBAL) {
        char sym[128];
        mangle_global_name(cx, place.name, sym, sizeof(sym));
        if (place.is_string)
            g_be->emit_load_global_string_ptr(cb, sym);
        else
            g_be->emit_symbol_lea(cb, "rdx", sym);
    } else {
        buf_append(cb, "    xor edx, edx\n");
    }
}

/* 间接载入：地址已在 rax */
static void emit_load_indirect(EmitCtx *cx, VarType type) {
    CodeBuf *cb = cx->cb;
    if (is_128bit_type(type)) {
        buf_append(cb, "    mov rdx, qword ptr [rax + 8]\n    mov rax, qword ptr [rax]\n");
    } else if (is_string_type(type)) {
        buf_append(cb, "    mov rdx, qword ptr [rax + 8]\n");
        buf_append(cb, "    mov rax, qword ptr [rax]\n");
    } else if (is_float_type(type)) {
        buf_appendf(cb, type == TYPE_F64 ? "    movsd xmm0, qword ptr [rax]\n"
                                         : "    movss xmm0, dword ptr [rax]\n");
    } else if (is_1byte_type(type) || is_2byte_type(type)) {
        emit_load_narrow_typed(cb, type, "[rax]");
    } else if (is_64bit_type(type) || type_is_pointer(type)) {
        buf_append(cb, "    mov rax, qword ptr [rax]\n");
    } else {
        buf_append(cb, "    mov eax, dword ptr [rax]\n");
    }
}

/* ============================================================
 * 算术/转换辅助（与旧 codegen 语义保持一致）
 * ============================================================ */

static void emit_integer_extension(CodeBuf *cb, VarType type) {
    if (!type_is_integer(type) || !is_signed_integer_type(type))
        return;
    if (type_size(type) == 1)
        buf_append(cb, "    movsx rax, al\n");
    else if (type_size(type) == 2)
        buf_append(cb, "    movsx rax, ax\n");
    else if (type_size(type) == 4)
        buf_append(cb, "    movsxd rax, eax\n");
}

static void emit_integer_cast_conversion(CodeBuf *cb, VarType source_type, VarType target_type) {
    int size = type_size(target_type);
    int target_signed = is_signed_integer_type(target_type);
    if (size == 1)
        buf_append(cb, target_signed ? "    movsx rax, al\n" : "    movzx eax, al\n");
    else if (size == 2)
        buf_append(cb, target_signed ? "    movsx rax, ax\n" : "    movzx eax, ax\n");
    else if (size == 4)
        buf_append(cb, target_signed ? "    movsxd rax, eax\n" : "    mov eax, eax\n");
    else
        emit_integer_extension(cb, source_type);
}

static void emit_float_to_integer_cast(CodeBuf *cb, VarType source_type, VarType target_type) {
    const char *instruction = source_type == TYPE_F64 ? "cvttsd2si" : "cvttss2si";
    int size = type_size(target_type);
    if (size == 8) {
        buf_appendf(cb, "    %s rax, xmm0\n", instruction);
        return;
    }
    buf_appendf(cb, "    %s eax, xmm0\n", instruction);
    if (size == 1)
        buf_append(cb, is_signed_integer_type(target_type) ? "    movsx rax, al\n"
                                                           : "    movzx eax, al\n");
    else if (size == 2)
        buf_append(cb, is_signed_integer_type(target_type) ? "    movsx rax, ax\n"
                                                           : "    movzx eax, ax\n");
    else if (is_signed_integer_type(target_type))
        buf_append(cb, "    movsxd rax, eax\n");
    else
        buf_append(cb, "    mov eax, eax\n");
}

static void emit_assign_conversion(CodeBuf *cb, VarType expr_type, VarType target_type) {
    if (is_float_type(expr_type)) {
        if (!is_float_type(target_type))
            emit_float_to_integer_cast(cb, expr_type, target_type);
        return;
    }
    if (is_float_type(target_type))
        return;
    if (!is_64bit_type(target_type) || !type_is_integer(expr_type))
        return;
    emit_integer_extension(cb, expr_type);
}

static void emit_call_arg_conversion(CodeBuf *cb, VarType actual_type, VarType expected_type) {
    if (actual_type == expected_type)
        return;
    if (is_float_type(actual_type) && is_float_type(expected_type)) {
        if (actual_type == TYPE_F32)
            buf_append(cb, "    cvtss2sd xmm0, xmm0\n");
        else
            buf_append(cb, "    cvtsd2ss xmm0, xmm0\n");
    } else if (is_float_type(actual_type) && type_is_integer(expected_type)) {
        const char *instruction = actual_type == TYPE_F64 ? "cvttsd2si" : "cvttss2si";
        const char *destination = type_size(expected_type) == 8 ? "rax" : "eax";
        buf_appendf(cb, "    %s %s, xmm0\n", instruction, destination);
    } else if (type_is_integer(actual_type) && is_float_type(expected_type)) {
        const char *instruction = expected_type == TYPE_F64 ? "cvtsi2sd" : "cvtsi2ss";
        const char *source = type_size(actual_type) == 8 ? "rax" : "eax";
        buf_appendf(cb, "    %s xmm0, %s\n", instruction, source);
    } else if (type_is_integer(actual_type) && type_is_integer(expected_type) &&
               type_size(expected_type) == 8 && type_size(actual_type) < 8) {
        emit_integer_extension(cb, actual_type);
    }
}

static void emit_to_float_conversion(CodeBuf *cb, VarType src, VarType dst) {
    if (!is_float_type(dst) || src == dst)
        return;
    if (type_is_enum(src) || type_is_integer(src)) {
        int wide = type_size(src) == 8 || (type_is_integer(src) && !is_signed_integer_type(src));
        buf_appendf(cb, "    %s xmm0, %s\n", dst == TYPE_F64 ? "cvtsi2sd" : "cvtsi2ss",
                    wide ? "rax" : "eax");
    } else if (src == TYPE_F64 && dst == TYPE_F32) {
        buf_append(cb, "    cvtsd2ss xmm0, xmm0\n");
    } else if (src == TYPE_F32 && dst == TYPE_F64) {
        buf_append(cb, "    cvtss2sd xmm0, xmm0\n");
    }
}

/* ============================================================
 * 指令发射
 * ============================================================ */

static void emit_truth_test(EmitCtx *cx, VarType type) {
    CodeBuf *cb = cx->cb;
    if (is_float_type(type)) {
        buf_append(cb, "    pxor xmm1, xmm1\n");
        buf_appendf(cb, type == TYPE_F64 ? "    ucomisd xmm0, xmm1\n" : "    ucomiss xmm0, xmm1\n");
        buf_append(cb, "    sete al\n    setnp dl\n    and al, dl\n"
                       "    xor al, 1\n    movzx eax, al\n");
        return;
    }
    if (is_128bit_type(type))
        buf_append(cb, "    or rax, rdx\n");
    int wide = is_64bit_type(type) || type_is_pointer(type) || is_128bit_type(type);
    buf_appendf(cb, wide ? "    test rax, rax\n" : "    test eax, eax\n");
    buf_append(cb, "    setne al\n    movzx eax, al\n");
}

static void emit_jump_if_zero(EmitCtx *cx, IrOperand cond, int label) {
    CodeBuf *cb = cx->cb;
    emit_load_scalar(cx, cond);
    if (is_128bit_type(cond.type))
        buf_append(cb, "    or rax, rdx\n");
    buf_append(cb, "    test eax, eax\n");
    buf_appendf(cb, "    jz matum_L%d\n", label);
}

typedef enum { SYSV_NO_CLASS, SYSV_INTEGER, SYSV_SSE } SysvClass;

typedef struct {
    int size;
    int chunks;
    int aggregate;
    int memory;
    SysvClass classes[2];
} SysvValue;

typedef struct {
    SysvValue value;
    int regs[2];
    int stack_offset;
    int on_stack;
} SysvArgPlan;

static int sysv_enabled(void) { return g_be && g_be->default_abi && g_be->default_abi->is_sysv; }

/* Darwin（macOS x86_64，ADR-0054）目标：SysV 调用约定 + Darwin 系统调用
 * （rax=0x2000000+类号，CF=1 表示错误且 rax=errno）。仅影响 OS 边界序列。 */
static int is_darwin_target(void) { return g_target == CODEGEN_DARWIN; }

/* extern "<abi>" 标签 -> 有效 ABI 表（ADR-0053 S2）。
 * DEFAULT / C 取目标默认；WIN64 / EFIAPI 归 Microsoft x64；SYSV64 归 System V AMD64。 */
static const BackendAbi *abi_for_tag(int call_abi) {
    switch (call_abi) {
    case CALL_ABI_WIN64:
    case CALL_ABI_EFIAPI:
        return &backend_abi_win64;
    case CALL_ABI_SYSV64:
        return &backend_abi_sysv;
    default:
        return g_be && g_be->default_abi ? g_be->default_abi : &backend_abi_win64;
    }
}

static const BackendAbi *abi_for_func(const IrFunc *fn) {
    return fn ? abi_for_tag(fn->call_abi) : abi_for_tag(CALL_ABI_DEFAULT);
}

/* 间接调用（函数指针）一律按目标默认 ABI 发射。 */
static const BackendAbi *abi_for_instr(const IrInstr *in) {
    if (in && (in->flags & IRF_INDIRECT))
        return abi_for_tag(CALL_ABI_DEFAULT);
    return abi_for_tag(in ? in->call_abi : CALL_ABI_DEFAULT);
}

static int sysv_enum_has_payload(const char *name) {
    EnumDef *def = name ? enum_registry_lookup(name) : NULL;
    if (!def || !def->variant_payload_counts)
        return 0;
    for (int i = 0; i < def->variant_count; i++) {
        if (def->variant_payload_counts[i] > 0)
            return 1;
    }
    return 0;
}

static int sysv_type_align(VarType type, const char *name) {
    if (type_is_pointer(type) || type_is_fn(type) || is_string_type(type))
        return 8;
    if (type_is_struct(type)) {
        StructDef *def = name ? struct_registry_lookup(name) : NULL;
        return def && def->total_align > 0 ? def->total_align : 1;
    }
    if (type_is_enum(type) && sysv_enum_has_payload(name)) {
        EnumDef *def = enum_registry_lookup(name);
        return def && def->total_align > 0 ? def->total_align : 4;
    }
    int size = type_size(type);
    if (size > 8)
        size = 8;
    return size > 0 ? size : 1;
}

static void sysv_merge_class(SysvValue *value, int offset, int size, SysvClass cls) {
    if (size <= 0)
        return;
    int first = offset / 8;
    int last = (offset + size - 1) / 8;
    if (first < 0 || last >= 2) {
        value->memory = 1;
        return;
    }
    for (int i = first; i <= last; i++) {
        if (value->classes[i] == SYSV_NO_CLASS)
            value->classes[i] = cls;
        else if (value->classes[i] != cls)
            value->classes[i] = SYSV_INTEGER;
    }
}

static int sysv_classify_at(SysvValue *value, VarType type, const char *name, int base, int depth) {
    if (value->memory)
        return 0;
    if (depth > 32) {
        value->memory = 1;
        return 0;
    }
    if (type_is_pointer(type) || type_is_fn(type)) {
        sysv_merge_class(value, base, 8, SYSV_INTEGER);
        return 1;
    }
    if (is_string_type(type) || type_is_dyn_trait(type)) {
        sysv_merge_class(value, base, 16, SYSV_INTEGER);
        return 1;
    }
    if (type_is_struct(type)) {
        StructDef *def = name ? struct_registry_lookup(name) : NULL;
        if (!def) {
            value->memory = 1;
            return 0;
        }
        for (int i = 0; i < def->field_count; i++) {
            VarType ft = def->field_types[i];
            const char *fs = type_aggregate_name(ft);
            int offset = base + def->field_offsets[i];
            int align = sysv_type_align(ft, fs);
            if (align > 1 && offset % align != 0) {
                value->memory = 1;
                return 0;
            }
            if (!sysv_classify_at(value, ft, fs, offset, depth + 1))
                return 0;
        }
        return 1;
    }
    if (type_is_enum(type) && sysv_enum_has_payload(name)) {
        EnumDef *def = enum_registry_lookup(name);
        if (!def) {
            value->memory = 1;
            return 0;
        }
        sysv_merge_class(value, base, 4, SYSV_INTEGER);
        for (int i = 0; i < def->variant_count; i++) {
            int count = def->variant_payload_counts[i];
            int offset = 0;
            for (int j = 0; j < count; j++) {
                VarType ft = def->variant_payload_types[i][j];
                const char *fs = type_aggregate_name(ft);
                int size = 0, align = 1;
                enum_payload_layout(ft, &size, &align);
                offset = align_to(offset, align);
                int field_offset = base + def->payload_offset + offset;
                if (align > 1 && field_offset % align != 0) {
                    value->memory = 1;
                    return 0;
                }
                if (!sysv_classify_at(value, ft, fs, field_offset, depth + 1))
                    return 0;
                offset += size;
            }
        }
        return 1;
    }
    sysv_merge_class(value, base, type_size(type), is_float_type(type) ? SYSV_SSE : SYSV_INTEGER);
    return 1;
}

static SysvValue sysv_describe_value(VarType type, const char *name, int force_aggregate) {
    SysvValue value;
    memset(&value, 0, sizeof(value));
    value.size = type_size_named(type, name);
    value.aggregate = force_aggregate || is_string_type(type) || type_is_struct(type) ||
                      type_is_dyn_trait(type) || sysv_enum_has_payload(name);
    if (value.size < 1)
        value.size = 1;
    if (value.aggregate) {
        if (value.size > 16) {
            value.memory = 1;
            return value;
        }
        value.chunks = (value.size + 7) / 8;
        if (value.chunks < 1)
            value.chunks = 1;
        if (!sysv_classify_at(&value, type, name, 0, 0))
            value.memory = 1;
        if (value.classes[0] == SYSV_NO_CLASS &&
            (value.chunks == 1 || value.classes[1] == SYSV_NO_CLASS))
            value.classes[0] = SYSV_INTEGER;
        return value;
    }
    /* TC-0164 S3c：i128/u128 作为两个连续 INTEGER 八字节传递（rax/rdx 返回低/高） */
    if (is_128bit_type(type)) {
        value.chunks = 2;
        value.classes[0] = SYSV_INTEGER;
        value.classes[1] = SYSV_INTEGER;
        return value;
    }
    value.chunks = 1;
    value.classes[0] = is_float_type(type) ? SYSV_SSE : SYSV_INTEGER;
    return value;
}

static SysvArgPlan *sysv_alloc_plans(int count) {
    size_t plan_count = (size_t)(count > 0 ? count : 1);
    SysvArgPlan *plans = (SysvArgPlan *)calloc(plan_count, sizeof(SysvArgPlan));
    if (!plans) {
        diag_error(g_emit_path, 0, 0, "out of memory planning SysV ABI arguments");
        g_emit_error = 1;
    }
    return plans;
}

static void sysv_assign_arg(SysvArgPlan *plan, int *gp, int *xmm, int *stack,
                            const BackendAbi *abi) {
    SysvValue *value = &plan->value;
    int gp_needed = 0, xmm_needed = 0;
    plan->regs[0] = plan->regs[1] = -1;
    if (!value->memory) {
        for (int i = 0; i < value->chunks; i++) {
            if (value->classes[i] == SYSV_INTEGER)
                gp_needed++;
            else if (value->classes[i] == SYSV_SSE)
                xmm_needed++;
        }
    }
    if (value->memory || *gp + gp_needed > abi->call_max_gp ||
        *xmm + xmm_needed > abi->call_max_xmm) {
        plan->on_stack = 1;
        if (!value->aggregate && value->size == 16 && (*stack % 16) != 0)
            *stack += 8;
        plan->stack_offset = *stack;
        *stack += align_to(value->size, 8);
        if (*stack == plan->stack_offset)
            *stack += 8;
        return;
    }
    for (int i = 0; i < value->chunks; i++) {
        if (value->classes[i] == SYSV_INTEGER)
            plan->regs[i] = (*gp)++;
        else if (value->classes[i] == SYSV_SSE)
            plan->regs[i] = (*xmm)++;
    }
}

static void sysv_mem_ref(char *out, size_t out_size, const char *base, int offset) {
    if (offset == 0)
        snprintf(out, out_size, "[%s]", base);
    else
        snprintf(out, out_size, "[%s + %d]", base, offset);
}

static void sysv_load_chunk_to_reg(CodeBuf *cb, const char *base, int offset, int bytes,
                                   SysvClass cls, const char *reg) {
    char mem[64];
    sysv_mem_ref(mem, sizeof(mem), base, offset);
    if (cls == SYSV_SSE) {
        if (bytes >= 8)
            buf_appendf(cb, "    movq %s, qword ptr %s\n", reg, mem);
        else
            buf_appendf(cb, "    movd %s, dword ptr %s\n", reg, mem);
        return;
    }
    if (bytes >= 8) {
        buf_appendf(cb, "    mov %s, qword ptr %s\n", reg, mem);
    } else if (bytes >= 4) {
        buf_appendf(cb, "    mov r10d, dword ptr %s\n    mov %s, r10\n", mem, reg);
    } else if (bytes >= 2) {
        buf_appendf(cb, "    movzx r10d, word ptr %s\n    mov %s, r10\n", mem, reg);
    } else {
        buf_appendf(cb, "    movzx r10d, byte ptr %s\n    mov %s, r10\n", mem, reg);
    }
}

static void sysv_store_reg_to_chunk(CodeBuf *cb, const char *base, int offset, int bytes,
                                    SysvClass cls, const char *reg) {
    char mem[64];
    sysv_mem_ref(mem, sizeof(mem), base, offset);
    if (cls == SYSV_SSE) {
        if (bytes >= 8)
            buf_appendf(cb, "    movq qword ptr %s, %s\n", mem, reg);
        else
            buf_appendf(cb, "    movd dword ptr %s, %s\n", mem, reg);
        return;
    }
    if (bytes >= 8) {
        buf_appendf(cb, "    mov qword ptr %s, %s\n", mem, reg);
    } else {
        buf_appendf(cb, "    mov r10, %s\n", reg);
        if (bytes >= 4)
            buf_appendf(cb, "    mov dword ptr %s, r10d\n", mem);
        else if (bytes >= 2)
            buf_appendf(cb, "    mov word ptr %s, r10w\n", mem);
        else
            buf_appendf(cb, "    mov byte ptr %s, r10b\n", mem);
    }
}

static int sysv_param_is_aggregate(const IrParam *param) {
    return !param->is_array &&
           (is_string_type(param->type) || type_is_struct(param->type) ||
            type_is_dyn_trait(param->type) ||
            (type_is_enum(param->type) && sysv_enum_has_payload(type_enum_name(param->type))));
}

static int sysv_return_is_direct(VarType type, const char *name, SysvValue *out) {
    if (!type_is_struct(type) && !type_is_dyn_trait(type) &&
        !(type_is_enum(type) && sysv_enum_has_payload(name)))
        return 0;
    *out = sysv_describe_value(type, name, 1);
    return !out->memory;
}

static void sysv_emit_value_address(EmitCtx *cx, IrOperand op, VarType value_type) {
    CodeBuf *cb = cx->cb;
    if ((op.kind == IRV_LOCAL || op.kind == IRV_TEMP) && !type_is_pointer(op.type) &&
        (type_is_struct(op.type) || type_is_enum(op.type) || type_is_dyn_trait(op.type))) {
        Slot *slot = slot_find(cx, op.name);
        if (slot)
            buf_appendf(cb, "    lea rax, [rbp %d]\n", slot->off);
        else
            buf_append(cb, "    xor eax, eax\n");
    } else if (op.kind == IRV_GLOBAL && (type_is_struct(value_type) || type_is_enum(value_type) ||
                                         type_is_dyn_trait(value_type))) {
        char sym[128];
        mangle_global_name(cx, op.name, sym, sizeof(sym));
        g_be->emit_symbol_lea(cb, "rax", sym);
    } else {
        emit_load_scalar(cx, op);
    }
}

static void sysv_emit_string_pair(EmitCtx *cx, IrOperand op, const char *ptr_reg,
                                  const char *len_reg) {
    CodeBuf *cb = cx->cb;
    if (op.kind == IRV_LOCAL || op.kind == IRV_TEMP) {
        Slot *slot = slot_find(cx, op.name);
        if (slot) {
            buf_appendf(cb, "    mov %s, qword ptr [rbp %d]\n", ptr_reg, slot->off);
            buf_appendf(cb, "    mov %s, qword ptr [rbp %d]\n", len_reg, slot->len_off);
            return;
        }
    } else if (op.kind == IRV_GLOBAL) {
        char sym[128];
        mangle_global_name(cx, op.name, sym, sizeof(sym));
        g_be->emit_symbol_lea(cb, "r11", sym);
        buf_appendf(cb, "    mov %s, qword ptr [r11]\n", ptr_reg);
        buf_appendf(cb, "    mov %s, qword ptr [r11 + 8]\n", len_reg);
        return;
    } else if (op.kind == IRV_STR) {
        const IrLit *lit = &cx->prog->strings[op.lit_index];
        g_be->emit_symbol_lea(cb, ptr_reg, lit->label);
        buf_appendf(cb, "    mov %s, %d\n", len_reg, lit->len);
        return;
    }
    emit_load_scalar(cx, op);
    buf_appendf(cb, "    mov %s, rax\n    mov %s, rdx\n", ptr_reg, len_reg);
}

static void sysv_emit_call(EmitCtx *cx, const IrInstr *in, const BackendAbi *abi) {
    CodeBuf *cb = cx->cb;
    char cname[160];
    resolve_func_link_name(in->sym_export_name, in->sym_name ? in->sym_name : "?", in->sym_is_user,
                           in->sym_overloaded, in->sym_overload_index, in->sym_plain_extern, cname,
                           sizeof(cname));

    SysvValue ret_value;
    memset(&ret_value, 0, sizeof(ret_value));
    int direct_sret = (in->flags & IRF_SRET) &&
                      sysv_return_is_direct(in->type, type_agg_name_deep(in->type), &ret_value);
    int hidden_sret = (in->flags & IRF_SRET) && !direct_sret;
    SysvArgPlan *plans = sysv_alloc_plans(in->arg_count);
    if (!plans)
        return;
    int gp = hidden_sret ? 1 : 0, xmm = 0, spill = 0;
    for (int i = 0; i < in->arg_count; i++) {
        IrCallArg *arg = &in->args[i];
        int pointer_value = arg->mode != IR_ARG_STRUCT && type_is_pointer(arg->op.type);
        const char *arg_name = type_agg_name_deep(arg->op.type);
        if (!arg_name)
            arg_name = type_agg_name_deep(arg->pass_type);
        int aggregate = arg->mode == IR_ARG_STRUCT ||
                        (!pointer_value &&
                         (type_is_struct(arg->pass_type) || type_is_dyn_trait(arg->pass_type)) &&
                         !arg->op.is_array) ||
                        is_string_type(arg->pass_type) ||
                        (type_is_enum(arg->pass_type) && sysv_enum_has_payload(arg_name));
        VarType abi_type = pointer_value ? arg->op.type : arg->pass_type;
        plans[i].value = sysv_describe_value(abi_type, arg_name, aggregate);
        sysv_assign_arg(&plans[i], &gp, &xmm, &spill, abi);
    }

    int stack_bytes = align_to(spill, 16);
    if (stack_bytes < 16)
        stack_bytes = 16;
    buf_appendf(cb, "    sub rsp, %d\n", stack_bytes);

    for (int i = 0; i < in->arg_count; i++) {
        SysvArgPlan *plan = &plans[i];
        if (!plan->on_stack)
            continue;
        IrCallArg *arg = &in->args[i];
        char dst[64];
        sysv_mem_ref(dst, sizeof(dst), "rsp", plan->stack_offset);
        if (is_string_type(arg->pass_type)) {
            emit_load_scalar(cx, arg->op);
            buf_appendf(cb,
                        "    mov qword ptr %s, rax\n"
                        "    mov qword ptr [rsp + %d], rdx\n",
                        dst, plan->stack_offset + 8);
        } else if (is_128bit_type(arg->pass_type) || is_128bit_type(arg->op.type)) {
            emit_load_scalar(cx, arg->op);
            char dst_hi[64];
            sysv_mem_ref(dst_hi, sizeof(dst_hi), "rsp", plan->stack_offset + 8);
            buf_appendf(cb, "    mov qword ptr %s, rax\n    mov qword ptr %s, rdx\n", dst, dst_hi);
        } else if (plan->value.aggregate) {
            sysv_emit_value_address(cx, arg->op, arg->pass_type);
            buf_append(cb, "    mov r10, rax\n");
            buf_appendf(cb, "    lea r11, [rsp + %d]\n", plan->stack_offset);
            buf_append(cb, "    mov rax, r10\n");
            emit_struct_copy_regs(cb, plan->value.size);
        } else if (arg->mode == IR_ARG_XMM) {
            emit_load_float(cx, arg->op);
            buf_appendf(cb,
                        arg->pass_type == TYPE_F64 ? "    movsd qword ptr %s, xmm0\n"
                                                   : "    movss dword ptr %s, xmm0\n",
                        dst);
        } else {
            emit_load_scalar(cx, arg->op);
            buf_appendf(cb, "    mov qword ptr %s, rax\n", dst);
        }
    }

    for (int i = in->arg_count - 1; i >= 0; i--) {
        SysvArgPlan *plan = &plans[i];
        if (plan->on_stack)
            continue;
        IrCallArg *arg = &in->args[i];
        if (is_string_type(arg->pass_type)) {
            sysv_emit_string_pair(cx, arg->op, abi->call_gp_regs[plan->regs[0]],
                                  abi->call_gp_regs[plan->regs[1]]);
        } else if (plan->value.aggregate) {
            sysv_emit_value_address(cx, arg->op, arg->pass_type);
            buf_append(cb, "    mov r11, rax\n");
            for (int c = 0; c < plan->value.chunks; c++) {
                int offset = c * 8;
                int bytes = plan->value.size - offset;
                if (bytes > 8)
                    bytes = 8;
                if (plan->value.classes[c] == SYSV_INTEGER) {
                    sysv_load_chunk_to_reg(cb, "r11", offset, bytes, SYSV_INTEGER,
                                           abi->call_gp_regs[plan->regs[c]]);
                } else if (plan->value.classes[c] == SYSV_SSE) {
                    char xmmreg[16];
                    snprintf(xmmreg, sizeof(xmmreg), "xmm%d", plan->regs[c]);
                    sysv_load_chunk_to_reg(cb, "r11", offset, bytes, SYSV_SSE, xmmreg);
                }
            }
        } else if (arg->mode == IR_ARG_XMM) {
            emit_load_float(cx, arg->op);
            buf_appendf(
                cb, arg->pass_type == TYPE_F64 ? "    movsd %s, xmm0\n" : "    movss %s, xmm0\n",
                abi->call_xmm_regs[plan->regs[0]]);
        } else if (is_128bit_type(arg->pass_type) || is_128bit_type(arg->op.type)) {
            const char *lo_reg = abi->call_gp_regs[plan->regs[0]];
            const char *hi_reg = abi->call_gp_regs[plan->regs[1]];
            int low_is_rdx = strcmp(lo_reg, "rdx") == 0;
            int high_is_rdx = strcmp(hi_reg, "rdx") == 0;
            if (!low_is_rdx && !high_is_rdx)
                buf_append(cb, "    mov r11, rdx\n");
            emit_load_scalar(cx, arg->op);
            buf_append(cb, "    mov r10, rdx\n");
            if (!low_is_rdx && !high_is_rdx)
                buf_append(cb, "    mov rdx, r11\n");
            buf_appendf(cb, "    mov %s, rax\n", lo_reg);
            buf_appendf(cb, "    mov %s, r10\n", hi_reg);
        } else {
            emit_load_scalar(cx, arg->op);
            buf_appendf(cb, "    mov %s, rax\n", abi->call_gp_regs[plan->regs[0]]);
        }
    }
    if (hidden_sret) {
        emit_load_scalar(cx, in->c);
        buf_appendf(cb, "    mov %s, rax\n", abi->call_gp_regs[0]);
    }

    if (in->flags & IRF_INDIRECT) {
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    call rax\n");
    } else {
        buf_appendf(cb, "    call %s\n", cname);
    }
    buf_appendf(cb, "    add rsp, %d\n", stack_bytes);

    if (in->flags & IRF_SRET) {
        if (direct_sret) {
            buf_append(cb, "    sub rsp, 32\n"
                           "    mov qword ptr [rsp], rax\n"
                           "    mov qword ptr [rsp + 8], rdx\n"
                           "    movq qword ptr [rsp + 16], xmm0\n"
                           "    movq qword ptr [rsp + 24], xmm1\n");
            emit_load_scalar(cx, in->c);
            buf_append(cb, "    mov r11, rax\n");
            buf_append(cb, "    mov rax, qword ptr [rsp]\n"
                           "    mov rdx, qword ptr [rsp + 8]\n"
                           "    movq xmm0, qword ptr [rsp + 16]\n"
                           "    movq xmm1, qword ptr [rsp + 24]\n");
            int gp_ret = 0, xmm_ret = 0;
            for (int c = 0; c < ret_value.chunks; c++) {
                int offset = c * 8;
                int bytes = ret_value.size - offset;
                if (bytes > 8)
                    bytes = 8;
                if (ret_value.classes[c] == SYSV_INTEGER) {
                    const char *reg = gp_ret++ == 0 ? "rax" : "rdx";
                    sysv_store_reg_to_chunk(cb, "r11", offset, bytes, SYSV_INTEGER, reg);
                } else if (ret_value.classes[c] == SYSV_SSE) {
                    const char *reg = xmm_ret++ == 0 ? "xmm0" : "xmm1";
                    sysv_store_reg_to_chunk(cb, "r11", offset, bytes, SYSV_SSE, reg);
                }
            }
            buf_append(cb, "    add rsp, 32\n");
        }
        emit_load_scalar(cx, in->c);
        IrOperand dst = in->dst;
        dst.type = type_make_pointer(TYPE_VOID);
        emit_store_scalar(cx, dst);
        free(plans);
        return;
    }
    if (in->type != TYPE_VOID && in->type != TYPE_UNIT && in->type != TYPE_NEVER) {
        if (is_float_type(in->type))
            emit_store_float(cx, in->dst, in->type == TYPE_F64);
        else
            emit_store_scalar(cx, in->dst);
    }
    free(plans);
}

static void emit_call_win64(EmitCtx *cx, const IrInstr *in, const BackendAbi *abi) {
    CodeBuf *cb = cx->cb;

    char cname[160];
    resolve_func_link_name(in->sym_export_name, in->sym_name ? in->sym_name : "?", in->sym_is_user,
                           in->sym_overloaded, in->sym_overload_index, in->sym_plain_extern, cname,
                           sizeof(cname));

    int gp_slots = 0, xmm_slots = 0;
    if (in->flags & IRF_SRET)
        gp_slots++;
    for (int i = 0; i < in->arg_count; i++) {
        IrCallArg *arg = &in->args[i];
        if (arg->mode == IR_ARG_XMM)
            xmm_slots++;
        else if (arg->mode == IR_ARG_GP &&
                 (is_string_type(arg->pass_type) || is_128bit_type(arg->pass_type) ||
                  is_128bit_type(arg->op.type)))
            gp_slots += 2;
        else
            gp_slots++;
    }

    int need_bytes = abi->call_shadow_space;
    int gp_overflow = gp_slots > abi->call_max_gp ? (gp_slots - abi->call_max_gp) * 8 : 0;
    int xmm_overflow = xmm_slots > abi->call_max_xmm ? (xmm_slots - abi->call_max_xmm) * 8 : 0;
    need_bytes += gp_overflow + xmm_overflow;
    int stack_bytes = align_to(need_bytes, 16);
    if (stack_bytes < 16)
        stack_bytes = 16;

    if (stack_bytes > 0)
        buf_appendf(cb, "    sub rsp, %d\n", stack_bytes);

    /* 第一遍：溢出到调用者栈的实参 */
    int gp = 0, xmm = 0, spill = 0;
    if (in->flags & IRF_SRET) {
        if (gp >= abi->call_max_gp) {
            emit_load_scalar(cx, in->c);
            buf_appendf(cb, "    mov qword ptr [rsp + %d], rax\n",
                        abi->call_spill_base + spill * 8);
            spill++;
        }
        gp++;
    }
    for (int i = 0; i < in->arg_count; i++) {
        IrCallArg *arg = &in->args[i];
        int arg128 = arg->mode == IR_ARG_GP &&
                     (is_128bit_type(arg->pass_type) || is_128bit_type(arg->op.type));
        int slots =
            arg128 ? 2 : ((arg->mode == IR_ARG_GP && is_string_type(arg->pass_type)) ? 2 : 1);
        int *counter = arg->mode == IR_ARG_XMM ? &xmm : &gp;
        int limit = arg->mode == IR_ARG_XMM ? abi->call_max_xmm : abi->call_max_gp;
        for (int s = 0; s < slots; s++) {
            int idx = *counter + s;
            if (idx >= limit) {
                if (arg128) {
                    emit_load_scalar(cx, arg->op);
                    buf_appendf(cb, "    mov qword ptr [rsp + %d], %s\n",
                                abi->call_spill_base + spill * 8, s == 0 ? "rax" : "rdx");
                } else if (arg->mode == IR_ARG_XMM) {
                    emit_load_float(cx, arg->op);
                    buf_appendf(cb,
                                arg->pass_type == TYPE_F64
                                    ? "    movsd qword ptr [rsp + %d], xmm0\n"
                                    : "    movss dword ptr [rsp + %d], xmm0\n",
                                abi->call_spill_base + spill * 8);
                } else {
                    if (slots == 2 && s == 0) {
                        emit_load_scalar(cx, arg->op);
                        buf_appendf(cb, "    mov qword ptr [rsp + %d], rax\n",
                                    abi->call_spill_base + spill * 8);
                    } else if (slots == 2) {
                        /* 第二槽（len）：必须重新载入，rdx 可能已被其他实参覆盖 */
                        emit_load_scalar(cx, arg->op);
                        buf_appendf(cb, "    mov qword ptr [rsp + %d], rdx\n",
                                    abi->call_spill_base + spill * 8);
                    } else {
                        emit_load_scalar(cx, arg->op);
                        buf_appendf(cb, "    mov qword ptr [rsp + %d], rax\n",
                                    abi->call_spill_base + spill * 8);
                    }
                }
                spill++;
            }
        }
        *counter += slots;
    }

    /* 第二遍：寄存器落位。
     * 逆序落位：emit_load_scalar 载入 String 实参时会写 rax/rdx，若正序落位，
     * 后面的实参会覆盖已写入 rdx（第 2 个 GP 寄存器）的 String 长度。 */
    {
        int *gp_idx = (int *)calloc((size_t)(in->arg_count > 0 ? in->arg_count : 1), sizeof(int));
        int *xmm_idx = (int *)calloc((size_t)(in->arg_count > 0 ? in->arg_count : 1), sizeof(int));
        gp = 0;
        xmm = 0;
        int sret_reg = -1;
        if (in->flags & IRF_SRET) {
            if (gp < abi->call_max_gp)
                sret_reg = gp;
            gp++;
        }
        for (int i = 0; i < in->arg_count; i++) {
            IrCallArg *arg = &in->args[i];
            int arg128 = arg->mode == IR_ARG_GP &&
                         (is_128bit_type(arg->pass_type) || is_128bit_type(arg->op.type));
            int slots =
                arg128 ? 2 : ((arg->mode == IR_ARG_GP && is_string_type(arg->pass_type)) ? 2 : 1);
            if (arg->mode == IR_ARG_XMM) {
                xmm_idx[i] = xmm;
                xmm += slots;
            } else {
                gp_idx[i] = gp;
                gp += slots;
            }
        }

        for (int i = in->arg_count - 1; i >= 0; i--) {
            IrCallArg *arg = &in->args[i];
            int arg128 = arg->mode == IR_ARG_GP &&
                         (is_128bit_type(arg->pass_type) || is_128bit_type(arg->op.type));
            int slots =
                arg128 ? 2 : ((arg->mode == IR_ARG_GP && is_string_type(arg->pass_type)) ? 2 : 1);
            int limit = arg->mode == IR_ARG_XMM ? abi->call_max_xmm : abi->call_max_gp;
            if (arg->mode == IR_ARG_XMM) {
                int idx = xmm_idx[i];
                if (idx < limit) {
                    emit_load_float(cx, arg->op);
                    buf_appendf(cb,
                                arg->pass_type == TYPE_F64 ? "    movsd %s, xmm0\n"
                                                           : "    movss %s, xmm0\n",
                                abi->call_xmm_regs[idx]);
                }
            } else if (arg128) {
                int idx = gp_idx[i];
                if (idx < limit) {
                    int high_in = (idx + 1) < limit;
                    const char *lo_reg = abi->call_gp_regs[idx];
                    const char *hi_reg = high_in ? abi->call_gp_regs[idx + 1] : NULL;
                    int low_is_rdx = strcmp(lo_reg, "rdx") == 0;
                    int high_is_rdx = hi_reg && strcmp(hi_reg, "rdx") == 0;
                    if (!low_is_rdx && !high_is_rdx)
                        buf_append(cb, "    mov r11, rdx\n");
                    emit_load_scalar(cx, arg->op);
                    buf_append(cb, "    mov r10, rdx\n");
                    if (!low_is_rdx && !high_is_rdx)
                        buf_append(cb, "    mov rdx, r11\n");
                    buf_appendf(cb, "    mov %s, rax\n", lo_reg);
                    if (high_in)
                        buf_appendf(cb, "    mov %s, r10\n", hi_reg);
                }
            } else {
                int idx = gp_idx[i];
                if (slots == 2) {
                    /* String 实参占两个 GP 槽（ptr + len）：先把长度暂存到 r10，
                     * 避免把 ptr 写入 rdx 后覆盖长度。 */
                    if (idx < limit) {
                        int save_rdx = (sysv_enabled() && idx == 0);
                        if (save_rdx)
                            buf_append(cb, "    mov r11, rdx\n");
                        emit_load_scalar(cx, arg->op); /* rax = ptr, rdx = len */
                        buf_append(cb, "    mov r10, rdx\n");
                        if (save_rdx)
                            buf_append(cb, "    mov rdx, r11\n");
                        buf_appendf(cb, "    mov %s, rax\n", abi->call_gp_regs[idx]);
                        if (idx + 1 < limit)
                            buf_appendf(cb, "    mov %s, r10\n", abi->call_gp_regs[idx + 1]);
                    }
                } else if (idx < limit) {
                    int clobbers_rdx = (arg->op.kind == IRV_STR);
                    if (!clobbers_rdx && (arg->op.kind == IRV_LOCAL || arg->op.kind == IRV_TEMP)) {
                        Slot *s = slot_find(cx, arg->op.name);
                        if (s && s->is_string)
                            clobbers_rdx = 1;
                    }
                    int save_rdx = clobbers_rdx && strcmp(abi->call_gp_regs[idx], "rdx") != 0;
                    if (save_rdx)
                        buf_append(cb, "    mov r11, rdx\n");
                    emit_load_scalar(cx, arg->op);
                    buf_appendf(cb, "    mov %s, rax\n", abi->call_gp_regs[idx]);
                    if (save_rdx)
                        buf_append(cb, "    mov rdx, r11\n");
                }
            }
        }

        /* sret 指针最后落位（它只使用 rax，不会破坏已写入的 rdx） */
        if (sret_reg >= 0) {
            emit_load_scalar(cx, in->c);
            buf_appendf(cb, "    mov %s, rax\n", abi->call_gp_regs[sret_reg]);
        }
        free(gp_idx);
        free(xmm_idx);
    }

    if (in->flags & IRF_INDIRECT) {
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    call rax\n");
    } else {
        buf_appendf(cb, "    call %s\n", cname);
    }
    if (stack_bytes > 0)
        buf_appendf(cb, "    add rsp, %d\n", stack_bytes);

    if (in->flags & IRF_SRET) {
        /* 结构体返回值：dst 保存调用者缓冲区地址。优先使用调用前压入的
         * sret 实参（in->c），它不依赖被调用方是否按约定回填 rax。 */
        if (in->c.kind != IRV_NONE)
            emit_load_scalar(cx, in->c);
        VarType dst_type = in->dst.type;
        if (dst_type != TYPE_VOID && dst_type != TYPE_UNIT && dst_type != TYPE_NEVER) {
            IrOperand dst = in->dst;
            dst.type = type_make_pointer(TYPE_VOID);
            emit_store_scalar(cx, dst);
        }
        return;
    }

    VarType rt = in->type;
    if (rt == TYPE_VOID || rt == TYPE_UNIT || rt == TYPE_NEVER)
        return;
    if (is_string_type(rt))
        emit_store_scalar(cx, in->dst);
    else if (is_float_type(rt))
        emit_store_float(cx, in->dst, rt == TYPE_F64);
    else {
        IrOperand dst = in->dst;
        dst.type = rt;
        emit_store_scalar(cx, dst);
    }
}

/* 跨 ABI 直接调用：Win64 调用方调用 SysV 被调方时，调用方按自身 ABI
 * 拥有 RDI/RSI 与 XMM6-XMM15（SysV 视其为易失），调用点保存并在返回后逆序恢复。 */
static void emit_win64_cross_preserve(CodeBuf *cb, int save) {
    if (save) {
        buf_append(cb, "    push rdi\n    push rsi\n    sub rsp, 160\n");
        for (int k = 0; k < 10; k++)
            buf_appendf(cb, "    movdqu [rsp + %d], xmm%d\n", k * 16, 6 + k);
    } else {
        for (int k = 9; k >= 0; k--)
            buf_appendf(cb, "    movdqu xmm%d, [rsp + %d]\n", 6 + k, k * 16);
        buf_append(cb, "    add rsp, 160\n    pop rsi\n    pop rdi\n");
    }
}

static void emit_call(EmitCtx *cx, const IrInstr *in) {
    const BackendAbi *caller = abi_for_func(cx->fn);
    const BackendAbi *callee = abi_for_instr(in);
    int preserve = !caller->is_sysv && callee->is_sysv;
    if (preserve)
        emit_win64_cross_preserve(cx->cb, 1);
    if (callee->is_sysv)
        sysv_emit_call(cx, in, callee);
    else
        emit_call_win64(cx, in, callee);
    if (preserve)
        emit_win64_cross_preserve(cx->cb, 0);
}

/* ADR-0051：终止兜底序列（IRI_TRAP），不返回。
 * - 静态用户程序：Atalanta sys_exit(101)（与内建 sys_exit 函数体同一调用约定）；
 * - freestanding：ud2，不引用任何宿主符号（该目标不发射 Win32 导入表）；
 * - hosted：退出码 101 终止（MASM 走 ExitProcess，Linux 走 sys_exit 系统调用）。 */
static void emit_trap(EmitCtx *cx) {
    CodeBuf *cb = cx->cb;
    if (g_user_program) {
        buf_append(cb, "    mov rdi, 101\n    mov eax, 1\n    syscall\n");
        return;
    }
    if (g_freestanding) {
        buf_append(cb, "    ud2\n");
        return;
    }
    if (sysv_enabled()) {
        if (is_darwin_target())
            buf_append(cb, "    mov edi, 101\n    mov eax, 0x2000001\n    syscall\n");
        else
            buf_append(cb, "    mov edi, 101\n    mov eax, 60\n    syscall\n");
        return;
    }
    buf_append(cb, "    sub rsp, 32\n    mov ecx, 101\n    call ExitProcess\n    add rsp, 32\n");
}

/* ADR-0051 决策 3：hosted 缺处理器的默认行为——向 stderr 打印 `panic: <msg>` 加换行，
 * 随后以终止兜底收尾（退出码 101）。实参为 String：emit_load_scalar 后 rax=ptr、rdx=len。 */
static void emit_panic_default(EmitCtx *cx, const IrInstr *in) {
    CodeBuf *cb = cx->cb;
    static const char prefix[] = "panic: ";
    const int prefix_len = (int)sizeof(prefix) - 1;
    IrCallArg *args = in->args;

    /* irgen 已对 freestanding 缺处理器报诊断；这里只保证不发射宿主调用。 */
    if (g_freestanding) {
        emit_trap(cx);
        return;
    }

    if (sysv_enabled()) {
        /* Linux/darwin：write(2, buf, n) 系统调用；[rsp+8]=msg 指针，[rsp+16]=长度，
         * [rsp+24..] 为前缀/换行缓冲。 */
        const char *w = is_darwin_target() ? "0x2000004" : "1";
        buf_append(cb, "    sub rsp, 32\n");
        emit_load_scalar(cx, args[0].op);
        buf_append(cb, "    mov [rsp + 8], rax\n    mov [rsp + 16], rdx\n");
        for (int k = 0; k < prefix_len; k++)
            buf_appendf(cb, "    mov byte ptr [rsp + %d], %d\n", 24 + k,
                        (int)(unsigned char)prefix[k]);
        buf_appendf(cb, "    mov eax, %s\n    mov edi, 2\n    lea rsi, [rsp + 24]\n    mov edx, ",
                    w);
        buf_appendf(cb, "%d\n    syscall\n", prefix_len);
        buf_appendf(cb, "    mov eax, %s\n    mov edi, 2\n    mov rsi, [rsp + 8]\n", w);
        buf_append(cb, "    mov rdx, [rsp + 16]\n    syscall\n");
        buf_appendf(cb, "    mov byte ptr [rsp + 24], 10\n    mov eax, %s\n    mov edi, 2\n", w);
        buf_append(cb, "    lea rsi, [rsp + 24]\n    mov edx, 1\n    syscall\n");
        buf_append(cb, "    add rsp, 32\n");
    } else {
        /* MASM 帧布局（80 字节，保持 16 字节对齐）：[rsp+32] lpOverlapped=0，
         * [rsp+40] bytesWritten，[rsp+48..55] 前缀/换行缓冲，[rsp+56] stderr 句柄，
         * [rsp+64] msg 指针，[rsp+72] msg 长度。 */
        buf_append(cb, "    sub rsp, 80\n");
        emit_load_scalar(cx, args[0].op);
        buf_append(cb, "    mov [rsp + 64], rax\n    mov [rsp + 72], rdx\n");
        buf_append(cb, "    mov ecx, -12\n    call GetStdHandle\n    mov [rsp + 56], rax\n");
        for (int k = 0; k < prefix_len; k++)
            buf_appendf(cb, "    mov byte ptr [rsp + %d], %d\n", 48 + k,
                        (int)(unsigned char)prefix[k]);
        buf_append(cb, "    mov qword ptr [rsp + 32], 0\n    mov rcx, [rsp + 56]\n");
        buf_append(cb, "    lea rdx, [rsp + 48]\n    mov r8d, ");
        buf_appendf(cb, "%d\n    lea r9, [rsp + 40]\n    call WriteFile\n", prefix_len);
        buf_append(cb, "    mov rcx, [rsp + 56]\n    mov rdx, [rsp + 64]\n");
        buf_append(cb, "    mov r8, [rsp + 72]\n    lea r9, [rsp + 40]\n    call WriteFile\n");
        buf_append(cb, "    mov byte ptr [rsp + 48], 10\n    mov rcx, [rsp + 56]\n");
        buf_append(cb, "    lea rdx, [rsp + 48]\n    mov r8d, 1\n    lea r9, [rsp + 40]\n");
        buf_append(cb, "    call WriteFile\n    add rsp, 80\n");
    }
    emit_trap(cx);
}

/* 内建操作：参数已求值到临时变量，逐个载入寄存器/栈槽 */
static void emit_intrinsic(EmitCtx *cx, const IrInstr *in) {
    CodeBuf *cb = cx->cb;
    IrCallArg *args = in->args;
    int b0 = g_be->io_buf_offset;
    char s0[24], s1[24], s2[24], s3[24];
    snprintf(s0, sizeof(s0), "[rsp + %d]", b0);
    snprintf(s1, sizeof(s1), "[rsp + %d]", b0 + 1);
    snprintf(s2, sizeof(s2), "[rsp + %d]", b0 + 2);
    snprintf(s3, sizeof(s3), "[rsp + %d]", b0 + 3);

    switch (in->intrinsic) {
    case IRI_WRITE_CP: {
        int l1 = g_extra_label++;
        int l2 = g_extra_label++;
        int l3 = g_extra_label++;
        int lw = g_extra_label++;
        emit_load_scalar(cx, args[0].op); /* EAX = Unicode 码点 */
        buf_appendf(cb, "    sub rsp, %d\n", g_be->io_frame_size);
        buf_append(cb, "    mov ecx, eax\n");
        buf_append(cb, "    cmp ecx, 128\n");
        buf_appendf(cb, "    jb matum_utf%d\n", l1);
        buf_append(cb, "    cmp ecx, 2048\n");
        buf_appendf(cb, "    jb matum_utf%d\n", l2);
        buf_append(cb, "    cmp ecx, 65536\n");
        buf_appendf(cb, "    jb matum_utf%d\n", l3);

        /* 4 字节 UTF-8 */
        buf_append(cb, "    mov eax, ecx\n    shr eax, 18\n    or al, 240\n");
        buf_appendf(cb, "    mov byte ptr %s, al\n", s0);
        buf_append(cb, "    mov eax, ecx\n    shr eax, 12\n");
        buf_append(cb, "    and al, 63\n    or al, 128\n");
        buf_appendf(cb, "    mov byte ptr %s, al\n", s1);
        buf_append(cb, "    mov eax, ecx\n    shr eax, 6\n");
        buf_append(cb, "    and al, 63\n    or al, 128\n");
        buf_appendf(cb, "    mov byte ptr %s, al\n", s2);
        buf_append(cb, "    mov eax, ecx\n    and al, 63\n    or al, 128\n");
        buf_appendf(cb, "    mov byte ptr %s, al\n", s3);
        buf_appendf(cb, "    mov %s, 4\n", g_be->io_len_reg32);
        buf_appendf(cb, "    jmp matum_utf%d\n", lw);

        /* 1 字节 */
        buf_appendf(cb, "matum_utf%d:\n", l1);
        buf_appendf(cb, "    mov byte ptr %s, cl\n", s0);
        buf_appendf(cb, "    mov %s, 1\n", g_be->io_len_reg32);
        buf_appendf(cb, "    jmp matum_utf%d\n", lw);

        /* 2 字节 */
        buf_appendf(cb, "matum_utf%d:\n", l2);
        buf_append(cb, "    mov eax, ecx\n    shr eax, 6\n    or al, 192\n");
        buf_appendf(cb, "    mov byte ptr %s, al\n", s0);
        buf_append(cb, "    mov eax, ecx\n    and al, 63\n    or al, 128\n");
        buf_appendf(cb, "    mov byte ptr %s, al\n", s1);
        buf_appendf(cb, "    mov %s, 2\n", g_be->io_len_reg32);
        buf_appendf(cb, "    jmp matum_utf%d\n", lw);

        /* 3 字节 */
        buf_appendf(cb, "matum_utf%d:\n", l3);
        buf_append(cb, "    mov eax, ecx\n    shr eax, 12\n    or al, 224\n");
        buf_appendf(cb, "    mov byte ptr %s, al\n", s0);
        buf_append(cb, "    mov eax, ecx\n    shr eax, 6\n");
        buf_append(cb, "    and al, 63\n    or al, 128\n");
        buf_appendf(cb, "    mov byte ptr %s, al\n", s1);
        buf_append(cb, "    mov eax, ecx\n    and al, 63\n    or al, 128\n");
        buf_appendf(cb, "    mov byte ptr %s, al\n", s2);
        buf_appendf(cb, "    mov %s, 3\n", g_be->io_len_reg32);

        buf_appendf(cb, "matum_utf%d:\n", lw);
        g_be->emit_os_write(cb, 1);
        buf_appendf(cb, "    add rsp, %d\n", g_be->io_frame_size);
        break;
    }
    case IRI_READ_BYTE: {
        int lfail = g_extra_label++;
        int ldone = g_extra_label++;
        buf_appendf(cb, "    sub rsp, %d\n", g_be->io_frame_size);
        g_be->emit_os_read(cb);
        buf_append(cb, "    cmp eax, 1\n");
        buf_appendf(cb, "    jne matum_rb%d\n", lfail);
        buf_appendf(cb, "    movzx eax, byte ptr %s\n", s0);
        buf_appendf(cb, "    jmp matum_rb%d\n", ldone);
        buf_appendf(cb, "matum_rb%d:\n", lfail);
        buf_append(cb, "    mov eax, -1\n");
        buf_appendf(cb, "matum_rb%d:\n", ldone);
        buf_appendf(cb, "    add rsp, %d\n", g_be->io_frame_size);
        break;
    }
    case IRI_STR_LEN: {
        emit_load_scalar(cx, args[0].op);
        buf_append(cb, "    mov eax, edx\n");
        break;
    }
    case IRI_WRITE_BYTE: {
        emit_load_scalar(cx, args[0].op); /* EAX = byte */
        buf_appendf(cb, "    sub rsp, %d\n", g_be->io_frame_size);
        buf_appendf(cb, "    mov byte ptr %s, al\n", s0);
        g_be->emit_os_write(cb, 0);
        buf_appendf(cb, "    add rsp, %d\n", g_be->io_frame_size);
        break;
    }
    case IRI_STR_SLICE: {
        emit_load_scalar(cx, args[0].op); /* ptr -> rax, len -> rdx */
        buf_append(cb, "    mov r11, rax\n");
        emit_load_scalar(cx, args[1].op);
        buf_append(cb, "    mov ecx, eax\n");
        emit_load_scalar(cx, args[2].op);
        buf_append(cb, "    mov r8d, eax\n");
        buf_append(cb, "    sub r8d, ecx\n");
        buf_append(cb, "    mov rdx, r8\n");
        buf_append(cb, "    mov rax, r11\n");
        buf_append(cb, "    add rax, rcx\n");
        break;
    }
    case IRI_FILE_OPEN: {
        if (strcmp(g_be->name, "x86_64-linux-gas") == 0) {
            /* linux_sys_open: map GENERIC_WRITE (0x40000000) -> O_WRONLY|O_CREAT|O_TRUNC */
            static int lfo_id = 0;
            int id = ++lfo_id;
            buf_append(cb, "    sub rsp, 32\n");
            emit_load_scalar(cx, args[1].op);
            buf_append(cb, "    mov dword ptr [rsp], eax\n");
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rdi, rax\n");
            buf_append(cb, "    mov eax, dword ptr [rsp]\n");
            buf_append(cb, "    xor esi, esi\n");
            buf_append(cb, "    test eax, 0x40000000\n");
            buf_appendf(cb, "    jz .lfo_rd_%d\n", id);
            buf_append(cb, "    mov esi, 0x241\n");
            buf_appendf(cb, ".lfo_rd_%d:\n", id);
            buf_append(cb, "    mov edx, 0x1A4\n");
            buf_append(cb, "    mov eax, 2\n");
            buf_append(cb, "    syscall\n");
            buf_append(cb, "    add rsp, 32\n");
        } else if (is_darwin_target()) {
            /* Darwin open(0x2000005)：GENERIC_WRITE -> O_WRONLY|O_CREAT|O_TRUNC (0x601)；
             * 失败 CF=1 且 rax=errno，归一到 -1 与既有失败约定一致。 */
            static int dfo_id = 0;
            int id = ++dfo_id;
            buf_append(cb, "    sub rsp, 32\n");
            emit_load_scalar(cx, args[1].op);
            buf_append(cb, "    mov dword ptr [rsp], eax\n");
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rdi, rax\n");
            buf_append(cb, "    mov eax, dword ptr [rsp]\n");
            buf_append(cb, "    xor esi, esi\n");
            buf_append(cb, "    test eax, 0x40000000\n");
            buf_appendf(cb, "    jz .dfo_rd_%d\n", id);
            buf_append(cb, "    mov esi, 0x601\n");
            buf_appendf(cb, ".dfo_rd_%d:\n", id);
            buf_append(cb, "    mov edx, 0x1A4\n");
            buf_append(cb, "    mov eax, 0x2000005\n");
            buf_append(cb, "    syscall\n");
            buf_appendf(cb, "    jnc .dfo_ok_%d\n", id);
            buf_append(cb, "    mov rax, -1\n");
            buf_appendf(cb, ".dfo_ok_%d:\n", id);
            buf_append(cb, "    add rsp, 32\n");
        } else {
            buf_append(cb, "    sub rsp, 64\n");
            emit_load_scalar(cx, args[2].op);
            buf_append(cb, "    mov dword ptr [rsp + 32], eax\n");
            emit_load_scalar(cx, args[1].op);
            buf_append(cb, "    mov [rsp + 48], eax\n");
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rcx, rax\n");
            buf_append(cb, "    mov edx, dword ptr [rsp + 48]\n");
            buf_append(cb, "    mov r8d, 3\n");
            buf_append(cb, "    xor r9d, r9d\n");
            buf_append(cb, "    mov dword ptr [rsp + 40], 128\n");
            buf_append(cb, "    mov qword ptr [rsp + 48], 0\n");
            buf_append(cb, "    call CreateFileA\n");
            buf_append(cb, "    add rsp, 64\n");
        }
        break;
    }
    case IRI_FILE_CLOSE: {
        if (strcmp(g_be->name, "x86_64-linux-gas") == 0) {
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rdi, rax\n");
            buf_append(cb, "    mov eax, 3\n");
            buf_append(cb, "    syscall\n");
            buf_append(cb, "    test rax, rax\n");
            buf_append(cb, "    setns al\n");
            buf_append(cb, "    movzx eax, al\n");
        } else if (is_darwin_target()) {
            static int dfc_id = 0;
            int id = ++dfc_id;
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rdi, rax\n");
            buf_append(cb, "    mov eax, 0x2000006\n");
            buf_append(cb, "    syscall\n");
            buf_appendf(cb, "    jnc .dfc_ok_%d\n", id);
            buf_append(cb, "    xor eax, eax\n");
            buf_appendf(cb, "    jmp .dfc_done_%d\n", id);
            buf_appendf(cb, ".dfc_ok_%d:\n", id);
            buf_append(cb, "    mov eax, 1\n");
            buf_appendf(cb, ".dfc_done_%d:\n", id);
        } else {
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rcx, rax\n");
            buf_append(cb, "    sub rsp, 32\n");
            buf_append(cb, "    call CloseHandle\n");
            buf_append(cb, "    add rsp, 32\n");
        }
        break;
    }
    case IRI_FILE_READ: {
        if (strcmp(g_be->name, "x86_64-linux-gas") == 0) {
            buf_append(cb, "    sub rsp, 32\n");
            emit_load_scalar(cx, args[2].op);
            buf_append(cb, "    mov [rsp + 16], rax\n");
            emit_load_scalar(cx, args[1].op);
            buf_append(cb, "    mov [rsp + 8], rax\n");
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rdi, rax\n");
            buf_append(cb, "    mov rsi, [rsp + 8]\n");
            buf_append(cb, "    mov rdx, [rsp + 16]\n");
            buf_append(cb, "    xor eax, eax\n");
            buf_append(cb, "    syscall\n");
            buf_append(cb, "    add rsp, 32\n");
        } else if (is_darwin_target()) {
            static int dfr_id = 0;
            int id = ++dfr_id;
            buf_append(cb, "    sub rsp, 32\n");
            emit_load_scalar(cx, args[2].op);
            buf_append(cb, "    mov [rsp + 16], rax\n");
            emit_load_scalar(cx, args[1].op);
            buf_append(cb, "    mov [rsp + 8], rax\n");
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rdi, rax\n");
            buf_append(cb, "    mov rsi, [rsp + 8]\n");
            buf_append(cb, "    mov rdx, [rsp + 16]\n");
            buf_append(cb, "    mov eax, 0x2000003\n");
            buf_append(cb, "    syscall\n");
            buf_appendf(cb, "    jnc .dfr_ok_%d\n", id);
            buf_append(cb, "    neg rax\n");
            buf_appendf(cb, ".dfr_ok_%d:\n", id);
            buf_append(cb, "    add rsp, 32\n");
        } else {
            buf_append(cb, "    sub rsp, 64\n");
            emit_load_scalar(cx, args[2].op);
            buf_append(cb, "    mov [rsp + 56], rax\n");
            emit_load_scalar(cx, args[1].op);
            buf_append(cb, "    mov [rsp + 48], rax\n");
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rcx, rax\n");
            buf_append(cb, "    mov rdx, [rsp + 48]\n");
            buf_append(cb, "    mov r8, [rsp + 56]\n");
            buf_append(cb, "    lea r9, [rsp + 40]\n");
            buf_append(cb, "    mov qword ptr [rsp + 32], 0\n");
            buf_append(cb, "    call ReadFile\n");
            buf_append(cb, "    mov eax, dword ptr [rsp + 40]\n");
            buf_append(cb, "    add rsp, 64\n");
        }
        break;
    }
    case IRI_FILE_WRITE: {
        if (strcmp(g_be->name, "x86_64-linux-gas") == 0) {
            buf_append(cb, "    sub rsp, 32\n");
            emit_load_scalar(cx, args[2].op);
            buf_append(cb, "    mov [rsp + 16], rax\n");
            emit_load_scalar(cx, args[1].op);
            buf_append(cb, "    mov [rsp + 8], rax\n");
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rdi, rax\n");
            buf_append(cb, "    mov rsi, [rsp + 8]\n");
            buf_append(cb, "    mov rdx, [rsp + 16]\n");
            buf_append(cb, "    mov eax, 1\n");
            buf_append(cb, "    syscall\n");
            buf_append(cb, "    add rsp, 32\n");
        } else if (is_darwin_target()) {
            static int dfw_id = 0;
            int id = ++dfw_id;
            buf_append(cb, "    sub rsp, 32\n");
            emit_load_scalar(cx, args[2].op);
            buf_append(cb, "    mov [rsp + 16], rax\n");
            emit_load_scalar(cx, args[1].op);
            buf_append(cb, "    mov [rsp + 8], rax\n");
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rdi, rax\n");
            buf_append(cb, "    mov rsi, [rsp + 8]\n");
            buf_append(cb, "    mov rdx, [rsp + 16]\n");
            buf_append(cb, "    mov eax, 0x2000004\n");
            buf_append(cb, "    syscall\n");
            buf_appendf(cb, "    jnc .dfw_ok_%d\n", id);
            buf_append(cb, "    neg rax\n");
            buf_appendf(cb, ".dfw_ok_%d:\n", id);
            buf_append(cb, "    add rsp, 32\n");
        } else {
            buf_append(cb, "    sub rsp, 64\n");
            emit_load_scalar(cx, args[2].op);
            buf_append(cb, "    mov [rsp + 56], rax\n");
            emit_load_scalar(cx, args[1].op);
            buf_append(cb, "    mov [rsp + 48], rax\n");
            emit_load_scalar(cx, args[0].op);
            buf_append(cb, "    mov rcx, rax\n");
            buf_append(cb, "    mov rdx, [rsp + 48]\n");
            buf_append(cb, "    mov r8, [rsp + 56]\n");
            buf_append(cb, "    lea r9, [rsp + 40]\n");
            buf_append(cb, "    mov qword ptr [rsp + 32], 0\n");
            buf_append(cb, "    call WriteFile\n");
            buf_append(cb, "    mov eax, dword ptr [rsp + 40]\n");
            buf_append(cb, "    add rsp, 64\n");
        }
        break;
    }
    case IRI_SYSCALL6: {
        /* ADR-0055 S1：__syscall6(nr, a1..a6) -> i64。
         * 7 个标量实参先落 64 字节栈槽，再按 SysV syscall 寄存器约定装载：
         * rax=nr, rdi=a1, rsi=a2, rdx=a3, r10=a4, r8=a5, r9=a6。
         * Linux：rax 原样（负值为 -errno）；Darwin：CF 置位时 rax=errno，归一为 -errno。
         * Windows/非 POSIX 目标在 irgen 语义阶段已拒绝，这里仅留 ud2 兜底。 */
        if (strcmp(g_be->name, "x86_64-linux-gas") == 0) {
            buf_append(cb, "    sub rsp, 64\n");
            for (int k = 0; k < 7; k++) {
                emit_load_scalar(cx, args[k].op);
                buf_appendf(cb, "    mov [rsp + %d], rax\n", k * 8);
            }
            buf_append(cb, "    mov rax, [rsp]\n");
            buf_append(cb, "    mov rdi, [rsp + 8]\n");
            buf_append(cb, "    mov rsi, [rsp + 16]\n");
            buf_append(cb, "    mov rdx, [rsp + 24]\n");
            buf_append(cb, "    mov r10, [rsp + 32]\n");
            buf_append(cb, "    mov r8, [rsp + 40]\n");
            buf_append(cb, "    mov r9, [rsp + 48]\n");
            buf_append(cb, "    syscall\n");
            buf_append(cb, "    add rsp, 64\n");
        } else if (is_darwin_target()) {
            static int ds6_id = 0;
            int id = ++ds6_id;
            buf_append(cb, "    sub rsp, 64\n");
            for (int k = 0; k < 7; k++) {
                emit_load_scalar(cx, args[k].op);
                buf_appendf(cb, "    mov [rsp + %d], rax\n", k * 8);
            }
            buf_append(cb, "    mov rax, [rsp]\n");
            buf_append(cb, "    mov rdi, [rsp + 8]\n");
            buf_append(cb, "    mov rsi, [rsp + 16]\n");
            buf_append(cb, "    mov rdx, [rsp + 24]\n");
            buf_append(cb, "    mov r10, [rsp + 32]\n");
            buf_append(cb, "    mov r8, [rsp + 40]\n");
            buf_append(cb, "    mov r9, [rsp + 48]\n");
            buf_append(cb, "    syscall\n");
            buf_appendf(cb, "    jnc .ds6_ok_%d\n", id);
            buf_append(cb, "    neg rax\n");
            buf_appendf(cb, ".ds6_ok_%d:\n", id);
            buf_append(cb, "    add rsp, 64\n");
        } else {
            buf_append(cb, "    ud2\n");
        }
        break;
    }
    case IRI_POPCNT:
    case IRI_TZCNT:
    case IRI_LZCNT: {
        /* ADR-0084 S2: compile-time-only hardware vs deterministic branchless SWAR fallback.
         * Zero runtime CPUID probes or dispatch stubs. */
        VarType at = args[0].pass_type;
        int sz = type_size(at);
        emit_load_scalar(cx, args[0].op);
        if (sz == 1)
            buf_append(cb, "    movzx eax, al\n");
        else if (sz == 2)
            buf_append(cb, "    movzx eax, ax\n");
        else if (sz == 4)
            buf_append(cb, "    mov eax, eax\n");

        int use_swar_popcnt = 0;
        if (in->intrinsic == IRI_POPCNT) {
            if (g_target_features & TARGET_FEAT_POPCNT) {
                buf_append(cb, "    popcnt rax, rax\n");
            } else {
                use_swar_popcnt = 1;
            }
        } else if (in->intrinsic == IRI_TZCNT) {
            if (g_target_features & TARGET_FEAT_BMI1) {
                buf_append(cb, "    tzcnt rax, rax\n");
            } else {
                /* (x & -x) - 1 has k trailing 1s; for x == 0 it is 0xFFFFFFFFFFFFFFFF (64). */
                buf_append(cb, "    mov rcx, rax\n");
                buf_append(cb, "    neg rcx\n");
                buf_append(cb, "    and rax, rcx\n");
                buf_append(cb, "    dec rax\n");
                if (g_target_features & TARGET_FEAT_POPCNT)
                    buf_append(cb, "    popcnt rax, rax\n");
                else
                    use_swar_popcnt = 1;
            }
        } else {
            if (g_target_features & TARGET_FEAT_LZCNT) {
                buf_append(cb, "    lzcnt rax, rax\n");
            } else {
                /* ~smear(x) has leading-zero count of 1-bits; for x == 0 it is all 1s (64). */
                buf_append(cb, "    mov rcx, rax\n");
                buf_append(cb, "    shr rcx, 1\n");
                buf_append(cb, "    or rax, rcx\n");
                buf_append(cb, "    mov rcx, rax\n");
                buf_append(cb, "    shr rcx, 2\n");
                buf_append(cb, "    or rax, rcx\n");
                buf_append(cb, "    mov rcx, rax\n");
                buf_append(cb, "    shr rcx, 4\n");
                buf_append(cb, "    or rax, rcx\n");
                buf_append(cb, "    mov rcx, rax\n");
                buf_append(cb, "    shr rcx, 8\n");
                buf_append(cb, "    or rax, rcx\n");
                buf_append(cb, "    mov rcx, rax\n");
                buf_append(cb, "    shr rcx, 16\n");
                buf_append(cb, "    or rax, rcx\n");
                buf_append(cb, "    mov rcx, rax\n");
                buf_append(cb, "    shr rcx, 32\n");
                buf_append(cb, "    or rax, rcx\n");
                buf_append(cb, "    not rax\n");
                if (g_target_features & TARGET_FEAT_POPCNT)
                    buf_append(cb, "    popcnt rax, rax\n");
                else
                    use_swar_popcnt = 1;
            }
        }
        if (use_swar_popcnt) {
            /* Branchless 64-bit SWAR popcount using positive 63-bit decimal constants
             * (valid identically in MASM, Tatum, NASM, and GAS Intel syntax). */
            buf_append(cb, "    mov rcx, rax\n");
            buf_append(cb, "    shr rcx, 1\n");
            buf_append(cb, "    mov rdx, 6148914691236517205\n");
            buf_append(cb, "    and rcx, rdx\n");
            buf_append(cb, "    sub rax, rcx\n");
            buf_append(cb, "    mov rdx, 3689348814741910323\n");
            buf_append(cb, "    mov rcx, rax\n");
            buf_append(cb, "    and rax, rdx\n");
            buf_append(cb, "    shr rcx, 2\n");
            buf_append(cb, "    and rcx, rdx\n");
            buf_append(cb, "    add rax, rcx\n");
            buf_append(cb, "    mov rcx, rax\n");
            buf_append(cb, "    shr rcx, 4\n");
            buf_append(cb, "    add rax, rcx\n");
            buf_append(cb, "    mov rdx, 1085102592571150095\n");
            buf_append(cb, "    and rax, rdx\n");
            buf_append(cb, "    mov rdx, 72340172838076673\n");
            buf_append(cb, "    imul rax, rdx\n");
            buf_append(cb, "    shr rax, 56\n");
        }
        break;
    }
    default:
        break;
    }

    /* 结果写回 */
    if (in->dst.type == TYPE_VOID || in->dst.type == TYPE_UNIT || in->dst.type == TYPE_NEVER)
        return;
    if (is_string_type(in->dst.type))
        emit_store_scalar(cx, in->dst);
    else
        emit_store_scalar(cx, in->dst);
}

static void emit_zero_mem(EmitCtx *cx, const IrInstr *in) {
    CodeBuf *cb = cx->cb;
    int sz = (int)in->imm;
    emit_load_scalar(cx, in->a);
    buf_append(cb, "    mov r11, rax\n");
    if (sz > 0)
        buf_append(cb, "    xor r10d, r10d\n");
    int off = 0;
    while (off + 8 <= sz) {
        if (off == 0)
            buf_append(cb, "    mov qword ptr [r11], r10\n");
        else
            buf_appendf(cb, "    mov qword ptr [r11 + %d], r10\n", off);
        off += 8;
    }
    if (off + 4 <= sz) {
        if (off == 0)
            buf_append(cb, "    mov dword ptr [r11], r10d\n");
        else
            buf_appendf(cb, "    mov dword ptr [r11 + %d], r10d\n", off);
        off += 4;
    }
    if (off + 2 <= sz) {
        if (off == 0)
            buf_append(cb, "    mov word ptr [r11], r10w\n");
        else
            buf_appendf(cb, "    mov word ptr [r11 + %d], r10w\n", off);
        off += 2;
    }
    if (off < sz) {
        if (off == 0)
            buf_append(cb, "    mov byte ptr [r11], r10b\n");
        else
            buf_appendf(cb, "    mov byte ptr [r11 + %d], r10b\n", off);
    }
}

/* ============================================================
 * 原子操作与内存屏障发射（ADR-0025）
 * 只处理 1/2/4/8 字节整数标量；指令文本只出现在本文件（I-02/I-12）。
 * ============================================================ */

static void emit_atomic_extend(CodeBuf *cb, VarType type) {
    int sz = type_size(type);
    int is_signed = is_signed_integer_type(type);
    if (sz == 1)
        buf_append(cb, is_signed ? "    movsx rax, al\n" : "    movzx eax, al\n");
    else if (sz == 2)
        buf_append(cb, is_signed ? "    movsx rax, ax\n" : "    movzx eax, ax\n");
    else if (sz == 4)
        buf_append(cb, is_signed ? "    movsxd rax, eax\n" : "    mov eax, eax\n");
}

/* rax = 要写入的值，r11 = 地址；XCHG 返回旧值到 rax 的低位 */
static void emit_atomic_xchg_mem(CodeBuf *cb, VarType type) {
    int sz = type_size(type);
    if (sz == 1)
        buf_append(cb, "    lock xchg byte ptr [r11], al\n");
    else if (sz == 2)
        buf_append(cb, "    lock xchg word ptr [r11], ax\n");
    else if (sz == 4)
        buf_append(cb, "    lock xchg dword ptr [r11], eax\n");
    else
        buf_append(cb, "    lock xchg qword ptr [r11], rax\n");
}

/* rax = 加数，r11 = 地址；XADD 把旧值写回 rax 的低位 */
static void emit_atomic_xadd_mem(CodeBuf *cb, VarType type) {
    int sz = type_size(type);
    if (sz == 1)
        buf_append(cb, "    lock xadd byte ptr [r11], al\n");
    else if (sz == 2)
        buf_append(cb, "    lock xadd word ptr [r11], ax\n");
    else if (sz == 4)
        buf_append(cb, "    lock xadd dword ptr [r11], eax\n");
    else
        buf_append(cb, "    lock xadd qword ptr [r11], rax\n");
}

/* rax = expected（累加器），rcx = desired，r11 = 地址；结果 bool 到 al */
static void emit_atomic_cmpxchg_mem(CodeBuf *cb, VarType type) {
    int sz = type_size(type);
    if (sz == 1)
        buf_append(cb, "    lock cmpxchg byte ptr [r11], cl\n");
    else if (sz == 2)
        buf_append(cb, "    lock cmpxchg word ptr [r11], cx\n");
    else if (sz == 4)
        buf_append(cb, "    lock cmpxchg dword ptr [r11], ecx\n");
    else
        buf_append(cb, "    lock cmpxchg qword ptr [r11], rcx\n");
    buf_append(cb, "    sete al\n    movzx eax, al\n");
}

static void emit_sret_return_ptr(EmitCtx *cx) {
    CodeBuf *cb = cx->cb;
    Slot *s = slot_find(cx, "__sret");
    if (cx->fn && abi_for_func(cx->fn)->is_sysv && s) {
        SysvValue value;
        if (sysv_return_is_direct(cx->fn->ret_type, type_aggregate_name(cx->fn->ret_type),
                                  &value)) {
            buf_appendf(cb, "    mov r11, qword ptr [rbp %d]\n", s->off);
            int gp_ret = 0, xmm_ret = 0;
            for (int c = 0; c < value.chunks; c++) {
                int offset = c * 8;
                int bytes = value.size - offset;
                if (bytes > 8)
                    bytes = 8;
                if (value.classes[c] == SYSV_INTEGER) {
                    const char *reg = gp_ret++ == 0 ? "rax" : "rdx";
                    sysv_load_chunk_to_reg(cb, "r11", offset, bytes, SYSV_INTEGER, reg);
                } else if (value.classes[c] == SYSV_SSE) {
                    const char *reg = xmm_ret++ == 0 ? "xmm0" : "xmm1";
                    sysv_load_chunk_to_reg(cb, "r11", offset, bytes, SYSV_SSE, reg);
                }
            }
            return;
        }
    }
    if (s) {
        buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", s->off);
        if (s->off != 0) { /* 保留结构一致性 */
        }
    }
}

static void emit_function_epilogue(EmitCtx *cx) {
    if (cx->fn && cx->fn->is_interrupt)
        buf_append(cx->cb, "    mov rsp, rbp\n    pop rbp\n"
                           "    pop r15\n    pop r14\n    pop r13\n    pop r12\n"
                           "    pop r11\n    pop r10\n    pop r9\n    pop r8\n"
                           "    pop rdi\n    pop rsi\n    pop rdx\n    pop rcx\n"
                           "    pop rbx\n    pop rax\n    iretq\n");
    else
        buf_append(cx->cb, "    mov rsp, rbp\n    pop rbp\n    ret\n");
}

static void emit_i128_mul(CodeBuf *cb) {
    /* 输入 rax:rdx = a(lo:hi)，rcx:r8 = b(lo:hi)；输出 rax:rdx = a*b 低 128 位 */
    buf_append(cb, "    mov r9, rdx\n"
                   "    mov r10, rax\n"
                   "    mul rcx\n"
                   "    mov r11, rax\n"
                   "    imul r9, rcx\n"
                   "    imul r10, r8\n"
                   "    add rdx, r9\n"
                   "    add rdx, r10\n"
                   "    mov rax, r11\n");
}

static void emit_i128_shift_left(CodeBuf *cb) {
    int l_ge = g_extra_label++;
    int l_done = g_extra_label++;
    buf_append(cb, "    and ecx, 127\n"
                   "    cmp ecx, 64\n");
    buf_appendf(cb, "    jae matum_i128_shl%d\n", l_ge);
    buf_append(cb, "    shld rdx, rax, cl\n"
                   "    shl rax, cl\n");
    buf_appendf(cb, "    jmp matum_i128_shl%d\n", l_done);
    buf_appendf(cb, "matum_i128_shl%d:\n", l_ge);
    buf_append(cb, "    sub ecx, 64\n"
                   "    mov rdx, rax\n"
                   "    xor eax, eax\n"
                   "    shl rdx, cl\n");
    buf_appendf(cb, "matum_i128_shl%d:\n", l_done);
}

static void emit_i128_shift_right(CodeBuf *cb, int uns) {
    int l_ge = g_extra_label++;
    int l_done = g_extra_label++;
    buf_append(cb, "    and ecx, 127\n"
                   "    cmp ecx, 64\n");
    buf_appendf(cb, "    jae matum_i128_shr%d\n", l_ge);
    buf_append(cb, "    shrd rax, rdx, cl\n");
    buf_appendf(cb, uns ? "    shr rdx, cl\n" : "    sar rdx, cl\n");
    buf_appendf(cb, "    jmp matum_i128_shr%d\n", l_done);
    buf_appendf(cb, "matum_i128_shr%d:\n", l_ge);
    buf_append(cb, "    sub ecx, 64\n"
                   "    mov rax, rdx\n");
    if (uns)
        buf_append(cb, "    xor edx, edx\n"
                       "    shr rax, cl\n");
    else
        buf_append(cb, "    sar rdx, 63\n"
                       "    sar rax, cl\n");
    buf_appendf(cb, "matum_i128_shr%d:\n", l_done);
}

static void emit_i128_divmod(CodeBuf *cb, int is_rem, int uns) {
    /* 输入 rax:rdx = a，rcx:r8 = b；输出 rax:rdx = a/b 或 a%b（二进制长除法） */
    int l_loop = g_extra_label++;
    int l_do = g_extra_label++;
    int l_skip = g_extra_label++;
    int l_a = g_extra_label++;
    int l_b = g_extra_label++;
    int l_done = g_extra_label++;
    if (!uns) {
        buf_append(cb, "    xor esi, esi\n"
                       "    xor edi, edi\n"
                       "    test rdx, rdx\n");
        buf_appendf(cb, "    jns matum_i128_diva%d\n", l_a);
        buf_append(cb, "    mov esi, 1\n"
                       "    not rax\n"
                       "    not rdx\n"
                       "    add rax, 1\n"
                       "    adc rdx, 0\n");
        buf_appendf(cb, "matum_i128_diva%d:\n", l_a);
        buf_append(cb, "    test r8, r8\n");
        buf_appendf(cb, "    jns matum_i128_divb%d\n", l_b);
        buf_append(cb, "    mov edi, 1\n"
                       "    not rcx\n"
                       "    not r8\n"
                       "    add rcx, 1\n"
                       "    adc r8, 0\n");
        buf_appendf(cb, "matum_i128_divb%d:\n", l_b);
    }
    buf_append(cb, "    xor r9d, r9d\n"
                   "    xor r10d, r10d\n"
                   "    mov r11d, 128\n");
    buf_appendf(cb, "matum_i128_divloop%d:\n", l_loop);
    buf_append(cb, "    shld rdx, rax, 1\n"
                   "    rcl r9, 1\n"
                   "    rcl r10, 1\n"
                   "    shl rax, 1\n"
                   "    cmp r10, r8\n");
    buf_appendf(cb, "    ja matum_i128_divsub%d\n", l_do);
    buf_appendf(cb, "    jb matum_i128_divskip%d\n", l_skip);
    buf_append(cb, "    cmp r9, rcx\n");
    buf_appendf(cb, "    jb matum_i128_divskip%d\n", l_skip);
    buf_appendf(cb, "matum_i128_divsub%d:\n", l_do);
    buf_append(cb, "    sub r9, rcx\n"
                   "    sbb r10, r8\n"
                   "    or rax, 1\n");
    buf_appendf(cb, "matum_i128_divskip%d:\n", l_skip);
    buf_append(cb, "    dec r11d\n");
    buf_appendf(cb, "    jnz matum_i128_divloop%d\n", l_loop);
    if (is_rem) {
        buf_append(cb, "    mov rax, r9\n"
                       "    mov rdx, r10\n");
        if (!uns) {
            buf_append(cb, "    test esi, esi\n");
            buf_appendf(cb, "    jz matum_i128_divdone%d\n", l_done);
            buf_append(cb, "    not rax\n"
                           "    not rdx\n"
                           "    add rax, 1\n"
                           "    adc rdx, 0\n");
            buf_appendf(cb, "matum_i128_divdone%d:\n", l_done);
        }
    } else if (!uns) {
        buf_append(cb, "    cmp esi, edi\n");
        buf_appendf(cb, "    je matum_i128_divdone%d\n", l_done);
        buf_append(cb, "    not rax\n"
                       "    not rdx\n"
                       "    add rax, 1\n"
                       "    adc rdx, 0\n");
        buf_appendf(cb, "matum_i128_divdone%d:\n", l_done);
    }
}

static void emit_debug_line_marker(EmitCtx *cx, int line) {
    if (!g_debug_info)
        return;
    if (g_target != CODEGEN_GAS && g_target != CODEGEN_DARWIN && !g_win64_tatum)
        return;
    x64_emit_debug_line(cx->cb, g_emit_path, line, &cx->last_debug_line);
}

static void emit_instr(EmitCtx *cx, const IrInstr *in) {
    CodeBuf *cb = cx->cb;
    if (in->op != IR_LABEL && in->op != IR_LOCAL_DECL && in->op != IR_ASM)
        emit_debug_line_marker(cx, in->line);
    switch (in->op) {
    case IR_LABEL:
        buf_appendf(cb, "matum_L%d:\n", in->label);
        break;
    case IR_MOVE: {
        emit_load_result(cx, in->a, in->dst.type);
        emit_store_result(cx, in->dst, in->dst.type);
        break;
    }
    case IR_LOAD: {
        /* a 是变量位置，按求值类型载入 */
        emit_load_result(cx, in->a, in->type);
        emit_store_result(cx, in->dst, in->type);
        break;
    }
    case IR_STORE: {
        if (is_string_type(in->type)) {
            if (in->a.kind == IRV_IMM) {
                emit_store_string_zero(cx, in->dst);
                break;
            }
            emit_load_scalar(cx, in->a);
            emit_store_scalar(cx, in->dst);
            break;
        }
        if (is_float_type(in->type)) {
            emit_load_float(cx, in->a);
            emit_store_float(cx, in->dst, in->type == TYPE_F64);
            break;
        }
        emit_load_scalar(cx, in->a);
        emit_store_scalar(cx, in->dst);
        break;
    }
    case IR_LEA: {
        emit_address_of(cx, in);
        emit_store_scalar(cx, in->dst);
        break;
    }
    case IR_LOAD_IND: {
        emit_load_scalar(cx, in->a);
        /* 原子 load：x64-TSO 下对齐的普通 mov 即 seq_cst 读，宽度/扩展同 typed load */
        emit_load_indirect(cx, in->type);
        emit_store_result(cx, in->dst, in->type);
        break;
    }
    case IR_STORE_IND: {
        VarType vt = in->type;
        emit_load_scalar(cx, in->dst); /* 地址 -> rax */
        buf_append(cb, "    mov r11, rax\n");
        if ((in->flags & IRF_ATOMIC) && in->atomic_order == IR_ORD_SEQ_CST) {
            emit_load_scalar(cx, in->a);
            emit_atomic_xchg_mem(cb, vt);
            break;
        }
        if (is_string_type(vt) || is_128bit_type(vt)) {
            emit_load_scalar(cx, in->a);
            buf_append(cb, "    mov qword ptr [r11], rax\n");
            buf_append(cb, "    mov qword ptr [r11 + 8], rdx\n");
        } else if (is_float_type(vt)) {
            emit_load_float(cx, in->a);
            buf_appendf(cb, vt == TYPE_F64 ? "    movsd qword ptr [r11], xmm0\n"
                                           : "    movss dword ptr [r11], xmm0\n");
        } else {
            emit_load_scalar(cx, in->a);
            if (is_1byte_type(vt))
                buf_append(cb, "    mov byte ptr [r11], al\n");
            else if (is_2byte_type(vt))
                buf_append(cb, "    mov word ptr [r11], ax\n");
            else if (is_64bit_type(vt) || type_is_pointer(vt))
                buf_append(cb, "    mov qword ptr [r11], rax\n");
            else
                buf_append(cb, "    mov dword ptr [r11], eax\n");
        }
        break;
    }
    case IR_LOAD_ARR: {
        if (in->c.is_string) {
            /* String 索引 -> 字节 */
            emit_array_base(cx, in->c);
            emit_load_scalar(cx, in->a);
            buf_append(cb, "    mov ecx, eax\n");
            buf_append(cb, "    movzx eax, byte ptr [rdx + rcx]\n");
            emit_store_scalar(cx, in->dst);
            break;
        }
        emit_array_base(cx, in->c);
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    mov ecx, eax\n");
        if (type_size(in->type) != 1)
            buf_appendf(cb, "    imul rcx, %d\n", type_size(in->type));
        if (is_128bit_type(in->type)) {
            buf_append(cb, "    mov rax, qword ptr [rdx + rcx]\n"
                           "    mov rdx, qword ptr [rdx + rcx + 8]\n");
        } else if (is_float_type(in->type)) {
            buf_appendf(cb, in->type == TYPE_F64 ? "    movsd xmm0, qword ptr [rdx + rcx]\n"
                                                 : "    movss xmm0, dword ptr [rdx + rcx]\n");
        } else if (is_1byte_type(in->type) || is_2byte_type(in->type)) {
            char addr[64];
            snprintf(addr, sizeof(addr), "[rdx + rcx]");
            emit_load_narrow_typed(cb, in->type, addr);
        } else if (is_64bit_type(in->type) || type_is_pointer(in->type)) {
            buf_append(cb, "    mov rax, qword ptr [rdx + rcx]\n");
        } else {
            buf_append(cb, "    mov eax, dword ptr [rdx + rcx]\n");
        }
        emit_store_result(cx, in->dst, in->type);
        break;
    }
    case IR_STORE_ARR: {
        if (in->c.is_string) {
            emit_array_base(cx, in->c);
            emit_load_scalar(cx, in->a);
            buf_append(cb, "    mov ecx, eax\n");
            emit_load_scalar(cx, in->b);
            buf_append(cb, "    mov byte ptr [rdx + rcx], al\n");
            break;
        }
        emit_array_base(cx, in->c);
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    mov ecx, eax\n");
        if (type_size(in->type) != 1)
            buf_appendf(cb, "    imul rcx, %d\n", type_size(in->type));
        if (is_128bit_type(in->type)) {
            buf_append(cb, "    lea r11, [rdx + rcx]\n");
            emit_load_scalar(cx, in->b);
            buf_append(cb, "    mov qword ptr [r11], rax\n    mov qword ptr [r11 + 8], rdx\n");
        } else if (is_float_type(in->type)) {
            emit_load_float(cx, in->b);
            buf_appendf(cb, in->type == TYPE_F64 ? "    movsd qword ptr [rdx + rcx], xmm0\n"
                                                 : "    movss dword ptr [rdx + rcx], xmm0\n");
        } else {
            emit_load_scalar(cx, in->b);
            if (is_1byte_type(in->type))
                buf_append(cb, "    mov byte ptr [rdx + rcx], al\n");
            else if (is_2byte_type(in->type))
                buf_append(cb, "    mov word ptr [rdx + rcx], ax\n");
            else if (is_64bit_type(in->type) || type_is_pointer(in->type))
                buf_append(cb, "    mov qword ptr [rdx + rcx], rax\n");
            else
                buf_append(cb, "    mov dword ptr [rdx + rcx], eax\n");
        }
        break;
    }
    case IR_ELEM_ADDR: {
        emit_array_base(cx, in->c);
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    mov ecx, eax\n");
        if (in->imm != 1)
            buf_appendf(cb, "    imul rcx, %lld\n", in->imm);
        buf_append(cb, "    lea rax, [rdx + rcx]\n");
        emit_store_scalar(cx, in->dst);
        break;
    }
    case IR_ADD_IMM: {
        emit_load_scalar(cx, in->a);
        if (in->imm != 0)
            buf_appendf(cb, "    add rax, %lld\n", in->imm);
        emit_store_scalar(cx, in->dst);
        break;
    }
    case IR_PTR_ADD: {
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    push rax\n");
        emit_load_scalar(cx, in->b);
        emit_integer_extension(cb, in->b.type);
        if (in->imm != 1)
            buf_appendf(cb, "    imul rax, %lld\n", in->imm);
        buf_append(cb, "    pop rcx\n    add rcx, rax\n    mov rax, rcx\n");
        emit_store_scalar(cx, in->dst);
        break;
    }
    case IR_PTR_SUB: {
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    push rax\n");
        emit_load_scalar(cx, in->b);
        emit_integer_extension(cb, in->b.type);
        if (in->imm != 1)
            buf_appendf(cb, "    imul rax, %lld\n", in->imm);
        buf_append(cb, "    mov rcx, rax\n    pop rax\n    sub rax, rcx\n");
        emit_store_scalar(cx, in->dst);
        break;
    }
    case IR_PTR_DIFF: {
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    push rax\n");
        emit_load_scalar(cx, in->b);
        buf_append(cb, "    mov rcx, rax\n    pop rax\n    sub rax, rcx\n");
        if (in->imm != 1)
            buf_appendf(cb, "    mov rcx, %lld\n    cqo\n    idiv rcx\n", in->imm);
        emit_store_scalar(cx, in->dst);
        break;
    }
    case IR_BINOP: {
        const char *op = in->text ? in->text : "?";
        if (in->flags & IRF_FLOAT) {
            int is_f64 = (in->flags & IRF_F64) != 0;
            emit_load_float(cx, in->a);
            buf_append(cb, "    sub rsp, 8\n");
            buf_appendf(cb, is_f64 ? "    movsd qword ptr [rsp], xmm0\n"
                                   : "    movss dword ptr [rsp], xmm0\n");
            emit_load_float(cx, in->b);
            buf_appendf(cb, is_f64 ? "    movsd xmm1, qword ptr [rsp]\n"
                                   : "    movss xmm1, dword ptr [rsp]\n");
            int is_cmp = strcmp(op, "==") == 0 || strcmp(op, "!=") == 0 || strcmp(op, "<") == 0 ||
                         strcmp(op, "<=") == 0 || strcmp(op, ">") == 0 || strcmp(op, ">=") == 0;

            if (strcmp(op, "+") == 0) {
                buf_appendf(cb, is_f64 ? "    addsd xmm1, xmm0\n" : "    addss xmm1, xmm0\n");
            } else if (strcmp(op, "-") == 0) {
                buf_appendf(cb, is_f64 ? "    subsd xmm1, xmm0\n" : "    subss xmm1, xmm0\n");
            } else if (strcmp(op, "*") == 0) {
                buf_appendf(cb, is_f64 ? "    mulsd xmm1, xmm0\n" : "    mulss xmm1, xmm0\n");
            } else if (strcmp(op, "/") == 0) {
                buf_appendf(cb, is_f64 ? "    divsd xmm1, xmm0\n" : "    divss xmm1, xmm0\n");
            } else if (strcmp(op, "%") == 0) {
                if (is_f64) {
                    buf_append(cb, "    divsd xmm1, xmm0\n");
                    buf_append(cb, "    roundsd xmm1, xmm1, 11\n");
                    buf_append(cb, "    mulsd xmm1, xmm0\n");
                    buf_append(cb, "    movsd xmm0, qword ptr [rsp]\n");
                    buf_append(cb, "    subsd xmm0, xmm1\n");
                } else {
                    buf_append(cb, "    divss xmm1, xmm0\n");
                    buf_append(cb, "    roundss xmm1, xmm1, 11\n");
                    buf_append(cb, "    mulss xmm1, xmm0\n");
                    buf_append(cb, "    movss xmm0, dword ptr [rsp]\n");
                    buf_append(cb, "    subss xmm0, xmm1\n");
                }
                buf_append(cb, "    add rsp, 8\n");
                emit_store_float(cx, in->dst, is_f64);
                break;
            } else if (strcmp(op, "==") == 0) {
                buf_appendf(cb, is_f64 ? "    ucomisd xmm1, xmm0\n" : "    ucomiss xmm1, xmm0\n");
                buf_append(cb, "    sete al\n    setnp ah\n    and al, ah\n"
                               "    movzx eax, al\n");
            } else if (strcmp(op, "!=") == 0) {
                buf_appendf(cb, is_f64 ? "    ucomisd xmm1, xmm0\n" : "    ucomiss xmm1, xmm0\n");
                buf_append(cb, "    setne al\n    setp ah\n    or al, ah\n"
                               "    movzx eax, al\n");
            } else if (strcmp(op, "<") == 0) {
                buf_appendf(cb, is_f64 ? "    ucomisd xmm0, xmm1\n" : "    ucomiss xmm0, xmm1\n");
                buf_append(cb, "    seta al\n    movzx eax, al\n");
            } else if (strcmp(op, "<=") == 0) {
                buf_appendf(cb, is_f64 ? "    ucomisd xmm0, xmm1\n" : "    ucomiss xmm0, xmm1\n");
                buf_append(cb, "    setae al\n    movzx eax, al\n");
            } else if (strcmp(op, ">") == 0) {
                buf_appendf(cb, is_f64 ? "    ucomisd xmm1, xmm0\n" : "    ucomiss xmm1, xmm0\n");
                buf_append(cb, "    seta al\n    movzx eax, al\n");
            } else if (strcmp(op, ">=") == 0) {
                buf_appendf(cb, is_f64 ? "    ucomisd xmm1, xmm0\n" : "    ucomiss xmm1, xmm0\n");
                buf_append(cb, "    setae al\n    movzx eax, al\n");
            }
            buf_append(cb, "    add rsp, 8\n");
            if (is_cmp)
                emit_store_scalar(cx, in->dst);
            else if (strcmp(op, "%") != 0) {
                buf_append(cb, "    movaps xmm0, xmm1\n");
                emit_store_float(cx, in->dst, is_f64);
            }
            break;
        }

        /* TC-0164 S2：128 位整数双 64 位字（rax=low, rdx=high） */
        if (in->flags & IRF_WIDE128) {
            const char *iop = in->text ? in->text : "?";
            int uns = (in->flags & IRF_UNSIGNED) != 0;
            emit_load_scalar(cx, in->a);
            buf_append(cb, "    push rax\n    push rdx\n");
            emit_load_scalar(cx, in->b);
            buf_append(cb, "    mov rcx, rax\n    mov r8, rdx\n");
            buf_append(cb, "    pop rdx\n    pop rax\n");
            if (strcmp(iop, "+") == 0) {
                buf_append(cb, "    add rax, rcx\n    adc rdx, r8\n");
            } else if (strcmp(iop, "-") == 0) {
                buf_append(cb, "    sub rax, rcx\n    sbb rdx, r8\n");
            } else if (strcmp(iop, "*") == 0) {
                emit_i128_mul(cb);
            } else if (strcmp(iop, "/") == 0 || strcmp(iop, "%") == 0) {
                emit_i128_divmod(cb, strcmp(iop, "%") == 0, uns);
            } else if (strcmp(iop, "&") == 0) {
                buf_append(cb, "    and rax, rcx\n    and rdx, r8\n");
            } else if (strcmp(iop, "|") == 0) {
                buf_append(cb, "    or rax, rcx\n    or rdx, r8\n");
            } else if (strcmp(iop, "^") == 0) {
                buf_append(cb, "    xor rax, rcx\n    xor rdx, r8\n");
            } else if (strcmp(iop, "<<") == 0) {
                emit_i128_shift_left(cb);
            } else if (strcmp(iop, ">>") == 0) {
                emit_i128_shift_right(cb, uns);
            } else if (strcmp(iop, "==") == 0 || strcmp(iop, "!=") == 0) {
                const char *cc = strcmp(iop, "==") == 0 ? "sete" : "setne";
                buf_append(cb, "    cmp rax, rcx\n");
                buf_appendf(cb, "    %s cl\n", cc);
                buf_append(cb, "    cmp rdx, r8\n");
                buf_appendf(cb, "    %s al\n", cc);
                buf_appendf(cb, strcmp(iop, "==") == 0 ? "    and al, cl\n" : "    or al, cl\n");
                buf_append(cb, "    movzx eax, al\n");
            } else {
                const char *set_hi = NULL, *set_lo = NULL;
                if (strcmp(iop, "<") == 0) {
                    set_lo = "setb";
                    set_hi = uns ? "setb" : "setl";
                } else if (strcmp(iop, "<=") == 0) {
                    set_lo = "setbe";
                    set_hi = uns ? "setbe" : "setle";
                } else if (strcmp(iop, ">") == 0) {
                    set_lo = "seta";
                    set_hi = uns ? "seta" : "setg";
                } else if (strcmp(iop, ">=") == 0) {
                    set_lo = "setae";
                    set_hi = uns ? "setae" : "setge";
                }
                int lhi = g_extra_label++;
                int ldone = g_extra_label++;
                buf_append(cb, "    cmp rdx, r8\n");
                buf_appendf(cb, "    jne matum_i128_hi%d\n", lhi);
                buf_append(cb, "    cmp rax, rcx\n");
                buf_appendf(cb, "    %s al\n    jmp matum_i128_done%d\n", set_lo ? set_lo : "sete",
                            ldone);
                buf_appendf(cb, "matum_i128_hi%d:\n    %s al\n", lhi, set_hi ? set_hi : "sete");
                buf_appendf(cb, "matum_i128_done%d:\n    movzx eax, al\n", ldone);
            }
            emit_store_scalar(cx, in->dst);
            break;
        }

        /* 整数/指针 */
        int wide = (in->flags & IRF_WIDE) != 0;
        emit_load_scalar(cx, in->a);
        if (wide)
            emit_integer_extension(cb, in->a.type);
        buf_append(cb, "    push rax\n");
        emit_load_scalar(cx, in->b);
        if (wide)
            emit_integer_extension(cb, in->b.type);
        buf_append(cb, "    pop rcx\n");

        if (strcmp(op, "+") == 0) {
            buf_append(cb, wide ? "    add rax, rcx\n" : "    add eax, ecx\n");
        } else if (strcmp(op, "-") == 0) {
            buf_append(cb, "    xchg rax, rcx\n");
            buf_append(cb, wide ? "    sub rax, rcx\n" : "    sub eax, ecx\n");
        } else if (strcmp(op, "*") == 0) {
            buf_append(cb, wide ? "    imul rax, rcx\n" : "    imul eax, ecx\n");
        } else if (strcmp(op, "/") == 0 || strcmp(op, "%") == 0) {
            buf_append(cb, "    xchg rax, rcx\n");
            if ((in->flags & IRF_UNSIGNED) != 0) {
                buf_append(cb, "    xor edx, edx\n");
                buf_append(cb, wide ? "    div rcx\n" : "    div ecx\n");
            } else {
                buf_append(cb, "    cqo\n");
                buf_append(cb, wide ? "    idiv rcx\n" : "    idiv ecx\n");
            }
            if (strcmp(op, "%") == 0)
                buf_append(cb, "    mov rax, rdx\n");
        } else if (strcmp(op, "==") == 0 || strcmp(op, "!=") == 0 || strcmp(op, "<") == 0 ||
                   strcmp(op, "<=") == 0 || strcmp(op, ">") == 0 || strcmp(op, ">=") == 0) {
            buf_append(cb, wide ? "    cmp rcx, rax\n" : "    cmp ecx, eax\n");
            const char *setcc = "sete";
            if (strcmp(op, "!=") == 0)
                setcc = "setne";
            else if (strcmp(op, "<") == 0)
                setcc = (in->flags & IRF_UNSIGNED) ? "setb" : "setl";
            else if (strcmp(op, "<=") == 0)
                setcc = (in->flags & IRF_UNSIGNED) ? "setbe" : "setle";
            else if (strcmp(op, ">") == 0)
                setcc = (in->flags & IRF_UNSIGNED) ? "seta" : "setg";
            else if (strcmp(op, ">=") == 0)
                setcc = (in->flags & IRF_UNSIGNED) ? "setae" : "setge";
            buf_appendf(cb, "    %s al\n    movzx eax, al\n", setcc);
        } else if (strcmp(op, "&") == 0) {
            buf_append(cb, wide ? "    and rax, rcx\n" : "    and eax, ecx\n");
        } else if (strcmp(op, "|") == 0) {
            buf_append(cb, wide ? "    or rax, rcx\n" : "    or eax, ecx\n");
        } else if (strcmp(op, "^") == 0) {
            buf_append(cb, wide ? "    xor rax, rcx\n" : "    xor eax, ecx\n");
        } else if (strcmp(op, "<<") == 0) {
            buf_append(cb, "    xchg rax, rcx\n");
            buf_append(cb, wide ? "    shl rax, cl\n" : "    shl eax, cl\n");
        } else if (strcmp(op, ">>") == 0) {
            buf_append(cb, "    xchg rax, rcx\n");
            if (wide)
                buf_appendf(cb,
                            (in->flags & IRF_UNSIGNED) ? "    shr rax, cl\n" : "    sar rax, cl\n");
            else
                buf_appendf(cb,
                            (in->flags & IRF_UNSIGNED) ? "    shr eax, cl\n" : "    sar eax, cl\n");
        }
        emit_store_scalar(cx, in->dst);
        break;
    }
    case IR_UNOP: {
        const char *op = in->text ? in->text : "?";
        if (in->flags & IRF_FLOAT) {
            int is_f64 = (in->flags & IRF_F64) != 0;
            emit_load_float(cx, in->a);
            if (strcmp(op, "-") == 0) {
                buf_append(cb, "    pxor xmm1, xmm1\n");
                buf_appendf(cb, is_f64 ? "    subsd xmm1, xmm0\n" : "    subss xmm1, xmm0\n");
                buf_append(cb, "    movaps xmm0, xmm1\n");
                emit_store_float(cx, in->dst, is_f64);
            } else if (strcmp(op, "!") == 0) {
                buf_append(cb, "    pxor xmm1, xmm1\n");
                buf_appendf(cb, is_f64 ? "    ucomisd xmm1, xmm0\n" : "    ucomiss xmm1, xmm0\n");
                buf_append(cb, "    sete al\n    movzx eax, al\n");
                emit_store_scalar(cx, in->dst);
            }
            break;
        }
        emit_load_scalar(cx, in->a);
        int wide = (in->flags & IRF_WIDE) != 0;
        int wide128 = (in->flags & IRF_WIDE128) != 0;
        if (strcmp(op, "-") == 0) {
            if (wide128)
                buf_append(cb, "    not rax\n    not rdx\n    add rax, 1\n    adc rdx, 0\n");
            else
                buf_append(cb, wide ? "    neg rax\n" : "    neg eax\n");
        } else if (strcmp(op, "!") == 0) {
            if (wide128)
                buf_append(cb, "    or rax, rdx\n");
            buf_appendf(cb, wide ? "    test rax, rax\n" : "    test eax, eax\n");
            buf_append(cb, "    sete al\n    movzx eax, al\n");
            if (wide128)
                buf_append(cb, "    xor edx, edx\n");
        } else if (strcmp(op, "~") == 0) {
            if (wide128)
                buf_append(cb, "    not rax\n    not rdx\n");
            else
                buf_append(cb, wide ? "    not rax\n" : "    not eax\n");
        }
        emit_store_scalar(cx, in->dst);
        break;
    }
    case IR_CAST: {
        VarType src = in->a.type;
        VarType dst = in->type;
        int mode = in->flags & 0xFF;
        /* TC-0164 S2：128 位与整型之间的显式/隐式转换 */
        if (is_128bit_type(dst)) {
            if (is_float_type(src)) {
                diag_error(g_emit_path, in->line, 0,
                           "cast between i128/u128 and floating point is not supported");
                g_emit_error = 1;
                break;
            }
            emit_load_scalar(cx, in->a);
            if (!is_128bit_type(src)) {
                if (is_signed_integer_type(src)) {
                    emit_integer_extension(cb, src);
                    buf_append(cb, "    cqo\n");
                } else {
                    buf_append(cb, "    xor edx, edx\n");
                }
            }
            emit_store_scalar(cx, in->dst);
            break;
        }
        if (is_128bit_type(src)) {
            if (is_float_type(dst)) {
                diag_error(g_emit_path, in->line, 0,
                           "cast between i128/u128 and floating point is not supported");
                g_emit_error = 1;
                break;
            }
            emit_load_scalar(cx, in->a);
            emit_integer_cast_conversion(cb, TYPE_I64, dst);
            emit_store_scalar(cx, in->dst);
            break;
        }
        if (mode == IRC_CAST) {
            if (is_float_type(src)) {
                emit_load_float(cx, in->a);
                emit_float_to_integer_cast(cb, src, dst);
                emit_store_scalar(cx, in->dst);
            } else {
                emit_load_scalar(cx, in->a);
                if (type_is_pointer(src) || type_is_pointer(dst))
                    emit_integer_extension(cb, src);
                else
                    emit_integer_cast_conversion(cb, src, dst);
                emit_store_scalar(cx, in->dst);
            }
        } else if (mode == IRC_TO_FLOAT) {
            if (is_float_type(src))
                emit_load_float(cx, in->a);
            else
                emit_load_scalar(cx, in->a);
            emit_to_float_conversion(cb, src, dst);
            emit_store_float(cx, in->dst, dst == TYPE_F64);
        } else if (mode == IRC_ASSIGN) {
            emit_load_scalar(cx, in->a);
            emit_assign_conversion(cb, src, dst);
            if (is_float_type(dst))
                emit_store_float(cx, in->dst, dst == TYPE_F64);
            else
                emit_store_scalar(cx, in->dst);
        } else { /* IRC_CALL_ARG */
            if (is_float_type(src))
                emit_load_float(cx, in->a);
            else
                emit_load_scalar(cx, in->a);
            emit_call_arg_conversion(cb, src, dst);
            if (is_float_type(dst))
                emit_store_float(cx, in->dst, dst == TYPE_F64);
            else
                emit_store_scalar(cx, in->dst);
        }
        break;
    }
    case IR_TOBOOL: {
        emit_load_result(cx, in->a, in->a.type);
        emit_truth_test(cx, in->a.type);
        emit_store_scalar(cx, in->dst);
        break;
    }
    case IR_STRUCT_COPY: {
        emit_load_scalar(cx, in->b);
        buf_append(cb, "    mov r11, rax\n");
        emit_load_scalar(cx, in->a);
        emit_struct_copy_regs(cb, (int)in->imm);
        break;
    }
    case IR_ZERO_MEM:
        emit_zero_mem(cx, in);
        break;
    case IR_CALL:
        emit_call(cx, in);
        break;
    case IR_INTRINSIC:
        if (in->intrinsic == IRI_TRAP) {
            /* 终止兜底不依赖宿主 I/O，静态用户程序与 freestanding 均可发射。 */
            emit_trap(cx);
            break;
        }
        if (g_user_program && in->intrinsic != IRI_STR_LEN && in->intrinsic != IRI_STR_SLICE &&
            in->intrinsic != IRI_POPCNT && in->intrinsic != IRI_TZCNT &&
            in->intrinsic != IRI_LZCNT) {
            diag_error(g_emit_path, in->line, 0,
                       "host I/O intrinsics are not supported in static user programs");
            g_emit_error = 1;
            break;
        }
        if (in->intrinsic == IRI_PANIC_DEFAULT) {
            emit_panic_default(cx, in);
            break;
        }
        emit_intrinsic(cx, in);
        break;
    case IR_ATOMIC_FETCH_ADD: {
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    mov r11, rax\n");
        emit_load_scalar(cx, in->b);
        emit_atomic_xadd_mem(cb, in->type);
        emit_atomic_extend(cb, in->type);
        emit_store_result(cx, in->dst, in->type);
        break;
    }
    case IR_ATOMIC_EXCHANGE: {
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    mov r11, rax\n");
        emit_load_scalar(cx, in->b);
        emit_atomic_xchg_mem(cb, in->type);
        emit_atomic_extend(cb, in->type);
        emit_store_result(cx, in->dst, in->type);
        break;
    }
    case IR_ATOMIC_CMPXCHG: {
        emit_load_scalar(cx, in->a);
        buf_append(cb, "    mov r11, rax\n");
        emit_load_scalar(cx, in->c); /* desired -> rcx */
        buf_append(cb, "    mov rcx, rax\n");
        emit_load_scalar(cx, in->b); /* expected -> rax（累加器） */
        emit_atomic_cmpxchg_mem(cb, in->type);
        emit_store_result(cx, in->dst, TYPE_BOOL);
        break;
    }
    case IR_FENCE:
        if (in->atomic_order == IR_ORD_SEQ_CST)
            buf_append(cb, "    mfence\n");
        break;
    case IR_JMP:
        buf_appendf(cb, "    jmp matum_L%d\n", in->label);
        break;
    case IR_JZ:
        emit_jump_if_zero(cx, in->a, in->label);
        break;
    case IR_RET: {
        if (in->flags & IRF_SRET) {
            emit_sret_return_ptr(cx);
        } else if (in->flags & IRF_RET_VAL) {
            emit_load_result(cx, in->a, in->type);
        }
        /* ADR-0051 决策 2：#[panic_handler] 的每个返回点都接终止兜底，处理器不得返回。 */
        if (cx->fn && cx->fn->is_panic_handler)
            emit_trap(cx);
        emit_function_epilogue(cx);
        break;
    }
    case IR_ASM: {
        if (g_user_program) {
            diag_error(g_emit_path, in->line, 0,
                       "inline assembly is not supported in static user programs");
            g_emit_error = 1;
            break;
        }
        if (in->text) {
            if (inline_asm_render(cb, in->text, in->line, g_emit_path, g_target) != 0)
                g_emit_error = 1;
        }
        break;
    }
    default:
        break;
    }
}

/* ============================================================
 * 栈帧布局
 * ============================================================ */

/* 解析 ##tN 的 N；命名不合约定时返回 -1（调用方退化为不复用）。 */
static int temp_number(const char *name) {
    if (!name || strncmp(name, "##t", 3) != 0)
        return -1;
    const char *p = name + 3;
    if (*p < '0' || *p > '9')
        return -1;
    int v = 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10 + (*p - '0');
        if (v > 1000000)
            return -1;
        p++;
    }
    return *p == '\0' ? v : -1;
}

/* 登记一次临时值出现。
 *
 * 区间起点取**首次出现的任何位置**（不管它是 dst 还是源操作数），而不是
 * 「首次作为 dst 的位置」：少数指令（如 IR_STRUCT_COPY）把目标写在 dst 上
 * 但并不真正定义一个新临时值，若强行按 dst 判定起点，会把「先用后定义」
 * 的区间起点推到使用之后，导致槽位被提前回收。取首次出现位置只会让区间
 * 变大（更保守），不会漏判。 */
static void note_temp(EmitCtx *cx, IrOperand op, int pos) {
    if (op.kind != IRV_TEMP || !op.name)
        return;
    int idx = temp_number(op.name);
    if (idx < 0) {
        /* 命名不合约定：退化为全程存活的固定槽，保守但正确 */
        slot_add(cx, op.name, op.type, type_aggregate_name(op.type), 0, 0, is_string_type(op.type),
                 0, 0);
        return;
    }
    if (idx >= cx->tmps_cap) {
        int cap = cx->tmps_cap ? cx->tmps_cap : 64;
        while (cap <= idx)
            cap *= 2;
        cx->tmps = (TempLive *)realloc(cx->tmps, sizeof(TempLive) * (size_t)cap);
        memset(cx->tmps + cx->tmps_cap, 0, sizeof(TempLive) * (size_t)(cap - cx->tmps_cap));
        cx->tmps_cap = cap;
    }
    TempLive *t = &cx->tmps[idx];
    if (!t->seen) {
        t->seen = 1;
        t->name = op.name;
        t->type = op.type;
        t->struct_name = type_aggregate_name(op.type);
        t->is_string = is_string_type(op.type);
        t->def_pos = pos;
        t->last_use = pos;
        return;
    }
    if (pos > t->last_use)
        t->last_use = pos;
}

static void layout_function(EmitCtx *cx, IrFunc *fn) {
    /* 第一遍：sret / 形参 / 局部声明。它们可在循环里被反复读写，
     * 生命周期无法用「定义到最后一用」刻画，因此全程存活、不参与复用。 */
    if (fn->sret_name)
        slot_add(cx, fn->sret_name, type_make_pointer(TYPE_VOID), NULL, 0, 0, 0, 0, 1);
    SysvValue sret_value;
    const char *ret_agg = type_aggregate_name(fn->ret_type);
    if (abi_for_func(fn)->is_sysv && fn->sret_name &&
        sysv_return_is_direct(fn->ret_type, ret_agg, &sret_value))
        slot_add(cx, "__matum_sysv_sret_buffer", fn->ret_type, ret_agg, 0, 0, 0, 0, 0);

    for (int i = 0; i < fn->param_count; i++) {
        IrParam *p = &fn->params[i];
        slot_add(cx, p->name, p->type, type_aggregate_name(p->type), p->is_array, p->is_array,
                 is_string_type(p->type), 0, 0);
    }

    for (int i = 0; i < fn->code_count; i++) {
        IrInstr *in = &fn->code[i];
        if (in->op == IR_LOCAL_DECL) {
            slot_add(cx, in->a.name, in->a.type, type_aggregate_name(in->a.type), in->a.is_array,
                     in->a.is_param, in->a.is_string, (int)in->imm, 0);
        }
    }

    /* 第二遍：登记临时值的活跃区间 */
    for (int i = 0; i < fn->code_count; i++) {
        IrInstr *in = &fn->code[i];
        int pos = i + 1;
        note_temp(cx, in->dst, pos);
        note_temp(cx, in->a, pos);
        note_temp(cx, in->b, pos);
        note_temp(cx, in->c, pos);
        for (int k = 0; k < in->arg_count; k++)
            note_temp(cx, in->args[k].op, pos);
    }

    /* 第三遍：按编号顺序分配。##tN 的 N 随生成单调递增，因此编号顺序
     * 就是定义顺序；只定义未使用的临时值区间退化为 [def, def]，立即可回收。 */
    for (int idx = 0; idx < cx->tmps_cap; idx++) {
        TempLive *t = &cx->tmps[idx];
        if (!t->seen)
            continue;
        int def_pos = t->def_pos > 0 ? t->def_pos : t->last_use;
        if (t->last_use < def_pos)
            t->last_use = def_pos;
        slot_add_reusable(cx, t->name, t->type, t->struct_name, t->is_string, def_pos, t->last_use);
    }
}

/* ============================================================
 * 函数发射
 * ============================================================ */

static int param_is_aggregate_value(const IrParam *p) {
    if (p->is_array)
        return 0;
    if (type_is_dyn_trait(p->type))
        return 1;
    const char *agg = type_aggregate_name(p->type);
    if (!agg || !agg[0])
        return 0;
    if (type_is_struct(p->type))
        return !type_is_pointer(p->type);
    return type_is_enum(p->type) && sysv_enum_has_payload(agg);
}

static SysvValue sysv_describe_param(const IrParam *param) {
    if (param->is_array)
        return sysv_describe_value(TYPE_USIZE, NULL, 0);
    return sysv_describe_value(param->type, type_aggregate_name(param->type),
                               sysv_param_is_aggregate(param));
}

static void sysv_store_stack_scalar(CodeBuf *cb, int source_offset, int destination_offset,
                                    int size) {
    buf_appendf(cb, "    mov r10, qword ptr [rbp + %d]\n", source_offset);
    if (size >= 8)
        buf_appendf(cb, "    mov qword ptr [rbp %d], r10\n", destination_offset);
    else if (size >= 4)
        buf_appendf(cb, "    mov dword ptr [rbp %d], r10d\n", destination_offset);
    else if (size >= 2)
        buf_appendf(cb, "    mov word ptr [rbp %d], r10w\n", destination_offset);
    else
        buf_appendf(cb, "    mov byte ptr [rbp %d], r10b\n", destination_offset);
}

static void emit_params_sysv(EmitCtx *cx, IrFunc *fn, CodeBuf *cb, const BackendAbi *abi) {
    SysvArgPlan *plans = sysv_alloc_plans(fn->param_count);
    if (!plans)
        return;
    SysvValue return_value;
    int direct_sret =
        fn->sret_name &&
        sysv_return_is_direct(fn->ret_type, type_aggregate_name(fn->ret_type), &return_value);
    int gp = 0, xmm = 0, stack = 0;
    if (fn->sret_name && !direct_sret)
        gp++;
    for (int i = 0; i < fn->param_count; i++) {
        plans[i].value = sysv_describe_param(&fn->params[i]);
        sysv_assign_arg(&plans[i], &gp, &xmm, &stack, abi);
    }

    if (fn->sret_name) {
        Slot *s = slot_find(cx, fn->sret_name);
        if (s && direct_sret) {
            Slot *buffer = slot_find(cx, "__matum_sysv_sret_buffer");
            if (buffer) {
                buf_appendf(cb,
                            "    lea rax, [rbp %d]\n"
                            "    mov qword ptr [rbp %d], rax\n",
                            buffer->off, s->off);
            }
        } else if (s) {
            buf_appendf(cb, "    mov qword ptr [rbp %d], %s\n", s->off, abi->param_regs64[0]);
        }
    }

    gp = fn->sret_name && !direct_sret ? 1 : 0;
    xmm = 0;
    for (int i = 0; i < fn->param_count; i++) {
        IrParam *param = &fn->params[i];
        Slot *slot = slot_find(cx, param->name);
        SysvArgPlan *plan = &plans[i];
        if (!slot)
            continue;

        if (plan->on_stack) {
            int source = abi->stack_param_base + plan->stack_offset;
            if (plan->value.aggregate) {
                buf_appendf(cb,
                            "    lea rax, [rbp + %d]\n"
                            "    lea r11, [rbp %d]\n",
                            source, slot->off);
                emit_struct_copy_regs(cb, plan->value.size);
            } else if (is_128bit_type(param->type)) {
                buf_appendf(cb,
                            "    mov r10, qword ptr [rbp + %d]\n"
                            "    mov qword ptr [rbp %d], r10\n",
                            source, slot->off);
                buf_appendf(cb,
                            "    mov r10, qword ptr [rbp + %d]\n"
                            "    mov qword ptr [rbp %d], r10\n",
                            source + 8, slot->len_off);
            } else if (is_float_type(param->type)) {
                buf_appendf(cb,
                            param->type == TYPE_F64 ? "    movsd xmm0, qword ptr [rbp + %d]\n"
                                                    : "    movss xmm0, dword ptr [rbp + %d]\n",
                            source);
                buf_appendf(cb,
                            param->type == TYPE_F64 ? "    movsd qword ptr [rbp %d], xmm0\n"
                                                    : "    movss dword ptr [rbp %d], xmm0\n",
                            slot->off);
            } else {
                int size = param->is_array ? 8 : type_size(param->type);
                sysv_store_stack_scalar(cb, source, slot->off, size);
            }
            continue;
        }

        if (plan->value.aggregate) {
            buf_appendf(cb, "    lea r11, [rbp %d]\n", slot->off);
            for (int c = 0; c < plan->value.chunks; c++) {
                int offset = c * 8;
                int bytes = plan->value.size - offset;
                if (bytes > 8)
                    bytes = 8;
                if (plan->value.classes[c] == SYSV_INTEGER) {
                    sysv_store_reg_to_chunk(cb, "r11", offset, bytes, SYSV_INTEGER,
                                            abi->param_regs64[plan->regs[c]]);
                } else if (plan->value.classes[c] == SYSV_SSE) {
                    char xmmreg[16];
                    snprintf(xmmreg, sizeof(xmmreg), "xmm%d", plan->regs[c]);
                    sysv_store_reg_to_chunk(cb, "r11", offset, bytes, SYSV_SSE, xmmreg);
                }
            }
        } else if (is_128bit_type(param->type)) {
            buf_appendf(cb, "    mov qword ptr [rbp %d], %s\n", slot->off,
                        abi->param_regs64[plan->regs[0]]);
            buf_appendf(cb, "    mov qword ptr [rbp %d], %s\n", slot->len_off,
                        abi->param_regs64[plan->regs[1]]);
        } else if (is_float_type(param->type)) {
            const char *xmmreg = abi->call_xmm_regs[plan->regs[0]];
            buf_appendf(cb,
                        param->type == TYPE_F64 ? "    movsd qword ptr [rbp %d], %s\n"
                                                : "    movss dword ptr [rbp %d], %s\n",
                        slot->off, xmmreg);
        } else {
            int size = param->is_array ? 8 : type_size(param->type);
            buf_appendf(cb, "    lea r11, [rbp %d]\n", slot->off);
            sysv_store_reg_to_chunk(cb, "r11", 0, size, SYSV_INTEGER,
                                    abi->param_regs64[plan->regs[0]]);
        }
    }
    free(plans);
}

static void emit_params(EmitCtx *cx, IrFunc *fn, CodeBuf *body) {
    const BackendAbi *abi = abi_for_func(fn);
    if (abi->is_sysv) {
        emit_params_sysv(cx, fn, body, abi);
        return;
    }
    CodeBuf *cb = body;
    const char **pr32 = abi->param_regs32;
    const char **pr64 = abi->param_regs64;
    const char **pxmm = abi->call_xmm_regs;
    int max_slots = abi->max_param_slots;

    int gp = 0, xmm = 0, stack = 0;

    if (fn->sret_name) {
        Slot *s = slot_find(cx, fn->sret_name);
        if (gp < max_slots) {
            buf_appendf(cb, "    mov qword ptr [rbp %d], %s\n", s->off, pr64[gp]);
        } else if (abi->read_stack_params) {
            buf_appendf(cb,
                        "    mov rax, qword ptr [rbp + %d]\n"
                        "    mov qword ptr [rbp %d], rax\n",
                        abi->stack_param_base + stack * 8, s->off);
            stack++;
        }
        gp++;
    }

    for (int i = 0; i < fn->param_count; i++) {
        IrParam *p = &fn->params[i];
        Slot *s = slot_find(cx, p->name);
        if (!s)
            continue;

        if (is_128bit_type(p->type)) {
            int low_ok = gp < max_slots;
            int high_ok = gp + 1 < max_slots;
            if (low_ok) {
                buf_appendf(cb, "    mov qword ptr [rbp %d], %s\n", s->off, pr64[gp]);
            } else if (abi->read_stack_params) {
                buf_appendf(cb,
                            "    mov rax, qword ptr [rbp + %d]\n"
                            "    mov qword ptr [rbp %d], rax\n",
                            abi->stack_param_base + stack * 8, s->off);
                stack++;
            }
            if (high_ok) {
                buf_appendf(cb, "    mov qword ptr [rbp %d], %s\n", s->len_off, pr64[gp + 1]);
            } else if (abi->read_stack_params) {
                buf_appendf(cb,
                            "    mov rax, qword ptr [rbp + %d]\n"
                            "    mov qword ptr [rbp %d], rax\n",
                            abi->stack_param_base + stack * 8, s->len_off);
                stack++;
            }
            gp += 2;
            continue;
        }

        if (param_is_aggregate_value(p)) {
            int sz = type_size_named(p->type, type_aggregate_name(p->type));
            if (gp < max_slots)
                buf_appendf(cb, "    mov rax, %s\n", pr64[gp]);
            else if (abi->read_stack_params) {
                buf_appendf(cb, "    mov rax, qword ptr [rbp + %d]\n",
                            abi->stack_param_base + stack * 8);
                stack++;
            }
            buf_appendf(cb, "    lea r11, [rbp %d]\n", s->off);
            emit_struct_copy_regs(cb, sz);
            gp++;
            continue;
        }

        if (is_float_type(p->type)) {
            if (xmm < abi->call_max_xmm) {
                buf_appendf(cb,
                            p->type == TYPE_F64 ? "    movsd qword ptr [rbp %d], %s\n"
                                                : "    movss dword ptr [rbp %d], %s\n",
                            s->off, pxmm[xmm]);
                xmm++;
            } else if (abi->read_stack_params) {
                if (p->type == TYPE_F64)
                    buf_appendf(cb,
                                "    movsd xmm0, qword ptr [rbp + %d]\n"
                                "    movsd qword ptr [rbp %d], xmm0\n",
                                abi->stack_param_base + stack * 8, s->off);
                else
                    buf_appendf(cb,
                                "    movss xmm0, dword ptr [rbp + %d]\n"
                                "    movss dword ptr [rbp %d], xmm0\n",
                                abi->stack_param_base + stack * 8, s->off);
                stack++;
            }
            continue;
        }

        if (is_string_type(p->type)) {
            if (gp < max_slots)
                buf_appendf(cb, "    mov qword ptr [rbp %d], %s\n", s->off, pr64[gp]);
            else if (abi->read_stack_params) {
                buf_appendf(cb,
                            "    mov rax, qword ptr [rbp + %d]\n"
                            "    mov qword ptr [rbp %d], rax\n",
                            abi->stack_param_base + stack * 8, s->off);
                stack++;
            }
            gp++;
            if (gp < max_slots)
                buf_appendf(cb, "    mov qword ptr [rbp %d], %s\n", s->len_off, pr64[gp]);
            else if (abi->read_stack_params) {
                buf_appendf(cb,
                            "    mov rax, qword ptr [rbp + %d]\n"
                            "    mov qword ptr [rbp %d], rax\n",
                            abi->stack_param_base + stack * 8, s->len_off);
                stack++;
            }
            gp++;
            continue;
        }

        if (gp < max_slots) {
            if (p->is_array || is_64bit_type(p->type) || type_is_pointer(p->type))
                buf_appendf(cb, "    mov qword ptr [rbp %d], %s\n", s->off, pr64[gp]);
            else
                buf_appendf(cb, "    mov dword ptr [rbp %d], %s\n", s->off, pr32[gp]);
        } else if (abi->read_stack_params) {
            if (p->is_array || is_64bit_type(p->type) || type_is_pointer(p->type))
                buf_appendf(cb,
                            "    mov rax, qword ptr [rbp + %d]\n"
                            "    mov qword ptr [rbp %d], rax\n",
                            abi->stack_param_base + stack * 8, s->off);
            else
                buf_appendf(cb,
                            "    mov eax, dword ptr [rbp + %d]\n"
                            "    mov dword ptr [rbp %d], eax\n",
                            abi->stack_param_base + stack * 8, s->off);
            stack++;
        }
        gp++;
    }
}

/* 分配函数栈帧。
 *
 * Windows 的栈是按需提交的：只有写入触发 guard page 才会把下一页提交进来。
 * 序言一次性 `sub rsp, N`（N 可达数十 KB）后直接写帧底部，等于跳过中间所有
 * guard page，落到「已保留但未提交」的内存 → 0xC0000005（BUG-011）。
 * 帧达到一页时改为逐页探测，每降一页触碰一次，让系统逐页提交。
 *
 * Linux 不需要：内核在缺页时自动扩展栈，多探测反而是多余指令。 */
static void emit_stack_alloc(CodeBuf *out, int frame) {
    if (frame < 4096 || g_target != CODEGEN_MASM) {
        buf_appendf(out, "    sub rsp, %d\n", frame);
        return;
    }

    int id = ++g_probe_label;
    buf_appendf(out, "    mov eax, %d\n", frame);
    buf_appendf(out, "matum_sp%d:\n", id);
    buf_append(out, "    sub rsp, 4096\n");
    buf_append(out, "    or dword ptr [rsp], 0\n");
    buf_append(out, "    sub eax, 4096\n");
    buf_append(out, "    cmp eax, 4096\n");
    buf_appendf(out, "    jae matum_sp%d\n", id);
    /* 剩余不足一页的部分；eax 在每轮减去 4096 后仍 >= 0，无符号回绕不会发生 */
    buf_append(out, "    sub rsp, rax\n");
}

static void emit_function(EmitCtx *cx, IrFunc *fn) {
    char fname[160];
    resolve_func_link_name(fn->export_name, fn->name, fn->sym_is_user, fn->sym_overloaded,
                           fn->sym_overload_index, fn->sym_plain_extern, fname, sizeof(fname));

    CodeBuf *out = cx->cb;
    if (g_freestanding && !g_is_library_unit &&
        ((g_freestanding_entry && strcmp(fn->name, g_freestanding_entry) == 0) ||
         fn->is_exported) &&
        !fn->export_name && strcmp(fname, fn->name) != 0) {
        buf_appendf(out, "%s:\n", fn->name);
    }
    g_be->emit_func_label(out, fname);
    if (g_user_program && strcmp(fn->name, "sys_putstr") == 0) {
        buf_append(out, "    push rdi\n    mov rdi, rcx\n    xor eax, eax\n"
                        "    syscall\n    pop rdi\n    ret\n\n");
        return;
    }
    if (g_user_program && strcmp(fn->name, "sys_exit") == 0) {
        buf_append(out, "    mov rdi, rcx\n    mov eax, 1\n    syscall\n"
                        "matum_user_exit_returned:\n    jmp matum_user_exit_returned\n\n");
        return;
    }
    if (fn->is_naked) {
        cx->fn = fn;
        cx->error = 0;
        for (int i = 0; i < fn->code_count; i++)
            emit_instr(cx, &fn->code[i]);
        g_be->emit_func_end(out, fname);
        return;
    }
    if (fn->is_interrupt)
        buf_append(out, "    push rax\n    push rbx\n    push rcx\n    push rdx\n"
                        "    push rsi\n    push rdi\n    push r8\n    push r9\n"
                        "    push r10\n    push r11\n    push r12\n    push r13\n"
                        "    push r14\n    push r15\n    cld\n");
    buf_append(out, "    push rbp\n    mov rbp, rsp\n");

    memset(cx->slots, 0, sizeof(Slot) * cx->cap);
    cx->count = 0;
    cx->pool_count = 0;
    if (cx->tmps_cap > 0)
        memset(cx->tmps, 0, sizeof(TempLive) * (size_t)cx->tmps_cap);
    cx->stack_size = 0;
    cx->fn = fn;
    cx->last_debug_line = 0;
    cx->error = 0;

    layout_function(cx, fn);

    int frame = align_to(cx->stack_size, 16);
    if (frame < 16)
        frame = 16;

    CodeBuf body;
    buf_init(&body);
    cx->cb = &body;
    emit_params(cx, fn, &body);

    for (int i = 0; i < fn->code_count; i++) {
        /* ADR-0084 S2: opportunistic baseline x86-64 cmovne at -O1 for simple
         * branchless `if (cond) { local = scalar; }`. Keep IR_LABEL emitted next. */
        if (g_opt_level >= 1 && i + 2 < fn->code_count && fn->code[i].op == IR_JZ &&
            fn->code[i + 1].op == IR_STORE && fn->code[i + 2].op == IR_LABEL &&
            fn->code[i + 2].label == fn->code[i].label) {
            const IrInstr *jz = &fn->code[i];
            const IrInstr *st = &fn->code[i + 1];
            VarType ct = jz->a.type;
            VarType dt = st->dst.type;
            VarType vt = st->a.type;
            int dsz = type_size(dt);
            int ok = !jz->a.is_string && !is_float_type(ct) && ct != TYPE_I128 && ct != TYPE_U128 &&
                     st->dst.kind == IRV_LOCAL && !st->dst.is_array && !st->dst.is_string &&
                     !is_float_type(dt) && dt != TYPE_I128 && dt != TYPE_U128 &&
                     (dsz == 4 || dsz == 8) && (st->a.kind == IRV_IMM || st->a.kind == IRV_LOCAL) &&
                     !st->a.is_array && !st->a.is_string && !is_float_type(vt) && vt != TYPE_I128 &&
                     vt != TYPE_U128 && !(st->flags & (IRF_VOLATILE | IRF_ATOMIC));
            if (ok) {
                emit_load_scalar(cx, st->dst);
                buf_append(&body, "    mov rdx, rax\n");
                emit_load_scalar(cx, st->a);
                buf_append(&body, "    mov rcx, rax\n");
                emit_load_scalar(cx, jz->a);
                if (type_size(ct) <= 4)
                    buf_append(&body, "    test eax, eax\n");
                else
                    buf_append(&body, "    test rax, rax\n");
                buf_append(&body, "    cmovne rdx, rcx\n");
                buf_append(&body, "    mov rax, rdx\n");
                emit_store_scalar(cx, st->dst);
                i += 1;
                continue;
            }
        }
        emit_instr(cx, &fn->code[i]);
    }

    cx->cb = out;
    emit_stack_alloc(out, frame);
    buf_append(out, body.buf);
    free(body.buf);

    if (strcmp(fn->name, "main") == 0) {
        buf_append(out, "    xor eax, eax\n");
        emit_function_epilogue(cx);
    } else if (fn->is_void) {
        /* ADR-0051 决策 2：处理器函数体落空返回同样接终止兜底（显式 return 在 IR_RET 处处理）。 */
        if (fn->is_panic_handler)
            emit_trap(cx);
        emit_function_epilogue(cx);
    }
    g_be->emit_func_end(out, fname);
}

/* ============================================================
 * 程序发射
 * ============================================================ */

static int name_is_intrinsic(const char *name) {
    return strcmp(name, "__write_cp") == 0 || strcmp(name, "__read_byte") == 0 ||
           strcmp(name, "__str_len") == 0 || strcmp(name, "__write_byte") == 0 ||
           strcmp(name, "__str_slice") == 0 || strcmp(name, "__file_open") == 0 ||
           strcmp(name, "__file_close") == 0 || strcmp(name, "__file_read") == 0 ||
           strcmp(name, "__file_write") == 0;
}

/* 堆钩子保留符号（ADR-0027）：malloc/realloc/free 不参与名字改编。 */
static int is_heap_hook_name(const char *name) {
    return strcmp(name, "malloc") == 0 || strcmp(name, "realloc") == 0 || strcmp(name, "free") == 0;
}

static const IrProgram *g_cur_program = NULL;

/* 函数是否以给定链接名定义（含 #[export_name]/extern "<abi>" 覆盖后的对外名）。 */
static int function_defines_link_name(const IrFunc *fn, const char *sym) {
    if (strcmp(fn->name, sym) == 0)
        return 1;
    char resolved[160];
    resolve_func_link_name(fn->export_name, fn->name, fn->sym_is_user, fn->sym_overloaded,
                           fn->sym_overload_index, fn->sym_plain_extern, resolved,
                           sizeof(resolved));
    return strcmp(resolved, sym) == 0;
}

static void mark_func_reachable(unsigned char *reachable, int *queue, int *qtail, int idx) {
    if (!reachable[idx]) {
        reachable[idx] = 1;
        queue[(*qtail)++] = idx;
    }
}

static void mark_link_name_reachable(const IrProgram *p, char (*link_names)[160],
                                     unsigned char *reachable, int *queue, int *qtail,
                                     const char *cname, const char *raw_name) {
    int matched = 0;
    for (int j = 0; j < p->func_count; j++) {
        if (strcmp(link_names[j], cname) == 0) {
            mark_func_reachable(reachable, queue, qtail, j);
            matched = 1;
        }
    }
    if (!matched && raw_name) {
        for (int j = 0; j < p->func_count; j++) {
            if (strcmp(p->funcs[j].name, raw_name) == 0)
                mark_func_reachable(reachable, queue, qtail, j);
        }
    }
}

/* TC-0282：按调用图可达性裁剪未被引用且非根的预置库函数（!from_input）。
 * 确定性（P-01）：按 funcs 数组顺序遍历，不依赖指针哈希或时间戳。 */
static unsigned char *compute_reachable_funcs(const IrProgram *p) {
    int n = p->func_count;
    if (n <= 0)
        return NULL;
    unsigned char *reachable = (unsigned char *)calloc((size_t)n, sizeof(unsigned char));
    if (!reachable)
        return NULL;

    /* 库单元模式或未标记任何输入函数时保守保留全部函数 */
    int has_input_func = 0;
    for (int i = 0; i < n; i++) {
        if (p->funcs[i].from_input) {
            has_input_func = 1;
            break;
        }
    }
    if (g_is_library_unit || !has_input_func) {
        memset(reachable, 1, (size_t)n);
        return reachable;
    }

    char (*link_names)[160] = (char (*)[160])malloc(sizeof(char[160]) * (size_t)n);
    int *queue = (int *)malloc(sizeof(int) * (size_t)n);
    if (!link_names || !queue) {
        free(link_names);
        free(queue);
        memset(reachable, 1, (size_t)n);
        return reachable;
    }

    int qhead = 0, qtail = 0;
    for (int i = 0; i < n; i++) {
        const IrFunc *fn = &p->funcs[i];
        resolve_func_link_name(fn->export_name, fn->name, fn->sym_is_user, fn->sym_overloaded,
                               fn->sym_overload_index, fn->sym_plain_extern, link_names[i],
                               sizeof(link_names[i]));
        int is_root = (fn->from_input && !fn->is_from_lib) ||
                      ((g_emit_package_publics || g_freestanding) && fn->is_exported) ||
                      (fn->export_name && fn->export_name[0]) || fn->is_panic_handler ||
                      fn->is_naked || fn->is_interrupt || (fn->section && fn->section[0]) ||
                      strcmp(fn->name, "main") == 0 || strcmp(fn->name, "_start") == 0 ||
                      strcmp(fn->name, "matum_start") == 0 ||
                      (g_freestanding && g_freestanding_entry &&
                       strcmp(fn->name, g_freestanding_entry) == 0) ||
                      ((g_freestanding || g_emit_package_publics) && is_heap_hook_name(fn->name)) ||
                      (g_user_program && strcmp(fn->name, "sys_exit") == 0);
        if (is_root)
            mark_func_reachable(reachable, queue, &qtail, i);
    }

    while (qhead < qtail) {
        int fi = queue[qhead++];
        const IrFunc *fn = &p->funcs[fi];
        for (int k = 0; k < fn->code_count; k++) {
            const IrInstr *in = &fn->code[k];
            if (in->op == IR_CALL && !(in->flags & IRF_INDIRECT) && in->sym_name) {
                char cname[160];
                resolve_func_link_name(in->sym_export_name, in->sym_name, in->sym_is_user,
                                       in->sym_overloaded, in->sym_overload_index,
                                       in->sym_plain_extern, cname, sizeof(cname));
                mark_link_name_reachable(p, link_names, reachable, queue, &qtail, cname,
                                         in->sym_name);
            }
            if (in->op == IR_ASM && in->text) {
                for (int j = 0; j < n; j++) {
                    if (reachable[j])
                        continue;
                    if ((link_names[j][0] && strstr(in->text, link_names[j]) != NULL) ||
                        (p->funcs[j].name && strstr(in->text, p->funcs[j].name) != NULL)) {
                        mark_func_reachable(reachable, queue, &qtail, j);
                    }
                }
            }
            int has_func_op = (in->dst.kind == IRV_FUNC || in->a.kind == IRV_FUNC ||
                               in->b.kind == IRV_FUNC || in->c.kind == IRV_FUNC);
            if (!has_func_op) {
                for (int ai = 0; ai < in->arg_count; ai++) {
                    if (in->args[ai].op.kind == IRV_FUNC) {
                        has_func_op = 1;
                        break;
                    }
                }
            }
            if (has_func_op) {
                if (in->sym_name) {
                    char cname[160];
                    resolve_func_link_name(in->sym_export_name, in->sym_name, in->sym_is_user,
                                           in->sym_overloaded, in->sym_overload_index,
                                           in->sym_plain_extern, cname, sizeof(cname));
                    mark_link_name_reachable(p, link_names, reachable, queue, &qtail, cname,
                                             in->sym_name);
                }
                const IrOperand *ops[4] = {&in->dst, &in->a, &in->b, &in->c};
                for (int o = 0; o < 4; o++) {
                    if (ops[o]->kind == IRV_FUNC && ops[o]->name) {
                        for (int j = 0; j < n; j++) {
                            if (strcmp(p->funcs[j].name, ops[o]->name) == 0 ||
                                strcmp(link_names[j], ops[o]->name) == 0)
                                mark_func_reachable(reachable, queue, &qtail, j);
                        }
                    }
                }
                for (int ai = 0; ai < in->arg_count; ai++) {
                    const IrOperand *ao = &in->args[ai].op;
                    if (ao->kind == IRV_FUNC && ao->name) {
                        for (int j = 0; j < n; j++) {
                            if (strcmp(p->funcs[j].name, ao->name) == 0 ||
                                strcmp(link_names[j], ao->name) == 0)
                                mark_func_reachable(reachable, queue, &qtail, j);
                        }
                    }
                }
            }
        }
    }

    free(link_names);
    free(queue);
    return reachable;
}

static int extern_needs_decl_impl(const char *name) {
    if (name_is_intrinsic(name))
        return 0;
    if (global_is_extern_link(g_cur_program, name))
        return 0;
    for (int i = 0; i < g_cur_program->func_count; i++) {
        if (strcmp(g_cur_program->funcs[i].name, name) == 0 && g_cur_program->funcs[i].sym_is_user)
            return 0;
        if (function_defines_link_name(&g_cur_program->funcs[i], name))
            return 0;
    }
    return 1;
}

/* 收集需要声明的 extern：用户声明 + 跨模块调用 + 目标后端内建 */
static int build_externs(char (*out)[64], int cap, const IrProgram *p,
                         const unsigned char *reachable) {
    int n = 0;
    for (int i = 0; i < p->extern_count && n < cap; i++) {
        snprintf(out[n], 64, "%s", p->externs[i]);
        n++;
    }
    for (int f = 0; f < p->func_count && n < cap; f++) {
        if (reachable && !reachable[f])
            continue;
        const IrFunc *fn = &p->funcs[f];
        for (int k = 0; k < fn->code_count && n < cap; k++) {
            const IrInstr *in = &fn->code[k];
            if (in->op != IR_CALL || !in->sym_name)
                continue;
            char mangled[160];
            resolve_func_link_name(in->sym_export_name, in->sym_name, in->sym_is_user,
                                   in->sym_overloaded, in->sym_overload_index, in->sym_plain_extern,
                                   mangled, sizeof(mangled));
            int defined = 0;
            for (int d = 0; d < p->func_count; d++) {
                if (strcmp(p->funcs[d].name, in->sym_name) == 0 ||
                    function_defines_link_name(&p->funcs[d], mangled)) {
                    defined = 1;
                    break;
                }
            }
            if (defined)
                continue;
            int dup = 0;
            for (int j = 0; j < n; j++) {
                if (strcmp(out[j], mangled) == 0) {
                    dup = 1;
                    break;
                }
            }
            if (!dup)
                snprintf(out[n++], 64, "%s", mangled);
        }
    }
    if (!g_freestanding) {
        for (int i = 0; i < g_be->builtin_extern_count && n < cap; i++) {
            int dup = 0;
            for (int k = 0; k < n; k++) {
                if (strcmp(out[k], g_be->builtin_externs[i]) == 0) {
                    dup = 1;
                    break;
                }
            }
            if (!dup) {
                snprintf(out[n], 64, "%s", g_be->builtin_externs[i]);
                n++;
            }
        }
    }
    return n;
}

void x64_emit_set_unit_mode(int is_library_unit, int emit_package_publics) {
    g_is_library_unit = is_library_unit;
    g_emit_package_publics = emit_package_publics;
}

void x64_emit_set_freestanding(int enabled, const char *entry_symbol) {
    g_freestanding = enabled ? 1 : 0;
    g_freestanding_entry = entry_symbol;
}

void x64_emit_set_source_path(const char *path) { g_emit_path = path; }

int x64_emit_had_error(void) { return g_emit_error; }

static void normalize_gas_to_tatum(CodeBuf *cb) {
    if (g_target != CODEGEN_GAS && g_target != CODEGEN_DARWIN)
        return;

    char *src = cb->buf;
    char *dst = cb->buf;
    while (*src) {
        if (strncmp(src, " ptr ", 5) == 0) {
            *dst++ = ' ';
            src += 5;
        } else {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
    cb->len = (int)(dst - cb->buf);
}

char *x64_emit_program(const IrProgram *program, CodegenTarget target) {
    g_be = g_win64_tatum && target == CODEGEN_GAS ? backend_select_win64_tatum()
                                                  : backend_select(target);
    g_target = target;
    g_probe_label = 0;
    g_cur_program = program;
    g_emit_error = 0;
    if (g_user_program) {
        int main_found = 0;
        for (int i = 0; i < program->func_count; i++) {
            const IrFunc *fn = &program->funcs[i];
            if (strcmp(fn->name, "main") == 0 && !fn->sym_overloaded && !fn->is_void &&
                (fn->ret_type == TYPE_I32 || fn->ret_type == TYPE_INT) &&
                (fn->param_count == 0 || fn->param_count == 3))
                main_found = 1;
        }
        if (!main_found) {
            diag_error(
                g_emit_path, 0, 0,
                "static user program requires main returning i32 with zero or three parameters");
            g_emit_error = 1;
        }
        if (program->extern_count > 0) {
            diag_error(g_emit_path, 0, 0,
                       "external symbols are not supported in static user programs");
            g_emit_error = 1;
        }
    }

    CodeBuf cb;
    buf_init(&cb);

    g_be->emit_file_header(&cb);
    /* CM-10 S3 / TC-0363: attribute the hosted _start runtime prologue to line 1 of
     * the source file, so tatum's single DWARF file_names entry (ADR-0099 D2/D3)
     * resolves to the .mtm source rather than the temporary assembler path. */
    int lead_debug_line = 0;
    if (g_debug_info && !g_freestanding && !g_is_library_unit && g_emit_path)
        x64_emit_debug_line(&cb, g_emit_path, 1, &lead_debug_line);

    unsigned char *reachable = compute_reachable_funcs(program);

    char (*externs)[64] = NULL;
    int extern_count = 0;
    int extern_cap = 1024;
    externs = (char (*)[64])malloc(sizeof(char[64]) * extern_cap);
    extern_count = build_externs(externs, extern_cap, program, reachable);
    if (g_be->emit_extern_data) {
        char emitted[256][128];
        int emitted_count = 0;
        for (int i = 0; i < program->global_count; i++) {
            const IrGlobal *g = &program->globals[i];
            if (g->is_extern) {
                /* 外部数据符号仅在实际被 IR 引用时按需发射，原名不改名 */
                int used = 0;
                for (int f = 0; f < program->func_count && !used; f++) {
                    if (reachable && !reachable[f])
                        continue;
                    const IrFunc *fn = &program->funcs[f];
                    for (int k = 0; k < fn->code_count && !used; k++) {
                        const IrInstr *in = &fn->code[k];
                        const IrOperand *ops[4] = {&in->dst, &in->a, &in->b, &in->c};
                        for (int o = 0; o < 4 && !used; o++) {
                            if (ops[o]->kind == IRV_GLOBAL && ops[o]->name &&
                                strcmp(ops[o]->name, g->name) == 0)
                                used = 1;
                        }
                        for (int ai = 0; ai < in->arg_count && !used; ai++) {
                            const IrOperand *ao = &in->args[ai].op;
                            if (ao->kind == IRV_GLOBAL && ao->name &&
                                strcmp(ao->name, g->name) == 0)
                                used = 1;
                        }
                    }
                }
                if (!used)
                    continue;
                int dup = 0;
                for (int d = 0; d < emitted_count; d++) {
                    if (strcmp(emitted[d], g->name) == 0) {
                        dup = 1;
                        break;
                    }
                }
                if (dup)
                    continue;
                if (emitted_count < 256)
                    snprintf(emitted[emitted_count++], 128, "%s", g->name);
                int sz = type_size_named(g->type, type_aggregate_name(g->type));
                int width_code = (g->kind == IRG_ARRAY || type_is_struct(g->type) || g->is_string ||
                                  (sz != 1 && sz != 2 && sz != 4 && sz != 8))
                                     ? -1
                                     : sz;
                g_be->emit_extern_data(&cb, g->name, width_code);
            } else if (g->is_external) {
                char sym[128];
                g_be->mangle_global(g->name, sym, sizeof(sym));
                g_be->emit_extern_data(&cb, sym,
                                       type_size_named(g->type, type_aggregate_name(g->type)));
            }
        }
    }
    if (g_be->emit_public) {
        for (int i = 0; i < program->func_count; i++) {
            const IrFunc *fn = &program->funcs[i];
            if (fn->export_name && fn->export_name[0])
                g_be->emit_public(&cb, fn->export_name);
        }
    }
    if (g_freestanding && !g_is_library_unit && g_be->emit_public) {
        for (int i = 0; i < program->func_count; i++) {
            const IrFunc *fn = &program->funcs[i];
            if (fn->export_name && fn->export_name[0])
                continue;
            if ((g_freestanding_entry && strcmp(fn->name, g_freestanding_entry) == 0) ||
                fn->is_exported || is_heap_hook_name(fn->name)) {
                g_be->emit_public(&cb, fn->name);
            }
        }
    }
    if (g_emit_package_publics) {
        if (!g_is_library_unit && !g_freestanding && g_be->emit_public) {
            g_be->emit_public(&cb, "malloc");
            g_be->emit_public(&cb, "realloc");
            g_be->emit_public(&cb, "free");
        }
        for (int i = 0; i < program->func_count; i++) {
            const IrFunc *fn = &program->funcs[i];
            if (fn->export_name && fn->export_name[0])
                continue;
            if (!fn->is_exported || strcmp(fn->name, "main") == 0)
                continue;
            if (g_freestanding && g_freestanding_entry &&
                strcmp(fn->name, g_freestanding_entry) == 0)
                continue;
            char sym[160];
            resolve_func_link_name(fn->export_name, fn->name, fn->sym_is_user, fn->sym_overloaded,
                                   fn->sym_overload_index, fn->sym_plain_extern, sym, sizeof(sym));
            g_be->emit_public(&cb, sym);
        }
    }
    if ((g_is_library_unit || g_freestanding) && g_be->emit_library_code_header)
        g_be->emit_library_code_header(&cb, externs, extern_count, extern_needs_decl_impl);
    else
        g_be->emit_code_header(&cb, externs, extern_count, extern_needs_decl_impl);
    free(externs);
    if (g_user_program) {
        buf_append(&cb, "global _start\n_start:\n"
                        "    mov rcx, [rsp]\n"
                        "    lea rdx, [rsp + 8]\n"
                        "    lea r8, [rdx + rcx*8 + 8]\n"
                        "    and rsp, -16\n    sub rsp, 32\n"
                        "    call main\n    mov ecx, eax\n    call sys_exit\n");
    }

    /* 函数 */
    EmitCtx cx;
    memset(&cx, 0, sizeof(cx));
    cx.prog = program;
    cx.cap = 64;
    cx.slots = (Slot *)malloc(sizeof(Slot) * cx.cap);
    cx.cb = &cb;
    cx.last_debug_line = lead_debug_line;

    const char *cur_code_sec = NULL;
    int ssa_label_counter = 900000;
    for (int i = 0; i < program->func_count; i++) {
        if (reachable && !reachable[i])
            continue;
        IrFunc *fn = &program->funcs[i];
        const char *want_sec = (fn->section && fn->section[0]) ? fn->section : NULL;
        if (want_sec != cur_code_sec &&
            (!want_sec || !cur_code_sec || strcmp(want_sec, cur_code_sec) != 0)) {
            if (want_sec && g_be->emit_named_section)
                g_be->emit_named_section(&cb, want_sec, BACKEND_SEC_CODE);
            else if (!want_sec && g_be->emit_code_section)
                g_be->emit_code_section(&cb);
            cur_code_sec = want_sec;
        }
        if (g_ssa_regalloc_prog && fn->from_input && fn->name) {
            const SsaFunc *matched_sf = NULL;
            for (int si = 0; si < g_ssa_regalloc_prog->func_count; si++) {
                const SsaFunc *sf = &g_ssa_regalloc_prog->funcs[si];
                if (sf->name && strcmp(sf->name, fn->name) == 0 &&
                    sf->sym_overload_index == fn->sym_overload_index) {
                    matched_sf = sf;
                    break;
                }
            }
            int skip_ssa_fast = 0;
            if (g_freestanding && !g_is_library_unit &&
                ((g_freestanding_entry && strcmp(fn->name, g_freestanding_entry) == 0) ||
                 fn->is_exported) &&
                !fn->export_name) {
                skip_ssa_fast = 1;
            }
            if (matched_sf && !skip_ssa_fast) {
                char fname[160];
                resolve_func_link_name(fn->export_name, fn->name, fn->sym_is_user,
                                       fn->sym_overloaded, fn->sym_overload_index,
                                       fn->sym_plain_extern, fname, sizeof(fname));
                const BackendAbi *abi =
                    g_be->default_abi
                        ? g_be->default_abi
                        : ((target == CODEGEN_GAS || target == CODEGEN_DARWIN) && !g_win64_tatum
                               ? &backend_abi_sysv
                               : &backend_abi_win64);
                int emit_debug_tatum =
                    g_debug_info &&
                    (g_target == CODEGEN_GAS || g_target == CODEGEN_DARWIN || g_win64_tatum);
                if (x64_ssa_try_emit_func(&cb, program, fn, g_ssa_regalloc_prog, matched_sf, g_be,
                                          abi, fname, &ssa_label_counter, emit_debug_tatum,
                                          g_emit_path))
                    continue;
            }
        }
        emit_function(&cx, fn);
    }

    free(reachable);
    free(cx.slots);
    free(cx.pool);
    free(cx.tmps);

    /* 字符串字面量 */
    if (program->string_count > 0) {
        g_be->emit_rodata_section(&cb);
        for (int i = 0; i < program->string_count; i++) {
            buf_appendf(&cb, "%s:\n", program->strings[i].label);
            const char *value = program->strings[i].value;
            int len = program->strings[i].len;
            for (int k = 0; k < len; k++)
                g_be->emit_db(&cb, (unsigned int)(unsigned char)value[k]);
            g_be->emit_db(&cb, 0);
        }
    }

    /* 浮点字面量 */
    if (program->float_count > 0) {
        g_be->emit_rodata_section(&cb);
        for (int i = 0; i < program->float_count; i++) {
            buf_appendf(&cb, "%s:\n", program->floats[i].label);
            g_be->emit_float_const(&cb, program->floats[i].value, program->floats[i].is_f64);
        }
    }

    /* 已初始化的全局变量 */
    int in_default_data = 0;
    int in_default_rodata = 0;
    const char *cur_data_sec = NULL;
    for (int i = 0; i < program->global_count; i++) {
        const IrGlobal *g = &program->globals[i];
        if (g->is_external || g->init_kind == IR_INIT_NONE)
            continue;
        const char *want_sec = (g->section && g->section[0]) ? g->section : NULL;
        if (want_sec) {
            if (!cur_data_sec || strcmp(cur_data_sec, want_sec) != 0) {
                if (g_be->emit_named_section)
                    g_be->emit_named_section(&cb, want_sec, BACKEND_SEC_DATA);
                cur_data_sec = want_sec;
                in_default_data = 0;
                in_default_rodata = 0;
            }
        } else if (g->is_rodata && g_be->emit_rodata_section) {
            if (!in_default_rodata) {
                g_be->emit_rodata_section(&cb);
                in_default_rodata = 1;
                in_default_data = 0;
                cur_data_sec = NULL;
            }
        } else if (!in_default_data) {
            g_be->emit_data_section(&cb);
            in_default_data = 1;
            in_default_rodata = 0;
            cur_data_sec = NULL;
        }
        char sym[160];
        resolve_global_link_name(program, g->name, sym, sizeof(sym));
        g_be->emit_public(&cb, sym);
        int galign = slot_struct_align(g->type, type_aggregate_name(g->type), g->is_string);
        if (g->init_kind == IR_INIT_SYMS && galign < 8)
            galign = 8;
        if (galign > 1 && g_be->emit_data_align)
            g_be->emit_data_align(&cb, galign);
        buf_appendf(&cb, "%s:\n", sym);
        if (g->init_kind == IR_INIT_STRING && g_win64_tatum) {
            fprintf(stderr,
                    "%s: error: static PIC cannot initialize global String '%s' with an absolute "
                    "address; assign it at runtime\n",
                    g_emit_path ? g_emit_path : "<input>", g->name);
            g_emit_error = 1;
            continue;
        }
        if (g->init_kind == IR_INIT_STRING) {
            const char *label = program->strings[g->init_str].label;
            g_be->emit_data_sym_qword(&cb, label);
            g_be->emit_data_int(&cb, 8, (long long)program->strings[g->init_str].len);
        } else if (g->init_kind == IR_INIT_FLOAT) {
            g_be->emit_float_const(&cb, g->init_float, g->type == TYPE_F64);
        } else if (g->init_kind == IR_INIT_ARRAY) {
            int esz = type_size(g->type);
            if (esz != 1 && esz != 2 && esz != 4 && esz != 8)
                esz = 8;
            for (int k = 0; k < g->init_arr_len; k++)
                g_be->emit_data_int(&cb, esz, g->init_arr[k]);
        } else if (g->init_kind == IR_INIT_SYMS) {
            for (int k = 0; k < g->init_sym_count; k++) {
                const IrSymInit *si = &g->init_syms[k];
                char fsym[192];
                resolve_func_link_name(si->export_name, si->name, si->is_user, si->overloaded,
                                       si->overload_index, si->is_plain_extern, fsym, sizeof(fsym));
                g_be->emit_data_sym_qword(&cb, fsym);
            }
        } else if (is_128bit_type(g->type)) {
            g_be->emit_data_int(&cb, 8, g->init_int);
            g_be->emit_data_int(&cb, 8, g->init_int_hi);
        } else {
            g_be->emit_data_int(&cb, type_size(g->type), g->init_int);
        }
    }

    /* BSS 全局 */
    int in_default_bss = 0;
    const char *cur_bss_sec = NULL;
    for (int i = 0; i < program->global_count; i++) {
        const IrGlobal *g = &program->globals[i];
        if (g->is_external || g->init_kind != IR_INIT_NONE)
            continue;
        const char *want_sec = (g->section && g->section[0]) ? g->section : NULL;
        if (want_sec) {
            if (!cur_bss_sec || strcmp(cur_bss_sec, want_sec) != 0) {
                if (g_be->emit_named_section)
                    g_be->emit_named_section(&cb, want_sec, BACKEND_SEC_BSS);
                cur_bss_sec = want_sec;
                in_default_bss = 0;
            }
        } else if (!in_default_bss) {
            g_be->emit_bss_section(&cb);
            in_default_bss = 1;
            cur_bss_sec = NULL;
        }
        char sym[160];
        resolve_global_link_name(program, g->name, sym, sizeof(sym));
        g_be->emit_public(&cb, sym);
        const char *gagg = type_aggregate_name(g->type);
        int galign = slot_struct_align(g->type, gagg, g->is_string);
        if (galign > 1 && g_be->emit_data_align)
            g_be->emit_data_align(&cb, galign);
        buf_appendf(&cb, "%s:\n", sym);
        if (g->kind == IRG_ARRAY) {
            int elem_size = gagg && (type_is_struct(g->type) || type_is_enum(g->type))
                                ? type_size_named(g->type, gagg)
                                : type_size(g->type);
            g_be->emit_bss_array(&cb, sym, elem_size, g->array_size);
        } else {
            g_be->emit_bss_var(&cb, sym, type_size_named(g->type, gagg), g->is_string,
                               type_is_struct(g->type) && !type_is_pointer(g->type));
        }
    }

    if ((g_is_library_unit || g_freestanding) && g_be->emit_library_trailer)
        g_be->emit_library_trailer(&cb);
    else
        g_be->emit_file_trailer(&cb, program->need_src_buf, program->need_out_buf,
                                program->need_src_name);

    if (g_ssa_regalloc_prog)
        x64_peephole_optimize(&cb);

    normalize_gas_to_tatum(&cb);
    return cb.buf;
}
