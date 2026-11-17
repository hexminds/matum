#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "backend_8086.h"
#include "inline_asm.h"
#include "../utils.h"

/*
 * 16 位 8086 实模式 ROM 后端（S1 子集）。设计约束写在 backend_8086.h 顶部。
 *
 * 发射模型（刻意保守，先把链路打通）：
 *   每个 IR 指令都退化成「操作数进寄存器 -> 算 -> 写回栈槽」，
 *   不做寄存器分配。S1 的目标是可执行与可判定，不是代码质量。
 *
 *   栈槽布局（每槽 2 字节）：
 *       [bp + 0]  保存的 bp
 *       [bp + 2]  返回地址
 *       [bp + 4]  第 0 个实参
 *       [bp + 6]  第 1 个实参 ...
 *       [bp - 2]  第 0 个局部/临时变量
 *       [bp - 4]  第 1 个 ...
 */

#define ROM_SIZE 65536
#define RESET_VECTOR_OFFSET 0xFFF0

typedef struct {
    const char *name;
    int offset;      /* 相对 bp：局部/临时为负，形参为正 */
    int is_param;
} Slot;

typedef struct {
    CodeBuf *cb;
    const char *path;
    IrFunc *fn;
    Slot *slots;
    int slot_count;
    int slot_cap;
    int frame_size;      /* 局部槽总字节数（不含形参） */
    char label_prefix[192];  /* 每个函数的标签都带自己的前缀，避免跨函数撞名 */
    int next_label;
    int failed;
} Ctx;

static int g_8086_error = 0;

int emit8086_had_error(void) {
    return g_8086_error;
}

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

/* ---------------- 符号命名 ---------------- */

static void mangle_func(const char *name, int overloaded, int overload_index,
                        char *outbuf, size_t cap) {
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

static Slot *slot_add(Ctx *c, const char *name, int is_param, int param_index) {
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
    if (is_param) {
        s->offset = 4 + 2 * param_index;
    } else {
        c->frame_size += 2;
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
        return slot_add(c, op->name, 0, 0);
    }
    return NULL;
}

static int type_ok(VarType t) {
    /* 8086 只有 16 位以内整数；浮点/字符串/结构体在门禁阶段已拒，
     * 这里再兜一层，防止 IR 里溜进来的指针/结构体被当成整数发射。 */
    if (t & TYPE_POINTER_FLAG)
        return 0;
    switch (t) {
    case TYPE_VOID:
    case TYPE_BOOL:
    case TYPE_CHAR:
    case TYPE_I8:
    case TYPE_U8:
    case TYPE_BYTE:
    case TYPE_I16:
    case TYPE_U16:
    case TYPE_INT:
    case TYPE_I32:
    case TYPE_U32:
    case TYPE_ENUM:
        return 1;
    default:
        return 0;
    }
}

/* ---------------- 操作数装载 / 写回 ---------------- */

/* 把操作数装进指定的 16 位寄存器（ax / bx / cx / dx） */
static void load_operand(Ctx *c, const IrOperand *op, const char *reg) {
    if (c->failed)
        return;

    if (!type_ok(op->type) && op->kind != IRV_IMM && op->kind != IRV_NONE) {
        fail(c, "type is not supported on target 8086-rom (function '%s')",
             c->fn ? c->fn->name : "?");
        return;
    }

    switch (op->kind) {
    case IRV_IMM: {
        long long v = op->imm;
        if (v < -32768 || v > 65535) {
            fail(c, "immediate %lld does not fit in 16 bits on target 8086-rom",
                 v);
            return;
        }
        out(c, "    mov %s, %d", reg, (int)(v & 0xFFFF));
        return;
    }
    case IRV_TEMP:
    case IRV_LOCAL: {
        Slot *s = slot_of(c, op);
        if (!s)
            return;
        if (s->is_param)
            out(c, "    mov %s, [bp+%d]", reg, s->offset);
        else
            out(c, "    mov %s, [bp%d]", reg, s->offset);
        return;
    }
    case IRV_GLOBAL: {
        char sym[256];
        mangle_global(op->name, sym, sizeof(sym));
        out(c, "    mov %s, [%s]", reg, sym);
        return;
    }
    default:
        fail(c, "operand kind %d is not supported on target 8086-rom (function '%s')",
             (int)op->kind, c->fn ? c->fn->name : "?");
        return;
    }
}

/* 把寄存器写回目标操作数 */
static void store_operand(Ctx *c, const IrOperand *dst, const char *reg) {
    if (c->failed)
        return;

    switch (dst->kind) {
    case IRV_NONE:
        return;
    case IRV_TEMP:
    case IRV_LOCAL: {
        Slot *s = slot_of(c, dst);
        if (!s)
            return;
        if (s->is_param)
            out(c, "    mov [bp+%d], %s", s->offset, reg);
        else
            out(c, "    mov [bp%d], %s", s->offset, reg);
        return;
    }
    case IRV_GLOBAL: {
        char sym[256];
        mangle_global(dst->name, sym, sizeof(sym));
        out(c, "    mov [%s], %s", sym, reg);
        return;
    }
    default:
        fail(c, "cannot store to operand kind %d on target 8086-rom",
             (int)dst->kind);
        return;
    }
}

/* ---------------- 比较与布尔化 ---------------- */

static int is_compare(const char *text) {
    return text && (strcmp(text, "<") == 0 || strcmp(text, ">") == 0 ||
                    strcmp(text, "<=") == 0 || strcmp(text, ">=") == 0 ||
                    strcmp(text, "==") == 0 || strcmp(text, "!=") == 0);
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
        if (!type_ok(c->fn->params[i].type)) {
            diag_error(c->path, 0, 0,
                       "parameter '%s' of function '%s' has a type that is not supported on target 8086-rom",
                       c->fn->params[i].name, c->fn->name);
            return -1;
        }
        if (!slot_add(c, c->fn->params[i].name, 1, i))
            return -1;
    }
    return 0;
}

/* 局部/临时先扫一遍，确定栈帧大小（发射时就不用反复改 sub sp） */
static void prepass_slots(Ctx *c) {
    for (int i = 0; i < c->fn->code_count; i++) {
        IrInstr *in = &c->fn->code[i];
        IrOperand *ops[3] = { &in->dst, &in->a, &in->b };
        for (int k = 0; k < 3; k++) {
            if (ops[k]->kind == IRV_TEMP || ops[k]->kind == IRV_LOCAL) {
                if (!slot_find(c, ops[k]->name))
                    slot_add(c, ops[k]->name, 0, 0);
            }
        }
        if (in->op == IR_CALL) {
            for (int k = 0; k < in->arg_count; k++) {
                if (in->args[k].op.kind == IRV_TEMP ||
                    in->args[k].op.kind == IRV_LOCAL) {
                    if (!slot_find(c, in->args[k].op.name))
                        slot_add(c, in->args[k].op.name, 0, 0);
                }
            }
        }
    }
}

/* ---------------- 单条指令 ---------------- */

static void emit_instr(Ctx *c, IrInstr *in) {
    if (c->failed)
        return;

    switch (in->op) {
    case IR_LOCAL_DECL:
        if (in->imm > 0 || in->a.is_array) {
            fail(c, "arrays are not supported on target 8086-rom (function '%s', variable '%s')",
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
        if (in->flags & IRF_FLOAT) {
            fail(c, "floating point is not supported on target 8086-rom (function '%s')",
                 c->fn->name);
            return;
        }
        load_operand(c, &in->a, "ax");
        store_operand(c, &in->dst, "ax");
        return;

    case IR_STORE:
        load_operand(c, &in->a, "ax");
        store_operand(c, &in->dst, "ax");
        return;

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
            fail(c, "unary operator '%s' is not supported on target 8086-rom (function '%s')",
                 t, c->fn->name);
            return;
        }
        store_operand(c, &in->dst, "ax");
        return;
    }

    case IR_BINOP: {
        const char *t = in->text ? in->text : "";
        load_operand(c, &in->a, "ax");
        load_operand(c, &in->b, "bx");
        if (c->failed)
            return;

        if (is_compare(t)) {
            if (emit_compare(c, t, (in->flags & IRF_UNSIGNED) != 0) != 0) {
                fail(c, "comparison '%s' is not supported on target 8086-rom", t);
                return;
            }
        } else if (strcmp(t, "+") == 0) {
            out(c, "    add ax, bx");
        } else if (strcmp(t, "-") == 0) {
            out(c, "    sub ax, bx");
        } else if (strcmp(t, "*") == 0) {
            out(c, "    imul bx");
        } else if (strcmp(t, "/") == 0) {
            out(c, "    cwd");
            out(c, "    idiv bx");
        } else if (strcmp(t, "%") == 0) {
            out(c, "    cwd");
            out(c, "    idiv bx");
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
            out(c, (in->flags & IRF_UNSIGNED) ? "    shr ax, cl" : "    sar ax, cl");
        } else {
            fail(c, "binary operator '%s' is not supported on target 8086-rom (function '%s')",
                 t, c->fn->name);
            return;
        }
        store_operand(c, &in->dst, "ax");
        return;
    }

    case IR_CALL: {
        if (!in->sym_is_user) {
            fail(c, "external function '%s' is not available on target 8086-rom (no libc / no runtime; function '%s')",
                 in->sym_name ? in->sym_name : "?", c->fn->name);
            return;
        }
        for (int i = 0; i < in->arg_count; i++) {
            if (in->args[i].mode != IR_ARG_GP) {
                fail(c, "passing a struct or float argument is not supported on target 8086-rom (function '%s')",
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
        char sym[256];
        mangle_func(in->sym_name ? in->sym_name : "?", in->sym_overloaded,
                    in->sym_overload_index, sym, sizeof(sym));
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
        out(c, "    ret");
        return;
    }

    case IR_ASM: {
        if (inline_asm_render(c->cb, in->text, in->line, c->path,
                              CODEGEN_NASM16) != 0) {
            c->failed = 1;
        }
        return;
    }

    case IR_NOP:
        return;

    default:
        fail(c, "IR operation %d is not supported on target 8086-rom (function '%s', S1 subset)",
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

    if (!type_ok(fn->ret_type) && !fn->is_void) {
        diag_error(c->path, 0, 0,
                   "return type of function '%s' is not supported on target 8086-rom",
                   fn->name);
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

    char sym[256];
    mangle_func(fn->name, fn->sym_overloaded, fn->sym_overload_index, sym,
                sizeof(sym));
    snprintf(c->label_prefix, sizeof(c->label_prefix), "%s", sym);

    out(c, "");
    out(c, "; function %s", fn->name);
    out(c, "%s:", sym);
    out(c, "    push bp");
    out(c, "    mov bp, sp");
    if (c->frame_size > 0)
        out(c, "    sub sp, %d", c->frame_size);

    for (int i = 0; i < fn->code_count; i++)
        emit_instr(c, &fn->code[i]);

    /* 兜底收尾：没有显式 return 的路径从这里回去 */
    out(c, "    mov sp, bp");
    out(c, "    pop bp");
    out(c, "    ret");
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
                   "target 8086-rom needs a 'main' function in the input file (it is the ROM entry point)");
        g_8086_error = 1;
        return NULL;
    }

    Ctx c;
    memset(&c, 0, sizeof(c));
    CodeBuf cb;
    buf_init(&cb);
    c.cb = &cb;
    c.path = path;

    buf_append(&cb,
               "; matum 16-bit 8086 real-mode ROM (S1)\n"
               "; 由 matumc --target=8086-rom 生成，交给外部 NASM: nasm -f bin\n"
               "; 单一 64KB 段：CS = DS = 0xF000，栈在物理 0x0000:0xFFFE（RAM）\n"
               "\n"
               "bits 16\n"
               "org 0\n"
               "\n"
               "_start:\n"
               "    cli\n"
               "    mov ax, cs\n"
               "    mov ds, ax\n"
               "    xor ax, ax\n"
               "    mov ss, ax\n"
               "    mov sp, 0FFFEh\n"
               "    call mtm_f_main\n"
               "_halt:\n"
               "    cli\n"
               "    hlt\n"
               "    jmp _halt\n");

    for (int i = 0; i < ir->func_count; i++) {
        if (!ir->funcs[i].from_input)
            continue;   /* 预置运行时不在 8086 目标上发射 */
        emit_func(&c, &ir->funcs[i]);
        if (c.failed)
            break;
    }

    if (!c.failed) {
        int emitted_data = 0;
        for (int i = 0; i < ir->global_count; i++) {
            if (!ir->globals[i].from_input)
                continue;
            if (!emitted_data) {
                buf_append(&cb, "\n; ---- 全局数据（BSS，镜像里是全 0）----\n");
                emitted_data = 1;
            }
            char sym[256];
            mangle_global(ir->globals[i].name, sym, sizeof(sym));
            if (ir->globals[i].kind == IRG_ARRAY) {
                buf_appendf(&cb, "%s: times %d dw 0\n", sym,
                            ir->globals[i].array_size > 0
                                ? ir->globals[i].array_size
                                : 1);
            } else {
                buf_appendf(&cb, "%s: dw 0\n", sym);
            }
        }
    }

    if (!c.failed) {
        buf_append(&cb,
                   "\n; ---- 复位向量：镜像偏移 0xFFF0 处远跳到 _start ----\n"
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

static int gate_type(VarType t, const char *what, const char *name, int line,
                     const char *path) {
    if (t & TYPE_POINTER_FLAG) {
        diag_error(path, line, 0,
                   "pointer type is not supported on target 8086-rom (%s '%s')",
                   what, name ? name : "?");
        return -1;
    }
    switch (t) {
    case TYPE_F32:
    case TYPE_F64:
        diag_error(path, line, 0,
                   "floating point is not supported on target 8086-rom (%s '%s')",
                   what, name ? name : "?");
        return -1;
    case TYPE_STRING:
        diag_error(path, line, 0,
                   "String is not supported on target 8086-rom (%s '%s')",
                   what, name ? name : "?");
        return -1;
    case TYPE_STRUCT:
        diag_error(path, line, 0,
                   "struct/class is not supported on target 8086-rom (%s '%s')",
                   what, name ? name : "?");
        return -1;
    default:
        if (!type_ok(t) && t != TYPE_VOID) {
            diag_error(path, line, 0,
                       "type is not supported on target 8086-rom (%s '%s')",
                       what, name ? name : "?");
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
        diag_error(path, n->line, 0,
                   "arrays are not supported on target 8086-rom (variable '%s')",
                   n->array_name ? n->array_name : "?");
        return -1;
    case AST_STRUCT_DECL:
        diag_error(path, n->line, 0,
                   "struct/class is not supported on target 8086-rom (type '%s')",
                   n->struct_name ? n->struct_name : "?");
        return -1;
    case AST_ASSIGN:
        return gate_expr(n->assign_expr, path);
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

static int gate_expr(ASTNode *n, const char *path) {
    if (!n || g_gate_failed)
        return 0;

    switch (n->type) {
    case AST_FLOAT:
        diag_error(path, n->line, 0,
                   "floating point is not supported on target 8086-rom");
        return -1;
    case AST_STRING:
        diag_error(path, n->line, 0,
                   "String is not supported on target 8086-rom");
        return -1;
    case AST_NEW:
        diag_error(path, n->line, 0,
                   "'new' is not supported on target 8086-rom (no heap)");
        return -1;
    case AST_DELETE:
        diag_error(path, n->line, 0,
                   "'delete' is not supported on target 8086-rom (no heap)");
        return -1;
    case AST_BINARY:
        if (gate_expr(n->left, path) != 0)
            return -1;
        return gate_expr(n->right, path);
    case AST_UNARY:
        return gate_expr(n->unary_expr, path);
    case AST_CAST:
        return gate_expr(n->expr, path);
    case AST_FUNC_CALL:
        for (int i = 0; i < n->arg_count; i++)
            if (gate_expr(n->args[i], path) != 0)
                return -1;
        return 0;
    case AST_ARRAY_ACCESS:
        diag_error(path, n->line, 0,
                   "arrays are not supported on target 8086-rom");
        return -1;
    case AST_FIELD_ACCESS:
    case AST_FIELD_ASSIGN:
    case AST_METHOD_CALL:
        diag_error(path, n->line, 0,
                   "struct/class is not supported on target 8086-rom");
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
    for (int i = start; i < program->stmt_count; i++) {
        ASTNode *n = program->stmts[i];
        if (!n)
            continue;
        if (n->type == AST_FUNC_DEF) {
            if (gate_type(n->func_ret_type, "return type of function",
                          n->func_name, n->line, path) != 0) {
                g_gate_failed = 1;
                return -1;
            }
            for (int k = 0; k < n->param_count; k++) {
                if (gate_type(n->param_types[k], "parameter of function",
                              n->func_name, n->line, path) != 0) {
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
