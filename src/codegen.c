#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "codegen.h"

/* ============================================================
 * x86-64 assembly code generator (GAS syntax, Intel mode)
 * Target: Windows MinGW (Microsoft x64 calling convention)
 * ============================================================ */

#define BUF_INIT_SIZE 4096

/* ---- output buffer ---- */
typedef struct {
    char *buf;
    int   len;
    int   cap;
} CodeBuf;

static void buf_init(CodeBuf *cb) {
    cb->cap = BUF_INIT_SIZE;
    cb->buf = (char *)malloc(cb->cap);
    cb->buf[0] = '\0';
    cb->len = 0;
}

static void buf_append(CodeBuf *cb, const char *str) {
    int slen = (int)strlen(str);
    if (cb->len + slen + 1 > cb->cap) {
        while (cb->len + slen + 1 > cb->cap)
            cb->cap *= 2;
        cb->buf = (char *)realloc(cb->buf, cb->cap);
    }
    snprintf(cb->buf + cb->len, cb->cap - cb->len, "%s", str);
    cb->len += slen;
}

static void buf_appendf(CodeBuf *cb, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char tmp[512];
    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    buf_append(cb, tmp);
}

/* ---- local variable tracking ---- */
static int g_label_counter = 0;

static int type_size(VarType t) {
    switch (t) {
        case TYPE_VOID:   return 0;
        case TYPE_BOOL:
        case TYPE_I8:
        case TYPE_U8:
        case TYPE_BYTE:
        case TYPE_CHAR:   return 1;
        case TYPE_I16:
        case TYPE_U16:    return 2;
        case TYPE_I32:
        case TYPE_U32:
        case TYPE_F32:
        case TYPE_INT:    return 4;
        case TYPE_I64:
        case TYPE_U64:
        case TYPE_F64:
        case TYPE_USIZE:
        case TYPE_ISIZE:  return 8;
        case TYPE_STRING: return 16;
        default:          return 4;
    }
}

static int is_string_type(VarType t) {
    return t == TYPE_STRING;
}

static int is_64bit_type(VarType t) {
    switch (t) {
        case TYPE_I64:
        case TYPE_U64:
        case TYPE_F64:
        case TYPE_USIZE:
        case TYPE_ISIZE:  return 1;
        default:          return 0;
    }
}

static int is_float_type(VarType t) {
    return t == TYPE_F32 || t == TYPE_F64;
}

static int is_1byte_type(VarType t) {
    switch (t) {
        case TYPE_BOOL:
        case TYPE_I8:
        case TYPE_U8:
        case TYPE_BYTE:
        case TYPE_CHAR:   return 1;
        default:          return 0;
    }
}

static int is_2byte_type(VarType t) {
    return t == TYPE_I16 || t == TYPE_U16;
}

typedef struct {
    char name[64];
    int  offset;     /* negative offset from RBP */
    int  len_offset; /* String 的 len 所在偏移 */
    int  is_array;   /* 1 = 数组（栈上存储或形参指针） */
    int  is_param;   /* 1 = 数组形参（栈槽里保存的是指针） */
    int  is_string;  /* 1 = String 切片（ptr + len） */
    int  array_size; /* 数组元素个数；0 表示未知 */
    VarType var_type; /* the declared type of this variable */
} LocalVar;

/* ---- function context ---- */
typedef struct {
    LocalVar *locals;
    int       local_count;
    int       local_cap;
    int       stack_size;     /* total bytes of locals */
    int       label_id;       /* unique label counter */
    int       while_depth;
    int       while_labels[32][2];  /* [start_label_id, end_label_id] */
} FuncCtx;

static void funcctx_init(FuncCtx *fc) {
    fc->local_cap = 16;
    fc->locals = (LocalVar *)malloc(sizeof(LocalVar) * fc->local_cap);
    fc->local_count = 0;
    fc->stack_size = 0;
    fc->label_id = g_label_counter;
    fc->while_depth = 0;
}

static void funcctx_free(FuncCtx *fc) {
    free(fc->locals);
}

static int funcctx_add_local_typed(FuncCtx *fc, const char *name, VarType vt) {
    for (int i = 0; i < fc->local_count; i++) {
        if (strcmp(fc->locals[i].name, name) == 0)
            return fc->locals[i].offset;
    }
    if (fc->local_count >= fc->local_cap) {
        fc->local_cap *= 2;
        fc->locals = (LocalVar *)realloc(fc->locals, sizeof(LocalVar) * fc->local_cap);
    }
    int sz = type_size(vt);
    int aligned = (sz + 7) & ~7;
    if (aligned < 8) aligned = 8;
    fc->stack_size += aligned;
    int off = -fc->stack_size;
    snprintf(fc->locals[fc->local_count].name, 64, "%s", name);
    fc->locals[fc->local_count].offset = off;
    fc->locals[fc->local_count].len_offset = (vt == TYPE_STRING) ? off + 8 : 0;
    fc->locals[fc->local_count].is_array = 0;
    fc->locals[fc->local_count].is_param = 0;
    fc->locals[fc->local_count].is_string = (vt == TYPE_STRING) ? 1 : 0;
    fc->locals[fc->local_count].array_size = 0;
    fc->locals[fc->local_count].var_type = vt;
    fc->local_count++;
    return off;
}

static int funcctx_add_local(FuncCtx *fc, const char *name) {
    return funcctx_add_local_typed(fc, name, TYPE_I32);
}

static int funcctx_add_string_local(FuncCtx *fc, const char *name) {
    return funcctx_add_local_typed(fc, name, TYPE_STRING);
}

/* 在栈上分配数组存储（每个元素按 4 字节处理） */
static int funcctx_add_array(FuncCtx *fc, const char *name, int elem_count) {
    for (int i = 0; i < fc->local_count; i++) {
        if (strcmp(fc->locals[i].name, name) == 0)
            return fc->locals[i].offset;
    }
    if (fc->local_count >= fc->local_cap) {
        fc->local_cap *= 2;
        fc->locals = (LocalVar *)realloc(fc->locals, sizeof(LocalVar) * fc->local_cap);
    }
    int total = elem_count * 4;
    int aligned = (total + 7) & ~7;
    fc->stack_size += aligned;
    int off = -fc->stack_size;
    snprintf(fc->locals[fc->local_count].name, 64, "%s", name);
    fc->locals[fc->local_count].offset = off;
    fc->locals[fc->local_count].len_offset = 0;
    fc->locals[fc->local_count].is_array = 1;
    fc->locals[fc->local_count].is_param = 0;
    fc->locals[fc->local_count].is_string = 0;
    fc->locals[fc->local_count].array_size = elem_count;
    fc->locals[fc->local_count].var_type = TYPE_I32;
    fc->local_count++;
    return off;
}

static LocalVar *funcctx_find_var(FuncCtx *fc, const char *name) {
    for (int i = 0; i < fc->local_count; i++) {
        if (strcmp(fc->locals[i].name, name) == 0)
            return &fc->locals[i];
    }
    return NULL;
}

static int funcctx_find_local(FuncCtx *fc, const char *name) {
    LocalVar *v = funcctx_find_var(fc, name);
    return v ? v->offset : 0;  /* 0 = not found, treat as global */
}

static int funcctx_new_label(FuncCtx *fc) {
    int id = fc->label_id++;
    if (fc->label_id > g_label_counter)
        g_label_counter = fc->label_id;
    return id;
}

/* ---- string literal tracking ---- */
#define MAX_STRLITS 256
typedef struct {
    char label[16];
    char value[4096];
} StrLit;

static StrLit strlits[MAX_STRLITS];
static int   strlit_count = 0;

static const char *strlit_add(const char *value) {
    for (int i = 0; i < strlit_count; i++) {
        if (strcmp(strlits[i].value, value) == 0)
            return strlits[i].label;
    }
    if (strlit_count >= MAX_STRLITS) return "matum_str0";
    snprintf(strlits[strlit_count].label, sizeof(strlits[strlit_count].label), "matum_str%d", strlit_count);
    snprintf(strlits[strlit_count].value, sizeof(strlits[strlit_count].value), "%s", value);
    strlit_count++;
    return strlits[strlit_count - 1].label;
}

static void strlit_reset(void) {
    strlit_count = 0;
}

/* ---- float literal tracking ---- */
#define MAX_FLOATLITS 256
typedef struct {
    char label[16];
    char value[64];
    int  is_f64;
} FloatLit;

static FloatLit floatlits[MAX_FLOATLITS];
static int      floatlit_count = 0;

static const char *floatlit_add(const char *value, int is_f64) {
    for (int i = 0; i < floatlit_count; i++) {
        if (strcmp(floatlits[i].value, value) == 0 && floatlits[i].is_f64 == is_f64)
            return floatlits[i].label;
    }
    if (floatlit_count >= MAX_FLOATLITS) return "matum_flt0";
    snprintf(floatlits[floatlit_count].label, sizeof(floatlits[floatlit_count].label),
             "matum_flt%d", floatlit_count);
    snprintf(floatlits[floatlit_count].value, sizeof(floatlits[floatlit_count].value), "%s", value);
    floatlits[floatlit_count].is_f64 = is_f64;
    floatlit_count++;
    return floatlits[floatlit_count - 1].label;
}

static void floatlit_reset(void) {
    floatlit_count = 0;
}

/* ---- codegen target and symbol tables ---- */
static CodegenTarget g_target = CODEGEN_GAS;

static int is_masm(void) {
    return g_target == CODEGEN_MASM;
}

#define MAX_SYMBOLS 256
static char g_user_funcs[MAX_SYMBOLS][64];
static int  g_user_func_count = 0;
static char g_externs[MAX_SYMBOLS][64];
static int  g_extern_count = 0;
static char g_global_arrays[MAX_SYMBOLS][64];
static int  g_global_array_count = 0;
static char g_global_strings[MAX_SYMBOLS][64];
static int  g_global_string_count = 0;
static char g_string_funcs[MAX_SYMBOLS][64];
static int  g_string_func_count = 0;
static int  g_call_tmp_serial = 0;
static int  g_arr_tmp_serial = 0;

static char g_global_var_names[MAX_SYMBOLS][64];
static VarType g_global_var_types[MAX_SYMBOLS];
static int  g_global_var_count = 0;

static VarType g_user_func_ret_types[MAX_SYMBOLS];
static int  g_user_func_ret_type_count = 0;

static CodeBuf *g_cb = NULL;
static FuncCtx *g_fc = NULL;

static int name_in_list(char list[][64], int count, const char *name) {
    for (int i = 0; i < count; i++) {
        if (strcmp(list[i], name) == 0)
            return 1;
    }
    return 0;
}

static void add_name(char list[][64], int *count, const char *name) {
    if (*count >= MAX_SYMBOLS || name_in_list(list, *count, name))
        return;
    snprintf(list[*count], 64, "%s", name);
    (*count)++;
}

static int is_user_func(const char *name) {
    return name_in_list(g_user_funcs, g_user_func_count, name);
}

static int is_global_array(const char *name) {
    return name_in_list(g_global_arrays, g_global_array_count, name);
}

static int is_global_string(const char *name) {
    return name_in_list(g_global_strings, g_global_string_count, name);
}

static int is_string_func(const char *name) {
    return name_in_list(g_string_funcs, g_string_func_count, name);
}

static void add_global_var(const char *name, VarType vt) {
    if (g_global_var_count >= MAX_SYMBOLS) return;
    for (int i = 0; i < g_global_var_count; i++) {
        if (strcmp(g_global_var_names[i], name) == 0) return;
    }
    snprintf(g_global_var_names[g_global_var_count], 64, "%s", name);
    g_global_var_types[g_global_var_count] = vt;
    g_global_var_count++;
}

static VarType find_global_var_type(const char *name) {
    for (int i = 0; i < g_global_var_count; i++) {
        if (strcmp(g_global_var_names[i], name) == 0)
            return g_global_var_types[i];
    }
    return TYPE_INT;
}

static VarType find_user_func_ret_type(const char *name) {
    for (int i = 0; i < g_user_func_ret_type_count; i++) {
        if (strcmp(g_user_funcs[i], name) == 0)
            return g_user_func_ret_types[i];
    }
    return TYPE_INT;
}

static void collect_symbols(ASTNode *program) {
    g_user_func_count = 0;
    g_extern_count = 0;
    g_global_array_count = 0;
    g_global_string_count = 0;
    g_string_func_count = 0;
    g_global_var_count = 0;
    g_user_func_ret_type_count = 0;
    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *stmt = program->stmts[i];
        if (stmt->type == AST_FUNC_DEF) {
            add_name(g_user_funcs, &g_user_func_count, stmt->func_name);
            if (g_user_func_ret_type_count < MAX_SYMBOLS) {
                g_user_func_ret_types[g_user_func_ret_type_count] = stmt->func_ret_type;
                g_user_func_ret_type_count++;
            }
            if (stmt->func_ret_type == TYPE_STRING)
                add_name(g_string_funcs, &g_string_func_count, stmt->func_name);
        } else if (stmt->type == AST_EXTERN_DECL) {
            add_name(g_externs, &g_extern_count, stmt->func_name);
            if (g_user_func_ret_type_count < MAX_SYMBOLS) {
                g_user_func_ret_types[g_user_func_ret_type_count] = stmt->func_ret_type;
                g_user_func_ret_type_count++;
            }
            if (stmt->func_ret_type == TYPE_STRING)
                add_name(g_string_funcs, &g_string_func_count, stmt->func_name);
        } else if (stmt->type == AST_ARRAY_DECL) {
            add_name(g_global_arrays, &g_global_array_count, stmt->array_name);
        } else if (stmt->type == AST_VAR_DECL) {
            add_global_var(stmt->var_name, stmt->var_type);
            if (stmt->var_type == TYPE_STRING)
                add_name(g_global_strings, &g_global_string_count, stmt->var_name);
        }
    }
    if (is_masm()) {
        add_name(g_externs, &g_extern_count, "_write");
        add_name(g_externs, &g_extern_count, "_read");
        add_name(g_externs, &g_extern_count, "CreateFileA");
        add_name(g_externs, &g_extern_count, "CloseHandle");
        add_name(g_externs, &g_extern_count, "ReadFile");
        add_name(g_externs, &g_extern_count, "WriteFile");
    }
}

static int is_intrinsic(const char *name) {
    return strcmp(name, "__write_cp") == 0 ||
           strcmp(name, "__read_byte") == 0 ||
           strcmp(name, "__str_len") == 0 ||
           strcmp(name, "__write_byte") == 0 ||
           strcmp(name, "__str_slice") == 0 ||
           strcmp(name, "__file_open") == 0 ||
           strcmp(name, "__file_close") == 0 ||
           strcmp(name, "__file_read") == 0 ||
           strcmp(name, "__file_write") == 0;
}

/* masm 下给用户函数加前缀，避免 add/sub 等与 MASM 指令重名 */
static void emit_func_name(const char *name, char *out, size_t out_size) {
    if (is_masm() && strcmp(name, "main") != 0 && is_user_func(name))
        snprintf(out, out_size, "matum_fn_%s", name);
    else
        snprintf(out, out_size, "%s", name);
}

static void emit_global_name(const char *name, char *out, size_t out_size) {
    if (is_masm())
        snprintf(out, out_size, "matum_g_%s", name);
    else
        snprintf(out, out_size, "%s", name);
}

/* 取符号地址（字符串、全局数组等） */
static void emit_symbol_lea(CodeBuf *cb, const char *reg, const char *symbol) {
    if (is_masm())
        buf_appendf(cb, "    lea %s, %s\n", reg, symbol);
    else
        buf_appendf(cb, "    lea %s, [rip + %s]\n", reg, symbol);
}

/* ---- forward declarations ---- */
static void gen_expr(CodeBuf *cb, FuncCtx *fc, ASTNode *node);
static void gen_node(CodeBuf *cb, FuncCtx *fc, ASTNode *node);

/* 推断表达式是否为 String 切片（用于调用参数占两个槽） */
static int expr_is_string(FuncCtx *fc, ASTNode *node) {
    if (!node) return 0;
    if (node->type == AST_STRING)
        return 1;
    if (node->type == AST_IDENT) {
        LocalVar *v = funcctx_find_var(fc, node->value);
        if (v && v->is_string)
            return 1;
        return is_global_string(node->value);
    }
    if (node->type == AST_FUNC_CALL)
        return is_string_func(node->call_name);
    return 0;
}

static VarType expr_type(FuncCtx *fc, ASTNode *node) {
    if (!node) return TYPE_INT;
    switch (node->type) {
        case AST_FLOAT: {
            const char *v = node->value;
            int len = (int)strlen(v);
            int has_e = 0, digits_after_dot = 0, after_dot = 0;
            for (int i = 0; i < len; i++) {
                if (v[i] == 'e' || v[i] == 'E') { has_e = 1; break; }
                if (after_dot) digits_after_dot++;
                if (v[i] == '.') after_dot = 1;
            }
            if (has_e || digits_after_dot > 7)
                return TYPE_F64;
            double d = atof(v);
            if (d != (double)(float)d)
                return TYPE_F64;
            return TYPE_F32;
        }
        case AST_NUMBER:
            return TYPE_I32;
        case AST_STRING:
            return TYPE_STRING;
        case AST_IDENT: {
            LocalVar *v = funcctx_find_var(fc, node->value);
            if (v) return v->var_type;
            if (is_global_string(node->value)) return TYPE_STRING;
            return find_global_var_type(node->value);
        }
        case AST_BINARY: {
            VarType lt = expr_type(fc, node->left);
            VarType rt = expr_type(fc, node->right);
            if (is_float_type(lt) || is_float_type(rt)) {
                if (lt == TYPE_F64 || rt == TYPE_F64) return TYPE_F64;
                return TYPE_F32;
            }
            if (is_64bit_type(lt) || is_64bit_type(rt)) return TYPE_I64;
            return TYPE_I32;
        }
        case AST_UNARY:
            return expr_type(fc, node->unary_expr);
        case AST_FUNC_CALL:
            return find_user_func_ret_type(node->call_name);
        case AST_ARRAY_ACCESS: {
            LocalVar *v = funcctx_find_var(fc, node->array_access_name);
            if (v) return v->var_type;
            return TYPE_I32;
        }
        default:
            return TYPE_INT;
    }
}

static int expr_is_float(FuncCtx *fc, ASTNode *node) {
    return is_float_type(expr_type(fc, node));
}

static int expr_is_f64(FuncCtx *fc, ASTNode *node) {
    return expr_type(fc, node) == TYPE_F64;
}

/* ---- emit a variable reference (load value, or address for arrays) ---- */
static void emit_load_ident(CodeBuf *cb, FuncCtx *fc, const char *name) {
    LocalVar *v = funcctx_find_var(fc, name);
    char gname[128];

    if (v) {
        if (v->is_string) {
            buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", v->offset);
            buf_appendf(cb, "    mov rdx, qword ptr [rbp %d]\n", v->len_offset);
        } else if (v->is_array) {
            if (v->is_param)
                buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", v->offset);
            else
                buf_appendf(cb, "    lea rax, [rbp %d]\n", v->offset);
        } else if (is_64bit_type(v->var_type)) {
            buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", v->offset);
        } else if (is_1byte_type(v->var_type)) {
            buf_appendf(cb, "    movzx eax, byte ptr [rbp %d]\n", v->offset);
        } else if (is_2byte_type(v->var_type)) {
            buf_appendf(cb, "    movzx eax, word ptr [rbp %d]\n", v->offset);
        } else {
            buf_appendf(cb, "    mov eax, dword ptr [rbp %d]\n", v->offset);
        }
        return;
    }

    emit_global_name(name, gname, sizeof(gname));
    if (is_global_array(name)) {
        emit_symbol_lea(cb, "rax", gname);
    } else if (is_global_string(name)) {
        if (is_masm()) {
            emit_symbol_lea(cb, "rdx", gname);
            buf_append(cb, "    mov rax, qword ptr [rdx]\n");
            buf_append(cb, "    mov rdx, qword ptr [rdx + 8]\n");
        } else {
            buf_appendf(cb, "    mov rax, qword ptr [rip + %s]\n", gname);
            buf_appendf(cb, "    mov rdx, qword ptr [rip + %s + 8]\n", gname);
        }
    } else {
        VarType gvt = find_global_var_type(name);
        if (is_masm()) {
            emit_symbol_lea(cb, "rdx", gname);
            if (is_64bit_type(gvt))      buf_append(cb, "    mov rax, qword ptr [rdx]\n");
            else if (is_1byte_type(gvt)) buf_append(cb, "    movzx eax, byte ptr [rdx]\n");
            else if (is_2byte_type(gvt)) buf_append(cb, "    movzx eax, word ptr [rdx]\n");
            else                          buf_append(cb, "    mov eax, dword ptr [rdx]\n");
        } else {
            if (is_64bit_type(gvt))      buf_appendf(cb, "    mov rax, qword ptr [rip + %s]\n", gname);
            else if (is_1byte_type(gvt)) buf_appendf(cb, "    movzx eax, byte ptr [rip + %s]\n", gname);
            else if (is_2byte_type(gvt)) buf_appendf(cb, "    movzx eax, word ptr [rip + %s]\n", gname);
            else                          buf_appendf(cb, "    mov eax, dword ptr [rip + %s]\n", gname);
        }
    }
}

/* ---- emit store to a scalar variable ---- */
static void emit_store_local(CodeBuf *cb, FuncCtx *fc, const char *name) {
    LocalVar *v = funcctx_find_var(fc, name);
    char gname[128];

    if (v) {
        if (v->is_string) {
            buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", v->offset);
            buf_appendf(cb, "    mov qword ptr [rbp %d], rdx\n", v->len_offset);
        } else if (is_64bit_type(v->var_type)) {
            buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", v->offset);
        } else if (is_1byte_type(v->var_type)) {
            buf_appendf(cb, "    mov byte ptr [rbp %d], al\n", v->offset);
        } else if (is_2byte_type(v->var_type)) {
            buf_appendf(cb, "    mov word ptr [rbp %d], ax\n", v->offset);
        } else {
            buf_appendf(cb, "    mov dword ptr [rbp %d], eax\n", v->offset);
        }
        return;
    }

    emit_global_name(name, gname, sizeof(gname));
    if (is_global_string(name)) {
        if (is_masm()) {
            emit_symbol_lea(cb, "r8", gname);
            buf_append(cb, "    mov qword ptr [r8], rax\n");
            buf_append(cb, "    mov qword ptr [r8 + 8], rdx\n");
        } else {
            buf_appendf(cb, "    mov qword ptr [rip + %s], rax\n", gname);
            buf_appendf(cb, "    mov qword ptr [rip + %s + 8], rdx\n", gname);
        }
    } else {
        VarType gvt = find_global_var_type(name);
        if (is_masm()) {
            emit_symbol_lea(cb, "rdx", gname);
            if (is_64bit_type(gvt))      buf_append(cb, "    mov qword ptr [rdx], rax\n");
            else if (is_1byte_type(gvt)) buf_append(cb, "    mov byte ptr [rdx], al\n");
            else if (is_2byte_type(gvt)) buf_append(cb, "    mov word ptr [rdx], ax\n");
            else                          buf_append(cb, "    mov dword ptr [rdx], eax\n");
        } else {
            if (is_64bit_type(gvt))      buf_appendf(cb, "    mov qword ptr [rip + %s], rax\n", gname);
            else if (is_1byte_type(gvt)) buf_appendf(cb, "    mov byte ptr [rip + %s], al\n", gname);
            else if (is_2byte_type(gvt)) buf_appendf(cb, "    mov word ptr [rip + %s], ax\n", gname);
            else                          buf_appendf(cb, "    mov dword ptr [rip + %s], eax\n", gname);
        }
    }
}

/* ---- emit float load: variable → XMM0 ---- */
static void emit_load_float(CodeBuf *cb, FuncCtx *fc, const char *name) {
    LocalVar *v = funcctx_find_var(fc, name);
    char gname[128];

    if (v) {
        if (v->var_type == TYPE_F64)
            buf_appendf(cb, "    movsd xmm0, qword ptr [rbp %d]\n", v->offset);
        else
            buf_appendf(cb, "    movss xmm0, dword ptr [rbp %d]\n", v->offset);
        return;
    }

    emit_global_name(name, gname, sizeof(gname));
    VarType gvt = find_global_var_type(name);
    if (is_masm()) {
        emit_symbol_lea(cb, "rax", gname);
        if (gvt == TYPE_F64)
            buf_append(cb, "    movsd xmm0, qword ptr [rax]\n");
        else
            buf_append(cb, "    movss xmm0, dword ptr [rax]\n");
    } else {
        if (gvt == TYPE_F64)
            buf_appendf(cb, "    movsd xmm0, qword ptr [rip + %s]\n", gname);
        else
            buf_appendf(cb, "    movss xmm0, dword ptr [rip + %s]\n", gname);
    }
}

/* ---- emit float store: XMM0 → variable ---- */
static void emit_store_float(CodeBuf *cb, FuncCtx *fc, const char *name, VarType vt) {
    LocalVar *v = funcctx_find_var(fc, name);
    char gname[128];

    if (v) {
        if (vt == TYPE_F64 || v->var_type == TYPE_F64)
            buf_appendf(cb, "    movsd qword ptr [rbp %d], xmm0\n", v->offset);
        else
            buf_appendf(cb, "    movss dword ptr [rbp %d], xmm0\n", v->offset);
        return;
    }

    emit_global_name(name, gname, sizeof(gname));
    if (is_masm()) {
        emit_symbol_lea(cb, "rax", gname);
        if (vt == TYPE_F64)
            buf_append(cb, "    movsd qword ptr [rax], xmm0\n");
        else
            buf_append(cb, "    movss dword ptr [rax], xmm0\n");
    } else {
        if (vt == TYPE_F64)
            buf_appendf(cb, "    movsd qword ptr [rip + %s], xmm0\n", gname);
        else
            buf_appendf(cb, "    movss dword ptr [rip + %s], xmm0\n", gname);
    }
}

/* ---- load array base address into RDX ---- */
static void emit_array_base(CodeBuf *cb, FuncCtx *fc, const char *name) {
    LocalVar *v = funcctx_find_var(fc, name);
    char gname[128];

    if (v && v->is_string) {
        buf_appendf(cb, "    mov rdx, qword ptr [rbp %d]\n", v->offset);
    } else if (v && v->is_array) {
        if (v->is_param)
            buf_appendf(cb, "    mov rdx, qword ptr [rbp %d]\n", v->offset);
        else
            buf_appendf(cb, "    lea rdx, [rbp %d]\n", v->offset);
    } else if (!v) {
        emit_global_name(name, gname, sizeof(gname));
        if (is_global_string(name)) {
            if (is_masm()) {
                emit_symbol_lea(cb, "rdx", gname);
                buf_append(cb, "    mov rdx, qword ptr [rdx]\n");
            } else {
                buf_appendf(cb, "    mov rdx, qword ptr [rip + %s]\n", gname);
            }
        } else {
            emit_symbol_lea(cb, "rdx", gname);
        }
    } else {
        /* 类型错误：把标量当作数组，退化为它的地址 */
        buf_appendf(cb, "    lea rdx, [rbp %d]\n", v->offset);
    }
}

/* ---- emit store to array element (EAX = value, index on stack) ---- */
static void emit_store_array(CodeBuf *cb, FuncCtx *fc, const char *name, int index_offset) {
    LocalVar *v = funcctx_find_var(fc, name);
    if ((v && v->is_string) || (!v && is_global_string(name)))
        return;  /* String 是不可变切片，不允许 s[i] = ... */

    emit_array_base(cb, fc, name);
    buf_appendf(cb, "    mov ecx, dword ptr [rbp %d]\n", index_offset);
    buf_append(cb, "    mov dword ptr [rdx + rcx*4], eax\n");
}

/* ---- emit load from array element ---- */
static void emit_load_array(CodeBuf *cb, FuncCtx *fc, const char *name, int index_offset) {
    LocalVar *v = funcctx_find_var(fc, name);
    int is_str = (v && v->is_string) || (!v && is_global_string(name));

    emit_array_base(cb, fc, name);
    buf_appendf(cb, "    mov ecx, dword ptr [rbp %d]\n", index_offset);
    if (is_str)
        buf_append(cb, "    movzx eax, byte ptr [rdx + rcx]\n");
    else
        buf_append(cb, "    mov eax, dword ptr [rdx + rcx*4]\n");
}

/* ---- 输出一个 Unicode 码点（UTF-8）----
 * 这是 print 库唯一依赖的底层原语：
 *   Linux/macOS : write(1, utf8_buf, len)
 *   Windows     : _write(1, utf8_buf, len)
 */
static void gen_write_cp(CodeBuf *cb, FuncCtx *fc, ASTNode *arg) {
    int l1 = funcctx_new_label(fc);
    int l2 = funcctx_new_label(fc);
    int l3 = funcctx_new_label(fc);
    int lw = funcctx_new_label(fc);

    gen_expr(cb, fc, arg);   /* EAX = Unicode 码点 */

    if (!is_masm()) {
        buf_append(cb, "    sub rsp, 16\n");
        buf_append(cb, "    mov ecx, eax\n");
        buf_append(cb, "    cmp ecx, 128\n");
        buf_appendf(cb, "    jb matum_L%d\n", l1);
        buf_append(cb, "    cmp ecx, 2048\n");
        buf_appendf(cb, "    jb matum_L%d\n", l2);
        buf_append(cb, "    cmp ecx, 65536\n");
        buf_appendf(cb, "    jb matum_L%d\n", l3);

        /* 4 字节 UTF-8 */
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 18\n");
        buf_append(cb, "    or al, 240\n");
        buf_append(cb, "    mov byte ptr [rsp], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 12\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 1], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 6\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 2], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 3], al\n");
        buf_append(cb, "    mov edx, 4\n");
        buf_appendf(cb, "    jmp matum_L%d\n", lw);

        /* 1 字节 */
        buf_appendf(cb, "matum_L%d:\n", l1);
        buf_append(cb, "    mov byte ptr [rsp], cl\n");
        buf_append(cb, "    mov edx, 1\n");
        buf_appendf(cb, "    jmp matum_L%d\n", lw);

        /* 2 字节 */
        buf_appendf(cb, "matum_L%d:\n", l2);
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 6\n");
        buf_append(cb, "    or al, 192\n");
        buf_append(cb, "    mov byte ptr [rsp], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 1], al\n");
        buf_append(cb, "    mov edx, 2\n");
        buf_appendf(cb, "    jmp matum_L%d\n", lw);

        /* 3 字节 */
        buf_appendf(cb, "matum_L%d:\n", l3);
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 12\n");
        buf_append(cb, "    or al, 224\n");
        buf_append(cb, "    mov byte ptr [rsp], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 6\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 1], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 2], al\n");
        buf_append(cb, "    mov edx, 3\n");

        buf_appendf(cb, "matum_L%d:\n", lw);
        buf_append(cb, "    mov edi, 1\n");
        buf_append(cb, "    mov rsi, rsp\n");
        buf_append(cb, "    call write\n");
        buf_append(cb, "    add rsp, 16\n");
    } else {
        buf_append(cb, "    sub rsp, 48\n");
        buf_append(cb, "    mov ecx, eax\n");
        buf_append(cb, "    cmp ecx, 128\n");
        buf_appendf(cb, "    jb matum_L%d\n", l1);
        buf_append(cb, "    cmp ecx, 2048\n");
        buf_appendf(cb, "    jb matum_L%d\n", l2);
        buf_append(cb, "    cmp ecx, 65536\n");
        buf_appendf(cb, "    jb matum_L%d\n", l3);

        /* 4 字节 UTF-8，缓冲区在 [rsp + 32] */
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 18\n");
        buf_append(cb, "    or al, 240\n");
        buf_append(cb, "    mov byte ptr [rsp + 32], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 12\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 33], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 6\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 34], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 35], al\n");
        buf_append(cb, "    mov r8d, 4\n");
        buf_appendf(cb, "    jmp matum_L%d\n", lw);

        buf_appendf(cb, "matum_L%d:\n", l1);
        buf_append(cb, "    mov byte ptr [rsp + 32], cl\n");
        buf_append(cb, "    mov r8d, 1\n");
        buf_appendf(cb, "    jmp matum_L%d\n", lw);

        buf_appendf(cb, "matum_L%d:\n", l2);
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 6\n");
        buf_append(cb, "    or al, 192\n");
        buf_append(cb, "    mov byte ptr [rsp + 32], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 33], al\n");
        buf_append(cb, "    mov r8d, 2\n");
        buf_appendf(cb, "    jmp matum_L%d\n", lw);

        buf_appendf(cb, "matum_L%d:\n", l3);
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 12\n");
        buf_append(cb, "    or al, 224\n");
        buf_append(cb, "    mov byte ptr [rsp + 32], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    shr eax, 6\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 33], al\n");
        buf_append(cb, "    mov eax, ecx\n");
        buf_append(cb, "    and al, 63\n");
        buf_append(cb, "    or al, 128\n");
        buf_append(cb, "    mov byte ptr [rsp + 34], al\n");
        buf_append(cb, "    mov r8d, 3\n");

        buf_appendf(cb, "matum_L%d:\n", lw);
        buf_append(cb, "    mov ecx, 1\n");
        buf_append(cb, "    lea rdx, [rsp + 32]\n");
        buf_append(cb, "    call _write\n");
        buf_append(cb, "    add rsp, 48\n");
    }
}

/* ---- 从 stdin 读取一个原始字节（0..255），EOF/错误返回 -1 ---- */
static void gen_read_byte(CodeBuf *cb, FuncCtx *fc) {
    int lfail = funcctx_new_label(fc);
    int ldone = funcctx_new_label(fc);

    if (!is_masm()) {
        buf_append(cb, "    sub rsp, 16\n");
        buf_append(cb, "    mov edi, 0\n");
        buf_append(cb, "    mov rsi, rsp\n");
        buf_append(cb, "    mov edx, 1\n");
        buf_append(cb, "    call read\n");
        buf_append(cb, "    cmp eax, 1\n");
        buf_appendf(cb, "    jne matum_L%d\n", lfail);
        buf_append(cb, "    movzx eax, byte ptr [rsp]\n");
        buf_appendf(cb, "    jmp matum_L%d\n", ldone);
        buf_appendf(cb, "matum_L%d:\n", lfail);
        buf_append(cb, "    mov eax, -1\n");
        buf_appendf(cb, "matum_L%d:\n", ldone);
        buf_append(cb, "    add rsp, 16\n");
    } else {
        buf_append(cb, "    sub rsp, 48\n");
        buf_append(cb, "    mov ecx, 0\n");
        buf_append(cb, "    lea rdx, [rsp + 32]\n");
        buf_append(cb, "    mov r8d, 1\n");
        buf_append(cb, "    call _read\n");
        buf_append(cb, "    cmp eax, 1\n");
        buf_appendf(cb, "    jne matum_L%d\n", lfail);
        buf_append(cb, "    movzx eax, byte ptr [rsp + 32]\n");
        buf_appendf(cb, "    jmp matum_L%d\n", ldone);
        buf_appendf(cb, "matum_L%d:\n", lfail);
        buf_append(cb, "    mov eax, -1\n");
        buf_appendf(cb, "matum_L%d:\n", ldone);
        buf_append(cb, "    add rsp, 48\n");
    }
}

/* String 切片长度：参数求值后 len 在 RDX */
static void gen_str_len(CodeBuf *cb, FuncCtx *fc, ASTNode *arg) {
    gen_expr(cb, fc, arg);
    buf_append(cb, "    mov eax, edx\n");
}

/* String 切片：返回 {ptr + start, end - start}，零拷贝 */
static void gen_str_slice(CodeBuf *cb, FuncCtx *fc,
                          ASTNode *sarg, ASTNode *aarg, ASTNode *barg) {
    int serial = g_call_tmp_serial++;
    char nm[64];

    snprintf(nm, sizeof(nm), "__slice_%d_p", serial);
    int off_p = funcctx_add_local(fc, nm);
    snprintf(nm, sizeof(nm), "__slice_%d_l", serial);
    int off_l = funcctx_add_local(fc, nm);
    snprintf(nm, sizeof(nm), "__slice_%d_a", serial);
    int off_a = funcctx_add_local(fc, nm);
    snprintf(nm, sizeof(nm), "__slice_%d_b", serial);
    int off_b = funcctx_add_local(fc, nm);

    gen_expr(cb, fc, sarg);
    buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", off_p);
    buf_appendf(cb, "    mov qword ptr [rbp %d], rdx\n", off_l);
    gen_expr(cb, fc, aarg);
    buf_appendf(cb, "    mov dword ptr [rbp %d], eax\n", off_a);
    gen_expr(cb, fc, barg);
    buf_appendf(cb, "    mov dword ptr [rbp %d], eax\n", off_b);

    buf_appendf(cb, "    mov ecx, dword ptr [rbp %d]\n", off_a);
    buf_appendf(cb, "    mov r8d, dword ptr [rbp %d]\n", off_b);
    buf_append(cb, "    sub r8d, ecx\n");
    buf_append(cb, "    mov rdx, r8\n");
    buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", off_p);
    buf_append(cb, "    add rax, rcx\n");
}

/* 写一个原始字节（不进行 UTF-8 编码） */
static void gen_write_byte(CodeBuf *cb, FuncCtx *fc, ASTNode *arg) {
    gen_expr(cb, fc, arg);   /* EAX = byte */

    if (!is_masm()) {
        buf_append(cb, "    sub rsp, 16\n");
        buf_append(cb, "    mov byte ptr [rsp], al\n");
        buf_append(cb, "    mov edi, 1\n");
        buf_append(cb, "    mov rsi, rsp\n");
        buf_append(cb, "    mov edx, 1\n");
        buf_append(cb, "    call write\n");
        buf_append(cb, "    add rsp, 16\n");
    } else {
        buf_append(cb, "    sub rsp, 48\n");
        buf_append(cb, "    mov byte ptr [rsp + 32], al\n");
        buf_append(cb, "    mov ecx, 1\n");
        buf_append(cb, "    lea rdx, [rsp + 32]\n");
        buf_append(cb, "    mov r8d, 1\n");
        buf_append(cb, "    call _write\n");
        buf_append(cb, "    add rsp, 48\n");
    }
}

/* __file_open(path_ptr, access, creation) → CreateFileA(path, access, share=3, NULL, creation, FILE_ATTRIBUTE_NORMAL, NULL) → HANDLE in RAX */
static void gen_file_open(CodeBuf *cb, FuncCtx *fc, ASTNode *path_arg, ASTNode *access_arg, ASTNode *creation_arg) {
    buf_append(cb, "    sub rsp, 64\n");
    gen_expr(cb, fc, creation_arg);
    buf_append(cb, "    mov dword ptr [rsp + 32], eax\n");
    gen_expr(cb, fc, access_arg);
    buf_append(cb, "    mov [rsp + 48], eax\n");
    gen_expr(cb, fc, path_arg);
    buf_append(cb, "    mov rcx, rax\n");
    buf_append(cb, "    mov edx, dword ptr [rsp + 48]\n");
    buf_append(cb, "    mov r8d, 3\n");
    buf_append(cb, "    xor r9d, r9d\n");
    buf_append(cb, "    mov dword ptr [rsp + 40], 128\n");
    buf_append(cb, "    mov qword ptr [rsp + 48], 0\n");
    if (is_masm())
        buf_append(cb, "    call CreateFileA\n");
    else
        buf_append(cb, "    call CreateFileA\n");
    buf_append(cb, "    add rsp, 64\n");
}

/* __file_close(handle) → CloseHandle(handle) → success(1)/fail(0) in EAX */
static void gen_file_close(CodeBuf *cb, FuncCtx *fc, ASTNode *fd_arg) {
    gen_expr(cb, fc, fd_arg);
    buf_append(cb, "    mov rcx, rax\n");
    buf_append(cb, "    sub rsp, 32\n");
    if (is_masm())
        buf_append(cb, "    call CloseHandle\n");
    else
        buf_append(cb, "    call CloseHandle\n");
    buf_append(cb, "    add rsp, 32\n");
}

/* __file_read(handle, buf_ptr, count) → ReadFile(handle, buf, count, &nread, 0) → nread in EAX */
static void gen_file_read(CodeBuf *cb, FuncCtx *fc, ASTNode *fd_arg, ASTNode *buf_arg, ASTNode *count_arg) {
    buf_append(cb, "    sub rsp, 64\n");
    gen_expr(cb, fc, count_arg);
    buf_append(cb, "    mov [rsp + 56], rax\n");
    gen_expr(cb, fc, buf_arg);
    buf_append(cb, "    mov [rsp + 48], rax\n");
    gen_expr(cb, fc, fd_arg);
    buf_append(cb, "    mov rcx, rax\n");
    buf_append(cb, "    mov rdx, [rsp + 48]\n");
    buf_append(cb, "    mov r8, [rsp + 56]\n");
    buf_append(cb, "    lea r9, [rsp + 40]\n");
    buf_append(cb, "    mov qword ptr [rsp + 32], 0\n");
    if (is_masm())
        buf_append(cb, "    call ReadFile\n");
    else
        buf_append(cb, "    call ReadFile\n");
    buf_append(cb, "    mov eax, dword ptr [rsp + 40]\n");
    buf_append(cb, "    add rsp, 64\n");
}

/* __file_write(handle, buf_ptr, count) → WriteFile(handle, buf, count, &nwritten, 0) → nwritten in EAX */
static void gen_file_write(CodeBuf *cb, FuncCtx *fc, ASTNode *fd_arg, ASTNode *buf_arg, ASTNode *count_arg) {
    buf_append(cb, "    sub rsp, 64\n");
    gen_expr(cb, fc, count_arg);
    buf_append(cb, "    mov [rsp + 56], rax\n");
    gen_expr(cb, fc, buf_arg);
    buf_append(cb, "    mov [rsp + 48], rax\n");
    gen_expr(cb, fc, fd_arg);
    buf_append(cb, "    mov rcx, rax\n");
    buf_append(cb, "    mov rdx, [rsp + 48]\n");
    buf_append(cb, "    mov r8, [rsp + 56]\n");
    buf_append(cb, "    lea r9, [rsp + 40]\n");
    buf_append(cb, "    mov qword ptr [rsp + 32], 0\n");
    if (is_masm())
        buf_append(cb, "    call WriteFile\n");
    else
        buf_append(cb, "    call WriteFile\n");
    buf_append(cb, "    mov eax, dword ptr [rsp + 40]\n");
    buf_append(cb, "    add rsp, 64\n");
}

/* ---- expression codegen (result in EAX) ---- */
static void gen_expr(CodeBuf *cb, FuncCtx *fc, ASTNode *node) {
    if (!node) return;

    switch (node->type) {
        case AST_NUMBER:
            buf_appendf(cb, "    mov eax, %s\n", node->value);
            break;

        case AST_FLOAT: {
            VarType ft = expr_type(fc, node);
            int is_f64 = (ft == TYPE_F64);
            const char *label = floatlit_add(node->value, is_f64);
            if (is_masm()) {
                if (is_f64) {
                    buf_appendf(cb, "    movsd xmm0, qword ptr [%s]\n", label);
                } else {
                    buf_appendf(cb, "    movss xmm0, dword ptr [%s]\n", label);
                }
            } else {
                if (is_f64) {
                    buf_appendf(cb, "    movsd xmm0, qword ptr [rip + %s]\n", label);
                } else {
                    buf_appendf(cb, "    movss xmm0, dword ptr [rip + %s]\n", label);
                }
            }
            break;
        }

        case AST_STRING: {
            const char *label = strlit_add(node->value);
            emit_symbol_lea(cb, "rax", label);
            buf_appendf(cb, "    mov edx, %d\n", (int)strlen(node->value));
            break;
        }

        case AST_IDENT: {
            if (expr_is_float(fc, node)) {
                emit_load_float(cb, fc, node->value);
            } else {
                emit_load_ident(cb, fc, node->value);
            }
            break;
        }

        case AST_ARRAY_ACCESS: {
            char nm[64];
            snprintf(nm, sizeof(nm), "__arr_idx_%d", g_arr_tmp_serial++);
            int idx_off = funcctx_add_local(fc, nm);
            gen_expr(cb, fc, node->array_access_index);
            emit_store_local(cb, fc, nm);
            emit_load_array(cb, fc, node->array_access_name, idx_off);
            break;
        }

        case AST_BINARY: {
            const char *op = node->binary_op;
            int is_fp = expr_is_float(fc, node);
            VarType ft = expr_type(fc, node);
            int is_f64 = (ft == TYPE_F64);

            if (strcmp(op, "&&") == 0) {
                int end_label = funcctx_new_label(fc);
                int false_label = funcctx_new_label(fc);
                gen_expr(cb, fc, node->left);
                if (expr_is_float(fc, node->left)) {
                    if (expr_is_f64(fc, node->left))
                        buf_append(cb, "    ucomisd xmm0, xmm0\n");
                    else
                        buf_append(cb, "    ucomiss xmm0, xmm0\n");
                    buf_appendf(cb, "    jp matum_L%d\n", false_label);
                    if (expr_is_f64(fc, node->left))
                        buf_append(cb, "    pxor xmm1, xmm1\n    ucomisd xmm1, xmm0\n");
                    else
                        buf_append(cb, "    pxor xmm1, xmm1\n    ucomiss xmm1, xmm0\n");
                    buf_appendf(cb, "    je matum_L%d\n", false_label);
                } else {
                    buf_appendf(cb, "    test eax, eax\n");
                    buf_appendf(cb, "    je matum_L%d\n", false_label);
                }
                gen_expr(cb, fc, node->right);
                if (expr_is_float(fc, node->right)) {
                    if (expr_is_f64(fc, node->right))
                        buf_append(cb, "    ucomisd xmm0, xmm0\n");
                    else
                        buf_append(cb, "    ucomiss xmm0, xmm0\n");
                    buf_appendf(cb, "    jp matum_L%d\n", false_label);
                    if (expr_is_f64(fc, node->right))
                        buf_append(cb, "    pxor xmm1, xmm1\n    ucomisd xmm1, xmm0\n");
                    else
                        buf_append(cb, "    pxor xmm1, xmm1\n    ucomiss xmm1, xmm0\n");
                    buf_appendf(cb, "    je matum_L%d\n", false_label);
                } else {
                    buf_appendf(cb, "    test eax, eax\n");
                    buf_appendf(cb, "    je matum_L%d\n", false_label);
                }
                buf_append(cb, "    mov eax, 1\n");
                buf_appendf(cb, "    jmp matum_L%d\n", end_label);
                buf_appendf(cb, "matum_L%d:\n", false_label);
                buf_append(cb, "    mov eax, 0\n");
                buf_appendf(cb, "matum_L%d:\n", end_label);
                break;
            }

            if (strcmp(op, "||") == 0) {
                int end_label = funcctx_new_label(fc);
                int true_label = funcctx_new_label(fc);
                gen_expr(cb, fc, node->left);
                if (expr_is_float(fc, node->left)) {
                    if (expr_is_f64(fc, node->left)) {
                        buf_append(cb, "    pxor xmm1, xmm1\n    ucomisd xmm0, xmm1\n");
                    } else {
                        buf_append(cb, "    pxor xmm1, xmm1\n    ucomiss xmm0, xmm1\n");
                    }
                    buf_appendf(cb, "    jne matum_L%d\n", true_label);
                } else {
                    buf_appendf(cb, "    test eax, eax\n");
                    buf_appendf(cb, "    jne matum_L%d\n", true_label);
                }
                gen_expr(cb, fc, node->right);
                if (expr_is_float(fc, node->right)) {
                    if (expr_is_f64(fc, node->right)) {
                        buf_append(cb, "    pxor xmm1, xmm1\n    ucomisd xmm0, xmm1\n");
                    } else {
                        buf_append(cb, "    pxor xmm1, xmm1\n    ucomiss xmm0, xmm1\n");
                    }
                    buf_appendf(cb, "    jne matum_L%d\n", true_label);
                } else {
                    buf_appendf(cb, "    test eax, eax\n");
                    buf_appendf(cb, "    jne matum_L%d\n", true_label);
                }
                buf_append(cb, "    mov eax, 0\n");
                buf_appendf(cb, "    jmp matum_L%d\n", end_label);
                buf_appendf(cb, "matum_L%d:\n", true_label);
                buf_append(cb, "    mov eax, 1\n");
                buf_appendf(cb, "matum_L%d:\n", end_label);
                break;
            }

            if (is_fp) {
                int left_is_float = expr_is_float(fc, node->left);
                int right_is_float = expr_is_float(fc, node->right);
                int left_is_f64 = expr_is_f64(fc, node->left);
                int right_is_f64 = expr_is_f64(fc, node->right);

                int serial = g_call_tmp_serial++;
                char nm[64];
                snprintf(nm, sizeof(nm), "__fbin_%d", serial);
                int tmp_off = funcctx_add_local_typed(fc, nm, is_f64 ? TYPE_F64 : TYPE_F32);

                gen_expr(cb, fc, node->left);
                if (left_is_float) {
                    if (is_f64 && !left_is_f64)
                        buf_append(cb, "    cvtss2sd xmm0, xmm0\n");
                    else if (!is_f64 && left_is_f64)
                        buf_append(cb, "    cvtsd2ss xmm0, xmm0\n");
                    if (is_f64)
                        buf_appendf(cb, "    movsd qword ptr [rbp %d], xmm0\n", tmp_off);
                    else
                        buf_appendf(cb, "    movss dword ptr [rbp %d], xmm0\n", tmp_off);
                } else {
                    if (is_f64)
                        buf_append(cb, "    cvtsi2sd xmm0, eax\n");
                    else
                        buf_append(cb, "    cvtsi2ss xmm0, eax\n");
                    if (is_f64)
                        buf_appendf(cb, "    movsd qword ptr [rbp %d], xmm0\n", tmp_off);
                    else
                        buf_appendf(cb, "    movss dword ptr [rbp %d], xmm0\n", tmp_off);
                }

                gen_expr(cb, fc, node->right);
                if (right_is_float) {
                    if (is_f64 && !right_is_f64)
                        buf_append(cb, "    cvtss2sd xmm0, xmm0\n");
                    else if (!is_f64 && right_is_f64)
                        buf_append(cb, "    cvtsd2ss xmm0, xmm0\n");
                } else {
                    if (is_f64)
                        buf_append(cb, "    cvtsi2sd xmm0, eax\n");
                    else
                        buf_append(cb, "    cvtsi2ss xmm0, eax\n");
                }

                if (is_f64)
                    buf_appendf(cb, "    movsd xmm1, qword ptr [rbp %d]\n", tmp_off);
                else
                    buf_appendf(cb, "    movss xmm1, dword ptr [rbp %d]\n", tmp_off);

                if (strcmp(op, "+") == 0) {
                    if (is_f64) buf_append(cb, "    addsd xmm1, xmm0\n");
                    else        buf_append(cb, "    addss xmm1, xmm0\n");
                } else if (strcmp(op, "-") == 0) {
                    if (is_f64) buf_append(cb, "    subsd xmm1, xmm0\n");
                    else        buf_append(cb, "    subss xmm1, xmm0\n");
                } else if (strcmp(op, "*") == 0) {
                    if (is_f64) buf_append(cb, "    mulsd xmm1, xmm0\n");
                    else        buf_append(cb, "    mulss xmm1, xmm0\n");
                } else if (strcmp(op, "/") == 0) {
                    if (is_f64) buf_append(cb, "    divsd xmm1, xmm0\n");
                    else        buf_append(cb, "    divss xmm1, xmm0\n");
                } else if (strcmp(op, "%") == 0) {
                    if (is_f64) {
                        buf_append(cb, "    divsd xmm1, xmm0\n");
                        buf_append(cb, "    roundsd xmm1, xmm1, 11\n");
                        buf_append(cb, "    mulsd xmm1, xmm0\n");
                        buf_appendf(cb, "    movsd xmm0, qword ptr [rbp %d]\n", tmp_off);
                        buf_append(cb, "    subsd xmm0, xmm1\n");
                        break;
                    } else {
                        buf_append(cb, "    divss xmm1, xmm0\n");
                        buf_append(cb, "    roundss xmm1, xmm1, 11\n");
                        buf_append(cb, "    mulss xmm1, xmm0\n");
                        buf_appendf(cb, "    movss xmm0, dword ptr [rbp %d]\n", tmp_off);
                        buf_append(cb, "    subss xmm0, xmm1\n");
                        break;
                    }
                } else if (strcmp(op, "==") == 0) {
                    if (is_f64) buf_append(cb, "    ucomisd xmm1, xmm0\n");
                    else        buf_append(cb, "    ucomiss xmm1, xmm0\n");
                    buf_append(cb, "    sete al\n");
                    buf_append(cb, "    movzx eax, al\n");
                    break;
                } else if (strcmp(op, "!=") == 0) {
                    if (is_f64) buf_append(cb, "    ucomisd xmm1, xmm0\n");
                    else        buf_append(cb, "    ucomiss xmm1, xmm0\n");
                    buf_append(cb, "    setne al\n");
                    buf_append(cb, "    movzx eax, al\n");
                    break;
                } else if (strcmp(op, "<") == 0) {
                    if (is_f64) buf_append(cb, "    ucomisd xmm0, xmm1\n");
                    else        buf_append(cb, "    ucomiss xmm0, xmm1\n");
                    buf_append(cb, "    seta al\n");
                    buf_append(cb, "    movzx eax, al\n");
                    break;
                } else if (strcmp(op, "<=") == 0) {
                    if (is_f64) buf_append(cb, "    ucomisd xmm0, xmm1\n");
                    else        buf_append(cb, "    ucomiss xmm0, xmm1\n");
                    buf_append(cb, "    setae al\n");
                    buf_append(cb, "    movzx eax, al\n");
                    break;
                } else if (strcmp(op, ">") == 0) {
                    if (is_f64) buf_append(cb, "    ucomisd xmm1, xmm0\n");
                    else        buf_append(cb, "    ucomiss xmm1, xmm0\n");
                    buf_append(cb, "    seta al\n");
                    buf_append(cb, "    movzx eax, al\n");
                    break;
                } else if (strcmp(op, ">=") == 0) {
                    if (is_f64) buf_append(cb, "    ucomisd xmm1, xmm0\n");
                    else        buf_append(cb, "    ucomiss xmm1, xmm0\n");
                    buf_append(cb, "    setae al\n");
                    buf_append(cb, "    movzx eax, al\n");
                    break;
                }

                buf_append(cb, "    movaps xmm0, xmm1\n");
                break;
            }

            /* normal integer binary op: left → push, right → eax, pop → ecx, op */
            gen_expr(cb, fc, node->left);
            buf_append(cb, "    push rax\n");
            gen_expr(cb, fc, node->right);
            buf_append(cb, "    pop rcx\n");

            if (strcmp(op, "+") == 0) {
                buf_append(cb, "    add eax, ecx\n");
            } else if (strcmp(op, "-") == 0) {
                buf_append(cb, "    xchg eax, ecx\n");
                buf_append(cb, "    sub eax, ecx\n");
            } else if (strcmp(op, "*") == 0) {
                buf_append(cb, "    imul eax, ecx\n");
            } else if (strcmp(op, "/") == 0) {
                buf_append(cb, "    xchg eax, ecx\n");
                buf_append(cb, "    cdq\n");
                buf_append(cb, "    idiv ecx\n");
            } else if (strcmp(op, "%") == 0) {
                buf_append(cb, "    xchg eax, ecx\n");
                buf_append(cb, "    cdq\n");
                buf_append(cb, "    idiv ecx\n");
                buf_append(cb, "    mov eax, edx\n");
            } else if (strcmp(op, "==") == 0) {
                buf_append(cb, "    cmp ecx, eax\n");
                buf_append(cb, "    sete al\n");
                buf_append(cb, "    movzx eax, al\n");
            } else if (strcmp(op, "!=") == 0) {
                buf_append(cb, "    cmp ecx, eax\n");
                buf_append(cb, "    setne al\n");
                buf_append(cb, "    movzx eax, al\n");
            } else if (strcmp(op, "<") == 0) {
                buf_append(cb, "    cmp ecx, eax\n");
                buf_append(cb, "    setl al\n");
                buf_append(cb, "    movzx eax, al\n");
            } else if (strcmp(op, "<=") == 0) {
                buf_append(cb, "    cmp ecx, eax\n");
                buf_append(cb, "    setle al\n");
                buf_append(cb, "    movzx eax, al\n");
            } else if (strcmp(op, ">") == 0) {
                buf_append(cb, "    cmp ecx, eax\n");
                buf_append(cb, "    setg al\n");
                buf_append(cb, "    movzx eax, al\n");
            } else if (strcmp(op, ">=") == 0) {
                buf_append(cb, "    cmp ecx, eax\n");
                buf_append(cb, "    setge al\n");
                buf_append(cb, "    movzx eax, al\n");
            }
            break;
        }

        case AST_UNARY: {
            int is_fp = expr_is_float(fc, node->unary_expr);
            gen_expr(cb, fc, node->unary_expr);
            if (strcmp(node->unary_op, "-") == 0) {
                if (is_fp) {
                    int is_f64 = expr_is_f64(fc, node->unary_expr);
                    if (is_f64) {
                        buf_append(cb, "    pxor xmm1, xmm1\n");
                        buf_append(cb, "    subsd xmm1, xmm0\n");
                        buf_append(cb, "    movaps xmm0, xmm1\n");
                    } else {
                        buf_append(cb, "    pxor xmm1, xmm1\n");
                        buf_append(cb, "    subss xmm1, xmm0\n");
                        buf_append(cb, "    movaps xmm0, xmm1\n");
                    }
                } else {
                    buf_append(cb, "    neg eax\n");
                }
            } else if (strcmp(node->unary_op, "!") == 0) {
                if (is_fp) {
                    int is_f64 = expr_is_f64(fc, node->unary_expr);
                    if (is_f64)
                        buf_append(cb, "    pxor xmm1, xmm1\n    ucomisd xmm1, xmm0\n");
                    else
                        buf_append(cb, "    pxor xmm1, xmm1\n    ucomiss xmm1, xmm0\n");
                    buf_append(cb, "    sete al\n");
                    buf_append(cb, "    movzx eax, al\n");
                } else {
                    buf_append(cb, "    test eax, eax\n");
                    buf_append(cb, "    sete al\n");
                    buf_append(cb, "    movzx eax, al\n");
                }
            }
            break;
        }

        case AST_FUNC_CALL: {
            if (strcmp(node->call_name, "__write_cp") == 0 && node->arg_count == 1) {
                gen_write_cp(cb, fc, node->args[0]);
                break;
            }
            if (strcmp(node->call_name, "__read_byte") == 0 && node->arg_count == 0) {
                gen_read_byte(cb, fc);
                break;
            }
            if (strcmp(node->call_name, "__str_len") == 0 && node->arg_count == 1) {
                gen_str_len(cb, fc, node->args[0]);
                break;
            }
            if (strcmp(node->call_name, "__write_byte") == 0 && node->arg_count == 1) {
                gen_write_byte(cb, fc, node->args[0]);
                break;
            }
            if (strcmp(node->call_name, "__str_slice") == 0 && node->arg_count == 3) {
                gen_str_slice(cb, fc, node->args[0], node->args[1], node->args[2]);
                break;
            }
            if (strcmp(node->call_name, "__file_open") == 0 && node->arg_count == 3) {
                gen_file_open(cb, fc, node->args[0], node->args[1], node->args[2]);
                break;
            }
            if (strcmp(node->call_name, "__file_close") == 0 && node->arg_count == 1) {
                gen_file_close(cb, fc, node->args[0]);
                break;
            }
            if (strcmp(node->call_name, "__file_read") == 0 && node->arg_count == 3) {
                gen_file_read(cb, fc, node->args[0], node->args[1], node->args[2]);
                break;
            }
            if (strcmp(node->call_name, "__file_write") == 0 && node->arg_count == 3) {
                gen_file_write(cb, fc, node->args[0], node->args[1], node->args[2]);
                break;
            }

            int nargs = node->arg_count;
            int slot_offsets[32];
            int is_float_arg[32];
            VarType arg_types[32];
            int slot_count = 0;

            for (int i = 0; i < nargs; i++) {
                int is_str = expr_is_string(fc, node->args[i]);
                int is_flt = expr_is_float(fc, node->args[i]);
                VarType at = expr_type(fc, node->args[i]);
                int serial = g_call_tmp_serial++;
                char nm[64];

                if (is_str) {
                    snprintf(nm, sizeof(nm), "__carg_%d_%d_p", serial, i);
                    int off_p = funcctx_add_local(fc, nm);
                    snprintf(nm, sizeof(nm), "__carg_%d_%d_l", serial, i);
                    int off_l = funcctx_add_local(fc, nm);

                    gen_expr(cb, fc, node->args[i]);
                    buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", off_p);
                    buf_appendf(cb, "    mov qword ptr [rbp %d], rdx\n", off_l);

                    slot_offsets[slot_count] = off_p;
                    is_float_arg[slot_count] = 0;
                    arg_types[slot_count] = TYPE_STRING;
                    slot_count++;
                    slot_offsets[slot_count] = off_l;
                    is_float_arg[slot_count] = 0;
                    arg_types[slot_count] = TYPE_I64;
                    slot_count++;
                } else if (is_flt) {
                    int is_f64 = (at == TYPE_F64);
                    snprintf(nm, sizeof(nm), "__carg_%d_%d", serial, i);
                    int off = funcctx_add_local_typed(fc, nm, at);

                    gen_expr(cb, fc, node->args[i]);
                    if (is_f64)
                        buf_appendf(cb, "    movsd qword ptr [rbp %d], xmm0\n", off);
                    else
                        buf_appendf(cb, "    movss dword ptr [rbp %d], xmm0\n", off);

                    slot_offsets[slot_count] = off;
                    is_float_arg[slot_count] = 1;
                    arg_types[slot_count] = at;
                    slot_count++;
                } else {
                    snprintf(nm, sizeof(nm), "__carg_%d_%d", serial, i);
                    int off = funcctx_add_local(fc, nm);

                    gen_expr(cb, fc, node->args[i]);
                    buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", off);

                    slot_offsets[slot_count] = off;
                    is_float_arg[slot_count] = 0;
                    arg_types[slot_count] = at;
                    slot_count++;
                }
            }

            const char *gp_regs[] = {"rcx", "rdx", "r8", "r9"};
            const char *xmm_regs[] = {"xmm0", "xmm1", "xmm2", "xmm3"};
            int gp_idx = 0;
            int xmm_idx = 0;

            for (int s = 0; s < slot_count; s++) {
                if (is_float_arg[s]) {
                    if (xmm_idx < 4) {
                        if (arg_types[s] == TYPE_F64)
                            buf_appendf(cb, "    movsd %s, qword ptr [rbp %d]\n",
                                        xmm_regs[xmm_idx], slot_offsets[s]);
                        else
                            buf_appendf(cb, "    movss %s, dword ptr [rbp %d]\n",
                                        xmm_regs[xmm_idx], slot_offsets[s]);
                        xmm_idx++;
                    }
                } else {
                    if (gp_idx < 4) {
                        buf_appendf(cb, "    mov %s, qword ptr [rbp %d]\n",
                                    gp_regs[gp_idx], slot_offsets[s]);
                        gp_idx++;
                    }
                }
            }

            buf_append(cb, "    sub rsp, 32\n");
            {
                char cname[128];
                emit_func_name(node->call_name, cname, sizeof(cname));
                buf_appendf(cb, "    call %s\n", cname);
            }
            buf_append(cb, "    add rsp, 32\n");
            break;
        }

        default:
            buf_append(cb, "    mov eax, 0\n");
            break;
    }
}

/* ---- statement codegen ---- */
static void gen_node(CodeBuf *cb, FuncCtx *fc, ASTNode *node) {
    if (!node) return;

    switch (node->type) {
        case AST_PROGRAM:
            if (is_masm()) {
                for (int i = 0; i < g_extern_count; i++) {
                    if (!is_user_func(g_externs[i]) && !is_intrinsic(g_externs[i]))
                        buf_appendf(cb, "EXTERN %s:PROC\n", g_externs[i]);
                }
                buf_append(cb, "PUBLIC main\n");
                buf_append(cb, "    .code\n\n");
            } else {
                buf_append(cb, "    .text\n");
                buf_append(cb, "    .globl main\n");
                buf_append(cb, "\n");
            }
            for (int i = 0; i < node->stmt_count; i++) {
                ASTNode *stmt = node->stmts[i];
                /* 全局变量/数组在文件末尾用 .bss/.data 生成，不在这里生成代码 */
                if (stmt->type == AST_VAR_DECL || stmt->type == AST_ARRAY_DECL)
                    continue;
                gen_node(cb, fc, stmt);
            }
            break;

        case AST_EXTERN_DECL:
            /* nothing to emit at top level; extern symbols are handled at link time */
            break;

        case AST_FUNC_DEF: {
            /* reset function context */
            FuncCtx fnctx;
            funcctx_init(&fnctx);

            /* allocate params as local variables */
            int param_offsets[16];
            int param_slots[16];
            int slot = 0;

            for (int i = 0; i < node->param_count; i++) {
                int off = funcctx_add_local_typed(&fnctx, node->params[i]->value, node->param_types[i]);
                int is_str = node->param_types[i] == TYPE_STRING;
                param_offsets[i] = off;
                param_slots[i] = slot;

                LocalVar *v = funcctx_find_var(&fnctx, node->params[i]->value);
                if (v && node->is_array_param && node->is_array_param[i]) {
                    v->is_array = 1;
                    v->is_param = 1;
                }
                slot += is_str ? 2 : 1;
            }

            /* function label */
            char fname[128];
            emit_func_name(node->func_name, fname, sizeof(fname));
            if (is_masm())
                buf_appendf(cb, "%s PROC\n", fname);
            else
                buf_appendf(cb, "%s:\n", fname);

            /* prologue head */
            buf_append(cb, "    push rbp\n");
            buf_append(cb, "    mov rbp, rsp\n");

            /* 先在临时缓冲区生成函数体，之后就能知道需要多大的栈帧 */
            CodeBuf body;
            buf_init(&body);

            /* save parameters from registers to stack slots */
            const char *param_regs32_masm[] = {"ecx", "edx", "r8d", "r9d"};
            const char *param_regs64_masm[] = {"rcx", "rdx", "r8", "r9"};
            const char *param_regs32_sysv[] = {"edi", "esi", "edx", "ecx", "r8d", "r9d"};
            const char *param_regs64_sysv[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
            const char **param_regs32 = is_masm() ? param_regs32_masm : param_regs32_sysv;
            const char **param_regs64 = is_masm() ? param_regs64_masm : param_regs64_sysv;
            const char *param_xmm[] = {"xmm0", "xmm1", "xmm2", "xmm3"};
            int max_param_slots = is_masm() ? 4 : 6;

            int gp_slot = 0;
            int xmm_slot = 0;

            for (int i = 0; i < node->param_count; i++) {
                int is_arr = node->is_array_param && node->is_array_param[i];
                int is_str = node->param_types[i] == TYPE_STRING;
                int is_flt = is_float_type(node->param_types[i]);

                if (is_flt) {
                    if (xmm_slot < 4) {
                        if (node->param_types[i] == TYPE_F64)
                            buf_appendf(&body, "    movsd qword ptr [rbp %d], %s\n",
                                        param_offsets[i], param_xmm[xmm_slot]);
                        else
                            buf_appendf(&body, "    movss dword ptr [rbp %d], %s\n",
                                        param_offsets[i], param_xmm[xmm_slot]);
                        xmm_slot++;
                    }
                    continue;
                }

                int s = gp_slot;
                if (s >= max_param_slots)
                    continue;

                if (is_str) {
                    LocalVar *v = funcctx_find_var(&fnctx, node->params[i]->value);
                    buf_appendf(&body, "    mov qword ptr [rbp %d], %s\n",
                                param_offsets[i], param_regs64[s]);
                    if (s + 1 < max_param_slots && v)
                        buf_appendf(&body, "    mov qword ptr [rbp %d], %s\n",
                                    v->len_offset, param_regs64[s + 1]);
                    gp_slot += 2;
                } else if (is_arr) {
                    buf_appendf(&body, "    mov qword ptr [rbp %d], %s\n",
                                param_offsets[i], param_regs64[s]);
                    gp_slot++;
                } else if (is_64bit_type(node->param_types[i])) {
                    buf_appendf(&body, "    mov qword ptr [rbp %d], %s\n",
                                param_offsets[i], param_regs64[s]);
                    gp_slot++;
                } else {
                    buf_appendf(&body, "    mov dword ptr [rbp %d], %s\n",
                                param_offsets[i], param_regs32[s]);
                    gp_slot++;
                }
            }

            g_fc = &fnctx;

            /* function body */
            gen_node(&body, &fnctx, node->func_body);

            /* 现在所有局部变量/数组/临时槽都已登记，按实际用量分配栈帧 */
            int frame_size = (fnctx.stack_size + 15) & ~15;
            if (frame_size < 16) frame_size = 16;
            buf_appendf(cb, "    sub rsp, %d\n", frame_size);
            buf_append(cb, body.buf);
            free(body.buf);

            /* epilogue (only if function doesn't end with return) */
            if (strcmp(node->func_name, "main") == 0) {
                buf_append(cb, "    xor eax, eax\n");
                buf_append(cb, "    mov rsp, rbp\n");
                buf_append(cb, "    pop rbp\n");
                buf_append(cb, "    ret\n");
            } else if (node->func_ret_type == TYPE_VOID) {
                buf_append(cb, "    mov rsp, rbp\n");
                buf_append(cb, "    pop rbp\n");
                buf_append(cb, "    ret\n");
            }

            if (is_masm())
                buf_appendf(cb, "%s ENDP\n\n", fname);
            else
                buf_append(cb, "\n");
            g_fc = fc;
            funcctx_free(&fnctx);
            break;
        }

        case AST_BLOCK:
            for (int i = 0; i < node->stmt_count; i++) {
                gen_node(cb, fc, node->stmts[i]);
            }
            break;

        case AST_VAR_DECL: {
            int off = funcctx_add_local_typed(fc, node->var_name, node->var_type);

            LocalVar *v = funcctx_find_var(fc, node->var_name);

            if (node->var_init) {
                if (is_float_type(node->var_type)) {
                    gen_expr(cb, fc, node->var_init);
                    if (node->var_init->type == AST_NUMBER) {
                        if (node->var_type == TYPE_F64)
                            buf_append(cb, "    cvtsi2sd xmm0, eax\n");
                        else
                            buf_append(cb, "    cvtsi2ss xmm0, eax\n");
                    }
                    if (node->var_init->type != AST_NUMBER && node->var_init->type != AST_FLOAT) {
                        VarType init_type = expr_type(fc, node->var_init);
                        if (init_type == TYPE_F64 && node->var_type == TYPE_F32)
                            buf_append(cb, "    cvtsd2ss xmm0, xmm0\n");
                        else if (init_type == TYPE_F32 && node->var_type == TYPE_F64)
                            buf_append(cb, "    cvtss2sd xmm0, xmm0\n");
                    }
                    emit_store_float(cb, fc, node->var_name, node->var_type);
                } else {
                    gen_expr(cb, fc, node->var_init);
                    emit_store_local(cb, fc, node->var_name);
                }
            } else if (v && v->is_string) {
                buf_appendf(cb, "    mov qword ptr [rbp %d], 0\n", off);
                buf_appendf(cb, "    mov qword ptr [rbp %d], 0\n", v->len_offset);
            } else if (is_float_type(node->var_type)) {
                if (node->var_type == TYPE_F64) {
                    buf_append(cb, "    pxor xmm0, xmm0\n");
                    buf_appendf(cb, "    movsd qword ptr [rbp %d], xmm0\n", off);
                } else {
                    buf_append(cb, "    pxor xmm0, xmm0\n");
                    buf_appendf(cb, "    movss dword ptr [rbp %d], xmm0\n", off);
                }
            }
            break;
        }

        case AST_ARRAY_DECL:
            /* 栈上分配数组空间（每个元素按 4 字节处理） */
            funcctx_add_array(fc, node->array_name, node->array_size);
            break;

        case AST_ASSIGN: {
            LocalVar *av = funcctx_find_var(fc, node->assign_name);
            int target_is_float = (av && is_float_type(av->var_type)) ||
                                  (!av && is_float_type(find_global_var_type(node->assign_name)));
            if (target_is_float) {
                gen_expr(cb, fc, node->assign_expr);
                VarType vt = av ? av->var_type : find_global_var_type(node->assign_name);
                if (node->assign_expr->type == AST_NUMBER) {
                    if (vt == TYPE_F64)
                        buf_append(cb, "    cvtsi2sd xmm0, eax\n");
                    else
                        buf_append(cb, "    cvtsi2ss xmm0, eax\n");
                }
                if (node->assign_expr->type != AST_NUMBER && node->assign_expr->type != AST_FLOAT) {
                    VarType expr_t = expr_type(fc, node->assign_expr);
                    if (expr_t == TYPE_F64 && vt == TYPE_F32)
                        buf_append(cb, "    cvtsd2ss xmm0, xmm0\n");
                    else if (expr_t == TYPE_F32 && vt == TYPE_F64)
                        buf_append(cb, "    cvtss2sd xmm0, xmm0\n");
                }
                emit_store_float(cb, fc, node->assign_name, vt);
            } else {
                gen_expr(cb, fc, node->assign_expr);
                emit_store_local(cb, fc, node->assign_name);
            }
            break;
        }

        case AST_ARRAY_ASSIGN: {
            char nm[64];
            snprintf(nm, sizeof(nm), "__arr_idx_%d", g_arr_tmp_serial++);
            int idx_off = funcctx_add_local(fc, nm);
            gen_expr(cb, fc, node->array_index);
            emit_store_local(cb, fc, nm);
            gen_expr(cb, fc, node->array_assign_expr);
            emit_store_array(cb, fc, node->array_assign_name, idx_off);
            break;
        }

        case AST_IF: {
            int else_label = funcctx_new_label(fc);
            int end_label = funcctx_new_label(fc);

            gen_expr(cb, fc, node->if_cond);
            buf_appendf(cb, "    test eax, eax\n");
            if (node->else_body) {
                buf_appendf(cb, "    je matum_L%d\n", else_label);
                gen_node(cb, fc, node->if_body);
                buf_appendf(cb, "    jmp matum_L%d\n", end_label);
                buf_appendf(cb, "matum_L%d:\n", else_label);
                gen_node(cb, fc, node->else_body);
            } else {
                buf_appendf(cb, "    je matum_L%d\n", end_label);
                gen_node(cb, fc, node->if_body);
            }
            buf_appendf(cb, "matum_L%d:\n", end_label);
            break;
        }

        case AST_WHILE: {
            int start_label = funcctx_new_label(fc);
            int end_label = funcctx_new_label(fc);

            /* push while context for continue/break */
            fc->while_labels[fc->while_depth][0] = start_label;
            fc->while_labels[fc->while_depth][1] = end_label;
            fc->while_depth++;

            buf_appendf(cb, "matum_L%d:\n", start_label);
            gen_expr(cb, fc, node->while_cond);
            buf_appendf(cb, "    test eax, eax\n");
            buf_appendf(cb, "    je matum_L%d\n", end_label);
            gen_node(cb, fc, node->while_body);
            buf_appendf(cb, "    jmp matum_L%d\n", start_label);
            buf_appendf(cb, "matum_L%d:\n", end_label);

            fc->while_depth--;
            break;
        }

        case AST_RETURN:
            if (node->expr) {
                gen_expr(cb, fc, node->expr);
            }
            buf_append(cb, "    mov rsp, rbp\n");
            buf_append(cb, "    pop rbp\n");
            buf_append(cb, "    ret\n");
            break;

        case AST_CONTINUE:
            if (fc->while_depth > 0) {
                int start = fc->while_labels[fc->while_depth - 1][0];
                buf_appendf(cb, "    jmp matum_L%d\n", start);
            }
            break;

        case AST_BREAK:
            if (fc->while_depth > 0) {
                int end = fc->while_labels[fc->while_depth - 1][1];
                buf_appendf(cb, "    jmp matum_L%d\n", end);
            }
            break;

        case AST_EXPR_STMT:
            gen_expr(cb, fc, node->expr);
            break;

        default:
            break;
    }
}

/* ---- main entry point ---- */
char *codegen_generate(ASTNode *program, CodegenTarget target) {
    CodeBuf cb;
    buf_init(&cb);
    strlit_reset();
    floatlit_reset();
    g_target = target;

    FuncCtx fc;
    funcctx_init(&fc);
    g_cb = &cb;
    g_fc = &fc;
    g_label_counter = 0;
    g_call_tmp_serial = 0;
    g_arr_tmp_serial = 0;

    if (!is_masm())
        buf_append(&cb, "    .intel_syntax noprefix\n");

    collect_symbols(program);
    gen_node(&cb, &fc, program);

    /* 全局 String 初始化引用的字符串也要在字符串区输出 */
    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *stmt = program->stmts[i];
        if (stmt->type == AST_VAR_DECL && stmt->var_type == TYPE_STRING &&
            stmt->var_init && stmt->var_init->type == AST_STRING)
            strlit_add(stmt->var_init->value);
    }

    /* emit string literals at end */
    if (strlit_count > 0) {
        if (is_masm())
            buf_append(&cb, "\n    .const\n");
        else
            buf_append(&cb, "\n    .section .rodata\n");

        for (int i = 0; i < strlit_count; i++) {
            buf_appendf(&cb, "%s:\n", strlits[i].label);

            /* String 字面量按 UTF-8 字节存储；末尾补 0 仅用于 C 互操作 */
            const unsigned char *p = (const unsigned char *)strlits[i].value;
            while (*p) {
                if (is_masm())
                    buf_appendf(&cb, "    db %u\n", (unsigned int)*p);
                else
                    buf_appendf(&cb, "    .byte %u\n", (unsigned int)*p);
                p++;
            }
            if (is_masm())
                buf_append(&cb, "    db 0\n");
            else
                buf_append(&cb, "    .byte 0\n");
        }
    }

    /* emit float literals at end */
    if (floatlit_count > 0) {
        if (is_masm())
            buf_append(&cb, "\n    .const\n");
        else
            buf_append(&cb, "\n    .section .rodata\n");

        for (int i = 0; i < floatlit_count; i++) {
            buf_appendf(&cb, "%s:\n", floatlits[i].label);
            if (floatlits[i].is_f64) {
                if (is_masm()) {
                    buf_appendf(&cb, "    REAL8 %s\n", floatlits[i].value);
                } else {
                    double d = atof(floatlits[i].value);
                    unsigned long long bits;
                    memcpy(&bits, &d, 8);
                    buf_appendf(&cb, "    .quad 0x%016llX\n", bits);
                }
            } else {
                if (is_masm()) {
                    buf_appendf(&cb, "    REAL4 %s\n", floatlits[i].value);
                } else {
                    float f = (float)atof(floatlits[i].value);
                    unsigned int bits;
                    memcpy(&bits, &f, 4);
                    buf_appendf(&cb, "    .long 0x%08X\n", bits);
                }
            }
        }
    }

    /* 已初始化的全局 String：在 .data 中放指向字符串字面量的指针 */
    int has_init_globals = 0;
    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *stmt = program->stmts[i];
        if (stmt->type != AST_VAR_DECL || stmt->var_type != TYPE_STRING ||
            !stmt->var_init || stmt->var_init->type != AST_STRING)
            continue;

        if (!has_init_globals) {
            if (is_masm())
                buf_append(&cb, "\n    .data\n");
            else
                buf_append(&cb, "\n    .data\n");
            has_init_globals = 1;
        }

        char gname[128];
        emit_global_name(stmt->var_name, gname, sizeof(gname));
        const char *str_label = strlit_add(stmt->var_init->value);

        if (is_masm()) {
            buf_appendf(&cb, "PUBLIC %s\n", gname);
            buf_appendf(&cb, "%s:\n", gname);
            buf_appendf(&cb, "    QWORD %s\n", str_label);
            buf_appendf(&cb, "    QWORD %d\n", (int)strlen(stmt->var_init->value));
        } else {
            buf_appendf(&cb, "    .globl %s\n", gname);
            buf_appendf(&cb, "%s:\n", gname);
            buf_appendf(&cb, "    .quad %s\n", str_label);
            buf_appendf(&cb, "    .quad %d\n", (int)strlen(stmt->var_init->value));
        }
    }

    /* initialized global non-String variables */
    int has_init_int_globals = 0;
    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *stmt = program->stmts[i];
        if (stmt->type != AST_VAR_DECL || stmt->var_type == TYPE_STRING ||
            !stmt->var_init)
            continue;
        if (stmt->var_init->type != AST_NUMBER && stmt->var_init->type != AST_FLOAT)
            continue;

        if (!has_init_int_globals) {
            if (is_masm())
                buf_append(&cb, "\n    .data\n");
            else
                buf_append(&cb, "\n    .data\n");
            has_init_int_globals = 1;
        }

        char gname[128];
        emit_global_name(stmt->var_name, gname, sizeof(gname));

        if (stmt->var_init->type == AST_FLOAT) {
            if (stmt->var_type == TYPE_F64) {
                if (is_masm()) {
                    buf_appendf(&cb, "PUBLIC %s\n", gname);
                    buf_appendf(&cb, "%s:\n", gname);
                    buf_appendf(&cb, "    REAL8 %s\n", stmt->var_init->value);
                } else {
                    double d = atof(stmt->var_init->value);
                    unsigned long long bits;
                    memcpy(&bits, &d, 8);
                    buf_appendf(&cb, "    .globl %s\n", gname);
                    buf_appendf(&cb, "%s:\n", gname);
                    buf_appendf(&cb, "    .quad 0x%016llX\n", bits);
                }
            } else {
                if (is_masm()) {
                    buf_appendf(&cb, "PUBLIC %s\n", gname);
                    buf_appendf(&cb, "%s:\n", gname);
                    buf_appendf(&cb, "    REAL4 %s\n", stmt->var_init->value);
                } else {
                    float f = (float)atof(stmt->var_init->value);
                    unsigned int bits;
                    memcpy(&bits, &f, 4);
                    buf_appendf(&cb, "    .globl %s\n", gname);
                    buf_appendf(&cb, "%s:\n", gname);
                    buf_appendf(&cb, "    .long 0x%08X\n", bits);
                }
            }
        } else {
            int init_val = atoi(stmt->var_init->value);
            int sz = type_size(stmt->var_type);

            if (is_masm()) {
                buf_appendf(&cb, "PUBLIC %s\n", gname);
                buf_appendf(&cb, "%s:\n", gname);
                if (sz == 8)      buf_appendf(&cb, "    QWORD %d\n", init_val);
                else if (sz == 2) buf_appendf(&cb, "    WORD %d\n", init_val);
                else if (sz == 1) buf_appendf(&cb, "    BYTE %d\n", init_val);
                else              buf_appendf(&cb, "    DWORD %d\n", init_val);
            } else {
                buf_appendf(&cb, "    .globl %s\n", gname);
                buf_appendf(&cb, "%s:\n", gname);
                if (sz == 8)      buf_appendf(&cb, "    .quad %d\n", init_val);
                else if (sz == 2) buf_appendf(&cb, "    .short %d\n", init_val);
                else if (sz == 1) buf_appendf(&cb, "    .byte %d\n", init_val);
                else              buf_appendf(&cb, "    .long %d\n", init_val);
            }
        }
    }

    /* emit global BSS variables */
    int has_globals = 0;
    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *stmt = program->stmts[i];
        int is_init_string = (stmt->type == AST_VAR_DECL &&
                              stmt->var_type == TYPE_STRING &&
                              stmt->var_init && stmt->var_init->type == AST_STRING);
        int is_init_number = (stmt->type == AST_VAR_DECL &&
                              stmt->var_type != TYPE_STRING &&
                              stmt->var_init && stmt->var_init->type == AST_NUMBER);
        int is_init_float = (stmt->type == AST_VAR_DECL &&
                             is_float_type(stmt->var_type) &&
                             stmt->var_init && stmt->var_init->type == AST_FLOAT);
        if (is_init_string || is_init_number || is_init_float)
            continue;

        if (stmt->type == AST_VAR_DECL || stmt->type == AST_ARRAY_DECL) {
            if (!has_globals) {
                if (is_masm())
                    buf_append(&cb, "\n    .data?\n");
                else
                    buf_append(&cb, "\n    .bss\n");
                has_globals = 1;
            }

            const char *name = (stmt->type == AST_VAR_DECL)
                                   ? stmt->var_name
                                   : stmt->array_name;
            char gname[128];
            int is_str = (stmt->type == AST_VAR_DECL && stmt->var_type == TYPE_STRING);
            emit_global_name(name, gname, sizeof(gname));

            if (is_masm()) {
                buf_appendf(&cb, "PUBLIC %s\n", gname);
                buf_appendf(&cb, "%s:\n", gname);
                if (is_str)
                    buf_append(&cb, "    QWORD 2 DUP (?)\n");
                else if (stmt->type == AST_VAR_DECL) {
                    int sz = type_size(stmt->var_type);
                    if (sz == 8)      buf_append(&cb, "    QWORD ?\n");
                    else if (sz == 2) buf_append(&cb, "    WORD ?\n");
                    else if (sz == 1) buf_append(&cb, "    BYTE ?\n");
                    else              buf_append(&cb, "    DWORD ?\n");
                } else
                    buf_appendf(&cb, "    DWORD %d DUP (?)\n", stmt->array_size);
            } else {
                buf_appendf(&cb, "    .globl %s\n", gname);
                buf_appendf(&cb, "%s:\n", gname);
                if (is_str)
                    buf_append(&cb, "    .zero 16\n");
                else if (stmt->type == AST_VAR_DECL)
                    buf_appendf(&cb, "    .zero %d\n", type_size(stmt->var_type));
                else
                    buf_appendf(&cb, "    .zero %d\n", stmt->array_size * 4);
            }
        }
    }

    if (is_masm())
        buf_append(&cb, "\nEND\n");

    funcctx_free(&fc);
    return cb.buf;
}
