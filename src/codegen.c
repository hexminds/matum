#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <limits.h>
#include "codegen.h"
#include "utils.h"

/* ============================================================
 * x86-64 assembly code generator (GAS syntax, Intel mode)
 * Target: Windows MinGW (Microsoft x64 calling convention)
 * ============================================================ */

#define BUF_INIT_SIZE 4096
static int g_codegen_error = 0;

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

static void codegen_error(const char *message) {
    if (!g_codegen_error)
        fprintf(stderr, "codegen error: %s\n", message);
    g_codegen_error = 1;
}

int codegen_had_error(void) {
    return g_codegen_error;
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
    if (type_is_pointer(t)) return 8;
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
        case TYPE_ENUM:   return 4;
        default:          return 4;
    }
}

/* 带结构体名的尺寸查询：TYPE_STRUCT 需要结构体/类名才能查到真实大小 */
static int type_size_named(VarType t, const char *struct_name) {
    if (t == TYPE_STRUCT && struct_name && struct_name[0]) {
        int sz = struct_registry_total_size(struct_name);
        if (sz > 0) return sz;
    }
    return type_size(t);
}

static int is_string_type(VarType t) {
    return t == TYPE_STRING;
}

static int is_64bit_type(VarType t) {
    if (type_is_pointer(t)) return 1;
    switch (t) {
        case TYPE_I64:
        case TYPE_U64:
        case TYPE_F64:    return 1;
        /* usize/isize 的语义是「指针宽度」，按实际宽度判断，
         * 这样即便将来引入 32 位后端（usize = 4 字节）也不会被当成 64 位处理 */
        case TYPE_USIZE:
        case TYPE_ISIZE:  return type_size(t) == 8;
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

static int is_signed_integer_type(VarType t) {
    switch (t) {
        case TYPE_INT:
        case TYPE_CHAR:
        case TYPE_I8:
        case TYPE_I16:
        case TYPE_I32:
        case TYPE_I64:
        case TYPE_ISIZE:
            return 1;
        default:
            return 0;
    }
}

/* 读取 1/2 字节值：有符号按声明类型符号扩展，无符号零扩展 */
static void emit_load_narrow_typed(CodeBuf *cb, VarType type, const char *addr) {
    int is_signed = is_signed_integer_type(type);
    if (type_size(type) == 1)
        buf_appendf(cb, is_signed ? "    movsx rax, byte ptr %s\n"
                                  : "    movzx eax, byte ptr %s\n", addr);
    else
        buf_appendf(cb, is_signed ? "    movsx rax, word ptr %s\n"
                                  : "    movzx eax, word ptr %s\n", addr);
}

/* 「无符号 32 位」按宽度判定，而不是只认 TYPE_U32：
 * usize 若与 32 位指针同宽，也归入这一类。 */
static int is_unsigned_32_type(VarType t) {
    return t == TYPE_U32 || (t == TYPE_USIZE && type_size(t) == 4);
}

static int is_unsigned_64_type(VarType t) {
    return t == TYPE_U64 || (t == TYPE_USIZE && type_size(t) == 8);
}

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

/* 显式整数转换：按目标宽度截断，再按目标符号性解释 */
static void emit_integer_cast_conversion(CodeBuf *cb, VarType source_type,
                                         VarType target_type) {
    int size = type_size(target_type);
    int target_signed = is_signed_integer_type(target_type);
    if (size == 1)
        buf_append(cb, target_signed ? "    movsx rax, al\n"
                                     : "    movzx eax, al\n");
    else if (size == 2)
        buf_append(cb, target_signed ? "    movsx rax, ax\n"
                                     : "    movzx eax, ax\n");
    else if (size == 4)
        buf_append(cb, target_signed ? "    movsxd rax, eax\n"
                                     : "    mov eax, eax\n");
    else
        emit_integer_extension(cb, source_type);
}

/* 浮点 -> 整数显式转换：cvtt* 截断取整，再按目标宽度截断并做符号/零扩展 */
static void emit_float_to_integer_cast(CodeBuf *cb, VarType source_type,
                                       VarType target_type) {
    const char *instruction = source_type == TYPE_F64
        ? "cvttsd2si" : "cvttss2si";
    int size = type_size(target_type);
    if (size == 8) {
        buf_appendf(cb, "    %s rax, xmm0\n", instruction);
        return;
    }
    buf_appendf(cb, "    %s eax, xmm0\n", instruction);
    if (size == 1)
        buf_append(cb, is_signed_integer_type(target_type)
                           ? "    movsx rax, al\n" : "    movzx eax, al\n");
    else if (size == 2)
        buf_append(cb, is_signed_integer_type(target_type)
                           ? "    movsx rax, ax\n" : "    movzx eax, ax\n");
    else if (is_signed_integer_type(target_type))
        buf_append(cb, "    movsxd rax, eax\n");
    else
        buf_append(cb, "    mov eax, eax\n");
}

/* 赋值/初始化/返回时的隐式转换：浮点表达式赋给整数目标按截断取整转换
 * （cvtt*，与显式 to_i* 一致），较窄有符号整数赋给 64 位目标做符号扩展。 */
static void emit_assign_conversion(CodeBuf *cb, VarType expr_type,
                                   VarType target_type) {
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

static int is_float_type(VarType t);

static void emit_call_arg_conversion(CodeBuf *cb, VarType actual_type,
                                     VarType expected_type) {
    if (actual_type == expected_type)
        return;

    if (is_float_type(actual_type) && is_float_type(expected_type)) {
        if (actual_type == TYPE_F32)
            buf_append(cb, "    cvtss2sd xmm0, xmm0\n");
        else
            buf_append(cb, "    cvtsd2ss xmm0, xmm0\n");
    } else if (is_float_type(actual_type) &&
               type_is_integer(expected_type)) {
        const char *instruction = actual_type == TYPE_F64
            ? "cvttsd2si" : "cvttss2si";
        const char *destination = type_size(expected_type) == 8
            ? "rax" : "eax";
        buf_appendf(cb, "    %s %s, xmm0\n", instruction, destination);
    } else if (type_is_integer(actual_type) &&
               is_float_type(expected_type)) {
        const char *instruction = expected_type == TYPE_F64
            ? "cvtsi2sd" : "cvtsi2ss";
        const char *source = type_size(actual_type) == 8
            ? "rax" : "eax";
        buf_appendf(cb, "    %s xmm0, %s\n", instruction, source);
    } else if (type_is_integer(actual_type) &&
               type_is_integer(expected_type) &&
               type_size(expected_type) == 8 &&
               type_size(actual_type) < 8) {
        emit_integer_extension(cb, actual_type);
    }
}

/* 把表达式结果转换到浮点目标类型：整数/枚举源在 eax/rax，浮点源在 xmm0。
 * 有符号 ≤32 位用 eax（cvtsi2 按 32 位有符号解释）；
 * 64 位及无符号 ≤32 位用 rax（32 位结果天然零扩展，无符号值即为正数）。
 * 已知限制：u64 超过 2^63 时按有符号解释，与 C 的运行时修正语义不同。 */
static void emit_to_float_conversion(CodeBuf *cb, VarType src, VarType dst) {
    if (!is_float_type(dst) || src == dst) return;
    if (src == TYPE_ENUM || type_is_integer(src)) {
        int wide = type_size(src) == 8 ||
                   (type_is_integer(src) && !is_signed_integer_type(src));
        buf_appendf(cb, "    %s xmm0, %s\n",
                    dst == TYPE_F64 ? "cvtsi2sd" : "cvtsi2ss",
                    wide ? "rax" : "eax");
    } else if (src == TYPE_F64 && dst == TYPE_F32) {
        buf_append(cb, "    cvtsd2ss xmm0, xmm0\n");
    } else if (src == TYPE_F32 && dst == TYPE_F64) {
        buf_append(cb, "    cvtss2sd xmm0, xmm0\n");
    }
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
    char struct_name[64]; /* TYPE_STRUCT 时记录结构体/类名 */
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
    VarType   ret_type;             /* 当前函数的返回类型，用于 return 值加宽 */
    int       sret_offset;          /* 结构体返回值隐藏指针的栈槽偏移（0 = 无） */
    char      ret_struct_name[64];  /* 结构体返回值类型名 */
} FuncCtx;

static void funcctx_init(FuncCtx *fc) {
    fc->local_cap = 16;
    fc->locals = (LocalVar *)malloc(sizeof(LocalVar) * fc->local_cap);
    fc->local_count = 0;
    fc->stack_size = 0;
    fc->label_id = g_label_counter;
    fc->while_depth = 0;
    fc->ret_type = TYPE_INT;
    fc->sret_offset = 0;
    fc->ret_struct_name[0] = '\0';
}

static void funcctx_free(FuncCtx *fc) {
    free(fc->locals);
}

static int funcctx_add_local_typed_named(FuncCtx *fc, const char *name, VarType vt,
                                        const char *struct_name) {
    for (int i = 0; i < fc->local_count; i++) {
        if (strcmp(fc->locals[i].name, name) == 0)
            return fc->locals[i].offset;
    }
    if (fc->local_count >= fc->local_cap) {
        fc->local_cap *= 2;
        fc->locals = (LocalVar *)realloc(fc->locals, sizeof(LocalVar) * fc->local_cap);
    }
    int sz = type_size_named(vt, struct_name);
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
    if (struct_name && (vt == TYPE_STRUCT || type_is_pointer(vt)))
        snprintf(fc->locals[fc->local_count].struct_name, 64, "%s", struct_name);
    else
        fc->locals[fc->local_count].struct_name[0] = '\0';
    fc->local_count++;
    return off;
}

static int funcctx_add_local_typed(FuncCtx *fc, const char *name, VarType vt) {
    return funcctx_add_local_typed_named(fc, name, vt, NULL);
}

static int funcctx_add_local(FuncCtx *fc, const char *name) {
    return funcctx_add_local_typed(fc, name, TYPE_I32);
}

static int funcctx_add_string_local(FuncCtx *fc, const char *name) {
    return funcctx_add_local_typed(fc, name, TYPE_STRING);
}

/* 在栈上分配数组存储（每个元素按 4 字节处理） */
static int funcctx_add_array(FuncCtx *fc, const char *name, int elem_count, VarType elem_type) {
    for (int i = 0; i < fc->local_count; i++) {
        if (strcmp(fc->locals[i].name, name) == 0)
            return fc->locals[i].offset;
    }
    if (fc->local_count >= fc->local_cap) {
        fc->local_cap *= 2;
        fc->locals = (LocalVar *)realloc(fc->locals, sizeof(LocalVar) * fc->local_cap);
    }
    int total = elem_count * type_size(elem_type);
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
    fc->locals[fc->local_count].var_type = elem_type;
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
/* 动态扩容：此前超过 1024 条会静默返回 "matum_str0"，把字符串错指到第一条
 * 字面量上，编译成功但运行结果错误。 */
typedef struct {
    char *label;   /* 独立分配：返回值会被 AST 长期持有，不能指向可扩容的数组内部 */
    char *value;
} StrLit;

static StrLit *strlits = NULL;
static int   strlit_count = 0;
static int   strlit_cap = 0;

static const char *strlit_add(const char *value) {
    for (int i = 0; i < strlit_count; i++) {
        if (strcmp(strlits[i].value, value) == 0)
            return strlits[i].label;
    }
    strlits = (StrLit *)grow_array(strlits, &strlit_cap, strlit_count + 1,
                                   sizeof(StrLit));
    char label[32];
    snprintf(label, sizeof(label), "matum_str%d", strlit_count);
    strlits[strlit_count].label = safe_strdup(label);
    strlits[strlit_count].value = safe_strdup(value);
    strlit_count++;
    return strlits[strlit_count - 1].label;
}

static void strlit_reset(void) {
    for (int i = 0; i < strlit_count; i++) {
        free(strlits[i].label);
        free(strlits[i].value);
    }
    strlit_count = 0;
}

/* ---- float literal tracking ---- */
/* 同样改为动态扩容，避免超过 256 条后静默复用 matum_flt0。 */
typedef struct {
    char *label;
    char *value;
    int  is_f64;
} FloatLit;

static FloatLit *floatlits = NULL;
static int      floatlit_count = 0;
static int      floatlit_cap = 0;

static const char *floatlit_add(const char *value, int is_f64) {
    for (int i = 0; i < floatlit_count; i++) {
        if (strcmp(floatlits[i].value, value) == 0 && floatlits[i].is_f64 == is_f64)
            return floatlits[i].label;
    }
    floatlits = (FloatLit *)grow_array(floatlits, &floatlit_cap, floatlit_count + 1,
                                       sizeof(FloatLit));
    char label[32];
    snprintf(label, sizeof(label), "matum_flt%d", floatlit_count);
    floatlits[floatlit_count].label = safe_strdup(label);
    floatlits[floatlit_count].value = safe_strdup(value);
    floatlits[floatlit_count].is_f64 = is_f64;
    floatlit_count++;
    return floatlits[floatlit_count - 1].label;
}

static void floatlit_reset(void) {
    for (int i = 0; i < floatlit_count; i++) {
        free(floatlits[i].label);
        free(floatlits[i].value);
    }
    floatlit_count = 0;
}

/* ---- codegen target and symbol tables ---- */
static CodegenTarget g_target = CODEGEN_GAS;

static int is_masm(void) {
    return g_target == CODEGEN_MASM;
}

/* 符号表全部改为动态扩容：固定 256 条的上限对真实项目（尤其内核级代码）
 * 远远不够，且超限时既有静默丢弃也有含糊报错。 */
static char (*g_user_funcs)[64] = NULL;
static int  g_user_func_count = 0;
static int  g_user_func_cap = 0;
static char (*g_externs)[64] = NULL;
static int  g_extern_count = 0;
static int  g_extern_cap = 0;
static char (*g_global_arrays)[64] = NULL;
static int  g_global_array_count = 0;
static int  g_global_array_cap = 0;
static VarType *g_global_array_types = NULL;
static int  g_global_array_types_cap = 0;
static char (*g_global_strings)[64] = NULL;
static int  g_global_string_count = 0;
static int  g_global_string_cap = 0;
static int  g_call_tmp_serial = 0;
static int  g_arr_tmp_serial = 0;

static char (*g_global_var_names)[64] = NULL;
static VarType *g_global_var_types = NULL;
static char (*g_global_var_struct_names)[64] = NULL;
static int  g_global_var_count = 0;
static int  g_global_var_names_cap = 0;
static int  g_global_var_types_cap = 0;
static int  g_global_var_struct_names_cap = 0;

static char (*g_enum_constant_names)[128] = NULL;
static int  *g_enum_constant_values = NULL;
static int  g_enum_constant_count = 0;
static int  g_enum_constant_names_cap = 0;
static int  g_enum_constant_values_cap = 0;

typedef struct {
    ASTNode *decl;
    int overload_index;
    int overload_count;
} FunctionSymbol;

static FunctionSymbol *g_functions = NULL;
static int g_function_count = 0;
static int g_function_cap = 0;

static CodeBuf *g_cb = NULL;
static FuncCtx *g_fc = NULL;

static int name_in_list(char (*list)[64], int count, const char *name) {
    for (int i = 0; i < count; i++) {
        if (strcmp(list[i], name) == 0)
            return 1;
    }
    return 0;
}

static void add_name(char (**list)[64], int *count, int *capacity, const char *name) {
    if (name_in_list(*list, *count, name))
        return;
    *list = (char (*)[64])grow_array(*list, capacity, *count + 1, 64);
    snprintf((*list)[*count], 64, "%s", name);
    (*count)++;
}

static int is_user_func(const char *name) {
    return name_in_list(g_user_funcs, g_user_func_count, name);
}

static int is_global_array(const char *name) {
    return name_in_list(g_global_arrays, g_global_array_count, name);
}

static VarType find_global_array_type(const char *name) {
    for (int i = 0; i < g_global_array_count; i++) {
        if (strcmp(g_global_arrays[i], name) == 0)
            return g_global_array_types[i];
    }
    return TYPE_I32;
}

static int is_global_string(const char *name) {
    return name_in_list(g_global_strings, g_global_string_count, name);
}

static void add_global_var_named(const char *name, VarType vt, const char *struct_name) {
    for (int i = 0; i < g_global_var_count; i++) {
        if (strcmp(g_global_var_names[i], name) == 0) {
            if (vt == TYPE_STRUCT && struct_name)
                snprintf(g_global_var_struct_names[i], 64, "%s", struct_name);
            return;
        }
    }
    g_global_var_names = (char (*)[64])grow_array(g_global_var_names, &g_global_var_names_cap,
                                                  g_global_var_count + 1, 64);
    g_global_var_types = (VarType *)grow_array(g_global_var_types, &g_global_var_types_cap,
                                               g_global_var_count + 1, sizeof(VarType));
    g_global_var_struct_names = (char (*)[64])grow_array(
        g_global_var_struct_names, &g_global_var_struct_names_cap,
        g_global_var_count + 1, 64);
    snprintf(g_global_var_names[g_global_var_count], 64, "%s", name);
    g_global_var_types[g_global_var_count] = vt;
    if (vt == TYPE_STRUCT && struct_name)
        snprintf(g_global_var_struct_names[g_global_var_count], 64, "%s", struct_name);
    else
        g_global_var_struct_names[g_global_var_count][0] = '\0';
    g_global_var_count++;
}

/* 全局数组：名字与元素类型并行扩容 */
static void add_global_array_named(const char *name, VarType vt) {
    for (int i = 0; i < g_global_array_count; i++) {
        if (strcmp(g_global_arrays[i], name) == 0) {
            g_global_array_types[i] = vt;
            return;
        }
    }
    g_global_arrays = (char (*)[64])grow_array(g_global_arrays, &g_global_array_cap,
                                               g_global_array_count + 1, 64);
    g_global_array_types = (VarType *)grow_array(g_global_array_types,
                                                 &g_global_array_types_cap,
                                                 g_global_array_count + 1, sizeof(VarType));
    snprintf(g_global_arrays[g_global_array_count], 64, "%s", name);
    g_global_array_types[g_global_array_count] = vt;
    g_global_array_count++;
}

/* 枚举常量：名字与值并行扩容 */
static void add_enum_constant_named(const char *name, int value) {
    g_enum_constant_names = (char (*)[128])grow_array(g_enum_constant_names,
                                                      &g_enum_constant_names_cap,
                                                      g_enum_constant_count + 1, 128);
    g_enum_constant_values = (int *)grow_array(g_enum_constant_values,
                                               &g_enum_constant_values_cap,
                                               g_enum_constant_count + 1, sizeof(int));
    snprintf(g_enum_constant_names[g_enum_constant_count], 128, "%s", name);
    g_enum_constant_values[g_enum_constant_count] = value;
    g_enum_constant_count++;
}

static const char *find_global_var_struct_name(const char *name) {
    for (int i = 0; i < g_global_var_count; i++) {
        if (strcmp(g_global_var_names[i], name) == 0)
            return g_global_var_struct_names[i][0] ? g_global_var_struct_names[i] : NULL;
    }
    return NULL;
}

static VarType find_global_var_type(const char *name) {
    for (int i = 0; i < g_global_var_count; i++) {
        if (strcmp(g_global_var_names[i], name) == 0)
            return g_global_var_types[i];
    }
    return TYPE_INT;
}

static int is_enum_constant(const char *name) {
    for (int i = 0; i < g_enum_constant_count; i++) {
        if (strcmp(g_enum_constant_names[i], name) == 0)
            return 1;
    }
    return 0;
}

static int get_enum_constant_value(const char *name) {
    for (int i = 0; i < g_enum_constant_count; i++) {
        if (strcmp(g_enum_constant_names[i], name) == 0)
            return g_enum_constant_values[i];
    }
    return 0;
}

/* 参数是否按值传递结构体（数组形参和结构体指针不算） */
static int param_is_struct_value(const ASTNode *decl, int index) {
    if (!decl || !decl->param_struct_names || index < 0 ||
        index >= decl->param_count)
        return 0;
    if (!decl->param_struct_names[index] || !decl->param_struct_names[index][0])
        return 0;
    if (decl->param_types[index] != TYPE_STRUCT ||
        type_is_pointer(decl->param_types[index]))
        return 0;
    if (decl->is_array_param && decl->is_array_param[index])
        return 0;
    return 1;
}

static int function_signatures_equal(const ASTNode *left,
                                     const ASTNode *right) {
    if (left->param_count != right->param_count)
        return 0;
    for (int i = 0; i < left->param_count; i++) {
        int left_array = left->is_array_param && left->is_array_param[i];
        int right_array = right->is_array_param && right->is_array_param[i];
        if (left->param_types[i] != right->param_types[i] ||
            left_array != right_array)
            return 0;
        const char *left_struct = left->param_struct_names
            ? left->param_struct_names[i] : NULL;
        const char *right_struct = right->param_struct_names
            ? right->param_struct_names[i] : NULL;
        if (left_struct && right_struct) {
            if (strcmp(left_struct, right_struct) != 0)
                return 0;
        } else if (left_struct != right_struct) {
            return 0;
        }
    }
    return 1;
}

static void add_function_symbol(ASTNode *decl) {
    for (int i = 0; i < g_function_count; i++) {
        ASTNode *existing = g_functions[i].decl;
        if (strcmp(existing->func_name, decl->func_name) == 0 &&
            function_signatures_equal(existing, decl)) {
            if (decl->type == AST_FUNC_DEF ||
                (decl->type == AST_EXTERN_DECL && !decl->is_extern_decl))
                g_functions[i].decl = decl;
            return;
        }
    }
    if (g_function_count >= g_function_cap) {
        g_functions = (FunctionSymbol *)grow_array(g_functions, &g_function_cap,
                                                   g_function_count + 1,
                                                   sizeof(FunctionSymbol));
    }
    FunctionSymbol *symbol = &g_functions[g_function_count++];
    symbol->decl = decl;
    symbol->overload_index = 0;
    symbol->overload_count = 0;
    int overload_count = 0;
    for (int i = 0; i < g_function_count; i++) {
        if (strcmp(g_functions[i].decl->func_name, decl->func_name) == 0) {
            g_functions[i].overload_index = overload_count++;
        }
    }
    for (int i = 0; i < g_function_count; i++) {
        if (strcmp(g_functions[i].decl->func_name, decl->func_name) == 0)
            g_functions[i].overload_count = overload_count;
    }
}

static FunctionSymbol *function_symbol_for_decl(const ASTNode *decl) {
    for (int i = 0; i < g_function_count; i++) {
        if (g_functions[i].decl == decl)
            return &g_functions[i];
        if (strcmp(g_functions[i].decl->func_name, decl->func_name) == 0 &&
            function_signatures_equal(g_functions[i].decl, decl))
            return &g_functions[i];
    }
    return NULL;
}

static ASTNode *resolve_function_call(FuncCtx *fc, const ASTNode *call);
static ASTNode *resolve_method_call(FuncCtx *fc, const ASTNode *call);
static VarType expr_type(FuncCtx *fc, ASTNode *node);

static void collect_symbols(ASTNode *program) {
    g_user_func_count = 0;
    g_extern_count = 0;
    g_global_array_count = 0;
    g_global_string_count = 0;
    g_global_var_count = 0;
    g_function_count = 0;
    g_enum_constant_count = 0;
    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *stmt = program->stmts[i];
        if (stmt->type == AST_FUNC_DEF) {
            add_function_symbol(stmt);
            add_name(&g_user_funcs, &g_user_func_count, &g_user_func_cap, stmt->func_name);
        } else if (stmt->type == AST_EXTERN_DECL) {
            add_function_symbol(stmt);
            add_name(&g_externs, &g_extern_count, &g_extern_cap, stmt->func_name);
        } else if (stmt->type == AST_ARRAY_DECL) {
            add_global_array_named(stmt->array_name, stmt->var_type);
        } else if (stmt->type == AST_VAR_DECL) {
            add_global_var_named(stmt->var_name, stmt->var_type, stmt->var_struct_name);
            if (stmt->var_type == TYPE_STRING)
                add_name(&g_global_strings, &g_global_string_count,
                         &g_global_string_cap, stmt->var_name);
        } else if (stmt->type == AST_STRUCT_DECL) {
            /* 类内方法：注册为普通函数符号，函数名已 mangled 为 Class_method */
            for (int m = 0; m < stmt->method_count; m++) {
                ASTNode *method = stmt->methods[m];
                add_function_symbol(method);
                add_name(&g_user_funcs, &g_user_func_count, &g_user_func_cap,
                         method->func_name);
            }
        } else if (stmt->type == AST_ENUM_DECL) {
            for (int v = 0; v < stmt->enum_variant_count; v++) {
                char full_name[256];
                snprintf(full_name, sizeof(full_name), "%s_%s",
                         stmt->enum_name, stmt->enum_variant_names[v]);
                add_enum_constant_named(full_name, stmt->enum_variant_values[v]);
            }
        }
    }
    if (is_masm()) {
        add_name(&g_externs, &g_extern_count, &g_extern_cap, "_write");
        add_name(&g_externs, &g_extern_count, &g_extern_cap, "_read");
        add_name(&g_externs, &g_extern_count, &g_extern_cap, "CreateFileA");
        add_name(&g_externs, &g_extern_count, &g_extern_cap, "CloseHandle");
        add_name(&g_externs, &g_extern_count, &g_extern_cap, "ReadFile");
        add_name(&g_externs, &g_extern_count, &g_extern_cap, "WriteFile");
        add_name(&g_externs, &g_extern_count, &g_extern_cap, "malloc");
        add_name(&g_externs, &g_extern_count, &g_extern_cap, "realloc");
        add_name(&g_externs, &g_extern_count, &g_extern_cap, "free");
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
           strcmp(name, "__file_write") == 0 ||
           strcmp(name, "read_file_arg") == 0;
}

/* masm 下给用户函数加前缀，避免 add/sub 等与 MASM 指令重名 */
static void emit_func_name(const ASTNode *decl, char *out, size_t out_size) {
    const char *name = decl->func_name;
    FunctionSymbol *symbol = function_symbol_for_decl(decl);
    int overloaded = symbol && symbol->overload_count > 1;
    if (is_masm() && strcmp(name, "main") != 0 && is_user_func(name)) {
        if (overloaded)
            snprintf(out, out_size, "matum_fn_%s__ov%d", name,
                     symbol->overload_index);
        else
            snprintf(out, out_size, "matum_fn_%s", name);
    } else if (overloaded &&
               !(decl->type == AST_EXTERN_DECL && decl->is_extern_decl)) {
        snprintf(out, out_size, "%s__ov%d", name, symbol->overload_index);
    } else {
        snprintf(out, out_size, "%s", name);
    }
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

/* 推断一个表达式的结构体/类名（结构体值、结构体指针或字段链） */
static const char *expr_struct_name(FuncCtx *fc, ASTNode *node) {
    if (!node) return NULL;
    if (node->type == AST_IDENT) {
        LocalVar *v = funcctx_find_var(fc, node->value);
        if (v) {
            /* 值类型与指针类型（如方法的 self）都可用登记的类名解析 */
            return v->struct_name[0] ? v->struct_name : NULL;
        }
        return find_global_var_struct_name(node->value);
    }
    if (node->type == AST_FIELD_ACCESS) {
        const char *obj_struct = expr_struct_name(fc, node->field_object);
        if (!obj_struct) return NULL;
        return struct_registry_field_struct_name(obj_struct, node->field_name);
    }
    if (node->type == AST_FUNC_CALL) {
        ASTNode *decl = resolve_function_call(fc, node);
        return decl ? decl->ret_struct_name : NULL;
    }
    if (node->type == AST_METHOD_CALL) {
        ASTNode *decl = resolve_method_call(fc, node);
        return decl ? decl->ret_struct_name : NULL;
    }
    if (node->type == AST_NEW)
        return node->new_class_name;
    return NULL;
}

/* 生成结构体表达式的基址到 rax（值类型取地址，指针类型取指针值） */
static void gen_struct_base(CodeBuf *cb, FuncCtx *fc, ASTNode *node) {
    if (!node) { buf_append(cb, "    xor eax, eax\n"); return; }
    if (node->type == AST_IDENT) {
        LocalVar *v = funcctx_find_var(fc, node->value);
        if (v) {
            if (type_is_pointer(v->var_type))
                buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", v->offset);
            else
                buf_appendf(cb, "    lea rax, [rbp %d]\n", v->offset);
            return;
        }
        char gname[128];
        emit_global_name(node->value, gname, sizeof(gname));
        emit_symbol_lea(cb, "rax", gname);
        return;
    }
    if (node->type == AST_FIELD_ACCESS) {
        /* 嵌套字段：字段类型为结构体时 gen_expr 返回其地址 */
        gen_expr(cb, fc, node);
        return;
    }
    if (node->type == AST_UNARY && node->unary_op &&
        strcmp(node->unary_op, "dereference") == 0) {
        gen_expr(cb, fc, node->unary_expr);
        return;
    }
    gen_expr(cb, fc, node);
}

/* 结构体内存拷贝：rax = 源地址, r11 = 目标地址；破坏 r10、rax、r11 */
static void emit_struct_copy_regs(CodeBuf *cb, int sz) {
    for (int k = 0; k < sz; ) {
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
    if (node->type == AST_FUNC_CALL) {
        ASTNode *decl = resolve_function_call(fc, node);
        return decl && decl->func_ret_type == TYPE_STRING;
    }
    if (node->type == AST_FIELD_ACCESS) {
        const char *obj_struct = expr_struct_name(fc, node->field_object);
        if (!obj_struct) return 0;
        return struct_registry_field_type(obj_struct, node->field_name) == TYPE_STRING;
    }
    if (node->type == AST_METHOD_CALL) {
        ASTNode *decl = resolve_method_call(fc, node);
        return decl && decl->func_ret_type == TYPE_STRING;
    }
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
        case AST_NUMBER: {
            long long value = parse_int_literal(node->value);
            return (value > 2147483647LL || value < -2147483648LL)
                ? TYPE_I64 : TYPE_I32;
        }
        case AST_ENUM_VARIANT:
            return TYPE_ENUM;
        case AST_STRING:
            return TYPE_STRING;
        case AST_NULL:
            return type_make_pointer(TYPE_VOID);
        case AST_CAST:
            return node->var_type;
        case AST_IDENT: {
            LocalVar *v = funcctx_find_var(fc, node->value);
            if (v) return v->is_array ? type_make_pointer(v->var_type) : v->var_type;
            if (is_global_array(node->value))
                return type_make_pointer(find_global_array_type(node->value));
            if (is_global_string(node->value)) return TYPE_STRING;
            return find_global_var_type(node->value);
        }
        case AST_BINARY: {
            VarType lt = expr_type(fc, node->left);
            VarType rt = expr_type(fc, node->right);
            if (type_is_pointer(lt)) {
                if (strcmp(node->binary_op, "+") == 0 ||
                    (strcmp(node->binary_op, "-") == 0 && !type_is_pointer(rt)))
                    return lt;
                if (strcmp(node->binary_op, "-") == 0 && type_is_pointer(rt))
                    return TYPE_ISIZE;
                if (strcmp(node->binary_op, "==") == 0 ||
                    strcmp(node->binary_op, "!=") == 0)
                    return TYPE_BOOL;
            } else if (type_is_pointer(rt) && strcmp(node->binary_op, "+") == 0) {
                return rt;
            }
            if (is_float_type(lt) || is_float_type(rt)) {
                /* 比较与逻辑运算结果是整型 0/1，不是浮点 */
                if (strcmp(node->binary_op, "==") == 0 ||
                    strcmp(node->binary_op, "!=") == 0 ||
                    strcmp(node->binary_op, "<") == 0 ||
                    strcmp(node->binary_op, "<=") == 0 ||
                    strcmp(node->binary_op, ">") == 0 ||
                    strcmp(node->binary_op, ">=") == 0 ||
                    strcmp(node->binary_op, "&&") == 0 ||
                    strcmp(node->binary_op, "||") == 0)
                    return TYPE_I32;
                if (lt == TYPE_F64 || rt == TYPE_F64) return TYPE_F64;
                return TYPE_F32;
            }
            int is_shift = strcmp(node->binary_op, "<<") == 0 ||
                           strcmp(node->binary_op, ">>") == 0;
            int is_comparison =
                strcmp(node->binary_op, "==") == 0 ||
                strcmp(node->binary_op, "!=") == 0 ||
                strcmp(node->binary_op, "<") == 0 ||
                strcmp(node->binary_op, "<=") == 0 ||
                strcmp(node->binary_op, ">") == 0 ||
                strcmp(node->binary_op, ">=") == 0;
            /* 移位数 >= 32 只有按 64 位执行才有意义（32 位移位会掩码计数） */
            int shift_needs_wide = is_shift &&
                node->right->type == AST_NUMBER &&
                parse_int_literal(node->right->value) >= 32;
            if (is_64bit_type(lt) || is_64bit_type(rt) || shift_needs_wide) {
                if (is_comparison) return TYPE_I64;
                /* 移位结果的符号性只取决于左操作数；其余按 C 的常用算术转换 */
                int result_unsigned = is_shift
                    ? (is_64bit_type(lt) ? is_unsigned_64_type(lt)
                                         : is_unsigned_32_type(lt))
                    : ((is_64bit_type(lt) && is_unsigned_64_type(lt)) ||
                       (is_64bit_type(rt) && is_unsigned_64_type(rt)));
                return result_unsigned ? TYPE_U64 : TYPE_I64;
            }
            if (is_comparison) return TYPE_I32;
            if (is_shift)
                return is_unsigned_32_type(lt) ? TYPE_U32 : TYPE_I32;
            /* u32 参与 32 位算术时结果保持无符号（C: unsigned int 优先） */
            return (is_unsigned_32_type(lt) || is_unsigned_32_type(rt))
                       ? TYPE_U32 : TYPE_I32;
        }
        case AST_UNARY:
            if (strcmp(node->unary_op, "address") == 0) {
                if (node->unary_expr->type == AST_IDENT) {
                    LocalVar *v = funcctx_find_var(fc, node->unary_expr->value);
                    if ((v && v->is_array) || is_global_array(node->unary_expr->value))
                        return type_make_pointer(v ? v->var_type :
                                                 find_global_array_type(node->unary_expr->value));
                }
                return type_make_pointer(expr_type(fc, node->unary_expr));
            }
            if (strcmp(node->unary_op, "dereference") == 0) {
                VarType operand_type = expr_type(fc, node->unary_expr);
                return type_is_pointer(operand_type) ? type_pointee(operand_type) : TYPE_INT;
            }
            return expr_type(fc, node->unary_expr);
        case AST_FUNC_CALL: {
            if (strcmp(node->call_name, "read_file_arg") == 0)
                return TYPE_INT;
            ASTNode *decl = resolve_function_call(fc, node);
            return decl ? decl->func_ret_type : TYPE_INT;
        }
        case AST_ARRAY_ACCESS: {
            LocalVar *v = funcctx_find_var(fc, node->array_access_name);
            if (v) return v->var_type;
            return find_global_array_type(node->array_access_name);
        }
        case AST_FIELD_ACCESS: {
            const char *obj_struct = expr_struct_name(fc, node->field_object);
            if (!obj_struct) return TYPE_INT;
            return struct_registry_field_type(obj_struct, node->field_name);
        }
        case AST_METHOD_CALL: {
            ASTNode *decl = resolve_method_call(fc, node);
            return decl ? decl->func_ret_type : TYPE_INT;
        }
        case AST_NEW:
            return type_make_pointer(TYPE_STRUCT);
        default:
            return TYPE_INT;
    }
}

/* 条件测试指令：64 位整数条件必须测试 rax，否则高位非零会被误判为假 */
static const char *emit_truth_test(FuncCtx *fc, ASTNode *cond) {
    VarType t = expr_type(fc, cond);
    if (is_64bit_type(t) && !is_float_type(t))
        return "    test rax, rax\n";
    return "    test eax, eax\n";
}

static int expr_is_array_argument(FuncCtx *fc, ASTNode *node) {
    if (!node || node->type != AST_IDENT)
        return 0;
    LocalVar *local = funcctx_find_var(fc, node->value);
    if (local)
        return local->is_array;
    return is_global_array(node->value);
}

static ASTNode *resolve_function_call(FuncCtx *fc, const ASTNode *call) {
    ASTNode *single_match = NULL;
    int overload_count = 0;
    for (int i = 0; i < g_function_count; i++) {
        ASTNode *decl = g_functions[i].decl;
        if (strcmp(decl->func_name, call->call_name) == 0) {
            overload_count++;
            single_match = decl;
        }
    }
    if (overload_count == 0) {
        /* Intrinsics are generated directly by the call emitter and need no
         * Matum-level declaration (read_file_arg is used by matumc.mtm this
         * way), so they must not be reported as undeclared here. */
        if (is_intrinsic(call->call_name))
            return NULL;
        char msg[192];
        snprintf(msg, sizeof(msg), "call to undeclared function '%s'",
                 call->call_name ? call->call_name : "?");
        codegen_error(msg);
        return NULL;
    }
    if (overload_count == 1)
        return single_match;

    ASTNode *match = NULL;
    int best_score = INT_MAX;
    int best_matches = 0;
    for (int i = 0; i < g_function_count; i++) {
        ASTNode *decl = g_functions[i].decl;
        if (strcmp(decl->func_name, call->call_name) != 0 ||
            decl->param_count != call->arg_count)
            continue;

        int exact_match = 1;
        int score = 0;
        for (int arg = 0; arg < call->arg_count; arg++) {
            VarType actual_type = expr_type(fc, call->args[arg]);
            VarType expected_type = decl->param_types[arg];
            int actual_array = expr_is_array_argument(fc, call->args[arg]);
            int expected_array = decl->is_array_param && decl->is_array_param[arg];
            if (actual_array != expected_array) {
                exact_match = 0;
                break;
            }
            if (actual_type == expected_type) {
                /* 两个结构体参数的 Type 都是 TYPE_STRUCT，需按类型名区分重载 */
                if (!type_is_pointer(actual_type) &&
                    actual_type == TYPE_STRUCT) {
                    const char *actual_struct = expr_struct_name(fc, call->args[arg]);
                    const char *expected_struct =
                        decl->param_struct_names
                            ? decl->param_struct_names[arg] : NULL;
                    if (actual_struct && expected_struct &&
                        strcmp(actual_struct, expected_struct) != 0) {
                        exact_match = 0;
                        break;
                    }
                }
                continue;
            }
            if (type_is_integer(actual_type) && type_is_integer(expected_type)) {
                int size_delta = type_size(actual_type) - type_size(expected_type);
                score += 1 + (size_delta < 0 ? -size_delta : size_delta);
                /* 无符号 32 位的取值范围 [0, 2^32) 无法被 ≤32 位的有符号目标表示，
                 * 这种转换会丢失数值（例如 print(int) 把 4294967295 打成 -1）。
                 * 加罚分，让更宽的有符号目标（i64）优先，保持数值不变。 */
                if (is_unsigned_32_type(actual_type) &&
                    is_signed_integer_type(expected_type) &&
                    type_size(expected_type) <= 4)
                    score += 5;
                continue;
            }
            if (is_float_type(actual_type) && is_float_type(expected_type)) {
                score += 1 + ((actual_type == TYPE_F64) !=
                              (expected_type == TYPE_F64));
                continue;
            }
            if ((type_is_integer(actual_type) && is_float_type(expected_type)) ||
                (is_float_type(actual_type) && type_is_integer(expected_type))) {
                int size_delta = type_size(actual_type) - type_size(expected_type);
                score += 4 + (size_delta < 0 ? -size_delta : size_delta);
                continue;
            }
            exact_match = 0;
            break;
        }
        if (exact_match) {
            if (score < best_score) {
                match = decl;
                best_score = score;
                best_matches = 1;
            } else if (score == best_score) {
                best_matches++;
            }
        }
    }

    if (best_matches == 1)
        return match;
    if (best_matches > 1)
        codegen_error("ambiguous overloaded function call");
    else
        codegen_error("no matching overload for function call");
    return NULL;
}

/* 方法解析：根据接收者的结构体/类名，查找 mangled 后的 Class_method 函数符号；
   若本类未定义则沿单继承链向上查找基类方法 */
static ASTNode *find_method_decl(const char *cls, const char *method) {
    for (const char *c = cls; c; ) {
        char mangled[192];
        snprintf(mangled, sizeof(mangled), "%s_%s", c, method);
        for (int i = 0; i < g_function_count; i++) {
            if (strcmp(g_functions[i].decl->func_name, mangled) == 0)
                return g_functions[i].decl;
        }
        StructDef *sd = struct_registry_lookup(c);
        c = (sd && sd->base_name) ? sd->base_name : NULL;
    }
    return NULL;
}

static ASTNode *resolve_method_call(FuncCtx *fc, const ASTNode *call) {
    const char *obj_struct = expr_struct_name(fc, call->receiver);
    if (!obj_struct) {
        codegen_error("method call on a value with unknown struct type");
        return NULL;
    }
    ASTNode *decl = find_method_decl(obj_struct, call->call_name);
    if (!decl) {
        codegen_error("call to unknown method");
        return NULL;
    }
    return decl;
}

/* 生成一次方法调用：第 0 个实参为 self（已保存在 self_slot_off 指向的 8 字节栈槽），
   其后是 args；decl 为解析出的 mangled 方法声明 */
static void emit_method_call_with_self(CodeBuf *cb, FuncCtx *fc, ASTNode *decl,
                                       int self_slot_off, ASTNode **args,
                                       int arg_count, const char *tmp_prefix) {
    int slot_offsets[32];
    int is_float_arg[32];
    VarType arg_types[32];
    int slot_count = 0;
    int serial = g_call_tmp_serial++;
    int sret_off = 0;

    /* 结构体返回值：隐藏 sret 指针作为第 0 个 GP 参数，排在 self 之前 */
    if (decl->func_ret_type == TYPE_STRUCT &&
        decl->ret_struct_name && decl->ret_struct_name[0]) {
        char nm[64];
        snprintf(nm, sizeof(nm), "%s%d_sret", tmp_prefix, serial);
        sret_off = funcctx_add_local_typed_named(fc, nm, TYPE_STRUCT,
                                                 decl->ret_struct_name);
        snprintf(nm, sizeof(nm), "%s%d_sret_ptr", tmp_prefix, serial);
        int ptr_off = funcctx_add_local(fc, nm);
        buf_appendf(cb, "    lea rax, [rbp %d]\n", sret_off);
        buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", ptr_off);
        slot_offsets[slot_count] = ptr_off;
        is_float_arg[slot_count] = 0;
        arg_types[slot_count] = TYPE_STRUCT;
        slot_count++;
    }

    slot_offsets[slot_count] = self_slot_off;
    is_float_arg[slot_count] = 0;
    arg_types[slot_count] = decl->param_count > 0
        ? decl->param_types[0] : type_make_pointer(TYPE_STRUCT);
    slot_count++;

    for (int i = 0; i < arg_count; i++) {
        ASTNode *arg = args[i];
        int is_str = expr_is_string(fc, arg);
        VarType at = expr_type(fc, arg);
        VarType expected_type = (i + 1) < decl->param_count
            ? decl->param_types[i + 1] : at;
        int pass_in_xmm = is_float_type(expected_type) &&
            (is_float_type(at) || type_is_integer(at));
        char nm[64];

        if (param_is_struct_value(decl, i + 1)) {
            const char *expected_struct = decl->param_struct_names[i + 1];
            const char *actual_struct = expr_struct_name(fc, arg);
            if (actual_struct && strcmp(actual_struct, expected_struct) != 0) {
                char msg[192];
                snprintf(msg, sizeof(msg),
                         "struct type mismatch in argument %d: expected '%s', got '%s'",
                         i + 1, expected_struct, actual_struct);
                codegen_error(msg);
            }
            snprintf(nm, sizeof(nm), "%s%d_%d_s", tmp_prefix, serial, i);
            int off = funcctx_add_local(fc, nm);
            gen_struct_base(cb, fc, arg);
            buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", off);

            slot_offsets[slot_count] = off;
            is_float_arg[slot_count] = 0;
            arg_types[slot_count] = TYPE_STRUCT;
            slot_count++;
            continue;
        }

        if (is_str) {
            snprintf(nm, sizeof(nm), "%s%d_%d_p", tmp_prefix, serial, i);
            int off_p = funcctx_add_local(fc, nm);
            snprintf(nm, sizeof(nm), "%s%d_%d_l", tmp_prefix, serial, i);
            int off_l = funcctx_add_local(fc, nm);

            gen_expr(cb, fc, arg);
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
        } else if (pass_in_xmm) {
            int is_f64 = (expected_type == TYPE_F64);
            snprintf(nm, sizeof(nm), "%s%d_%d", tmp_prefix, serial, i);
            int off = funcctx_add_local_typed(fc, nm, expected_type);

            gen_expr(cb, fc, arg);
            emit_call_arg_conversion(cb, at, expected_type);
            if (is_f64)
                buf_appendf(cb, "    movsd qword ptr [rbp %d], xmm0\n", off);
            else
                buf_appendf(cb, "    movss dword ptr [rbp %d], xmm0\n", off);

            slot_offsets[slot_count] = off;
            is_float_arg[slot_count] = 1;
            arg_types[slot_count] = expected_type;
            slot_count++;
        } else {
            snprintf(nm, sizeof(nm), "%s%d_%d", tmp_prefix, serial, i);
            int off = funcctx_add_local(fc, nm);

            gen_expr(cb, fc, arg);
            emit_call_arg_conversion(cb, at, expected_type);
            buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", off);

            slot_offsets[slot_count] = off;
            is_float_arg[slot_count] = 0;
            arg_types[slot_count] = expected_type;
            slot_count++;
        }
    }

    const char *gp_regs[] = {"rcx", "rdx", "r8", "r9"};
    const char *xmm_regs[] = {"xmm0", "xmm1", "xmm2", "xmm3"};
    int spill_slots[32];
    int spill_count = 0;
    int gp_idx = 0;
    int xmm_idx = 0;

    for (int s = 0; s < slot_count; s++) {
        if (is_float_arg[s]) {
            if (xmm_idx < 4)
                xmm_idx++;
            else
                spill_slots[spill_count++] = s;
        } else {
            if (gp_idx < 4)
                gp_idx++;
            else
                spill_slots[spill_count++] = s;
        }
    }

    /* Windows x64：第 5 个及之后的参数由调用者放在 [rsp+32] 起的栈槽中 */
    int need_bytes = 32 + spill_count * 8;
    int call_stack_bytes = (need_bytes + 15) & ~15;
    buf_appendf(cb, "    sub rsp, %d\n", call_stack_bytes);
    for (int k = 0; k < spill_count; k++) {
        int s = spill_slots[k];
        buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", slot_offsets[s]);
        buf_appendf(cb, "    mov qword ptr [rsp + %d], rax\n", 32 + k * 8);
    }

    gp_idx = 0;
    xmm_idx = 0;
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

    {
        char cname[128];
        emit_func_name(decl, cname, sizeof(cname));
        buf_appendf(cb, "    call %s\n", cname);
    }
    buf_appendf(cb, "    add rsp, %d\n", call_stack_bytes);

    if (sret_off)
        buf_appendf(cb, "    lea rax, [rbp %d]\n", sret_off);
}

static int expr_is_float(FuncCtx *fc, ASTNode *node) {
    return is_float_type(expr_type(fc, node));
}

static int expr_is_f64(FuncCtx *fc, ASTNode *node) {
    return expr_type(fc, node) == TYPE_F64;
}

/* ---- emit a variable reference (load value, or address for arrays) ---- */
static void emit_load_ident(CodeBuf *cb, FuncCtx *fc, const char *name) {
    if (is_enum_constant(name)) {
        buf_appendf(cb, "    mov eax, %d\n", get_enum_constant_value(name));
        return;
    }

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
        } else if (is_1byte_type(v->var_type) ||
                   is_2byte_type(v->var_type)) {
            char addr[48];
            snprintf(addr, sizeof(addr), "[rbp %d]", v->offset);
            emit_load_narrow_typed(cb, v->var_type, addr);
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
            else if (is_1byte_type(gvt) || is_2byte_type(gvt))
                emit_load_narrow_typed(cb, gvt, "[rdx]");
            else                          buf_append(cb, "    mov eax, dword ptr [rdx]\n");
        } else {
            if (is_64bit_type(gvt))      buf_appendf(cb, "    mov rax, qword ptr [rip + %s]\n", gname);
            else if (is_1byte_type(gvt) || is_2byte_type(gvt)) {
                char addr[160];
                snprintf(addr, sizeof(addr), "[rip + %s]", gname);
                emit_load_narrow_typed(cb, gvt, addr);
            } else                          buf_appendf(cb, "    mov eax, dword ptr [rip + %s]\n", gname);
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

    VarType element_type = v ? v->var_type : find_global_array_type(name);
    int element_size = type_size(element_type);
    emit_array_base(cb, fc, name);
    buf_appendf(cb, "    mov ecx, dword ptr [rbp %d]\n", index_offset);
    if (element_size != 1)
        buf_appendf(cb, "    imul rcx, %d\n", element_size);
    if (is_float_type(element_type)) {
        if (element_type == TYPE_F64)
            buf_append(cb, "    movsd qword ptr [rdx + rcx], xmm0\n");
        else
            buf_append(cb, "    movss dword ptr [rdx + rcx], xmm0\n");
    } else if (type_is_pointer(element_type) || is_64bit_type(element_type))
        buf_append(cb, "    mov qword ptr [rdx + rcx], rax\n");
    else if (is_1byte_type(element_type))
        buf_append(cb, "    mov byte ptr [rdx + rcx], al\n");
    else if (is_2byte_type(element_type))
        buf_append(cb, "    mov word ptr [rdx + rcx], ax\n");
    else
        buf_append(cb, "    mov dword ptr [rdx + rcx], eax\n");
}

/* ---- emit load from array element ---- */
static void emit_load_array(CodeBuf *cb, FuncCtx *fc, const char *name, int index_offset) {
    LocalVar *v = funcctx_find_var(fc, name);
    int is_str = (v && v->is_string) || (!v && is_global_string(name));

    emit_array_base(cb, fc, name);
    buf_appendf(cb, "    mov ecx, dword ptr [rbp %d]\n", index_offset);
    if (is_str)
        buf_append(cb, "    movzx eax, byte ptr [rdx + rcx]\n");
    else {
        VarType element_type = v ? v->var_type : find_global_array_type(name);
        int element_size = type_size(element_type);
        if (element_size != 1)
            buf_appendf(cb, "    imul rcx, %d\n", element_size);
        if (is_float_type(element_type)) {
            if (element_type == TYPE_F64)
                buf_append(cb, "    movsd xmm0, qword ptr [rdx + rcx]\n");
            else
                buf_append(cb, "    movss xmm0, dword ptr [rdx + rcx]\n");
        } else if (type_is_pointer(element_type) || is_64bit_type(element_type))
            buf_append(cb, "    mov rax, qword ptr [rdx + rcx]\n");
        else if (is_1byte_type(element_type) || is_2byte_type(element_type))
            emit_load_narrow_typed(cb, element_type, "[rdx + rcx]");
        else
            buf_append(cb, "    mov eax, dword ptr [rdx + rcx]\n");
    }
}

static void emit_address_ident(CodeBuf *cb, FuncCtx *fc, const char *name) {
    LocalVar *v = funcctx_find_var(fc, name);
    char gname[128];
    if (v) {
        if (v->is_array) {
            emit_array_base(cb, fc, name);
            buf_append(cb, "    mov rax, rdx\n");
        } else {
            buf_appendf(cb, "    lea rax, [rbp %d]\n", v->offset);
        }
        return;
    }
    if (is_global_array(name)) {
        emit_global_name(name, gname, sizeof(gname));
        emit_symbol_lea(cb, "rax", gname);
        return;
    }
    emit_global_name(name, gname, sizeof(gname));
    emit_symbol_lea(cb, "rax", gname);
}

static void emit_load_indirect(CodeBuf *cb, VarType type) {
    if (!type_is_pointer(type) && type == TYPE_VOID) {
        codegen_error("cannot dereference pointer(void)");
        buf_append(cb, "    ud2\n");
    } else if (type == TYPE_STRING) {
        buf_append(cb, "    mov r11, rax\n");
        buf_append(cb, "    mov rax, qword ptr [r11]\n");
        buf_append(cb, "    mov rdx, qword ptr [r11 + 8]\n");
    } else if (is_float_type(type)) {
        buf_append(cb, "    mov r11, rax\n");
        if (type == TYPE_F64)
            buf_append(cb, "    movsd xmm0, qword ptr [r11]\n");
        else
            buf_append(cb, "    movss xmm0, dword ptr [r11]\n");
    } else if (type_is_pointer(type) || is_64bit_type(type)) {
        buf_append(cb, "    mov rax, qword ptr [rax]\n");
    } else if (is_1byte_type(type) || is_2byte_type(type)) {
        emit_load_narrow_typed(cb, type, "[rax]");
    } else {
        buf_append(cb, "    mov eax, dword ptr [rax]\n");
    }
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
        case AST_NUMBER: {
            /* 统一输出十进制，避免 MASM 不认识 0x / 0b 前缀 */
            long long value = parse_int_literal(node->value);
            if (value > 2147483647LL || value < -2147483648LL)
                buf_appendf(cb, "    mov rax, %lld\n", value);
            else
                buf_appendf(cb, "    mov eax, %lld\n", value);
            break;
        }

        case AST_ENUM_VARIANT: {
            int val = enum_registry_variant_value(node->enum_name, node->value);
            buf_appendf(cb, "    mov eax, %d\n", val);
            break;
        }

        case AST_NULL:
            buf_append(cb, "    xor eax, eax\n");
            break;

        case AST_CAST: {
            VarType source_type = expr_type(fc, node->expr);
            int source_is_enum = (source_type == TYPE_ENUM);
            int source_is_float = is_float_type(source_type);
            int source_is_int = type_is_integer(source_type) || source_is_enum;
            int source_is_ptr = type_is_pointer(source_type);
            int target_is_int = type_is_integer(node->var_type);
            int target_is_ptr = type_is_pointer(node->var_type);
            if (source_is_enum && !target_is_int) {
                codegen_error("enum values can only be cast to an integer type");
            }
            if (!((source_is_ptr && (target_is_ptr || target_is_int)) ||
                  (source_is_int && (target_is_ptr || target_is_int)) ||
                  (source_is_float && target_is_int))) {
                codegen_error("cast requires a pointer or integer source and "
                              "target type, or a floating-point source and an "
                              "integer target type");
            }
            gen_expr(cb, fc, node->expr);
            if (source_is_float && target_is_int) {
                emit_float_to_integer_cast(cb, source_type, node->var_type);
            } else if (source_is_int && target_is_int) {
                /* enum 值为 4 字节有符号整数，按 i32 处理 */
                emit_integer_cast_conversion(
                    cb, source_is_enum ? TYPE_I32 : source_type, node->var_type);
            } else if (source_is_ptr && target_is_int) {
                int size = type_size(node->var_type);
                if (size == 1)
                    buf_append(cb, is_signed_integer_type(node->var_type)
                                       ? "    movsx rax, al\n"
                                       : "    movzx eax, al\n");
                else if (size == 2)
                    buf_append(cb, is_signed_integer_type(node->var_type)
                                       ? "    movsx rax, ax\n"
                                       : "    movzx eax, ax\n");
                else if (size == 4)
                    buf_append(cb, is_signed_integer_type(node->var_type)
                                       ? "    movsxd rax, eax\n"
                                       : "    mov eax, eax\n");
            } else if (source_is_int && target_is_ptr) {
                emit_integer_extension(cb, source_type);
            }
            break;
        }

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

        case AST_FIELD_ACCESS: {
            const char *obj_struct = expr_struct_name(fc, node->field_object);
            int off = obj_struct
                ? struct_registry_field_offset(obj_struct, node->field_name) : -1;
            if (off < 0) {
                codegen_error("unknown field in field access");
                buf_append(cb, "    xor eax, eax\n");
                break;
            }
            VarType ft = struct_registry_field_type(obj_struct, node->field_name);
            gen_struct_base(cb, fc, node->field_object);
            if (ft == TYPE_STRUCT) {
                /* 结构体字段：返回其地址，供后续字段访问/整体拷贝使用 */
                buf_appendf(cb, "    add rax, %d\n", off);
            } else if (ft == TYPE_STRING) {
                buf_appendf(cb, "    mov rdx, qword ptr [rax + %d]\n", off + 8);
                buf_appendf(cb, "    mov rax, qword ptr [rax + %d]\n", off);
            } else if (is_float_type(ft)) {
                if (ft == TYPE_F64)
                    buf_appendf(cb, "    movsd xmm0, qword ptr [rax + %d]\n", off);
                else
                    buf_appendf(cb, "    movss xmm0, dword ptr [rax + %d]\n", off);
            } else if (type_is_pointer(ft) || is_64bit_type(ft)) {
                buf_appendf(cb, "    mov rax, qword ptr [rax + %d]\n", off);
            } else if (is_1byte_type(ft) || is_2byte_type(ft)) {
                char addr[48];
                snprintf(addr, sizeof(addr), "[rax + %d]", off);
                emit_load_narrow_typed(cb, ft, addr);
            } else {
                buf_appendf(cb, "    mov eax, dword ptr [rax + %d]\n", off);
            }
            break;
        }

        case AST_METHOD_CALL: {
            ASTNode *decl = resolve_method_call(fc, node);
            if (!decl) break;
            char nm[64];
            snprintf(nm, sizeof(nm), "__self_%d", g_call_tmp_serial);
            int self_off = funcctx_add_local(fc, nm);
            gen_struct_base(cb, fc, node->receiver);
            buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", self_off);
            emit_method_call_with_self(cb, fc, decl, self_off, node->args,
                                       node->arg_count, "__marg_");
            break;
        }

        case AST_NEW: {
            const char *cls = node->new_class_name;
            int sz = struct_registry_total_size(cls);
            if (sz <= 0) {
                codegen_error("new on unknown class");
                buf_append(cb, "    xor eax, eax\n");
                break;
            }

            char nm[64];
            snprintf(nm, sizeof(nm), "__new_%d", g_call_tmp_serial++);
            int off = funcctx_add_local_typed(fc, nm, type_make_pointer(TYPE_STRUCT));

            /* malloc(sz) */
            buf_appendf(cb, "    mov rcx, %d\n", sz);
            buf_append(cb, "    sub rsp, 32\n");
            buf_append(cb, "    call malloc\n");
            buf_append(cb, "    add rsp, 32\n");
            buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", off);

            /* 清零分配到的内存（malloc 不保证返回零值内存） */
            int lz = funcctx_new_label(fc);
            buf_append(cb, "    mov r11, rax\n");
            buf_appendf(cb, "    mov rcx, %d\n", sz);
            buf_append(cb, "    xor edx, edx\n");
            buf_appendf(cb, "matum_L%d:\n", lz);
            buf_append(cb, "    mov byte ptr [r11], dl\n");
            buf_append(cb, "    inc r11\n");
            buf_append(cb, "    dec rcx\n");
            buf_appendf(cb, "    jnz matum_L%d\n", lz);

            /* 写了 () 时，若类定义了 init 则自动以新对象为 self 调用：init(self, args...) */
            if (node->new_has_parens) {
                ASTNode *init_decl = find_method_decl(cls, "init");
                if (init_decl) {
                    if (node->new_arg_count != init_decl->param_count - 1) {
                        codegen_error("wrong number of arguments to new");
                    } else {
                        snprintf(nm, sizeof(nm), "__nself_%d", g_call_tmp_serial++);
                        int self_off = funcctx_add_local_typed(
                            fc, nm, type_make_pointer(TYPE_STRUCT));
                        buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", off);
                        buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", self_off);
                        emit_method_call_with_self(cb, fc, init_decl, self_off,
                                                   node->new_args, node->new_arg_count,
                                                   "__narg_");
                    }
                } else if (node->new_arg_count > 0) {
                    codegen_error("class has no init method to accept constructor arguments");
                }
            }

            buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", off);
            break;
        }

        case AST_BINARY: {
            const char *op = node->binary_op;
            VarType left_type = expr_type(fc, node->left);
            VarType right_type = expr_type(fc, node->right);
            int left_pointer = type_is_pointer(left_type);
            int right_pointer = type_is_pointer(right_type);

            if (node->left->type == AST_ENUM_VARIANT || node->right->type == AST_ENUM_VARIANT) {
                if (strcmp(op, "==") != 0 && strcmp(op, "!=") != 0) {
                    codegen_error("enum variants cannot be used in arithmetic");
                    buf_append(cb, "    ud2\n");
                    break;
                }
            }

            if (left_pointer || right_pointer) {
                int is_comparison = strcmp(op, "==") == 0 || strcmp(op, "!=") == 0;
                if (is_comparison) {
                    int null_comparison =
                        (node->left->type == AST_NULL && right_pointer) ||
                        (node->right->type == AST_NULL && left_pointer);
                    if (!left_pointer || !right_pointer || left_type != right_type) {
                        if (!null_comparison)
                            codegen_error("pointer equality requires matching pointer types (or null)");
                    }
                    gen_expr(cb, fc, node->left);
                    buf_append(cb, "    push rax\n");
                    gen_expr(cb, fc, node->right);
                    buf_append(cb, "    pop rcx\n");
                    buf_append(cb, "    cmp rcx, rax\n");
                    buf_append(cb, strcmp(op, "==") == 0
                                       ? "    sete al\n    movzx eax, al\n"
                                       : "    setne al\n    movzx eax, al\n");
                    break;
                }

                if (strcmp(op, "+") == 0 &&
                    ((left_pointer && type_is_integer(right_type)) ||
                     (right_pointer && type_is_integer(left_type)))) {
                    VarType pointer_type = left_pointer ? left_type : right_type;
                    VarType pointee = type_pointee(pointer_type);
                    int scale = type_size(pointee);
                    if (pointee == TYPE_VOID || scale == 0) {
                        codegen_error("pointer arithmetic is not allowed for pointer(void)");
                        buf_append(cb, "    ud2\n");
                        break;
                    }
                    if (left_pointer) {
                        gen_expr(cb, fc, node->left);
                        buf_append(cb, "    push rax\n");
                        gen_expr(cb, fc, node->right);
                        emit_integer_extension(cb, right_type);
                        if (scale != 1)
                            buf_appendf(cb, "    imul rax, %d\n", scale);
                        buf_append(cb, "    pop rcx\n    add rcx, rax\n    mov rax, rcx\n");
                    } else {
                        gen_expr(cb, fc, node->left);
                        emit_integer_extension(cb, left_type);
                        buf_append(cb, "    push rax\n");
                        gen_expr(cb, fc, node->right);
                        buf_append(cb, "    pop rcx\n");
                        if (scale != 1)
                            buf_appendf(cb, "    imul rcx, %d\n", scale);
                        buf_append(cb, "    add rax, rcx\n");
                    }
                    break;
                }

                if (strcmp(op, "-") == 0 && left_pointer &&
                    type_is_integer(right_type)) {
                    VarType pointee = type_pointee(left_type);
                    int scale = type_size(pointee);
                    if (pointee == TYPE_VOID || scale == 0) {
                        codegen_error("pointer arithmetic is not allowed for pointer(void)");
                        buf_append(cb, "    ud2\n");
                        break;
                    }
                    gen_expr(cb, fc, node->left);
                    buf_append(cb, "    push rax\n");
                    gen_expr(cb, fc, node->right);
                    emit_integer_extension(cb, right_type);
                    if (scale != 1)
                        buf_appendf(cb, "    imul rax, %d\n", scale);
                    buf_append(cb, "    mov rcx, rax\n    pop rax\n    sub rax, rcx\n");
                    break;
                }

                if (strcmp(op, "-") == 0 && left_pointer && right_pointer) {
                    VarType pointee = type_pointee(left_type);
                    int scale = type_size(pointee);
                    if (left_type != right_type || pointee == TYPE_VOID || scale == 0) {
                        codegen_error("pointer subtraction requires matching non-void pointer types");
                        buf_append(cb, "    ud2\n");
                        break;
                    }
                    gen_expr(cb, fc, node->left);
                    buf_append(cb, "    push rax\n");
                    gen_expr(cb, fc, node->right);
                    buf_append(cb, "    mov rcx, rax\n    pop rax\n    sub rax, rcx\n");
                    if (scale != 1)
                        buf_appendf(cb, "    mov rcx, %d\n    cqo\n    idiv rcx\n", scale);
                    break;
                }

                codegen_error("unsupported pointer operation");
                buf_append(cb, "    ud2\n");
                break;
            }

            /* 是否浮点路径取决于操作数而非节点自身类型：
             * 比较/逻辑运算的节点类型是整型，但操作数可能是浮点 */
            int is_fp = expr_is_float(fc, node->left) ||
                        expr_is_float(fc, node->right);
            VarType ft = expr_type(fc, node);
            int is_f64 = is_fp
                ? (expr_is_f64(fc, node->left) || expr_is_f64(fc, node->right))
                : (ft == TYPE_F64);

            if (is_fp && (strcmp(op, "&") == 0 || strcmp(op, "|") == 0 ||
                          strcmp(op, "^") == 0 || strcmp(op, "<<") == 0 ||
                          strcmp(op, ">>") == 0 || strcmp(op, "~") == 0)) {
                codegen_error("bitwise operations are not supported for floating point types");
                buf_append(cb, "    ud2\n");
                break;
            }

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
                    buf_append(cb, emit_truth_test(fc, node->left));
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
                    buf_append(cb, emit_truth_test(fc, node->right));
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
                    buf_append(cb, emit_truth_test(fc, node->left));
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
                    buf_append(cb, emit_truth_test(fc, node->right));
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
                    emit_to_float_conversion(cb, expr_type(fc, node->left),
                                             is_f64 ? TYPE_F64 : TYPE_F32);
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
                    emit_to_float_conversion(cb, expr_type(fc, node->right),
                                             is_f64 ? TYPE_F64 : TYPE_F32);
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
                    /* unordered（含 NaN）时 ZF=1、PF=1，需排除 PF 才算相等 */
                    buf_append(cb, "    sete al\n");
                    buf_append(cb, "    setnp ah\n");
                    buf_append(cb, "    and al, ah\n");
                    buf_append(cb, "    movzx eax, al\n");
                    break;
                } else if (strcmp(op, "!=") == 0) {
                    if (is_f64) buf_append(cb, "    ucomisd xmm1, xmm0\n");
                    else        buf_append(cb, "    ucomiss xmm1, xmm0\n");
                    /* 不相等或 unordered（NaN 不等于任何值，含自身） */
                    buf_append(cb, "    setne al\n");
                    buf_append(cb, "    setp ah\n");
                    buf_append(cb, "    or al, ah\n");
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

            /* normal integer binary op: left → push, right → eax/rax, pop → ecx/rcx, op */
            int wide = is_64bit_type(ft);
            int is_shift = strcmp(op, "<<") == 0 || strcmp(op, ">>") == 0;
            int unsigned_op;
            if (is_shift)
                /* 移位结果的无符号性只取决于左操作数 */
                unsigned_op = is_64bit_type(left_type)
                    ? is_unsigned_64_type(left_type)
                    : is_unsigned_32_type(left_type);
            else if (wide)
                unsigned_op =
                    (is_64bit_type(left_type) && is_unsigned_64_type(left_type)) ||
                    (is_64bit_type(right_type) && is_unsigned_64_type(right_type));
            else
                unsigned_op = is_unsigned_32_type(left_type) ||
                              is_unsigned_32_type(right_type);

            gen_expr(cb, fc, node->left);
            if (wide)
                emit_integer_extension(cb, left_type);
            buf_append(cb, "    push rax\n");
            gen_expr(cb, fc, node->right);
            if (wide)
                emit_integer_extension(cb, right_type);
            buf_append(cb, "    pop rcx\n");

            if (wide) {
                if (strcmp(op, "+") == 0) {
                    buf_append(cb, "    add rax, rcx\n");
                } else if (strcmp(op, "-") == 0) {
                    buf_append(cb, "    xchg rax, rcx\n");
                    buf_append(cb, "    sub rax, rcx\n");
                } else if (strcmp(op, "*") == 0) {
                    buf_append(cb, "    imul rax, rcx\n");
                } else if (strcmp(op, "/") == 0) {
                    buf_append(cb, "    xchg rax, rcx\n");
                    if (unsigned_op) {
                        buf_append(cb, "    xor edx, edx\n");
                        buf_append(cb, "    div rcx\n");
                    } else {
                        buf_append(cb, "    cqo\n");
                        buf_append(cb, "    idiv rcx\n");
                    }
                } else if (strcmp(op, "%") == 0) {
                    buf_append(cb, "    xchg rax, rcx\n");
                    if (unsigned_op) {
                        buf_append(cb, "    xor edx, edx\n");
                        buf_append(cb, "    div rcx\n");
                    } else {
                        buf_append(cb, "    cqo\n");
                        buf_append(cb, "    idiv rcx\n");
                    }
                    buf_append(cb, "    mov rax, rdx\n");
                } else if (strcmp(op, "==") == 0) {
                    buf_append(cb, "    cmp rcx, rax\n");
                    buf_append(cb, "    sete al\n");
                    buf_append(cb, "    movzx eax, al\n");
                } else if (strcmp(op, "!=") == 0) {
                    buf_append(cb, "    cmp rcx, rax\n");
                    buf_append(cb, "    setne al\n");
                    buf_append(cb, "    movzx eax, al\n");
                } else if (strcmp(op, "<") == 0) {
                    buf_append(cb, "    cmp rcx, rax\n");
                    buf_append(cb, unsigned_op ? "    setb al\n" : "    setl al\n");
                    buf_append(cb, "    movzx eax, al\n");
                } else if (strcmp(op, "<=") == 0) {
                    buf_append(cb, "    cmp rcx, rax\n");
                    buf_append(cb, unsigned_op ? "    setbe al\n" : "    setle al\n");
                    buf_append(cb, "    movzx eax, al\n");
                } else if (strcmp(op, ">") == 0) {
                    buf_append(cb, "    cmp rcx, rax\n");
                    buf_append(cb, unsigned_op ? "    seta al\n" : "    setg al\n");
                    buf_append(cb, "    movzx eax, al\n");
                } else if (strcmp(op, ">=") == 0) {
                    buf_append(cb, "    cmp rcx, rax\n");
                    buf_append(cb, unsigned_op ? "    setae al\n" : "    setge al\n");
                    buf_append(cb, "    movzx eax, al\n");
                } else if (strcmp(op, "<<") == 0) {
                    buf_append(cb, "    xchg rax, rcx\n");
                    buf_append(cb, "    shl rax, cl\n");
                } else if (strcmp(op, ">>") == 0) {
                    buf_append(cb, "    xchg rax, rcx\n");
                    buf_append(cb, unsigned_op ? "    shr rax, cl\n" : "    sar rax, cl\n");
                } else if (strcmp(op, "&") == 0) {
                    buf_append(cb, "    and rax, rcx\n");
                } else if (strcmp(op, "|") == 0) {
                    buf_append(cb, "    or rax, rcx\n");
                } else if (strcmp(op, "^") == 0) {
                    buf_append(cb, "    xor rax, rcx\n");
                }
                break;
            }

            if (strcmp(op, "+") == 0) {
                buf_append(cb, "    add eax, ecx\n");
            } else if (strcmp(op, "-") == 0) {
                buf_append(cb, "    xchg eax, ecx\n");
                buf_append(cb, "    sub eax, ecx\n");
            } else if (strcmp(op, "*") == 0) {
                buf_append(cb, "    imul eax, ecx\n");
            } else if (strcmp(op, "/") == 0) {
                buf_append(cb, "    xchg eax, ecx\n");
                if (unsigned_op) {
                    buf_append(cb, "    xor edx, edx\n");
                    buf_append(cb, "    div ecx\n");
                } else {
                    buf_append(cb, "    cdq\n");
                    buf_append(cb, "    idiv ecx\n");
                }
            } else if (strcmp(op, "%") == 0) {
                buf_append(cb, "    xchg eax, ecx\n");
                if (unsigned_op) {
                    buf_append(cb, "    xor edx, edx\n");
                    buf_append(cb, "    div ecx\n");
                } else {
                    buf_append(cb, "    cdq\n");
                    buf_append(cb, "    idiv ecx\n");
                }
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
                buf_append(cb, unsigned_op ? "    setb al\n" : "    setl al\n");
                buf_append(cb, "    movzx eax, al\n");
            } else if (strcmp(op, "<=") == 0) {
                buf_append(cb, "    cmp ecx, eax\n");
                buf_append(cb, unsigned_op ? "    setbe al\n" : "    setle al\n");
                buf_append(cb, "    movzx eax, al\n");
            } else if (strcmp(op, ">") == 0) {
                buf_append(cb, "    cmp ecx, eax\n");
                buf_append(cb, unsigned_op ? "    seta al\n" : "    setg al\n");
                buf_append(cb, "    movzx eax, al\n");
            } else if (strcmp(op, ">=") == 0) {
                buf_append(cb, "    cmp ecx, eax\n");
                buf_append(cb, unsigned_op ? "    setae al\n" : "    setge al\n");
                buf_append(cb, "    movzx eax, al\n");
            } else if (strcmp(op, "<<") == 0) {
                buf_append(cb, "    xchg eax, ecx\n");
                buf_append(cb, "    shl eax, cl\n");
            } else if (strcmp(op, ">>") == 0) {
                buf_append(cb, "    xchg eax, ecx\n");
                buf_append(cb, unsigned_op ? "    shr eax, cl\n"
                                           : "    sar eax, cl\n");
            } else if (strcmp(op, "&") == 0) {
                buf_append(cb, "    and eax, ecx\n");
            } else if (strcmp(op, "|") == 0) {
                buf_append(cb, "    or eax, ecx\n");
            } else if (strcmp(op, "^") == 0) {
                buf_append(cb, "    xor eax, ecx\n");
            }
            break;
        }

        case AST_UNARY: {
            if (strcmp(node->unary_op, "address") == 0) {
                ASTNode *operand = node->unary_expr;
                if (operand->type == AST_IDENT) {
                    emit_address_ident(cb, fc, operand->value);
                } else if (operand->type == AST_ARRAY_ACCESS) {
                    char nm[64];
                    snprintf(nm, sizeof(nm), "__address_idx_%d", g_arr_tmp_serial++);
                    int idx_off = funcctx_add_local(fc, nm);
                    gen_expr(cb, fc, operand->array_access_index);
                    emit_store_local(cb, fc, nm);
                    emit_array_base(cb, fc, operand->array_access_name);
                    VarType element_type = expr_type(fc, operand);
                    int element_size = type_size(element_type);
                    buf_appendf(cb, "    mov ecx, dword ptr [rbp %d]\n", idx_off);
                    if (element_size != 1)
                        buf_appendf(cb, "    imul rcx, %d\n", element_size);
                    buf_append(cb, "    add rdx, rcx\n    mov rax, rdx\n");
                } else {
                    codegen_error("address() requires a variable or array element");
                    buf_append(cb, "    xor eax, eax\n");
                }
                break;
            }
            if (strcmp(node->unary_op, "dereference") == 0) {
                VarType pointer_type = expr_type(fc, node->unary_expr);
                if (!type_is_pointer(pointer_type)) {
                    fprintf(stderr, "codegen error: dereference() requires a pointer, got %s\n",
                            var_type_name(pointer_type));
                    g_codegen_error = 1;
                    buf_append(cb, "    ud2\n");
                    break;
                }
                gen_expr(cb, fc, node->unary_expr);
                emit_load_indirect(cb, type_pointee(pointer_type));
                break;
            }
            int is_fp = expr_is_float(fc, node->unary_expr);
            int wide = is_64bit_type(expr_type(fc, node->unary_expr));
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
                    buf_append(cb, wide ? "    neg rax\n" : "    neg eax\n");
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
                    buf_append(cb, wide ? "    test rax, rax\n" : "    test eax, eax\n");
                    buf_append(cb, "    sete al\n");
                    buf_append(cb, "    movzx eax, al\n");
                }
            } else if (strcmp(node->unary_op, "~") == 0) {
                if (is_fp) {
                    codegen_error("bitwise NOT (~) is not supported for floating point types");
                } else {
                    buf_append(cb, wide ? "    not rax\n" : "    not eax\n");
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

            ASTNode *decl = resolve_function_call(fc, node);
            if (!decl && strcmp(node->call_name, "read_file_arg") != 0)
                break;

            int nargs = node->arg_count;
            int slot_offsets[32];
            int is_float_arg[32];
            VarType arg_types[32];
            int slot_count = 0;
            int serial = g_call_tmp_serial++;
            int sret_off = 0;

            if (decl && decl->type == AST_EXTERN_DECL && decl->is_extern_decl &&
                (decl->func_ret_type == TYPE_STRUCT ||
                 decl->ret_struct_name)) {
                codegen_error("struct by value is not supported for extern functions");
            }

            /* 结构体返回值：调用者提供隐藏缓冲区，其地址作为第 0 个 GP 参数 */
            if (decl && decl->func_ret_type == TYPE_STRUCT &&
                decl->ret_struct_name && decl->ret_struct_name[0]) {
                char nm[64];
                snprintf(nm, sizeof(nm), "__sret_%d", serial);
                sret_off = funcctx_add_local_typed_named(fc, nm, TYPE_STRUCT,
                                                         decl->ret_struct_name);
                snprintf(nm, sizeof(nm), "__sret_ptr_%d", serial);
                int ptr_off = funcctx_add_local(fc, nm);
                buf_appendf(cb, "    lea rax, [rbp %d]\n", sret_off);
                buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", ptr_off);
                slot_offsets[slot_count] = ptr_off;
                is_float_arg[slot_count] = 0;
                arg_types[slot_count] = TYPE_STRUCT;
                slot_count++;
            }

            for (int i = 0; i < nargs; i++) {
                int is_str = expr_is_string(fc, node->args[i]);
                VarType at = expr_type(fc, node->args[i]);
                VarType expected_type = decl && i < decl->param_count
                    ? decl->param_types[i] : at;
                int pass_in_xmm = is_float_type(expected_type) &&
                    (is_float_type(at) || type_is_integer(at));
                char nm[64];

                if (param_is_struct_value(decl, i)) {
                    const char *expected_struct = decl->param_struct_names[i];
                    const char *actual_struct = expr_struct_name(fc, node->args[i]);
                    if (actual_struct &&
                        strcmp(actual_struct, expected_struct) != 0) {
                        char msg[192];
                        snprintf(msg, sizeof(msg),
                                 "struct type mismatch in argument %d: expected '%s', got '%s'",
                                 i + 1, expected_struct, actual_struct);
                        codegen_error(msg);
                    }
                    snprintf(nm, sizeof(nm), "__carg_%d_%d_s", serial, i);
                    int off = funcctx_add_local(fc, nm);
                    gen_struct_base(cb, fc, node->args[i]);
                    buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", off);

                    slot_offsets[slot_count] = off;
                    is_float_arg[slot_count] = 0;
                    arg_types[slot_count] = TYPE_STRUCT;
                    slot_count++;
                    continue;
                }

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
                } else if (pass_in_xmm) {
                    int is_f64 = (expected_type == TYPE_F64);
                    snprintf(nm, sizeof(nm), "__carg_%d_%d", serial, i);
                    int off = funcctx_add_local_typed(fc, nm, expected_type);

                    gen_expr(cb, fc, node->args[i]);
                    emit_call_arg_conversion(cb, at, expected_type);
                    if (is_f64)
                        buf_appendf(cb, "    movsd qword ptr [rbp %d], xmm0\n", off);
                    else
                        buf_appendf(cb, "    movss dword ptr [rbp %d], xmm0\n", off);

                    slot_offsets[slot_count] = off;
                    is_float_arg[slot_count] = 1;
                    arg_types[slot_count] = expected_type;
                    slot_count++;
                } else {
                    snprintf(nm, sizeof(nm), "__carg_%d_%d", serial, i);
                    int off = funcctx_add_local(fc, nm);

                    gen_expr(cb, fc, node->args[i]);
                    emit_call_arg_conversion(cb, at, expected_type);
                    buf_appendf(cb, "    mov qword ptr [rbp %d], rax\n", off);

                    slot_offsets[slot_count] = off;
                    is_float_arg[slot_count] = 0;
                    arg_types[slot_count] = expected_type;
                    slot_count++;
                }
            }

            const char *gp_regs[] = {"rcx", "rdx", "r8", "r9"};
            const char *xmm_regs[] = {"xmm0", "xmm1", "xmm2", "xmm3"};
            int gp_idx = 0;
            int xmm_idx = 0;
            int spill_slots[32];
            int spill_count = 0;

            for (int s = 0; s < slot_count; s++) {
                if (is_float_arg[s]) {
                    if (xmm_idx < 4)
                        xmm_idx++;
                    else
                        spill_slots[spill_count++] = s;
                } else {
                    if (gp_idx < 4)
                        gp_idx++;
                    else
                        spill_slots[spill_count++] = s;
                }
            }

            /* Windows x64：第 5 个及之后的参数由调用者放在 [rsp+32] 起的栈槽中 */
            int need_bytes = 32 + spill_count * 8;
            int call_stack_bytes = (need_bytes + 15) & ~15;   /* 保持 16 字节对齐 */
            buf_appendf(cb, "    sub rsp, %d\n", call_stack_bytes);
            for (int k = 0; k < spill_count; k++) {
                int s = spill_slots[k];
                buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n", slot_offsets[s]);
                buf_appendf(cb, "    mov qword ptr [rsp + %d], rax\n", 32 + k * 8);
            }

            gp_idx = 0;
            xmm_idx = 0;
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

            {
                char cname[128];
                if (decl)
                    emit_func_name(decl, cname, sizeof(cname));
                else
                    snprintf(cname, sizeof(cname), "%s", node->call_name);
                buf_appendf(cb, "    call %s\n", cname);
            }
            buf_appendf(cb, "    add rsp, %d\n", call_stack_bytes);
            if (sret_off)
                buf_appendf(cb, "    lea rax, [rbp %d]\n", sret_off);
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
                buf_append(cb, "EXTERN __argc:DWORD\n");
                buf_append(cb, "EXTERN __argv:QWORD\n");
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
                /* struct/class/enum 声明本身不产出代码，但其中的方法需要生成 */
                if (stmt->type == AST_STRUCT_DECL) {
                    for (int m = 0; m < stmt->method_count; m++)
                        gen_node(cb, fc, stmt->methods[m]);
                    continue;
                }
                if (stmt->type == AST_ENUM_DECL)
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
            fnctx.ret_type = node->func_ret_type;
            if (node->func_ret_type == TYPE_STRUCT &&
                node->ret_struct_name && node->ret_struct_name[0]) {
                /* 结构体返回值：隐藏 sret 指针（作为第 0 个 GP 参数传入） */
                fnctx.sret_offset = funcctx_add_local_typed(
                    &fnctx, "__sret", type_make_pointer(TYPE_VOID));
                snprintf(fnctx.ret_struct_name, sizeof(fnctx.ret_struct_name),
                         "%s", node->ret_struct_name);
                /* 参数按 GP 槽位对齐，隐藏指针占用第 0 个整数参数槽 */
            } else {
                fnctx.sret_offset = 0;
                fnctx.ret_struct_name[0] = '\0';
            }

            /* allocate params as local variables */
            int param_offsets[16];
            int param_slots[16];
            int slot = 0;

            for (int i = 0; i < node->param_count; i++) {
                /* 方法第 0 个参数 self 为指向所属类的指针，登记类名以便 self.field 解析 */
                const char *param_struct = (node->owner_class && i == 0)
                    ? node->owner_class
                    : (node->param_struct_names
                           ? node->param_struct_names[i] : NULL);
                int off = funcctx_add_local_typed_named(&fnctx, node->params[i]->value,
                                                        node->param_types[i], param_struct);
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
            emit_func_name(node, fname, sizeof(fname));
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
            int stack_slot = 0;  /* 溢出到调用者栈上的参数序号 */

            /* 结构体返回值：第 0 个 GP 参数是调用者提供的 sret 缓冲区地址 */
            if (fnctx.sret_offset) {
                if (gp_slot < max_param_slots) {
                    buf_appendf(&body, "    mov qword ptr [rbp %d], %s\n",
                                fnctx.sret_offset, param_regs64[gp_slot]);
                } else if (is_masm()) {
                    buf_appendf(&body,
                                "    mov rax, qword ptr [rbp + %d]\n"
                                "    mov qword ptr [rbp %d], rax\n",
                                48 + stack_slot * 8, fnctx.sret_offset);
                    stack_slot++;
                } else {
                    codegen_error("too many parameters for struct return");
                }
                gp_slot++;
            }

            for (int i = 0; i < node->param_count; i++) {
                int is_arr = node->is_array_param && node->is_array_param[i];
                int is_str = node->param_types[i] == TYPE_STRING;
                int is_flt = is_float_type(node->param_types[i]);

                /* 按值结构体形参：寄存器/栈槽中传的是源地址，复制到本函数栈槽 */
                if (param_is_struct_value(node, i)) {
                    int struct_size = struct_registry_total_size(
                        node->param_struct_names[i]);
                    if (gp_slot < max_param_slots) {
                        buf_appendf(&body, "    mov rax, %s\n",
                                    param_regs64[gp_slot]);
                    } else if (is_masm()) {
                        buf_appendf(&body, "    mov rax, qword ptr [rbp + %d]\n",
                                    48 + stack_slot * 8);
                        stack_slot++;
                    } else {
                        codegen_error("too many parameters to pass struct by value");
                        gp_slot++;
                        continue;
                    }
                    buf_appendf(&body, "    lea r11, [rbp %d]\n",
                                param_offsets[i]);
                    emit_struct_copy_regs(&body, struct_size);
                    gp_slot++;
                    continue;
                }

                if (is_flt) {
                    if (xmm_slot < 4) {
                        if (node->param_types[i] == TYPE_F64)
                            buf_appendf(&body, "    movsd qword ptr [rbp %d], %s\n",
                                        param_offsets[i], param_xmm[xmm_slot]);
                        else
                            buf_appendf(&body, "    movss dword ptr [rbp %d], %s\n",
                                        param_offsets[i], param_xmm[xmm_slot]);
                        xmm_slot++;
                    } else if (is_masm()) {
                        if (node->param_types[i] == TYPE_F64)
                            buf_appendf(&body,
                                        "    movsd xmm0, qword ptr [rbp + %d]\n"
                                        "    movsd qword ptr [rbp %d], xmm0\n",
                                        48 + stack_slot * 8, param_offsets[i]);
                        else
                            buf_appendf(&body,
                                        "    movss xmm0, dword ptr [rbp + %d]\n"
                                        "    movss dword ptr [rbp %d], xmm0\n",
                                        48 + stack_slot * 8, param_offsets[i]);
                        stack_slot++;
                    }
                    continue;
                }

                if (is_str) {
                    LocalVar *v = funcctx_find_var(&fnctx, node->params[i]->value);
                    if (gp_slot < max_param_slots) {
                        buf_appendf(&body, "    mov qword ptr [rbp %d], %s\n",
                                    param_offsets[i], param_regs64[gp_slot]);
                    } else if (is_masm()) {
                        buf_appendf(&body,
                                    "    mov rax, qword ptr [rbp + %d]\n"
                                    "    mov qword ptr [rbp %d], rax\n",
                                    48 + stack_slot * 8, param_offsets[i]);
                        stack_slot++;
                    }
                    gp_slot++;
                    if (v) {
                        if (gp_slot < max_param_slots) {
                            buf_appendf(&body, "    mov qword ptr [rbp %d], %s\n",
                                        v->len_offset, param_regs64[gp_slot]);
                        } else if (is_masm()) {
                            buf_appendf(&body,
                                        "    mov rax, qword ptr [rbp + %d]\n"
                                        "    mov qword ptr [rbp %d], rax\n",
                                        48 + stack_slot * 8, v->len_offset);
                            stack_slot++;
                        }
                        gp_slot++;
                    }
                    continue;
                }

                if (gp_slot < max_param_slots) {
                    if (is_arr || is_64bit_type(node->param_types[i])) {
                        buf_appendf(&body, "    mov qword ptr [rbp %d], %s\n",
                                    param_offsets[i], param_regs64[gp_slot]);
                    } else {
                        buf_appendf(&body, "    mov dword ptr [rbp %d], %s\n",
                                    param_offsets[i], param_regs32[gp_slot]);
                    }
                } else if (is_masm()) {
                    if (is_arr || is_64bit_type(node->param_types[i])) {
                        buf_appendf(&body,
                                    "    mov rax, qword ptr [rbp + %d]\n"
                                    "    mov qword ptr [rbp %d], rax\n",
                                    48 + stack_slot * 8, param_offsets[i]);
                    } else {
                        buf_appendf(&body,
                                    "    mov eax, dword ptr [rbp + %d]\n"
                                    "    mov dword ptr [rbp %d], eax\n",
                                    48 + stack_slot * 8, param_offsets[i]);
                    }
                    stack_slot++;
                }
                gp_slot++;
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
            int off = funcctx_add_local_typed_named(fc, node->var_name, node->var_type,
                                                    node->var_struct_name);

            LocalVar *v = funcctx_find_var(fc, node->var_name);

            if (node->var_type == TYPE_STRUCT && node->var_init &&
                expr_struct_name(fc, node->var_init)) {
                /* 结构体整体拷贝: 目标地址 = 源地址的内容 */
                int sz = type_size_named(node->var_type, node->var_struct_name);
                gen_struct_base(cb, fc, node->var_init);
                buf_appendf(cb, "    lea r11, [rbp %d]\n", off);
                emit_struct_copy_regs(cb, sz);
            } else if (node->var_init) {
                if (is_float_type(node->var_type)) {
                    gen_expr(cb, fc, node->var_init);
                    emit_to_float_conversion(cb, expr_type(fc, node->var_init),
                                             node->var_type);
                    emit_store_float(cb, fc, node->var_name, node->var_type);
                } else {
                    gen_expr(cb, fc, node->var_init);
                    emit_assign_conversion(cb, expr_type(fc, node->var_init), node->var_type);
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
            } else if (node->var_type == TYPE_STRUCT) {
                /* 结构体局部变量：清零（栈上初始值不确定） */
                int sz = type_size_named(node->var_type, node->var_struct_name);
                for (int k = 0; k < sz; k += 8) {
                    int chunk = (sz - k) >= 8 ? 8 : (sz - k);
                    if (chunk == 8)
                        buf_appendf(cb, "    mov qword ptr [rbp %d], 0\n", off + k);
                    else
                        for (int b = 0; b < chunk; b++)
                            buf_appendf(cb, "    mov byte ptr [rbp %d], 0\n", off + k + b);
                }
            }
            break;
        }

        case AST_ARRAY_DECL:
            /* 栈上分配数组空间（每个元素按 4 字节处理） */
            funcctx_add_array(fc, node->array_name, node->array_size, node->var_type);
            break;

        case AST_ASSIGN: {
            LocalVar *av = funcctx_find_var(fc, node->assign_name);
            VarType target_vt = av ? av->var_type
                                   : find_global_var_type(node->assign_name);
            const char *target_struct = av
                ? (av->struct_name[0] ? av->struct_name : NULL)
                : find_global_var_struct_name(node->assign_name);
            if (target_vt == TYPE_STRUCT && target_struct &&
                expr_struct_name(fc, node->assign_expr)) {
                /* 结构体整体赋值 */
                int sz = type_size_named(TYPE_STRUCT, target_struct);
                gen_struct_base(cb, fc, node->assign_expr);
                if (av) {
                    buf_appendf(cb, "    lea r11, [rbp %d]\n", av->offset);
                } else {
                    char gname[128];
                    emit_global_name(node->assign_name, gname, sizeof(gname));
                    emit_symbol_lea(cb, "r11", gname);
                }
                emit_struct_copy_regs(cb, sz);
                break;
            }
            int target_is_float = is_float_type(target_vt);
            if (target_is_float) {
                gen_expr(cb, fc, node->assign_expr);
                VarType vt = target_vt;
                emit_to_float_conversion(cb, expr_type(fc, node->assign_expr), vt);
                emit_store_float(cb, fc, node->assign_name, vt);
            } else {
                gen_expr(cb, fc, node->assign_expr);
                emit_assign_conversion(cb, expr_type(fc, node->assign_expr), target_vt);
                emit_store_local(cb, fc, node->assign_name);
            }
            break;
        }

        case AST_FIELD_ASSIGN: {
            const char *obj_struct = expr_struct_name(fc, node->field_object);
            int off = obj_struct
                ? struct_registry_field_offset(obj_struct, node->field_name) : -1;
            if (off < 0) {
                codegen_error("unknown field in field assignment");
                break;
            }
            VarType ft = struct_registry_field_type(obj_struct, node->field_name);
            gen_struct_base(cb, fc, node->field_object);
            buf_appendf(cb, "    add rax, %d\n", off);
            if (ft == TYPE_STRUCT) {
                /* 结构体字段整体赋值：按字节复制 */
                buf_append(cb, "    push rax\n");
                gen_struct_base(cb, fc, node->field_value);
                buf_append(cb, "    pop r11\n");
                emit_struct_copy_regs(cb, type_size_named(
                    TYPE_STRUCT,
                    struct_registry_field_struct_name(obj_struct, node->field_name)));
                break;
            }
            buf_append(cb, "    push rax\n");
            gen_expr(cb, fc, node->field_value);
            if (is_float_type(ft)) {
                emit_to_float_conversion(cb, expr_type(fc, node->field_value), ft);
            } else {
                emit_assign_conversion(cb, expr_type(fc, node->field_value), ft);
            }
            buf_append(cb, "    pop r11\n");
            if (ft == TYPE_STRING) {
                buf_append(cb, "    mov qword ptr [r11], rax\n");
                buf_append(cb, "    mov qword ptr [r11 + 8], rdx\n");
            } else if (is_float_type(ft)) {
                if (ft == TYPE_F64)
                    buf_append(cb, "    movsd qword ptr [r11], xmm0\n");
                else
                    buf_append(cb, "    movss dword ptr [r11], xmm0\n");
            } else if (type_is_pointer(ft) || is_64bit_type(ft)) {
                buf_append(cb, "    mov qword ptr [r11], rax\n");
            } else if (is_1byte_type(ft)) {
                buf_append(cb, "    mov byte ptr [r11], al\n");
            } else if (is_2byte_type(ft)) {
                buf_append(cb, "    mov word ptr [r11], ax\n");
            } else {
                buf_append(cb, "    mov dword ptr [r11], eax\n");
            }
            break;
        }

        case AST_DEREF_ASSIGN: {
            VarType pointer_type = expr_type(fc, node->deref_target);
            if (!type_is_pointer(pointer_type)) {
                codegen_error("dereference assignment requires a pointer");
                break;
            }
            VarType value_type = type_pointee(pointer_type);
            if (value_type == TYPE_VOID) {
                codegen_error("cannot assign through pointer(void)");
                break;
            }
            gen_expr(cb, fc, node->deref_target);
            buf_append(cb, "    push rax\n");
            gen_expr(cb, fc, node->deref_value);
            if (is_float_type(value_type))
                emit_to_float_conversion(cb, expr_type(fc, node->deref_value),
                                         value_type);
            else
                emit_assign_conversion(cb, expr_type(fc, node->deref_value),
                                       value_type);
            buf_append(cb, "    pop r11\n");
            if (value_type == TYPE_STRING) {
                buf_append(cb, "    mov qword ptr [r11], rax\n");
                buf_append(cb, "    mov qword ptr [r11 + 8], rdx\n");
            } else if (is_float_type(value_type)) {
                if (value_type == TYPE_F64)
                    buf_append(cb, "    movsd qword ptr [r11], xmm0\n");
                else
                    buf_append(cb, "    movss dword ptr [r11], xmm0\n");
            } else if (type_is_pointer(value_type) || is_64bit_type(value_type)) {
                buf_append(cb, "    mov qword ptr [r11], rax\n");
            } else if (is_1byte_type(value_type)) {
                buf_append(cb, "    mov byte ptr [r11], al\n");
            } else if (is_2byte_type(value_type)) {
                buf_append(cb, "    mov word ptr [r11], ax\n");
            } else {
                buf_append(cb, "    mov dword ptr [r11], eax\n");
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
            {
                LocalVar *arr_v = funcctx_find_var(fc, node->array_assign_name);
                VarType elem_t = arr_v ? arr_v->var_type
                    : find_global_array_type(node->array_assign_name);
                if (is_float_type(elem_t))
                    emit_to_float_conversion(
                        cb, expr_type(fc, node->array_assign_expr), elem_t);
                else
                    emit_assign_conversion(
                        cb, expr_type(fc, node->array_assign_expr), elem_t);
            }
            emit_store_array(cb, fc, node->array_assign_name, idx_off);
            break;
        }

        case AST_IF: {
            int else_label = funcctx_new_label(fc);
            int end_label = funcctx_new_label(fc);

            gen_expr(cb, fc, node->if_cond);
            buf_append(cb, emit_truth_test(fc, node->if_cond));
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
            buf_append(cb, emit_truth_test(fc, node->while_cond));
            buf_appendf(cb, "    je matum_L%d\n", end_label);
            gen_node(cb, fc, node->while_body);
            buf_appendf(cb, "    jmp matum_L%d\n", start_label);
            buf_appendf(cb, "matum_L%d:\n", end_label);

            fc->while_depth--;
            break;
        }

        case AST_RETURN:
            if (node->expr) {
                if (fc->ret_type == TYPE_STRUCT && fc->sret_offset &&
                    fc->ret_struct_name[0]) {
                    /* 按值返回结构体：复制到调用者提供的 sret 缓冲区 */
                    gen_struct_base(cb, fc, node->expr);
                    buf_appendf(cb, "    mov r11, qword ptr [rbp %d]\n",
                                fc->sret_offset);
                    emit_struct_copy_regs(
                        cb, struct_registry_total_size(fc->ret_struct_name));
                    buf_appendf(cb, "    mov rax, qword ptr [rbp %d]\n",
                                fc->sret_offset);
                } else {
                    gen_expr(cb, fc, node->expr);
                    if (is_float_type(fc->ret_type))
                        emit_to_float_conversion(cb, expr_type(fc, node->expr),
                                                 fc->ret_type);
                    else
                        emit_assign_conversion(cb, expr_type(fc, node->expr),
                                               fc->ret_type);
                }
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

        case AST_ASM:
            /* 内联汇编：原样透传到输出缓冲，由目标汇编器负责语法检查 */
            buf_append(cb, node->value);
            if (node->value[0] != '\0' &&
                node->value[strlen(node->value) - 1] != '\n')
                buf_append(cb, "\n");
            break;

        case AST_EXPR_STMT:
            gen_expr(cb, fc, node->expr);
            break;

        case AST_DELETE: {
            VarType pt = expr_type(fc, node->expr);
            if (!type_is_pointer(pt))
                codegen_error("delete requires a pointer");
            gen_expr(cb, fc, node->expr);
            buf_append(cb, "    mov rcx, rax\n");
            buf_append(cb, "    sub rsp, 32\n");
            buf_append(cb, "    call free\n");
            buf_append(cb, "    add rsp, 32\n");
            break;
        }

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
    g_codegen_error = 0;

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
        if (stmt->var_init->type != AST_NUMBER && stmt->var_init->type != AST_FLOAT
            && stmt->var_init->type != AST_ENUM_VARIANT)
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
            long long init_val = stmt->var_init->type == AST_ENUM_VARIANT
                ? (long long)enum_registry_variant_value(
                      stmt->var_init->enum_name, stmt->var_init->value)
                : parse_int_literal(stmt->var_init->value);
            int sz = type_size(stmt->var_type);
            int init_i32 = (int)init_val;

            if (is_masm()) {
                buf_appendf(&cb, "PUBLIC %s\n", gname);
                buf_appendf(&cb, "%s:\n", gname);
                if (sz == 8)      buf_appendf(&cb, "    QWORD %lld\n", init_val);
                else if (sz == 2) buf_appendf(&cb, "    WORD %d\n", init_i32);
                else if (sz == 1) buf_appendf(&cb, "    BYTE %d\n", init_i32);
                else              buf_appendf(&cb, "    DWORD %d\n", init_i32);
            } else {
                buf_appendf(&cb, "    .globl %s\n", gname);
                buf_appendf(&cb, "%s:\n", gname);
                if (sz == 8)      buf_appendf(&cb, "    .quad %lld\n", init_val);
                else if (sz == 2) buf_appendf(&cb, "    .short %d\n", init_i32);
                else if (sz == 1) buf_appendf(&cb, "    .byte %d\n", init_i32);
                else              buf_appendf(&cb, "    .long %d\n", init_i32);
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
        int is_init_enum = (stmt->type == AST_VAR_DECL &&
                            stmt->var_type != TYPE_STRING &&
                            stmt->var_init && stmt->var_init->type == AST_ENUM_VARIANT);
        int is_init_float = (stmt->type == AST_VAR_DECL &&
                             is_float_type(stmt->var_type) &&
                             stmt->var_init && stmt->var_init->type == AST_FLOAT);
        if (is_init_string || is_init_number || is_init_enum || is_init_float)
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
                    int sz = type_size_named(stmt->var_type, stmt->var_struct_name);
                    if (stmt->var_type == TYPE_STRUCT || sz > 8)
                        buf_appendf(&cb, "    QWORD %d DUP (?)\n", (sz + 7) / 8);
                    else if (sz == 8) buf_append(&cb, "    QWORD ?\n");
                    else if (sz == 2) buf_append(&cb, "    WORD ?\n");
                    else if (sz == 1) buf_append(&cb, "    BYTE ?\n");
                    else              buf_append(&cb, "    DWORD ?\n");
                } else {
                    int elem_size = type_size(stmt->var_type);
                    if (elem_size == 8)
                        buf_appendf(&cb, "    QWORD %d DUP (?)\n", stmt->array_size);
                    else if (elem_size == 2)
                        buf_appendf(&cb, "    WORD %d DUP (?)\n", stmt->array_size);
                    else if (elem_size == 1)
                        buf_appendf(&cb, "    BYTE %d DUP (?)\n", stmt->array_size);
                    else
                        buf_appendf(&cb, "    DWORD %d DUP (?)\n", stmt->array_size);
                }
            } else {
                buf_appendf(&cb, "    .globl %s\n", gname);
                buf_appendf(&cb, "%s:\n", gname);
                if (is_str)
                    buf_append(&cb, "    .zero 16\n");
                else if (stmt->type == AST_VAR_DECL)
                    buf_appendf(&cb, "    .zero %d\n",
                                type_size_named(stmt->var_type, stmt->var_struct_name));
                else
                    buf_appendf(&cb, "    .zero %d\n",
                                stmt->array_size * type_size(stmt->var_type));
            }
        }
    }

    if (is_masm()) {
        {
            int found_src_buf = 0;
            for (int i = 0; i < g_global_var_count; i++) {
                if (strcmp(g_global_var_names[i], "src_buf") == 0)
                    found_src_buf = 1;
            }
            if (!found_src_buf) {
                for (int i = 0; i < g_global_array_count; i++) {
                    if (strcmp(g_global_arrays[i], "src_buf") == 0)
                        found_src_buf = 1;
                }
            }
            if (!found_src_buf) {
                buf_append(&cb, "\n    .data?\n");
                buf_append(&cb, "PUBLIC matum_g_src_buf\n");
                buf_append(&cb, "matum_g_src_buf:\n");
                buf_append(&cb, "    DWORD 131072 DUP (?)\n");
                buf_append(&cb, "PUBLIC matum_g_src_len\n");
                buf_append(&cb, "matum_g_src_len:\n");
                buf_append(&cb, "    DWORD ?\n");
            }
        }

        {
            int found_out_buf = 0;
            for (int i = 0; i < g_global_var_count; i++) {
                if (strcmp(g_global_var_names[i], "out_buf") == 0)
                    found_out_buf = 1;
            }
            if (!found_out_buf) {
                for (int i = 0; i < g_global_array_count; i++) {
                    if (strcmp(g_global_arrays[i], "out_buf") == 0)
                        found_out_buf = 1;
                }
            }
            if (!found_out_buf) {
                buf_append(&cb, "PUBLIC matum_g_out_buf\n");
                buf_append(&cb, "matum_g_out_buf:\n");
                buf_append(&cb, "    DWORD 1048576 DUP (?)\n");
                buf_append(&cb, "PUBLIC matum_g_out_len\n");
                buf_append(&cb, "matum_g_out_len:\n");
                buf_append(&cb, "    DWORD ?\n");
            }
        }

        {
            int found_src_name = 0;
            for (int i = 0; i < g_global_var_count; i++) {
                if (strcmp(g_global_var_names[i], "src_name") == 0)
                    found_src_name = 1;
            }
            if (!found_src_name) {
                for (int i = 0; i < g_global_array_count; i++) {
                    if (strcmp(g_global_arrays[i], "src_name") == 0)
                        found_src_name = 1;
                }
            }
            if (!found_src_name) {
                buf_append(&cb, "PUBLIC matum_g_src_name\n");
                buf_append(&cb, "matum_g_src_name:\n");
                buf_append(&cb, "    DWORD 512 DUP (?)\n");
            }
        }

        buf_append(&cb, "\n    .code\n");
        buf_append(&cb, "read_file_arg PROC\n");
        buf_append(&cb, "    push rbp\n");
        buf_append(&cb, "    mov rbp, rsp\n");
        buf_append(&cb, "    sub rsp, 128\n");
        buf_append(&cb, "    mov [rbp-8], r12\n");
        buf_append(&cb, "    mov [rbp-16], r13\n");
        buf_append(&cb, "    lea rax, __argc\n");
        buf_append(&cb, "    mov eax, dword ptr [rax]\n");
        buf_append(&cb, "    cmp eax, 1\n");
        buf_append(&cb, "    jle no_file_arg\n");
        buf_append(&cb, "    lea rax, __argv\n");
        buf_append(&cb, "    mov rax, qword ptr [rax]\n");
        buf_append(&cb, "    mov rcx, qword ptr [rax+8]\n");
        /* copy filename to src_name for out_flush_to_file */
        buf_append(&cb, "    mov r11, rcx\n");
        buf_append(&cb, "    lea r10, matum_g_src_name\n");
        buf_append(&cb, "copy_src_name_rf:\n");
        buf_append(&cb, "    movzx eax, byte ptr [r11]\n");
        buf_append(&cb, "    mov byte ptr [r10], al\n");
        buf_append(&cb, "    inc r11\n");
        buf_append(&cb, "    inc r10\n");
        buf_append(&cb, "    test eax, eax\n");
        buf_append(&cb, "    jnz copy_src_name_rf\n");
        buf_append(&cb, "    mov edx, 080000000H\n");
        buf_append(&cb, "    mov r8d, 1\n");
        buf_append(&cb, "    xor r9d, r9d\n");
        buf_append(&cb, "    sub rsp, 32\n");
        buf_append(&cb, "    mov qword ptr [rsp+32], 3\n");
        buf_append(&cb, "    mov dword ptr [rsp+40], 128\n");
        buf_append(&cb, "    mov qword ptr [rsp+48], 0\n");
        buf_append(&cb, "    call CreateFileA\n");
        buf_append(&cb, "    add rsp, 32\n");
        buf_append(&cb, "    cmp rax, -1\n");
        buf_append(&cb, "    je file_open_error_rf\n");
        buf_append(&cb, "    mov r12, rax\n");
        buf_append(&cb, "    xor r13d, r13d\n");
        buf_append(&cb, "    mov dword ptr [rbp-32], 0\n");
        buf_append(&cb, "read_loop_rf:\n");
        buf_append(&cb, "    mov rcx, r12\n");
        buf_append(&cb, "    lea rdx, [rbp-24]\n");
        buf_append(&cb, "    mov r8d, 1\n");
        buf_append(&cb, "    lea r9, [rbp-28]\n");
        buf_append(&cb, "    sub rsp, 32\n");
        buf_append(&cb, "    mov qword ptr [rsp+32], 0\n");
        buf_append(&cb, "    call ReadFile\n");
        buf_append(&cb, "    add rsp, 32\n");
        buf_append(&cb, "    test eax, eax\n");
        buf_append(&cb, "    je read_error_rf\n");
        buf_append(&cb, "    cmp dword ptr [rbp-28], 0\n");
        buf_append(&cb, "    je read_done_rf\n");
        buf_append(&cb, "    movzx eax, byte ptr [rbp-24]\n");
        buf_append(&cb, "    lea rdx, matum_g_src_buf\n");
        buf_append(&cb, "    mov byte ptr [rdx+r13], al\n");
        buf_append(&cb, "    inc r13d\n");
        buf_append(&cb, "    cmp r13d, 131071\n");
        buf_append(&cb, "    jl read_loop_rf\n");
        buf_append(&cb, "    mov rcx, r12\n");
        buf_append(&cb, "    lea rdx, [rbp-24]\n");
        buf_append(&cb, "    mov r8d, 1\n");
        buf_append(&cb, "    lea r9, [rbp-28]\n");
        buf_append(&cb, "    sub rsp, 32\n");
        buf_append(&cb, "    mov qword ptr [rsp+32], 0\n");
        buf_append(&cb, "    call ReadFile\n");
        buf_append(&cb, "    add rsp, 32\n");
        buf_append(&cb, "    test eax, eax\n");
        buf_append(&cb, "    je read_error_rf\n");
        buf_append(&cb, "    cmp dword ptr [rbp-28], 0\n");
        buf_append(&cb, "    je read_done_rf\n");
        buf_append(&cb, "    mov dword ptr [rbp-32], -3\n");
        buf_append(&cb, "    jmp read_done_rf\n");
        buf_append(&cb, "read_error_rf:\n");
        buf_append(&cb, "    mov dword ptr [rbp-32], -2\n");
        buf_append(&cb, "read_done_rf:\n");
        buf_append(&cb, "    lea rax, matum_g_src_len\n");
        buf_append(&cb, "    mov dword ptr [rax], r13d\n");
        buf_append(&cb, "    mov rcx, r12\n");
        buf_append(&cb, "    sub rsp, 32\n");
        buf_append(&cb, "    call CloseHandle\n");
        buf_append(&cb, "    add rsp, 32\n");
        buf_append(&cb, "    cmp dword ptr [rbp-32], 0\n");
        buf_append(&cb, "    jne file_read_error_rf\n");
        buf_append(&cb, "    mov eax, r13d\n");
        buf_append(&cb, "    jmp exit_read_rf\n");
        buf_append(&cb, "no_file_arg:\n");
        buf_append(&cb, "    mov eax, -1\n");
        buf_append(&cb, "    jmp exit_read_rf\n");
        buf_append(&cb, "file_open_error_rf:\n");
        buf_append(&cb, "    mov eax, -2\n");
        buf_append(&cb, "    jmp exit_read_rf\n");
        buf_append(&cb, "file_read_error_rf:\n");
        buf_append(&cb, "    mov eax, dword ptr [rbp-32]\n");
        buf_append(&cb, "exit_read_rf:\n");
        buf_append(&cb, "    mov r12, [rbp-8]\n");
        buf_append(&cb, "    mov r13, [rbp-16]\n");
        buf_append(&cb, "    mov rsp, rbp\n");
        buf_append(&cb, "    pop rbp\n");
        buf_append(&cb, "    ret\n");
        buf_append(&cb, "read_file_arg ENDP\n");
        buf_append(&cb, "\nEND\n");
    }

    funcctx_free(&fc);
    return cb.buf;
}
