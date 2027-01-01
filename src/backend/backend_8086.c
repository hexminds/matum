/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utils.h"
#include "backend_8086.h"
#include "inline_asm.h"

/*
 * 16 位 8086 实模式 ROM 后端（S2 子集）。设计约束写在 backend_8086.h 顶部。
 *
 * 发射模型（刻意保守，先把链路打通）：
 *   每个 IR 指令都退化成「操作数进寄存器 -> 算 -> 写回栈槽」，
 *   不做寄存器分配。S1/S2 的目标是可执行与可判定，不是代码质量。
 *
 *   栈槽布局（按真实宽度紧凑排列，字节变量占 1 字节）：
 *       [bp + 0]  保存的 bp
 *       [bp + 2]  返回地址
 *       [bp + 4]  第 0 个实参（一律 2 字节）
 *       [bp + 6]  第 1 个实参 ...
 *       [bp - n]  第 0 个局部/临时变量（-n 为该槽最低地址）
 *
 * 段模型（ADR-0015，写进 06-low-level-design.md §11）：
 *       CS = 0xF000（ROM：代码 + 数据初值镜像，只读）
 *       DS = SS = 0x1000（RAM：64KB 数据段，栈从 0xFFFE 向下）
 *   启动桩把 ROM 里的数据镜像整块 rep movsb 到 DS:（**保持原偏移**），因此代码里的
 *   [sym] 寻址语义不变，但落在 RAM —— 全局对象可写。
 *   指针是 16 位段内偏移，指向数据段；取局部变量地址仍未实现（编译期拒绝）。
 */

#define ROM_SIZE 65536
#define RESET_VECTOR_OFFSET 0xFFF0

typedef struct {
    const char *name;
    int offset; /* 相对 bp：局部/临时为负，形参为正 */
    int is_param;
    int width; /* 1 = 字节，2 = 字 */
} Slot;

typedef struct {
    CodeBuf *cb;
    const char *path;
    IrFunc *fn;
    Slot *slots;
    int slot_count;
    int slot_cap;
    int frame_size;         /* 局部槽总字节数（不含形参） */
    char label_prefix[192]; /* 每个函数的标签都带自己的前缀，避免跨函数撞名 */
    int next_label;
    int failed;
} Ctx;

static int g_8086_error = 0;

int emit8086_had_error(void) { return g_8086_error; }

static void fail(Ctx *c, const char *fmt, ...) {
    va_list ap;
    char msg[512];
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    diag_error(c->path, 0, 0, "%s", msg);
    c->failed = 1;
}

static void out(Ctx *c, const char *fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    buf_append(c->cb, line);
    buf_append(c->cb, "\n");
}

/* ---------------- 目标宽度 ---------------- */

/* 8086 只有 8/16 位寄存器。这里返回「源类型在目标上的真实宽度」：
 *   1  = 单字节（bool / char / i8 / u8 / byte）
 *   2  = 双字节（i8 以上的全部整型、enum、任何指针）
 *   0  = 目标不支持（i64/u64、浮点、String、结构体）
 *
 * 关键取舍：`i32` / `u32` / `int` / `usize` / `isize` 在 8086 上**一律用 16 位表示**。
 * 这是 16 位 C 的 `int` 语义（目标字长），ADR-0014 的「整数 i8–u32 支持、
 * `usize` 视为 16 位」就是按这条口径批的。代价是超出 16 位的值会丢失，
 * 所以**整数字面量必须在门禁里先过 16 位范围检查**（见 gate_expr），
 * 让截断只可能来自运行期运算溢出，而不是编译器默默把字面量改小。 */
static int width8086(VarType t) {
    if (type_is_fn(t))
        return 0; /* 16 位 far call 不支持：FR-28 显式拒绝 */
    if (type_is_pointer(t)) {
        VarType base = type_pointee(t);
        if (base == TYPE_VOID)
            return 2; /* void* 当不透明 16 位偏移用 */
        return width8086(base) == 0 ? 0 : 2;
    }
    switch (t) {
    case TYPE_BOOL:
    case TYPE_CHAR:
    case TYPE_I8:
    case TYPE_U8:
    case TYPE_BYTE:
        return 1;
    case TYPE_I16:
    case TYPE_U16:
    case TYPE_INT: /* 内部默认类型，等价 i32 */
    case TYPE_I32:
    case TYPE_U32:
    case TYPE_USIZE:
    case TYPE_ISIZE:
    case TYPE_ENUM:
        return 2;
    default:
        return 0;
    }
}

/* IR 层还会出现 irgen 自己造的类型（比较结果用 i32、指针差用 isize）。
 * 这些值语义上都只是一个 16 位整数，所以槽位宽度统一退回 2 字节，
 * 真正的「不支持」判定只在 AST 门禁按源码类型做。 */
static int slot_width(VarType t) { return width8086(t) == 1 ? 1 : 2; }

/* 数组元素/指针步长。不能用 x64 的 type_size：那里的指针是 8 字节。
 * 门禁已保证元素只可能是 1/2 字节或指针，所以这里只有 1 和 2。 */
static int scale8086(VarType t) {
    if (type_is_pointer(t))
        return 2;
    return width8086(t) == 1 ? 1 : 2;
}

static int signed8086(VarType t) {
    switch (t) {
    case TYPE_CHAR:
    case TYPE_I8:
    case TYPE_I16:
        return 1;
    default:
        return 0; /* bool / u8 / byte / u16 / 指针 一律零扩展 */
    }
}

/* ---------------- 符号命名 ---------------- */

static void mangle_func(const char *name, int overloaded, int overload_index, char *outbuf,
                        size_t cap) {
    if (overloaded)
        snprintf(outbuf, cap, "mtm_f_%s_%d", name, overload_index);
    else
        snprintf(outbuf, cap, "mtm_f_%s", name);
}

static void mangle_global(const char *name, char *outbuf, size_t cap) {
    snprintf(outbuf, cap, "mtm_g_%s", name);
}

/* ---------------- 栈槽 ---------------- */

static Slot *slot_find(Ctx *c, const char *name) {
    for (int i = 0; i < c->slot_count; i++)
        if (strcmp(c->slots[i].name, name) == 0)
            return &c->slots[i];
    return NULL;
}

static Slot *slot_add(Ctx *c, const char *name, int is_param, int param_index, int width) {
    if (c->slot_count == c->slot_cap) {
        int cap = c->slot_cap ? c->slot_cap * 2 : 16;
        Slot *grown = (Slot *)realloc(c->slots, (size_t)cap * sizeof(Slot));
        if (!grown) {
            fail(c, "out of memory while allocating stack slots");
            return NULL;
        }
        c->slots = grown;
        c->slot_cap = cap;
    }
    Slot *s = &c->slots[c->slot_count++];
    s->name = name;
    s->is_param = is_param;
    s->width = width;
    if (is_param) {
        /* 实参一律按 2 字节压栈，形参槽固定 2 字节（窄类型只用低字节） */
        s->offset = 4 + 2 * param_index;
    } else {
        c->frame_size += width;
        s->offset = -c->frame_size;
    }
    return s;
}

/* 取操作数的栈槽；不存在就分配（临时变量、局部变量都在这里落位） */
static Slot *slot_of(Ctx *c, const IrOperand *op) {
    if (op->kind == IRV_TEMP || op->kind == IRV_LOCAL) {
        Slot *s = slot_find(c, op->name);
        if (s)
            return s;
        /* 形参已在 prepass 里分配；走到这里说明是第一次出现的局部/临时 */
        return slot_add(c, op->name, 0, 0, slot_width(op->type));
    }
    return NULL;
}

/* ---------------- 操作数装载 / 写回 ---------------- */

/* 操作数的 NASM 地址表达式（内存操作数） */
static int operand_addr(Ctx *c, const IrOperand *op, char *buf, size_t cap) {
    if (op->kind == IRV_GLOBAL) {
        char sym[256];
        mangle_global(op->name, sym, sizeof(sym));
        snprintf(buf, cap, "[%s]", sym);
        return 0;
    }
    Slot *s = slot_of(c, op);
    if (!s)
        return -1;
    snprintf(buf, cap, s->is_param ? "[bp+%d]" : "[bp%d]", s->offset);
    return 0;
}

/* 把操作数装进指定的 16 位寄存器（ax / bx）。窄类型在这里就完成扩展：
 * 有符号读 cbw，无符号零扩展，之后的比较/算术都按 16 位语义进行。
 *
 * **寄存器契约**：窄类型的扩展路径要经过 AL/AH，因此本函数会破坏 AX。
 * 唯一保证是「请求的目标寄存器拿到正确的值」，其它寄存器（含目标寄存器
 * 自身）不受影响。所以调用方**不能在 AX 里留着活值再调 load_operand("bx")**：
 * 需要两个操作数时，先装 BX 再装 AX（见 IR_BINOP）。
 * 这条契约曾被 IR_BINOP 违反过——左操作数在 AX 里，右操作数是 1 字节变量时
 * `mov al, [x]` 把它覆盖掉，`a + b` 被算成 `2 * b`（BUG-014）。 */
static void load_operand(Ctx *c, const IrOperand *op, const char *reg) {
    char addr[320];

    if (c->failed || op->kind == IRV_NONE)
        return;

    if (op->kind == IRV_IMM) {
        long long v = op->imm;
        if (v < -32768 || v > 65535) {
            fail(c, "immediate %lld does not fit in 16 bits on target 8086-rom", v);
            return;
        }
        out(c, "    mov %s, %d", reg, (int)(v & 0xFFFF));
        return;
    }

    if (operand_addr(c, op, addr, sizeof(addr)) != 0) {
        fail(c, "cannot load operand kind %d on target 8086-rom (function '%s')", (int)op->kind,
             c->fn ? c->fn->name : "?");
        return;
    }

    if (width8086(op->type) == 1) {
        out(c, "    mov al, %s", addr);
        out(c, signed8086(op->type) ? "    cbw" : "    xor ah, ah");
        if (strcmp(reg, "ax") != 0)
            out(c, "    mov %s, ax", reg);
    } else {
        out(c, "    mov %s, %s", reg, addr);
    }
}

/* 把 ax 写回目标操作数。窄类型只写低字节（高字节残留不影响后续按宽读取）。 */
static void store_operand(Ctx *c, const IrOperand *dst, const char *reg) {
    char addr[320];

    if (c->failed || dst->kind == IRV_NONE)
        return;

    /* 全局对象在数据段（DS = 0x1000 的 RAM），写入是真的生效的（ADR-0015）。
     * S2 时期这里拒绝写全局，是因为那时全局住在 ROM、写入静默失效。 */
    if (operand_addr(c, dst, addr, sizeof(addr)) != 0) {
        fail(c, "cannot store to operand kind %d on target 8086-rom", (int)dst->kind);
        return;
    }
    if (strcmp(reg, "ax") != 0) {
        out(c, "    mov ax, %s", reg);
    }
    out(c, "    mov %s, %s", addr, width8086(dst->type) == 1 ? "al" : "ax");
}

/* 从 [reg] 形式的地址读一个字/字节进 ax，并按类型扩展 */
static void emit_indirect_load(Ctx *c, VarType type, const char *addr_expr) {
    if (width8086(type) == 1) {
        out(c, "    mov al, %s", addr_expr);
        out(c, signed8086(type) ? "    cbw" : "    xor ah, ah");
    } else {
        out(c, "    mov ax, %s", addr_expr);
    }
}

/* ---------------- 比较与布尔化 ---------------- */

static int is_compare(const char *text) {
    return text && (strcmp(text, "<") == 0 || strcmp(text, ">") == 0 || strcmp(text, "<=") == 0 ||
                    strcmp(text, ">=") == 0 || strcmp(text, "==") == 0 || strcmp(text, "!=") == 0);
}

/* 把 ax = (ax <cond> bx) 展开成 8086 可执行的形式（8086 没有 SETcc）。
 * 返回 0 = 成功，-1 = 未知条件码。 */
static int emit_compare(Ctx *c, const char *text, int is_unsigned) {
    const char *jump = NULL;
    if (strcmp(text, "==") == 0) {
        jump = "jne";
    } else if (strcmp(text, "!=") == 0) {
        jump = "je";
    } else if (strcmp(text, "<") == 0) {
        jump = is_unsigned ? "jae" : "jge";
    } else if (strcmp(text, ">") == 0) {
        jump = is_unsigned ? "jbe" : "jle";
    } else if (strcmp(text, "<=") == 0) {
        jump = is_unsigned ? "ja" : "jg";
    } else if (strcmp(text, ">=") == 0) {
        jump = is_unsigned ? "jb" : "jl";
    } else {
        return -1;
    }
    int lab = c->next_label++;
    out(c, "    cmp ax, bx");
    out(c, "    mov ax, 0");
    out(c, "    %s mtm_%s_L%d", jump, c->label_prefix, lab);
    out(c, "    mov ax, 1");
    out(c, "mtm_%s_L%d:", c->label_prefix, lab);
    return 0;
}

/* ---------------- 函数预扫：形参槽位 ---------------- */

static int prepass_params(Ctx *c) {
    for (int i = 0; i < c->fn->param_count; i++) {
        VarType pt = c->fn->params[i].type;
        if (width8086(pt) == 0) {
            diag_error(c->path, 0, 0,
                       "parameter '%s' of function '%s' has type %s, which is not supported on "
                       "target 8086-rom",
                       c->fn->params[i].name, c->fn->name, var_type_name(pt));
            return -1;
        }
        if (c->fn->params[i].is_array) {
            diag_error(c->path, 0, 0,
                       "array parameter '%s' of function '%s' is not supported on target 8086-rom",
                       c->fn->params[i].name, c->fn->name);
            return -1;
        }
        if (!slot_add(c, c->fn->params[i].name, 1, i, 2))
            return -1;
    }
    return 0;
}

/* 局部/临时先扫一遍，确定栈帧大小（发射时就不用反复改 sub sp）。
 * 注意 c 只在数组指令里出现，它是数组位置而不是栈槽，不能分配。 */
static void prepass_slots(Ctx *c) {
    for (int i = 0; i < c->fn->code_count; i++) {
        IrInstr *in = &c->fn->code[i];
        IrOperand *ops[3] = {&in->dst, &in->a, &in->b};
        for (int k = 0; k < 3; k++) {
            if (ops[k]->kind == IRV_TEMP || ops[k]->kind == IRV_LOCAL) {
                if (!slot_find(c, ops[k]->name))
                    slot_add(c, ops[k]->name, 0, 0, slot_width(ops[k]->type));
            }
        }
        if (in->op == IR_CALL) {
            for (int k = 0; k < in->arg_count; k++) {
                if (in->args[k].op.kind == IRV_TEMP || in->args[k].op.kind == IRV_LOCAL) {
                    if (!slot_find(c, in->args[k].op.name))
                        slot_add(c, in->args[k].op.name, 0, 0, slot_width(in->args[k].op.type));
                }
            }
        }
    }
}

/* ---------------- 数组辅助 ---------------- */

/* 数组位置必须是全局符号：栈上数组的地址是 SS 段偏移，
 * 而数组访问发出的是 DS 相对寻址，两者不是同一段。 */
static int array_symbol(Ctx *c, const IrOperand *place, char *sym, size_t cap) {
    if (place->kind != IRV_GLOBAL) {
        fail(c,
             "local arrays are not supported on target 8086-rom (function '%s'; declare the array "
             "at file scope so it lives in ROM)",
             c->fn ? c->fn->name : "?");
        return -1;
    }
    mangle_global(place->name, sym, cap);
    return 0;
}

/* ---------------- 单条指令 ---------------- */

static void emit_instr(Ctx *c, IrInstr *in) {
    char sym[256];

    if (c->failed)
        return;
    if (in->flags & IRF_INDIRECT) {
        fail(c,
             "indirect calls through function pointers are not supported on target 8086-rom "
             "(function '%s')",
             c->fn ? c->fn->name : "?");
        return;
    }
    if (in->a.kind == IRV_FUNC || in->b.kind == IRV_FUNC || in->c.kind == IRV_FUNC ||
        in->dst.kind == IRV_FUNC) {
        fail(c, "function addresses are not supported on target 8086-rom (function '%s')",
             c->fn ? c->fn->name : "?");
        return;
    }

    switch (in->op) {
    case IR_LOCAL_DECL:
        if (in->imm > 0 || in->a.is_array) {
            fail(c,
                 "local arrays are not supported on target 8086-rom (function '%s', variable '%s'; "
                 "declare it at file scope so it lives in ROM)",
                 c->fn->name, in->a.name ? in->a.name : "?");
            return;
        }
        slot_of(c, &in->a);
        return;

    case IR_LABEL:
        out(c, "mtm_%s_L%d:", c->label_prefix, in->label);
        return;

    case IR_JMP:
        out(c, "    jmp mtm_%s_L%d", c->label_prefix, in->label);
        return;

    case IR_JZ:
        load_operand(c, &in->a, "ax");
        if (c->failed)
            return;
        out(c, "    cmp ax, 0");
        out(c, "    je mtm_%s_L%d", c->label_prefix, in->label);
        return;

    case IR_MOVE:
    case IR_LOAD:
    case IR_CAST:
        load_operand(c, &in->a, "ax");
        store_operand(c, &in->dst, "ax");
        return;

    case IR_STORE:
        load_operand(c, &in->a, "ax");
        store_operand(c, &in->dst, "ax");
        return;

    /* a 是变量位置（或数组符号），取它的偏移。只有 ROM 段内的全局符号
     * 能安全取地址：栈在 SS 段，16 位指针跨不过去。 */
    case IR_LEA:
        if (in->a.kind == IRV_GLOBAL) {
            mangle_global(in->a.name, sym, sizeof(sym));
            out(c, "    mov ax, %s", sym);
        } else {
            fail(c,
                 "taking the address of a local variable is not supported on target 8086-rom "
                 "(function '%s'; only data-segment objects have a stable offset)",
                 c->fn->name);
            return;
        }
        store_operand(c, &in->dst, "ax");
        return;

    /* dst = *a */
    case IR_LOAD_IND:
        if (in->flags & IRF_ATOMIC) {
            fail(c,
                 "IR operation %d is not supported on target 8086-rom (atomic access; function "
                 "'%s', S2 subset)",
                 (int)in->op, c->fn->name);
            return;
        }
        load_operand(c, &in->a, "bx");
        if (c->failed)
            return;
        emit_indirect_load(c, in->type, "[bx]");
        store_operand(c, &in->dst, "ax");
        return;

    /* *(dst) = a —— near pointer 指向数据段（RAM），写入生效 */
    case IR_STORE_IND:
        if (in->flags & IRF_ATOMIC) {
            fail(c,
                 "IR operation %d is not supported on target 8086-rom (atomic access; function "
                 "'%s', S2 subset)",
                 (int)in->op, c->fn->name);
            return;
        }
        load_operand(c, &in->dst, "bx");
        if (c->failed)
            return;
        load_operand(c, &in->a, "ax");
        if (c->failed)
            return;
        out(c, "    mov [bx], %s", width8086(in->type) == 1 ? "al" : "ax");
        return;

    /* dst = c[a]，c 是全局数组符号 */
    case IR_LOAD_ARR: {
        if (array_symbol(c, &in->c, sym, sizeof(sym)) != 0)
            return;
        int scale = scale8086(in->type);
        load_operand(c, &in->a, "bx");
        if (c->failed)
            return;
        if (scale == 2)
            out(c, "    shl bx, 1");
        char addr[320];
        snprintf(addr, sizeof(addr), "[%s + bx]", sym);
        emit_indirect_load(c, in->type, addr);
        store_operand(c, &in->dst, "ax");
        return;
    }

    /* c[a] = b —— 数组在数据段（RAM），按元素宽度写入 */
    case IR_STORE_ARR: {
        if (array_symbol(c, &in->c, sym, sizeof(sym)) != 0)
            return;
        int scale = scale8086(in->type);
        load_operand(c, &in->a, "bx");
        if (c->failed)
            return;
        if (scale == 2)
            out(c, "    shl bx, 1");
        load_operand(c, &in->b, "ax");
        if (c->failed)
            return;
        out(c, "    mov [%s + bx], %s", sym, width8086(in->type) == 1 ? "al" : "ax");
        return;
    }

    /* dst = &c[a] */
    case IR_ELEM_ADDR: {
        if (array_symbol(c, &in->c, sym, sizeof(sym)) != 0)
            return;
        int scale = scale8086(in->type);
        load_operand(c, &in->a, "bx");
        if (c->failed)
            return;
        if (scale == 2)
            out(c, "    shl bx, 1");
        out(c, "    mov ax, %s", sym);
        out(c, "    add ax, bx");
        store_operand(c, &in->dst, "ax");
        return;
    }

    case IR_ADD_IMM:
        load_operand(c, &in->a, "ax");
        if (c->failed)
            return;
        if (in->imm != 0)
            out(c, "    add ax, %d", (int)(in->imm & 0xFFFF));
        store_operand(c, &in->dst, "ax");
        return;

    /* dst = a + b * scale（a 是指针） */
    case IR_PTR_ADD: {
        int scale = scale8086(type_pointee(in->type));
        load_operand(c, &in->a, "bx");
        if (c->failed)
            return;
        load_operand(c, &in->b, "ax");
        if (c->failed)
            return;
        if (scale != 1) {
            out(c, "    mov cx, %d", scale);
            out(c, "    imul cx");
        }
        out(c, "    add ax, bx");
        store_operand(c, &in->dst, "ax");
        return;
    }

    /* dst = a - b * scale（a 是指针） */
    case IR_PTR_SUB: {
        int scale = scale8086(type_pointee(in->type));
        load_operand(c, &in->a, "bx");
        if (c->failed)
            return;
        load_operand(c, &in->b, "ax");
        if (c->failed)
            return;
        if (scale != 1) {
            out(c, "    mov cx, %d", scale);
            out(c, "    imul cx");
        }
        out(c, "    sub bx, ax");
        out(c, "    mov ax, bx");
        store_operand(c, &in->dst, "ax");
        return;
    }

    /* dst = (a - b) / scale（两个指针） */
    case IR_PTR_DIFF: {
        int scale = scale8086(type_pointee(in->a.type));
        load_operand(c, &in->a, "bx");
        if (c->failed)
            return;
        load_operand(c, &in->b, "ax");
        if (c->failed)
            return;
        out(c, "    sub bx, ax");
        out(c, "    mov ax, bx");
        if (scale != 1) {
            out(c, "    mov cx, %d", scale);
            out(c, "    cwd");
            out(c, "    idiv cx");
        }
        store_operand(c, &in->dst, "ax");
        return;
    }

    case IR_TOBOOL: {
        load_operand(c, &in->a, "ax");
        if (c->failed)
            return;
        int lab = c->next_label++;
        out(c, "    cmp ax, 0");
        out(c, "    mov ax, 0");
        out(c, "    je mtm_%s_L%d", c->label_prefix, lab);
        out(c, "    mov ax, 1");
        out(c, "mtm_%s_L%d:", c->label_prefix, lab);
        store_operand(c, &in->dst, "ax");
        return;
    }

    case IR_UNOP: {
        load_operand(c, &in->a, "ax");
        if (c->failed)
            return;
        const char *t = in->text ? in->text : "";
        if (strcmp(t, "-") == 0) {
            out(c, "    neg ax");
        } else if (strcmp(t, "~") == 0) {
            out(c, "    not ax");
        } else if (strcmp(t, "!") == 0) {
            int lab = c->next_label++;
            out(c, "    cmp ax, 0");
            out(c, "    mov ax, 0");
            out(c, "    jne mtm_%s_L%d", c->label_prefix, lab);
            out(c, "    mov ax, 1");
            out(c, "mtm_%s_L%d:", c->label_prefix, lab);
        } else {
            fail(c, "unary operator '%s' is not supported on target 8086-rom (function '%s')", t,
                 c->fn->name);
            return;
        }
        store_operand(c, &in->dst, "ax");
        return;
    }

    case IR_BINOP: {
        const char *t = in->text ? in->text : "";
        int is_unsigned = (in->flags & IRF_UNSIGNED) != 0;

        /* 先 BX 后 AX：窄操作数的扩展会破坏 AX（见 load_operand 的寄存器契约） */
        load_operand(c, &in->b, "bx");
        if (c->failed)
            return;
        load_operand(c, &in->a, "ax");
        if (c->failed)
            return;

        if (is_compare(t)) {
            if (emit_compare(c, t, is_unsigned) != 0) {
                fail(c, "comparison '%s' is not supported on target 8086-rom", t);
                return;
            }
        } else if (strcmp(t, "+") == 0) {
            out(c, "    add ax, bx");
        } else if (strcmp(t, "-") == 0) {
            out(c, "    sub ax, bx");
        } else if (strcmp(t, "*") == 0) {
            out(c, "    imul bx"); /* 低 16 位对有/无符号相同 */
        } else if (strcmp(t, "/") == 0) {
            if (is_unsigned) {
                out(c, "    xor dx, dx");
                out(c, "    div bx");
            } else {
                out(c, "    cwd");
                out(c, "    idiv bx");
            }
        } else if (strcmp(t, "%") == 0) {
            if (is_unsigned) {
                out(c, "    xor dx, dx");
                out(c, "    div bx");
            } else {
                out(c, "    cwd");
                out(c, "    idiv bx");
            }
            out(c, "    mov ax, dx");
        } else if (strcmp(t, "&") == 0) {
            out(c, "    and ax, bx");
        } else if (strcmp(t, "|") == 0) {
            out(c, "    or ax, bx");
        } else if (strcmp(t, "^") == 0) {
            out(c, "    xor ax, bx");
        } else if (strcmp(t, "<<") == 0) {
            out(c, "    mov cx, bx");
            out(c, "    shl ax, cl");
        } else if (strcmp(t, ">>") == 0) {
            out(c, "    mov cx, bx");
            out(c, is_unsigned ? "    shr ax, cl" : "    sar ax, cl");
        } else {
            fail(c, "binary operator '%s' is not supported on target 8086-rom (function '%s')", t,
                 c->fn->name);
            return;
        }
        store_operand(c, &in->dst, "ax");
        return;
    }

    case IR_CALL: {
        if (!in->sym_is_user) {
            fail(c,
                 "external function '%s' is not available on target 8086-rom (no libc / no "
                 "runtime; function '%s')",
                 in->sym_name ? in->sym_name : "?", c->fn->name);
            return;
        }
        for (int i = 0; i < in->arg_count; i++) {
            if (in->args[i].mode != IR_ARG_GP) {
                fail(c,
                     "passing a struct or float argument is not supported on target 8086-rom "
                     "(function '%s')",
                     c->fn->name);
                return;
            }
        }
        /* 从右到左压栈 */
        for (int i = in->arg_count - 1; i >= 0; i--) {
            load_operand(c, &in->args[i].op, "ax");
            if (c->failed)
                return;
            out(c, "    push ax");
        }
        mangle_func(in->sym_name ? in->sym_name : "?", in->sym_overloaded, in->sym_overload_index,
                    sym, sizeof(sym));
        out(c, "    call %s", sym);
        if (in->arg_count > 0)
            out(c, "    add sp, %d", in->arg_count * 2);
        store_operand(c, &in->dst, "ax");
        return;
    }

    case IR_RET: {
        if (in->flags & IRF_RET_VAL) {
            load_operand(c, &in->a, "ax");
            if (c->failed)
                return;
        }
        out(c, "    mov sp, bp");
        out(c, "    pop bp");
        out(c, c->fn->is_interrupt ? "    iret" : "    ret");
        return;
    }

    case IR_ASM: {
        if (inline_asm_render(c->cb, in->text, in->line, c->path, CODEGEN_NASM16) != 0) {
            c->failed = 1;
        }
        return;
    }

    case IR_NOP:
        return;

    default:
        fail(c, "IR operation %d is not supported on target 8086-rom (function '%s', S2 subset)",
             (int)in->op, c->fn->name);
        return;
    }
}

/* ---------------- 函数 ---------------- */

static void emit_func(Ctx *c, IrFunc *fn) {
    c->fn = fn;
    c->slot_count = 0;
    c->frame_size = 0;
    c->next_label = 0;

    if (!fn->is_void && width8086(fn->ret_type) == 0) {
        diag_error(c->path, 0, 0,
                   "return type %s of function '%s' is not supported on target 8086-rom",
                   var_type_name(fn->ret_type), fn->name);
        c->failed = 1;
        return;
    }

    if (prepass_params(c) != 0) {
        c->failed = 1;
        return;
    }
    prepass_slots(c);
    if (c->failed)
        return;

    /* 帧按偶数取整：push/pop 都是 2 字节，奇数字节会让后续 push 落错位 */
    if (c->frame_size & 1)
        c->frame_size++;

    char sym[256];
    mangle_func(fn->name, fn->sym_overloaded, fn->sym_overload_index, sym, sizeof(sym));
    snprintf(c->label_prefix, sizeof(c->label_prefix), "%s", sym);

    out(c, "");
    out(c, "; function %s", fn->name);
    out(c, "%s:", sym);
    if (fn->is_naked) {
        for (int i = 0; i < fn->code_count; i++)
            emit_instr(c, &fn->code[i]);
        return;
    }
    out(c, "    push bp");
    out(c, "    mov bp, sp");
    if (c->frame_size > 0)
        out(c, "    sub sp, %d", c->frame_size);

    for (int i = 0; i < fn->code_count; i++)
        emit_instr(c, &fn->code[i]);

    /* 兜底收尾：没有显式 return 的路径从这里回去 */
    out(c, "    mov sp, bp");
    out(c, "    pop bp");
    out(c, fn->is_interrupt ? "    iret" : "    ret");
}

/* ---------------- 数据段预算（TC-0023 / ADR-0015） ---------------- */

/* 数据镜像与栈同处 DS=0x1000 段。栈自 0xFFFE 向下保留 8KB，
 * 所以镜像终点不得越过 0xE000；等于阈值放行，多一字节即拒绝。 */
#define DATA_BUDGET_LIMIT 0xE000u

typedef struct {
    char text[512];
    long size;
    long offset;
    int is_label;
    int jump_kind; /* 0 = 否，1 = 条件跳转，2 = jmp */
    int jump_long;
    char label[128];  /* 行首标签（可能与数据指令同行） */
    char target[128]; /* 跳转目标，或纯标签行的标签名 */
} SizeLine;

typedef struct {
    char name[128];
    long offset;
} SizeLabel;

static char *size_skip_spaces(char *s) {
    while (*s == ' ' || *s == '\t')
        s++;
    return s;
}

static void size_trim_right(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r'))
        s[--n] = '\0';
}

static int size_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static int size_starts(const char *s, const char *prefix) {
    size_t n = strlen(prefix);
    return strncmp(s, prefix, n) == 0;
}

static int size_parse_num(const char *s, long *out) {
    char buf[80];
    size_t n = 0;
    while (*s == ' ' || *s == '\t')
        s++;
    while (*s && *s != ' ' && *s != '\t' && n + 1 < sizeof(buf))
        buf[n++] = *s++;
    buf[n] = '\0';
    size_trim_right(buf);
    if (n > 1 && (buf[n - 1] == 'h' || buf[n - 1] == 'H')) {
        buf[n - 1] = '\0';
        *out = strtol(buf, NULL, 16);
        return 1;
    }
    if (size_starts(buf, "0x") || size_starts(buf, "+0x") || size_starts(buf, "-0x")) {
        *out = strtol(buf, NULL, 0);
        return 1;
    }
    char *end = NULL;
    long v = strtol(buf, &end, 10);
    if (end != buf && *end == '\0') {
        *out = v;
        return 1;
    }
    return 0;
}

static int size_reg8(const char *s) {
    static const char *r[] = {"al", "ah", "bl", "bh", "cl", "ch", "dl", "dh"};
    for (size_t i = 0; i < sizeof(r) / sizeof(r[0]); i++)
        if (size_eq(s, r[i]))
            return 1;
    return 0;
}

static int size_reg16(const char *s) {
    static const char *r[] = {"ax", "bx", "cx", "dx", "si", "di",
                              "bp", "sp", "cs", "ds", "es", "ss"};
    for (size_t i = 0; i < sizeof(r) / sizeof(r[0]); i++)
        if (size_eq(s, r[i]))
            return 1;
    return 0;
}

/* 内存操作数的编码长度。moffs_ok 表示 al/ax 可用 A0/A1/A2/A3 短形式；
 * 带显式 byte/word 前缀或目标是别的寄存器时只能走 modrm。 */
static int size_mem_bytes(const char *op, int moffs_ok, long *out) {
    const char *p = op;
    int byte_prefix = 0;
    if (size_starts(p, "byte ")) {
        byte_prefix = 1;
        p += 5;
    } else if (size_starts(p, "word ")) {
        p += 5;
    }
    p = size_skip_spaces((char *)p);
    if (*p != '[')
        return 0;
    const char *close = strrchr(p, ']');
    if (!close)
        return 0;

    char inner[192];
    size_t n = 0;
    for (const char *q = p + 1; q < close && n + 1 < sizeof(inner); q++)
        inner[n++] = *q;
    inner[n] = '\0';

    int seg = (strstr(inner, "es:") || strstr(inner, "cs:") || strstr(inner, "ss:") ||
               strstr(inner, "ds:"))
                  ? 1
                  : 0;

    if (strstr(inner, "bp")) {
        long disp = 0;
        const char *q = strpbrk(inner, "+-");
        if (q)
            size_parse_num(q, &disp);
        int dsize = (disp >= -128 && disp <= 127) ? 1 : 2;
        *out = 2 + dsize + seg;
        return 1;
    }

    if (strstr(inner, "bx") || strstr(inner, "si") || strstr(inner, "di")) {
        long disp = 0;
        int has_disp = 0;
        const char *q = strpbrk(inner, "+-");
        if (q) {
            has_disp = size_parse_num(q, &disp);
            /* `[sym + bx]` 的位移是符号，NASM 只能用 16 位位移 */
            if (!has_disp) {
                has_disp = 1;
                disp = 0x10000;
            }
        }
        int dsize = !has_disp ? 0 : ((disp >= -128 && disp <= 127) ? 1 : 2);
        *out = 2 + dsize + seg;
        return 1;
    }

    /* 纯符号/立即数偏移：al、ax 可用 moffs（3 字节），其余寄存器走 modrm（4 字节） */
    if (moffs_ok && !byte_prefix)
        *out = 3 + seg;
    else
        *out = 4 + seg;
    return 1;
}

static long size_insn_bytes(const char *line, int jump_long) {
    char work[512];
    snprintf(work, sizeof(work), "%s", line);
    char *p = size_skip_spaces(work);

    char name[64] = {0};
    size_t ni = 0;
    while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '_') {
        if (ni + 1 < sizeof(name))
            name[ni++] = *p;
        p++;
    }
    name[ni] = '\0';
    p = size_skip_spaces(p);

    /* 一条指令最多两个操作数（本后端与 asm 子集都不超出这个形状） */
    char *a = p;
    char *b = strchr(p, ',');
    if (b) {
        *b = '\0';
        b = size_skip_spaces(b + 1);
    }
    size_trim_right(a);
    if (b)
        size_trim_right(b);

    int m8 = a && size_reg8(a);
    int m16 = a && size_reg16(a);
    long ma = 0, mb = 0;
    /* moffs 短形式取决于「另一个操作数」是不是 al/ax，不是内存操作数自身 */
    int a_mem =
        a && size_mem_bytes(a, b && (size_reg8(b) || (size_reg16(b) && size_eq(b, "ax"))), &ma);
    int b_mem =
        b && size_mem_bytes(b, a && (size_reg8(a) || (size_reg16(a) && size_eq(a, "ax"))), &mb);

    int b_reg = b && (size_reg8(b) || size_reg16(b));

    if (size_eq(name, "mov")) {
        /* 内存操作数尺寸已含 opcode/modrm/位移；只有 mem,imm 才另加立即数 */
        if (a_mem)
            return ma + (b && !b_reg ? (strstr(a, "byte ") ? 1 : 2) : 0);
        if (b_mem)
            return mb;
        if (b_reg)
            return 2;
        if (m8 && b)
            return 2;
        if (m16 && b)
            return 3;
        return 2;
    }
    if (size_eq(name, "cmp")) {
        if (a_mem || b_mem)
            return a_mem ? ma : mb;
        if (b_reg)
            return 2;
        if (m16 && b) {
            long v = 0;
            if (size_parse_num(b, &v) && (v < -128 || v > 127))
                return 4;
            return 3;
        }
        return 2;
    }
    if (size_eq(name, "add") || size_eq(name, "sub") || size_eq(name, "and") ||
        size_eq(name, "or") || size_eq(name, "xor")) {
        if (b_reg)
            return 2;
        if (m16 && b) {
            long v = 0;
            if (!size_parse_num(b, &v) || (v >= -128 && v <= 127))
                return 3;
            return 4;
        }
        if (m8 && b)
            return 2;
        return 2;
    }
    if (size_eq(name, "shl") || size_eq(name, "shr") || size_eq(name, "sar")) {
        long v = 0;
        if (b && size_parse_num(b, &v) && v != 1)
            return 3;
        return 2;
    }
    if (size_eq(name, "imul") || size_eq(name, "idiv") || size_eq(name, "div") ||
        size_eq(name, "mul") || size_eq(name, "neg") || size_eq(name, "not"))
        return 2;
    if (size_eq(name, "push") || size_eq(name, "pop"))
        return 1;
    if (size_eq(name, "call"))
        return (a && strchr(a, ':')) ? 5 : 3;
    if (size_eq(name, "jmp"))
        return jump_long ? 3 : 2;
    if (name[0] == 'j' && name[1] != '\0' && !size_eq(name, "jmp"))
        return jump_long ? 4 : 2;
    if (size_eq(name, "rep"))
        return 2;
    if (size_eq(name, "int") || size_eq(name, "out") || size_eq(name, "in"))
        return 2;
    if (size_eq(name, "cli") || size_eq(name, "cld") || size_eq(name, "stc") ||
        size_eq(name, "clc") || size_eq(name, "cwd") || size_eq(name, "cbw") ||
        size_eq(name, "hlt") || size_eq(name, "ret") || size_eq(name, "nop") ||
        size_eq(name, "leave") || size_eq(name, "iret"))
        return 1;

    /* 没见过的助记符按 8 字节上界算：宁可早报预算不足，也不能静默放过 */
    return 8;
}

/* 从生成的 NASM 文本算出 mtm_data_start / mtm_data_end 的绝对偏移。
 * 这就是 C 侧对 NASM 布局的镜像：只覆盖本后端与 asm 子集实际发射的指令。 */
static int size_data_layout(CodeBuf *cb, long *out_start, long *out_end) {
    SizeLine *lines = NULL;
    SizeLabel labels[512];
    int count = 0, cap = 0, label_count = 0;
    char *text = (char *)malloc((size_t)cb->len + 1);
    if (!text)
        return -1;
    memcpy(text, cb->buf, (size_t)cb->len + 1);

    char *cursor = text;
    while (*cursor && count < 100000) {
        char *end = strchr(cursor, '\n');
        if (end)
            *end = '\0';
        char *line = size_skip_spaces(cursor);
        char *semi = strchr(line, ';');
        if (semi)
            *semi = '\0';
        size_trim_right(line);
        if (*line && !size_eq(line, "bits 16") && !size_eq(line, "org 0")) {
            if (count == cap) {
                int grown = cap ? cap * 2 : 256;
                SizeLine *tmp = (SizeLine *)realloc(lines, (size_t)grown * sizeof(SizeLine));
                if (!tmp) {
                    free(lines);
                    free(text);
                    return -1;
                }
                lines = tmp;
                cap = grown;
            }
            SizeLine *sl = &lines[count++];
            memset(sl, 0, sizeof(*sl));

            /* `mtm_g_seed: dw 0x5A5A` 这类行既是标签又占字节 */
            char *colon = strchr(line, ':');
            char *body = line;
            int labelish = (colon && colon > line);
            for (char *q = line; labelish && q < colon; q++) {
                if (*q == ' ' || *q == '\t' || *q == '[' || *q == ']')
                    labelish = 0;
            }
            if (labelish) {
                char name[128];
                *colon = '\0';
                size_trim_right(line);
                snprintf(name, sizeof(name), "%s", line);
                snprintf(sl->label, sizeof(sl->label), "%s", name);
                body = size_skip_spaces(colon + 1);
                if (!*body) {
                    sl->is_label = 1;
                    snprintf(sl->target, sizeof(sl->target), "%s", name);
                }
            }
            size_trim_right(body);
            snprintf(sl->text, sizeof(sl->text), "%s", body);

            if (!sl->is_label && body[0] == 'j') {
                /* 目标在第一个空格之后；`jmp label` / `je label` 同形 */
                char *q = strchr(body, ' ');
                if (q) {
                    q = size_skip_spaces(q + 1);
                    snprintf(sl->target, sizeof(sl->target), "%s", q);
                    sl->jump_kind = size_starts(body, "jmp") ? 2 : 1;
                }
            }
        }
        int stop = (count > 0 && lines[count - 1].is_label &&
                    size_eq(lines[count - 1].target, "mtm_data_end"));
        if (stop || !end)
            break;
        cursor = end + 1;
    }

    for (int iter = 0; iter < 12; iter++) {
        long off = 0;
        label_count = 0;
        for (int i = 0; i < count; i++) {
            SizeLine *sl = &lines[i];
            sl->offset = off;
            if (sl->label[0] && label_count < (int)(sizeof(labels) / sizeof(labels[0]))) {
                snprintf(labels[label_count].name, sizeof(labels[label_count].name), "%s",
                         sl->label);
                labels[label_count].offset = off;
                label_count++;
            }
            if (sl->is_label)
                continue;
            if (size_eq(sl->text, "db ") || size_starts(sl->text, "db ") ||
                size_starts(sl->text, "dw ")) {
                int words = size_starts(sl->text, "dw ");
                const char *q = sl->text + 3;
                long items = 1;
                while (*q) {
                    if (*q == ',')
                        items++;
                    q++;
                }
                sl->size = items * (words ? 2 : 1);
                off += sl->size;
                continue;
            }
            if (size_starts(sl->text, "times ")) {
                long reps = 0;
                const char *q = sl->text + 6;
                size_parse_num(q, &reps);
                if (strstr(sl->text, " dw "))
                    sl->size = reps * 2;
                else
                    sl->size = reps;
                off += sl->size;
                continue;
            }
            sl->size = size_insn_bytes(sl->text, sl->jump_long);
            off += sl->size;
        }

        int changed = 0;
        for (int i = 0; i < count; i++) {
            SizeLine *sl = &lines[i];
            if (!sl->jump_kind)
                continue;
            long target = -1;
            for (int k = 0; k < label_count; k++) {
                if (size_eq(labels[k].name, sl->target)) {
                    target = labels[k].offset;
                    break;
                }
            }
            if (target < 0)
                continue;
            long disp = target - (sl->offset + sl->size);
            int too_far = (disp < -128 || disp > 127);
            int want_long = too_far ? 1 : 0;
            if (want_long != sl->jump_long) {
                sl->jump_long = want_long;
                changed = 1;
            }
        }
        if (!changed)
            break;
    }

    long data_start = -1, data_end = -1;
    for (int i = 0; i < count; i++) {
        SizeLine *sl = &lines[i];
        if (!sl->is_label)
            continue;
        if (size_eq(sl->target, "mtm_data_start"))
            data_start = sl->offset;
        else if (size_eq(sl->target, "mtm_data_end"))
            data_end = sl->offset;
    }

    free(lines);
    free(text);
    if (data_start < 0 || data_end < 0 || data_end < data_start)
        return -1;
    *out_start = data_start;
    *out_end = data_end;
    return 0;
}

/* ---------------- 程序 ---------------- */

static IrFunc *find_main(IrProgram *ir) {
    for (int i = 0; i < ir->func_count; i++) {
        IrFunc *f = &ir->funcs[i];
        if (f->from_input && strcmp(f->name, "main") == 0)
            return f;
    }
    return NULL;
}

char *emit8086_program(IrProgram *ir, const char *path) {
    g_8086_error = 0;

    if (!find_main(ir)) {
        diag_error(path, 0, 0,
                   "target 8086-rom needs a 'main' function in the input file (it is the ROM entry "
                   "point)");
        g_8086_error = 1;
        return NULL;
    }

    Ctx c;
    memset(&c, 0, sizeof(c));
    CodeBuf cb;
    buf_init(&cb);
    c.cb = &cb;
    c.path = path;

    buf_append(&cb, "; matum 16-bit 8086 real-mode ROM (S3a)\n"
                    "; 由 matumc --target=8086-rom 生成，交给外部 NASM: nasm -f bin\n"
                    "; 段模型（ADR-0015）：\n"
                    ";   CS = 0xF000  ROM：代码 + 数据初值镜像（只读）\n"
                    ";   DS = SS = 0x1000  RAM：64KB 数据段，栈自 0xFFFE 向下\n"
                    "; 启动：数据镜像拷到 DS:（与镜像内偏移相同）-> 建栈 -> call main\n"
                    ";   数据段布局刻意与 ROM 镜像布局一致：符号偏移在两边通用，\n"
                    ";   不需要任何重定位。代价是数据段低端 0..mtm_data_start 不用。\n"
                    "\n"
                    "bits 16\n"
                    "org 0\n"
                    "\n"
                    "_start:\n"
                    "    cli\n"
                    "    mov ax, cs\n"
                    "    mov ds, ax                  ; 源 = ROM 里的数据镜像\n"
                    "    mov ax, 1000h\n"
                    "    mov es, ax                  ; 目的 = RAM 数据段\n"
                    "    mov si, mtm_data_start\n"
                    "    mov di, mtm_data_start      ; 保持偏移不变，符号两边通用\n"
                    "    mov cx, mtm_data_end - mtm_data_start\n"
                    "    cld\n"
                    "    rep movsb\n"
                    "    mov ax, 1000h\n"
                    "    mov ds, ax                  ; 此后 [sym] 一律落在 RAM\n"
                    "    mov ss, ax\n"
                    "    mov sp, 0FFFEh\n"
                    "    call mtm_f_main\n"
                    "_halt:\n"
                    "    cli\n"
                    "    ; nop 占掉原 hlt 的 1 字节：Bochs 遇 IF=0 的 HLT 会弹模态 WARNING 框，\n"
                    "    ; 宿主看起来卡死。必须等长替换——data_budget_boundary 把代码段终点\n"
                    "    ; 精确卡在 0xE000，短一字节就会让 over_by_one 越界用例反而放行。\n"
                    "    nop\n"
                    "    jmp _halt\n");

    for (int i = 0; i < ir->func_count; i++) {
        if (!ir->funcs[i].from_input)
            continue; /* 预置运行时不在 8086 目标上发射 */
        emit_func(&c, &ir->funcs[i]);
        if (c.failed)
            break;
    }

    if (!c.failed) {
        /* 数据镜像：初值（含 bss 的零）连同布局一起留在 ROM，启动桩整块拷到 DS:0。
         * 两个标签必须始终存在——没有全局变量时 `mov cx, 0` + rep movsb 自然空转。 */
        buf_append(&cb, "\n; ---- 全局数据镜像（ROM 内初值，启动时拷到 DS:0）----\n"
                        "mtm_data_start:\n");
        for (int i = 0; i < ir->global_count; i++) {
            IrGlobal *g = &ir->globals[i];
            if (!g->from_input)
                continue;
            char sym[256];
            mangle_global(g->name, sym, sizeof(sym));
            int scale = scale8086(g->type);
            const char *dir = scale == 1 ? "db" : "dw";
            int mask = scale == 1 ? 0xFF : 0xFFFF;
            if (g->kind == IRG_ARRAY) {
                int n = g->array_size > 0 ? g->array_size : 1;
                buf_appendf(&cb, "%s: times %d %s 0\n", sym, n, dir);
            } else if (g->init_kind == IR_INIT_INT) {
                buf_appendf(&cb, "%s: %s 0x%X\n", sym, dir, (unsigned)(g->init_int & mask));
            } else {
                buf_appendf(&cb, "%s: %s 0\n", sym, dir);
            }
        }
        buf_append(&cb, "mtm_data_end:\n");

        long data_start = 0, data_end = 0;
        if (size_data_layout(&cb, &data_start, &data_end) != 0) {
            diag_error(path, 0, 0, "cannot determine 8086 data segment layout (data budget guard)");
            c.failed = 1;
        } else {
            if ((unsigned long)data_end > (unsigned long)DATA_BUDGET_LIMIT) {
                diag_error(path, 0, 0,
                           "data segment budget exceeded: image ends at 0x%04lX, "
                           "limit 0xE000 (stack reserve 8 KB); data image occupies "
                           "%ld bytes from 0x%04lX",
                           data_end, data_end - data_start, data_start);
                c.failed = 1;
            }
        }
    }

    if (!c.failed) {
        buf_append(&cb, "\n; ---- 复位向量：镜像偏移 0xFFF0 处远跳到 _start ----\n"
                        "    times 0FFF0h - ($ - $$) db 0\n");
        buf_append(&cb, "    jmp 0F000h:_start\n");
        buf_appendf(&cb, "    times %d - ($ - $$) db 0\n", ROM_SIZE);
    }

    free(c.slots);

    if (c.failed) {
        free(cb.buf);
        g_8086_error = 1;
        return NULL;
    }
    return cb.buf;
}

/* ============================================================
 * AST 能力门禁（带行号）
 * ============================================================ */

static int g_gate_failed = 0;

/* 顶层声明的名字表：用来判定 address(x) 里的 x 是不是全局数据 */
static const char **g_top_names = NULL;
static int g_top_name_count = 0;
static int g_top_name_cap = 0;

static void top_name_add(const char *name) {
    if (!name)
        return;
    if (g_top_name_count == g_top_name_cap) {
        int cap = g_top_name_cap ? g_top_name_cap * 2 : 32;
        const char **grown =
            (const char **)realloc(g_top_names, (size_t)cap * sizeof(const char *));
        if (!grown)
            return;
        g_top_names = grown;
        g_top_name_cap = cap;
    }
    g_top_names[g_top_name_count++] = name;
}

static int is_top_name(const char *name) {
    if (!name)
        return 0;
    for (int i = 0; i < g_top_name_count; i++)
        if (strcmp(g_top_names[i], name) == 0)
            return 1;
    return 0;
}

static void collect_top_names(ASTNode *program, int start) {
    g_top_name_count = 0;
    for (int i = start; i < program->stmt_count; i++) {
        ASTNode *n = program->stmts[i];
        if (!n)
            continue;
        if (n->type == AST_VAR_DECL)
            top_name_add(n->var_name);
        else if (n->type == AST_ARRAY_DECL)
            top_name_add(n->array_name);
    }
}

static int gate_type(VarType t, const char *what, const char *name, int line, const char *path) {
    const char *nm = name ? name : "?";

    if (type_is_fn(t)) {
        diag_error(path, line, 0, "function pointer is not supported on target 8086-rom (%s '%s')",
                   what, nm);
        return -1;
    }
    if (type_is_dyn_trait(t)) {
        diag_error(path, line, 0, "dynamic trait objects are not supported on 8086-rom");
        return -1;
    }
    if (type_is_pointer(t)) {
        VarType base = type_pointee(t);
        if (base != TYPE_VOID && width8086(base) == 0) {
            diag_error(path, line, 0,
                       "pointer to %s is not supported on target 8086-rom (%s '%s'; pointee must "
                       "be 1 or 2 bytes)",
                       var_type_name(base), what, nm);
            return -1;
        }
        return 0;
    }
    switch (t) {
    case TYPE_VOID:
        return 0;
    case TYPE_F32:
    case TYPE_F64:
        diag_error(path, line, 0, "floating point is not supported on target 8086-rom (%s '%s')",
                   what, nm);
        return -1;
    case TYPE_STRING:
        diag_error(path, line, 0, "String is not supported on target 8086-rom (%s '%s')", what, nm);
        return -1;
    case TYPE_STR:
        diag_error(path, line, 0, "str is not supported on target 8086-rom (%s '%s')", what, nm);
        return -1;
    case TYPE_RUNE:
        diag_error(path, line, 0, "rune is not supported on target 8086-rom (%s '%s')", what, nm);
        return -1;
    case TYPE_STRUCT:
        diag_error(path, line, 0, "struct/class is not supported on target 8086-rom (%s '%s')",
                   what, nm);
        return -1;
    default:
        if (width8086(t) == 0) {
            diag_error(path, line, 0,
                       "type %s is not supported on target 8086-rom (%s '%s'; the widest integer "
                       "this target has is 16 bits)",
                       var_type_name(t), what, nm);
            return -1;
        }
        return 0;
    }
}

static int gate_expr(ASTNode *n, const char *path);

static int gate_stmt(ASTNode *n, const char *path) {
    if (!n || g_gate_failed)
        return 0;

    switch (n->type) {
    case AST_BLOCK:
        for (int i = 0; i < n->stmt_count; i++)
            if (gate_stmt(n->stmts[i], path) != 0)
                return -1;
        return 0;
    case AST_VAR_DECL:
        if (gate_type(n->var_type, "variable", n->var_name, n->line, path) != 0)
            return -1;
        return gate_expr(n->var_init, path);
    case AST_ARRAY_DECL:
        /* 走到这里说明数组声明出现在函数体内（顶层数组由调用方单独放行） */
        diag_error(path, n->line, 0,
                   "local arrays are not supported on target 8086-rom (variable '%s'; declare it "
                   "at file scope so it lives in the RAM data segment)",
                   n->array_name ? n->array_name : "?");
        return -1;
    case AST_STRUCT_DECL:
        diag_error(path, n->line, 0, "struct/class is not supported on target 8086-rom (type '%s')",
                   n->struct_name ? n->struct_name : "?");
        return -1;
    case AST_ASSIGN:
        /* 全局对象落在数据段（RAM，ADR-0015），写法与局部一致，直接放行 */
        return gate_expr(n->assign_expr, path);
    case AST_DEREF_ASSIGN:
        /* near pointer 指向数据段，`dereference(p) = v` 是真写 RAM */
        if (gate_expr(n->deref_target, path) != 0)
            return -1;
        return gate_expr(n->deref_value, path);
    case AST_ARRAY_ASSIGN:
        if (gate_expr(n->array_index, path) != 0)
            return -1;
        return gate_expr(n->array_assign_expr, path);
    case AST_IF:
        if (gate_expr(n->if_cond, path) != 0)
            return -1;
        if (gate_stmt(n->if_body, path) != 0)
            return -1;
        return gate_stmt(n->else_body, path);
    case AST_WHILE:
        if (gate_expr(n->while_cond, path) != 0)
            return -1;
        return gate_stmt(n->while_body, path);
    case AST_RETURN:
    case AST_EXPR_STMT:
        return gate_expr(n->expr, path);
    case AST_FUNC_DEF:
        return gate_stmt(n->func_body, path);
    default:
        return 0;
    }
}

/* 整数字面量的 16 位范围门禁。
 *
 * 8086 上所有整型（含 i32/u32）都是 16 位表示，一个装不下的字面量会被
 * 汇编器截断成一个「看起来合法」的小值——这类错误在运行期只表现为
 * 结果不对，没有任何线索。所以范围检查必须在编译期做掉（NFR-05）。 */
static int gate_literal(long long value, int negated, ASTNode *n, const char *path) {
    if (negated) {
        if (value > 32768) {
            diag_error(path, n->line, 0,
                       "integer literal -%lld does not fit in 16 bits on target 8086-rom (minimum "
                       "is -32768)",
                       value);
            return -1;
        }
        return 0;
    }
    if (value > 65535) {
        diag_error(
            path, n->line, 0,
            "integer literal %lld does not fit in 16 bits on target 8086-rom (maximum is 65535)",
            value);
        return -1;
    }
    return 0;
}

static int gate_expr(ASTNode *n, const char *path) {
    if (!n || g_gate_failed)
        return 0;

    switch (n->type) {
    case AST_NUMBER:
        return gate_literal(parse_int_literal(n->value), 0, n, path);
    case AST_FLOAT:
        diag_error(path, n->line, 0, "floating point is not supported on target 8086-rom");
        return -1;
    case AST_STRING:
        diag_error(path, n->line, 0, "String is not supported on target 8086-rom");
        return -1;
    case AST_BINARY:
        if (gate_expr(n->left, path) != 0)
            return -1;
        return gate_expr(n->right, path);
    case AST_UNARY:
        if (n->unary_op && strcmp(n->unary_op, "address") == 0) {
            ASTNode *t = n->unary_expr;
            if (t && t->type == AST_IDENT && !is_top_name(t->value)) {
                diag_error(
                    path, n->line, 0,
                    "taking the address of a local variable is not supported on target 8086-rom "
                    "(only data-segment objects have a stable offset; use a file-scope variable)");
                return -1;
            }
        }
        /* -123456 在 AST 里是 unary minus 包一个正数，范围要按负数判 */
        if (n->unary_op && strcmp(n->unary_op, "-") == 0 && n->unary_expr &&
            n->unary_expr->type == AST_NUMBER) {
            return gate_literal(parse_int_literal(n->unary_expr->value), 1, n, path);
        }
        return gate_expr(n->unary_expr, path);
    case AST_CAST:
        return gate_expr(n->expr, path);
    case AST_FUNC_CALL:
        /* ADR-0051 决策 5：panic 内建在 8086-rom 显式拒绝。先于实参检查，
         * 避免 String 实参先触发通用诊断而掩盖专门文案。 */
        if (n->call_name && strcmp(n->call_name, "panic") == 0) {
            diag_error(path, n->line, 0, "panic is not supported on the 8086-rom target");
            return -1;
        }
        for (int i = 0; i < n->arg_count; i++)
            if (gate_expr(n->args[i], path) != 0)
                return -1;
        return 0;
    case AST_FIELD_ACCESS:
    case AST_FIELD_ASSIGN:
        diag_error(path, n->line, 0, "struct/class is not supported on target 8086-rom");
        return -1;
    case AST_METHOD_CALL:
        if (n->call_name && (strcmp(n->call_name, "get_unchecked") == 0 ||
                             strcmp(n->call_name, "set_unchecked") == 0))
            return 0;
        diag_error(path, n->line, 0, "struct/class is not supported on target 8086-rom");
        return -1;
    default:
        return 0;
    }
}

int target8086_check_ast(ASTNode *program, int user_stmt_start, const char *path) {
    g_gate_failed = 0;
    if (!program)
        return 0;

    int start = user_stmt_start > 0 ? user_stmt_start : 0;
    collect_top_names(program, start);

    for (int i = start; i < program->stmt_count; i++) {
        ASTNode *n = program->stmts[i];
        if (!n)
            continue;
        if (n->call_abi != CALL_ABI_DEFAULT) {
            diag_error(path, n->line, 0,
                       "'extern \"<abi>\"' is not supported on the 8086-rom target");
            g_gate_failed = 1;
            return -1;
        }
        if (n->section_name) {
            diag_error(path, n->line, 0, "'#[section]' is not supported on the 8086-rom target");
            g_gate_failed = 1;
            return -1;
        }
        if (n->export_name) {
            diag_error(path, n->line, 0,
                       "'#[export_name]' is not supported on the 8086-rom target");
            g_gate_failed = 1;
            return -1;
        }
        if ((n->type == AST_VAR_DECL || n->type == AST_ARRAY_DECL) && n->is_extern_let) {
            diag_error(path, n->line, 0, "extern let is not supported on the 8086-rom target");
            g_gate_failed = 1;
            return -1;
        }
        if (n->type == AST_ARRAY_DECL) {
            /* 顶层数组是允许的：它落在 ROM 段内，地址可以被 16 位指针表达 */
            if (gate_type(n->var_type, "array", n->array_name, n->line, path) != 0) {
                g_gate_failed = 1;
                return -1;
            }
            continue;
        }
        if (n->type == AST_FUNC_DEF) {
            /* ADR-0051 决策 5：8086-rom 显式拒绝 #[panic_handler] 声明。 */
            if (n->is_panic_handler) {
                diag_error(path, n->line, 0,
                           "'#[panic_handler]' is not supported on the 8086-rom target");
                g_gate_failed = 1;
                return -1;
            }
            if (gate_type(n->func_ret_type, "return type of function", n->func_name, n->line,
                          path) != 0) {
                g_gate_failed = 1;
                return -1;
            }
            for (int k = 0; k < n->param_count; k++) {
                if (gate_type(n->param_types[k], "parameter of function", n->func_name, n->line,
                              path) != 0) {
                    g_gate_failed = 1;
                    return -1;
                }
            }
        }
        if (gate_stmt(n, path) != 0) {
            g_gate_failed = 1;
            return -1;
        }
    }
    return 0;
}
