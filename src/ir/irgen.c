/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../backend/x64_common.h"
#include "../utils.h"
#include "ir.h"
#include "irgen.h"

/* ============================================================
 * AST -> 三地址码（IR）降级。
 *
 * 本阶段完成全部语义解析：
 *   - 符号收集（函数/重载/全局/枚举/结构体方法）
 *   - 类型推断与重载、方法解析
 *   - 结构体字段偏移、数组元素大小、指针算术缩放
 * 输出 IR 只描述三地址语义动作，由目标后端发射最终汇编。
 * ============================================================ */

static int g_irgen_error = 0;
static IrProgram *P = NULL;
static const char *g_src_path = NULL; /* 输入文件路径，仅用于诊断定位 */
static int g_user_stmt_start;         /* 用户语句起始下标（前向声明，定义见文末） */

static int g_freestanding = 0; /* 裸机模式 */

void irgen_set_freestanding(int enabled) { g_freestanding = enabled; }

/* ---- build_const 键值表（ADR-0082 / FR-38）----
 * 驱动解析 --build-define 后按值拷贝到这里；键查找只发生在 IR 降级
 * （I-03：语义一次解析，后端不再看键名），命中后按普通字符串字面量发射。 */
#define IRGEN_BUILD_DEFINE_MAX 64
#define IRGEN_BUILD_DEFINE_NAME_MAX 64
#define IRGEN_BUILD_DEFINE_VALUE_MAX 256
static char g_build_const_names[IRGEN_BUILD_DEFINE_MAX][IRGEN_BUILD_DEFINE_NAME_MAX + 1];
static char g_build_const_values[IRGEN_BUILD_DEFINE_MAX][IRGEN_BUILD_DEFINE_VALUE_MAX + 1];
static int g_build_const_count = 0;

void irgen_set_build_consts(const char *const *names, const char *const *values, int count) {
    if (count < 0)
        count = 0;
    if (count > IRGEN_BUILD_DEFINE_MAX)
        count = IRGEN_BUILD_DEFINE_MAX;
    g_build_const_count = 0;
    for (int i = 0; i < count; i++) {
        const char *n = (names && names[i]) ? names[i] : "";
        const char *v = (values && values[i]) ? values[i] : "";
        if (strlen(n) > IRGEN_BUILD_DEFINE_NAME_MAX)
            continue;
        snprintf(g_build_const_names[g_build_const_count], IRGEN_BUILD_DEFINE_NAME_MAX + 1, "%s",
                 n);
        snprintf(g_build_const_values[g_build_const_count], IRGEN_BUILD_DEFINE_VALUE_MAX + 1, "%s",
                 v);
        g_build_const_count++;
    }
}

static const char *irgen_build_const_lookup(const char *name, int len) {
    if (!name || len < 1)
        return NULL;
    for (int i = 0; i < g_build_const_count; i++) {
        if ((int)strlen(g_build_const_names[i]) == len &&
            memcmp(g_build_const_names[i], name, (size_t)len) == 0)
            return g_build_const_values[i];
    }
    return NULL;
}

/* ---- #[panic_handler] 登记（ADR-0051 / TC-0172）----
 * 全程序至多一个处理器。属性节点在 add_function_symbol 里按函数符号归并
 * （原型与定义视为同一函数），collect_symbols 收尾时统一判定唯一性与签名；
 * 调用点降级经 g_panic_handler_decl 解析目标符号。 */
static ASTNode *g_panic_handler_decl = NULL;

/* ---- SSA 双发射开关（ADR-0029，C1 第二切片） ----
 * 默认关闭：--ssa 未开启时 irgen 不执行任何 SSA 逻辑，零影响。 */
static int g_build_ssa = 0;
static SsaProgram *g_ssa_prog = NULL;

void irgen_set_ssa_dump(int enabled) { g_build_ssa = enabled; }

const SsaProgram *irgen_get_ssa(void) { return g_ssa_prog; }

/* 带位置的语义诊断：node 为该错误最近的 AST 节点，node->line 为 0
 * 时退化为 `<文件>: error: 原因`（不猜行号）。 */
static void irgen_error_at(const ASTNode *node, const char *message) {
    if (!g_irgen_error)
        diag_error(g_src_path, node ? node->line : 0, 0, "%s", message);
    g_irgen_error = 1;
}

/* 目标默认调用约定（ADR-0053 S2）：0 = Microsoft x64，1 = System V AMD64。 */
static int g_target_default_sysv = 0;

void irgen_set_target_default_abi(int is_sysv) { g_target_default_sysv = is_sysv ? 1 : 0; }

/* extern "<abi>" 标签 -> 有效 ABI（是否为 SysV）。CALL_ABI_C 与未标注等价于目标默认。 */
static int call_abi_is_sysv(int tag) {
    switch (tag) {
    case CALL_ABI_WIN64:
    case CALL_ABI_EFIAPI:
        return 0;
    case CALL_ABI_SYSV64:
        return 1;
    default:
        return g_target_default_sysv;
    }
}

static int call_abi_is_target_default(int tag) {
    return call_abi_is_sysv(tag) == g_target_default_sysv;
}

static const char *call_abi_tag_label(int tag) {
    switch (tag) {
    case CALL_ABI_C:
        return "C";
    case CALL_ABI_WIN64:
        return "win64";
    case CALL_ABI_SYSV64:
        return "sysv64";
    case CALL_ABI_EFIAPI:
        return "efiapi";
    default:
        return "";
    }
}

/* 非默认 ABI 的函数不得取址/当函数指针值（ADR-0053 决策 5/6）。 */
static int function_abi_allows_pointer(const ASTNode *node, const ASTNode *decl, const char *name) {
    if (!decl || call_abi_is_target_default(decl->call_abi))
        return 1;
    char msg[256];
    snprintf(msg, sizeof(msg),
             "cannot use function '%s' with non-default ABI '%s' as a function pointer", name,
             call_abi_tag_label(decl->call_abi));
    irgen_error_at(node, msg);
    return 0;
}

int irgen_had_error(void) { return g_irgen_error; }

/* ---- 符号表（与前端共享的全局登记表） ---- */

static char (*g_user_funcs)[64] = NULL;
static int g_user_func_count = 0;
static int g_user_func_cap = 0;
static char (*g_externs)[64] = NULL;
static int g_extern_count = 0;
static int g_extern_cap = 0;
static char (*g_global_arrays)[64] = NULL;
static int g_global_array_count = 0;
static int g_global_array_cap = 0;
static VarType *g_global_array_types = NULL;
static int g_global_array_types_cap = 0;
static char (*g_global_array_struct_names)[64] = NULL;
static int g_global_array_struct_names_cap = 0;
static char (*g_global_strings)[64] = NULL;
static int g_global_string_count = 0;
static int g_global_string_cap = 0;

static char (*g_global_var_names)[64] = NULL;
static VarType *g_global_var_types = NULL;
static char (*g_global_var_struct_names)[64] = NULL;
static int g_global_var_count = 0;
static int g_global_var_names_cap = 0;
static int g_global_var_types_cap = 0;
static int g_global_var_struct_names_cap = 0;

/* ADR-0047 外部数据符号名表（原名，区别于本单元定义的全局） */
static char (*g_extern_var_names)[64] = NULL;
static int g_extern_var_count = 0;
static char (*g_extern_immut_names)[64] = NULL;
static int g_extern_immut_count = 0;
static int g_extern_immut_cap = 0;
static char (*g_extern_linker_names)[64] = NULL;
static int g_extern_linker_count = 0;
static int g_extern_linker_cap = 0;
static int g_extern_var_cap = 0;

static char (*g_enum_constant_names)[128] = NULL;
static int *g_enum_constant_values = NULL;
static int g_enum_constant_count = 0;
static int g_enum_constant_names_cap = 0;
static int g_enum_constant_values_cap = 0;

typedef struct {
    ASTNode *decl;
    int overload_index;
    int overload_count;
} FunctionSymbol;

static FunctionSymbol *g_functions = NULL;
static int g_function_count = 0;
static int g_function_cap = 0;

/* ---- 泛型函数模板与单态化（ADR-0028） ---- */

typedef struct {
    ASTNode *decl; /* 模板 AST_FUNC_DEF（含类型参数，不参与普通重载） */
    int from_input;
} GenericTemplate;

static GenericTemplate *g_generic_templates = NULL;
static int g_generic_template_count = 0;
static int g_generic_template_cap = 0;

/* ---- trait 签名族注册表（ADR-0035）与显式标记实现表（ADR-0062） ---- */
static ASTNode **g_traits = NULL;
static int g_trait_count = 0;
static int g_trait_cap = 0;

static ASTNode **g_trait_impls = NULL;
static int g_trait_impl_count = 0;
static int g_trait_impl_cap = 0;

static ASTNode *trait_named(const char *name) {
    for (int i = 0; i < g_trait_count; i++) {
        if (strcmp(g_traits[i]->trait_name, name) == 0)
            return g_traits[i];
    }
    return NULL;
}

static void validate_trait_decls_and_impls(void);

static int trait_has_explicit_impl(const char *trait_name, const char *type_name) {
    if (!trait_name || !type_name)
        return 0;
    for (int i = 0; i < g_trait_impl_count; i++) {
        ASTNode *im = g_trait_impls[i];
        if (strcmp(im->impl_trait_name, trait_name) == 0 &&
            strcmp(im->impl_target_type, type_name) == 0) {
            return 1;
        }
    }
    return 0;
}

typedef struct {
    ASTNode *inst; /* 已具体化、待降级的实例化函数 */
    int from_input;
} PendingInstantiation;

static PendingInstantiation *g_pending_inst = NULL;
static int g_pending_inst_count = 0;
static int g_pending_inst_cap = 0;

static GenericTemplate *generic_template_named(const char *name) {
    for (int i = 0; i < g_generic_template_count; i++) {
        if (strcmp(g_generic_templates[i].decl->func_name, name) == 0)
            return &g_generic_templates[i];
    }
    return NULL;
}

static void generic_enqueue_inst(ASTNode *inst, int from_input) {
    for (int i = 0; i < g_pending_inst_count; i++) {
        if (g_pending_inst[i].inst == inst)
            return;
    }
    g_pending_inst =
        (PendingInstantiation *)grow_array(g_pending_inst, &g_pending_inst_cap,
                                           g_pending_inst_count + 1, sizeof(PendingInstantiation));
    g_pending_inst[g_pending_inst_count].inst = inst;
    g_pending_inst[g_pending_inst_count].from_input = from_input;
    g_pending_inst_count++;
}

/* ---- 局部变量环境（降级期使用，不包含栈偏移） ---- */

typedef struct {
    char name[64];
    char struct_name[64];
    VarType type;
    int is_array;
    int is_param;
    int is_string;
    int array_size;
} GenLocal;

/* SSA 值环境条目：局部名 -> 当前活跃的 SSA 值（双发射用） */
typedef struct {
    char name[64];
    SsaValue val;
} SsaEnvEntry;

/* ADR-0038 match 绑定表条目：源码绑定名 -> 隐藏局部副本（臂内可见，臂外弹出） */
typedef struct {
    char name[64];
    GenLocal local;
} MatchBindEntry;

typedef struct {
    GenLocal *locals;
    int count;
    int cap;
    IrFunc *fn;
    VarType ret_type;
    char ret_struct[64];
    int while_depth;
    int while_labels[32][2];
    int while_defer_bases[32];
    int scope_depth;
    int unsafe_depth;
    ASTNode *defer_stmts[128];
    int defer_scopes[128];
    int defer_is_err[128]; /* 0 = DEFER_ALWAYS, 1 = DEFER_ON_ERR（ADR-0058） */
    int defer_count;
    int defer_active_depth;
    int defer_active_is_err[16];
    int defer_while_bases[16];
    /* ---- SSA 双发射状态（g_build_ssa 打开且本函数属于受控子集时有效） ---- */
    int ssa_on;            /* 本函数是否发射 SSA */
    SsaFunc *ssa_func;     /* 当前 SSA 函数 */
    SsaBlock *ssa_cur;     /* 当前基本块 */
    int ssa_next_block_id; /* 下一个块编号 */
    SsaEnvEntry *ssa_env;  /* 局部名 -> SsaValue 值环境 */
    int ssa_env_count;
    int ssa_env_cap;
    SsaValue ssa_last; /* 最近一次 lower_expr 的 SSA 结果 */
    /* ---- 循环 SSA 上下文（与 while_labels/while_depth 并行） ---- */
    int while_ssa_header[32];        /* header 块编号（continue 目标） */
    int while_ssa_exit[32];          /* exit 块编号（break 目标） */
    SsaEnvEntry *while_ssa_keys[32]; /* header 块参数键集（对齐实参用） */
    int while_ssa_key_count[32];
    /* ADR-0038 match 绑定作用域（LIFO） */
    MatchBindEntry match_binds[64];
    int match_bind_count;
    /* extern let immut 指针别名追踪（TC-0168）：局部指针 -> 只读 extern 符号 */
    char extern_alias_local[64][64];
    char extern_alias_sym[64][64];
    int extern_alias_count;
} GenCtx;

/* ---- 小工具 ---- */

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

static int is_global_var(const char *name) {
    return name_in_list(g_global_var_names, g_global_var_count, name);
}

static VarType find_global_array_type(const char *name) {
    for (int i = 0; i < g_global_array_count; i++) {
        if (strcmp(g_global_arrays[i], name) == 0)
            return g_global_array_types[i];
    }
    return TYPE_I32;
}

static long long find_global_array_size(const char *name) {
    if (!P || !name)
        return 0;
    for (int i = 0; i < P->global_count; i++) {
        IrGlobal *g = &P->globals[i];
        if (g->kind == IRG_ARRAY && g->name && strcmp(g->name, name) == 0)
            return (long long)g->array_size;
    }
    return 0;
}

static GenLocal *gen_find_local(GenCtx *cx, const char *name);
static const char *expr_struct_name_cx(GenCtx *cx, ASTNode *node);
static int eval_const_int(ASTNode *expr, long long *out);

static int receiver_is_fixed_array(GenCtx *cx, ASTNode *recv, const char **out_name,
                                   VarType *out_elem, long long *out_len) {
    if (!recv || recv->type != AST_IDENT || !recv->value)
        return 0;
    GenLocal *v = gen_find_local(cx, recv->value);
    if (v && v->is_array) {
        if (out_name)
            *out_name = recv->value;
        if (out_elem)
            *out_elem = v->type;
        if (out_len)
            *out_len = (long long)v->array_size;
        return 1;
    }
    if (is_global_array(recv->value)) {
        if (out_name)
            *out_name = recv->value;
        if (out_elem)
            *out_elem = find_global_array_type(recv->value);
        if (out_len)
            *out_len = find_global_array_size(recv->value);
        return 1;
    }
    return 0;
}

static int receiver_is_slice_or_str(GenCtx *cx, ASTNode *recv, int *out_is_str) {
    const char *sname = expr_struct_name_cx(cx, recv);
    if (!sname)
        return 0;
    const char *name = sname;
    const char *dot = strrchr(name, '.');
    if (dot)
        name = dot + 1;
    const char *colon = strstr(name, "::");
    while (colon) {
        name = colon + 2;
        colon = strstr(name, "::");
    }
    for (;;) {
        if (strcmp(name, "Slice") == 0) {
            if (out_is_str)
                *out_is_str = 0;
            return 1;
        }
        if (strcmp(name, "Str") == 0) {
            if (out_is_str)
                *out_is_str = 1;
            return 1;
        }
        const char *du = strstr(name, "__");
        if (!du)
            return 0;
        name = du + 2;
    }
}

static int is_builtin_arr_or_slice_method(GenCtx *cx, const ASTNode *node) {
    const char *mname = node->call_name;
    if (!mname)
        return 0;
    if (receiver_is_fixed_array(cx, node->receiver, NULL, NULL, NULL)) {
        return strcmp(mname, "get_unchecked") == 0 || strcmp(mname, "set_unchecked") == 0;
    }
    int is_str = 0;
    if (receiver_is_slice_or_str(cx, node->receiver, &is_str)) {
        if (strcmp(mname, "get") == 0 || strcmp(mname, "get_unchecked") == 0)
            return 1;
        if (!is_str && (strcmp(mname, "set") == 0 || strcmp(mname, "set_unchecked") == 0))
            return 1;
    }
    return 0;
}

static int is_global_string(const char *name) {
    return name_in_list(g_global_strings, g_global_string_count, name);
}

static void add_global_var_named(const char *name, VarType vt, const char *struct_name) {
    for (int i = 0; i < g_global_var_count; i++) {
        if (strcmp(g_global_var_names[i], name) == 0) {
            if (type_is_struct(vt) && struct_name)
                snprintf(g_global_var_struct_names[i], 64, "%s", struct_name);
            return;
        }
    }
    g_global_var_names = (char (*)[64])grow_array(g_global_var_names, &g_global_var_names_cap,
                                                  g_global_var_count + 1, 64);
    g_global_var_types = (VarType *)grow_array(g_global_var_types, &g_global_var_types_cap,
                                               g_global_var_count + 1, sizeof(VarType));
    g_global_var_struct_names = (char (*)[64])grow_array(
        g_global_var_struct_names, &g_global_var_struct_names_cap, g_global_var_count + 1, 64);
    snprintf(g_global_var_names[g_global_var_count], 64, "%s", name);
    g_global_var_types[g_global_var_count] = vt;
    if (type_is_struct(vt) && struct_name)
        snprintf(g_global_var_struct_names[g_global_var_count], 64, "%s", struct_name);
    else
        g_global_var_struct_names[g_global_var_count][0] = '\0';
    g_global_var_count++;
}

static void add_global_array_named(const char *name, VarType vt, const char *struct_name) {
    for (int i = 0; i < g_global_array_count; i++) {
        if (strcmp(g_global_arrays[i], name) == 0) {
            g_global_array_types[i] = vt;
            if (type_is_struct(vt) && struct_name)
                snprintf(g_global_array_struct_names[i], 64, "%s", struct_name);
            else
                g_global_array_struct_names[i][0] = '\0';
            return;
        }
    }
    g_global_arrays = (char (*)[64])grow_array(g_global_arrays, &g_global_array_cap,
                                               g_global_array_count + 1, 64);
    g_global_array_types = (VarType *)grow_array(g_global_array_types, &g_global_array_types_cap,
                                                 g_global_array_count + 1, sizeof(VarType));
    g_global_array_struct_names =
        (char (*)[64])grow_array(g_global_array_struct_names, &g_global_array_struct_names_cap,
                                 g_global_array_count + 1, 64);
    snprintf(g_global_arrays[g_global_array_count], 64, "%s", name);
    g_global_array_types[g_global_array_count] = vt;
    if (type_is_struct(vt) && struct_name)
        snprintf(g_global_array_struct_names[g_global_array_count], 64, "%s", struct_name);
    else
        g_global_array_struct_names[g_global_array_count][0] = '\0';
    g_global_array_count++;
}

static const char *find_global_array_struct_name(const char *name) {
    for (int i = 0; i < g_global_array_count; i++) {
        if (strcmp(g_global_arrays[i], name) == 0)
            return g_global_array_struct_names[i][0] ? g_global_array_struct_names[i] : NULL;
    }
    return NULL;
}

static void add_enum_constant_named(const char *name, int value) {
    g_enum_constant_names = (char (*)[128])grow_array(
        g_enum_constant_names, &g_enum_constant_names_cap, g_enum_constant_count + 1, 128);
    g_enum_constant_values = (int *)grow_array(g_enum_constant_values, &g_enum_constant_values_cap,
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

static int is_extern_var(const char *name) {
    return name_in_list(g_extern_var_names, g_extern_var_count, name);
}

static int is_extern_immut(const char *name) {
    return name_in_list(g_extern_immut_names, g_extern_immut_count, name);
}

static int is_extern_linker_sym(const char *name) {
    return name_in_list(g_extern_linker_names, g_extern_linker_count, name);
}

/* mode: 0 = 取址（address），1 = 读值，2 = 写值 */
static void check_extern_var_access(GenCtx *cx, const ASTNode *node, const char *name, int mode) {
    if (!is_extern_var(name))
        return;
    if (cx->unsafe_depth < 1) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "accessing extern variable '%s' requires an unsafe block or function", name);
        irgen_error_at(node, msg);
        return;
    }
    if (is_extern_linker_sym(name) && (mode == 1 || mode == 2)) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "linker symbol '%s' is address-only and cannot be read or written", name);
        irgen_error_at(node, msg);
    } else if (is_extern_immut(name) && mode == 2) {
        char msg[256];
        snprintf(msg, sizeof(msg), "cannot write to immutable extern variable '%s'", name);
        irgen_error_at(node, msg);
    }
}

static void extern_alias_drop(GenCtx *cx, const char *local) {
    if (!local)
        return;
    for (int i = 0; i < cx->extern_alias_count; i++) {
        if (strcmp(cx->extern_alias_local[i], local) == 0) {
            for (int j = i + 1; j < cx->extern_alias_count; j++) {
                strcpy(cx->extern_alias_local[j - 1], cx->extern_alias_local[j]);
                strcpy(cx->extern_alias_sym[j - 1], cx->extern_alias_sym[j]);
            }
            cx->extern_alias_count--;
            return;
        }
    }
}

static void extern_alias_record(GenCtx *cx, const char *local, const char *sym) {
    if (!local || !sym || cx->extern_alias_count >= 64)
        return;
    extern_alias_drop(cx, local);
    int i = cx->extern_alias_count++;
    snprintf(cx->extern_alias_local[i], 64, "%s", local);
    snprintf(cx->extern_alias_sym[i], 64, "%s", sym);
}

static const char *extern_sym_from_ptr_expr(GenCtx *cx, const ASTNode *e) {
    if (!e)
        return NULL;
    if (e->type == AST_UNARY && e->unary_op && strcmp(e->unary_op, "address") == 0 &&
        e->unary_expr && e->unary_expr->type == AST_IDENT && is_extern_immut(e->unary_expr->value))
        return e->unary_expr->value;
    if (e->type == AST_IDENT) {
        for (int i = 0; i < cx->extern_alias_count; i++) {
            if (strcmp(cx->extern_alias_local[i], e->value) == 0)
                return cx->extern_alias_sym[i];
        }
    }
    return NULL;
}

static void check_extern_immut_write_through(GenCtx *cx, const ASTNode *site,
                                             const ASTNode *ptr_expr) {
    const char *sym = extern_sym_from_ptr_expr(cx, ptr_expr);
    if (!sym)
        return;
    char msg[256];
    snprintf(msg, sizeof(msg), "cannot write to immutable extern variable '%s'", sym);
    irgen_error_at(site, msg);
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

static int param_is_struct_value(const ASTNode *decl, int index) {
    if (!decl || index < 0 || index >= decl->param_count)
        return 0;
    if (!type_is_struct(decl->param_types[index]) || type_is_pointer(decl->param_types[index]))
        return 0;
    if (decl->is_array_param && decl->is_array_param[index])
        return 0;
    return 1;
}

static int function_signatures_equal(const ASTNode *left, const ASTNode *right) {
    if (left->param_count != right->param_count)
        return 0;
    for (int i = 0; i < left->param_count; i++) {
        int left_array = left->is_array_param && left->is_array_param[i];
        int right_array = right->is_array_param && right->is_array_param[i];
        if (left->param_types[i] != right->param_types[i] || left_array != right_array)
            return 0;
    }
    return 1;
}

static void add_function_symbol(ASTNode *decl) {
    for (int i = 0; i < g_function_count; i++) {
        ASTNode *existing = g_functions[i].decl;
        if (strcmp(existing->func_name, decl->func_name) == 0 &&
            function_signatures_equal(existing, decl)) {
            if (call_abi_is_sysv(existing->call_abi) != call_abi_is_sysv(decl->call_abi)) {
                char msg[192];
                snprintf(msg, sizeof(msg), "conflicting ABI for function '%s'", decl->func_name);
                irgen_error_at(decl, msg);
                return;
            }
            /* 属性挂在原型或定义任一侧都算标记该函数（两节点同步置位）。 */
            if (existing->is_panic_handler || decl->is_panic_handler) {
                existing->is_panic_handler = 1;
                decl->is_panic_handler = 1;
            }
            if (decl->type == AST_FUNC_DEF ||
                (decl->type == AST_EXTERN_DECL && !decl->is_extern_decl))
                g_functions[i].decl = decl;
            return;
        }
    }
    if (g_function_count >= g_function_cap) {
        g_functions = (FunctionSymbol *)grow_array(g_functions, &g_function_cap,
                                                   g_function_count + 1, sizeof(FunctionSymbol));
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

/* ---- 函数签名注册表对接（ADR-0026） ---- */

/* 按名字找函数声明；count 非 NULL 时回填同名重载个数。 */
static ASTNode *find_function_decl_named(const char *name, int *count) {
    ASTNode *first = NULL;
    if (count)
        *count = 0;
    if (!name)
        return NULL;
    for (int i = 0; i < g_function_count; i++) {
        ASTNode *decl = g_functions[i].decl;
        if (strcmp(decl->func_name, name) != 0)
            continue;
        if (!first)
            first = decl;
        if (count)
            (*count)++;
    }
    return first;
}

static int struct_names_equal(const char *a, const char *b) {
    if (!a && !b)
        return 1;
    return a && b && strcmp(a, b) == 0;
}

/* 声明与已注册的函数签名是否结构式相等（无协变/逆变）。 */
static int fn_sig_matches_decl(const FnSig *sig, const ASTNode *decl) {
    if (!sig || !decl || sig->ret_type != decl->func_ret_type ||
        sig->param_count != decl->param_count)
        return 0;
    for (int i = 0; i < sig->param_count; i++) {
        if (sig->param_types[i] != decl->param_types[i])
            return 0;
    }
    return 1;
}

/* 按声明注册（去重）签名，返回可用于 type_make_fn 的 sig_id。 */
static int fn_sig_from_decl(ASTNode *decl) {
    return fn_sig_register(decl->func_ret_type, decl->param_types, decl->param_count);
}

/* address(fn) / cast 消歧时按签名挑出唯一重载。 */
static ASTNode *find_function_decl_by_sig(const char *name, const FnSig *sig) {
    for (int i = 0; i < g_function_count; i++) {
        ASTNode *decl = g_functions[i].decl;
        if (strcmp(decl->func_name, name) == 0 && fn_sig_matches_decl(sig, decl))
            return decl;
    }
    return NULL;
}

static int is_intrinsic(const char *name) {
    return strcmp(name, "__write_cp") == 0 || strcmp(name, "__read_byte") == 0 ||
           strcmp(name, "__str_len") == 0 || strcmp(name, "__write_byte") == 0 ||
           strcmp(name, "__str_slice") == 0 || strcmp(name, "__file_open") == 0 ||
           strcmp(name, "__file_close") == 0 || strcmp(name, "__file_read") == 0 ||
           strcmp(name, "__file_write") == 0 || strcmp(name, "read_file_arg") == 0 ||
           strcmp(name, "volatile_read") == 0 || strcmp(name, "volatile_write") == 0 ||
           strcmp(name, "atomic_load") == 0 || strcmp(name, "atomic_store") == 0 ||
           strcmp(name, "atomic_fetch_add") == 0 || strcmp(name, "atomic_exchange") == 0 ||
           strcmp(name, "atomic_compare_exchange") == 0 || strcmp(name, "memory_barrier") == 0 ||
           strcmp(name, "linear_into_raw") == 0 || strcmp(name, "linear_from_raw") == 0 ||
           strcmp(name, "panic") == 0 || strcmp(name, "__syscall6") == 0 ||
           strcmp(name, "popcnt") == 0 || strcmp(name, "tzcnt") == 0 || strcmp(name, "lzcnt") == 0;
}

/* unsafe intrinsics (ADR-0032 decision 2): volatile/atomic/memory_barrier require unsafe context */
static int is_unsafe_intrinsic(const char *name) {
    return strcmp(name, "volatile_read") == 0 || strcmp(name, "volatile_write") == 0 ||
           strcmp(name, "atomic_load") == 0 || strcmp(name, "atomic_store") == 0 ||
           strcmp(name, "atomic_fetch_add") == 0 || strcmp(name, "atomic_exchange") == 0 ||
           strcmp(name, "atomic_compare_exchange") == 0 || strcmp(name, "memory_barrier") == 0 ||
           strcmp(name, "linear_into_raw") == 0 || strcmp(name, "linear_from_raw") == 0 ||
           strcmp(name, "__syscall6") == 0;
}

static const char *top_var_decl_name(const ASTNode *s) {
    if (!s)
        return NULL;
    if (s->type == AST_ARRAY_DECL)
        return s->array_name;
    if (s->type == AST_VAR_DECL)
        return s->var_name;
    return NULL;
}

static int extern_let_same_type(const ASTNode *a, const ASTNode *b) {
    int aa = (a->type == AST_ARRAY_DECL);
    int ab = (b->type == AST_ARRAY_DECL);
    if (aa != ab)
        return 0;
    if (a->var_type != b->var_type)
        return 0;
    if (aa && a->array_size != b->array_size)
        return 0;
    if (a->is_extern_immut != b->is_extern_immut || a->is_linker_symbol != b->is_linker_symbol)
        return 0;
    return 1;
}

static void check_extern_let_decls(ASTNode *program) {
    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *a = program->stmts[i];
        const char *na = top_var_decl_name(a);
        if (!na)
            continue;
        if (a->is_extern_let &&
            type_size_named(a->var_type, type_aggregate_name(a->var_type)) <= 0) {
            char msg[256];
            snprintf(msg, sizeof(msg), "extern let type must have a computable size ('%s')", na);
            irgen_error_at(a, msg);
        }
        for (int j = i + 1; j < program->stmt_count; j++) {
            ASTNode *b = program->stmts[j];
            const char *nb = top_var_decl_name(b);
            if (!nb || strcmp(na, nb) != 0)
                continue;
            if (!a->is_extern_let && !b->is_extern_let)
                continue;
            if (a->is_extern_let && b->is_extern_let && extern_let_same_type(a, b))
                continue;
            char msg[256];
            if (a->is_extern_let && b->is_extern_let)
                snprintf(msg, sizeof(msg), "conflicting types for extern variable '%s'", na);
            else
                snprintf(msg, sizeof(msg), "duplicate global variable '%s'", na);
            irgen_error_at(a, msg);
            return;
        }
    }
}

/* ADR-0051 / ADR-0067 (Q1=B)：按函数符号判定处理器的唯一性与签名（每个符号恰好检查一次）。
 * 第二个处理器报 duplicate 并挂在它的声明处；签名固定为 1 个 String 参数且返回 never。 */
static void resolve_panic_handler(void) {
    g_panic_handler_decl = NULL;
    for (int i = 0; i < g_function_count; i++) {
        ASTNode *decl = g_functions[i].decl;
        if (!decl || !decl->is_panic_handler)
            continue;
        if (g_panic_handler_decl) {
            irgen_error_at(decl, "duplicate #[panic_handler] function");
            continue;
        }
        g_panic_handler_decl = decl;
        if (!decl->is_unsafe)
            irgen_error_at(decl, "'#[panic_handler]' function must be declared 'unsafe function'");
        if (!(decl->param_count == 1 && decl->param_types && decl->param_types[0] == TYPE_STRING &&
              decl->func_ret_type == TYPE_NEVER))
            irgen_error_at(decl,
                           "'#[panic_handler]' function must take exactly one String parameter "
                           "and return never");
    }
}

static void collect_symbols(ASTNode *program) {
    g_user_func_count = 0;
    g_extern_count = 0;
    g_global_array_count = 0;
    g_global_string_count = 0;
    g_global_var_count = 0;
    g_extern_var_count = 0;
    g_extern_immut_count = 0;
    g_extern_linker_count = 0;
    g_function_count = 0;
    g_enum_constant_count = 0;
    g_generic_template_count = 0;
    g_trait_count = 0;
    g_trait_impl_count = 0;
    g_panic_handler_decl = NULL;
    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *stmt = program->stmts[i];
        if (stmt->type == AST_TRAIT_DECL) {
            g_traits = (ASTNode **)grow_array(g_traits, &g_trait_cap, g_trait_count + 1,
                                              sizeof(ASTNode *));
            g_traits[g_trait_count++] = stmt;
        } else if (stmt->type == AST_IMPL_TRAIT) {
            g_trait_impls = (ASTNode **)grow_array(g_trait_impls, &g_trait_impl_cap,
                                                   g_trait_impl_count + 1, sizeof(ASTNode *));
            g_trait_impls[g_trait_impl_count++] = stmt;
        } else if (stmt->type == AST_FUNC_DEF) {
            if (stmt->func_type_param_count > 0) {
                /* 泛型函数模板：不参与普通重载，登记后等待实参推断单态化 */
                g_generic_templates = (GenericTemplate *)grow_array(
                    g_generic_templates, &g_generic_template_cap, g_generic_template_count + 1,
                    sizeof(GenericTemplate));
                g_generic_templates[g_generic_template_count].decl = stmt;
                g_generic_templates[g_generic_template_count].from_input =
                    (g_user_stmt_start >= 0 && i >= g_user_stmt_start);
                g_generic_template_count++;
            } else {
                add_function_symbol(stmt);
                add_name(&g_user_funcs, &g_user_func_count, &g_user_func_cap, stmt->func_name);
            }
        } else if (stmt->type == AST_EXTERN_DECL) {
            add_function_symbol(stmt);
            if (stmt->is_extern_decl == 2)
                add_name(&g_user_funcs, &g_user_func_count, &g_user_func_cap, stmt->func_name);
            else
                add_name(&g_externs, &g_extern_count, &g_extern_cap, stmt->func_name);
        } else if (stmt->type == AST_ARRAY_DECL) {
            add_global_array_named(stmt->array_name, stmt->var_type,
                                   type_agg_name_deep(stmt->var_type));
        } else if (stmt->type == AST_VAR_DECL) {
            add_global_var_named(stmt->var_name, stmt->var_type,
                                 type_agg_name_deep(stmt->var_type));
            if (stmt->var_type == TYPE_STRING)
                add_name(&g_global_strings, &g_global_string_count, &g_global_string_cap,
                         stmt->var_name);
        } else if (stmt->type == AST_STRUCT_DECL) {
            for (int m = 0; m < stmt->method_count; m++) {
                ASTNode *method = stmt->methods[m];
                add_function_symbol(method);
                add_name(&g_user_funcs, &g_user_func_count, &g_user_func_cap, method->func_name);
            }
        } else if (stmt->type == AST_ENUM_DECL) {
            for (int v = 0; v < stmt->enum_variant_count; v++) {
                char full_name[256];
                snprintf(full_name, sizeof(full_name), "%s_%s", stmt->enum_name,
                         stmt->enum_variant_names[v]);
                add_enum_constant_named(full_name, stmt->enum_variant_values[v]);
            }
        }
    }
    resolve_panic_handler();
    validate_trait_decls_and_impls();
}

/* ---- 局部变量环境 ---- */

static void genctx_init(GenCtx *cx, IrFunc *fn) {
    memset(cx, 0, sizeof(*cx));
    cx->locals = (GenLocal *)malloc(sizeof(GenLocal) * 16);
    cx->cap = 16;
    cx->count = 0;
    cx->fn = fn;
}

static void genctx_free(GenCtx *cx) {
    free(cx->locals);
    free(cx->ssa_env);
}

/* ---- SSA 双发射辅助 ---- */

static SsaValue ssa_invalid(void) {
    SsaValue v;
    memset(&v, 0, sizeof(v));
    v.id = -1;
    v.type = TYPE_VOID;
    v.name = NULL;
    v.kind = IRV_NONE;
    return v;
}

static int ssa_value_valid(SsaValue v) { return v.id >= 0; }

/* 受控标量子集类型白名单：整型/布尔/枚举/浮点 f32/f64、
 * 指针 pointer(T)、函数指针 function(...)、字符串 String。
 * （不含结构体、数组）。 */
static int ssa_scalar_ok(VarType t) {
    if (is_128bit_type(t))
        return 0;
    return type_is_integer(t) || t == TYPE_BOOL || type_is_enum(t) || is_float_type(t) ||
           type_is_pointer(t) || type_is_fn(t) || t == TYPE_STRING || t == TYPE_CSTR;
}

static SsaValue ssa_env_get(GenCtx *cx, const char *name) {
    for (int i = 0; i < cx->ssa_env_count; i++) {
        if (strcmp(cx->ssa_env[i].name, name) == 0)
            return cx->ssa_env[i].val;
    }
    return ssa_invalid();
}

static void ssa_env_set(GenCtx *cx, const char *name, SsaValue v) {
    for (int i = 0; i < cx->ssa_env_count; i++) {
        if (strcmp(cx->ssa_env[i].name, name) == 0) {
            cx->ssa_env[i].val = v;
            return;
        }
    }
    if (cx->ssa_env_count >= cx->ssa_env_cap) {
        cx->ssa_env_cap = cx->ssa_env_cap ? cx->ssa_env_cap * 2 : 16;
        cx->ssa_env = (SsaEnvEntry *)realloc(cx->ssa_env, sizeof(SsaEnvEntry) * cx->ssa_env_cap);
    }
    snprintf(cx->ssa_env[cx->ssa_env_count].name, sizeof(cx->ssa_env[cx->ssa_env_count].name), "%s",
             name);
    cx->ssa_env[cx->ssa_env_count].val = v;
    cx->ssa_env_count++;
}

/* 把当前值绑定到局部名，并发射一条 `x = <值>` 的定义指令（保持可读命名）。 */
static void ssa_bind_local(GenCtx *cx, const char *name, SsaValue val) {
    if (!cx->ssa_on || !ssa_value_valid(val))
        return;
    SsaValue def = ssa_value_new(g_ssa_prog, val.type, name);
    ssa_block_add_instr(cx->ssa_cur, IR_MOVE, val.name, val.type, def, 1, val, ssa_invalid(), 0, 0,
                        0);
    ssa_env_set(cx, name, def);
}

/* 快照当前值环境（分配内存，调用方负责释放）。 */
static void ssa_snapshot_env(GenCtx *cx, SsaEnvEntry **out, int *count) {
    int n = cx->ssa_env_count;
    *count = n;
    if (n == 0) {
        *out = NULL;
        return;
    }
    *out = (SsaEnvEntry *)malloc(sizeof(SsaEnvEntry) * n);
    memcpy(*out, cx->ssa_env, sizeof(SsaEnvEntry) * n);
}

/* 提取快照中的值数组（用于 jump/branch 实参，调用方负责释放）。 */
static SsaValue *ssa_snapshot_values(SsaEnvEntry *snap, int count) {
    if (count == 0)
        return NULL;
    SsaValue *vals = (SsaValue *)malloc(sizeof(SsaValue) * count);
    for (int i = 0; i < count; i++)
        vals[i] = snap[i].val;
    return vals;
}

/* 进入后继块：按快照创建块参数并重设值环境。 */
static void ssa_enter_block(GenCtx *cx, SsaBlock *blk, SsaEnvEntry *snap, int count) {
    cx->ssa_env_count = 0;
    for (int i = 0; i < count; i++) {
        SsaValue pv = ssa_block_add_param(g_ssa_prog, blk, snap[i].name, snap[i].val.type);
        ssa_env_set(cx, snap[i].name, pv);
    }
    cx->ssa_cur = blk;
}

/* 合并两个值环境快照的键集（join 块参数）：取交集并保持 a 的顺序，
 * 确保两侧分支都有合法的 SsaValue 传入 join 块（避免分支局部量泄入汇合参数）。 */
static SsaEnvEntry *ssa_merge_envs(SsaEnvEntry *a, int ac, SsaEnvEntry *b, int bc, int *out_count) {
    SsaEnvEntry *out = (SsaEnvEntry *)malloc(sizeof(SsaEnvEntry) * (ac > 0 ? ac : 1));
    int n = 0;
    for (int i = 0; i < ac; i++) {
        int found = 0;
        for (int j = 0; j < bc; j++) {
            if (strcmp(a[i].name, b[j].name) == 0) {
                found = 1;
                break;
            }
        }
        if (found)
            out[n++] = a[i];
    }
    *out_count = n;
    return out;
}

/* 逻辑短路 join 实参：首元素为结果值，其余为活跃键集的值。 */
static SsaValue *ssa_join_args(SsaValue result, SsaEnvEntry *live_snap, int live_count) {
    SsaValue *args = (SsaValue *)malloc(sizeof(SsaValue) * (live_count + 1));
    args[0] = result;
    for (int i = 0; i < live_count; i++)
        args[i + 1] = live_snap[i].val;
    return args;
}

/* 按合并后的键集，从某个快照提取对齐的实参数组（缺失键填 invalid）。 */
static SsaValue *ssa_args_for_keys(SsaEnvEntry *snap, int snap_count, SsaEnvEntry *keys,
                                   int key_count) {
    if (key_count == 0)
        return NULL;
    SsaValue *args = (SsaValue *)malloc(sizeof(SsaValue) * key_count);
    for (int i = 0; i < key_count; i++) {
        args[i] = ssa_invalid();
        for (int j = 0; j < snap_count; j++) {
            if (strcmp(snap[j].name, keys[i].name) == 0) {
                args[i] = snap[j].val;
                break;
            }
        }
    }
    return args;
}

static GenLocal *gen_find_local_raw(GenCtx *cx, const char *name) {
    for (int i = 0; i < cx->count; i++) {
        if (strcmp(cx->locals[i].name, name) == 0)
            return &cx->locals[i];
    }
    return NULL;
}

static GenLocal *gen_find_local(GenCtx *cx, const char *name) {
    for (int i = cx->match_bind_count - 1; i >= 0; i--) {
        if (strcmp(cx->match_binds[i].name, name) == 0)
            return &cx->match_binds[i].local;
    }
    return gen_find_local_raw(cx, name);
}

static GenLocal *gen_add_local_ex(GenCtx *cx, const char *name, VarType type,
                                  const char *struct_name, int is_array, int is_param,
                                  int is_string, int array_size, int declare) {
    GenLocal *existing = gen_find_local_raw(cx, name);
    if (existing)
        return existing;
    if (cx->count >= cx->cap) {
        cx->cap *= 2;
        cx->locals = (GenLocal *)realloc(cx->locals, sizeof(GenLocal) * cx->cap);
    }
    if (struct_name && struct_name[0]) {
        if (type == TYPE_STRUCT)
            type = type_make_struct(struct_name);
        else if (type == TYPE_ENUM)
            type = type_make_enum(struct_name);
    }
    GenLocal *v = &cx->locals[cx->count++];
    memset(v, 0, sizeof(*v));
    snprintf(v->name, sizeof(v->name), "%s", name);
    v->type = type;
    v->is_array = is_array;
    v->is_param = is_param;
    v->is_string = is_string;
    v->array_size = array_size;
    if (struct_name && (type_is_struct(type) || type_is_enum(type) || type_is_pointer(type)))
        snprintf(v->struct_name, sizeof(v->struct_name), "%s", struct_name);

    if (declare) {
        IrInstr *in = ir_emit(cx->fn, IR_LOCAL_DECL);
        in->a = ir_local_op(v->name, type, is_array, is_param, is_string);
        in->imm = array_size;
    }
    return v;
}

/* 生成唯一的隐藏局部变量名 */
static void hidden_name(GenCtx *cx, const char *prefix, char *out, size_t out_size) {
    snprintf(out, out_size, "__%s_%d", prefix, cx->fn->next_temp++);
}

/* ---- 类型推断 ---- */

static VarType expr_type_cx(GenCtx *cx, ASTNode *node);
static const char *expr_struct_name_cx(GenCtx *cx, ASTNode *node);
static VarType question_expr_type_cx(GenCtx *cx, ASTNode *node);
static IrOperand array_place_operand(GenCtx *cx, const char *name, const ASTNode *site);
static int expr_is_string_cx(GenCtx *cx, ASTNode *node);
static ASTNode *resolve_function_call(GenCtx *cx, const ASTNode *call);
static ASTNode *resolve_method_call(GenCtx *cx, const ASTNode *call);
static VarType fn_var_type(GenCtx *cx, const char *name);
static VarType fn_call_ret_type(VarType fn_type);
static int enum_variant_index(const EnumDef *def, const char *variant);
static IrOperand lower_struct_base(GenCtx *cx, ASTNode *node);
static IrOperand lower_struct_base_ex(GenCtx *cx, ASTNode *node, const char *expected_struct);
static EnumDef *question_scrutinee_enum(GenCtx *cx, ASTNode *scrut);
static int enum_is_result_shape(const EnumDef *def, int *ok_idx_out, int *err_idx_out);
static int trait_collect_methods(const ASTNode *tr, ASTNode **out, int cap, int depth);
static ASTNode *trait_named(const char *name);
static IrOperand lower_as_dynamic_to_slot(GenCtx *cx, ASTNode *node);

/* ---- ADR-0038：match 辅助（类型推断预览与绑定校验共用） ---- */

static int match_type_is_scalar(VarType t) {
    t = type_strip_const(t);
    if (type_is_param(t) || type_is_param_ptr(t))
        return 0;
    if (t == TYPE_VOID || type_is_struct(t) || type_is_enum(t) || t == TYPE_STRING)
        return 0;
    return type_is_integer(t) || is_float_type(t) || type_is_pointer(t) || type_is_fn(t);
}

static int match_integer_only(VarType t) {
    t = type_strip_const(t);
    if (t == TYPE_BOOL || t == TYPE_CHAR)
        return 0;
    return type_is_integer(t);
}

/* ADR-0048：聚合类型（TYPE_STRUCT / TYPE_ENUM）可作为 match 绑定、臂结果与 ? 负载。 */
static int match_type_is_aggregate(VarType t) {
    t = type_strip_const(t);
    return type_is_struct(t) || type_is_enum(t);
}

/* match 绑定与臂结果允许的类型：标量、聚合、() 或 never；TYPE_STRING / 数组 / void 继续拒绝。 */
static int match_type_supported(VarType t) {
    return t == TYPE_UNIT || t == TYPE_NEVER || match_type_is_scalar(t) ||
           match_type_is_aggregate(t);
}

static const char *canonical_agg_name(const char *name);

static const char *match_payload_struct_name(const EnumDef *def, int vidx, int j) {
    if (!def || !def->variant_payload_types || vidx < 0 || !def->variant_payload_types[vidx])
        return NULL;
    const char *n = type_aggregate_name(def->variant_payload_types[vidx][j]);
    if (!n || !n[0])
        return NULL;
    const char *cn = canonical_agg_name(n);
    return cn ? cn : n;
}

/* 聚合类型名归一化为注册表持有名的稳定指针（供 AST 节点借用保存）。 */
static const char *canonical_agg_name(const char *name) {
    if (!name || !name[0])
        return NULL;
    const char *en = enum_registry_resolve_name(name);
    if (en)
        return en;
    const char *sn = struct_registry_resolve_name(name);
    if (sn)
        return sn;
    return NULL;
}

/* BUG-093：解析期短名占位与模块重写后的 "<mod>__<Name>" 规范名可能同时留在
 * 枚举注册表；仅当一侧精确命中短名占位、另一侧是该短名的模块规范名时视为同一
 * 名义枚举，不放行两个不同模块的规范名互用。 */
static int enum_short_vs_canonical(const char *full, const char *short_name) {
    if (!full || !short_name || !short_name[0])
        return 0;
    size_t fl = strlen(full), sl = strlen(short_name);
    return fl > sl + 2 && full[fl - sl - 2] == '_' && full[fl - sl - 1] == '_' &&
           strcmp(full + (fl - sl), short_name) == 0 && enum_registry_lookup(full) != NULL;
}

/* 名义类型名比较：两侧都归一化为规范注册名后逐字比较（ADR-0048）。 */
static int agg_names_equal(VarType kind, const char *a, const char *b) {
    if (!a || !b)
        return 0;
    if (strcmp(a, b) == 0)
        return 1;
    kind = type_strip_const(kind);
    if (type_is_enum(kind)) {
        const char *ca = enum_registry_resolve_name(a);
        const char *cb = enum_registry_resolve_name(b);
        if (ca && cb && strcmp(ca, cb) == 0)
            return 1;
        if (ca && cb && strcmp(ca, a) == 0 && enum_short_vs_canonical(cb, a))
            return 1;
        if (ca && cb && strcmp(cb, b) == 0 && enum_short_vs_canonical(ca, b))
            return 1;
        return 0;
    }
    const char *ca = struct_registry_resolve_name(a);
    const char *cb = struct_registry_resolve_name(b);
    return ca && cb && strcmp(ca, cb) == 0;
}

/* 整数臂按字节宽度取最宽类型；其余必须逐位相同。 */
static VarType match_unify_pair(VarType a, VarType b, int *ok) {
    a = type_strip_const(a);
    b = type_strip_const(b);
    if (a == TYPE_NEVER) {
        *ok = 1;
        return b;
    }
    if (b == TYPE_NEVER) {
        *ok = 1;
        return a;
    }
    if (a == b) {
        *ok = 1;
        return a;
    }
    if (match_integer_only(a) && match_integer_only(b)) {
        *ok = 1;
        return type_size(a) >= type_size(b) ? a : b;
    }
    *ok = 0;
    return a;
}

static const char *match_type_display_into(VarType t, const char *name, char *buf, size_t n) {
    t = type_strip_const(t);
    if ((type_is_struct(t) || type_is_enum(t)) && name && name[0])
        snprintf(buf, n, "%s", name);
    else
        snprintf(buf, n, "%s", var_type_name(t));
    return buf;
}

static EnumDef *match_scrutinee_enum(GenCtx *cx, ASTNode *scrut) {
    if (!scrut || scrut->type != AST_IDENT)
        return NULL;
    GenLocal *v = gen_find_local(cx, scrut->value);
    if (v) {
        if (type_is_enum(v->type) && v->struct_name[0])
            return enum_registry_lookup(v->struct_name);
        return NULL;
    }
    if (type_is_enum(find_global_var_type(scrut->value))) {
        const char *gs = find_global_var_struct_name(scrut->value);
        if (gs && gs[0])
            return enum_registry_lookup(gs);
    }
    return NULL;
}

static int ast_is_unsuffixed_int_lit(ASTNode *node) {
    if (!node || node->type != AST_NUMBER || !node->value)
        return 0;
    size_t n = strlen(node->value);
    if (n >= 4) {
        const char *suf = node->value + (n - 4);
        if (strcmp(suf, "i128") == 0 || strcmp(suf, "u128") == 0)
            return 0;
    }
    return 1;
}

static int parse_uint_literal_u64(const char *text, unsigned long long *out) {
    char clean[128];
    size_t n = 0;
    if (!text)
        return 0;
    for (const char *p = text; *p && n < sizeof(clean) - 1; p++) {
        if (*p != '_')
            clean[n++] = *p;
    }
    clean[n] = '\0';
    int base = 10;
    const char *digits = clean;
    if (clean[0] == '0' && (clean[1] == 'x' || clean[1] == 'X')) {
        base = 16;
        digits = clean + 2;
    } else if (clean[0] == '0' && (clean[1] == 'o' || clean[1] == 'O')) {
        base = 8;
        digits = clean + 2;
    } else if (clean[0] == '0' && (clean[1] == 'b' || clean[1] == 'B')) {
        base = 2;
        digits = clean + 2;
    }
    if (!digits[0])
        return 0;
    errno = 0;
    char *end = NULL;
    unsigned long long v = strtoull(digits, &end, base);
    if (errno == ERANGE || end == digits || (end && *end != '\0'))
        return 0;
    if (out)
        *out = v;
    return 1;
}

static int is_contextual_int_type(VarType t) {
    t = type_strip_const(t);
    return type_is_integer(t) && t != TYPE_BOOL && !is_128bit_type(t);
}

static const char *int_type_label(VarType t) {
    t = type_strip_const(t);
    switch (t) {
    case TYPE_I8:
        return "i8";
    case TYPE_I16:
        return "i16";
    case TYPE_I32:
        return "i32";
    case TYPE_INT:
        return "int";
    case TYPE_I64:
        return "i64";
    case TYPE_ISIZE:
        return "isize";
    case TYPE_U8:
        return "u8";
    case TYPE_U16:
        return "u16";
    case TYPE_U32:
        return "u32";
    case TYPE_U64:
        return "u64";
    case TYPE_USIZE:
        return "usize";
    default:
        return "int";
    }
}

static int ast_is_contextual_int_lit(ASTNode *node, ASTNode **out_num, int *out_neg,
                                     int *out_bitnot) {
    if (!node)
        return 0;
    if (ast_is_unsuffixed_int_lit(node)) {
        if (out_num)
            *out_num = node;
        if (out_neg)
            *out_neg = 0;
        if (out_bitnot)
            *out_bitnot = 0;
        return 1;
    }
    if (node->type == AST_UNARY && node->unary_op && node->unary_expr &&
        ast_is_unsuffixed_int_lit(node->unary_expr)) {
        if (strcmp(node->unary_op, "-") == 0) {
            if (out_num)
                *out_num = node->unary_expr;
            if (out_neg)
                *out_neg = 1;
            if (out_bitnot)
                *out_bitnot = 0;
            return 1;
        }
        if (strcmp(node->unary_op, "~") == 0) {
            if (out_num)
                *out_num = node->unary_expr;
            if (out_neg)
                *out_neg = 0;
            if (out_bitnot)
                *out_bitnot = 1;
            return 1;
        }
    }
    return 0;
}

static int int_lit_fits_type(ASTNode *node, VarType target, int emit_err) {
    ASTNode *num = NULL;
    int neg = 0, bitnot = 0;
    if (!ast_is_contextual_int_lit(node, &num, &neg, &bitnot))
        return 1;
    target = type_strip_const(target);
    if (!is_contextual_int_type(target))
        return 1;
    unsigned long long mag = 0;
    int ok = parse_uint_literal_u64(num->value, &mag);
    int fits = 0;
    if (ok) {
        int bits = type_size(target) * 8;
        int is_signed = is_signed_integer_type(target);
        if (bitnot) {
            if (bits >= 64) {
                fits = 1;
            } else {
                unsigned long long umax = (1ULL << bits) - 1ULL;
                fits = (mag <= umax);
            }
        } else if (is_signed) {
            unsigned long long smax =
                (bits >= 64) ? 0x7FFFFFFFFFFFFFFFULL : ((1ULL << (bits - 1)) - 1ULL);
            unsigned long long smin_mag = (bits >= 64) ? (1ULL << 63) : (1ULL << (bits - 1));
            fits = neg ? (mag <= smin_mag) : (mag <= smax);
        } else {
            unsigned long long umax =
                (bits >= 64) ? 0xFFFFFFFFFFFFFFFFULL : ((1ULL << bits) - 1ULL);
            fits = (!neg && mag <= umax);
        }
    }
    if (!fits && emit_err) {
        char msg[128];
        snprintf(msg, sizeof(msg), "integer literal out of range for '%s'", int_type_label(target));
        irgen_error_at(node, msg);
    }
    return fits;
}

static int eval_contextual_int_lit_bits(ASTNode *node, VarType target, long long *out_bits) {
    ASTNode *num = NULL;
    int neg = 0, bitnot = 0;
    if (!ast_is_contextual_int_lit(node, &num, &neg, &bitnot))
        return 0;
    target = type_strip_const(target);
    unsigned long long mag = 0;
    if (!parse_uint_literal_u64(num->value, &mag))
        return 0;
    unsigned long long val = mag;
    if (neg)
        val = 0ULL - mag;
    else if (bitnot) {
        int bits = type_size(target) * 8;
        unsigned long long inv = ~mag;
        if (bits < 64 && !is_signed_integer_type(target))
            inv &= (1ULL << bits) - 1ULL;
        val = inv;
    }
    if (out_bits)
        *out_bits = (long long)val;
    return 1;
}

static IrOperand lower_expr_expected(GenCtx *cx, ASTNode *node, VarType expected);

/* ADR-0069：解析 Range(T) / RangeInclusive(T) 端点类型并按需实例化泛型结构体 */
static int range_resolve_cx(GenCtx *cx, ASTNode *node, const char *expected_struct,
                            VarType *out_elem_type, const char **out_sname, int emit_err) {
    if (!node || node->type != AST_RANGE || !node->left || !node->right)
        return 0;
    int is_inc = (node->binary_op && strcmp(node->binary_op, "..=") == 0);
    const char *base_name = is_inc ? "RangeInclusive" : "Range";
    VarType exp_et = TYPE_VOID;
    int has_exp = 0;
    if (expected_struct) {
        size_t blen = strlen(base_name);
        if (strncmp(expected_struct, base_name, blen) == 0 &&
            strncmp(expected_struct + blen, "__T", 3) == 0 &&
            struct_registry_lookup(expected_struct) != NULL) {
            exp_et = struct_registry_field_type(expected_struct, "start");
            if (type_is_integer(exp_et))
                has_exp = 1;
        }
    }
    VarType lt = expr_type_cx(cx, node->left);
    VarType rt = expr_type_cx(cx, node->right);
    if (!type_is_integer(lt) || !type_is_integer(rt) || type_strip_const(lt) == TYPE_BOOL ||
        type_strip_const(rt) == TYPE_BOOL) {
        if (emit_err)
            irgen_error_at(node, "range endpoints must be integer types");
        return 0;
    }
    int l_lit = ast_is_unsuffixed_int_lit(node->left);
    int r_lit = ast_is_unsuffixed_int_lit(node->right);
    VarType et = lt;
    if (has_exp && l_lit && r_lit) {
        et = exp_et;
    } else if (l_lit && !r_lit) {
        et = rt;
    } else if (!l_lit && r_lit) {
        et = lt;
    } else if (lt != rt) {
        if (has_exp && l_lit) {
            et = exp_et;
        } else if (has_exp && r_lit) {
            et = exp_et;
        } else {
            if (emit_err)
                irgen_error_at(node, "range endpoints must have matching types");
            return 0;
        }
    }
    if (out_elem_type)
        *out_elem_type = et;
    TypeAliasDef *def = type_alias_lookup(base_name);
    if (!def) {
        if (emit_err) {
            char msg[128];
            snprintf(msg, sizeof(msg), "range type '%s' not found (import \"core\")", base_name);
            irgen_error_at(node, msg);
        }
        return 0;
    }
    TypeArg arg;
    memset(&arg, 0, sizeof(arg));
    arg.type = et;
    char *mangled = generic_struct_instantiate(def, &arg, 1);
    if (!mangled) {
        if (emit_err) {
            char msg[128];
            snprintf(msg, sizeof(msg), "failed to instantiate range type '%s'", base_name);
            irgen_error_at(node, msg);
        }
        return 0;
    }
    if (out_sname) {
        StructDef *sd = struct_registry_lookup(mangled);
        *out_sname = sd ? sd->name : mangled;
    }
    free(mangled);
    return 1;
}

static VarType tuple_expr_type_cx(GenCtx *cx, ASTNode *node) {
    if (!node || node->type != AST_TUPLE_LIT || node->arg_count <= 0)
        return TYPE_UNIT;
    VarType *elems = (VarType *)malloc(sizeof(VarType) * node->arg_count);
    for (int i = 0; i < node->arg_count; i++)
        elems[i] = expr_type_cx(cx, node->args[i]);
    VarType tt = tuple_register_type(elems, node->arg_count);
    free(elems);
    return tt;
}

static int match_pattern_is_irrefutable(ASTNode *pat) {
    if (!pat)
        return 1;
    if (pat->type == AST_IDENT || pat->type == AST_UNIT)
        return 1;
    if (pat->type == AST_TUPLE_LIT) {
        for (int i = 0; i < pat->arg_count; i++) {
            if (!match_pattern_is_irrefutable(pat->args[i]))
                return 0;
        }
        return 1;
    }
    return 0;
}

static void match_push_pattern_preview(GenCtx *cx, ASTNode *pat, VarType pt, const char *ps) {
    if (!pat)
        return;
    if (pat->type == AST_IDENT) {
        const char *bn = pat->value ? pat->value : "";
        if (strcmp(bn, "_") == 0 || cx->match_bind_count >= 64)
            return;
        MatchBindEntry *e = &cx->match_binds[cx->match_bind_count++];
        memset(e, 0, sizeof(*e));
        snprintf(e->name, sizeof(e->name), "%s", bn);
        snprintf(e->local.name, sizeof(e->local.name), "%s", bn);
        e->local.type = pt;
        if (ps)
            snprintf(e->local.struct_name, sizeof(e->local.struct_name), "%s", ps);
        return;
    }
    if (pat->type == AST_TUPLE_LIT && ps && type_is_tuple(pt)) {
        StructDef *sd = struct_registry_lookup(ps);
        if (!sd)
            return;
        for (int i = 0; i < pat->arg_count && i < sd->field_count; i++) {
            char fname[32];
            snprintf(fname, sizeof(fname), "_%d", i);
            VarType ft = struct_registry_field_type(ps, fname);
            const char *fs = struct_registry_field_struct_name(ps, fname);
            match_push_pattern_preview(cx, pat->args[i], ft, fs);
        }
    }
}

/* 只压入绑定类型预览（不发射 IR / 不新增局部），返回旧表深度。 */
static int match_push_preview_bindings(GenCtx *cx, const EnumDef *def, int vidx, ASTNode *arm) {
    int saved = cx->match_bind_count;
    if (!arm)
        return saved;
    if (arm->match_pattern) {
        VarType st = expr_type_cx(cx, arm->match_pattern);
        (void)st;
        return saved;
    }
    if (!def || vidx < 0)
        return saved;
    int pc = def->variant_payload_counts ? def->variant_payload_counts[vidx] : 0;
    for (int j = 0; j < pc && j < arm->param_count; j++) {
        VarType pt = def->variant_payload_types[vidx][j];
        const char *ps = match_payload_struct_name(def, vidx, j);
        match_push_pattern_preview(cx, arm->params[j], pt, ps);
    }
    return saved;
}

/* 未降级前的 match 类型查询：按第一臂预览推断结果类型。 */
static VarType match_expr_type_cx(GenCtx *cx, ASTNode *node) {
    if (!node || node->match_arm_count <= 0)
        return TYPE_I32;
    ASTNode *arm = node->match_arms[0];
    if (arm->match_pattern) {
        VarType st = expr_type_cx(cx, node->expr);
        const char *ss = expr_struct_name_cx(cx, node->expr);
        int saved = cx->match_bind_count;
        match_push_pattern_preview(cx, arm->match_pattern, st, ss);
        VarType t = expr_type_cx(cx, arm->expr);
        cx->match_bind_count = saved;
        return t;
    }
    EnumDef *def = match_scrutinee_enum(cx, node->expr);
    if (!def)
        return TYPE_I32;
    int vidx = -1;
    if (arm->value && strcmp(arm->value, "_") != 0)
        vidx = enum_variant_index(def, arm->value);
    int saved = match_push_preview_bindings(cx, def, vidx, arm);
    VarType t = expr_type_cx(cx, arm->expr);
    cx->match_bind_count = saved;
    return t;
}

static int expr_is_float_cx(GenCtx *cx, ASTNode *node) {
    return is_float_type(expr_type_cx(cx, node));
}

static int expr_is_f64_cx(GenCtx *cx, ASTNode *node) { return expr_type_cx(cx, node) == TYPE_F64; }

static const char *expr_struct_name_cx(GenCtx *cx, ASTNode *node) {
    if (!node)
        return NULL;
    if (node->type == AST_IDENT) {
        GenLocal *v = gen_find_local(cx, node->value);
        if (v)
            return v->struct_name[0] ? v->struct_name : NULL;
        return find_global_var_struct_name(node->value);
    }
    if (node->type == AST_ARRAY_ACCESS) {
        GenLocal *v = gen_find_local(cx, node->array_access_name);
        if (v)
            return v->struct_name[0] ? v->struct_name : NULL;
        return find_global_array_struct_name(node->array_access_name);
    }
    if (node->type == AST_FIELD_ACCESS) {
        const char *obj_struct = expr_struct_name_cx(cx, node->field_object);
        if (!obj_struct)
            return NULL;
        return struct_registry_field_struct_name(obj_struct, node->field_name);
    }
    if (node->type == AST_FUNC_CALL) {
        VarType fp_type = fn_var_type(cx, node->call_name);
        if (type_is_fn(fp_type)) {
            const FnSig *sig = fn_sig_lookup(type_fn_sig(fp_type));
            return sig ? type_agg_name_deep(sig->ret_type) : NULL;
        }
        ASTNode *decl = resolve_function_call(cx, node);
        return decl ? type_agg_name_deep(decl->func_ret_type) : NULL;
    }
    if (node->type == AST_METHOD_CALL) {
        VarType arr_elem = TYPE_INT;
        if (node->call_name && receiver_is_fixed_array(cx, node->receiver, NULL, &arr_elem, NULL) &&
            strcmp(node->call_name, "get_unchecked") == 0)
            return type_agg_name_deep(arr_elem);
        if (is_builtin_arr_or_slice_method(cx, node))
            return NULL;
        if (node->call_name && strcmp(node->call_name, "as_str") == 0 &&
            type_strip_const(expr_type_cx(cx, node->receiver)) == TYPE_STRING)
            return NULL;
        const char *obj_struct = expr_struct_name_cx(cx, node->receiver);
        if (obj_struct) {
            VarType ft = struct_registry_field_type(obj_struct, node->call_name);
            if (type_is_fn(ft)) {
                const FnSig *sig = fn_sig_lookup(type_fn_sig(ft));
                return sig ? type_agg_name_deep(sig->ret_type) : NULL;
            }
        }
        ASTNode *decl = resolve_method_call(cx, node);
        return decl ? type_agg_name_deep(decl->func_ret_type) : NULL;
    }
    if (node->type == AST_TUPLE_LIT) {
        VarType tt = tuple_expr_type_cx(cx, node);
        return type_struct_name(tt);
    }
    if (node->type == AST_RANGE) {
        const char *rs = NULL;
        (void)range_resolve_cx(cx, node, NULL, NULL, &rs, 0);
        return rs;
    }
    if (node->type == AST_MATCH) {
        if (node->agg_struct_name && node->agg_struct_name[0])
            return node->agg_struct_name;
        if (node->match_arm_count <= 0)
            return NULL;
        ASTNode *arm = node->match_arms[0];
        if (arm->match_pattern) {
            VarType st = expr_type_cx(cx, node->expr);
            const char *ss = expr_struct_name_cx(cx, node->expr);
            int saved = cx->match_bind_count;
            match_push_pattern_preview(cx, arm->match_pattern, st, ss);
            const char *rn = expr_struct_name_cx(cx, arm->expr);
            cx->match_bind_count = saved;
            return canonical_agg_name(rn);
        }
        EnumDef *def = match_scrutinee_enum(cx, node->expr);
        if (!def)
            return NULL;
        int vidx = -1;
        if (arm->value && strcmp(arm->value, "_") != 0)
            vidx = enum_variant_index(def, arm->value);
        int saved = match_push_preview_bindings(cx, def, vidx, arm);
        const char *rn = expr_struct_name_cx(cx, arm->expr);
        cx->match_bind_count = saved;
        return canonical_agg_name(rn);
    }
    if (node->type == AST_QUESTION) {
        if (node->agg_struct_name && node->agg_struct_name[0])
            return node->agg_struct_name;
        EnumDef *def = question_scrutinee_enum(cx, node->expr);
        int ok_idx = -1, err_idx = -1;
        if (!enum_is_result_shape(def, &ok_idx, &err_idx))
            return NULL;
        return canonical_agg_name(match_payload_struct_name(def, ok_idx, 0));
    }
    if (node->type == AST_ENUM_VARIANT && node->enum_name && node->enum_name[0])
        return node->enum_name;
    return NULL;
}

static int expr_is_string_cx(GenCtx *cx, ASTNode *node) {
    if (!node)
        return 0;
    if (node->type == AST_STRING || node->type == AST_BUILD_CONST)
        return 1;
    if (node->type == AST_IDENT) {
        GenLocal *v = gen_find_local(cx, node->value);
        if (v && v->is_string)
            return 1;
        return is_global_string(node->value);
    }
    if (node->type == AST_FUNC_CALL) {
        VarType fp_type = fn_var_type(cx, node->call_name);
        if (type_is_fn(fp_type))
            return fn_call_ret_type(fp_type) == TYPE_STRING;
        ASTNode *decl = resolve_function_call(cx, node);
        return decl && decl->func_ret_type == TYPE_STRING;
    }
    if (node->type == AST_FIELD_ACCESS) {
        const char *obj_struct = expr_struct_name_cx(cx, node->field_object);
        if (!obj_struct)
            return 0;
        return struct_registry_field_type(obj_struct, node->field_name) == TYPE_STRING;
    }
    if (node->type == AST_METHOD_CALL) {
        if (is_builtin_arr_or_slice_method(cx, node))
            return 0;
        if (node->call_name && strcmp(node->call_name, "as_str") == 0 &&
            type_strip_const(expr_type_cx(cx, node->receiver)) == TYPE_STRING)
            return 0;
        const char *obj_struct = expr_struct_name_cx(cx, node->receiver);
        if (obj_struct) {
            VarType ft = struct_registry_field_type(obj_struct, node->call_name);
            if (type_is_fn(ft))
                return fn_call_ret_type(ft) == TYPE_STRING;
        }
        ASTNode *decl = resolve_method_call(cx, node);
        return decl && decl->func_ret_type == TYPE_STRING;
    }
    return 0;
}

/* 标识符若解析为函数类型的局部/全局变量，返回该类型；否则 TYPE_VOID。 */
static VarType fn_var_type(GenCtx *cx, const char *name) {
    if (!name)
        return TYPE_VOID;
    GenLocal *v = gen_find_local(cx, name);
    if (v && type_is_fn(v->type))
        return v->type;
    if (is_global_var(name)) {
        VarType gt = find_global_var_type(name);
        if (type_is_fn(gt))
            return gt;
    }
    return TYPE_VOID;
}

/* 函数调用结果：函数指针的注册签名中记录返回类型。 */
static VarType fn_call_ret_type(VarType fn_type) {
    const FnSig *sig = fn_sig_lookup(type_fn_sig(fn_type));
    return sig ? sig->ret_type : TYPE_INT;
}

static VarType expr_type_cx(GenCtx *cx, ASTNode *node) {
    if (!node)
        return TYPE_INT;
    switch (node->type) {
    case AST_FLOAT: {
        const char *v = node->value;
        int len = (int)strlen(v);
        int has_e = 0, digits_after_dot = 0, after_dot = 0;
        for (int i = 0; i < len; i++) {
            if (v[i] == 'e' || v[i] == 'E') {
                has_e = 1;
                break;
            }
            if (after_dot)
                digits_after_dot++;
            if (v[i] == '.')
                after_dot = 1;
        }
        if (has_e || digits_after_dot > 7)
            return TYPE_F64;
        double d = atof(v);
        if (d != (double)(float)d)
            return TYPE_F64;
        return TYPE_F32;
    }
    case AST_NUMBER: {
        if (literal_has_int128_suffix(node->value)) {
            unsigned long long lo = 0, hi = 0;
            int uns = 0;
            if (!parse_int128_literal(node->value, &lo, &hi, &uns))
                irgen_error_at(node, uns ? "integer literal out of range for u128"
                                         : "integer literal out of range for i128");
            return uns ? TYPE_U128 : TYPE_I128;
        }
        long long value = parse_int_literal(node->value);
        return (value > 2147483647LL || value < -2147483648LL) ? TYPE_I64 : TYPE_I32;
    }
    case AST_ENUM_VARIANT: {
        EnumDef *ed = enum_registry_lookup(node->enum_name);
        return type_make_enum(ed ? ed->name : node->enum_name);
    }
    case AST_MATCH:
        if (node->var_type != TYPE_VOID)
            return node->var_type;
        return match_expr_type_cx(cx, node);
    case AST_QUESTION:
        if (node->var_type != TYPE_VOID)
            return node->var_type;
        return question_expr_type_cx(cx, node);
    case AST_STRING:
        return TYPE_STRING;
    case AST_BUILD_CONST:
        return TYPE_STRING;
    case AST_CSTRING:
        return TYPE_CSTR;
    case AST_RUNE:
        return TYPE_RUNE;
    case AST_UNIT:
        return TYPE_UNIT;
    case AST_TUPLE_LIT:
        return tuple_expr_type_cx(cx, node);
    case AST_RANGE: {
        VarType et = TYPE_I32;
        const char *rs = NULL;
        if (range_resolve_cx(cx, node, NULL, &et, &rs, 0) && rs)
            return type_make_struct(rs);
        return TYPE_VOID;
    }
    case AST_NULL:
        return type_make_pointer(TYPE_VOID);
    case AST_CAST:
        return node->var_type;
    case AST_SIZEOF:
    case AST_ALIGNOF:
    case AST_OFFSETOF:
        return TYPE_USIZE;
    case AST_COMPTIME_BLOCK:
        return TYPE_I64;
    case AST_IDENT: {
        GenLocal *v = gen_find_local(cx, node->value);
        if (v)
            return v->is_array ? type_make_pointer(v->type) : v->type;
        if (is_global_array(node->value))
            return type_make_pointer(find_global_array_type(node->value));
        if (is_global_string(node->value))
            return TYPE_STRING;
        return find_global_var_type(node->value);
    }
    case AST_BINARY: {
        VarType lt = expr_type_cx(cx, node->left);
        VarType rt = expr_type_cx(cx, node->right);
        if (type_is_pointer(lt)) {
            if (strcmp(node->binary_op, "+") == 0 ||
                (strcmp(node->binary_op, "-") == 0 && !type_is_pointer(rt)))
                return lt;
            if (strcmp(node->binary_op, "-") == 0 && type_is_pointer(rt))
                return TYPE_ISIZE;
            if (strcmp(node->binary_op, "==") == 0 || strcmp(node->binary_op, "!=") == 0)
                return TYPE_BOOL;
        } else if (type_is_pointer(rt) && strcmp(node->binary_op, "+") == 0) {
            return rt;
        }
        if (is_128bit_type(lt) || is_128bit_type(rt)) {
            int is_comparison =
                strcmp(node->binary_op, "==") == 0 || strcmp(node->binary_op, "!=") == 0 ||
                strcmp(node->binary_op, "<") == 0 || strcmp(node->binary_op, "<=") == 0 ||
                strcmp(node->binary_op, ">") == 0 || strcmp(node->binary_op, ">=") == 0;
            if (is_comparison)
                return TYPE_I32;
            int is_shift = strcmp(node->binary_op, "<<") == 0 || strcmp(node->binary_op, ">>") == 0;
            if (is_shift)
                return (is_128bit_type(lt) ? lt : rt) == TYPE_U128 ? TYPE_U128 : TYPE_I128;
            return (lt == TYPE_U128 || rt == TYPE_U128) ? TYPE_U128 : TYPE_I128;
        }
        if (is_float_type(lt) || is_float_type(rt)) {
            if (strcmp(node->binary_op, "==") == 0 || strcmp(node->binary_op, "!=") == 0 ||
                strcmp(node->binary_op, "<") == 0 || strcmp(node->binary_op, "<=") == 0 ||
                strcmp(node->binary_op, ">") == 0 || strcmp(node->binary_op, ">=") == 0 ||
                strcmp(node->binary_op, "&&") == 0 || strcmp(node->binary_op, "||") == 0)
                return TYPE_I32;
            if (lt == TYPE_F64 || rt == TYPE_F64)
                return TYPE_F64;
            return TYPE_F32;
        }
        int is_shift = strcmp(node->binary_op, "<<") == 0 || strcmp(node->binary_op, ">>") == 0;
        int is_comparison =
            strcmp(node->binary_op, "==") == 0 || strcmp(node->binary_op, "!=") == 0 ||
            strcmp(node->binary_op, "<") == 0 || strcmp(node->binary_op, "<=") == 0 ||
            strcmp(node->binary_op, ">") == 0 || strcmp(node->binary_op, ">=") == 0;
        int shift_needs_wide = is_shift && node->right->type == AST_NUMBER &&
                               parse_int_literal(node->right->value) >= 32;
        if (is_64bit_type(lt) || is_64bit_type(rt) || shift_needs_wide) {
            if (is_comparison)
                return TYPE_I64;
            int result_unsigned =
                is_shift ? (is_64bit_type(lt) ? is_unsigned_64_type(lt) : is_unsigned_32_type(lt))
                         : ((is_64bit_type(lt) && is_unsigned_64_type(lt)) ||
                            (is_64bit_type(rt) && is_unsigned_64_type(rt)));
            return result_unsigned ? TYPE_U64 : TYPE_I64;
        }
        if (is_comparison)
            return TYPE_I32;
        if (is_shift)
            return is_unsigned_32_type(lt) ? TYPE_U32 : TYPE_I32;
        return (is_unsigned_32_type(lt) || is_unsigned_32_type(rt)) ? TYPE_U32 : TYPE_I32;
    }
    case AST_UNARY:
        if (strcmp(node->unary_op, "address") == 0) {
            if (node->unary_expr->type == AST_IDENT) {
                const char *name = node->unary_expr->value;
                GenLocal *v = gen_find_local(cx, name);
                /* 函数地址：ADR-0026，address(fn) 产生 function 类型。
                 * 重载时不猜测签名（返回 sig 0 占位），消歧在 lower_cast 完成。 */
                if (!v && !is_global_var(name) && !is_global_array(name) &&
                    !is_global_string(name)) {
                    int count = 0;
                    ASTNode *decl = find_function_decl_named(name, &count);
                    if (count == 1)
                        return type_make_fn(fn_sig_from_decl(decl));
                    if (count > 1)
                        return type_make_fn(0);
                }
                if ((v && v->is_array) || is_global_array(name))
                    return type_make_pointer(v ? v->type : find_global_array_type(name));
            }
            return type_make_pointer(expr_type_cx(cx, node->unary_expr));
        }
        if (strcmp(node->unary_op, "borrow") == 0 || strcmp(node->unary_op, "borrow_mut") == 0) {
            int is_mut = strcmp(node->unary_op, "borrow_mut") == 0;
            if (node->unary_expr->type == AST_IDENT) {
                const char *name = node->unary_expr->value;
                GenLocal *v = gen_find_local(cx, name);
                if ((v && v->is_array) || is_global_array(name)) {
                    VarType elem = v ? v->type : find_global_array_type(name);
                    return is_mut ? type_make_mref(elem) : type_make_ref(elem);
                }
            }
            VarType inner = expr_type_cx(cx, node->unary_expr);
            return is_mut ? type_make_mref(inner) : type_make_ref(inner);
        }
        if (strcmp(node->unary_op, "dereference") == 0) {
            VarType operand_type = expr_type_cx(cx, node->unary_expr);
            return type_is_pointer(operand_type) ? type_pointee(operand_type) : TYPE_INT;
        }
        return expr_type_cx(cx, node->unary_expr);
    case AST_FUNC_CALL: {
        VarType fp_type = fn_var_type(cx, node->call_name);
        if (type_is_fn(fp_type))
            return fn_call_ret_type(fp_type);
        if (strcmp(node->call_name, "read_file_arg") == 0)
            return TYPE_INT;
        if (strcmp(node->call_name, "as_dynamic") == 0) {
            if (node->arg_count == 2 && node->args[0] && node->args[0]->type == AST_IDENT &&
                node->args[0]->value) {
                return type_make_dyn_trait(node->args[0]->value);
            }
            return TYPE_VOID;
        }
        if (strcmp(node->call_name, "volatile_read") == 0) {
            if (node->arg_count != 1)
                return TYPE_INT;
            VarType vt = expr_type_cx(cx, node->args[0]);
            return type_is_pointer(vt) ? type_pointee(vt) : TYPE_INT;
        }
        if (strcmp(node->call_name, "atomic_load") == 0 ||
            strcmp(node->call_name, "atomic_fetch_add") == 0 ||
            strcmp(node->call_name, "atomic_exchange") == 0) {
            if (node->arg_count < 1)
                return TYPE_INT;
            VarType vt = expr_type_cx(cx, node->args[0]);
            if (!type_is_pointer(vt))
                return TYPE_INT;
            VarType pt = type_pointee(vt);
            int psz = type_is_integer(pt) ? type_size(pt) : 0;
            if (psz != 1 && psz != 2 && psz != 4 && psz != 8)
                return TYPE_INT;
            return pt;
        }
        if (strcmp(node->call_name, "atomic_compare_exchange") == 0)
            return TYPE_BOOL;
        if (strcmp(node->call_name, "linear_into_raw") == 0 ||
            strcmp(node->call_name, "linear_from_raw") == 0) {
            if (node->arg_count == 1)
                return expr_type_cx(cx, node->args[0]);
            return TYPE_VOID;
        }
        if (strcmp(node->call_name, "atomic_store") == 0 ||
            strcmp(node->call_name, "memory_barrier") == 0)
            return TYPE_VOID;
        if (strcmp(node->call_name, "panic") == 0)
            return TYPE_NEVER;
        if (strcmp(node->call_name, "cstr::from_ptr") == 0)
            return TYPE_CSTR;
        if (strcmp(node->call_name, "popcnt") == 0 || strcmp(node->call_name, "tzcnt") == 0 ||
            strcmp(node->call_name, "lzcnt") == 0)
            return TYPE_U64;
        ASTNode *decl = resolve_function_call(cx, node);
        return decl ? decl->func_ret_type : TYPE_INT;
    }
    case AST_ARRAY_ACCESS: {
        GenLocal *v = gen_find_local(cx, node->array_access_name);
        if (v)
            return v->type;
        return find_global_array_type(node->array_access_name);
    }
    case AST_FIELD_ACCESS: {
        if (node->field_name && strcmp(node->field_name, "len") == 0 &&
            type_strip_const(expr_type_cx(cx, node->field_object)) == TYPE_STR)
            return TYPE_USIZE;
        const char *obj_struct = expr_struct_name_cx(cx, node->field_object);
        if (!obj_struct)
            return TYPE_INT;
        return struct_registry_field_type(obj_struct, node->field_name);
    }
    case AST_METHOD_CALL: {
        const char *mname = node->call_name;
        VarType arr_elem = TYPE_INT;
        if (mname && receiver_is_fixed_array(cx, node->receiver, NULL, &arr_elem, NULL)) {
            if (strcmp(mname, "get_unchecked") == 0)
                return arr_elem;
            if (strcmp(mname, "set_unchecked") == 0)
                return TYPE_VOID;
        }
        if (mname && receiver_is_slice_or_str(cx, node->receiver, NULL)) {
            if (strcmp(mname, "get") == 0 || strcmp(mname, "get_unchecked") == 0)
                return TYPE_U8;
            if (strcmp(mname, "set") == 0 || strcmp(mname, "set_unchecked") == 0)
                return TYPE_VOID;
        }
        if (mname && strcmp(mname, "as_str") == 0 &&
            type_strip_const(expr_type_cx(cx, node->receiver)) == TYPE_STRING)
            return TYPE_STR;
        {
            VarType rvt = type_strip_const(expr_type_cx(cx, node->receiver));
            if (type_is_pointer(rvt) || type_is_ref(rvt) || type_is_mref(rvt))
                rvt = type_strip_const(type_pointee(rvt));
            if (type_is_dyn_trait(rvt) && mname) {
                const char *tname = type_dyn_trait_name(rvt);
                ASTNode *tr = tname ? trait_named(tname) : NULL;
                ASTNode *methods[64];
                int mc = tr ? trait_collect_methods(tr, methods, 64, 0) : 0;
                for (int k = 0; k < mc; k++) {
                    if (methods[k]->func_name && strcmp(methods[k]->func_name, mname) == 0)
                        return methods[k]->func_ret_type;
                }
            }
        }
        const char *obj_struct = expr_struct_name_cx(cx, node->receiver);
        if (obj_struct) {
            VarType ft = struct_registry_field_type(obj_struct, node->call_name);
            if (type_is_fn(ft))
                return fn_call_ret_type(ft);
        }
        ASTNode *decl = resolve_method_call(cx, node);
        return decl ? decl->func_ret_type : TYPE_INT;
    }
    default:
        return TYPE_INT;
    }
}

static int expr_is_array_argument(GenCtx *cx, ASTNode *node) {
    if (!node || node->type != AST_IDENT)
        return 0;
    GenLocal *local = gen_find_local(cx, node->value);
    if (local)
        return local->is_array;
    return is_global_array(node->value);
}

static void free_inferred_type_args(TypeArg *args, int count) {
    for (int i = 0; i < count; i++)
        free(args[i].type_name);
    free(args);
}

/* 由调用实参推断泛型函数模板的类型实参；冲突或无法确定时返回 NULL 并置错误。 */
static TypeArg *infer_type_args(GenCtx *cx, ASTNode *tmpl, const ASTNode *call, int *out_count) {
    *out_count = tmpl->func_type_param_count;
    if (*out_count <= 0)
        return NULL;
    TypeArg *args = (TypeArg *)calloc((size_t)*out_count, sizeof(TypeArg));
    int *seen = (int *)calloc((size_t)*out_count, sizeof(int));

    for (int i = 0; i < call->arg_count && i < tmpl->param_count; i++) {
        VarType pt = tmpl->param_types[i];
        int is_ptr = 0;
        if (type_is_param_ptr(pt))
            is_ptr = 1;
        else if (!type_is_param(pt))
            continue;
        int k = type_param_index(pt);
        if (k < 0 || k >= *out_count)
            continue;

        VarType actual = expr_type_cx(cx, call->args[i]);
        const char *actual_struct = expr_struct_name_cx(cx, call->args[i]);

        VarType resolved =
            is_ptr ? (type_is_pointer(actual) ? type_pointee(actual) : TYPE_VOID) : actual;
        const char *resolved_struct =
            (type_is_struct(resolved) || type_is_enum(resolved)) ? actual_struct : NULL;

        if (seen[k]) {
            if (args[k].type != resolved ||
                !struct_names_equal(args[k].type_name, resolved_struct)) {
                irgen_error_at(call, "conflicting inferred types for generic parameter");
                free_inferred_type_args(args, *out_count);
                free(seen);
                return NULL;
            }
            continue;
        }
        seen[k] = 1;
        args[k].type = resolved;
        args[k].type_name = resolved_struct ? strdup(resolved_struct) : NULL;
    }
    for (int k = 0; k < *out_count; k++) {
        if (!seen[k]) {
            free_inferred_type_args(args, *out_count);
            free(seen);
            return NULL;
        }
    }
    free(seen);
    return args;
}

/* ADR-0077 / CM-15 S2: 按声明顺序收集 trait 方法（父 trait 深度优先，去重，跳过空标记父 trait）。
 */
static int trait_collect_methods_rec(const ASTNode *tr, ASTNode **out, int count, int cap,
                                     int depth) {
    if (!tr || depth > 16)
        return count;
    for (int s = 0; s < tr->trait_super_count; s++) {
        ASTNode *super_tr = trait_named(tr->trait_supers[s]);
        if (super_tr)
            count = trait_collect_methods_rec(super_tr, out, count, cap, depth + 1);
    }
    for (int m = 0; m < tr->trait_method_count; m++) {
        ASTNode *sig = tr->trait_methods[m];
        if (!sig || !sig->func_name)
            continue;
        int dup = 0;
        for (int k = 0; k < count; k++) {
            if (out[k]->func_name && strcmp(out[k]->func_name, sig->func_name) == 0) {
                dup = 1;
                break;
            }
        }
        if (!dup && count < cap)
            out[count++] = sig;
    }
    return count;
}

static int trait_collect_methods(const ASTNode *tr, ASTNode **out, int cap, int depth) {
    return trait_collect_methods_rec(tr, out, 0, cap, depth);
}

static unsigned int dyn_fnv1a32(const char *s) {
    unsigned int h = 2166136261u;
    if (!s)
        return h;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h ^= (unsigned int)*p;
        h *= 16777619u;
    }
    return h;
}

static ASTNode *trait_find_impl_method(const ASTNode *method, const TypeArg *concrete,
                                       int allow_ptr_recv, int *out_is_ptr_recv) {
    if (out_is_ptr_recv)
        *out_is_ptr_recv = 0;
    for (int i = 0; i < g_function_count; i++) {
        ASTNode *impl = g_functions[i].decl;
        if (!impl->func_name || strcmp(impl->func_name, method->func_name) != 0)
            continue;
        if (impl->param_count != method->param_count + 1)
            continue;
        VarType p0 = type_strip_const(impl->param_types[0]);
        int is_ptr = 0;
        if (allow_ptr_recv && (type_is_pointer(p0) || type_is_ref(p0) || type_is_mref(p0))) {
            p0 = type_strip_const(type_pointee(p0));
            is_ptr = 1;
        }
        const char *impl_struct = type_struct_name(p0);
        if (concrete->type_name && concrete->type_name[0]) {
            if (!struct_names_equal(impl_struct, concrete->type_name))
                continue;
            const TypeDesc *id0 = type_table_get(p0);
            const TypeDesc *cd0 = type_table_get(concrete->type);
            if (!id0 || !cd0 || id0->kind != cd0->kind)
                continue;
        } else {
            if (p0 != concrete->type)
                continue;
        }
        int ok = 1;
        for (int k = 0; k < method->param_count; k++) {
            if (impl->param_types[k + 1] != method->param_types[k]) {
                ok = 0;
                break;
            }
            const char *a = type_struct_name(method->param_types[k]);
            const char *b = type_struct_name(impl->param_types[k + 1]);
            if (!struct_names_equal(a, b)) {
                ok = 0;
                break;
            }
        }
        if (!ok)
            continue;
        if (impl->func_ret_type != method->func_ret_type)
            continue;
        const char *ra = type_struct_name(method->func_ret_type);
        const char *rb = type_struct_name(impl->func_ret_type);
        if (!struct_names_equal(ra, rb))
            continue;
        if (out_is_ptr_recv)
            *out_is_ptr_recv = is_ptr;
        return impl;
    }
    return NULL;
}

static int trait_impl_has_method(const char *trait_name, const ASTNode *method,
                                 const TypeArg *concrete) {
    (void)trait_name;
    return trait_find_impl_method(method, concrete, 0, NULL) != NULL;
}

static int check_trait_satisfies(const ASTNode *tr, const TypeArg *arg, const ASTNode *site,
                                 int require_explicit, int depth) {
    if (!tr || depth > 16)
        return 1;
    /* 空体标记 trait 或声明了父 trait 的 trait：在约束点要求显式 impl Trait for Type; */
    if (require_explicit && (tr->trait_method_count == 0 || tr->trait_super_count > 0)) {
        if (!trait_has_explicit_impl(tr->trait_name, arg->type_name)) {
            char msg[320];
            snprintf(msg, sizeof(msg), "type '%s' does not implement trait '%s'",
                     arg->type_name ? arg->type_name : "type", tr->trait_name);
            irgen_error_at(site, msg);
            return 0;
        }
    }
    for (int s = 0; s < tr->trait_super_count; s++) {
        const char *sname = tr->trait_supers[s];
        ASTNode *super_tr = trait_named(sname);
        if (!super_tr) {
            char msg[192];
            snprintf(msg, sizeof(msg), "unknown supertrait '%s'", sname);
            irgen_error_at(tr, msg);
            return 0;
        }
        if (!check_trait_satisfies(super_tr, arg, site, 0, depth + 1))
            return 0;
    }
    for (int m = 0; m < tr->trait_method_count; m++) {
        ASTNode *sig = tr->trait_methods[m];
        if (!trait_impl_has_method(tr->trait_name, sig, arg)) {
            char msg[320];
            snprintf(
                msg, sizeof(msg),
                "type '%s' does not implement trait '%s': missing '%s' with matching signature",
                arg->type_name ? arg->type_name : "type", tr->trait_name,
                sig->func_name ? sig->func_name : "?");
            irgen_error_at(site, msg);
            return 0;
        }
    }
    return 1;
}

static int validate_dynamic_trait_object_safe(const ASTNode *tr, const ASTNode *site, int is_super,
                                              int depth) {
    if (!tr || depth > 16)
        return 1;
    /* ADR-0077 §3: 空体标记 trait 不能作为 dynamic(T) 对象（父 trait 为空标记时跳过）。 */
    if (tr->trait_method_count == 0 && tr->trait_super_count == 0) {
        if (is_super)
            return 1;
        char msg[256];
        snprintf(msg, sizeof(msg), "trait '%s' is not object-safe: empty marker trait",
                 tr->trait_name ? tr->trait_name : "?");
        irgen_error_at(site ? site : tr, msg);
        return 0;
    }
    int has_any_method = tr->trait_method_count > 0;
    for (int s = 0; s < tr->trait_super_count; s++) {
        const char *sname = tr->trait_supers[s];
        ASTNode *super_tr = trait_named(sname);
        if (!super_tr) {
            char msg[192];
            snprintf(msg, sizeof(msg), "unknown supertrait '%s'", sname ? sname : "?");
            irgen_error_at(site ? site : tr, msg);
            return 0;
        }
        if (super_tr->trait_method_count > 0)
            has_any_method = 1;
        if (!validate_dynamic_trait_object_safe(super_tr, site, 1, depth + 1))
            return 0;
    }
    if (!is_super && !has_any_method) {
        char msg[256];
        snprintf(msg, sizeof(msg), "trait '%s' is not object-safe: empty marker trait",
                 tr->trait_name ? tr->trait_name : "?");
        irgen_error_at(site ? site : tr, msg);
        return 0;
    }
    for (int m = 0; m < tr->trait_method_count; m++) {
        ASTNode *sig = tr->trait_methods[m];
        if (sig && sig->func_type_param_count > 0) {
            char msg[256];
            snprintf(msg, sizeof(msg), "trait '%s' is not object-safe: generic method '%s'",
                     tr->trait_name ? tr->trait_name : "?", sig->func_name ? sig->func_name : "?");
            irgen_error_at(site ? site : sig, msg);
            return 0;
        }
    }
    return 1;
}

static int validate_dynamic_trait_name(const char *tname, const ASTNode *site) {
    if (!tname || !tname[0]) {
        irgen_error_at(site, "unknown trait ''");
        return 0;
    }
    ASTNode *tr = trait_named(tname);
    if (!tr) {
        char msg[192];
        snprintf(msg, sizeof(msg), "unknown trait '%s'", tname);
        irgen_error_at(site, msg);
        return 0;
    }
    return validate_dynamic_trait_object_safe(tr, site, 0, 0);
}

static void validate_dynamic_trait_type(VarType t, const ASTNode *site) {
    t = type_strip_const(t);
    while (type_is_pointer(t) || type_is_ref(t) || type_is_mref(t))
        t = type_strip_const(type_pointee(t));
    if (type_is_dyn_trait(t))
        validate_dynamic_trait_name(type_dyn_trait_name(t), site);
}

static void validate_trait_decls_and_impls(void) {
    for (int i = 0; i < g_trait_count; i++) {
        ASTNode *tr = g_traits[i];
        for (int s = 0; s < tr->trait_super_count; s++) {
            const char *sname = tr->trait_supers[s];
            if (!trait_named(sname)) {
                char msg[192];
                snprintf(msg, sizeof(msg), "unknown supertrait '%s'", sname);
                irgen_error_at(tr, msg);
            }
        }
    }
    for (int i = 0; i < g_trait_impl_count; i++) {
        ASTNode *im = g_trait_impls[i];
        ASTNode *tr = trait_named(im->impl_trait_name);
        if (!tr) {
            char msg[192];
            snprintf(msg, sizeof(msg), "unknown trait '%s'", im->impl_trait_name);
            irgen_error_at(im, msg);
            continue;
        }
        TypeArg arg;
        memset(&arg, 0, sizeof(arg));
        arg.type_name = im->impl_target_type;
        arg.type = type_make_struct(im->impl_target_type);
        check_trait_satisfies(tr, &arg, im, 0, 0);
    }
    /* ADR-0077 / CM-15 S1: 校验所有顶层声明中出现的 dynamic(Trait) */
    for (int i = 0; i < g_function_count; i++) {
        ASTNode *fn = g_functions[i].decl;
        if (!fn)
            continue;
        validate_dynamic_trait_type(fn->func_ret_type, fn);
        for (int p = 0; p < fn->param_count; p++)
            validate_dynamic_trait_type(fn->param_types[p], fn);
    }
}

static int check_trait_bounds(const ASTNode *tmpl, const TypeArg *args, int arg_count,
                              const ASTNode *call) {
    if (!tmpl->func_type_bounds)
        return 1;
    for (int k = 0; k < tmpl->func_type_param_count && k < arg_count; k++) {
        const char *tname = tmpl->func_type_bounds[k];
        if (!tname)
            continue;
        ASTNode *tr = trait_named(tname);
        if (!tr) {
            char msg[192];
            snprintf(msg, sizeof(msg), "unknown trait '%s' in bound", tname);
            irgen_error_at(call, msg);
            return 0;
        }
        if (!check_trait_satisfies(tr, &args[k], call, 1, 0))
            return 0;
    }
    return 1;
}

/* 按实参实例化泛型函数；返回已注册的具体化函数声明（降级推迟到定点循环）。 */
static ASTNode *instantiate_generic_function(GenCtx *cx, GenericTemplate *gt, const ASTNode *call) {
    int arg_count = 0;
    TypeArg *args = infer_type_args(cx, gt->decl, call, &arg_count);
    if (!args) {
        irgen_error_at(call, "cannot infer type arguments for generic function");
        return NULL;
    }
    if (!check_trait_bounds(gt->decl, args, arg_count, call)) {
        free_inferred_type_args(args, arg_count);
        return NULL;
    }

    char *mangled = generic_mangled_name(gt->decl->func_name, args, arg_count);
    if (!mangled) {
        free_inferred_type_args(args, arg_count);
        return NULL;
    }

    ASTNode *existing = find_function_decl_named(mangled, NULL);
    if (existing) {
        free(mangled);
        free_inferred_type_args(args, arg_count);
        return existing;
    }

    ASTNode *inst = ast_clone_subst(gt->decl, args, arg_count);
    free_inferred_type_args(args, arg_count);
    if (!inst) {
        free(mangled);
        return NULL;
    }
    free(inst->func_name);
    inst->func_name = mangled;
    inst->func_type_param_count = 0;
    inst->func_type_params = NULL;

    add_function_symbol(inst);
    add_name(&g_user_funcs, &g_user_func_count, &g_user_func_cap, inst->func_name);
    generic_enqueue_inst(inst, gt->from_input);
    return inst;
}

static int is_io_print_name(const char *name) {
    if (!name)
        return 0;
    if (strcmp(name, "print") == 0 || strcmp(name, "println") == 0)
        return 1;
    const char *sep = strrchr(name, '_');
    if (sep && sep > name && sep[-1] == '_') {
        const char *base = sep + 1;
        if (strcmp(base, "print") == 0 || strcmp(base, "println") == 0)
            return 1;
    }
    return 0;
}

static ASTNode *resolve_function_call(GenCtx *cx, const ASTNode *call) {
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
        if (is_intrinsic(call->call_name))
            return NULL;
        GenericTemplate *gt = generic_template_named(call->call_name);
        if (gt)
            return instantiate_generic_function(cx, gt, call);
        char msg[192];
        snprintf(msg, sizeof(msg), "call to undeclared function '%s'",
                 call->call_name ? call->call_name : "?");
        irgen_error_at(call, msg);
        return NULL;
    }
    if (overload_count == 1)
        return single_match;

    ASTNode *match = NULL;
    int best_score = INT_MAX;
    int best_matches = 0;
    int has_contextual_lit = 0;
    int is_io_print_fn = is_io_print_name(call->call_name);
    if (!is_io_print_fn) {
        for (int arg = 0; arg < call->arg_count; arg++) {
            if (ast_is_contextual_int_lit(call->args[arg], NULL, NULL, NULL)) {
                has_contextual_lit = 1;
                break;
            }
        }
    }
    for (int i = 0; i < g_function_count; i++) {
        ASTNode *decl = g_functions[i].decl;
        if (strcmp(decl->func_name, call->call_name) != 0 || decl->param_count != call->arg_count)
            continue;

        int exact_match = 1;
        int score = 0;
        for (int arg = 0; arg < call->arg_count; arg++) {
            VarType actual_type = expr_type_cx(cx, call->args[arg]);
            VarType expected_type = decl->param_types[arg];
            int actual_array = expr_is_array_argument(cx, call->args[arg]);
            int expected_array = decl->is_array_param && decl->is_array_param[arg];
            if (actual_array != expected_array) {
                exact_match = 0;
                break;
            }
            if (!is_io_print_fn && ast_is_contextual_int_lit(call->args[arg], NULL, NULL, NULL) &&
                is_contextual_int_type(expected_type)) {
                if (!int_lit_fits_type(call->args[arg], expected_type, 0)) {
                    exact_match = 0;
                    break;
                }
                continue;
            }
            if (actual_type == expected_type) {
                if (!type_is_pointer(actual_type) && type_is_struct(actual_type)) {
                    const char *actual_struct = expr_struct_name_cx(cx, call->args[arg]);
                    const char *expected_struct = type_struct_name(decl->param_types[arg]);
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
                if (is_unsigned_32_type(actual_type) && is_signed_integer_type(expected_type) &&
                    type_size(expected_type) <= 4)
                    score += 5;
                continue;
            }
            if (is_float_type(actual_type) && is_float_type(expected_type)) {
                score += 1 + ((actual_type == TYPE_F64) != (expected_type == TYPE_F64));
                continue;
            }
            if ((type_is_integer(actual_type) && is_float_type(expected_type)) ||
                (is_float_type(actual_type) && type_is_integer(expected_type))) {
                int size_delta = type_size(actual_type) - type_size(expected_type);
                score += 4 + (size_delta < 0 ? -size_delta : size_delta);
                continue;
            }
            /* BUG-178 / TC-0368: aggregate lvalue may decay to pointer(T)/ref(T). */
            if (type_is_pointer(type_strip_const(expected_type)) &&
                (type_is_struct(type_strip_const(actual_type)) ||
                 type_is_enum(type_strip_const(actual_type)))) {
                const char *expected_agg = type_agg_name_deep(expected_type);
                const char *actual_agg = expr_struct_name_cx(cx, call->args[arg]);
                if (expected_agg && actual_agg &&
                    agg_names_equal(TYPE_STRUCT, actual_agg, expected_agg)) {
                    score += 2;
                    continue;
                }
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
    if (best_matches > 1) {
        if (has_contextual_lit) {
            char msg[192];
            snprintf(msg, sizeof(msg),
                     "ambiguous call to overloaded function '%s' for integer literal; "
                     "specify explicit type with cast(...)",
                     call->call_name ? call->call_name : "?");
            irgen_error_at(call, msg);
        } else {
            irgen_error_at(call, "ambiguous overloaded function call");
        }
    } else {
        irgen_error_at(call, "no matching overload for function call");
    }
    return NULL;
}

static ASTNode *find_method_decl(const char *cls, const char *method) {
    for (const char *c = cls; c;) {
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

static ASTNode *resolve_method_call(GenCtx *cx, const ASTNode *call) {
    const char *obj_struct = expr_struct_name_cx(cx, (ASTNode *)call->receiver);
    if (!obj_struct) {
        irgen_error_at(call, "method call on a value with unknown struct type");
        return NULL;
    }
    ASTNode *decl = find_method_decl(obj_struct, call->call_name);
    if (!decl) {
        irgen_error_at(call, "call to unknown method");
        return NULL;
    }
    return decl;
}

/* ---- IR 发射辅助 ---- */

static IrOperand emit_conv(GenCtx *cx, IrOperand src, VarType to, int mode) {
    if (src.kind == IRV_NONE)
        return src;
    SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand dst = ir_new_temp(cx->fn, to);
    IrInstr *in = ir_emit(cx->fn, IR_CAST);
    in->dst = dst;
    in->a = src;
    in->type = to;
    in->flags = mode;
    if (cx->ssa_on && ssa_scalar_ok(to) && ssa_value_valid(ssa_src)) {
        SsaValue res = ssa_value_new(g_ssa_prog, to, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_CAST, "cast", to, res, 1, ssa_src, ssa_invalid(), 0, 0,
                            mode);
        cx->ssa_last = res;
    } else if (cx->ssa_on && cx->ssa_func &&
               ((is_128bit_type(to) && is_float_type(src.type)) ||
                (is_float_type(to) && is_128bit_type(src.type)))) {
        cx->ssa_func->incomplete = 1;
    }
    return dst;
}

static IrOperand emit_tobool(GenCtx *cx, IrOperand src) {
    IrOperand dst = ir_new_temp(cx->fn, TYPE_I32);
    IrInstr *in = ir_emit(cx->fn, IR_TOBOOL);
    in->dst = dst;
    in->a = src;
    in->type = src.kind == IRV_NONE ? TYPE_I32 : src.type;
    return dst;
}

static IrOperand emit_move(GenCtx *cx, VarType type, IrOperand src) {
    IrOperand dst = ir_new_temp(cx->fn, type);
    IrInstr *in = ir_emit(cx->fn, IR_MOVE);
    in->dst = dst;
    in->a = src;
    in->type = type;
    return dst;
}

static IrOperand emit_lea(GenCtx *cx, IrOperand place, VarType ptr_type, const char *struct_name) {
    if (struct_name && struct_name[0] && type_is_pointer(ptr_type)) {
        VarType inner = type_pointee(ptr_type);
        if (inner == TYPE_STRUCT)
            ptr_type = type_make_pointer(type_make_struct(struct_name));
        else if (inner == TYPE_ENUM)
            ptr_type = type_make_pointer(type_make_enum(struct_name));
    }
    IrOperand dst = ir_new_temp(cx->fn, ptr_type);
    IrInstr *in = ir_emit(cx->fn, IR_LEA);
    in->dst = dst;
    in->a = place;
    in->type = ptr_type;
    return dst;
}

/* 保留 IrOperand 的种类与修饰位（IRV_LOCAL/IRV_GLOBAL/is_array/is_param/is_string）。 */
static SsaValue ssa_place_value(const IrOperand *place) {
    if (!place || !place->name || !place->name[0])
        return ssa_invalid();
    if (place->kind == IRV_GLOBAL)
        return ssa_value_global(g_ssa_prog, place->type, place->name, place->is_array,
                                place->is_string);
    if (place->kind == IRV_LOCAL)
        return ssa_value_local(g_ssa_prog, place->type, place->name, place->is_array,
                               place->is_param, place->is_string);
    if (place->kind == IRV_FUNC) {
        SsaValue v = ssa_value_new(g_ssa_prog, place->type, place->name);
        v.kind = IRV_FUNC;
        return v;
    }
    return ssa_value_new(g_ssa_prog, place->type, place->name);
}

/* address() 路径的 SSA 双发射：%t = lea %place。保留局部/全局/函数种类。 */
static void ssa_emit_lea(GenCtx *cx, IrOperand place, VarType ptr_type) {
    if (!cx->ssa_on)
        return;
    if (!ssa_scalar_ok(ptr_type)) {
        if (cx->ssa_func)
            cx->ssa_func->incomplete = 1;
        cx->ssa_last = ssa_invalid();
        return;
    }
    SsaValue res = ssa_value_new(g_ssa_prog, ptr_type, ssa_temp_name(g_ssa_prog));
    SsaValue place_v = ssa_place_value(&place);
    ssa_block_add_instr(cx->ssa_cur, IR_LEA, "lea", ptr_type, res, 1, place_v, ssa_invalid(), 0, 0,
                        0);
    cx->ssa_last = res;
}

static IrOperand lower_expr(GenCtx *cx, ASTNode *node);
static void lower_stmt(GenCtx *cx, ASTNode *node);
static IrOperand convert_to(GenCtx *cx, IrOperand value, VarType from, VarType to);
static IrOperand lower_match_expr(GenCtx *cx, ASTNode *node);
static IrOperand lower_question_expr(GenCtx *cx, ASTNode *node);

/* ---- ADR-0037：带负载枚举变体解析与判别位/负载写入 ---- */

static int enum_variant_index(const EnumDef *def, const char *variant) {
    if (!def || !variant)
        return -1;
    for (int i = 0; i < def->variant_count; i++)
        if (strcmp(def->variant_names[i], variant) == 0)
            return i;
    return -1;
}

static int enum_payload_type_match(VarType expected, const char *expected_name, VarType actual,
                                   const char *actual_name) {
    expected = type_strip_const(expected);
    actual = type_strip_const(actual);
    if (type_is_struct(expected) || type_is_enum(expected) || type_is_struct(actual) ||
        type_is_enum(actual)) {
        if (type_is_struct(expected) != type_is_struct(actual) ||
            type_is_enum(expected) != type_is_enum(actual))
            return 0;
        return agg_names_equal(expected, expected_name, actual_name);
    }
    if (expected == TYPE_UNIT || actual == TYPE_UNIT)
        return expected == actual;
    if (is_float_type(expected) || is_float_type(actual) || type_is_pointer(expected) ||
        type_is_pointer(actual) || type_is_fn(expected) || type_is_fn(actual))
        return expected == actual;
    /* 整数负载允许由窄整数扩宽（与既有 IR_STORE 的 convert_to 语义一致），
     * 拒绝窄化与浮点/整数混用。 */
    return type_is_integer(expected) && type_is_integer(actual) &&
           type_size(expected) >= type_size(actual);
}

/* 解析变体构造的枚举实例、校验实参个数/类型；失败时发诊断并返回 NULL。
 * expected_enum 是接收位置类型标注给出的枚举实例名（用于无负载变体推断）。 */
static EnumDef *resolve_payload_enum_variant(GenCtx *cx, ASTNode *node, const char *expected_enum) {
    if (!node || node->type != AST_ENUM_VARIANT)
        return NULL;
    EnumDef *base = enum_registry_lookup(node->enum_name);
    if (!base)
        return NULL;
    int vidx = enum_variant_index(base, node->value);
    if (vidx < 0)
        return NULL;

    const char *inst_name = base->name;
    int has_expected = 0;
    if (base->param_count > 0) {
        /* 期望枚举实例优先：元组字面量的成员类型由上下文定型，不能反推泛型实参
         * （例如 Option((i64, i64)) 的 Some((4, 6)) 不应被推断成 Option((i32, i32))）。 */
        if (expected_enum) {
            EnumDef *cand = enum_registry_lookup(expected_enum);
            size_t blen = strlen(base->name);
            if (cand && cand->param_count == 0 && strncmp(expected_enum, base->name, blen) == 0 &&
                strncmp(expected_enum + blen, "__T", 3) == 0) {
                inst_name = expected_enum;
                has_expected = 1;
            }
        }
        TypeArg *args = (TypeArg *)calloc((size_t)base->param_count, sizeof(TypeArg));
        int *known = (int *)calloc((size_t)base->param_count, sizeof(int));
        int pcount = base->variant_payload_counts ? base->variant_payload_counts[vidx] : 0;
        int nargs = node->arg_count < pcount ? node->arg_count : pcount;
        int consistent = 1;
        for (int j = 0; j < nargs && consistent; j++) {
            VarType pt = base->variant_payload_types[vidx][j];
            if (!type_is_param(pt))
                continue;
            int k = type_param_index(pt);
            if (k < 0 || k >= base->param_count)
                continue;
            ASTNode *arg = node->args[j];
            if (arg && arg->type == AST_NULL)
                continue;
            VarType at = expr_type_cx(cx, arg);
            const char *an = expr_struct_name_cx(cx, arg);
            if (at == TYPE_VOID) {
                consistent = 0;
                break;
            }
            char *owned = (type_is_struct(at) || type_is_enum(at)) && an ? strdup(an) : NULL;
            if (known[k]) {
                if (args[k].type != at ||
                    ((owned || args[k].type_name) &&
                     (!owned || !args[k].type_name || strcmp(owned, args[k].type_name) != 0)))
                    consistent = 0;
                free(owned);
            } else {
                args[k].type = at;
                args[k].type_name = owned;
                known[k] = 1;
            }
        }
        char *inferred = NULL;
        if (!has_expected && consistent) {
            int all = 1;
            for (int k = 0; k < base->param_count; k++)
                if (!known[k]) {
                    all = 0;
                    break;
                }
            if (all)
                inferred = generic_enum_instantiate(base, args, base->param_count);
        }
        for (int k = 0; k < base->param_count; k++)
            free(args[k].type_name);
        free(args);
        free(known);

        if (!has_expected && inferred)
            inst_name = inferred;
        if (!inferred && !has_expected) {
            char msg[192];
            snprintf(msg, sizeof(msg), "cannot infer type arguments for enum variant '%s::%s'",
                     node->enum_name, node->value);
            irgen_error_at(node, msg);
            return NULL;
        }
    }

    EnumDef *def = enum_registry_lookup(inst_name);
    if (!def)
        return NULL;
    int pcount = def->variant_payload_counts ? def->variant_payload_counts[vidx] : 0;
    if (node->arg_count != pcount) {
        char msg[192];
        if (pcount == 0)
            snprintf(msg, sizeof(msg), "enum variant '%s::%s' takes no payload arguments",
                     node->enum_name, node->value);
        else
            snprintf(msg, sizeof(msg),
                     "enum variant '%s::%s' expects %d payload argument%s, got %d", node->enum_name,
                     node->value, pcount, pcount == 1 ? "" : "s", node->arg_count);
        irgen_error_at(node, msg);
        return NULL;
    }
    for (int j = 0; j < pcount; j++) {
        VarType expected = def->variant_payload_types[vidx][j];
        const char *ename = type_agg_name_deep(expected);
        ASTNode *arg = node->args[j];
        if (arg && arg->type == AST_NULL && type_is_pointer(expected))
            continue;
        if (arg && arg->type == AST_TUPLE_LIT)
            continue; /* 元组字面量按载荷期望类型定型，元素做隐式转换 */
        if (!enum_payload_type_match(expected, ename, expr_type_cx(cx, arg),
                                     expr_struct_name_cx(cx, arg))) {
            char msg[192];
            snprintf(msg, sizeof(msg),
                     "payload type mismatch in argument %d of enum variant '%s::%s'", j + 1,
                     node->enum_name, node->value);
            irgen_error_at(arg, msg);
            return NULL;
        }
    }
    return def;
}

/* 在指针地址 addr 处清零整个枚举（判别位 + 负载区）；addr 已指向枚举基址。 */
static void emit_enum_zero_at(GenCtx *cx, IrOperand addr, SsaValue ssa_addr, const EnumDef *def) {
    if (!def || def->total_size <= 4)
        return;
    IrInstr *z = ir_emit(cx->fn, IR_ZERO_MEM);
    z->a = addr;
    z->imm = def->total_size;
    z->type = TYPE_ENUM;
    if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_addr)) {
        ssa_block_add_instr(cx->ssa_cur, IR_ZERO_MEM, "zero_mem", TYPE_ENUM, ssa_invalid(), 0,
                            ssa_addr, ssa_invalid(), 0, def->total_size, 0);
    }
}

static void emit_enum_zero(GenCtx *cx, IrOperand place, const EnumDef *def) {
    if (!def || def->total_size <= 4)
        return;
    IrOperand addr = emit_lea(cx, place, type_make_pointer(TYPE_ENUM), def->name);
    ssa_emit_lea(cx, place, type_make_pointer(TYPE_ENUM));
    SsaValue ssa_addr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    emit_enum_zero_at(cx, addr, ssa_addr, def);
}

/* 负载类型是否按内存块（取源地址整块复制）：结构体与带负载枚举是；
 * 无负载（tagless）枚举的表示是 4 字节标量值，按标量存储路径处理。 */
static int payload_type_is_block(VarType pt, const char *ps) {
    if (type_is_struct(pt))
        return 1;
    if (type_is_enum(pt)) {
        EnumDef *ed = enum_registry_lookup(ps);
        return ed && ed->payload_size > 0;
    }
    return 0;
}

/* 按布局把构造实参逐个写入 addr 指向的负载区；addr 已指向枚举基址。 */
static void emit_enum_payload_writes_at(GenCtx *cx, IrOperand addr, SsaValue ssa_addr,
                                        const EnumDef *def, int vidx, ASTNode *node) {
    if (!def->payload_size || !node->args || node->arg_count <= 0)
        return;
    int off = def->payload_offset;
    for (int j = 0; j < node->arg_count; j++) {
        VarType pt = def->variant_payload_types[vidx][j];
        const char *ps = type_aggregate_name(pt);
        int sz = 0, al = 1;
        enum_payload_layout(pt, &sz, &al);
        off = (off + al - 1) & ~(al - 1);
        IrOperand dst = addr;
        SsaValue ssa_dst = ssa_addr;
        if (off > 0) {
            dst = ir_new_temp(cx->fn, type_make_pointer(type_make_enum(def->name)));
            IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
            add->dst = dst;
            add->a = addr;
            add->imm = off;
            add->type = dst.type;
            if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_addr)) {
                ssa_dst = ssa_value_new(g_ssa_prog, dst.type, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", dst.type, ssa_dst, 1,
                                    ssa_addr, ssa_invalid(), 0, off, 0);
            } else {
                ssa_dst = ssa_invalid();
            }
        }
        if (pt == TYPE_UNIT) {
            (void)lower_expr(cx, node->args[j]);
            continue;
        }
        if (payload_type_is_block(pt, ps)) {
            /* ADR-0048：聚合负载按布局尺寸整块复制（不新增 IR/运行时 helper） */
            IrOperand src = lower_struct_base_ex(cx, node->args[j], ps);
            SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrInstr *cp = ir_emit(cx->fn, IR_STRUCT_COPY);
            cp->a = src;
            cp->b = dst;
            cp->imm = sz;
            cp->type = pt;
            if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_src) && ssa_value_valid(ssa_dst)) {
                ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", pt, ssa_invalid(),
                                    0, ssa_src, ssa_dst, 1, sz, 0);
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
            }
        } else {
            IrOperand val = lower_expr(cx, node->args[j]);
            val = convert_to(cx, val, expr_type_cx(cx, node->args[j]), pt);
            SsaValue ssa_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrInstr *st = ir_emit(cx->fn, IR_STORE_IND);
            st->dst = dst;
            st->a = val;
            st->type = pt;
            if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_dst) && ssa_value_valid(ssa_val)) {
                ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", pt, ssa_invalid(), 0,
                                    ssa_dst, ssa_val, 1, 0, 0);
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
            }
        }
        off += sz;
    }
}

/* 按布局把构造实参逐个写入 place 的负载区；place 为枚举局部/全局槽位 */
static void emit_enum_payload_writes(GenCtx *cx, IrOperand place, const EnumDef *def, int vidx,
                                     ASTNode *node) {
    if (!def->payload_size || !node->args || node->arg_count <= 0)
        return;
    IrOperand base = emit_lea(cx, place, type_make_pointer(TYPE_ENUM), def->name);
    ssa_emit_lea(cx, place, type_make_pointer(TYPE_ENUM));
    SsaValue ssa_base = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    emit_enum_payload_writes_at(cx, base, ssa_base, def, vidx, node);
}

/* 判断命名类型是否为「带负载枚举」：需 sret 按值传递（判别位 + 负载整体复制）。
 * 无负载枚举（tagless）总大小为 4，按普通标量返回判别位即可。 */
static EnumDef *payload_enum_lookup(VarType type, const char *name) {
    if (!type_is_enum(type) || !name || !name[0])
        return NULL;
    EnumDef *def = enum_registry_lookup(name);
    if (!def || def->payload_size <= 0)
        return NULL;
    return def;
}

/* 构造一个带负载枚举变体到隐藏命名槽位，返回其基址。
 * 必须用命名局部槽位（全程存活、不参与临时值复用）而非 ir_new_temp：
 * 临时值槽位会被后定义的同尺寸临时值接管，导致「取地址后槽位被覆盖」的
 * 别名破坏（判别位/负载整体丢失）。 */
static IrOperand emit_enum_variant_construct(GenCtx *cx, ASTNode *node, const EnumDef *def) {
    EnumDef *vdef = resolve_payload_enum_variant(cx, node, def->name);
    int vidx = vdef ? enum_variant_index(vdef, node->value) : -1;
    int tag = (vdef && vidx >= 0) ? vdef->variant_values[vidx]
                                  : enum_registry_variant_value(node->enum_name, node->value);
    char name[64];
    hidden_name(cx, "enumtmp", name, sizeof(name));
    VarType def_type = type_make_enum(def->name);
    gen_add_local_ex(cx, name, def_type, def->name, 0, 0, 0, 0, 1);
    IrOperand place = ir_local_op(name, def_type, 0, 0, 0);
    IrOperand addr = emit_lea(cx, place, type_make_pointer(def_type), def->name);
    ssa_emit_lea(cx, place, type_make_pointer(def_type));
    SsaValue ssa_addr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    emit_enum_zero_at(cx, addr, ssa_addr, def);
    IrInstr *st = ir_emit(cx->fn, IR_STORE);
    st->dst = place;
    st->a = ir_imm(tag, TYPE_ENUM);
    st->type = TYPE_ENUM;
    if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_addr)) {
        SsaValue ssa_tag = ssa_value_imm(g_ssa_prog, TYPE_ENUM, tag, node->value);
        ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", TYPE_ENUM, ssa_invalid(), 0,
                            ssa_addr, ssa_tag, 1, 0, 0);
    } else if (cx->ssa_on && cx->ssa_func) {
        cx->ssa_func->incomplete = 1;
    }
    if (vdef && vidx >= 0)
        emit_enum_payload_writes_at(cx, addr, ssa_addr, vdef, vidx, node);
    if (cx->ssa_on)
        cx->ssa_last = ssa_addr;
    return addr;
}

/* 结构体表达式的基址（值类型取地址，指针类型取指针值） */
static IrOperand lower_struct_base_ex(GenCtx *cx, ASTNode *node, const char *expected_struct) {
    if (!node)
        return ir_null();
    if (node->type == AST_IDENT) {
        GenLocal *v = gen_find_local(cx, node->value);
        if (v) {
            IrOperand place = ir_local_op(v->name, v->type, v->is_array, v->is_param, v->is_string);
            if (type_is_pointer(v->type)) {
                IrOperand dst = ir_new_temp(cx->fn, v->type);
                IrInstr *in = ir_emit(cx->fn, IR_LOAD);
                in->dst = dst;
                in->a = place;
                in->type = v->type;
                if (cx->ssa_on && ssa_scalar_ok(v->type))
                    cx->ssa_last = ssa_env_get(cx, v->name);
                return dst;
            }
            IrOperand dst = emit_lea(cx, place, type_make_pointer(TYPE_STRUCT),
                                     v->struct_name[0] ? v->struct_name : NULL);
            ssa_emit_lea(cx, place, type_make_pointer(TYPE_STRUCT));
            return dst;
        }
        check_extern_var_access(cx, node, node->value, 0);
        VarType gt = find_global_var_type(node->value);
        IrOperand place = ir_global_op(node->value, gt, 0, is_global_string(node->value));
        VarType gpt = type_make_pointer(type_is_struct(gt) ? TYPE_STRUCT : gt);
        IrOperand dst = emit_lea(cx, place, gpt, find_global_var_struct_name(node->value));
        ssa_emit_lea(cx, place, gpt);
        return dst;
    }
    if (node->type == AST_ARRAY_ACCESS) {
        /* arr[i] 作为结构体基址：取数组元素地址（BUG-036） */
        const char *elem_struct = expr_struct_name_cx(cx, node);
        IrOperand idx = lower_expr(cx, node->array_access_index);
        SsaValue ssa_idx = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        VarType elem = expr_type_cx(cx, node);
        IrOperand dst = ir_new_temp(cx->fn, type_make_pointer(elem));
        IrInstr *in = ir_emit(cx->fn, IR_ELEM_ADDR);
        in->dst = dst;
        in->a = idx;
        in->c = array_place_operand(cx, node->array_access_name, node);
        in->type = elem;
        in->imm = (type_is_struct(elem) && elem_struct) ? type_size_named(elem, elem_struct)
                                                        : type_size(elem);
        if (cx->ssa_on && ssa_value_valid(ssa_idx)) {
            SsaValue base_v = ssa_place_value(&in->c);
            SsaValue res =
                ssa_value_new(g_ssa_prog, type_make_pointer(elem), ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_ELEM_ADDR, "elem_addr", type_make_pointer(elem),
                                res, 1, base_v, ssa_idx, 1, in->imm, 0);
            cx->ssa_last = res;
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
            cx->ssa_last = ssa_invalid();
        }
        return dst;
    }
    if (node->type == AST_FUNC_CALL && node->call_name &&
        strcmp(node->call_name, "as_dynamic") == 0) {
        return lower_as_dynamic_to_slot(cx, node);
    }
    if (node->type == AST_TUPLE_LIT) {
        VarType tt = tuple_expr_type_cx(cx, node);
        const char *ts = type_struct_name(tt);
        /* 元组字面量按上下文期望类型定型：元素逐字段隐式转换，嵌套元组递归传期望类型 */
        StructDef *esd = (expected_struct && strncmp(expected_struct, "__tuple_", 8) == 0)
                             ? struct_registry_lookup(expected_struct)
                             : NULL;
        if (esd && esd->field_count == node->arg_count) {
            ts = expected_struct;
            tt = type_make_struct(ts);
        }
        char tname[64];
        hidden_name(cx, "tup", tname, sizeof(tname));
        gen_add_local_ex(cx, tname, tt, ts, 0, 0, 0, 0, 1);
        IrOperand place = ir_local_op(tname, tt, 0, 0, 0);
        IrOperand base = emit_lea(cx, place, type_make_pointer(tt), ts);
        SsaValue ssa_base = ssa_invalid();
        if (cx->ssa_on) {
            ssa_emit_lea(cx, place, type_make_pointer(TYPE_STRUCT));
            ssa_base = cx->ssa_last;
            if (!ssa_value_valid(ssa_base) && cx->ssa_func)
                cx->ssa_func->incomplete = 1;
        }
        for (int i = 0; i < node->arg_count; i++) {
            char fname[32];
            snprintf(fname, sizeof(fname), "_%d", i);
            int off = struct_registry_field_offset(ts, fname);
            VarType ft = struct_registry_field_type(ts, fname);
            const char *fs = struct_registry_field_struct_name(ts, fname);
            if (ft == TYPE_UNIT) {
                (void)lower_expr(cx, node->args[i]);
                continue;
            }
            IrOperand faddr = base;
            SsaValue ssa_faddr = ssa_base;
            if (off > 0) {
                faddr = ir_new_temp(cx->fn, type_make_pointer(ft));
                IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
                add->dst = faddr;
                add->a = base;
                add->imm = off;
                add->type = faddr.type;
                if (cx->ssa_on && ssa_value_valid(ssa_base)) {
                    ssa_faddr =
                        ssa_value_new(g_ssa_prog, type_make_pointer(ft), ssa_temp_name(g_ssa_prog));
                    ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", type_make_pointer(ft),
                                        ssa_faddr, 1, ssa_base, ssa_invalid(), 0, off, 0);
                } else {
                    ssa_faddr = ssa_invalid();
                }
            }
            if (type_is_struct(ft) || (type_is_enum(ft) && fs && enum_registry_lookup(fs) &&
                                       enum_registry_lookup(fs)->payload_size > 0)) {
                int fsz = type_is_struct(ft) ? type_size_named(ft, fs)
                                             : enum_registry_lookup(fs)->total_size;
                IrOperand src = lower_struct_base_ex(cx, node->args[i], fs);
                SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
                IrInstr *cp = ir_emit(cx->fn, IR_STRUCT_COPY);
                cp->a = src;
                cp->b = faddr;
                cp->imm = fsz;
                cp->type = type_is_struct(ft) ? TYPE_STRUCT : TYPE_ENUM;
                if (cx->ssa_on && ssa_value_valid(ssa_src) && ssa_value_valid(ssa_faddr)) {
                    ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", cp->type,
                                        ssa_invalid(), 0, ssa_src, ssa_faddr, 1, fsz, 0);
                } else if (cx->ssa_on && cx->ssa_func) {
                    cx->ssa_func->incomplete = 1;
                }
            } else {
                IrOperand val = lower_expr(cx, node->args[i]);
                val = convert_to(cx, val, expr_type_cx(cx, node->args[i]), ft);
                SsaValue ssa_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
                IrInstr *st = ir_emit(cx->fn, IR_STORE_IND);
                st->dst = faddr;
                st->a = val;
                st->type = ft;
                if (cx->ssa_on && ssa_scalar_ok(ft) && ssa_value_valid(ssa_faddr) &&
                    ssa_value_valid(ssa_val)) {
                    ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", ft, ssa_invalid(),
                                        0, ssa_faddr, ssa_val, 1, 0, 0);
                } else if (cx->ssa_on && cx->ssa_func) {
                    cx->ssa_func->incomplete = 1;
                }
            }
        }
        if (cx->ssa_on)
            cx->ssa_last = ssa_base;
        return base;
    }
    if (node->type == AST_RANGE) {
        VarType et = TYPE_I32;
        const char *rs = NULL;
        if (!range_resolve_cx(cx, node, expected_struct, &et, &rs, 1) || !rs)
            return ir_imm(0, type_make_pointer(TYPE_VOID));
        VarType rt = type_make_struct(rs);
        char tname[64];
        hidden_name(cx, "rng", tname, sizeof(tname));
        gen_add_local_ex(cx, tname, rt, rs, 0, 0, 0, 0, 1);
        IrOperand place = ir_local_op(tname, rt, 0, 0, 0);
        IrOperand base = emit_lea(cx, place, type_make_pointer(rt), rs);
        SsaValue ssa_base = ssa_invalid();
        if (cx->ssa_on) {
            ssa_emit_lea(cx, place, type_make_pointer(TYPE_STRUCT));
            ssa_base = cx->ssa_last;
            if (!ssa_value_valid(ssa_base) && cx->ssa_func)
                cx->ssa_func->incomplete = 1;
        }
        /* start at offset 0 */
        IrOperand lv = lower_expr(cx, node->left);
        lv = convert_to(cx, lv, expr_type_cx(cx, node->left), et);
        SsaValue ssa_lv = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrInstr *st0 = ir_emit(cx->fn, IR_STORE_IND);
        st0->dst = base;
        st0->a = lv;
        st0->type = et;
        if (cx->ssa_on && ssa_scalar_ok(et) && ssa_value_valid(ssa_base) &&
            ssa_value_valid(ssa_lv)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", et, ssa_invalid(), 0,
                                ssa_base, ssa_lv, 1, 0, 0);
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
        /* end at offset_of(end) */
        int end_off = struct_registry_field_offset(rs, "end");
        IrOperand end_addr = base;
        SsaValue ssa_end_addr = ssa_base;
        if (end_off > 0) {
            end_addr = ir_new_temp(cx->fn, type_make_pointer(et));
            IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
            add->dst = end_addr;
            add->a = base;
            add->imm = end_off;
            add->type = end_addr.type;
            if (cx->ssa_on && ssa_value_valid(ssa_base)) {
                ssa_end_addr =
                    ssa_value_new(g_ssa_prog, type_make_pointer(et), ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", type_make_pointer(et),
                                    ssa_end_addr, 1, ssa_base, ssa_invalid(), 0, end_off, 0);
            } else {
                ssa_end_addr = ssa_invalid();
            }
        }
        IrOperand rv = lower_expr(cx, node->right);
        rv = convert_to(cx, rv, expr_type_cx(cx, node->right), et);
        SsaValue ssa_rv = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrInstr *st1 = ir_emit(cx->fn, IR_STORE_IND);
        st1->dst = end_addr;
        st1->a = rv;
        st1->type = et;
        if (cx->ssa_on && ssa_scalar_ok(et) && ssa_value_valid(ssa_end_addr) &&
            ssa_value_valid(ssa_rv)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", et, ssa_invalid(), 0,
                                ssa_end_addr, ssa_rv, 1, 0, 0);
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
        if (cx->ssa_on)
            cx->ssa_last = ssa_base;
        return base;
    }
    if (node->type == AST_FIELD_ACCESS) {
        /* 结构体字段：lower_expr 返回字段地址 */
        return lower_expr(cx, node);
    }
    if (node->type == AST_UNARY && node->unary_op && strcmp(node->unary_op, "dereference") == 0) {
        return lower_expr(cx, node->unary_expr);
    }
    return lower_expr(cx, node);
}

static IrOperand lower_struct_base(GenCtx *cx, ASTNode *node) {
    return lower_struct_base_ex(cx, node, NULL);
}

/* 数组/字符串所在位置的操作数 */
static IrOperand array_place_operand(GenCtx *cx, const char *name, const ASTNode *site) {
    GenLocal *v = gen_find_local(cx, name);
    if (v) {
        return ir_local_op(v->name, v->type, 1, v->is_param, v->is_string);
    }
    check_extern_var_access(cx, site, name, 0);
    if (is_global_string(name))
        return ir_global_op(name, TYPE_STRING, 0, 1);
    return ir_global_op(name, find_global_array_type(name), 1, 0);
}

/* ---- 调用参数构建 ---- */

typedef struct {
    IrCallArg *v;
    int n;
    int cap;
} ArgList;

static void arglist_add(ArgList *l, IrOperand op, VarType pass_type, IrArgMode mode) {
    if (l->n >= l->cap)
        l->v = (IrCallArg *)grow_array(l->v, &l->cap, l->n + 1, sizeof(IrCallArg));
    l->v[l->n].op = op;
    l->v[l->n].pass_type = pass_type;
    l->v[l->n].mode = mode;
    l->n++;
}

/* 按被调声明 decl 的参数约定，把实参降级为调用参数；param_offset 为方法调用的参数偏移。
 * ssa_args/ssa_ok 用于 SSA 双发射：逐实参捕获 cx->ssa_last，任一实参非标量则 ssa_ok=0。 */
static void build_call_args(GenCtx *cx, ASTNode *decl, ASTNode **args, int arg_count,
                            int param_offset, ArgList *out, SsaValue *ssa_args, int *ssa_ok) {
    if (ssa_ok)
        *ssa_ok = 1;
    for (int i = 0; i < arg_count; i++) {
        ASTNode *arg = args[i];
        if (ssa_args)
            ssa_args[i] = ssa_invalid();
        int is_str = expr_is_string_cx(cx, arg);
        VarType at = expr_type_cx(cx, arg);
        int pidx = i + param_offset;
        VarType expected_type = decl && pidx < decl->param_count ? decl->param_types[pidx] : at;
        int pass_in_xmm =
            is_float_type(expected_type) && (is_float_type(at) || type_is_integer(at));

        if (param_is_struct_value(decl, pidx)) {
            const char *expected_struct = type_agg_name_deep(expected_type);
            const char *actual_struct = expr_struct_name_cx(cx, arg);
            if (actual_struct && !agg_names_equal(TYPE_STRUCT, actual_struct, expected_struct)) {
                char msg[192];
                snprintf(msg, sizeof(msg),
                         "struct type mismatch in argument %d: expected '%s', got '%s'", pidx + 1,
                         expected_struct ? expected_struct : "?", actual_struct);
                irgen_error_at(arg, msg);
            }
            IrOperand addr = lower_struct_base(cx, arg);
            arglist_add(out, addr, TYPE_STRUCT, IR_ARG_STRUCT);
            if (ssa_ok)
                *ssa_ok = 0;
            continue;
        }

        /* BUG-178 / TC-0368: aggregate lvalue passed to pointer(T)/ref(T)/mut ref(T)
         * parameter decays to its address, matching the L2 frontend's
         * emit_lvalue_addr behavior. Without this, lower_ident emits IR_LOAD of the
         * first field and miscompiles stage1 (e.g. ab_str(fn_ab, ...) in
         * compiler/src/codegen_x64.mtm). */
        if (decl && pidx >= 0 && pidx < decl->param_count &&
            type_is_pointer(type_strip_const(expected_type)) &&
            (type_is_struct(type_strip_const(at)) || type_is_enum(type_strip_const(at)))) {
            const char *expected_agg = type_agg_name_deep(expected_type);
            const char *actual_agg = expr_struct_name_cx(cx, arg);
            if (expected_agg && actual_agg &&
                !agg_names_equal(TYPE_STRUCT, actual_agg, expected_agg)) {
                char msg[192];
                snprintf(msg, sizeof(msg),
                         "struct type mismatch in argument %d: expected '%s', got '%s'", pidx + 1,
                         expected_agg, actual_agg);
                irgen_error_at(arg, msg);
            }
            IrOperand addr = lower_struct_base(cx, arg);
            arglist_add(out, addr, expected_type, IR_ARG_GP);
            if (ssa_args) {
                ssa_args[i] = cx->ssa_last;
                ssa_args[i].type = expected_type;
            }
            if (ssa_ok && !ssa_value_valid(cx->ssa_last))
                *ssa_ok = 0;
            continue;
        }

        /* ADR-0077 / CM-15 S2: dynamic(Trait) 按值传参走 16 字节地址传递 */
        if (decl && pidx >= 0 && pidx < decl->param_count &&
            type_is_dyn_trait(type_strip_const(expected_type)) &&
            !(decl->is_array_param && decl->is_array_param[pidx])) {
            IrOperand addr = lower_struct_base(cx, arg);
            arglist_add(out, addr, expected_type, IR_ARG_STRUCT);
            if (ssa_ok)
                *ssa_ok = 0;
            continue;
        }

        /* BUG-054：带负载枚举按值传参与结构体同口径——调用者传源地址，被调者按 total_size 复制；
         * tagless 枚举（payload_size == 0）仍走下方标量判别位路径。 */
        if (decl && pidx >= 0 && pidx < decl->param_count &&
            type_is_enum(type_strip_const(expected_type)) &&
            !(decl->is_array_param && decl->is_array_param[pidx])) {
            const char *param_agg = type_agg_name_deep(expected_type);
            EnumDef *param_enum = payload_enum_lookup(type_strip_const(expected_type), param_agg);
            if (param_enum) {
                IrOperand src = arg->type == AST_ENUM_VARIANT
                                    ? emit_enum_variant_construct(cx, arg, param_enum)
                                    : lower_struct_base(cx, arg);
                arglist_add(out, src, TYPE_ENUM, IR_ARG_STRUCT);
                if (ssa_ok)
                    *ssa_ok = 0;
                continue;
            }
        }

        if (is_str) {
            IrOperand val = lower_expr(cx, arg);
            if (decl && pidx >= 0 && pidx < decl->param_count &&
                type_is_pointer(type_strip_const(expected_type))) {
                /* BUG-158：字符串字面量/String 传给 pointer(T) 形参时只传首地址单槽，不展开 {ptr,
                 * len}；TC-0379：保留到 SSA IR，由 x64_ssa 安全回退到 x64_ir */
                val.type = expected_type;
                arglist_add(out, val, expected_type, IR_ARG_GP);
                if (ssa_args) {
                    ssa_args[i] = cx->ssa_last;
                    ssa_args[i].type = expected_type;
                }
                if (ssa_ok && !ssa_value_valid(cx->ssa_last))
                    *ssa_ok = 0;
            } else {
                arglist_add(out, val, TYPE_STRING, IR_ARG_GP);
                if (ssa_args)
                    ssa_args[i] = cx->ssa_last;
                if (ssa_ok && !ssa_value_valid(cx->ssa_last))
                    *ssa_ok = 0;
            }
        } else if (expr_is_array_argument(cx, arg) && decl && decl->is_array_param &&
                   pidx < decl->param_count && decl->is_array_param[pidx]) {
            /* 数组实参传给数组形参：传地址（64 位指针），不做数值转换；
             * TC-0383：保留到 SSA IR，由 x64_ssa 安全回退到 x64_ir */
            IrOperand val = lower_expr(cx, arg);
            arglist_add(out, val, val.type, IR_ARG_GP);
            if (ssa_args)
                ssa_args[i] = cx->ssa_last;
            if (ssa_ok && !ssa_value_valid(cx->ssa_last))
                *ssa_ok = 0;
        } else if (pass_in_xmm) {
            IrOperand val = lower_expr(cx, arg);
            val = emit_conv(cx, val, expected_type, IRC_CALL_ARG);
            arglist_add(out, val, expected_type, IR_ARG_XMM);
            if (ssa_args)
                ssa_args[i] = cx->ssa_last;
            if (ssa_ok && !ssa_value_valid(cx->ssa_last))
                *ssa_ok = 0;
        } else {
            IrOperand val = (decl && pidx >= 0 && pidx < decl->param_count)
                                ? lower_expr_expected(cx, arg, expected_type)
                                : lower_expr(cx, arg);
            val = emit_conv(cx, val, expected_type, IRC_CALL_ARG);
            arglist_add(out, val, expected_type, IR_ARG_GP);
            if (ssa_args)
                ssa_args[i] = cx->ssa_last;
            if (ssa_ok && !ssa_value_valid(cx->ssa_last))
                *ssa_ok = 0;
        }
    }
}

static void call_sym_from_decl(ASTNode *decl, IrInstr *in) {
    FunctionSymbol *symbol = decl ? function_symbol_for_decl(decl) : NULL;
    in->sym_name = decl ? decl->func_name : NULL;
    in->sym_export_name = decl ? decl->export_name : NULL;
    in->call_abi = decl ? decl->call_abi : CALL_ABI_DEFAULT;
    in->sym_overloaded = (symbol && symbol->overload_count > 1) ? 1 : 0;
    in->sym_overload_index = symbol ? symbol->overload_index : 0;
    in->sym_is_user = decl ? is_user_func(decl->func_name) : 0;
    in->sym_plain_extern =
        (decl && decl->type == AST_EXTERN_DECL && decl->is_extern_decl == 1) ? 1 : 0;
}

/* 完成一次调用：self_op 非 NONE 时作为第 0 个实参（方法调用） */
static IrOperand lower_call(GenCtx *cx, ASTNode *decl, const char *extern_name, IrOperand self_op,
                            ASTNode **args, int arg_count, int param_offset,
                            IrOperand indirect_fp) {
    ArgList list;
    memset(&list, 0, sizeof(list));

    IrOperand sret_addr = ir_none();
    SsaValue ssa_sret_addr = ssa_invalid();
    VarType ret_type = decl ? decl->func_ret_type : TYPE_I32;
    const char *ret_struct = decl ? type_agg_name_deep(ret_type) : NULL;
    if (!ret_struct && decl)
        ret_struct = type_aggregate_name(decl->func_ret_type);
    int struct_sret = decl && type_is_struct(ret_type) && ret_struct && ret_struct[0];
    EnumDef *ret_enum = struct_sret ? NULL : payload_enum_lookup(ret_type, ret_struct);
    int need_sret = struct_sret || (ret_enum != NULL);

    if (need_sret) {
        char name[64];
        char prefix[32];
        snprintf(prefix, sizeof(prefix), "sret");
        hidden_name(cx, prefix, name, sizeof(name));
        VarType slot_type = struct_sret ? type_make_struct(ret_struct) : type_make_enum(ret_struct);
        gen_add_local_ex(cx, name, slot_type, ret_struct, 0, 0, 0, 0, 1);
        IrOperand sret_place = ir_local_op(name, slot_type, 0, 0, 0);
        sret_addr = emit_lea(cx, sret_place, type_make_pointer(slot_type), ret_struct);
        if (cx->ssa_on) {
            ssa_emit_lea(cx, sret_place, type_make_pointer(slot_type));
            ssa_sret_addr = cx->ssa_last;
        }
    }

    if (self_op.kind != IRV_NONE)
        arglist_add(&list, self_op, TYPE_STRUCT, IR_ARG_GP);

    SsaValue *ssa_args = NULL;
    int ssa_ok = 0;
    if (cx->ssa_on && arg_count > 0)
        ssa_args = (SsaValue *)malloc(sizeof(SsaValue) * arg_count);

    build_call_args(cx, decl, args, arg_count, param_offset, &list, ssa_args, &ssa_ok);

    VarType dst_type;
    if (need_sret)
        dst_type = type_make_pointer(struct_sret ? type_make_struct(ret_struct)
                                                 : type_make_enum(ret_struct));
    else if (ret_type == TYPE_VOID)
        dst_type = TYPE_VOID;
    else
        dst_type = ret_type;

    IrOperand dst = ir_new_temp(cx->fn, dst_type);
    IrInstr *in = ir_emit(cx->fn, IR_CALL);
    in->dst = dst;
    in->type = ret_type;
    if (need_sret) {
        in->flags |= IRF_SRET;
        in->c = sret_addr;
    }
    if (decl && indirect_fp.kind == IRV_NONE) {
        call_sym_from_decl(decl, in);
    } else {
        in->sym_name = indirect_fp.kind == IRV_NONE ? extern_name : NULL;
        in->sym_is_user = 0;
        in->sym_overloaded = 0;
        in->sym_overload_index = 0;
        in->sym_plain_extern = 0;
    }
    if (indirect_fp.kind != IRV_NONE) {
        in->flags |= IRF_INDIRECT;
        in->a = indirect_fp;
    }
    in->args = list.v;
    in->arg_count = list.n;

    if (cx->ssa_on) {
        if (self_op.kind == IRV_NONE && indirect_fp.kind == IRV_NONE &&
            (!need_sret || ssa_value_valid(ssa_sret_addr)) && ssa_ok) {
            const char *callee = decl ? decl->func_name : (extern_name ? extern_name : "");
            int has_result = (ret_type != TYPE_VOID);
            SsaValue result = ssa_invalid();
            if (has_result)
                result = ssa_value_new(g_ssa_prog, dst_type, ssa_temp_name(g_ssa_prog));
            ssa_block_add_call(cx->ssa_cur, callee, ret_type, result, has_result, ssa_args,
                               arg_count);
            if (cx->ssa_cur && cx->ssa_cur->instr_count > 0) {
                SsaInstr *si = &cx->ssa_cur->instrs[cx->ssa_cur->instr_count - 1];
                si->sym_overload_index = in->sym_overload_index;
                si->sym_plain_extern = in->sym_plain_extern;
                si->sym_export_name = in->sym_export_name ? safe_strdup(in->sym_export_name) : NULL;
                si->call_abi = in->call_abi;
                if (need_sret) {
                    si->flags |= IRF_SRET;
                    si->lhs = ssa_sret_addr;
                }
            }
            cx->ssa_last = has_result ? result : ssa_invalid();
        } else if (cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
            cx->ssa_last = ssa_invalid();
        }
    }
    if (ssa_args)
        free(ssa_args);

    return dst;
}

/* 间接调用：签名匹配只在 irgen 做一次（ADR-0026 / I-03）。
 * 结构式精确匹配，无协变/逆变/隐式转换；ABI 落位复用直接调用的 decl 路径。 */
static IrOperand lower_fn_call(GenCtx *cx, ASTNode *call_node, VarType fn_type, IrOperand fp,
                               ASTNode **args, int arg_count) {
    const FnSig *sig = fn_sig_lookup(type_fn_sig(fn_type));
    if (!sig) {
        irgen_error_at(call_node, "invalid function pointer signature");
        return ir_none();
    }
    if (arg_count != sig->param_count) {
        char msg[160];
        snprintf(msg, sizeof(msg), "function pointer call expects %d argument(s), got %d",
                 sig->param_count, arg_count);
        irgen_error_at(call_node, msg);
        return ir_none();
    }
    for (int i = 0; i < arg_count; i++) {
        VarType actual = expr_type_cx(cx, args[i]);
        VarType expected = sig->param_types[i];
        int bad = actual != expected;
        if (!bad && type_is_struct(expected)) {
            const char *a = expr_struct_name_cx(cx, args[i]);
            const char *b = type_agg_name_deep(expected);
            bad = !struct_names_equal(a, b);
        }
        if (bad) {
            char msg[192];
            /* var_type_name 对复合类型返回静态缓冲区（src/ast.c），同一条 snprintf
             * 内连续调用时后一次会覆盖前一次的结果（BUG-024）。先各自拷贝到独立缓冲区。 */
            char expected_name[96];
            char actual_name[96];
            snprintf(expected_name, sizeof(expected_name), "%s", var_type_name(expected));
            snprintf(actual_name, sizeof(actual_name), "%s", var_type_name(actual));
            snprintf(msg, sizeof(msg),
                     "function pointer argument %d type mismatch: expected '%s', got '%s'", i + 1,
                     expected_name, actual_name);
            irgen_error_at(args[i], msg);
            return ir_none();
        }
    }

    ASTNode decl;
    memset(&decl, 0, sizeof(decl));
    decl.type = AST_FUNC_DEF;
    decl.func_ret_type = sig->ret_type;
    decl.param_types = sig->param_types;
    decl.param_count = sig->param_count;
    return lower_call(cx, &decl, NULL, ir_none(), args, arg_count, 0, fp);
}

/* ---- 表达式降级 ---- */

/* 未声明标识符必须在语义阶段拦下（BUG-013 / TC-0022）：
 * 否则会生成一条指向不存在符号的全局引用（平台无关 IR 的全局操作数），
 * 把错误推给下游汇编/链接阶段，位置与原因都指向工具而不是源码，违反 NFR-05。
 * 五种合法解析结果——全局变量 / 顶层数组 / 全局字符串 / 函数名 / 枚举常量——
 * 任一命中即放行；全落空才是未声明。模块限定名在 module 阶段已改名，这里只见到改名后的名字。 */
static int ident_is_known(const char *name) {
    return is_global_var(name) || is_global_array(name) || is_global_string(name) ||
           is_user_func(name) || is_enum_constant(name);
}

static IrOperand undefined_ident_error(ASTNode *node, const char *name) {
    char msg[192];
    snprintf(msg, sizeof msg, "undefined symbol '%s'", name);
    irgen_error_at(node, msg);
    return ir_imm(0, TYPE_I32);
}

static IrOperand lower_ident(GenCtx *cx, ASTNode *node) {
    const char *name = node->value;
    if (is_enum_constant(name))
        return ir_imm(get_enum_constant_value(name), TYPE_ENUM);

    GenLocal *v = gen_find_local(cx, name);
    if (v) {
        if (cx->ssa_on) {
            if (v->is_array) {
                /* TC-0383：局部数组标识发射 IR_LOAD(local is_array=1) 产出指针，
                 * 与下方 global array 分支一致，避免 ptr_add / array_param 失去 SSA 值 */
                VarType pt = type_make_pointer(v->type);
                SsaValue sv =
                    ssa_value_local(g_ssa_prog, v->type, v->name, 1, v->is_param, v->is_string);
                SsaValue res = ssa_value_new(g_ssa_prog, pt, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_LOAD, "load", pt, res, 1, sv, ssa_invalid(), 0,
                                    0, 0);
                cx->ssa_last = res;
            } else if (ssa_scalar_ok(v->type)) {
                cx->ssa_last = ssa_env_get(cx, v->name);
            } else {
                cx->ssa_last = ssa_invalid();
            }
        }
        IrOperand place = ir_local_op(v->name, v->type, v->is_array, v->is_param, v->is_string);
        VarType val_type = v->is_array ? type_make_pointer(v->type) : v->type;
        IrOperand dst = ir_new_temp(cx->fn, val_type);
        IrInstr *in = ir_emit(cx->fn, IR_LOAD);
        in->dst = dst;
        in->a = place;
        in->type = val_type;
        return dst;
    }

    check_extern_var_access(cx, node, name, 1);
    if (!ident_is_known(name))
        return undefined_ident_error(node, name);

    if (is_global_array(name)) {
        VarType et = find_global_array_type(name);
        VarType pt = type_make_pointer(et);
        if (cx->ssa_on) {
            SsaValue gv = ssa_value_global(g_ssa_prog, et, name, 1, 0);
            SsaValue res = ssa_value_new(g_ssa_prog, pt, ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_LOAD, "load", pt, res, 1, gv, ssa_invalid(), 0, 0,
                                0);
            cx->ssa_last = res;
        }
        IrOperand place = ir_global_op(name, et, 1, 0);
        IrOperand dst = ir_new_temp(cx->fn, pt);
        IrInstr *in = ir_emit(cx->fn, IR_LOAD);
        in->dst = dst;
        in->a = place;
        in->type = dst.type;
        return dst;
    }

    int is_gs = is_global_string(name);
    VarType vt = is_gs ? TYPE_STRING : find_global_var_type(name);
    if (cx->ssa_on) {
        if (ssa_scalar_ok(vt)) {
            SsaValue gv = ssa_value_global(g_ssa_prog, vt, name, 0, is_gs);
            SsaValue res = ssa_value_new(g_ssa_prog, vt, ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_LOAD, "load", vt, res, 1, gv, ssa_invalid(), 0, 0,
                                0);
            cx->ssa_last = res;
        } else {
            cx->ssa_last = ssa_invalid();
        }
    }
    IrOperand place = ir_global_op(name, find_global_var_type(name), 0, is_gs);
    IrOperand dst = ir_new_temp(cx->fn, vt);
    IrInstr *in = ir_emit(cx->fn, IR_LOAD);
    in->dst = dst;
    in->a = place;
    in->type = vt;
    return dst;
}

static IrOperand lower_logical(GenCtx *cx, ASTNode *node, int is_and) {
    int end_label = ir_new_label(cx->fn);
    int false_label = ir_new_label(cx->fn);
    int right_label = ir_new_label(cx->fn);
    IrOperand dst = ir_new_temp(cx->fn, TYPE_I32);

    /* ---- SSA 双发射：&& / || 拆成 head/right/one/zero/join 五个块，结果值经 join
     * 块参数合并。right 块承载右侧求值，one/zero 块分别产生常量 1/0，head 按短路方向
     * 分支。仅保存块下标、使用前按下标重取指针，避免 ssa_func_add_block realloc 造成
     * 悬垂指针（与 lower_if/lower_while 一致）。 ---- */
    int do_ssa = 0;
    SsaFunc *sf = NULL;
    int head_idx = -1, right_idx = -1, one_idx = -1, zero_idx = -1, join_idx = -1;
    int right_id = -1, one_id = -1, zero_id = -1, join_id = -1;
    SsaValue ssa_cond = ssa_invalid(), ssa_right_cond = ssa_invalid();
    SsaEnvEntry *entry_snap = NULL;
    int entry_count = 0;
    SsaValue *entry_args = NULL;

    IrOperand left = lower_expr(cx, node->left);
    do_ssa = cx->ssa_on && ssa_value_valid(cx->ssa_last);
    if (do_ssa) {
        sf = &g_ssa_prog->funcs[g_ssa_prog->func_count - 1];
        head_idx = (int)(cx->ssa_cur - sf->blocks);
        ssa_cond = cx->ssa_last;
        ssa_snapshot_env(cx, &entry_snap, &entry_count);
        entry_args = ssa_snapshot_values(entry_snap, entry_count);

        right_id = cx->ssa_next_block_id++;
        one_id = cx->ssa_next_block_id++;
        zero_id = cx->ssa_next_block_id++;
        join_id = cx->ssa_next_block_id++;

        int base = sf->block_count;
        (void)ssa_func_add_block(sf, right_id);
        (void)ssa_func_add_block(sf, one_id);
        (void)ssa_func_add_block(sf, zero_id);
        (void)ssa_func_add_block(sf, join_id);
        right_idx = base;
        one_idx = base + 1;
        zero_idx = base + 2;
        join_idx = base + 3;
    }

    IrOperand lt = emit_tobool(cx, left);
    IrInstr *jz = ir_emit(cx->fn, IR_JZ);
    jz->a = lt;
    /* && ：左侧为假时直接短路为假；|| ：左侧为假时才需要求右侧。 */
    jz->label = is_and ? false_label : right_label;

    if (!is_and) {
        /* || 左侧为真：直接置 1 并跳到结尾。 */
        IrInstr *mv = ir_emit(cx->fn, IR_MOVE);
        mv->dst = dst;
        mv->a = ir_imm(1, TYPE_I32);
        mv->type = TYPE_I32;
        IrInstr *jp = ir_emit(cx->fn, IR_JMP);
        jp->label = end_label;
        IrInstr *rlbl = ir_emit(cx->fn, IR_LABEL);
        rlbl->label = right_label;
    }

    if (do_ssa)
        ssa_enter_block(cx, &sf->blocks[right_idx], entry_snap, entry_count);

    IrOperand right = lower_expr(cx, node->right);
    IrOperand rt = emit_tobool(cx, right);
    IrInstr *jz2 = ir_emit(cx->fn, IR_JZ);
    jz2->a = rt;
    jz2->label = false_label;

    if (do_ssa) {
        ssa_right_cond = cx->ssa_last;
        if (!ssa_value_valid(ssa_right_cond)) {
            if (cx->ssa_func)
                cx->ssa_func->incomplete = 1;
            ssa_right_cond = ssa_value_imm(g_ssa_prog, TYPE_I32, 0, "0");
        }
        ssa_term_branch(cx->ssa_cur, ssa_right_cond, one_id, entry_args, entry_count, zero_id,
                        entry_args, entry_count);
    }

    IrInstr *mv = ir_emit(cx->fn, IR_MOVE);
    mv->dst = dst;
    mv->a = ir_imm(1, TYPE_I32);
    mv->type = TYPE_I32;
    IrInstr *jp = ir_emit(cx->fn, IR_JMP);
    jp->label = end_label;

    if (do_ssa) {
        /* one 块：结果恒为 1，跳 join。 */
        ssa_enter_block(cx, &sf->blocks[one_idx], entry_snap, entry_count);
        SsaValue one_val = ssa_value_imm(g_ssa_prog, TYPE_I32, 1, "1");
        SsaValue *one_args = ssa_join_args(one_val, entry_snap, entry_count);
        ssa_term_jump(&sf->blocks[one_idx], join_id, one_args, entry_count + 1);
        free(one_args);
    }

    IrInstr *flbl = ir_emit(cx->fn, IR_LABEL);
    flbl->label = false_label;
    IrInstr *mv0 = ir_emit(cx->fn, IR_MOVE);
    mv0->dst = dst;
    mv0->a = ir_imm(0, TYPE_I32);
    mv0->type = TYPE_I32;

    if (do_ssa) {
        /* zero 块：结果恒为 0，跳 join。 */
        ssa_enter_block(cx, &sf->blocks[zero_idx], entry_snap, entry_count);
        SsaValue zero_val = ssa_value_imm(g_ssa_prog, TYPE_I32, 0, "0");
        SsaValue *zero_args = ssa_join_args(zero_val, entry_snap, entry_count);
        ssa_term_jump(&sf->blocks[zero_idx], join_id, zero_args, entry_count + 1);
        free(zero_args);
    }

    IrInstr *elbl = ir_emit(cx->fn, IR_LABEL);
    elbl->label = end_label;

    if (do_ssa) {
        /* head 终结符：按 is_and 选择短路方向。 */
        int then_id = is_and ? right_id : one_id;
        int else_id = is_and ? zero_id : right_id;
        ssa_term_branch(&sf->blocks[head_idx], ssa_cond, then_id, entry_args, entry_count, else_id,
                        entry_args, entry_count);

        /* join 块参数：结果值在前，活跃键集在后。 */
        SsaBlock *join = &sf->blocks[join_idx];
        SsaValue result_pv =
            ssa_block_add_param(g_ssa_prog, join, ssa_temp_name(g_ssa_prog), TYPE_I32);
        ssa_enter_block(cx, join, entry_snap, entry_count);
        cx->ssa_last = result_pv;

        free(entry_snap);
        free(entry_args);
    }

    return dst;
}

static IrOperand lower_binary(GenCtx *cx, ASTNode *node) {
    const char *op = node->binary_op;
    VarType left_type = expr_type_cx(cx, node->left);
    VarType right_type = expr_type_cx(cx, node->right);
    int left_pointer = type_is_pointer(left_type);
    int right_pointer = type_is_pointer(right_type);

    if (node->left->type == AST_ENUM_VARIANT || node->right->type == AST_ENUM_VARIANT) {
        if (strcmp(op, "==") != 0 && strcmp(op, "!=") != 0) {
            irgen_error_at(node, "enum variants cannot be used in arithmetic");
            return ir_imm(0, TYPE_I32);
        }
    }

    if (left_pointer || right_pointer || type_is_fn(left_type) || type_is_fn(right_type)) {
        int is_comparison = strcmp(op, "==") == 0 || strcmp(op, "!=") == 0;
        if (is_comparison) {
            /* 函数指针与 null 的相等比较按指针宽度处理（ADR-0026 可空语义）。 */
            int left_cmp_ptr = left_pointer || type_is_fn(left_type);
            int right_cmp_ptr = right_pointer || type_is_fn(right_type);
            int null_comparison = (node->left->type == AST_NULL && right_cmp_ptr) ||
                                  (node->right->type == AST_NULL && left_cmp_ptr);
            if (!left_cmp_ptr || !right_cmp_ptr || left_type != right_type) {
                if (!null_comparison)
                    irgen_error_at(node,
                                   "pointer equality requires matching pointer types (or null)");
            }
            IrOperand a = lower_expr(cx, node->left);
            SsaValue ssa_a = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand b = lower_expr(cx, node->right);
            SsaValue ssa_b = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand dst = ir_new_temp(cx->fn, TYPE_I32);
            IrInstr *in = ir_emit(cx->fn, IR_BINOP);
            in->dst = dst;
            in->a = a;
            in->b = b;
            in->text = op;
            in->type = TYPE_BOOL;
            in->flags |= IRF_WIDE;
            if (cx->ssa_on && ssa_value_valid(ssa_a) && ssa_value_valid(ssa_b)) {
                SsaValue res = ssa_value_new(g_ssa_prog, TYPE_I32, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_BINOP, op, TYPE_I32, res, 1, ssa_a, ssa_b, 1, 0,
                                    IRF_WIDE);
                cx->ssa_last = res;
            }
            return dst;
        }
        if (type_is_fn(left_type) || type_is_fn(right_type)) {
            irgen_error_at(node, "function pointer only supports == and != comparison");
            return ir_imm(0, TYPE_I32);
        }

        int pointer_plus_integer = (left_pointer && type_is_integer(right_type)) ||
                                   (right_pointer && type_is_integer(left_type));
        if (strcmp(op, "+") == 0 && pointer_plus_integer) {
            VarType pointer_type = left_pointer ? left_type : right_type;
            VarType pointee = type_pointee(pointer_type);
            int scale = type_size(pointee);
            if (pointee == TYPE_VOID || scale == 0) {
                irgen_error_at(node, "pointer arithmetic is not allowed for pointer(void)");
                return ir_imm(0, TYPE_I32);
            }
            IrOperand ptr = left_pointer ? lower_expr(cx, node->left) : lower_expr(cx, node->right);
            SsaValue ssa_ptr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand idx = left_pointer ? lower_expr(cx, node->right) : lower_expr(cx, node->left);
            SsaValue ssa_idx = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand dst = ir_new_temp(cx->fn, pointer_type);
            IrInstr *in = ir_emit(cx->fn, IR_PTR_ADD);
            in->dst = dst;
            in->a = ptr;
            in->b = idx;
            in->imm = scale;
            in->type = pointer_type;
            if (cx->ssa_on && ssa_value_valid(ssa_ptr) && ssa_value_valid(ssa_idx)) {
                SsaValue res = ssa_value_new(g_ssa_prog, pointer_type, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_PTR_ADD, "ptr_add", pointer_type, res, 1,
                                    ssa_ptr, ssa_idx, 1, scale, 0);
                cx->ssa_last = res;
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
                cx->ssa_last = ssa_invalid();
            }
            return dst;
        }

        if (strcmp(op, "-") == 0 && left_pointer && type_is_integer(right_type)) {
            VarType pointee = type_pointee(left_type);
            int scale = type_size(pointee);
            if (pointee == TYPE_VOID || scale == 0) {
                irgen_error_at(node, "pointer arithmetic is not allowed for pointer(void)");
                return ir_imm(0, TYPE_I32);
            }
            IrOperand ptr = lower_expr(cx, node->left);
            SsaValue ssa_ptr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand idx = lower_expr(cx, node->right);
            SsaValue ssa_idx = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand dst = ir_new_temp(cx->fn, left_type);
            IrInstr *in = ir_emit(cx->fn, IR_PTR_SUB);
            in->dst = dst;
            in->a = ptr;
            in->b = idx;
            in->imm = scale;
            in->type = left_type;
            if (cx->ssa_on && ssa_value_valid(ssa_ptr) && ssa_value_valid(ssa_idx)) {
                SsaValue res = ssa_value_new(g_ssa_prog, left_type, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_PTR_SUB, "ptr_sub", left_type, res, 1, ssa_ptr,
                                    ssa_idx, 1, scale, 0);
                cx->ssa_last = res;
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
                cx->ssa_last = ssa_invalid();
            }
            return dst;
        }

        if (strcmp(op, "-") == 0 && left_pointer && right_pointer) {
            VarType pointee = type_pointee(left_type);
            int scale = type_size(pointee);
            if (left_type != right_type || pointee == TYPE_VOID || scale == 0) {
                irgen_error_at(node,
                               "pointer subtraction requires matching non-void pointer types");
                return ir_imm(0, TYPE_I32);
            }
            IrOperand a = lower_expr(cx, node->left);
            SsaValue ssa_a = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand b = lower_expr(cx, node->right);
            SsaValue ssa_b = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand dst = ir_new_temp(cx->fn, TYPE_ISIZE);
            IrInstr *in = ir_emit(cx->fn, IR_PTR_DIFF);
            in->dst = dst;
            in->a = a;
            in->b = b;
            in->imm = scale;
            in->type = TYPE_ISIZE;
            if (cx->ssa_on && ssa_value_valid(ssa_a) && ssa_value_valid(ssa_b)) {
                SsaValue res = ssa_value_new(g_ssa_prog, TYPE_ISIZE, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_PTR_DIFF, "ptr_diff", TYPE_ISIZE, res, 1, ssa_a,
                                    ssa_b, 1, scale, 0);
                cx->ssa_last = res;
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
                cx->ssa_last = ssa_invalid();
            }
            return dst;
        }

        irgen_error_at(node, "unsupported pointer operation");
        return ir_imm(0, TYPE_I32);
    }

    /* TC-0164 S2/S3：128 位整数双 64 位字路径 */
    if (is_128bit_type(left_type) || is_128bit_type(right_type)) {
        int is_comparison = strcmp(op, "==") == 0 || strcmp(op, "!=") == 0 ||
                            strcmp(op, "<") == 0 || strcmp(op, "<=") == 0 || strcmp(op, ">") == 0 ||
                            strcmp(op, ">=") == 0;
        int is_shift = strcmp(op, "<<") == 0 || strcmp(op, ">>") == 0;
        int supported = is_comparison || is_shift || strcmp(op, "+") == 0 || strcmp(op, "-") == 0 ||
                        strcmp(op, "*") == 0 || strcmp(op, "/") == 0 || strcmp(op, "%") == 0 ||
                        strcmp(op, "&") == 0 || strcmp(op, "|") == 0 || strcmp(op, "^") == 0;
        if (!supported) {
            char msg[128];
            snprintf(msg, sizeof(msg), "i128 operator '%s' is not supported", op);
            irgen_error_at(node, msg);
            return ir_imm(0, TYPE_I32);
        }
        VarType target =
            is_shift
                ? ((is_128bit_type(left_type) ? left_type : right_type) == TYPE_U128 ? TYPE_U128
                                                                                     : TYPE_I128)
                : ((left_type == TYPE_U128 || right_type == TYPE_U128) ? TYPE_U128 : TYPE_I128);
        VarType dst_type = is_comparison ? TYPE_I32 : target;
        IrOperand a = lower_expr(cx, node->left);
        IrOperand b = lower_expr(cx, node->right);
        if (a.type != target)
            a = emit_conv(cx, a, target, IRC_ASSIGN);
        if (b.type != target)
            b = emit_conv(cx, b, target, IRC_ASSIGN);
        IrOperand dst = ir_new_temp(cx->fn, dst_type);
        IrInstr *in = ir_emit(cx->fn, IR_BINOP);
        in->dst = dst;
        in->a = a;
        in->b = b;
        in->text = op;
        in->type = dst_type;
        in->flags |= IRF_WIDE128;
        if (target == TYPE_U128)
            in->flags |= IRF_UNSIGNED;
        return dst;
    }

    int is_fp = expr_is_float_cx(cx, node->left) || expr_is_float_cx(cx, node->right);
    VarType ft = expr_type_cx(cx, node);
    int is_f64 = is_fp ? (expr_is_f64_cx(cx, node->left) || expr_is_f64_cx(cx, node->right))
                       : (ft == TYPE_F64);

    if (is_fp && (strcmp(op, "&") == 0 || strcmp(op, "|") == 0 || strcmp(op, "^") == 0 ||
                  strcmp(op, "<<") == 0 || strcmp(op, ">>") == 0 || strcmp(op, "~") == 0)) {
        irgen_error_at(node, "bitwise operations are not supported for floating point types");
        return ir_imm(0, TYPE_I32);
    }

    if (strcmp(op, "&&") == 0)
        return lower_logical(cx, node, 1);
    if (strcmp(op, "||") == 0)
        return lower_logical(cx, node, 0);

    if (is_fp) {
        VarType common = is_f64 ? TYPE_F64 : TYPE_F32;
        IrOperand a = lower_expr(cx, node->left);
        SsaValue ssa_a_raw = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrOperand b = lower_expr(cx, node->right);
        SsaValue ssa_b_raw = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        if (cx->ssa_on)
            cx->ssa_last = ssa_a_raw;
        a = emit_conv(cx, a, common, IRC_TO_FLOAT);
        SsaValue ssa_a = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        if (cx->ssa_on)
            cx->ssa_last = ssa_b_raw;
        b = emit_conv(cx, b, common, IRC_TO_FLOAT);
        SsaValue ssa_b = cx->ssa_on ? cx->ssa_last : ssa_invalid();

        int is_comparison = strcmp(op, "==") == 0 || strcmp(op, "!=") == 0 ||
                            strcmp(op, "<") == 0 || strcmp(op, "<=") == 0 || strcmp(op, ">") == 0 ||
                            strcmp(op, ">=") == 0;
        VarType dst_type = is_comparison ? TYPE_I32 : common;

        IrOperand dst = ir_new_temp(cx->fn, dst_type);
        IrInstr *in = ir_emit(cx->fn, IR_BINOP);
        in->dst = dst;
        in->a = a;
        in->b = b;
        in->text = op;
        in->type = dst_type;
        in->flags |= IRF_FLOAT;
        if (is_f64)
            in->flags |= IRF_F64;

        if (cx->ssa_on && ssa_scalar_ok(dst_type) && ssa_value_valid(ssa_a) &&
            ssa_value_valid(ssa_b)) {
            SsaValue res = ssa_value_new(g_ssa_prog, dst_type, ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_BINOP, op, dst_type, res, 1, ssa_a, ssa_b, 1, 0,
                                in->flags);
            cx->ssa_last = res;
        } else if (cx->ssa_on) {
            cx->ssa_last = ssa_invalid();
            if (cx->ssa_func)
                cx->ssa_func->incomplete = 1;
        }
        return dst;
    }

    /* 整数/枚举路径 */
    int wide = is_64bit_type(ft);
    int is_shift = strcmp(op, "<<") == 0 || strcmp(op, ">>") == 0;
    int l_lit = ast_is_contextual_int_lit(node->left, NULL, NULL, NULL);
    int r_lit = ast_is_contextual_int_lit(node->right, NULL, NULL, NULL);
    VarType exp_l = TYPE_VOID;
    VarType exp_r = TYPE_VOID;
    if (!is_shift) {
        if (l_lit && !r_lit && is_contextual_int_type(right_type) &&
            type_size(type_strip_const(right_type)) >= 4) {
            exp_l = type_strip_const(right_type);
            ft = (strcmp(op, "==") == 0 || strcmp(op, "!=") == 0 || strcmp(op, "<") == 0 ||
                  strcmp(op, "<=") == 0 || strcmp(op, ">") == 0 || strcmp(op, ">=") == 0)
                     ? ft
                     : exp_l;
            wide = is_64bit_type(exp_l);
        } else if (!l_lit && r_lit && is_contextual_int_type(left_type) &&
                   type_size(type_strip_const(left_type)) >= 4) {
            exp_r = type_strip_const(left_type);
            ft = (strcmp(op, "==") == 0 || strcmp(op, "!=") == 0 || strcmp(op, "<") == 0 ||
                  strcmp(op, "<=") == 0 || strcmp(op, ">") == 0 || strcmp(op, ">=") == 0)
                     ? ft
                     : exp_r;
            wide = is_64bit_type(exp_r);
        }
    }
    int unsigned_op;
    if (is_shift)
        unsigned_op = is_64bit_type(left_type) ? is_unsigned_64_type(left_type)
                                               : is_unsigned_32_type(left_type);
    else if (wide)
        unsigned_op = (exp_l != TYPE_VOID && !is_signed_integer_type(exp_l)) ||
                      (exp_r != TYPE_VOID && !is_signed_integer_type(exp_r)) ||
                      (is_64bit_type(left_type) && is_unsigned_64_type(left_type)) ||
                      (is_64bit_type(right_type) && is_unsigned_64_type(right_type));
    else
        unsigned_op = (exp_l != TYPE_VOID && !is_signed_integer_type(exp_l)) ||
                      (exp_r != TYPE_VOID && !is_signed_integer_type(exp_r)) ||
                      is_unsigned_32_type(left_type) || is_unsigned_32_type(right_type);

    IrOperand a = lower_expr_expected(cx, node->left, exp_l);
    SsaValue ssa_a = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand b = lower_expr_expected(cx, node->right, exp_r);
    SsaValue ssa_b = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand dst = ir_new_temp(cx->fn, ft);
    IrInstr *in = ir_emit(cx->fn, IR_BINOP);
    in->dst = dst;
    in->a = a;
    in->b = b;
    in->text = op;
    in->type = ft;
    if (wide)
        in->flags |= IRF_WIDE;
    if (unsigned_op)
        in->flags |= IRF_UNSIGNED;

    if (cx->ssa_on && ssa_scalar_ok(ft) && ssa_value_valid(ssa_a) && ssa_value_valid(ssa_b)) {
        SsaValue res = ssa_value_new(g_ssa_prog, ft, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_BINOP, op, ft, res, 1, ssa_a, ssa_b, 1, 0, in->flags);
        cx->ssa_last = res;
    } else if (cx->ssa_on) {
        cx->ssa_last = ssa_invalid();
        if (cx->ssa_func)
            cx->ssa_func->incomplete = 1;
    }
    return dst;
}

static IrOperand lower_unary(GenCtx *cx, ASTNode *node) {
    if (strcmp(node->unary_op, "address") == 0) {
        ASTNode *operand = node->unary_expr;
        if (operand->type == AST_IDENT) {
            const char *name = operand->value;
            if (!gen_find_local(cx, name))
                check_extern_var_access(cx, node, name, 0);
            GenLocal *v = gen_find_local(cx, name);
            if (!v && !is_global_var(name) && !is_global_array(name) && !is_global_string(name)) {
                int count = 0;
                ASTNode *decl = find_function_decl_named(name, &count);
                if (count == 1) {
                    if (!function_abi_allows_pointer(node, decl, name))
                        return ir_null();
                    VarType fn_type = type_make_fn(fn_sig_from_decl(decl));
                    IrOperand dst = ir_new_temp(cx->fn, fn_type);
                    IrInstr *in = ir_emit(cx->fn, IR_LEA);
                    in->dst = dst;
                    in->a = ir_func_op(name, fn_type);
                    in->type = fn_type;
                    call_sym_from_decl(decl, in);
                    ssa_emit_lea(cx, in->a, fn_type);
                    return dst;
                }
                char msg[192];
                if (count > 1) {
                    snprintf(msg, sizeof(msg),
                             "cannot take address of overloaded function '%s': "
                             "cast to a specific function type first",
                             name);
                } else {
                    snprintf(msg, sizeof(msg), "address() of undeclared function '%s'", name);
                }
                irgen_error_at(node, msg);
                return ir_null();
            }
            if (v) {
                IrOperand place =
                    ir_local_op(v->name, v->type, v->is_array, v->is_param, v->is_string);
                VarType pt = type_make_pointer(v->is_array ? v->type : v->type);
                IrOperand dst = emit_lea(cx, place, pt, v->struct_name[0] ? v->struct_name : NULL);
                ssa_emit_lea(cx, place, pt);
                return dst;
            }
            VarType gt = is_global_array(operand->value) ? find_global_array_type(operand->value)
                                                         : find_global_var_type(operand->value);
            IrOperand place = ir_global_op(operand->value, gt, is_global_array(operand->value),
                                           is_global_string(operand->value));
            IrOperand dst = emit_lea(cx, place, type_make_pointer(gt),
                                     find_global_var_struct_name(operand->value));
            ssa_emit_lea(cx, place, type_make_pointer(gt));
            return dst;
        }
        if (operand->type == AST_ARRAY_ACCESS) {
            IrOperand idx = lower_expr(cx, operand->array_access_index);
            SsaValue ssa_idx = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            VarType elem = expr_type_cx(cx, operand);
            const char *elem_struct = expr_struct_name_cx(cx, operand);
            VarType apt = type_make_pointer(elem);
            IrOperand dst = ir_new_temp(cx->fn, apt);
            IrInstr *in = ir_emit(cx->fn, IR_ELEM_ADDR);
            in->dst = dst;
            in->a = idx;
            in->c = array_place_operand(cx, operand->array_access_name, operand);
            in->type = elem;
            in->imm = (type_is_struct(elem) && elem_struct) ? type_size_named(elem, elem_struct)
                                                            : type_size(elem);
            if (cx->ssa_on && ssa_value_valid(ssa_idx)) {
                SsaValue base_v = ssa_place_value(&in->c);
                SsaValue res = ssa_value_new(g_ssa_prog, apt, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_ELEM_ADDR, "elem_addr", apt, res, 1, base_v,
                                    ssa_idx, 1, in->imm, 0);
                cx->ssa_last = res;
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
                cx->ssa_last = ssa_invalid();
            }
            return dst;
        }
        if (operand->type == AST_FIELD_ACCESS) {
            const char *obj_struct = expr_struct_name_cx(cx, operand->field_object);
            if (obj_struct &&
                struct_registry_field_bit_width(obj_struct, operand->field_name) != 0) {
                irgen_error_at(node, "cannot take address of a bitfield");
                return ir_null();
            }
        }
        irgen_error_at(node, "address() requires a variable or array element");
        return ir_null();
    }

    if (strcmp(node->unary_op, "borrow") == 0 || strcmp(node->unary_op, "borrow_mut") == 0) {
        int is_mut = strcmp(node->unary_op, "borrow_mut") == 0;
        ASTNode *operand = node->unary_expr;
        if (operand->type == AST_IDENT) {
            const char *name = operand->value;
            GenLocal *v = gen_find_local(cx, name);
            if (!v && !is_global_var(name) && !is_global_array(name) && !is_global_string(name)) {
                irgen_error_at(node, is_mut ? "borrow_mut() requires a variable or array element"
                                            : "borrow() requires a variable or array element");
                return ir_null();
            }
            if (v) {
                if (is_mut && type_is_const(v->type)) {
                    irgen_error_at(node, "borrow_mut() requires a non-const binding");
                    return ir_null();
                }
                IrOperand place =
                    ir_local_op(v->name, v->type, v->is_array, v->is_param, v->is_string);
                VarType pt = is_mut ? type_make_mref(v->type) : type_make_ref(v->type);
                IrOperand dst = emit_lea(cx, place, pt, v->struct_name[0] ? v->struct_name : NULL);
                ssa_emit_lea(cx, place, pt);
                return dst;
            }
            VarType gt =
                is_global_array(name) ? find_global_array_type(name) : find_global_var_type(name);
            if (is_mut && type_is_const(gt)) {
                irgen_error_at(node, "borrow_mut() requires a non-const binding");
                return ir_null();
            }
            IrOperand place = ir_global_op(name, gt, is_global_array(name), is_global_string(name));
            VarType pt = is_mut ? type_make_mref(gt) : type_make_ref(gt);
            IrOperand dst = emit_lea(cx, place, pt, find_global_var_struct_name(name));
            ssa_emit_lea(cx, place, pt);
            return dst;
        }
        if (operand->type == AST_ARRAY_ACCESS) {
            IrOperand idx = lower_expr(cx, operand->array_access_index);
            SsaValue ssa_idx = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            VarType elem = expr_type_cx(cx, operand);
            if (is_mut && type_is_const(elem)) {
                irgen_error_at(node, "borrow_mut() requires a non-const binding");
                return ir_null();
            }
            VarType pt = is_mut ? type_make_mref(elem) : type_make_ref(elem);
            const char *elem_struct = expr_struct_name_cx(cx, operand);
            IrOperand dst = ir_new_temp(cx->fn, pt);
            IrInstr *in = ir_emit(cx->fn, IR_ELEM_ADDR);
            in->dst = dst;
            in->a = idx;
            in->c = array_place_operand(cx, operand->array_access_name, operand);
            in->type = elem;
            in->imm = (type_is_struct(elem) && elem_struct) ? type_size_named(elem, elem_struct)
                                                            : type_size(elem);
            if (cx->ssa_on && ssa_value_valid(ssa_idx)) {
                SsaValue base_v = ssa_place_value(&in->c);
                SsaValue res = ssa_value_new(g_ssa_prog, pt, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_ELEM_ADDR, "elem_addr", pt, res, 1, base_v,
                                    ssa_idx, 1, in->imm, 0);
                cx->ssa_last = res;
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
                cx->ssa_last = ssa_invalid();
            }
            return dst;
        }
        if (operand->type == AST_FIELD_ACCESS) {
            const char *obj_struct = expr_struct_name_cx(cx, operand->field_object);
            if (obj_struct &&
                struct_registry_field_bit_width(obj_struct, operand->field_name) != 0) {
                irgen_error_at(node, "cannot take address of a bitfield");
                return ir_null();
            }
            int off =
                obj_struct ? struct_registry_field_offset(obj_struct, operand->field_name) : -1;
            if (off < 0) {
                irgen_error_at(node, "unknown field in borrow()");
                return ir_null();
            }
            VarType ft = struct_registry_field_type(obj_struct, operand->field_name);
            if (is_mut && type_is_const(ft)) {
                irgen_error_at(node, "borrow_mut() requires a non-const binding");
                return ir_null();
            }
            VarType pt = is_mut ? type_make_mref(ft) : type_make_ref(ft);
            IrOperand base = lower_struct_base(cx, operand->field_object);
            SsaValue ssa_base = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand addr = ir_new_temp(cx->fn, pt);
            IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
            add->dst = addr;
            add->a = base;
            add->imm = off;
            add->type = pt;
            if (cx->ssa_on && ssa_value_valid(ssa_base)) {
                SsaValue res = ssa_value_new(g_ssa_prog, pt, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", pt, res, 1, ssa_base,
                                    ssa_invalid(), 0, off, 0);
                cx->ssa_last = res;
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
                cx->ssa_last = ssa_invalid();
            }
            return addr;
        }
        irgen_error_at(node, is_mut ? "borrow_mut() requires a variable or array element"
                                    : "borrow() requires a variable or array element");
        return ir_null();
    }

    if (strcmp(node->unary_op, "dereference") == 0) {
        VarType pointer_type = expr_type_cx(cx, node->unary_expr);
        if (!type_is_pointer(pointer_type)) {
            char msg[128];
            snprintf(msg, sizeof(msg), "dereference() requires a pointer, got %s",
                     var_type_name(pointer_type));
            irgen_error_at(node, msg);
            return ir_imm(0, TYPE_I32);
        }
        if (!type_is_ref(pointer_type) && !type_is_mref(pointer_type) && cx->unsafe_depth < 1) {
            irgen_error_at(node, "'dereference' requires an unsafe block or function");
            return ir_imm(0, TYPE_I32);
        }
        VarType pointee = type_pointee(pointer_type);
        IrOperand ptr = lower_expr(cx, node->unary_expr);
        SsaValue ssa_ptr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrOperand dst = ir_new_temp(cx->fn, pointee);
        IrInstr *in = ir_emit(cx->fn, IR_LOAD_IND);
        in->dst = dst;
        in->a = ptr;
        in->type = pointee;
        if (cx->ssa_on && ssa_scalar_ok(pointee) && ssa_value_valid(ssa_ptr)) {
            SsaValue res = ssa_value_new(g_ssa_prog, pointee, ssa_temp_name(g_ssa_prog));
            int na_flag = ssa_ptr.is_noalias ? IRF_NOALIAS : 0;
            ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", pointee, res, 1, ssa_ptr,
                                ssa_invalid(), 0, 0, na_flag);
            cx->ssa_last = res;
        }
        return dst;
    }

    int is_fp = expr_is_float_cx(cx, node->unary_expr);
    VarType operand_type = expr_type_cx(cx, node->unary_expr);
    int wide = is_64bit_type(operand_type);
    int wide128 = is_128bit_type(operand_type);
    IrOperand src = lower_expr(cx, node->unary_expr);
    SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    VarType rt = expr_type_cx(cx, node);
    IrOperand dst = ir_new_temp(cx->fn, rt);
    IrInstr *in = ir_emit(cx->fn, IR_UNOP);
    in->dst = dst;
    in->a = src;
    in->text = node->unary_op;
    in->type = rt;
    if (is_fp) {
        in->flags |= IRF_FLOAT;
        if (expr_is_f64_cx(cx, node->unary_expr))
            in->flags |= IRF_F64;
    } else if (wide) {
        in->flags |= IRF_WIDE;
    } else if (wide128) {
        in->flags |= IRF_WIDE128;
    }
    if (cx->ssa_on && ssa_scalar_ok(rt) && ssa_value_valid(ssa_src)) {
        SsaValue res = ssa_value_new(g_ssa_prog, rt, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_UNOP, node->unary_op, rt, res, 1, ssa_src,
                            ssa_invalid(), 0, 0, in->flags);
        cx->ssa_last = res;
    }
    return dst;
}

static const char *intrinsic_ssa_name(int id) {
    switch (id) {
    case IRI_WRITE_CP:
        return "write_cp";
    case IRI_READ_BYTE:
        return "read_byte";
    case IRI_STR_LEN:
        return "str_len";
    case IRI_WRITE_BYTE:
        return "write_byte";
    case IRI_STR_SLICE:
        return "str_slice";
    case IRI_FILE_OPEN:
        return "file_open";
    case IRI_FILE_CLOSE:
        return "file_close";
    case IRI_FILE_READ:
        return "file_read";
    case IRI_FILE_WRITE:
        return "file_write";
    case IRI_SYSCALL6:
        return "syscall6";
    case IRI_POPCNT:
        return "popcnt";
    case IRI_TZCNT:
        return "tzcnt";
    case IRI_LZCNT:
        return "lzcnt";
    default:
        return "intrinsic";
    }
}

static IrOperand lower_intrinsic(GenCtx *cx, ASTNode *node, int id) {
    ArgList list;
    memset(&list, 0, sizeof(list));
    SsaValue ssa_args[8];
    int ssa_ok = cx->ssa_on ? 1 : 0;
    for (int i = 0; i < node->arg_count; i++) {
        IrOperand v = lower_expr(cx, node->args[i]);
        VarType at = expr_type_cx(cx, node->args[i]);
        if (cx->ssa_on && i < 8) {
            SsaValue sv = cx->ssa_last;
            if (!ssa_value_valid(sv))
                ssa_ok = 0;
            ssa_args[i] = sv;
        }
        arglist_add(&list, v, at, IR_ARG_GP);
    }
    VarType rt = TYPE_I32;
    if (id == IRI_STR_SLICE)
        rt = TYPE_STRING;
    else if (id == IRI_SYSCALL6)
        rt = TYPE_I64;
    else if (id == IRI_POPCNT || id == IRI_TZCNT || id == IRI_LZCNT)
        rt = TYPE_U64;
    IrOperand dst = ir_new_temp(cx->fn, rt);
    IrInstr *in = ir_emit(cx->fn, IR_INTRINSIC);
    in->dst = dst;
    in->intrinsic = id;
    in->type = rt;
    in->args = list.v;
    in->arg_count = list.n;
    if (ssa_ok && node->arg_count <= 8 && ssa_scalar_ok(rt)) {
        SsaValue res = ssa_value_new(g_ssa_prog, rt, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr_args(cx->ssa_cur, IR_INTRINSIC, intrinsic_ssa_name(id), rt, res, 1,
                                 ssa_args, node->arg_count);
        cx->ssa_last = res;
    } else if (cx->ssa_on) {
        cx->ssa_last = ssa_invalid();
    }
    return dst;
}

/* ---- volatile 访问内建（ADR-0024） ----
 * volatile_read(p): T / volatile_write(p, v): void
 * p 须为 pointer(T)，T 限定为 1/2/4/8 字节整数标量；降级为带
 * IRF_VOLATILE 的普通间接 load/store，宽度由 T 决定。 */
static VarType volatile_pointee_type(GenCtx *cx, ASTNode *call, ASTNode *ptr, const char *fn_name) {
    VarType pt = expr_type_cx(cx, ptr);
    if (!type_is_pointer(pt)) {
        char msg[96];
        snprintf(msg, sizeof(msg), "%s() requires a pointer", fn_name);
        irgen_error_at(call, msg);
        return TYPE_VOID;
    }
    VarType t = type_pointee(pt);
    int sz = type_is_integer(t) ? type_size(t) : 0;
    if (sz != 1 && sz != 2 && sz != 4 && sz != 8) {
        char msg[96];
        snprintf(msg, sizeof(msg), "%s() requires an integer pointer", fn_name);
        irgen_error_at(call, msg);
        return TYPE_VOID;
    }
    return t;
}

static IrOperand lower_volatile_read(GenCtx *cx, ASTNode *node) {
    if (node->arg_count != 1) {
        irgen_error_at(node, "volatile_read() requires 1 argument");
        return ir_imm(0, TYPE_I32);
    }
    VarType t = volatile_pointee_type(cx, node, node->args[0], "volatile_read");
    if (t == TYPE_VOID)
        return ir_imm(0, TYPE_I32);
    IrOperand ptr = lower_expr(cx, node->args[0]);
    SsaValue ssa_ptr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand dst = ir_new_temp(cx->fn, t);
    IrInstr *in = ir_emit(cx->fn, IR_LOAD_IND);
    in->dst = dst;
    in->a = ptr;
    in->type = t;
    in->flags |= IRF_VOLATILE;
    if (cx->ssa_on && ssa_scalar_ok(t) && ssa_value_valid(ssa_ptr)) {
        SsaValue res = ssa_value_new(g_ssa_prog, t, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", t, res, 1, ssa_ptr, ssa_invalid(),
                            0, 0, in->flags);
        cx->ssa_last = res;
    }
    return dst;
}

static IrOperand lower_volatile_write(GenCtx *cx, ASTNode *node) {
    if (node->arg_count != 2) {
        irgen_error_at(node, "volatile_write() requires 2 arguments");
        return ir_none();
    }
    VarType t = volatile_pointee_type(cx, node, node->args[0], "volatile_write");
    if (t == TYPE_VOID)
        return ir_none();
    check_extern_immut_write_through(cx, node, node->args[0]);
    IrOperand ptr = lower_expr(cx, node->args[0]);
    SsaValue ssa_ptr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand val = lower_expr(cx, node->args[1]);
    val = emit_conv(cx, val, t, IRC_ASSIGN);
    SsaValue ssa_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrInstr *in = ir_emit(cx->fn, IR_STORE_IND);
    in->dst = ptr;
    in->a = val;
    in->type = t;
    in->flags |= IRF_VOLATILE;
    if (cx->ssa_on && ssa_scalar_ok(t) && ssa_value_valid(ssa_ptr) && ssa_value_valid(ssa_val)) {
        ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", t, ssa_invalid(), 0, ssa_ptr,
                            ssa_val, 1, 0, in->flags);
    }
    return ir_none();
}

/* ---- 原子操作与内存屏障内建（ADR-0025，seq_cst 最小集） ----
 * 六个名字按名特判；p 须为 pointer(T)，T 限 1/2/4/8 字节整数标量。
 * 原子 load/store 复用 IR_LOAD_IND/IR_STORE_IND + IRF_ATOMIC；
 * RMW 与屏障走 IR_ATOMIC_FETCH_ADD / IR_ATOMIC_EXCHANGE /
 * IR_ATOMIC_CMPXCHG / IR_FENCE。 */
static int parse_atomic_order(ASTNode *arg, int *out_ord) {
    if (!arg || arg->type != AST_ENUM_VARIANT || !arg->enum_name ||
        strcmp(arg->enum_name, "Ordering") != 0 || !arg->value) {
        irgen_error_at(arg, "invalid atomic memory ordering");
        return 0;
    }
    if (strcmp(arg->value, "Relaxed") == 0) {
        *out_ord = IR_ORD_RELAXED;
        return 1;
    }
    if (strcmp(arg->value, "Acquire") == 0) {
        *out_ord = IR_ORD_ACQUIRE;
        return 1;
    }
    if (strcmp(arg->value, "Release") == 0) {
        *out_ord = IR_ORD_RELEASE;
        return 1;
    }
    if (strcmp(arg->value, "AcqRel") == 0) {
        *out_ord = IR_ORD_ACQ_REL;
        return 1;
    }
    if (strcmp(arg->value, "SeqCst") == 0) {
        *out_ord = IR_ORD_SEQ_CST;
        return 1;
    }
    irgen_error_at(arg, "invalid atomic memory ordering");
    return 0;
}

static int atomic_cmpxchg_fail_ok(int succ, int fail) {
    if (fail == IR_ORD_RELEASE || fail == IR_ORD_ACQ_REL)
        return 0;
    if (succ == IR_ORD_RELAXED || succ == IR_ORD_RELEASE)
        return fail == IR_ORD_RELAXED;
    if (succ == IR_ORD_ACQUIRE || succ == IR_ORD_ACQ_REL)
        return fail == IR_ORD_RELAXED || fail == IR_ORD_ACQUIRE;
    return 1; /* succ == IR_ORD_SEQ_CST */
}

static IrOperand lower_atomic_load(GenCtx *cx, ASTNode *node) {
    if (node->arg_count != 2) {
        irgen_error_at(node, "atomic_load() requires 2 arguments");
        return ir_imm(0, TYPE_I32);
    }
    int ord = IR_ORD_SEQ_CST;
    if (!parse_atomic_order(node->args[1], &ord))
        return ir_imm(0, TYPE_I32);
    if (ord == IR_ORD_RELEASE || ord == IR_ORD_ACQ_REL) {
        irgen_error_at(node->args[1], "atomic_load() does not allow Release or AcqRel ordering");
        return ir_imm(0, TYPE_I32);
    }
    VarType t = volatile_pointee_type(cx, node, node->args[0], "atomic_load");
    if (t == TYPE_VOID)
        return ir_imm(0, TYPE_I32);
    IrOperand ptr = lower_expr(cx, node->args[0]);
    SsaValue ssa_ptr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand dst = ir_new_temp(cx->fn, t);
    IrInstr *in = ir_emit(cx->fn, IR_LOAD_IND);
    in->dst = dst;
    in->a = ptr;
    in->type = t;
    in->flags |= IRF_ATOMIC;
    in->atomic_order = ord;
    if (cx->ssa_on && ssa_scalar_ok(t) && ssa_value_valid(ssa_ptr)) {
        SsaValue res = ssa_value_new(g_ssa_prog, t, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", t, res, 1, ssa_ptr, ssa_invalid(),
                            0, 0, in->flags);
        if (cx->ssa_cur->instr_count > 0)
            cx->ssa_cur->instrs[cx->ssa_cur->instr_count - 1].atomic_order = ord;
        cx->ssa_last = res;
    }
    return dst;
}

static IrOperand lower_atomic_store(GenCtx *cx, ASTNode *node) {
    if (node->arg_count != 3) {
        irgen_error_at(node, "atomic_store() requires 3 arguments");
        return ir_none();
    }
    int ord = IR_ORD_SEQ_CST;
    if (!parse_atomic_order(node->args[2], &ord))
        return ir_none();
    if (ord == IR_ORD_ACQUIRE || ord == IR_ORD_ACQ_REL) {
        irgen_error_at(node->args[2], "atomic_store() does not allow Acquire or AcqRel ordering");
        return ir_none();
    }
    VarType t = volatile_pointee_type(cx, node, node->args[0], "atomic_store");
    if (t == TYPE_VOID)
        return ir_none();
    check_extern_immut_write_through(cx, node, node->args[0]);
    IrOperand ptr = lower_expr(cx, node->args[0]);
    SsaValue ssa_ptr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand val = lower_expr(cx, node->args[1]);
    val = emit_conv(cx, val, t, IRC_ASSIGN);
    SsaValue ssa_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrInstr *in = ir_emit(cx->fn, IR_STORE_IND);
    in->dst = ptr;
    in->a = val;
    in->type = t;
    in->flags |= IRF_ATOMIC;
    in->atomic_order = ord;
    if (cx->ssa_on && ssa_scalar_ok(t) && ssa_value_valid(ssa_ptr) && ssa_value_valid(ssa_val)) {
        ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", t, ssa_invalid(), 0, ssa_ptr,
                            ssa_val, 1, 0, in->flags);
        if (cx->ssa_cur->instr_count > 0)
            cx->ssa_cur->instrs[cx->ssa_cur->instr_count - 1].atomic_order = ord;
    }
    return ir_none();
}

static IrOperand lower_atomic_fetch_add(GenCtx *cx, ASTNode *node) {
    if (node->arg_count != 3) {
        irgen_error_at(node, "atomic_fetch_add() requires 3 arguments");
        return ir_imm(0, TYPE_I32);
    }
    int ord = IR_ORD_SEQ_CST;
    if (!parse_atomic_order(node->args[2], &ord))
        return ir_imm(0, TYPE_I32);
    VarType t = volatile_pointee_type(cx, node, node->args[0], "atomic_fetch_add");
    if (t == TYPE_VOID)
        return ir_imm(0, TYPE_I32);
    check_extern_immut_write_through(cx, node, node->args[0]);
    IrOperand ptr = lower_expr(cx, node->args[0]);
    SsaValue ssa_ptr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand delta = lower_expr(cx, node->args[1]);
    delta = emit_conv(cx, delta, t, IRC_ASSIGN);
    SsaValue ssa_delta = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand dst = ir_new_temp(cx->fn, t);
    IrInstr *in = ir_emit(cx->fn, IR_ATOMIC_FETCH_ADD);
    in->dst = dst;
    in->a = ptr;
    in->b = delta;
    in->type = t;
    in->atomic_order = ord;
    if (cx->ssa_on && ssa_scalar_ok(t) && ssa_value_valid(ssa_ptr) && ssa_value_valid(ssa_delta)) {
        SsaValue res = ssa_value_new(g_ssa_prog, t, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_ATOMIC_FETCH_ADD, "atomic_fetch_add", t, res, 1,
                            ssa_ptr, ssa_delta, 1, 0, 0);
        if (cx->ssa_cur->instr_count > 0)
            cx->ssa_cur->instrs[cx->ssa_cur->instr_count - 1].atomic_order = ord;
        cx->ssa_last = res;
    }
    return dst;
}

static IrOperand lower_atomic_exchange(GenCtx *cx, ASTNode *node) {
    if (node->arg_count != 3) {
        irgen_error_at(node, "atomic_exchange() requires 3 arguments");
        return ir_imm(0, TYPE_I32);
    }
    int ord = IR_ORD_SEQ_CST;
    if (!parse_atomic_order(node->args[2], &ord))
        return ir_imm(0, TYPE_I32);
    VarType t = volatile_pointee_type(cx, node, node->args[0], "atomic_exchange");
    if (t == TYPE_VOID)
        return ir_imm(0, TYPE_I32);
    check_extern_immut_write_through(cx, node, node->args[0]);
    IrOperand ptr = lower_expr(cx, node->args[0]);
    SsaValue ssa_ptr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand val = lower_expr(cx, node->args[1]);
    val = emit_conv(cx, val, t, IRC_ASSIGN);
    SsaValue ssa_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand dst = ir_new_temp(cx->fn, t);
    IrInstr *in = ir_emit(cx->fn, IR_ATOMIC_EXCHANGE);
    in->dst = dst;
    in->a = ptr;
    in->b = val;
    in->type = t;
    in->atomic_order = ord;
    if (cx->ssa_on && ssa_scalar_ok(t) && ssa_value_valid(ssa_ptr) && ssa_value_valid(ssa_val)) {
        SsaValue res = ssa_value_new(g_ssa_prog, t, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_ATOMIC_EXCHANGE, "atomic_exchange", t, res, 1, ssa_ptr,
                            ssa_val, 1, 0, 0);
        if (cx->ssa_cur->instr_count > 0)
            cx->ssa_cur->instrs[cx->ssa_cur->instr_count - 1].atomic_order = ord;
        cx->ssa_last = res;
    }
    return dst;
}

static IrOperand lower_atomic_cmpxchg(GenCtx *cx, ASTNode *node) {
    if (node->arg_count != 5) {
        irgen_error_at(node, "atomic_compare_exchange() requires 5 arguments");
        return ir_imm(0, TYPE_BOOL);
    }
    int succ_ord = IR_ORD_SEQ_CST;
    int fail_ord = IR_ORD_SEQ_CST;
    if (!parse_atomic_order(node->args[3], &succ_ord) ||
        !parse_atomic_order(node->args[4], &fail_ord))
        return ir_imm(0, TYPE_BOOL);
    if (!atomic_cmpxchg_fail_ok(succ_ord, fail_ord)) {
        irgen_error_at(
            node->args[4],
            "atomic_compare_exchange() failure ordering must be Relaxed, Acquire, or SeqCst and "
            "not stronger than success ordering");
        return ir_imm(0, TYPE_BOOL);
    }
    VarType t = volatile_pointee_type(cx, node, node->args[0], "atomic_compare_exchange");
    if (t == TYPE_VOID)
        return ir_imm(0, TYPE_BOOL);
    check_extern_immut_write_through(cx, node, node->args[0]);
    IrOperand ptr = lower_expr(cx, node->args[0]);
    SsaValue ssa_ptr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand expected = lower_expr(cx, node->args[1]);
    expected = emit_conv(cx, expected, t, IRC_ASSIGN);
    SsaValue ssa_expected = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand desired = lower_expr(cx, node->args[2]);
    desired = emit_conv(cx, desired, t, IRC_ASSIGN);
    SsaValue ssa_desired = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand dst = ir_new_temp(cx->fn, TYPE_BOOL);
    IrInstr *in = ir_emit(cx->fn, IR_ATOMIC_CMPXCHG);
    in->dst = dst;
    in->a = ptr;
    in->b = expected;
    in->c = desired;
    in->type = t;
    in->atomic_order = succ_ord;
    in->atomic_fail_order = fail_ord;
    if (cx->ssa_on && ssa_value_valid(ssa_ptr) && ssa_value_valid(ssa_expected) &&
        ssa_value_valid(ssa_desired)) {
        SsaValue args[3];
        args[0] = ssa_ptr;
        args[1] = ssa_expected;
        args[2] = ssa_desired;
        SsaValue res = ssa_value_new(g_ssa_prog, TYPE_BOOL, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr_args(cx->ssa_cur, IR_ATOMIC_CMPXCHG, "atomic_compare_exchange",
                                 TYPE_BOOL, res, 1, args, 3);
        if (cx->ssa_cur->instr_count > 0) {
            SsaInstr *si = &cx->ssa_cur->instrs[cx->ssa_cur->instr_count - 1];
            si->atomic_order = succ_ord;
            si->atomic_fail_order = fail_ord;
        }
        cx->ssa_last = res;
    }
    return dst;
}

static IrOperand lower_memory_barrier(GenCtx *cx, ASTNode *node) {
    if (node->arg_count != 1) {
        irgen_error_at(node, "memory_barrier() requires 1 argument");
        return ir_none();
    }
    int ord = IR_ORD_SEQ_CST;
    if (!parse_atomic_order(node->args[0], &ord))
        return ir_none();
    if (ord == IR_ORD_RELAXED) {
        irgen_error_at(node->args[0], "memory_barrier() does not allow Relaxed ordering");
        return ir_none();
    }
    IrInstr *in = ir_emit(cx->fn, IR_FENCE);
    in->type = TYPE_VOID;
    in->atomic_order = ord;
    if (cx->ssa_on) {
        ssa_block_add_instr(cx->ssa_cur, IR_FENCE, "fence", TYPE_VOID, ssa_invalid(), 0,
                            ssa_invalid(), ssa_invalid(), 0, 0, 0);
        if (cx->ssa_cur->instr_count > 0)
            cx->ssa_cur->instrs[cx->ssa_cur->instr_count - 1].atomic_order = ord;
    }
    return ir_none();
}

/* panic(msg: String): void —— 编译器内建（ADR-0051 决策 1）。
 * 有处理器：按普通调用约定调用处理器，随后接终止兜底（处理器提前返回也不会继续执行）；
 * hosted 无处理器：IRI_PANIC_DEFAULT 向 stderr 打印 `panic: <msg>` 并以退出码 101 终止；
 * freestanding 无处理器：编译期诊断挂在 panic 调用点（决策 4）。
 * 语义只在这里判定一次；目标相关序列由后端按 IRI_PANIC_DEFAULT / IRI_TRAP 发射。 */
static IrOperand lower_panic(GenCtx *cx, ASTNode *node) {
    if (node->arg_count != 1) {
        irgen_error_at(node, "panic() requires 1 argument");
        return ir_none();
    }
    if (expr_type_cx(cx, node->args[0]) != TYPE_STRING) {
        irgen_error_at(node, "panic() requires a String argument");
        return ir_none();
    }

    IrInstr *in;
    if (g_panic_handler_decl) {
        lower_call(cx, g_panic_handler_decl, NULL, ir_none(), node->args, 1, 0, ir_none());
    } else if (g_freestanding) {
        irgen_error_at(node, "freestanding target requires a #[panic_handler] function");
        return ir_none();
    } else {
        ArgList list;
        memset(&list, 0, sizeof(list));
        IrOperand msg = lower_expr(cx, node->args[0]);
        SsaValue ssa_msg = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        arglist_add(&list, msg, TYPE_STRING, IR_ARG_GP);
        in = ir_emit(cx->fn, IR_INTRINSIC);
        in->intrinsic = IRI_PANIC_DEFAULT;
        in->line = node->line;
        in->type = TYPE_VOID;
        in->args = list.v;
        in->arg_count = list.n;
        if (cx->ssa_on && cx->ssa_cur) {
            if (ssa_value_valid(ssa_msg)) {
                SsaValue args[1] = {ssa_msg};
                ssa_block_add_instr_args(cx->ssa_cur, IR_INTRINSIC, "panic_default", TYPE_VOID,
                                         ssa_invalid(), 0, args, 1);
            } else if (cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
            }
        }
    }

    in = ir_emit(cx->fn, IR_INTRINSIC);
    in->intrinsic = IRI_TRAP;
    in->line = node->line;
    in->type = TYPE_VOID;
    if (cx->ssa_on && cx->ssa_cur) {
        ssa_block_add_instr(cx->ssa_cur, IR_INTRINSIC, "trap", TYPE_VOID, ssa_invalid(), 0,
                            ssa_invalid(), ssa_invalid(), 0, 0, 0);
        cx->ssa_last = ssa_invalid();
    }
    return ir_imm(0, TYPE_NEVER);
}

static int g_dyn_tmp_counter = 0;

static const char *ensure_dyn_thunk(const char *tname, VarType inner_type, const char *cname,
                                    const ASTNode *method, const ASTNode *impl_decl) {
    char tbuf[192];
    const char *safe_c = (cname && cname[0]) ? cname : var_type_name(inner_type);
    snprintf(tbuf, sizeof(tbuf), "__dthunk_%s__%s__%s", tname, safe_c,
             method->func_name ? method->func_name : "m");
    for (int i = 0; i < P->func_count; i++) {
        if (P->funcs[i].export_name && strcmp(P->funcs[i].export_name, tbuf) == 0)
            return P->funcs[i].export_name;
    }
    IrFunc *tf = ir_new_func(P);
    tf->export_name = strdup(tbuf);
    tf->name = strdup(tbuf);
    tf->sym_is_user = 1;
    tf->from_input = 1;
    tf->ret_type = method->func_ret_type;
    tf->is_void = (method->func_ret_type == TYPE_VOID);

    int np = method->param_count + 1;
    tf->param_count = np;
    tf->params = (IrParam *)calloc((size_t)np, sizeof(IrParam));
    tf->params[0].name = strdup("__self_ptr");
    tf->params[0].type = type_make_pointer(TYPE_U8);
    tf->params[0].is_array = 0;
    for (int k = 0; k < method->param_count; k++) {
        char pn[32];
        snprintf(pn, sizeof(pn), "__a%d", k);
        tf->params[k + 1].name = strdup(pn);
        tf->params[k + 1].type = method->param_types[k];
        tf->params[k + 1].is_array = 0;
    }

    ArgList list = {0};
    IrOperand self_ptr = ir_local_op(tf->params[0].name, tf->params[0].type, 0, 1, 0);
    IrOperand self_val_ptr = ir_new_temp(tf, tf->params[0].type);
    {
        IrInstr *ld = ir_emit(tf, IR_LOAD);
        ld->dst = self_val_ptr;
        ld->a = self_ptr;
        ld->type = tf->params[0].type;
    }
    if (type_is_struct(inner_type) || type_is_enum(inner_type)) {
        arglist_add(&list, self_val_ptr, inner_type, IR_ARG_STRUCT);
    } else {
        IrOperand val = ir_new_temp(tf, inner_type);
        IrInstr *ld = ir_emit(tf, IR_LOAD_IND);
        ld->dst = val;
        ld->a = self_val_ptr;
        ld->type = inner_type;
        arglist_add(&list, val, inner_type, is_float_type(inner_type) ? IR_ARG_XMM : IR_ARG_GP);
    }
    for (int k = 0; k < method->param_count; k++) {
        IrOperand lp = ir_local_op(tf->params[k + 1].name, tf->params[k + 1].type, 0, 1, 0);
        IrOperand lv = ir_new_temp(tf, tf->params[k + 1].type);
        IrInstr *ld = ir_emit(tf, IR_LOAD);
        ld->dst = lv;
        ld->a = lp;
        ld->type = tf->params[k + 1].type;
        arglist_add(&list, lv, tf->params[k + 1].type,
                    is_float_type(tf->params[k + 1].type) ? IR_ARG_XMM : IR_ARG_GP);
    }

    IrOperand ret_dst = ir_new_temp(tf, method->func_ret_type);
    IrInstr *call = ir_emit(tf, IR_CALL);
    call->dst = ret_dst;
    call->type = method->func_ret_type;
    call_sym_from_decl((ASTNode *)impl_decl, call);
    call->args = list.v;
    call->arg_count = list.n;

    IrInstr *ret = ir_emit(tf, IR_RET);
    if (!tf->is_void) {
        ret->a = ret_dst;
        ret->type = method->func_ret_type;
    }
    return tf->export_name;
}

static const char *ensure_dyn_vtable(const ASTNode *tr, VarType inner_type, const char *cname,
                                     const ASTNode *site) {
    const char *tname = tr->trait_name ? tr->trait_name : "?";
    const char *safe_c = (cname && cname[0]) ? cname : var_type_name(inner_type);
    char key[256];
    snprintf(key, sizeof(key), "%s::%s", tname, safe_c);
    unsigned int h = dyn_fnv1a32(key);
    char vname[192];
    snprintf(vname, sizeof(vname), "__vtbl_%s__%s_%08x", tname, safe_c, h);
    for (int i = 0; i < P->global_count; i++) {
        if (P->globals[i].export_name && strcmp(P->globals[i].export_name, vname) == 0)
            return P->globals[i].export_name;
    }

    ASTNode *methods[64];
    int mc = trait_collect_methods(tr, methods, 64, 0);
    TypeArg targ;
    memset(&targ, 0, sizeof(targ));
    targ.type = inner_type;
    targ.type_name = cname ? strdup(cname) : NULL;

    IrSymInit *syms = (IrSymInit *)calloc((size_t)(mc > 0 ? mc : 1), sizeof(IrSymInit));
    int ok = 1;
    for (int k = 0; k < mc; k++) {
        int is_ptr_recv = 0;
        ASTNode *impl = trait_find_impl_method(methods[k], &targ, 1, &is_ptr_recv);
        if (!impl) {
            char msg[320];
            snprintf(
                msg, sizeof(msg),
                "type '%s' does not implement trait '%s': missing '%s' with matching signature",
                safe_c, tname, methods[k]->func_name ? methods[k]->func_name : "?");
            irgen_error_at(site, msg);
            ok = 0;
            break;
        }
        if (is_ptr_recv) {
            IrInstr tmp;
            memset(&tmp, 0, sizeof(tmp));
            call_sym_from_decl(impl, &tmp);
            syms[k].name = tmp.sym_name ? strdup(tmp.sym_name) : NULL;
            syms[k].export_name = tmp.sym_export_name ? strdup(tmp.sym_export_name) : NULL;
            syms[k].is_user = tmp.sym_is_user;
            syms[k].overloaded = tmp.sym_overloaded;
            syms[k].overload_index = tmp.sym_overload_index;
            syms[k].is_plain_extern = tmp.sym_plain_extern;
        } else {
            const char *thunk = ensure_dyn_thunk(tname, inner_type, safe_c, methods[k], impl);
            syms[k].name = strdup(thunk);
            syms[k].export_name = strdup(thunk);
            syms[k].is_user = 1;
            syms[k].overloaded = 0;
            syms[k].overload_index = 0;
            syms[k].is_plain_extern = 0;
        }
    }
    if (targ.type_name)
        free(targ.type_name);
    if (!ok) {
        free(syms);
        return NULL;
    }

    IrGlobal *g = ir_add_global(P, vname, IRG_ARRAY);
    g->export_name = strdup(vname);
    g->type = TYPE_U64;
    g->array_size = mc;
    g->init_kind = IR_INIT_SYMS;
    g->init_syms = syms;
    g->init_sym_count = mc;
    g->is_rodata = 1;
    g->from_input = 1;
    return g->export_name;
}

static IrOperand lower_as_dynamic_to_slot(GenCtx *cx, ASTNode *node) {
    if (node->arg_count != 2 || !node->args[0] || node->args[0]->type != AST_IDENT ||
        !node->args[0]->value) {
        irgen_error_at(node, "as_dynamic expects (Trait, pointer_or_ref)");
        return ir_imm(0, TYPE_I64);
    }
    const char *tname = node->args[0]->value;
    if (!validate_dynamic_trait_name(tname, node))
        return ir_imm(0, TYPE_I64);
    ASTNode *tr = trait_named(tname);
    VarType ptr_t = expr_type_cx(cx, node->args[1]);
    if (!type_is_pointer(ptr_t) && !type_is_ref(ptr_t) && !type_is_mref(ptr_t)) {
        irgen_error_at(node, "as_dynamic second argument must be a pointer or reference");
        return ir_imm(0, TYPE_I64);
    }
    VarType inner = type_strip_const(type_pointee(ptr_t));
    const char *cname = type_aggregate_name(inner);
    const char *vtbl_name = ensure_dyn_vtable(tr, inner, cname, node);
    if (!vtbl_name)
        return ir_imm(0, TYPE_I64);

    IrOperand data_ptr = lower_expr(cx, node->args[1]);
    char tmp_name[64];
    snprintf(tmp_name, sizeof(tmp_name), "__dyn_tmp_%d", g_dyn_tmp_counter++);
    VarType dyn_t = type_make_dyn_trait(tname);
    gen_add_local_ex(cx, tmp_name, dyn_t, NULL, 0, 0, 0, 0, 1);
    IrOperand place = ir_local_op(tmp_name, dyn_t, 0, 0, 0);
    IrOperand base = emit_lea(cx, place, type_make_pointer(TYPE_U64), NULL);

    IrInstr *st0 = ir_emit(cx->fn, IR_STORE_IND);
    st0->dst = base;
    st0->a = data_ptr;
    st0->type = TYPE_U64;

    IrOperand vtbl_g = ir_global_op(vtbl_name, TYPE_U64, 0, 0);
    IrOperand vtbl_addr = emit_lea(cx, vtbl_g, type_make_pointer(TYPE_U64), NULL);
    IrOperand slot8 = ir_new_temp(cx->fn, type_make_pointer(TYPE_U64));
    IrInstr *add8 = ir_emit(cx->fn, IR_ADD_IMM);
    add8->dst = slot8;
    add8->a = base;
    add8->imm = 8;
    add8->type = slot8.type;

    IrInstr *st8 = ir_emit(cx->fn, IR_STORE_IND);
    st8->dst = slot8;
    st8->a = vtbl_addr;
    st8->type = TYPE_U64;

    if (cx->ssa_on && cx->ssa_func) {
        cx->ssa_func->incomplete = 1;
        cx->ssa_last = ssa_invalid();
    }
    return base;
}

static IrOperand lower_call_expr(GenCtx *cx, ASTNode *node) {
    const char *name = node->call_name;

    if (is_unsafe_intrinsic(name) && cx->unsafe_depth < 1) {
        char msg[160];
        snprintf(msg, sizeof(msg), "'%s' requires an unsafe block or function", name);
        irgen_error_at(node, msg);
        return ir_imm(0, TYPE_I32);
    }

    if (strcmp(name, "volatile_read") == 0)
        return lower_volatile_read(cx, node);
    if (strcmp(name, "volatile_write") == 0)
        return lower_volatile_write(cx, node);
    if (strcmp(name, "atomic_load") == 0)
        return lower_atomic_load(cx, node);
    if (strcmp(name, "atomic_store") == 0)
        return lower_atomic_store(cx, node);
    if (strcmp(name, "atomic_fetch_add") == 0)
        return lower_atomic_fetch_add(cx, node);
    if (strcmp(name, "atomic_exchange") == 0)
        return lower_atomic_exchange(cx, node);
    if (strcmp(name, "atomic_compare_exchange") == 0)
        return lower_atomic_cmpxchg(cx, node);
    if (strcmp(name, "memory_barrier") == 0)
        return lower_memory_barrier(cx, node);
    if (strcmp(name, "cstr::from_ptr") == 0) {
        if (cx->unsafe_depth < 1) {
            irgen_error_at(node, "'cstr::from_ptr' requires an unsafe block or function");
            return ir_imm(0, TYPE_CSTR);
        }
        if (node->arg_count != 1) {
            irgen_error_at(node, "'cstr::from_ptr' expects 1 argument");
            return ir_imm(0, TYPE_CSTR);
        }
        VarType at = type_strip_const(expr_type_cx(cx, node->args[0]));
        if (!type_is_pointer(at)) {
            irgen_error_at(node, "'cstr::from_ptr' expects a pointer argument");
            return ir_imm(0, TYPE_CSTR);
        }
        IrOperand val = lower_expr(cx, node->args[0]);
        val.type = TYPE_CSTR;
        return val;
    }

    if (strcmp(name, "linear_into_raw") == 0 || strcmp(name, "linear_from_raw") == 0) {
        if (node->arg_count != 1) {
            char msg[160];
            snprintf(msg, sizeof(msg), "'%s' expects 1 argument", name);
            irgen_error_at(node, msg);
            return ir_imm(0, TYPE_I32);
        }
        /* ADR-0059 决策 5：纯编译期零指令转换原语，直接透传底层值。 */
        return lower_expr(cx, node->args[0]);
    }
    if (strcmp(name, "panic") == 0)
        return lower_panic(cx, node);
    if (strcmp(name, "as_dynamic") == 0) {
        return lower_as_dynamic_to_slot(cx, node);
    }

    if (strcmp(name, "popcnt") == 0 || strcmp(name, "tzcnt") == 0 || strcmp(name, "lzcnt") == 0) {
        if (node->arg_count != 1) {
            char msg[128];
            snprintf(msg, sizeof(msg), "%s() requires 1 argument", name);
            irgen_error_at(node, msg);
            return ir_imm(0, TYPE_U64);
        }
        VarType at = type_strip_const(expr_type_cx(cx, node->args[0]));
        if (!type_is_integer(at) || at == TYPE_BOOL || at == TYPE_CHAR || at == TYPE_I128 ||
            at == TYPE_U128) {
            char msg[128];
            snprintf(msg, sizeof(msg), "%s() requires an integer argument", name);
            irgen_error_at(node, msg);
            return ir_imm(0, TYPE_U64);
        }
        int id = strcmp(name, "popcnt") == 0  ? IRI_POPCNT
                 : strcmp(name, "tzcnt") == 0 ? IRI_TZCNT
                                              : IRI_LZCNT;
        IrOperand res = lower_intrinsic(cx, node, id);
        if (cx->ssa_on)
            cx->ssa_last = ssa_invalid();
        return res;
    }
    if (strcmp(name, "__write_cp") == 0 && node->arg_count == 1)
        return lower_intrinsic(cx, node, IRI_WRITE_CP);
    if (strcmp(name, "__read_byte") == 0 && node->arg_count == 0)
        return lower_intrinsic(cx, node, IRI_READ_BYTE);
    if (strcmp(name, "__str_len") == 0 && node->arg_count == 1)
        return lower_intrinsic(cx, node, IRI_STR_LEN);
    if (strcmp(name, "__write_byte") == 0 && node->arg_count == 1)
        return lower_intrinsic(cx, node, IRI_WRITE_BYTE);
    if (strcmp(name, "__str_slice") == 0 && node->arg_count == 3)
        return lower_intrinsic(cx, node, IRI_STR_SLICE);
    if (strcmp(name, "__file_open") == 0 && node->arg_count == 3)
        return lower_intrinsic(cx, node, IRI_FILE_OPEN);
    if (strcmp(name, "__file_close") == 0 && node->arg_count == 1)
        return lower_intrinsic(cx, node, IRI_FILE_CLOSE);
    if (strcmp(name, "__file_read") == 0 && node->arg_count == 3)
        return lower_intrinsic(cx, node, IRI_FILE_READ);
    if (strcmp(name, "__file_write") == 0 && node->arg_count == 3)
        return lower_intrinsic(cx, node, IRI_FILE_WRITE);
    if (strcmp(name, "__syscall6") == 0 && node->arg_count == 7) {
        if (g_freestanding || !g_target_default_sysv) {
            irgen_error_at(node,
                           "intrinsic '__syscall6' is only supported on POSIX hosted targets");
            return ir_imm(0, TYPE_I64);
        }
        return lower_intrinsic(cx, node, IRI_SYSCALL6);
    }

    /* 间接调用：fp(args)，fp 为 function 类型变量/全局（ADR-0026）。 */
    VarType fp_type = fn_var_type(cx, name);
    if (type_is_fn(fp_type)) {
        ASTNode ident;
        memset(&ident, 0, sizeof(ident));
        ident.type = AST_IDENT;
        ident.value = node->call_name;
        ident.line = node->line;
        return lower_fn_call(cx, node, fp_type, lower_ident(cx, &ident), node->args,
                             node->arg_count);
    }

    ASTNode *decl = resolve_function_call(cx, node);
    if (!decl && strcmp(name, "read_file_arg") != 0)
        return ir_imm(0, TYPE_I32);

    if (decl && decl->type == AST_EXTERN_DECL && decl->is_extern_decl == 1) {
        if (cx->unsafe_depth < 1) {
            char msg[160];
            snprintf(msg, sizeof(msg),
                     "calling extern function '%s' requires an unsafe block or function", name);
            irgen_error_at(node, msg);
        }
        if (type_is_struct(decl->func_ret_type))
            irgen_error_at(node, "struct by value is not supported for extern functions");
    }

    return lower_call(cx, decl, decl ? NULL : name, ir_none(), node->args, node->arg_count, 0,
                      ir_none());
}

/* ---- ADR-0063 M4c-2：数组/切片默认边界检查与 unsafe get_unchecked ---- */

static void emit_bounds_panic(GenCtx *cx, ASTNode *node, int mark_incomplete) {
    int saved_ssa_on = cx->ssa_on;
    if (!mark_incomplete)
        cx->ssa_on = 0; /* SSA 侧已发射 IR_BOUNDS_CHECK，避免把 panic 分支直接发入主块 */
    if (g_panic_handler_decl) {
        ASTNode msg_lit;
        memset(&msg_lit, 0, sizeof(msg_lit));
        msg_lit.type = AST_STRING;
        msg_lit.value = "index out of bounds";
        msg_lit.line = node ? node->line : 0;
        ASTNode *args[1];
        args[0] = &msg_lit;
        lower_call(cx, g_panic_handler_decl, NULL, ir_none(), args, 1, 0, ir_none());
    } else if (g_freestanding) {
        cx->ssa_on = saved_ssa_on;
        irgen_error_at(node, "freestanding target requires a #[panic_handler] function");
        return;
    } else {
        int sidx = ir_add_string(P, "index out of bounds");
        IrOperand msg = ir_none();
        msg.kind = IRV_STR;
        msg.type = TYPE_STRING;
        msg.lit_index = sidx;
        ArgList list;
        memset(&list, 0, sizeof(list));
        arglist_add(&list, msg, TYPE_STRING, IR_ARG_GP);
        IrInstr *in = ir_emit(cx->fn, IR_INTRINSIC);
        in->intrinsic = IRI_PANIC_DEFAULT;
        in->line = node ? node->line : 0;
        in->type = TYPE_VOID;
        in->args = list.v;
        in->arg_count = list.n;
    }
    IrInstr *trap = ir_emit(cx->fn, IR_INTRINSIC);
    trap->intrinsic = IRI_TRAP;
    trap->line = node ? node->line : 0;
    trap->type = TYPE_VOID;
    cx->ssa_on = saved_ssa_on;
    if (mark_incomplete && cx->ssa_on && cx->ssa_func)
        cx->ssa_func->incomplete = 1;
}

static void emit_runtime_bounds_check(GenCtx *cx, ASTNode *node, IrOperand idx, IrOperand len_op,
                                      SsaValue ssa_idx, SsaValue ssa_len) {
    int ssa_emitted = 0;
    if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_idx) && ssa_value_valid(ssa_len)) {
        ssa_block_add_instr(cx->ssa_cur, IR_BOUNDS_CHECK, "bounds_check", TYPE_VOID, ssa_invalid(),
                            0, ssa_idx, ssa_len, 1, 0, 0);
        ssa_emitted = 1;
    }
    IrOperand idx_u = emit_conv(cx, idx, TYPE_U64, IRC_CAST);
    IrOperand cmp = ir_new_temp(cx->fn, TYPE_BOOL);
    IrInstr *bi = ir_emit(cx->fn, IR_BINOP);
    bi->dst = cmp;
    bi->text = ">=";
    bi->a = idx_u;
    bi->b = len_op;
    bi->type = TYPE_U64;
    bi->flags = IRF_WIDE | IRF_UNSIGNED;
    int ok_label = ir_new_label(cx->fn);
    IrInstr *jz = ir_emit(cx->fn, IR_JZ);
    jz->a = cmp;
    jz->label = ok_label;
    emit_bounds_panic(cx, node, !ssa_emitted);
    IrInstr *lbl = ir_emit(cx->fn, IR_LABEL);
    lbl->label = ok_label;
}

/* 返回 1 表示编译期已拦截错误（调用方可提前返回），否则返回 0。 */
static int check_array_bounds(GenCtx *cx, ASTNode *node, ASTNode *idx_expr, IrOperand idx,
                              SsaValue ssa_idx, long long arr_len) {
    if (arr_len <= 0)
        return 0;
    long long cv = 0;
    if (eval_const_int(idx_expr, &cv)) {
        if (cv < 0 || cv >= arr_len) {
            irgen_error_at(node, "index out of bounds");
            return 1;
        }
        return 0; /* 合法编译期常量：零运行期开销 */
    }
    SsaValue ssa_len =
        cx->ssa_on ? ssa_value_imm(g_ssa_prog, TYPE_U64, arr_len, NULL) : ssa_invalid();
    emit_runtime_bounds_check(cx, node, idx, ir_imm(arr_len, TYPE_U64), ssa_idx, ssa_len);
    return 0;
}

static IrOperand lower_slice_data_and_len(GenCtx *cx, ASTNode *recv, int is_str, IrOperand *out_len,
                                          SsaValue *out_ssa_data, SsaValue *out_ssa_len) {
    const char *sname = expr_struct_name_cx(cx, recv);
    if (!sname)
        sname = is_str ? "Str" : "Slice";
    const char *data_field = is_str ? "ptr" : "data";
    IrOperand base = lower_struct_base(cx, recv);
    SsaValue ssa_base = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    int data_off = struct_registry_field_offset(sname, data_field);
    int len_off = struct_registry_field_offset(sname, "length");
    if (data_off < 0)
        data_off = 0;
    if (len_off < 0)
        len_off = 8;

    IrOperand data_addr = base;
    SsaValue ssa_data_addr = ssa_base;
    if (data_off > 0) {
        data_addr = ir_new_temp(cx->fn, type_make_pointer(TYPE_U8));
        IrInstr *ai = ir_emit(cx->fn, IR_ADD_IMM);
        ai->dst = data_addr;
        ai->a = base;
        ai->imm = data_off;
        ai->type = type_make_pointer(TYPE_U8);
        if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_base)) {
            ssa_data_addr =
                ssa_value_new(g_ssa_prog, type_make_pointer(TYPE_U8), ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", type_make_pointer(TYPE_U8),
                                ssa_data_addr, 1, ssa_base, ssa_invalid(), 0, data_off, 0);
        } else {
            ssa_data_addr = ssa_invalid();
        }
    }
    IrOperand data_ptr = ir_new_temp(cx->fn, type_make_pointer(TYPE_U8));
    IrInstr *ld_p = ir_emit(cx->fn, IR_LOAD_IND);
    ld_p->dst = data_ptr;
    ld_p->a = data_addr;
    ld_p->type = type_make_pointer(TYPE_U8);
    SsaValue ssa_data_ptr = ssa_invalid();
    if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_data_addr)) {
        ssa_data_ptr =
            ssa_value_new(g_ssa_prog, type_make_pointer(TYPE_U8), ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", type_make_pointer(TYPE_U8),
                            ssa_data_ptr, 1, ssa_data_addr, ssa_invalid(), 0, 0, 0);
    }

    SsaValue ssa_len_val = ssa_invalid();
    if (out_len) {
        IrOperand len_addr = base;
        SsaValue ssa_len_addr = ssa_base;
        if (len_off > 0) {
            len_addr = ir_new_temp(cx->fn, type_make_pointer(TYPE_U64));
            IrInstr *ai = ir_emit(cx->fn, IR_ADD_IMM);
            ai->dst = len_addr;
            ai->a = base;
            ai->imm = len_off;
            ai->type = type_make_pointer(TYPE_U64);
            if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_base)) {
                ssa_len_addr = ssa_value_new(g_ssa_prog, type_make_pointer(TYPE_U64),
                                             ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", type_make_pointer(TYPE_U64),
                                    ssa_len_addr, 1, ssa_base, ssa_invalid(), 0, len_off, 0);
            } else {
                ssa_len_addr = ssa_invalid();
            }
        }
        IrOperand len_val = ir_new_temp(cx->fn, TYPE_U64);
        IrInstr *ld_l = ir_emit(cx->fn, IR_LOAD_IND);
        ld_l->dst = len_val;
        ld_l->a = len_addr;
        ld_l->type = TYPE_U64;
        *out_len = len_val;
        if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_len_addr)) {
            ssa_len_val = ssa_value_new(g_ssa_prog, TYPE_U64, ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", TYPE_U64, ssa_len_val, 1,
                                ssa_len_addr, ssa_invalid(), 0, 0, 0);
        }
    }
    if (out_ssa_data)
        *out_ssa_data = ssa_data_ptr;
    if (out_ssa_len)
        *out_ssa_len = ssa_len_val;
    return data_ptr;
}

static IrOperand lower_method_call_expr(GenCtx *cx, ASTNode *node) {
    /* ADR-0065 S2：String::as_str() 零拷贝借用视图转换 */
    const char *mname = node->call_name;
    if (mname && strcmp(mname, "as_str") == 0 &&
        type_strip_const(expr_type_cx(cx, node->receiver)) == TYPE_STRING) {
        if (node->arg_count != 0) {
            irgen_error_at(node, "as_str() takes no arguments");
            return ir_none();
        }
        IrOperand sv = lower_expr(cx, node->receiver);
        sv.type = TYPE_STR;
        return sv;
    }
    /* ADR-0063 M4c-2：定长数组与 Slice/Str 的 get/set/get_unchecked/set_unchecked 方法拦截 */
    const char *arr_name = NULL;
    VarType arr_elem = TYPE_INT;
    long long arr_len = 0;
    if (mname && receiver_is_fixed_array(cx, node->receiver, &arr_name, &arr_elem, &arr_len)) {
        if (strcmp(mname, "get_unchecked") == 0) {
            if (cx->unsafe_depth < 1) {
                irgen_error_at(node, "get_unchecked() requires an unsafe block");
                return ir_none();
            }
            if (node->arg_count != 1) {
                irgen_error_at(node, "get_unchecked() requires 1 argument");
                return ir_none();
            }
            IrOperand idx = lower_expr(cx, node->args[0]);
            SsaValue ssa_idx = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand place = array_place_operand(cx, arr_name, node);
            IrOperand dst = ir_new_temp(cx->fn, arr_elem);
            IrInstr *in = ir_emit(cx->fn, IR_LOAD_ARR);
            in->dst = dst;
            in->a = idx;
            in->c = place;
            in->type = arr_elem;
            if (cx->ssa_on && ssa_scalar_ok(arr_elem) && ssa_value_valid(ssa_idx)) {
                SsaValue base_v = ssa_place_value(&place);
                SsaValue res = ssa_value_new(g_ssa_prog, arr_elem, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_LOAD_ARR, "load_arr", arr_elem, res, 1, base_v,
                                    ssa_idx, 1, 0, 0);
                cx->ssa_last = res;
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
                cx->ssa_last = ssa_invalid();
            }
            return dst;
        }
        if (strcmp(mname, "set_unchecked") == 0) {
            if (cx->unsafe_depth < 1) {
                irgen_error_at(node, "get_unchecked() requires an unsafe block");
                return ir_none();
            }
            if (node->arg_count != 2) {
                irgen_error_at(node, "set_unchecked() requires 2 arguments");
                return ir_none();
            }
            IrOperand idx = lower_expr(cx, node->args[0]);
            SsaValue ssa_idx = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand val = lower_expr(cx, node->args[1]);
            val = convert_to(cx, val, expr_type_cx(cx, node->args[1]), arr_elem);
            SsaValue ssa_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrInstr *in = ir_emit(cx->fn, IR_STORE_ARR);
            in->a = idx;
            in->b = val;
            in->c = array_place_operand(cx, arr_name, node);
            in->type = arr_elem;
            if (cx->ssa_on && ssa_scalar_ok(arr_elem) && ssa_value_valid(ssa_idx) &&
                ssa_value_valid(ssa_val)) {
                SsaValue base_v = ssa_place_value(&in->c);
                SsaValue args[3];
                args[0] = base_v;
                args[1] = ssa_idx;
                args[2] = ssa_val;
                ssa_block_add_instr_args(cx->ssa_cur, IR_STORE_ARR, "store_arr", arr_elem,
                                         ssa_invalid(), 0, args, 3);
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
            }
            return ir_none();
        }
    }
    int is_str = 0;
    if (mname && receiver_is_slice_or_str(cx, node->receiver, &is_str)) {
        int is_get = (strcmp(mname, "get") == 0);
        int is_get_u = (strcmp(mname, "get_unchecked") == 0);
        int is_set = (!is_str && strcmp(mname, "set") == 0);
        int is_set_u = (!is_str && strcmp(mname, "set_unchecked") == 0);
        if (is_get || is_get_u || is_set || is_set_u) {
            if ((is_get_u || is_set_u) && cx->unsafe_depth < 1) {
                irgen_error_at(node, "get_unchecked() requires an unsafe block");
                return ir_none();
            }
            int want_args = (is_get || is_get_u) ? 1 : 2;
            if (node->arg_count != want_args) {
                irgen_error_at(node, "invalid argument count for slice element access");
                return ir_none();
            }
            IrOperand len_op = ir_none();
            SsaValue ssa_data_ptr = ssa_invalid();
            SsaValue ssa_len = ssa_invalid();
            IrOperand data_ptr = lower_slice_data_and_len(
                cx, node->receiver, is_str, (is_get || is_set) ? &len_op : NULL, &ssa_data_ptr,
                (is_get || is_set) ? &ssa_len : NULL);
            IrOperand idx = lower_expr(cx, node->args[0]);
            SsaValue ssa_idx = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            if (is_get || is_set)
                emit_runtime_bounds_check(cx, node, idx, len_op, ssa_idx, ssa_len);
            if (cx->ssa_on)
                cx->ssa_last = ssa_idx;
            IrOperand idx_u = emit_conv(cx, idx, TYPE_U64, IRC_CAST);
            SsaValue ssa_idx_u = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand elem_ptr = ir_new_temp(cx->fn, type_make_pointer(TYPE_U8));
            IrInstr *pa = ir_emit(cx->fn, IR_PTR_ADD);
            pa->dst = elem_ptr;
            pa->a = data_ptr;
            pa->b = idx_u;
            pa->imm = 1;
            pa->type = type_make_pointer(TYPE_U8);
            SsaValue ssa_elem_ptr = ssa_invalid();
            if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_data_ptr) &&
                ssa_value_valid(ssa_idx_u)) {
                ssa_elem_ptr = ssa_value_new(g_ssa_prog, type_make_pointer(TYPE_U8),
                                             ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_PTR_ADD, "ptr_add", type_make_pointer(TYPE_U8),
                                    ssa_elem_ptr, 1, ssa_data_ptr, ssa_idx_u, 1, 1, 0);
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
            }
            if (is_get || is_get_u) {
                IrOperand dst = ir_new_temp(cx->fn, TYPE_U8);
                IrInstr *ld = ir_emit(cx->fn, IR_LOAD_IND);
                ld->dst = dst;
                ld->a = elem_ptr;
                ld->type = TYPE_U8;
                if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_elem_ptr)) {
                    SsaValue ssa_dst =
                        ssa_value_new(g_ssa_prog, TYPE_U8, ssa_temp_name(g_ssa_prog));
                    ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", TYPE_U8, ssa_dst, 1,
                                        ssa_elem_ptr, ssa_invalid(), 0, 0, 0);
                    cx->ssa_last = ssa_dst;
                } else if (cx->ssa_on && cx->ssa_func) {
                    cx->ssa_func->incomplete = 1;
                    cx->ssa_last = ssa_invalid();
                }
                return dst;
            }
            IrOperand val = lower_expr(cx, node->args[1]);
            val = convert_to(cx, val, expr_type_cx(cx, node->args[1]), TYPE_U8);
            SsaValue ssa_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrInstr *st = ir_emit(cx->fn, IR_STORE_IND);
            st->dst = elem_ptr;
            st->a = val;
            st->type = TYPE_U8;
            if (cx->ssa_on && cx->ssa_cur && ssa_value_valid(ssa_elem_ptr) &&
                ssa_value_valid(ssa_val)) {
                ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", TYPE_U8, ssa_invalid(),
                                    0, ssa_elem_ptr, ssa_val, 1, 0, 0);
                cx->ssa_last = ssa_invalid();
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
                cx->ssa_last = ssa_invalid();
            }
            return ir_none();
        }
    }

    /* ADR-0077 / CM-15 S2: dynamic(Trait) 方法派发（vtable 间接调用） */
    {
        VarType rvt = type_strip_const(expr_type_cx(cx, node->receiver));
        if (type_is_pointer(rvt) || type_is_ref(rvt) || type_is_mref(rvt))
            rvt = type_strip_const(type_pointee(rvt));
        if (type_is_dyn_trait(rvt)) {
            const char *tname = type_dyn_trait_name(rvt);
            ASTNode *tr = tname ? trait_named(tname) : NULL;
            if (!tr) {
                irgen_error_at(node, "unknown trait in dynamic dispatch");
                return ir_imm(0, TYPE_I32);
            }
            ASTNode *methods[64];
            int mc = trait_collect_methods(tr, methods, 64, 0);
            int slot_idx = -1;
            ASTNode *msig = NULL;
            for (int k = 0; k < mc; k++) {
                if (methods[k]->func_name && strcmp(methods[k]->func_name, node->call_name) == 0) {
                    slot_idx = k;
                    msig = methods[k];
                    break;
                }
            }
            if (slot_idx < 0 || !msig) {
                char msg[256];
                snprintf(msg, sizeof(msg), "trait '%s' has no method '%s'", tname ? tname : "?",
                         node->call_name ? node->call_name : "?");
                irgen_error_at(node, msg);
                return ir_imm(0, TYPE_I32);
            }
            IrOperand base = lower_struct_base(cx, node->receiver);
            IrOperand data_ptr = ir_new_temp(cx->fn, type_make_pointer(TYPE_U8));
            IrInstr *ld_data = ir_emit(cx->fn, IR_LOAD_IND);
            ld_data->dst = data_ptr;
            ld_data->a = base;
            ld_data->type = data_ptr.type;

            IrOperand vtbl_slot_addr = ir_new_temp(cx->fn, type_make_pointer(TYPE_U64));
            IrInstr *add8 = ir_emit(cx->fn, IR_ADD_IMM);
            add8->dst = vtbl_slot_addr;
            add8->a = base;
            add8->imm = 8;
            add8->type = vtbl_slot_addr.type;

            IrOperand vtbl_ptr = ir_new_temp(cx->fn, type_make_pointer(TYPE_U64));
            IrInstr *ld_vtbl = ir_emit(cx->fn, IR_LOAD_IND);
            ld_vtbl->dst = vtbl_ptr;
            ld_vtbl->a = vtbl_slot_addr;
            ld_vtbl->type = vtbl_ptr.type;

            IrOperand fn_slot = vtbl_ptr;
            if (slot_idx > 0) {
                fn_slot = ir_new_temp(cx->fn, type_make_pointer(TYPE_U64));
                IrInstr *add_s = ir_emit(cx->fn, IR_ADD_IMM);
                add_s->dst = fn_slot;
                add_s->a = vtbl_ptr;
                add_s->imm = (long long)slot_idx * 8;
                add_s->type = fn_slot.type;
            }
            IrOperand fn_ptr = ir_new_temp(cx->fn, TYPE_U64);
            IrInstr *ld_fn = ir_emit(cx->fn, IR_LOAD_IND);
            ld_fn->dst = fn_ptr;
            ld_fn->a = fn_slot;
            ld_fn->type = TYPE_U64;

            ArgList list = {0};
            arglist_add(&list, data_ptr, data_ptr.type, IR_ARG_GP);
            for (int k = 0; k < node->arg_count; k++) {
                VarType at = expr_type_cx(cx, node->args[k]);
                VarType pt = (k < msig->param_count) ? msig->param_types[k] : at;
                IrOperand av = lower_expr(cx, node->args[k]);
                av = convert_to(cx, av, at, pt);
                arglist_add(&list, av, pt, is_float_type(pt) ? IR_ARG_XMM : IR_ARG_GP);
            }

            VarType rt = msig->func_ret_type;
            IrOperand dst = ir_new_temp(cx->fn, rt);
            IrInstr *call = ir_emit(cx->fn, IR_CALL);
            call->dst = dst;
            call->type = rt;
            call->flags |= IRF_INDIRECT;
            call->a = fn_ptr;
            call->args = list.v;
            call->arg_count = list.n;
            if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
                cx->ssa_last = ssa_invalid();
            }
            return dst;
        }
    }

    /* obj.cb(args)：cb 为 function 类型字段时走间接调用，而非类方法解析。 */
    const char *obj_struct = expr_struct_name_cx(cx, node->receiver);
    if (obj_struct) {
        VarType ft = struct_registry_field_type(obj_struct, node->call_name);
        if (type_is_fn(ft)) {
            ASTNode acc;
            memset(&acc, 0, sizeof(acc));
            acc.type = AST_FIELD_ACCESS;
            acc.field_object = node->receiver;
            acc.field_name = node->call_name;
            acc.line = node->line;
            return lower_fn_call(cx, node, ft, lower_expr(cx, &acc), node->args, node->arg_count);
        }
    }
    ASTNode *decl = resolve_method_call(cx, node);
    if (!decl)
        return ir_imm(0, TYPE_I32);
    IrOperand self = lower_struct_base(cx, node->receiver);
    return lower_call(cx, decl, NULL, self, node->args, node->arg_count, 1, ir_none());
}

static IrOperand lower_cast(GenCtx *cx, ASTNode *node) {
    VarType target = node->var_type;
    VarType source_type = expr_type_cx(cx, node->expr);

    /* 重载消歧：cast(function(...): R, address(fn)) / cast(function(...): R, fn)
     * 按目标签名挑出唯一重载，直接产生函数地址（ADR-0026 决策第 3 条）。 */
    if (type_is_fn(target)) {
        ASTNode *name_node = NULL;
        if (node->expr->type == AST_IDENT) {
            name_node = node->expr;
        } else if (node->expr->type == AST_UNARY && node->expr->unary_expr &&
                   strcmp(node->expr->unary_op, "address") == 0 &&
                   node->expr->unary_expr->type == AST_IDENT) {
            name_node = node->expr->unary_expr;
        }
        if (name_node) {
            const FnSig *want = fn_sig_lookup(type_fn_sig(target));
            int count = 0;
            ASTNode *decl = find_function_decl_named(name_node->value, &count);
            if (count > 1 && want)
                decl = find_function_decl_by_sig(name_node->value, want);
            if (count > 0 && decl) {
                int sig = fn_sig_from_decl(decl);
                if (want && sig == type_fn_sig(target)) {
                    if (!function_abi_allows_pointer(node, decl, name_node->value))
                        return ir_none();
                    VarType fn_type = type_make_fn(sig);
                    IrOperand dst = ir_new_temp(cx->fn, fn_type);
                    IrInstr *in = ir_emit(cx->fn, IR_LEA);
                    in->dst = dst;
                    in->a = ir_func_op(name_node->value, fn_type);
                    in->type = fn_type;
                    call_sym_from_decl(decl, in);
                    return dst;
                }
                irgen_error_at(node, "function pointer cast signature mismatch");
                return ir_none();
            }
        }
    }

    int source_is_fn = type_is_fn(source_type);
    int target_is_fn = type_is_fn(target);
    int source_is_enum = (type_is_enum(source_type));
    int source_is_float = is_float_type(source_type);
    int source_is_int = type_is_integer(source_type) || source_is_enum ||
                        type_strip_const(source_type) == TYPE_RUNE;
    int source_is_ptr = type_is_pointer(source_type);
    int source_is_cstr = (type_strip_const(source_type) == TYPE_CSTR);
    int target_is_int = type_is_integer(target) || type_strip_const(target) == TYPE_RUNE;
    int target_is_ptr = type_is_pointer(target);
    int target_is_cstr = (type_strip_const(target) == TYPE_CSTR);

    /* 函数指针与 pointer(byte)/pointer(u8) 之间仅允许显式未检查往返。 */
    int byte_ptr_source = source_is_ptr && (type_pointee(source_type) == TYPE_BYTE ||
                                            type_pointee(source_type) == TYPE_U8);
    int byte_ptr_target =
        target_is_ptr && (type_pointee(target) == TYPE_BYTE || type_pointee(target) == TYPE_U8);
    if (source_is_fn || target_is_fn) {
        int ok = (source_is_fn && target_is_fn) || (source_is_fn && byte_ptr_target) ||
                 (byte_ptr_source && target_is_fn);
        if (!ok) {
            irgen_error_at(node, "function pointer can only be cast to a matching "
                                 "function type or pointer(byte)/pointer(u8)");
        }
    } else if ((source_is_cstr && target_is_ptr) || (source_is_ptr && target_is_cstr) ||
               (source_is_cstr && target_is_cstr)) {
        /* ADR-0079: explicit 8-byte pointer reinterpret between CStr and pointer(T) */
    } else {
        if (source_is_enum && !target_is_int)
            irgen_error_at(node, "enum values can only be cast to an integer type");
        if (!((source_is_ptr && (target_is_ptr || target_is_int)) ||
              (source_is_int && (target_is_ptr || target_is_int)) ||
              (source_is_float && target_is_int))) {
            irgen_error_at(node, "cast requires a pointer or integer source and "
                                 "target type, or a floating-point source and an "
                                 "integer target type");
        }
    }
    IrOperand src = lower_expr(cx, node->expr);
    return emit_conv(cx, src, target, IRC_CAST);
}

static int is_int_or_char_type(VarType t) {
    VarType b = type_strip_const(t);
    return b == TYPE_INT || b == TYPE_CHAR || b == TYPE_BYTE || b == TYPE_I8 || b == TYPE_I16 ||
           b == TYPE_I32 || b == TYPE_I64 || b == TYPE_I128 || b == TYPE_U8 || b == TYPE_U16 ||
           b == TYPE_U32 || b == TYPE_U64 || b == TYPE_U128 || b == TYPE_USIZE || b == TYPE_ISIZE;
}

static int check_str_rune_implicit_conv(ASTNode *node, VarType from, VarType to,
                                        const ASTNode *expr) {
    VarType f = type_strip_const(from);
    VarType t = type_strip_const(to);
    if (f == t)
        return 0;
    /* String literals may adapt directly to str (zero-heap .rdata) or String (ADR-0008). */
    if (expr && (expr->type == AST_STRING || expr->type == AST_BUILD_CONST) &&
        (t == TYPE_STR || t == TYPE_STRING))
        return 0;
    if (f == TYPE_STR && t == TYPE_STRING) {
        irgen_error_at(node, "cannot implicitly convert 'str' to 'String'");
        return 1;
    }
    if (f == TYPE_STRING && t == TYPE_STR) {
        irgen_error_at(node, "cannot implicitly convert 'String' to 'str'");
        return 1;
    }
    if (f == TYPE_CSTR && (t == TYPE_STR || t == TYPE_STRING)) {
        irgen_error_at(node, "cannot implicitly convert 'cstr' to string type");
        return 1;
    }
    if ((f == TYPE_STR || f == TYPE_STRING) && t == TYPE_CSTR) {
        irgen_error_at(node, "cannot implicitly convert string type to 'cstr'");
        return 1;
    }
    if (f == TYPE_RUNE && is_int_or_char_type(t)) {
        irgen_error_at(node, "cannot implicitly convert 'rune' to integer type");
        return 1;
    }
    if (is_int_or_char_type(f) && t == TYPE_RUNE) {
        irgen_error_at(node, "cannot implicitly convert integer type to 'rune'");
        return 1;
    }
    return 0;
}

static VarType bitfield_backing_type(int total_size) {
    if (total_size == 1)
        return TYPE_U8;
    if (total_size == 2)
        return TYPE_U16;
    if (total_size == 4)
        return TYPE_U32;
    return TYPE_U64;
}

static unsigned long long bitfield_raw_mask(int width) {
    if (width >= 64)
        return ~0ULL;
    if (width <= 0)
        return 0ULL;
    return (1ULL << width) - 1ULL;
}

static int bitfield_is_signed_type(VarType t) {
    t = type_strip_const(t);
    return t == TYPE_I8 || t == TYPE_I16 || t == TYPE_I32 || t == TYPE_INT || t == TYPE_I64;
}

static IrOperand emit_bf_binop(GenCtx *cx, const char *op, IrOperand a, IrOperand b, VarType ty,
                               int flags) {
    IrOperand dst = ir_new_temp(cx->fn, ty);
    IrInstr *in = ir_emit(cx->fn, IR_BINOP);
    in->dst = dst;
    in->a = a;
    in->b = b;
    in->text = op;
    in->type = ty;
    in->flags = flags;
    return dst;
}

static IrOperand emit_bf_binop_ssa(GenCtx *cx, const char *op, IrOperand a, IrOperand b,
                                   SsaValue sa, SsaValue sb, VarType ty, int flags,
                                   SsaValue *out_ssa) {
    IrOperand dst = emit_bf_binop(cx, op, a, b, ty, flags);
    if (cx->ssa_on && ssa_scalar_ok(ty) && ssa_value_valid(sa) && ssa_value_valid(sb)) {
        SsaValue res = ssa_value_new(g_ssa_prog, ty, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_BINOP, op, ty, res, 1, sa, sb, 1, 0, flags);
        cx->ssa_last = res;
        if (out_ssa)
            *out_ssa = res;
    } else if (out_ssa) {
        *out_ssa = ssa_invalid();
    }
    return dst;
}

static IrOperand lower_field_access(GenCtx *cx, ASTNode *node) {
    if (node->field_name && strcmp(node->field_name, "len") == 0 &&
        type_strip_const(expr_type_cx(cx, node->field_object)) == TYPE_STR) {
        IrOperand str_val = lower_expr(cx, node->field_object);
        SsaValue ssa_str = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrOperand tmp_slot = ir_new_temp(cx->fn, TYPE_STR);
        IrInstr *st = ir_emit(cx->fn, IR_STORE);
        st->dst = tmp_slot;
        st->a = str_val;
        st->type = TYPE_STR;
        IrOperand base = emit_lea(cx, tmp_slot, type_make_pointer(TYPE_VOID), NULL);
        IrOperand addr = ir_new_temp(cx->fn, type_make_pointer(TYPE_USIZE));
        IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
        add->dst = addr;
        add->a = base;
        add->imm = 8;
        add->type = addr.type;
        IrOperand dst = ir_new_temp(cx->fn, TYPE_USIZE);
        IrInstr *ld = ir_emit(cx->fn, IR_LOAD_IND);
        ld->dst = dst;
        ld->a = addr;
        ld->type = TYPE_USIZE;
        if (cx->ssa_on && ssa_value_valid(ssa_str)) {
            SsaValue ssa_tmp = ssa_value_local(g_ssa_prog, TYPE_STR, tmp_slot.name, 0, 0, 0);
            ssa_block_add_instr(cx->ssa_cur, IR_STORE, "store", TYPE_STR, ssa_tmp, 1, ssa_str,
                                ssa_invalid(), 0, 0, 0);
            SsaValue ssa_base =
                ssa_value_new(g_ssa_prog, type_make_pointer(TYPE_VOID), ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_LEA, "lea", type_make_pointer(TYPE_VOID), ssa_base,
                                1, ssa_tmp, ssa_invalid(), 0, 0, 0);
            SsaValue ssa_addr =
                ssa_value_new(g_ssa_prog, type_make_pointer(TYPE_USIZE), ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", type_make_pointer(TYPE_USIZE),
                                ssa_addr, 1, ssa_base, ssa_invalid(), 0, 8, 0);
            SsaValue ssa_dst = ssa_value_new(g_ssa_prog, TYPE_USIZE, ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", TYPE_USIZE, ssa_dst, 1,
                                ssa_addr, ssa_invalid(), 0, 0, 0);
            cx->ssa_last = ssa_dst;
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
            cx->ssa_last = ssa_invalid();
        }
        return dst;
    }
    const char *obj_struct = expr_struct_name_cx(cx, node->field_object);
    StructDef *obj_def = obj_struct ? struct_registry_lookup(obj_struct) : NULL;
    int off = obj_struct ? struct_registry_field_offset(obj_struct, node->field_name) : -1;
    if (off < 0) {
        if (obj_struct && strncmp(obj_struct, "__tuple_", 8) == 0)
            irgen_error_at(node, "tuple index out of bounds");
        else
            irgen_error_at(node, "unknown field in field access");
        return ir_imm(0, TYPE_I32);
    }
    if (obj_def && obj_def->is_union && cx->unsafe_depth < 1) {
        char msg[256];
        snprintf(msg, sizeof(msg), "reading union field '%s' requires an unsafe block or function",
                 node->field_name ? node->field_name : "");
        irgen_error_at(node, msg);
    }
    VarType ft = struct_registry_field_type(obj_struct, node->field_name);
    if (obj_def && obj_def->is_bitfield) {
        int bw = struct_registry_field_bit_width(obj_struct, node->field_name);
        int boff = struct_registry_field_bit_offset(obj_struct, node->field_name);
        VarType bt = bitfield_backing_type(obj_def->total_size);
        IrOperand base = lower_struct_base(cx, node->field_object);
        SsaValue ssa_base = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrOperand raw_small = ir_new_temp(cx->fn, bt);
        IrInstr *ld = ir_emit(cx->fn, IR_LOAD_IND);
        ld->dst = raw_small;
        ld->a = base;
        ld->type = bt;
        SsaValue ssa_cur = ssa_invalid();
        if (cx->ssa_on && ssa_scalar_ok(bt) && ssa_value_valid(ssa_base)) {
            ssa_cur = ssa_value_new(g_ssa_prog, bt, ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", bt, ssa_cur, 1, ssa_base,
                                ssa_invalid(), 0, 0, 0);
            cx->ssa_last = ssa_cur;
        }
        IrOperand cur = emit_conv(cx, raw_small, TYPE_U64, IRC_CAST);
        ssa_cur = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        if (boff > 0) {
            SsaValue ssa_boff =
                cx->ssa_on ? ssa_value_imm(g_ssa_prog, TYPE_U64, boff, NULL) : ssa_invalid();
            cur = emit_bf_binop_ssa(cx, ">>", cur, ir_imm(boff, TYPE_U64), ssa_cur, ssa_boff,
                                    TYPE_U64, IRF_WIDE | IRF_UNSIGNED, &ssa_cur);
        }
        if (bw < 64) {
            long long mval = (long long)bitfield_raw_mask(bw);
            SsaValue ssa_mask =
                cx->ssa_on ? ssa_value_imm(g_ssa_prog, TYPE_U64, mval, NULL) : ssa_invalid();
            cur = emit_bf_binop_ssa(cx, "&", cur, ir_imm(mval, TYPE_U64), ssa_cur, ssa_mask,
                                    TYPE_U64, IRF_WIDE | IRF_UNSIGNED, &ssa_cur);
        }
        if (bitfield_is_signed_type(ft) && bw < 64) {
            int sh = 64 - bw;
            SsaValue ssa_shu =
                cx->ssa_on ? ssa_value_imm(g_ssa_prog, TYPE_U64, sh, NULL) : ssa_invalid();
            SsaValue ssa_shifted = ssa_invalid();
            IrOperand shifted =
                emit_bf_binop_ssa(cx, "<<", cur, ir_imm(sh, TYPE_U64), ssa_cur, ssa_shu, TYPE_U64,
                                  IRF_WIDE | IRF_UNSIGNED, &ssa_shifted);
            cx->ssa_last = ssa_shifted;
            IrOperand as_i64 = emit_conv(cx, shifted, TYPE_I64, IRC_CAST);
            SsaValue ssa_i64 = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            SsaValue ssa_shi =
                cx->ssa_on ? ssa_value_imm(g_ssa_prog, TYPE_I64, sh, NULL) : ssa_invalid();
            cur = emit_bf_binop_ssa(cx, ">>", as_i64, ir_imm(sh, TYPE_I64), ssa_i64, ssa_shi,
                                    TYPE_I64, IRF_WIDE, &ssa_cur);
        }
        cx->ssa_last = ssa_cur;
        IrOperand dst = emit_conv(cx, cur, ft, IRC_CAST);
        if (cx->ssa_on && (!ssa_value_valid(cx->ssa_last) || !ssa_scalar_ok(ft)) && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
            cx->ssa_last = ssa_invalid();
        }
        return dst;
    }
    IrOperand base = lower_struct_base(cx, node->field_object);
    SsaValue ssa_base = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    /* BUG-075：结构体字段作为值传参（如 sum_point(box.p)）时，SysV 调用方
     * 需要按结构体真实大小分类/拷贝，临时量必须携带字段结构体名，否则
     * sysv_describe_value 退化成标量大小（Win64 按地址传参故未暴露）。 */
    IrOperand addr = ir_new_temp(cx->fn, type_make_pointer(ft));
    IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
    add->dst = addr;
    add->a = base;
    add->imm = off;
    add->type = addr.type;

    if (cx->ssa_on && ssa_value_valid(ssa_base)) {
        SsaValue res = ssa_value_new(g_ssa_prog, type_make_pointer(ft), ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", type_make_pointer(ft), res, 1,
                            ssa_base, ssa_invalid(), 0, off, 0);
        cx->ssa_last = res;
    }

    if (type_is_struct(ft))
        return addr;

    SsaValue ssa_addr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand dst = ir_new_temp(cx->fn, ft);
    IrInstr *in = ir_emit(cx->fn, IR_LOAD_IND);
    in->dst = dst;
    in->a = addr;
    in->type = ft;
    if (cx->ssa_on && ssa_scalar_ok(ft) && ssa_value_valid(ssa_addr)) {
        SsaValue res = ssa_value_new(g_ssa_prog, ft, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", ft, res, 1, ssa_addr,
                            ssa_invalid(), 0, 0, 0);
        cx->ssa_last = res;
    } else if (cx->ssa_on && cx->ssa_func) {
        cx->ssa_func->incomplete = 1;
        cx->ssa_last = ssa_invalid();
    }
    return dst;
}

static IrOperand lower_array_access(GenCtx *cx, ASTNode *node) {
    GenLocal *arr_v = gen_find_local(cx, node->array_access_name);
    VarType target_t = arr_v ? type_strip_const(arr_v->type)
                             : type_strip_const(find_global_var_type(node->array_access_name));
    if (target_t == TYPE_STR && (!arr_v || !arr_v->is_array)) {
        irgen_error_at(node, "str does not support direct indexing; use byte/utf8 helpers");
        return ir_none();
    }
    IrOperand idx = lower_expr(cx, node->array_access_index);
    SsaValue ssa_idx = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    long long arr_len =
        arr_v ? (long long)arr_v->array_size : find_global_array_size(node->array_access_name);
    if (arr_len > 0) {
        if (check_array_bounds(cx, node, node->array_access_index, idx, ssa_idx, arr_len))
            return ir_none();
    }
    IrOperand place = array_place_operand(cx, node->array_access_name, node);
    VarType elem = expr_type_cx(cx, node);
    IrOperand dst = ir_new_temp(cx->fn, elem);
    IrInstr *in = ir_emit(cx->fn, IR_LOAD_ARR);
    in->dst = dst;
    in->a = idx;
    in->c = place;
    in->type = elem;
    if (cx->ssa_on && ssa_scalar_ok(elem) && ssa_value_valid(ssa_idx)) {
        SsaValue base_v = ssa_place_value(&place);
        SsaValue res = ssa_value_new(g_ssa_prog, elem, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_LOAD_ARR, "load_arr", elem, res, 1, base_v, ssa_idx, 1,
                            0, 0);
        cx->ssa_last = res;
    } else if (cx->ssa_on && cx->ssa_func) {
        cx->ssa_func->incomplete = 1;
        cx->ssa_last = ssa_invalid();
    }
    return dst;
}

static long long type_align_named(VarType t, const char *struct_name) {
    if (type_is_pointer(t))
        return 8;
    if (type_is_fn(t))
        return 8;
    if (type_is_struct(t) && struct_name) {
        StructDef *def = struct_registry_lookup(struct_name);
        if (def && def->total_align > 0)
            return def->total_align;
        return 8;
    }
    if (type_is_enum(t) && struct_name) {
        EnumDef *def = enum_registry_lookup(struct_name);
        if (def && def->total_align > 0)
            return def->total_align;
        return 4;
    }
    if (is_128bit_type(t))
        return 16;
    int sz = type_size(t);
    if (sz > 8)
        sz = 8;
    return sz < 1 ? 1 : sz;
}

static long long eval_offset_of(ASTNode *node) {
    const char *sname = type_struct_name(node->var_type);
    int off = struct_registry_field_offset(sname, node->field_name);
    if (off < 0) {
        char msg[160];
        snprintf(msg, sizeof(msg), "unknown struct '%s' or field '%s' in offset_of",
                 sname ? sname : "", node->field_name ? node->field_name : "");
        irgen_error_at(node, msg);
        return 0;
    }
    return (long long)off;
}

static ASTNode *g_comptime_program = NULL;

enum {
    CT_MAX_STEPS = 65536,
    CT_MAX_DEPTH = 64,
    CT_MAX_LOCALS = 512,
    CT_MAX_ARR_ELEMS = 8192, /* 64 KiB of i64 slots (ADR-0075 §3) */
};

enum {
    CT_FLOW_NONE = 0,
    CT_FLOW_RETURN = 1,
    CT_FLOW_BREAK = 2,
    CT_FLOW_CONTINUE = 3,
    CT_FLOW_ERR = 4,
};

typedef struct {
    int steps;
    int depth;
    int failed;
    int ret_is_arr;
    int ret_arr_off;
    int ret_arr_len;
} CtState;

typedef struct {
    char names[CT_MAX_LOCALS][64];
    long long vals[CT_MAX_LOCALS];
    int arr_off[CT_MAX_LOCALS];
    int arr_len[CT_MAX_LOCALS];
    int count;
    int base;
    long long arr_buf[CT_MAX_ARR_ELEMS];
    int arr_used;
} CtEnv;

static ASTNode *ct_find_fn(const char *name) {
    if (!g_comptime_program || !name)
        return NULL;
    ASTNode *fallback_ext = NULL;
    for (int i = 0; i < g_comptime_program->stmt_count; i++) {
        ASTNode *s = g_comptime_program->stmts[i];
        if (!s || !s->func_name)
            continue;
        if (strcmp(s->func_name, name) != 0)
            continue;
        if (s->type == AST_FUNC_DEF)
            return s;
        if (s->type == AST_EXTERN_DECL)
            fallback_ext = s;
    }
    return fallback_ext;
}

static int ct_env_get(CtEnv *env, const char *name, long long *out) {
    if (!env || !name)
        return 0;
    for (int i = env->count - 1; i >= env->base; i--) {
        if (strcmp(env->names[i], name) == 0) {
            *out = env->vals[i];
            return 1;
        }
    }
    return 0;
}

static int ct_env_set(CtEnv *env, const char *name, long long val) {
    if (!env || !name)
        return 0;
    for (int i = env->count - 1; i >= env->base; i--) {
        if (strcmp(env->names[i], name) == 0) {
            env->vals[i] = val;
            return 1;
        }
    }
    return 0;
}

static int ct_env_get_arr(CtEnv *env, const char *name, int *out_off, int *out_len) {
    if (!env || !name)
        return 0;
    for (int i = env->count - 1; i >= env->base; i--) {
        if (strcmp(env->names[i], name) == 0 && env->arr_len[i] > 0) {
            *out_off = env->arr_off[i];
            *out_len = env->arr_len[i];
            return 1;
        }
    }
    return 0;
}

static int ct_env_def(CtState *st, CtEnv *env, ASTNode *node, const char *name, long long val) {
    if (env->count >= CT_MAX_LOCALS) {
        irgen_error_at(node, "comptime local variable limit exceeded");
        st->failed = 1;
        return 0;
    }
    snprintf(env->names[env->count], 64, "%s", name);
    env->vals[env->count] = val;
    env->arr_off[env->count] = -1;
    env->arr_len[env->count] = 0;
    env->count++;
    return 1;
}

static int ct_env_def_arr(CtState *st, CtEnv *env, ASTNode *node, const char *name, int len) {
    if (env->count >= CT_MAX_LOCALS) {
        irgen_error_at(node, "comptime local variable limit exceeded");
        st->failed = 1;
        return 0;
    }
    if (len <= 0 || env->arr_used + len > CT_MAX_ARR_ELEMS) {
        irgen_error_at(node, "comptime storage limit exceeded");
        st->failed = 1;
        return 0;
    }
    int off = env->arr_used;
    for (int i = 0; i < len; i++)
        env->arr_buf[off + i] = 0;
    env->arr_used += len;
    snprintf(env->names[env->count], 64, "%s", name);
    env->vals[env->count] = 0;
    env->arr_off[env->count] = off;
    env->arr_len[env->count] = len;
    env->count++;
    return 1;
}

static int ct_step(CtState *st, ASTNode *node) {
    st->steps++;
    if (st->steps > CT_MAX_STEPS) {
        irgen_error_at(node, "comptime evaluation step limit exceeded");
        st->failed = 1;
        return 0;
    }
    return 1;
}

static int ct_eval_expr(CtState *st, CtEnv *env, ASTNode *expr, long long *out);
static int ct_eval_block(CtState *st, CtEnv *env, ASTNode *block, long long *ret_val);

static int ct_call_fn(CtState *st, CtEnv *caller_env, ASTNode *call, long long *out) {
    ASTNode *fn = ct_find_fn(call->call_name);
    if (!fn || fn->type != AST_FUNC_DEF || !fn->is_comptime) {
        char msg[256];
        snprintf(msg, sizeof(msg), "cannot call non-comptime function '%s' in comptime context",
                 call->call_name ? call->call_name : "");
        irgen_error_at(call, msg);
        st->failed = 1;
        return 0;
    }
    if (fn->is_unsafe) {
        irgen_error_at(call, "unsafe is not allowed in comptime context");
        st->failed = 1;
        return 0;
    }
    if (call->arg_count != fn->param_count) {
        irgen_error_at(call, "argument count mismatch in comptime function call");
        st->failed = 1;
        return 0;
    }
    if (st->depth >= CT_MAX_DEPTH) {
        irgen_error_at(call, "comptime recursion limit exceeded");
        st->failed = 1;
        return 0;
    }
    int saved_count = caller_env->count;
    int saved_base = caller_env->base;
    int new_base = saved_count;
    for (int i = 0; i < fn->param_count; i++) {
        long long av = 0;
        caller_env->base = saved_base;
        if (!ct_eval_expr(st, caller_env, call->args[i], &av)) {
            caller_env->count = saved_count;
            caller_env->base = saved_base;
            return 0;
        }
        const char *pn = fn->params[i] ? fn->params[i]->value : "";
        if (!ct_env_def(st, caller_env, call, pn, av)) {
            caller_env->count = saved_count;
            caller_env->base = saved_base;
            return 0;
        }
    }
    caller_env->base = new_base;
    st->depth++;
    long long rv = 0;
    int flow = ct_eval_block(st, caller_env, fn->func_body, &rv);
    st->depth--;
    caller_env->count = saved_count;
    caller_env->base = saved_base;
    if (flow == CT_FLOW_ERR || st->failed)
        return 0;
    *out = rv;
    return 1;
}

static int ct_eval_expr(CtState *st, CtEnv *env, ASTNode *expr, long long *out) {
    if (!expr || st->failed)
        return 0;
    if (!ct_step(st, expr))
        return 0;
    switch (expr->type) {
    case AST_NUMBER:
        *out = parse_int_literal(expr->value);
        return 1;
    case AST_RUNE:
        *out = (long long)(unsigned int)strtoul(expr->value ? expr->value : "0", NULL, 10);
        return 1;
    case AST_IDENT:
        if (ct_env_get(env, expr->value, out))
            return 1;
        irgen_error_at(expr, "unknown or non-constant identifier in comptime expression");
        st->failed = 1;
        return 0;
    case AST_SIZEOF:
        *out = (long long)type_size_named(expr->var_type, type_aggregate_name(expr->var_type));
        return 1;
    case AST_ALIGNOF:
        *out = type_align_named(expr->var_type, type_aggregate_name(expr->var_type));
        return 1;
    case AST_OFFSETOF:
        *out = eval_offset_of(expr);
        return !g_irgen_error;
    case AST_COMPTIME_BLOCK: {
        int saved_count = env->count;
        int saved_base = env->base;
        env->base = saved_count;
        long long rv = 0;
        int flow = ct_eval_block(st, env, expr->expr, &rv);
        env->count = saved_count;
        env->base = saved_base;
        if (flow == CT_FLOW_ERR || st->failed)
            return 0;
        *out = rv;
        return 1;
    }
    case AST_FUNC_CALL:
        return ct_call_fn(st, env, expr, out);
    case AST_ARRAY_ACCESS: {
        int aoff = -1, alen = 0;
        if (!ct_env_get_arr(env, expr->array_access_name, &aoff, &alen)) {
            irgen_error_at(expr, "unknown or non-array identifier in comptime expression");
            st->failed = 1;
            return 0;
        }
        long long idx = 0;
        if (!ct_eval_expr(st, env, expr->array_access_index, &idx))
            return 0;
        if (idx < 0 || idx >= alen) {
            irgen_error_at(expr, "comptime array index out of bounds");
            st->failed = 1;
            return 0;
        }
        *out = env->arr_buf[aoff + (int)idx];
        return 1;
    }
    case AST_UNARY: {
        long long v = 0;
        if (strcmp(expr->unary_op, "dereference") == 0 || strcmp(expr->unary_op, "address") == 0 ||
            strcmp(expr->unary_op, "borrow") == 0 || strcmp(expr->unary_op, "borrow_mut") == 0) {
            irgen_error_at(expr, "pointer operation is not allowed in comptime context");
            st->failed = 1;
            return 0;
        }
        if (!ct_eval_expr(st, env, expr->unary_expr, &v))
            return 0;
        if (strcmp(expr->unary_op, "-") == 0) {
            *out = -v;
            return 1;
        }
        if (strcmp(expr->unary_op, "+") == 0) {
            *out = v;
            return 1;
        }
        if (strcmp(expr->unary_op, "~") == 0) {
            *out = ~v;
            return 1;
        }
        if (strcmp(expr->unary_op, "!") == 0) {
            *out = !v;
            return 1;
        }
        irgen_error_at(expr, "unsupported unary operator in comptime context");
        st->failed = 1;
        return 0;
    }
    case AST_BINARY: {
        const char *op = expr->binary_op;
        long long l = 0, r = 0;
        if (strcmp(op, "&&") == 0) {
            if (!ct_eval_expr(st, env, expr->left, &l))
                return 0;
            if (!l) {
                *out = 0;
                return 1;
            }
            if (!ct_eval_expr(st, env, expr->right, &r))
                return 0;
            *out = (r != 0);
            return 1;
        }
        if (strcmp(op, "||") == 0) {
            if (!ct_eval_expr(st, env, expr->left, &l))
                return 0;
            if (l) {
                *out = 1;
                return 1;
            }
            if (!ct_eval_expr(st, env, expr->right, &r))
                return 0;
            *out = (r != 0);
            return 1;
        }
        if (!ct_eval_expr(st, env, expr->left, &l) || !ct_eval_expr(st, env, expr->right, &r))
            return 0;
        if (strcmp(op, "+") == 0) {
            *out = (long long)((unsigned long long)l + (unsigned long long)r);
            return 1;
        }
        if (strcmp(op, "-") == 0) {
            *out = (long long)((unsigned long long)l - (unsigned long long)r);
            return 1;
        }
        if (strcmp(op, "*") == 0) {
            *out = (long long)((unsigned long long)l * (unsigned long long)r);
            return 1;
        }
        if (strcmp(op, "/") == 0) {
            if (r == 0) {
                irgen_error_at(expr, "division by zero in compile-time constant expression");
                st->failed = 1;
                return 0;
            }
            *out = l / r;
            return 1;
        }
        if (strcmp(op, "%") == 0) {
            if (r == 0) {
                irgen_error_at(expr, "remainder by zero in compile-time constant expression");
                st->failed = 1;
                return 0;
            }
            *out = l % r;
            return 1;
        }
        if (strcmp(op, "==") == 0) {
            *out = (l == r);
            return 1;
        }
        if (strcmp(op, "!=") == 0) {
            *out = (l != r);
            return 1;
        }
        if (strcmp(op, "<") == 0) {
            *out = (l < r);
            return 1;
        }
        if (strcmp(op, "<=") == 0) {
            *out = (l <= r);
            return 1;
        }
        if (strcmp(op, ">") == 0) {
            *out = (l > r);
            return 1;
        }
        if (strcmp(op, ">=") == 0) {
            *out = (l >= r);
            return 1;
        }
        if (strcmp(op, "&") == 0) {
            *out = l & r;
            return 1;
        }
        if (strcmp(op, "|") == 0) {
            *out = l | r;
            return 1;
        }
        if (strcmp(op, "^") == 0) {
            *out = l ^ r;
            return 1;
        }
        if (strcmp(op, "<<") == 0) {
            if (r < 0 || r >= 64) {
                irgen_error_at(expr,
                               "shift count out of range in compile-time constant expression");
                st->failed = 1;
                return 0;
            }
            *out = (long long)((unsigned long long)l << (unsigned long long)r);
            return 1;
        }
        if (strcmp(op, ">>") == 0) {
            if (r < 0 || r >= 64) {
                irgen_error_at(expr,
                               "shift count out of range in compile-time constant expression");
                st->failed = 1;
                return 0;
            }
            *out = l >> r;
            return 1;
        }
        irgen_error_at(expr, "unsupported binary operator in comptime context");
        st->failed = 1;
        return 0;
    }
    default:
        irgen_error_at(expr, "unsupported expression in comptime context");
        st->failed = 1;
        return 0;
    }
}

static int ct_eval_stmt(CtState *st, CtEnv *env, ASTNode *stmt, long long *ret_val) {
    if (!stmt || st->failed)
        return CT_FLOW_ERR;
    if (!ct_step(st, stmt))
        return CT_FLOW_ERR;
    switch (stmt->type) {
    case AST_BLOCK:
        if (stmt->is_unsafe) {
            irgen_error_at(stmt, "unsafe is not allowed in comptime context");
            st->failed = 1;
            return CT_FLOW_ERR;
        }
        return ct_eval_block(st, env, stmt, ret_val);
    case AST_VAR_DECL: {
        long long v = 0;
        if (stmt->var_init && !ct_eval_expr(st, env, stmt->var_init, &v))
            return CT_FLOW_ERR;
        if (!ct_env_def(st, env, stmt, stmt->var_name, v))
            return CT_FLOW_ERR;
        return CT_FLOW_NONE;
    }
    case AST_ARRAY_DECL: {
        if (stmt->array_init) {
            irgen_error_at(stmt, "local array initializer is not supported in comptime context");
            st->failed = 1;
            return CT_FLOW_ERR;
        }
        if (!ct_env_def_arr(st, env, stmt, stmt->array_name, stmt->array_size))
            return CT_FLOW_ERR;
        return CT_FLOW_NONE;
    }
    case AST_ARRAY_ASSIGN: {
        int aoff = -1, alen = 0;
        if (!ct_env_get_arr(env, stmt->array_assign_name, &aoff, &alen)) {
            irgen_error_at(stmt, "unknown or non-array variable in comptime assignment");
            st->failed = 1;
            return CT_FLOW_ERR;
        }
        long long idx = 0, v = 0;
        if (!ct_eval_expr(st, env, stmt->array_index, &idx))
            return CT_FLOW_ERR;
        if (idx < 0 || idx >= alen) {
            irgen_error_at(stmt, "comptime array index out of bounds");
            st->failed = 1;
            return CT_FLOW_ERR;
        }
        if (!ct_eval_expr(st, env, stmt->array_assign_expr, &v))
            return CT_FLOW_ERR;
        env->arr_buf[aoff + (int)idx] = v;
        return CT_FLOW_NONE;
    }
    case AST_ASSIGN: {
        long long v = 0;
        if (!ct_eval_expr(st, env, stmt->assign_expr, &v))
            return CT_FLOW_ERR;
        if (!ct_env_set(env, stmt->assign_name, v)) {
            irgen_error_at(stmt, "unknown variable in comptime assignment");
            st->failed = 1;
            return CT_FLOW_ERR;
        }
        return CT_FLOW_NONE;
    }
    case AST_IF: {
        long long cond = 0;
        if (!ct_eval_expr(st, env, stmt->if_cond, &cond))
            return CT_FLOW_ERR;
        if (cond)
            return ct_eval_stmt(st, env, stmt->if_body, ret_val);
        if (stmt->else_body)
            return ct_eval_stmt(st, env, stmt->else_body, ret_val);
        return CT_FLOW_NONE;
    }
    case AST_WHILE: {
        for (;;) {
            long long cond = 0;
            if (!ct_eval_expr(st, env, stmt->while_cond, &cond))
                return CT_FLOW_ERR;
            if (!cond)
                break;
            int flow = ct_eval_stmt(st, env, stmt->while_body, ret_val);
            if (flow == CT_FLOW_RETURN || flow == CT_FLOW_ERR)
                return flow;
            if (flow == CT_FLOW_BREAK)
                break;
        }
        return CT_FLOW_NONE;
    }
    case AST_RETURN: {
        if (stmt->expr && stmt->expr->type == AST_IDENT) {
            int aoff = -1, alen = 0;
            if (ct_env_get_arr(env, stmt->expr->value, &aoff, &alen)) {
                st->ret_is_arr = 1;
                st->ret_arr_off = aoff;
                st->ret_arr_len = alen;
                return CT_FLOW_RETURN;
            }
        }
        long long v = 0;
        if (stmt->expr && !ct_eval_expr(st, env, stmt->expr, &v))
            return CT_FLOW_ERR;
        *ret_val = v;
        return CT_FLOW_RETURN;
    }
    case AST_BREAK:
        return CT_FLOW_BREAK;
    case AST_CONTINUE:
        return CT_FLOW_CONTINUE;
    case AST_EXPR_STMT: {
        long long tmp = 0;
        if (stmt->expr && !ct_eval_expr(st, env, stmt->expr, &tmp))
            return CT_FLOW_ERR;
        return CT_FLOW_NONE;
    }
    case AST_ASM:
        irgen_error_at(stmt, "inline asm is not allowed in comptime context");
        st->failed = 1;
        return CT_FLOW_ERR;
    default:
        irgen_error_at(stmt, "unsupported statement in comptime context");
        st->failed = 1;
        return CT_FLOW_ERR;
    }
}

static int ct_eval_block(CtState *st, CtEnv *env, ASTNode *block, long long *ret_val) {
    if (!block)
        return CT_FLOW_NONE;
    if (block->is_unsafe) {
        irgen_error_at(block, "unsafe is not allowed in comptime context");
        st->failed = 1;
        return CT_FLOW_ERR;
    }
    int saved = env->count;
    for (int i = 0; i < block->stmt_count; i++) {
        int flow = ct_eval_stmt(st, env, block->stmts[i], ret_val);
        if (flow != CT_FLOW_NONE) {
            env->count = saved;
            return flow;
        }
    }
    env->count = saved;
    return CT_FLOW_NONE;
}

static int ct_eval_root(ASTNode *expr, long long *out) {
    CtState st;
    memset(&st, 0, sizeof(st));
    CtEnv *env = (CtEnv *)calloc(1, sizeof(CtEnv));
    if (!env)
        return 0;
    int ok = ct_eval_expr(&st, env, expr, out) && !st.failed;
    free(env);
    return ok;
}

static int ct_eval_array_root(ASTNode *expr, long long **out_vals, int *out_len) {
    *out_vals = NULL;
    *out_len = 0;
    if (!expr || expr->type != AST_COMPTIME_BLOCK) {
        irgen_error_at(expr, "global array initializer must be a comptime block");
        return 0;
    }
    CtState st;
    memset(&st, 0, sizeof(st));
    CtEnv *env = (CtEnv *)calloc(1, sizeof(CtEnv));
    if (!env)
        return 0;
    long long dummy = 0;
    int flow = ct_eval_block(&st, env, expr->expr, &dummy);
    if (flow == CT_FLOW_ERR || st.failed) {
        free(env);
        return 0;
    }
    if (!st.ret_is_arr || st.ret_arr_len <= 0) {
        irgen_error_at(expr, "comptime block for array initializer must return an array");
        free(env);
        return 0;
    }
    long long *copy = (long long *)malloc(sizeof(long long) * (size_t)st.ret_arr_len);
    if (!copy) {
        free(env);
        return 0;
    }
    memcpy(copy, env->arr_buf + st.ret_arr_off, sizeof(long long) * (size_t)st.ret_arr_len);
    *out_vals = copy;
    *out_len = st.ret_arr_len;
    free(env);
    return 1;
}

static int eval_const_int(ASTNode *expr, long long *out) {
    if (!expr)
        return 0;
    switch (expr->type) {
    case AST_NUMBER:
        *out = parse_int_literal(expr->value);
        return 1;
    case AST_SIZEOF:
        *out = (long long)type_size_named(expr->var_type, type_aggregate_name(expr->var_type));
        return 1;
    case AST_ALIGNOF:
        *out = type_align_named(expr->var_type, type_aggregate_name(expr->var_type));
        return 1;
    case AST_OFFSETOF:
        *out = eval_offset_of(expr);
        return !g_irgen_error;
    case AST_COMPTIME_BLOCK:
    case AST_FUNC_CALL:
        return ct_eval_root(expr, out);
    case AST_UNARY: {
        long long v = 0;
        if (!eval_const_int(expr->unary_expr, &v))
            return 0;
        if (strcmp(expr->unary_op, "-") == 0) {
            *out = -v;
            return 1;
        }
        if (strcmp(expr->unary_op, "+") == 0) {
            *out = v;
            return 1;
        }
        if (strcmp(expr->unary_op, "~") == 0) {
            *out = ~v;
            return 1;
        }
        if (strcmp(expr->unary_op, "!") == 0) {
            *out = !v;
            return 1;
        }
        return 0;
    }
    case AST_BINARY: {
        long long l = 0, r = 0;
        if (!eval_const_int(expr->left, &l) || !eval_const_int(expr->right, &r))
            return 0;
        const char *op = expr->binary_op;
        if (strcmp(op, "+") == 0) {
            *out = l + r;
            return 1;
        }
        if (strcmp(op, "-") == 0) {
            *out = l - r;
            return 1;
        }
        if (strcmp(op, "*") == 0) {
            *out = l * r;
            return 1;
        }
        if (strcmp(op, "/") == 0) {
            if (r == 0) {
                irgen_error_at(expr, "division by zero in compile-time constant expression");
                return 0;
            }
            *out = l / r;
            return 1;
        }
        if (strcmp(op, "%") == 0) {
            if (r == 0) {
                irgen_error_at(expr, "remainder by zero in compile-time constant expression");
                return 0;
            }
            *out = l % r;
            return 1;
        }
        if (strcmp(op, "==") == 0) {
            *out = (l == r);
            return 1;
        }
        if (strcmp(op, "!=") == 0) {
            *out = (l != r);
            return 1;
        }
        if (strcmp(op, "<") == 0) {
            *out = (l < r);
            return 1;
        }
        if (strcmp(op, "<=") == 0) {
            *out = (l <= r);
            return 1;
        }
        if (strcmp(op, ">") == 0) {
            *out = (l > r);
            return 1;
        }
        if (strcmp(op, ">=") == 0) {
            *out = (l >= r);
            return 1;
        }
        if (strcmp(op, "&&") == 0) {
            *out = (l && r);
            return 1;
        }
        if (strcmp(op, "||") == 0) {
            *out = (l || r);
            return 1;
        }
        if (strcmp(op, "&") == 0) {
            *out = (l & r);
            return 1;
        }
        if (strcmp(op, "|") == 0) {
            *out = (l | r);
            return 1;
        }
        if (strcmp(op, "^") == 0) {
            *out = (l ^ r);
            return 1;
        }
        if (strcmp(op, "<<") == 0) {
            if (r < 0 || r >= 64) {
                irgen_error_at(expr,
                               "shift count out of range in compile-time constant expression");
                return 0;
            }
            *out = (long long)((unsigned long long)l << (unsigned long long)r);
            return 1;
        }
        if (strcmp(op, ">>") == 0) {
            if (r < 0 || r >= 64) {
                irgen_error_at(expr,
                               "shift count out of range in compile-time constant expression");
                return 0;
            }
            *out = l >> r;
            return 1;
        }
        return 0;
    }
    default:
        return 0;
    }
}

static void check_static_assert(ASTNode *node) {
    long long val = 0;
    if (!eval_const_int(node->expr, &val)) {
        if (!g_irgen_error)
            irgen_error_at(node, "static_assert condition must be a compile-time constant");
        return;
    }
    if (val == 0) {
        if (node->value && node->value[0]) {
            char msg_buf[512];
            snprintf(msg_buf, sizeof(msg_buf), "static assertion failed: %s", node->value);
            irgen_error_at(node, msg_buf);
        } else {
            irgen_error_at(node, "static assertion failed");
        }
    }
}

static IrOperand lower_expr_expected(GenCtx *cx, ASTNode *node, VarType expected) {
    if (!node)
        return ir_imm(0, TYPE_I32);
    VarType exp_t = type_strip_const(expected);
    if (is_contextual_int_type(exp_t) && ast_is_contextual_int_lit(node, NULL, NULL, NULL)) {
        if (cx->ssa_on)
            cx->ssa_last = ssa_invalid();
        int_lit_fits_type(node, exp_t, 1);
        long long bits = 0;
        if (eval_contextual_int_lit_bits(node, exp_t, &bits)) {
            if (cx->ssa_on && ssa_scalar_ok(exp_t))
                cx->ssa_last =
                    ssa_value_imm(g_ssa_prog, exp_t, bits, node->value ? node->value : "0");
            return ir_imm(bits, exp_t);
        }
    }
    return lower_expr(cx, node);
}

static IrOperand lower_expr(GenCtx *cx, ASTNode *node) {
    if (!node)
        return ir_imm(0, TYPE_I32);
    if (cx->ssa_on)
        cx->ssa_last = ssa_invalid();

    switch (node->type) {
    case AST_NUMBER: {
        VarType t = expr_type_cx(cx, node);
        if (is_128bit_type(t)) {
            unsigned long long lo = 0, hi = 0;
            int uns = 0;
            parse_int128_literal(node->value, &lo, &hi, &uns);
            return ir_imm128(lo, hi, t);
        }
        long long iv = parse_int_literal(node->value);
        if (cx->ssa_on && ssa_scalar_ok(t))
            cx->ssa_last = ssa_value_imm(g_ssa_prog, t, iv, node->value);
        return ir_imm(iv, t);
    }
    case AST_ENUM_VARIANT: {
        EnumDef *def = resolve_payload_enum_variant(cx, node, NULL);
        int tag = def ? enum_registry_variant_value(def->name, node->value)
                      : enum_registry_variant_value(node->enum_name, node->value);
        if (cx->ssa_on && ssa_scalar_ok(TYPE_ENUM))
            cx->ssa_last = ssa_value_imm(g_ssa_prog, TYPE_ENUM, tag, node->value);
        return ir_imm(tag, TYPE_ENUM);
    }
    case AST_NULL:
        if (cx->ssa_on)
            cx->ssa_last = ssa_value_imm(g_ssa_prog, type_make_pointer(TYPE_VOID), 0, "null");
        return ir_null();
    case AST_STRING: {
        int idx = ir_add_string_len(P, node->value, node->value_len);
        if (cx->ssa_on && ssa_scalar_ok(TYPE_STRING))
            cx->ssa_last = ssa_value_str(g_ssa_prog, idx, node->value);
        IrOperand op = ir_none();
        op.kind = IRV_STR;
        op.type = TYPE_STRING;
        op.lit_index = idx;
        return op;
    }
    case AST_BUILD_CONST: {
        const char *bc_val = irgen_build_const_lookup(node->value, node->value_len);
        if (!bc_val) {
            char bc_msg[600];
            int bc_klen = node->value_len > 500 ? 500 : node->value_len;
            snprintf(bc_msg, sizeof(bc_msg), "unknown build_const key '%.*s'", bc_klen,
                     node->value ? node->value : "");
            irgen_error_at(node, bc_msg);
            return ir_imm(0, TYPE_I32);
        }
        int bc_len = (int)strlen(bc_val);
        int idx = ir_add_string_len(P, bc_val, bc_len);
        if (cx->ssa_on && ssa_scalar_ok(TYPE_STRING))
            cx->ssa_last = ssa_value_str(g_ssa_prog, idx, bc_val);
        IrOperand op = ir_none();
        op.kind = IRV_STR;
        op.type = TYPE_STRING;
        op.lit_index = idx;
        return op;
    }
    case AST_CSTRING: {
        int idx = ir_add_string(P, node->value);
        if (cx->ssa_on && ssa_scalar_ok(TYPE_CSTR))
            cx->ssa_last = ssa_value_cstr(g_ssa_prog, idx, node->value);
        else if (cx->ssa_func)
            cx->ssa_func->incomplete = 1;
        IrOperand op = ir_none();
        op.kind = IRV_CSTR;
        op.type = TYPE_CSTR;
        op.lit_index = idx;
        return op;
    }
    case AST_RUNE: {
        unsigned long cp = node->value ? strtoul(node->value, NULL, 10) : 0ul;
        if (cx->ssa_on && ssa_scalar_ok(TYPE_RUNE))
            cx->ssa_last = ssa_value_imm(g_ssa_prog, TYPE_RUNE, (long long)cp, node->value);
        return ir_imm((long long)cp, TYPE_RUNE);
    }
    case AST_UNIT:
        return ir_imm(0, TYPE_UNIT);
    case AST_TUPLE_LIT:
    case AST_RANGE:
        return lower_struct_base(cx, node);
    case AST_FLOAT: {
        VarType ft = expr_type_cx(cx, node);
        int idx = ir_add_float(P, node->value, ft == TYPE_F64);
        if (cx->ssa_on && ssa_scalar_ok(ft))
            cx->ssa_last = ssa_value_float(g_ssa_prog, ft, idx, node->value);
        IrOperand op = ir_none();
        op.kind = IRV_FLOAT;
        op.type = ft;
        op.lit_index = idx;
        return op;
    }
    case AST_IDENT:
        return lower_ident(cx, node);
    case AST_MATCH:
        return lower_match_expr(cx, node);
    case AST_QUESTION:
        return lower_question_expr(cx, node);
    case AST_CAST:
        return lower_cast(cx, node);
    case AST_SIZEOF: {
        validate_dynamic_trait_type(node->var_type, node);
        long long sz =
            (long long)type_size_named(node->var_type, type_aggregate_name(node->var_type));
        if (cx->ssa_on)
            cx->ssa_last = ssa_value_imm(g_ssa_prog, TYPE_USIZE, sz, NULL);
        return ir_imm(sz, TYPE_USIZE);
    }
    case AST_ALIGNOF: {
        validate_dynamic_trait_type(node->var_type, node);
        long long al = type_align_named(node->var_type, type_aggregate_name(node->var_type));
        if (cx->ssa_on)
            cx->ssa_last = ssa_value_imm(g_ssa_prog, TYPE_USIZE, al, NULL);
        return ir_imm(al, TYPE_USIZE);
    }
    case AST_OFFSETOF: {
        long long off = eval_offset_of(node);
        if (cx->ssa_on)
            cx->ssa_last = ssa_value_imm(g_ssa_prog, TYPE_USIZE, off, NULL);
        return ir_imm(off, TYPE_USIZE);
    }
    case AST_COMPTIME_BLOCK: {
        long long val = 0;
        ct_eval_root(node, &val);
        if (cx->ssa_on)
            cx->ssa_last = ssa_value_imm(g_ssa_prog, TYPE_I64, val, NULL);
        return ir_imm(val, TYPE_I64);
    }
    case AST_BINARY:
        return lower_binary(cx, node);
    case AST_UNARY:
        return lower_unary(cx, node);
    case AST_FIELD_ACCESS:
        return lower_field_access(cx, node);
    case AST_ARRAY_ACCESS:
        return lower_array_access(cx, node);
    case AST_FUNC_CALL:
        return lower_call_expr(cx, node);
    case AST_METHOD_CALL:
        return lower_method_call_expr(cx, node);
    default:
        return ir_imm(0, TYPE_I32);
    }
}

/* ---- 语句降级 ---- */

static IrOperand convert_to(GenCtx *cx, IrOperand value, VarType from, VarType to) {
    (void)from;
    if (is_float_type(to))
        return emit_conv(cx, value, to, IRC_TO_FLOAT);
    return emit_conv(cx, value, to, IRC_ASSIGN);
}

/* ---- ADR-0038：match 表达式降级（纯链式判别位比较，不引入新 IR） ---- */

static void emit_defer_slice(GenCtx *cx, int min_idx, int include_err);

/* 识别 ADR-0039 S3 Result 形状：带负载枚举且变体集恰为 {Ok, Err}（顺序无关），各恰好 1 个负载。 */
static int enum_is_result_shape(const EnumDef *def, int *ok_idx_out, int *err_idx_out) {
    if (!def || def->variant_count != 2 || !def->variant_payload_counts ||
        !def->variant_payload_types)
        return 0;
    int ok_idx = enum_variant_index(def, "Ok");
    int err_idx = enum_variant_index(def, "Err");
    if (ok_idx < 0 || err_idx < 0 || ok_idx == err_idx)
        return 0;
    if (def->variant_payload_counts[ok_idx] != 1 || def->variant_payload_counts[err_idx] != 1)
        return 0;
    if (ok_idx_out)
        *ok_idx_out = ok_idx;
    if (err_idx_out)
        *err_idx_out = err_idx;
    return 1;
}

static int enum_payload_offset_for(const EnumDef *def, int vidx) {
    VarType pt = def->variant_payload_types[vidx][0];
    int sz = 0, al = 1;
    enum_payload_layout(pt, &sz, &al);
    return (def->payload_offset + al - 1) & ~(al - 1);
}

static EnumDef *question_scrutinee_enum(GenCtx *cx, ASTNode *scrut) {
    if (!scrut)
        return NULL;
    if (scrut->type == AST_IDENT)
        return match_scrutinee_enum(cx, scrut);
    if (!type_is_enum(expr_type_cx(cx, scrut)))
        return NULL;
    const char *sname = expr_struct_name_cx(cx, scrut);
    if (!sname || !sname[0])
        return NULL;
    return enum_registry_lookup(sname);
}

static VarType question_expr_type_cx(GenCtx *cx, ASTNode *node) {
    if (!node || !node->expr)
        return TYPE_I32;
    EnumDef *def = question_scrutinee_enum(cx, node->expr);
    int ok_idx = -1, err_idx = -1;
    if (!enum_is_result_shape(def, &ok_idx, &err_idx))
        return TYPE_I32;
    return def->variant_payload_types[ok_idx][0];
}

static IrOperand lower_question_expr(GenCtx *cx, ASTNode *node) {
    if (cx->defer_active_depth > 0) {
        if (cx->defer_active_is_err[cx->defer_active_depth - 1])
            irgen_error_at(node, "'?' is not allowed inside an errdefer block");
        else
            irgen_error_at(node, "'?' is not allowed inside a defer block");
        return ir_imm(0, TYPE_I32);
    }

    EnumDef *src_def = question_scrutinee_enum(cx, node->expr);
    int src_ok = -1, src_err = -1;
    if (!enum_is_result_shape(src_def, &src_ok, &src_err)) {
        irgen_error_at(node, "'?' operator requires a Result type");
        return ir_imm(0, TYPE_I32);
    }

    EnumDef *fn_def = payload_enum_lookup(cx->ret_type, cx->ret_struct);
    int fn_ok = -1, fn_err = -1;
    if (!enum_is_result_shape(fn_def, &fn_ok, &fn_err)) {
        irgen_error_at(node, "'?' can only be used in a function returning a Result");
        return ir_imm(0, TYPE_I32);
    }

    VarType t_ok = src_def->variant_payload_types[src_ok][0];
    VarType t_err = src_def->variant_payload_types[src_err][0];
    VarType fn_t_err = fn_def->variant_payload_types[fn_err][0];
    const char *t_err_name = match_payload_struct_name(src_def, src_err, 0);
    const char *fn_t_err_name = match_payload_struct_name(fn_def, fn_err, 0);
    const char *t_ok_name = match_payload_struct_name(src_def, src_ok, 0);
    if (!match_type_supported(t_ok) || !match_type_supported(t_err)) {
        irgen_error_at(node, "'?' on aggregate payload is not supported");
        return ir_imm(0, TYPE_I32);
    }
    int err_same;
    if (match_type_is_aggregate(t_err) || match_type_is_aggregate(fn_t_err)) {
        err_same = type_strip_const(t_err) == type_strip_const(fn_t_err) &&
                   agg_names_equal(t_err, t_err_name, fn_t_err_name);
    } else {
        err_same = (t_err == fn_t_err);
    }
    if (!err_same) {
        char b1[96], b2[96], msg[256];
        match_type_display_into(t_err, t_err_name, b1, sizeof(b1));
        match_type_display_into(fn_t_err, fn_t_err_name, b2, sizeof(b2));
        snprintf(msg, sizeof(msg), "'?' cannot propagate error '%s' into function returning '%s'",
                 b1, b2);
        irgen_error_at(node, msg);
        return ir_imm(0, t_ok);
    }

    node->var_type = t_ok;
    if (match_type_is_aggregate(t_ok))
        node->agg_struct_name = t_ok_name;

    /* 1. 求值 scrutinee 并复制到隐藏命名临时槽（保证地址稳定且不参与临时复用） */
    IrOperand src_addr;
    if (node->expr->type == AST_ENUM_VARIANT)
        src_addr = emit_enum_variant_construct(cx, node->expr, src_def);
    else
        src_addr = lower_struct_base(cx, node->expr);
    SsaValue ssa_src_addr = cx->ssa_on ? cx->ssa_last : ssa_invalid();

    char tname[64];
    hidden_name(cx, "qres", tname, sizeof(tname));
    VarType src_type = type_make_enum(src_def->name);
    gen_add_local_ex(cx, tname, src_type, src_def->name, 0, 0, 0, 0, 1);
    IrOperand tplace = ir_local_op(tname, src_type, 0, 0, 0);
    IrOperand base = emit_lea(cx, tplace, type_make_pointer(src_type), src_def->name);
    ssa_emit_lea(cx, tplace, type_make_pointer(src_type));
    SsaValue ssa_base = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrInstr *cp = ir_emit(cx->fn, IR_STRUCT_COPY);
    cp->a = src_addr;
    cp->b = base;
    cp->imm = src_def->total_size;
    cp->type = TYPE_ENUM;
    int do_ssa = 0;
    SsaFunc *sf = cx->ssa_func;
    if (cx->ssa_on && sf && cx->ssa_cur && ssa_value_valid(ssa_src_addr) &&
        ssa_value_valid(ssa_base)) {
        ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", TYPE_ENUM, ssa_invalid(), 0,
                            ssa_src_addr, ssa_base, 1, src_def->total_size, 0);
        do_ssa = 1;
    } else if (cx->ssa_on && cx->ssa_func) {
        cx->ssa_func->incomplete = 1;
    }

    /* 2. 读取偏移 0 的判别位，与 Err 变体实际判别值比较 */
    IrOperand tag = ir_new_temp(cx->fn, TYPE_I32);
    IrInstr *ldtag = ir_emit(cx->fn, IR_LOAD_IND);
    ldtag->dst = tag;
    ldtag->a = base;
    ldtag->type = TYPE_I32;

    IrOperand cmp = ir_new_temp(cx->fn, TYPE_I32);
    IrInstr *bin = ir_emit(cx->fn, IR_BINOP);
    bin->dst = cmp;
    bin->a = tag;
    bin->b = ir_imm(src_def->variant_values[src_err], TYPE_I32);
    bin->text = "==";
    bin->type = TYPE_I32;

    int ok_label = ir_new_label(cx->fn);
    IrInstr *jz = ir_emit(cx->fn, IR_JZ);
    jz->a = cmp;
    jz->label = ok_label;

    int err_idx = -1;
    int ok_idx = -1;
    if (do_ssa) {
        SsaValue ssa_tag = ssa_value_new(g_ssa_prog, TYPE_I32, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", TYPE_I32, ssa_tag, 1, ssa_base,
                            ssa_invalid(), 0, 0, 0);
        SsaValue ssa_err_imm =
            ssa_value_imm(g_ssa_prog, TYPE_I32, src_def->variant_values[src_err], NULL);
        SsaValue ssa_cmp = ssa_value_new(g_ssa_prog, TYPE_I32, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_BINOP, "==", TYPE_I32, ssa_cmp, 1, ssa_tag, ssa_err_imm,
                            1, 0, 0);
        int err_id = cx->ssa_next_block_id++;
        int ok_id = cx->ssa_next_block_id++;
        SsaBlock *cur_blk = cx->ssa_cur;
        int cur_idx = (int)(cur_blk - sf->blocks);
        (void)ssa_func_add_block(sf, err_id);
        err_idx = sf->block_count - 1;
        (void)ssa_func_add_block(sf, ok_id);
        ok_idx = sf->block_count - 1;
        ssa_term_branch(&sf->blocks[cur_idx], ssa_cmp, err_id, NULL, 0, ok_id, NULL, 0);
        cx->ssa_cur = &sf->blocks[err_idx];
    }

    /* 3. Err 早退路径：读取 Err 负载 → 写函数 sret 槽 → defer LIFO → IR_RET(IRF_SRET) */
    int src_err_off = enum_payload_offset_for(src_def, src_err);
    IrOperand err_src_ptr = base;
    SsaValue ssa_err_src = ssa_base;
    if (src_err_off > 0) {
        err_src_ptr = ir_new_temp(cx->fn, type_make_pointer(src_type));
        IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
        add->dst = err_src_ptr;
        add->a = base;
        add->imm = src_err_off;
        add->type = err_src_ptr.type;
        if (do_ssa) {
            ssa_err_src = ssa_value_new(g_ssa_prog, err_src_ptr.type, ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", err_src_ptr.type, ssa_err_src,
                                1, ssa_base, ssa_invalid(), 0, src_err_off, 0);
        }
    }
    IrOperand err_val = ir_none();
    SsaValue ssa_err_val = ssa_invalid();
    if (!match_type_is_aggregate(t_err)) {
        err_val = ir_new_temp(cx->fn, t_err);
        IrInstr *lderr = ir_emit(cx->fn, IR_LOAD_IND);
        lderr->dst = err_val;
        lderr->a = err_src_ptr;
        lderr->type = t_err;
        if (do_ssa) {
            ssa_err_val = ssa_value_new(g_ssa_prog, t_err, ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", t_err, ssa_err_val, 1,
                                ssa_err_src, ssa_invalid(), 0, 0, 0);
        }
    }

    char etname[64];
    hidden_name(cx, "qerr", etname, sizeof(etname));
    VarType fn_type = type_make_enum(fn_def->name);
    gen_add_local_ex(cx, etname, fn_type, fn_def->name, 0, 0, 0, 0, 1);
    IrOperand etplace = ir_local_op(etname, fn_type, 0, 0, 0);
    IrOperand etaddr = emit_lea(cx, etplace, type_make_pointer(fn_type), fn_def->name);
    SsaValue ssa_etaddr = ssa_invalid();
    if (do_ssa) {
        ssa_emit_lea(cx, etplace, type_make_pointer(fn_type));
        ssa_etaddr = cx->ssa_last;
    }
    emit_enum_zero_at(cx, etaddr, ssa_etaddr, fn_def);
    IrInstr *sttag = ir_emit(cx->fn, IR_STORE);
    sttag->dst = etplace;
    sttag->a = ir_imm(fn_def->variant_values[fn_err], TYPE_ENUM);
    sttag->type = TYPE_ENUM;
    if (do_ssa && ssa_value_valid(ssa_etaddr)) {
        SsaValue ssa_fn_err_tag =
            ssa_value_imm(g_ssa_prog, TYPE_ENUM, fn_def->variant_values[fn_err], "Err");
        ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", TYPE_ENUM, ssa_invalid(), 0,
                            ssa_etaddr, ssa_fn_err_tag, 1, 0, 0);
    }

    int fn_err_off = enum_payload_offset_for(fn_def, fn_err);
    IrOperand err_dst_ptr = etaddr;
    SsaValue ssa_err_dst = ssa_etaddr;
    if (fn_err_off > 0) {
        err_dst_ptr = ir_new_temp(cx->fn, type_make_pointer(fn_type));
        IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
        add->dst = err_dst_ptr;
        add->a = etaddr;
        add->imm = fn_err_off;
        add->type = err_dst_ptr.type;
        if (do_ssa && ssa_value_valid(ssa_etaddr)) {
            ssa_err_dst = ssa_value_new(g_ssa_prog, err_dst_ptr.type, ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", err_dst_ptr.type, ssa_err_dst,
                                1, ssa_etaddr, ssa_invalid(), 0, fn_err_off, 0);
        }
    }
    if (match_type_is_aggregate(t_err)) {
        /* ADR-0048：Err 聚合负载整块复制到返回枚举的 Err 负载偏移 */
        int err_sz = type_size_named(type_strip_const(t_err), t_err_name);
        IrInstr *ecp = ir_emit(cx->fn, IR_STRUCT_COPY);
        ecp->a = err_src_ptr;
        ecp->b = err_dst_ptr;
        ecp->imm = err_sz;
        ecp->type = type_strip_const(t_err);
        if (do_ssa && ssa_value_valid(ssa_err_src) && ssa_value_valid(ssa_err_dst)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", type_strip_const(t_err),
                                ssa_invalid(), 0, ssa_err_src, ssa_err_dst, 1, err_sz, 0);
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
    } else {
        IrInstr *sterr = ir_emit(cx->fn, IR_STORE_IND);
        sterr->dst = err_dst_ptr;
        sterr->a = err_val;
        sterr->type = t_err;
        if (do_ssa && ssa_value_valid(ssa_err_dst) && ssa_value_valid(ssa_err_val)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", t_err, ssa_invalid(), 0,
                                ssa_err_dst, ssa_err_val, 1, 0, 0);
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
    }

    IrOperand sret_place = ir_local_op("__sret", type_make_pointer(TYPE_VOID), 0, 1, 0);
    IrOperand sret_dst = ir_new_temp(cx->fn, type_make_pointer(TYPE_VOID));
    IrInstr *lds = ir_emit(cx->fn, IR_LOAD);
    lds->dst = sret_dst;
    lds->a = sret_place;
    lds->type = sret_dst.type;
    IrInstr *rcp = ir_emit(cx->fn, IR_STRUCT_COPY);
    rcp->a = etaddr;
    rcp->b = sret_dst;
    rcp->imm = fn_def->total_size;
    rcp->type = TYPE_ENUM;
    if (do_ssa) {
        SsaValue ssa_sret = ssa_env_get(cx, "__sret");
        if (ssa_value_valid(ssa_etaddr) && ssa_value_valid(ssa_sret)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", TYPE_ENUM,
                                ssa_invalid(), 0, ssa_etaddr, ssa_sret, 1, fn_def->total_size, 0);
        } else if (cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
    }

    emit_defer_slice(cx, 0, 1);
    if (do_ssa && cx->ssa_cur && cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE)
        ssa_term_return(cx->ssa_cur, ssa_invalid(), 0);
    IrInstr *ret = ir_emit(cx->fn, IR_RET);
    ret->flags |= IRF_SRET;
    ret->type = TYPE_VOID;

    /* 4. Ok 路径：读取 Ok 负载作为结果值继续 */
    IrInstr *lbl = ir_emit(cx->fn, IR_LABEL);
    lbl->label = ok_label;
    if (do_ssa)
        cx->ssa_cur = &sf->blocks[ok_idx];

    int src_ok_off = enum_payload_offset_for(src_def, src_ok);
    IrOperand ok_src_ptr = base;
    SsaValue ssa_ok_src = ssa_base;
    if (src_ok_off > 0) {
        ok_src_ptr = ir_new_temp(cx->fn, type_make_pointer(src_type));
        IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
        add->dst = ok_src_ptr;
        add->a = base;
        add->imm = src_ok_off;
        add->type = ok_src_ptr.type;
        if (do_ssa) {
            ssa_ok_src = ssa_value_new(g_ssa_prog, ok_src_ptr.type, ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", ok_src_ptr.type, ssa_ok_src, 1,
                                ssa_base, ssa_invalid(), 0, src_ok_off, 0);
        }
    }
    if (t_ok == TYPE_UNIT) {
        if (do_ssa)
            cx->ssa_last = ssa_invalid();
        return ir_imm(0, TYPE_UNIT);
    }
    if (match_type_is_aggregate(t_ok)) {
        if (do_ssa)
            cx->ssa_last = ssa_ok_src;
        return ok_src_ptr;
    }
    IrOperand ok_val = ir_new_temp(cx->fn, t_ok);
    IrInstr *ldok = ir_emit(cx->fn, IR_LOAD_IND);
    ldok->dst = ok_val;
    ldok->a = ok_src_ptr;
    ldok->type = t_ok;
    if (do_ssa) {
        SsaValue ssa_ok_val = ssa_value_new(g_ssa_prog, t_ok, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", t_ok, ssa_ok_val, 1, ssa_ok_src,
                            ssa_invalid(), 0, 0, 0);
        cx->ssa_last = ssa_ok_val;
    }
    return ok_val;
}

/* ADR-0066 S2：递归匹配模式并绑定局部变量（bind_to_match_scope=1 绑定进 match_binds，0
 * 绑定进函数局部） */
static int emit_pattern_match_and_bind(GenCtx *cx, ASTNode *pat, IrOperand addr, VarType pt,
                                       const char *ps, int fail_label, int bind_to_match_scope,
                                       ASTNode *site) {
    if (!pat)
        return 1;
    if (pat->type == AST_UNIT)
        return 1;
    if (pat->type == AST_IDENT) {
        const char *bn = pat->value ? pat->value : "";
        if (strcmp(bn, "_") == 0)
            return 1;
        char hname[64];
        const char *dest_name = bn;
        if (bind_to_match_scope) {
            hidden_name(cx, "mb", hname, sizeof(hname));
            dest_name = hname;
        }
        int is_str = pt == TYPE_STRING || pt == TYPE_STR;
        gen_add_local_ex(cx, dest_name, pt, ps, 0, 0, is_str, 0, 1);
        if (bind_to_match_scope && cx->match_bind_count < 64) {
            MatchBindEntry *e = &cx->match_binds[cx->match_bind_count++];
            memset(e, 0, sizeof(*e));
            snprintf(e->name, sizeof(e->name), "%s", bn);
            snprintf(e->local.name, sizeof(e->local.name), "%s", dest_name);
            e->local.type = pt;
            if (ps)
                snprintf(e->local.struct_name, sizeof(e->local.struct_name), "%s", ps);
        }
        if (pt == TYPE_UNIT)
            return 1;
        IrOperand lplace = ir_local_op(dest_name, pt, 0, 0, is_str);
        if (match_type_is_aggregate(pt)) {
            int sz = type_size_named(type_strip_const(pt), ps);
            IrOperand laddr = emit_lea(cx, lplace, type_make_pointer(pt), ps);
            IrInstr *cp = ir_emit(cx->fn, IR_STRUCT_COPY);
            cp->a = addr;
            cp->b = laddr;
            cp->imm = sz;
            cp->type = type_strip_const(pt);
        } else {
            IrOperand val = ir_new_temp(cx->fn, pt);
            IrInstr *ld = ir_emit(cx->fn, IR_LOAD_IND);
            ld->dst = val;
            ld->a = addr;
            ld->type = pt;
            IrInstr *st = ir_emit(cx->fn, IR_STORE);
            st->dst = lplace;
            st->a = val;
            st->type = pt;
        }
        return 1;
    }
    if (pat->type == AST_NUMBER) {
        if (fail_label < 0)
            return 1;
        long long lit = parse_int_literal(pat->value);
        IrOperand val = ir_new_temp(cx->fn, pt);
        IrInstr *ld = ir_emit(cx->fn, IR_LOAD_IND);
        ld->dst = val;
        ld->a = addr;
        ld->type = pt;
        IrOperand cmp = ir_new_temp(cx->fn, TYPE_I32);
        IrInstr *bin = ir_emit(cx->fn, IR_BINOP);
        bin->dst = cmp;
        bin->a = val;
        bin->b = ir_imm(lit, pt);
        bin->text = "==";
        bin->type = TYPE_I32;
        IrInstr *jz = ir_emit(cx->fn, IR_JZ);
        jz->a = cmp;
        jz->label = fail_label;
        return 1;
    }
    if (pat->type == AST_TUPLE_LIT) {
        if (!type_is_tuple(pt) || !ps) {
            irgen_error_at(site, "tuple destructuring arity mismatch");
            return 0;
        }
        StructDef *sd = struct_registry_lookup(ps);
        if (!sd || sd->field_count != pat->arg_count) {
            irgen_error_at(site, "tuple destructuring arity mismatch");
            return 0;
        }
        for (int i = 0; i < pat->arg_count; i++) {
            char fname[32];
            snprintf(fname, sizeof(fname), "_%d", i);
            int off = struct_registry_field_offset(ps, fname);
            VarType ft = struct_registry_field_type(ps, fname);
            const char *fs = struct_registry_field_struct_name(ps, fname);
            IrOperand faddr = addr;
            if (off > 0) {
                faddr = ir_new_temp(cx->fn, type_make_pointer(ft));
                IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
                add->dst = faddr;
                add->a = addr;
                add->imm = off;
                add->type = faddr.type;
            }
            if (!emit_pattern_match_and_bind(cx, pat->args[i], faddr, ft, fs, fail_label,
                                             bind_to_match_scope, site))
                return 0;
        }
        return 1;
    }
    return 1;
}

static IrOperand lower_tuple_match_expr(GenCtx *cx, ASTNode *node, VarType scrut_t,
                                        const char *scrut_s) {
    int arm_count = node->match_arm_count;
    if (arm_count <= 0) {
        irgen_error_at(node, "match requires at least one arm");
        return ir_imm(0, TYPE_I32);
    }
    StructDef *sd = struct_registry_lookup(scrut_s);
    int exhaustive = 0;
    for (int i = 0; i < arm_count; i++) {
        ASTNode *arm = node->match_arms[i];
        ASTNode *pat = arm->match_pattern;
        if (!pat && arm->value && strcmp(arm->value, "_") == 0) {
            exhaustive = 1;
            continue;
        }
        if (pat && pat->type == AST_TUPLE_LIT && sd && pat->arg_count != sd->field_count) {
            irgen_error_at(arm, "tuple destructuring arity mismatch");
            return ir_imm(0, TYPE_I32);
        }
        if (match_pattern_is_irrefutable(pat))
            exhaustive = 1;
    }
    if (!exhaustive) {
        irgen_error_at(node, "non-exhaustive match on tuple");
        return ir_imm(0, TYPE_I32);
    }
    /* 推断臂结果类型 */
    VarType rtype = TYPE_VOID;
    const char *rstruct = NULL;
    int have_result = 0;
    for (int i = 0; i < arm_count; i++) {
        ASTNode *arm = node->match_arms[i];
        int saved = cx->match_bind_count;
        if (arm->match_pattern)
            match_push_pattern_preview(cx, arm->match_pattern, scrut_t, scrut_s);
        VarType at = expr_type_cx(cx, arm->expr);
        const char *aname = expr_struct_name_cx(cx, arm->expr);
        cx->match_bind_count = saved;
        if (!have_result) {
            rtype = at;
            rstruct = match_type_is_aggregate(at) ? canonical_agg_name(aname) : NULL;
            have_result = 1;
        } else if (type_strip_const(at) == TYPE_NEVER) {
            /* never arm coerces to any existing rtype */
        } else if (type_strip_const(rtype) == TYPE_NEVER) {
            rtype = at;
            rstruct = match_type_is_aggregate(at) ? canonical_agg_name(aname) : NULL;
        } else if (!match_type_is_aggregate(at) && !match_type_is_aggregate(rtype)) {
            int ok = 0;
            rtype = match_unify_pair(rtype, at, &ok);
        }
    }
    int is_agg_result = match_type_is_aggregate(rtype);
    if (is_agg_result)
        node->agg_struct_name = rstruct;
    const char *res_struct = is_agg_result ? rstruct : NULL;

    IrOperand base = lower_struct_base(cx, node->expr);
    char rname[64];
    hidden_name(cx, "mr", rname, sizeof(rname));
    gen_add_local_ex(cx, rname, rtype, res_struct, 0, 0, 0, 0, 1);
    IrOperand rplace = ir_local_op(rname, rtype, 0, 0, 0);
    if (!is_agg_result) {
        IrInstr *init = ir_emit(cx->fn, IR_STORE);
        init->dst = rplace;
        init->a = ir_imm(0, rtype);
        init->type = rtype;
    }

    int end_label = ir_new_label(cx->fn);
    for (int i = 0; i < arm_count; i++) {
        ASTNode *arm = node->match_arms[i];
        int next_label = ir_new_label(cx->fn);
        int saved_mb = cx->match_bind_count;
        int saved_ssa_env = cx->ssa_env_count;
        int is_irref = (!arm->match_pattern && arm->value && strcmp(arm->value, "_") == 0) ||
                       (arm->match_pattern && match_pattern_is_irrefutable(arm->match_pattern));
        if (arm->match_pattern) {
            emit_pattern_match_and_bind(cx, arm->match_pattern, base, scrut_t, scrut_s,
                                        is_irref ? -1 : next_label, 1, arm);
        }
        if (is_agg_result) {
            if (expr_type_cx(cx, arm->expr) == TYPE_NEVER) {
                (void)lower_expr(cx, arm->expr);
            } else {
                int sz = type_size_named(type_strip_const(rtype), res_struct);
                IrOperand src = lower_struct_base(cx, arm->expr);
                IrOperand dst = emit_lea(cx, rplace, type_make_pointer(rtype), res_struct);
                IrInstr *cp = ir_emit(cx->fn, IR_STRUCT_COPY);
                cp->a = src;
                cp->b = dst;
                cp->imm = sz;
                cp->type = type_strip_const(rtype);
            }
        } else {
            VarType at = expr_type_cx(cx, arm->expr);
            IrOperand val = lower_expr(cx, arm->expr);
            if (at != TYPE_NEVER) {
                val = convert_to(cx, val, at, rtype);
                IrInstr *st = ir_emit(cx->fn, IR_STORE);
                st->dst = rplace;
                st->a = val;
                st->type = rtype;
            }
        }
        IrInstr *jp = ir_emit(cx->fn, IR_JMP);
        jp->label = end_label;
        cx->match_bind_count = saved_mb;
        cx->ssa_env_count = saved_ssa_env;
        if (!is_irref) {
            IrInstr *nl = ir_emit(cx->fn, IR_LABEL);
            nl->label = next_label;
        }
    }
    IrInstr *el = ir_emit(cx->fn, IR_LABEL);
    el->label = end_label;
    if (is_agg_result)
        return emit_lea(cx, rplace, type_make_pointer(rtype), res_struct);
    IrOperand res = ir_new_temp(cx->fn, rtype);
    IrInstr *ld = ir_emit(cx->fn, IR_LOAD);
    ld->dst = res;
    ld->a = rplace;
    ld->type = rtype;
    return res;
}

static IrOperand lower_match_expr(GenCtx *cx, ASTNode *node) {
    VarType scrut_t = expr_type_cx(cx, node->expr);
    if (type_is_tuple(scrut_t)) {
        if (cx->ssa_on && cx->ssa_func)
            cx->ssa_func->incomplete = 1;
        const char *scrut_s = expr_struct_name_cx(cx, node->expr);
        return lower_tuple_match_expr(cx, node, scrut_t, scrut_s);
    }
    EnumDef *def = match_scrutinee_enum(cx, node->expr);
    if (!def) {
        irgen_error_at(node, "match requires an enum variable");
        return ir_imm(0, TYPE_I32);
    }
    int arm_count = node->match_arm_count;
    if (arm_count <= 0) {
        irgen_error_at(node, "match requires at least one arm");
        return ir_imm(0, TYPE_I32);
    }

    int *seen =
        (int *)calloc((size_t)(def->variant_count > 0 ? def->variant_count : 1), sizeof(int));
    if (!seen) {
        irgen_error_at(node, "out of memory");
        return ir_imm(0, TYPE_I32);
    }
    int wildcard_seen = 0;
    int bad = 0;
    for (int i = 0; i < arm_count; i++) {
        ASTNode *arm = node->match_arms[i];
        const char *vname = arm->value ? arm->value : "";
        if (strcmp(vname, "_") == 0) {
            if (arm->param_count > 0) {
                irgen_error_at(arm, "wildcard arm cannot have bindings");
                bad = 1;
            }
            if (i != arm_count - 1) {
                irgen_error_at(arm, "wildcard arm must be last in match");
                bad = 1;
            }
            wildcard_seen = 1;
            continue;
        }
        int vidx = enum_variant_index(def, vname);
        if (vidx < 0) {
            char msg[192];
            snprintf(msg, sizeof(msg), "enum '%s' has no variant '%s'", def->name, vname);
            irgen_error_at(arm, msg);
            bad = 1;
            continue;
        }
        if (seen[vidx]) {
            char msg[192];
            snprintf(msg, sizeof(msg), "duplicate match arm for variant '%s::%s'", def->name,
                     vname);
            irgen_error_at(arm, msg);
            bad = 1;
            continue;
        }
        seen[vidx] = 1;
        int pc = def->variant_payload_counts ? def->variant_payload_counts[vidx] : 0;
        if (arm->param_count != pc) {
            char msg[192];
            snprintf(msg, sizeof(msg), "enum variant '%s::%s' expects %d binding(s), got %d",
                     def->name, vname, pc, arm->param_count);
            irgen_error_at(arm, msg);
            bad = 1;
            continue;
        }
        for (int j = 0; j < arm->param_count; j++) {
            ASTNode *bp = arm->params[j];
            if (bp && bp->type == AST_TUPLE_LIT) {
                VarType pt = def->variant_payload_types[vidx][j];
                const char *ps = match_payload_struct_name(def, vidx, j);
                StructDef *sd = ps ? struct_registry_lookup(ps) : NULL;
                if (!type_is_tuple(pt) || !sd || sd->field_count != bp->arg_count) {
                    irgen_error_at(bp, "tuple destructuring arity mismatch");
                    bad = 1;
                }
                continue;
            }
            const char *bn = bp ? bp->value : "";
            if (strcmp(bn, "_") != 0) {
                for (int k = 0; k < j; k++) {
                    const char *prev = arm->params[k] ? arm->params[k]->value : "";
                    if (strcmp(prev, "_") != 0 && strcmp(prev, bn) == 0) {
                        char msg[192];
                        snprintf(msg, sizeof(msg), "duplicate binding '%s' in match arm", bn);
                        irgen_error_at(arm->params[j] ? arm->params[j] : arm, msg);
                        bad = 1;
                        break;
                    }
                }
                VarType pt = def->variant_payload_types[vidx][j];
                if (!match_type_supported(pt)) {
                    irgen_error_at(arm->params[j] ? arm->params[j] : arm,
                                   "match binding of aggregate payload is not supported");
                    bad = 1;
                }
            }
        }
    }
    if (!wildcard_seen) {
        for (int i = 0; i < def->variant_count; i++) {
            if (!seen[i]) {
                char msg[192];
                snprintf(msg, sizeof(msg), "non-exhaustive match: missing variant '%s::%s'",
                         def->name, def->variant_names[i]);
                irgen_error_at(node, msg);
                bad = 1;
                break;
            }
        }
    }
    free(seen);
    if (bad)
        return ir_imm(0, TYPE_I32);

    /* 臂类型检查：预览绑定后推断；整数类按宽度对齐，聚合须同为同名类型/结构体/枚举。 */
    VarType rtype = TYPE_VOID;
    const char *rstruct = NULL;
    int have_result = 0;
    int type_bad = 0;
    for (int i = 0; i < arm_count; i++) {
        ASTNode *arm = node->match_arms[i];
        int vidx =
            (arm->value && strcmp(arm->value, "_") != 0) ? enum_variant_index(def, arm->value) : -1;
        int saved = match_push_preview_bindings(cx, def, vidx, arm);
        VarType at = expr_type_cx(cx, arm->expr);
        const char *aname = expr_struct_name_cx(cx, arm->expr);
        cx->match_bind_count = saved;
        if (!match_type_supported(at)) {
            irgen_error_at(arm->expr, "match arm result type must be scalar");
            type_bad = 1;
            continue;
        }
        if (!match_type_is_aggregate(at))
            aname = NULL;
        else
            aname = canonical_agg_name(aname);
        if (!have_result) {
            rtype = at;
            rstruct = match_type_is_aggregate(at) ? aname : NULL;
            have_result = 1;
        } else if (type_strip_const(at) == TYPE_NEVER) {
            /* ADR-0067: never arm coerces to any rtype */
        } else if (type_strip_const(rtype) == TYPE_NEVER) {
            rtype = at;
            rstruct = match_type_is_aggregate(at) ? aname : NULL;
        } else if (match_type_is_aggregate(at) || match_type_is_aggregate(rtype)) {
            int ok = match_type_is_aggregate(at) && match_type_is_aggregate(rtype) &&
                     type_strip_const(rtype) == type_strip_const(at) &&
                     agg_names_equal(rtype, rstruct, aname);
            if (!ok) {
                char b1[96], b2[96], msg[256];
                match_type_display_into(rtype, rstruct, b1, sizeof(b1));
                match_type_display_into(at, aname, b2, sizeof(b2));
                snprintf(msg, sizeof(msg), "match arm type mismatch: expected '%s', got '%s'", b1,
                         b2);
                irgen_error_at(arm->expr, msg);
                type_bad = 1;
            }
        } else {
            int ok = 0;
            VarType common = match_unify_pair(rtype, at, &ok);
            if (!ok) {
                char b1[96], b2[96], msg[256];
                match_type_display_into(rtype, NULL, b1, sizeof(b1));
                match_type_display_into(at, NULL, b2, sizeof(b2));
                snprintf(msg, sizeof(msg), "match arm type mismatch: expected '%s', got '%s'", b1,
                         b2);
                irgen_error_at(arm->expr, msg);
                type_bad = 1;
            } else {
                rtype = common;
            }
        }
    }
    if (!have_result || type_bad)
        return ir_imm(0, have_result ? rtype : TYPE_I32);

    int is_agg_result = match_type_is_aggregate(rtype);
    if (is_agg_result)
        node->agg_struct_name = rstruct;
    const char *res_struct = is_agg_result ? rstruct : NULL;

    /* 判别位读取源：scrutinee 变量地址 */
    IrOperand base = lower_struct_base(cx, node->expr);
    SsaValue ssa_base = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand tag = ir_new_temp(cx->fn, TYPE_I32);
    IrInstr *ldtag = ir_emit(cx->fn, IR_LOAD_IND);
    ldtag->dst = tag;
    ldtag->a = base;
    ldtag->type = TYPE_I32;

    /* 隐藏结果槽 */
    char rname[64];
    hidden_name(cx, "mr", rname, sizeof(rname));
    gen_add_local_ex(cx, rname, rtype, res_struct, 0, 0, 0, 0, 1);
    IrOperand rplace = ir_local_op(rname, rtype, 0, 0, 0);
    if (!is_agg_result) {
        IrInstr *init = ir_emit(cx->fn, IR_STORE);
        init->dst = rplace;
        init->a = ir_imm(0, rtype);
        init->type = rtype;
    }

    SsaFunc *sf = cx->ssa_func;
    int do_ssa = 0;
    SsaValue ssa_tag = ssa_invalid();
    SsaValue ssa_raddr = ssa_invalid();
    SsaValue ssa_res_param = ssa_invalid();
    int join_id = -1;
    int join_idx = -1;
    if (cx->ssa_on && sf && cx->ssa_cur && ssa_value_valid(ssa_base) &&
        (is_agg_result || ssa_scalar_ok(rtype))) {
        ssa_tag = ssa_value_new(g_ssa_prog, TYPE_I32, ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", TYPE_I32, ssa_tag, 1, ssa_base,
                            ssa_invalid(), 0, 0, 0);
        if (is_agg_result) {
            ssa_emit_lea(cx, rplace, type_make_pointer(rtype));
            ssa_raddr = cx->ssa_last;
        }
        join_id = cx->ssa_next_block_id++;
        int cur_idx = (int)(cx->ssa_cur - sf->blocks);
        (void)ssa_func_add_block(sf, join_id);
        join_idx = sf->block_count - 1;
        if (!is_agg_result)
            ssa_res_param =
                ssa_block_add_param(g_ssa_prog, &sf->blocks[join_idx], "match_res", rtype);
        cx->ssa_cur = &sf->blocks[cur_idx];
        do_ssa = 1;
    } else if (cx->ssa_on && cx->ssa_func) {
        cx->ssa_func->incomplete = 1;
    }

    int end_label = ir_new_label(cx->fn);
    for (int i = 0; i < arm_count; i++) {
        ASTNode *arm = node->match_arms[i];
        const char *vname = arm->value ? arm->value : "";
        int is_wild = strcmp(vname, "_") == 0;
        int vidx = is_wild ? -1 : enum_variant_index(def, vname);
        int next_label = -1;
        int next_idx = -1;
        int saved_mb = cx->match_bind_count;
        int saved_ssa_env = cx->ssa_env_count;

        if (!is_wild) {
            next_label = ir_new_label(cx->fn);
            IrOperand cmp = ir_new_temp(cx->fn, TYPE_I32);
            IrInstr *bin = ir_emit(cx->fn, IR_BINOP);
            bin->dst = cmp;
            bin->a = tag;
            bin->b = ir_imm(def->variant_values[vidx], TYPE_I32);
            bin->text = "==";
            bin->type = TYPE_I32;
            IrInstr *jz = ir_emit(cx->fn, IR_JZ);
            jz->a = cmp;
            jz->label = next_label;

            if (do_ssa) {
                SsaValue ssa_imm =
                    ssa_value_imm(g_ssa_prog, TYPE_I32, def->variant_values[vidx], NULL);
                SsaValue ssa_cmp = ssa_value_new(g_ssa_prog, TYPE_I32, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_BINOP, "==", TYPE_I32, ssa_cmp, 1, ssa_tag,
                                    ssa_imm, 1, 0, 0);
                int arm_id = cx->ssa_next_block_id++;
                int next_id = cx->ssa_next_block_id++;
                int cur_idx = (int)(cx->ssa_cur - sf->blocks);
                (void)ssa_func_add_block(sf, arm_id);
                int arm_idx = sf->block_count - 1;
                (void)ssa_func_add_block(sf, next_id);
                next_idx = sf->block_count - 1;
                ssa_term_branch(&sf->blocks[cur_idx], ssa_cmp, arm_id, NULL, 0, next_id, NULL, 0);
                cx->ssa_cur = &sf->blocks[arm_idx];
            }

            int off = def->payload_offset;
            int pc = def->variant_payload_counts ? def->variant_payload_counts[vidx] : 0;
            for (int j = 0; j < pc; j++) {
                VarType pt = def->variant_payload_types[vidx][j];
                const char *ps = type_aggregate_name(pt);
                int sz = 0, al = 1;
                enum_payload_layout(pt, &sz, &al);
                off = (off + al - 1) & ~(al - 1);
                if (j < arm->param_count) {
                    ASTNode *bp = arm->params[j];
                    if (bp && bp->type == AST_TUPLE_LIT) {
                        IrOperand addr = base;
                        if (off > 0) {
                            addr =
                                ir_new_temp(cx->fn, type_make_pointer(type_make_enum(def->name)));
                            IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
                            add->dst = addr;
                            add->a = base;
                            add->imm = off;
                            add->type = addr.type;
                        }
                        if (cx->ssa_on && cx->ssa_func)
                            cx->ssa_func->incomplete = 1;
                        emit_pattern_match_and_bind(cx, bp, addr, pt, ps, next_label, 1, bp);
                    } else {
                        const char *bn = bp ? bp->value : "";
                        if (strcmp(bn, "_") != 0) {
                            char hname[64];
                            hidden_name(cx, "mb", hname, sizeof(hname));
                            gen_add_local_ex(cx, hname, pt, ps, 0, 0, 0, 0, 1);
                            if (cx->match_bind_count < 64) {
                                MatchBindEntry *e = &cx->match_binds[cx->match_bind_count++];
                                memset(e, 0, sizeof(*e));
                                snprintf(e->name, sizeof(e->name), "%s", bn);
                                snprintf(e->local.name, sizeof(e->local.name), "%s", hname);
                                e->local.type = pt;
                                if (ps)
                                    snprintf(e->local.struct_name, sizeof(e->local.struct_name),
                                             "%s", ps);
                            }
                            IrOperand addr = base;
                            SsaValue ssa_addr = ssa_base;
                            if (off > 0) {
                                addr = ir_new_temp(cx->fn,
                                                   type_make_pointer(type_make_enum(def->name)));
                                IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
                                add->dst = addr;
                                add->a = base;
                                add->imm = off;
                                add->type = addr.type;
                                if (do_ssa) {
                                    ssa_addr = ssa_value_new(g_ssa_prog, addr.type,
                                                             ssa_temp_name(g_ssa_prog));
                                    ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm",
                                                        addr.type, ssa_addr, 1, ssa_base,
                                                        ssa_invalid(), 0, off, 0);
                                }
                            }
                            IrOperand lplace = ir_local_op(hname, pt, 0, 0, 0);
                            if (match_type_is_aggregate(pt)) {
                                /* ADR-0048：聚合负载按值复制到带名义名的隐藏局部 */
                                IrOperand laddr = emit_lea(cx, lplace, type_make_pointer(pt), ps);
                                SsaValue ssa_laddr = ssa_invalid();
                                if (do_ssa) {
                                    ssa_emit_lea(cx, lplace, type_make_pointer(pt));
                                    ssa_laddr = cx->ssa_last;
                                }
                                IrInstr *cp = ir_emit(cx->fn, IR_STRUCT_COPY);
                                cp->a = addr;
                                cp->b = laddr;
                                cp->imm = sz;
                                cp->type = pt;
                                if (do_ssa && ssa_value_valid(ssa_addr) &&
                                    ssa_value_valid(ssa_laddr)) {
                                    ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy",
                                                        pt, ssa_invalid(), 0, ssa_addr, ssa_laddr,
                                                        1, sz, 0);
                                    if (payload_type_is_block(pt, ps)) {
                                        ssa_env_set(cx, hname, ssa_laddr);
                                    } else {
                                        SsaValue ssa_tag_val = ssa_value_new(
                                            g_ssa_prog, pt, ssa_temp_name(g_ssa_prog));
                                        ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind",
                                                            pt, ssa_tag_val, 1, ssa_addr,
                                                            ssa_invalid(), 0, 0, 0);
                                        ssa_env_set(cx, hname, ssa_tag_val);
                                    }
                                } else if (cx->ssa_on && cx->ssa_func) {
                                    cx->ssa_func->incomplete = 1;
                                }
                            } else {
                                IrOperand val = ir_new_temp(cx->fn, pt);
                                IrInstr *ld = ir_emit(cx->fn, IR_LOAD_IND);
                                ld->dst = val;
                                ld->a = addr;
                                ld->type = pt;
                                IrInstr *st = ir_emit(cx->fn, IR_STORE);
                                st->dst = lplace;
                                st->a = val;
                                st->type = pt;
                                if (do_ssa && ssa_value_valid(ssa_addr)) {
                                    SsaValue ssa_val =
                                        ssa_value_new(g_ssa_prog, pt, ssa_temp_name(g_ssa_prog));
                                    ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", pt,
                                                        ssa_val, 1, ssa_addr, ssa_invalid(), 0, 0,
                                                        0);
                                    ssa_env_set(cx, hname, ssa_val);
                                }
                            }
                        }
                    }
                }
                off += sz;
            }
        }

        if (is_agg_result) {
            if (expr_type_cx(cx, arm->expr) == TYPE_NEVER) {
                (void)lower_expr(cx, arm->expr);
            } else {
                int sz = type_size_named(type_strip_const(rtype), res_struct);
                IrOperand src = lower_struct_base(cx, arm->expr);
                SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
                IrOperand dst = emit_lea(cx, rplace, type_make_pointer(rtype), res_struct);
                IrInstr *cp = ir_emit(cx->fn, IR_STRUCT_COPY);
                cp->a = src;
                cp->b = dst;
                cp->imm = sz;
                cp->type = type_strip_const(rtype);
                if (do_ssa && ssa_value_valid(ssa_src) && ssa_value_valid(ssa_raddr)) {
                    ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy",
                                        type_strip_const(rtype), ssa_invalid(), 0, ssa_src,
                                        ssa_raddr, 1, sz, 0);
                } else if (cx->ssa_on && cx->ssa_func) {
                    cx->ssa_func->incomplete = 1;
                }
            }
            if (do_ssa && cx->ssa_cur && cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE)
                ssa_term_jump(cx->ssa_cur, join_id, NULL, 0);
        } else {
            VarType at = expr_type_cx(cx, arm->expr);
            IrOperand val = lower_expr(cx, arm->expr);
            if (at != TYPE_NEVER) {
                val = convert_to(cx, val, at, rtype);
                SsaValue ssa_arm_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
                IrInstr *st = ir_emit(cx->fn, IR_STORE);
                st->dst = rplace;
                st->a = val;
                st->type = rtype;
                if (do_ssa && cx->ssa_cur && cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE) {
                    if (!ssa_value_valid(ssa_arm_val)) {
                        if (cx->ssa_func)
                            cx->ssa_func->incomplete = 1;
                        ssa_arm_val = ssa_value_imm(g_ssa_prog, rtype, 0, NULL);
                    }
                    ssa_term_jump(cx->ssa_cur, join_id, &ssa_arm_val, 1);
                }
            }
        }
        IrInstr *jp = ir_emit(cx->fn, IR_JMP);
        jp->label = end_label;
        cx->match_bind_count = saved_mb;
        cx->ssa_env_count = saved_ssa_env;

        if (!is_wild) {
            IrInstr *lbl = ir_emit(cx->fn, IR_LABEL);
            lbl->label = next_label;
            if (do_ssa)
                cx->ssa_cur = &sf->blocks[next_idx];
        }
    }
    IrInstr *endl = ir_emit(cx->fn, IR_LABEL);
    endl->label = end_label;
    if (do_ssa) {
        if (cx->ssa_cur && cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE) {
            if (is_agg_result) {
                ssa_term_jump(cx->ssa_cur, join_id, NULL, 0);
            } else {
                SsaValue ssa_zero = ssa_value_imm(g_ssa_prog, rtype, 0, NULL);
                ssa_term_jump(cx->ssa_cur, join_id, &ssa_zero, 1);
            }
        }
        cx->ssa_cur = &sf->blocks[join_idx];
        cx->ssa_last = is_agg_result ? ssa_raddr : ssa_res_param;
    }

    node->var_type = rtype;
    if (is_agg_result) {
        /* ADR-0048：聚合结果求值为结果槽地址（与结构体值表达式同形态） */
        return emit_lea(cx, rplace, type_make_pointer(rtype), res_struct);
    }
    IrOperand out = ir_new_temp(cx->fn, rtype);
    IrInstr *ldr = ir_emit(cx->fn, IR_LOAD);
    ldr->dst = out;
    ldr->a = rplace;
    ldr->type = rtype;
    return out;
}

static void lower_var_decl(GenCtx *cx, ASTNode *node) {
    /* ADR-0066 S2：let (a, b) = expr; 解构绑定 */
    if (node->match_pattern) {
        VarType init_t = node->var_init ? expr_type_cx(cx, node->var_init) : TYPE_VOID;
        const char *init_s = node->var_init ? expr_struct_name_cx(cx, node->var_init) : NULL;
        if (!type_is_tuple(init_t) || !init_s) {
            irgen_error_at(node, "tuple destructuring arity mismatch");
            return;
        }
        IrOperand src = lower_struct_base(cx, node->var_init);
        emit_pattern_match_and_bind(cx, node->match_pattern, src, init_t, init_s, -1, 0, node);
        return;
    }
    if (strcmp(node->var_name, "_") == 0 &&
        (node->var_type == TYPE_VOID || node->var_type == TYPE_UNIT)) {
        if (node->var_init)
            (void)lower_expr(cx, node->var_init);
        return;
    }
    if (node->var_type == TYPE_UNIT) {
        if (node->var_init)
            (void)lower_expr(cx, node->var_init);
        gen_add_local_ex(cx, node->var_name, TYPE_UNIT, NULL, 0, 0, 0, 0, 1);
        return;
    }
    int is_string = node->var_type == TYPE_STRING || node->var_type == TYPE_STR;
    const char *vstruct = type_agg_name_deep(node->var_type);
    gen_add_local_ex(cx, node->var_name, node->var_type, vstruct, 0, 0, is_string, 0, 1);
    if (node->var_init && node->var_init->type == AST_UNARY && node->var_init->unary_op &&
        strcmp(node->var_init->unary_op, "address") == 0 && node->var_init->unary_expr &&
        node->var_init->unary_expr->type == AST_IDENT &&
        is_extern_immut(node->var_init->unary_expr->value))
        extern_alias_record(cx, node->var_name, node->var_init->unary_expr->value);
    IrOperand place = ir_local_op(node->var_name, node->var_type, 0, 0, is_string);

    EnumDef *enum_def =
        (type_is_enum(node->var_type) && vstruct) ? enum_registry_lookup(vstruct) : NULL;
    if (enum_def)
        emit_enum_zero(cx, place, enum_def);

    /* ADR-0037：带负载枚举变体构造——判别位 + 负载写入 */
    if (enum_def && node->var_init && node->var_init->type == AST_ENUM_VARIANT) {
        EnumDef *vdef = resolve_payload_enum_variant(cx, node->var_init, vstruct);
        int vidx = vdef ? enum_variant_index(vdef, node->var_init->value) : -1;
        int tag = (vdef && vidx >= 0) ? vdef->variant_values[vidx]
                                      : enum_registry_variant_value(node->var_init->enum_name,
                                                                    node->var_init->value);
        IrInstr *st = ir_emit(cx->fn, IR_STORE);
        st->dst = place;
        st->a = ir_imm(tag, TYPE_ENUM);
        st->type = TYPE_ENUM;
        if (vdef && vidx >= 0)
            emit_enum_payload_writes(cx, place, vdef, vidx, node->var_init);
        if (cx->ssa_on) {
            if ((!vdef || vdef->payload_size == 0) && ssa_scalar_ok(node->var_type)) {
                SsaValue sv = ssa_value_imm(g_ssa_prog, node->var_type, tag, node->var_init->value);
                ssa_bind_local(cx, node->var_name, sv);
            } else if (cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
            }
        }
        return;
    }

    if (type_is_dyn_trait(node->var_type) && node->var_init) {
        IrOperand src = lower_struct_base_ex(cx, node->var_init, NULL);
        SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrOperand dst_addr = emit_lea(cx, place, type_make_pointer(TYPE_STRUCT), NULL);
        ssa_emit_lea(cx, place, type_make_pointer(TYPE_STRUCT));
        SsaValue ssa_dst = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrInstr *in = ir_emit(cx->fn, IR_STRUCT_COPY);
        in->a = src;
        in->b = dst_addr;
        in->imm = 16;
        in->type = TYPE_STRUCT;
        if (cx->ssa_on && ssa_value_valid(ssa_src) && ssa_value_valid(ssa_dst)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", TYPE_STRUCT,
                                ssa_invalid(), 0, ssa_src, ssa_dst, 1, 16, 0);
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
        return;
    }

    if (type_is_struct(node->var_type) && node->var_init &&
        expr_struct_name_cx(cx, node->var_init)) {
        const char *init_sname = expr_struct_name_cx(cx, node->var_init);
        if (vstruct && init_sname && node->var_init->type != AST_TUPLE_LIT &&
            !agg_names_equal(node->var_type, vstruct, init_sname) &&
            (type_is_tuple(node->var_type) || type_is_tuple(expr_type_cx(cx, node->var_init)))) {
            irgen_error_at(node, "type mismatch: tuple is nominally distinct from named struct");
            return;
        }
        int sz = type_size_named(node->var_type, vstruct);
        IrOperand src = lower_struct_base_ex(cx, node->var_init, vstruct);
        SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrOperand dst_addr = emit_lea(cx, place, type_make_pointer(node->var_type), vstruct);
        ssa_emit_lea(cx, place, type_make_pointer(TYPE_STRUCT));
        SsaValue ssa_dst = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrInstr *in = ir_emit(cx->fn, IR_STRUCT_COPY);
        in->a = src;
        in->b = dst_addr;
        in->imm = sz;
        in->type = TYPE_STRUCT;
        if (cx->ssa_on && ssa_value_valid(ssa_src) && ssa_value_valid(ssa_dst)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", TYPE_STRUCT,
                                ssa_invalid(), 0, ssa_src, ssa_dst, 1, sz, 0);
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
        return;
    }

    /* 带负载枚举按值复制（如 let x = f() 且 f 返回 Result）：整体复制判别位 + 负载 */
    if (enum_def && enum_def->payload_size > 0 && node->var_init &&
        node->var_init->type != AST_ENUM_VARIANT && expr_struct_name_cx(cx, node->var_init)) {
        int sz = enum_def->total_size;
        IrOperand src = lower_struct_base(cx, node->var_init);
        SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrOperand dst_addr = emit_lea(cx, place, type_make_pointer(node->var_type), vstruct);
        ssa_emit_lea(cx, place, type_make_pointer(TYPE_ENUM));
        SsaValue ssa_dst = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrInstr *in = ir_emit(cx->fn, IR_STRUCT_COPY);
        in->a = src;
        in->b = dst_addr;
        in->imm = sz;
        in->type = TYPE_ENUM;
        if (cx->ssa_on && ssa_value_valid(ssa_src) && ssa_value_valid(ssa_dst)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", TYPE_ENUM,
                                ssa_invalid(), 0, ssa_src, ssa_dst, 1, sz, 0);
        }
        return;
    }

    if (node->var_init) {
        VarType init_t = expr_type_cx(cx, node->var_init);
        check_str_rune_implicit_conv(node, init_t, node->var_type, node->var_init);
        IrOperand val = lower_expr_expected(cx, node->var_init, node->var_type);
        val = convert_to(cx, val, init_t, node->var_type);
        if (cx->ssa_on && ssa_scalar_ok(node->var_type))
            ssa_bind_local(cx, node->var_name, cx->ssa_last);
        IrInstr *in = ir_emit(cx->fn, IR_STORE);
        in->dst = place;
        in->a = val;
        in->type = node->var_type;
        return;
    }

    if (is_string) {
        IrInstr *in = ir_emit(cx->fn, IR_STORE);
        in->dst = place;
        in->a = ir_imm(0, TYPE_STRING);
        in->type = TYPE_STRING;
    } else if (is_float_type(node->var_type)) {
        IrInstr *in = ir_emit(cx->fn, IR_STORE);
        in->dst = place;
        in->a = ir_imm(0, node->var_type);
        in->type = node->var_type;
        if (cx->ssa_on && ssa_scalar_ok(node->var_type)) {
            SsaValue zero = ssa_value_imm(g_ssa_prog, node->var_type, 0, "0");
            ssa_bind_local(cx, node->var_name, zero);
        }
    } else if (type_is_struct(node->var_type)) {
        IrOperand addr = emit_lea(cx, place, type_make_pointer(node->var_type), vstruct);
        IrInstr *in = ir_emit(cx->fn, IR_ZERO_MEM);
        in->a = addr;
        in->imm = type_size_named(node->var_type, vstruct);
        in->type = TYPE_STRUCT;
    } else if (cx->ssa_on && ssa_scalar_ok(node->var_type)) {
        SsaValue zero = ssa_value_imm(g_ssa_prog, node->var_type, 0, "0");
        ssa_bind_local(cx, node->var_name, zero);
    }
}

static void lower_array_decl(GenCtx *cx, ASTNode *node) {
    gen_add_local_ex(cx, node->array_name, node->var_type, type_agg_name_deep(node->var_type), 1, 0,
                     0, node->array_size, 1);
}

static void lower_assign(GenCtx *cx, ASTNode *node) {
    GenLocal *av = gen_find_local(cx, node->assign_name);
    if (!av)
        check_extern_var_access(cx, node, node->assign_name, 2);
    extern_alias_drop(cx, node->assign_name);
    VarType target_vt = av ? av->type : find_global_var_type(node->assign_name);
    if (type_is_const(target_vt)) {
        irgen_error_at(node, "cannot assign to const variable");
        return;
    }
    const char *target_struct = av ? (av->struct_name[0] ? av->struct_name : NULL)
                                   : find_global_var_struct_name(node->assign_name);
    IrOperand place =
        av ? ir_local_op(av->name, av->type, av->is_array, av->is_param, av->is_string)
           : ir_global_op(node->assign_name, target_vt, 0, is_global_string(node->assign_name));

    if (type_is_struct(target_vt) && target_struct && expr_struct_name_cx(cx, node->assign_expr)) {
        int sz = type_size_named(TYPE_STRUCT, target_struct);
        IrOperand src = lower_struct_base(cx, node->assign_expr);
        SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrOperand dst_addr = emit_lea(cx, place, type_make_pointer(TYPE_STRUCT), target_struct);
        ssa_emit_lea(cx, place, type_make_pointer(TYPE_STRUCT));
        SsaValue ssa_dst = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrInstr *in = ir_emit(cx->fn, IR_STRUCT_COPY);
        in->a = src;
        in->b = dst_addr;
        in->imm = sz;
        in->type = TYPE_STRUCT;
        if (cx->ssa_on && ssa_value_valid(ssa_src) && ssa_value_valid(ssa_dst)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", TYPE_STRUCT,
                                ssa_invalid(), 0, ssa_src, ssa_dst, 1, sz, 0);
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
        return;
    }

    /* ADR-0037：带负载枚举重新构造赋值——清零 + 判别位 + 负载写入 */
    if (type_is_enum(target_vt) && target_struct && node->assign_expr &&
        node->assign_expr->type == AST_ENUM_VARIANT) {
        EnumDef *target_def = enum_registry_lookup(target_struct);
        EnumDef *vdef = resolve_payload_enum_variant(cx, node->assign_expr, target_struct);
        int vidx = vdef ? enum_variant_index(vdef, node->assign_expr->value) : -1;
        int tag = (vdef && vidx >= 0) ? vdef->variant_values[vidx]
                                      : enum_registry_variant_value(node->assign_expr->enum_name,
                                                                    node->assign_expr->value);
        if (target_def)
            emit_enum_zero(cx, place, target_def);
        IrInstr *st = ir_emit(cx->fn, IR_STORE);
        st->dst = place;
        st->a = ir_imm(tag, TYPE_ENUM);
        st->type = TYPE_ENUM;
        if (vdef && vidx >= 0)
            emit_enum_payload_writes(cx, place, vdef, vidx, node->assign_expr);
        return;
    }

    /* 带负载枚举按值复制赋值（如 x = f() 且 f 返回 Result）：整体复制判别位 + 负载 */
    {
        EnumDef *target_def =
            (type_is_enum(target_vt) && target_struct) ? enum_registry_lookup(target_struct) : NULL;
        if (target_def && target_def->payload_size > 0 && node->assign_expr &&
            node->assign_expr->type != AST_ENUM_VARIANT &&
            expr_struct_name_cx(cx, node->assign_expr)) {
            int sz = target_def->total_size;
            IrOperand src = lower_struct_base(cx, node->assign_expr);
            SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrOperand dst_addr = emit_lea(cx, place, type_make_pointer(TYPE_ENUM), target_struct);
            ssa_emit_lea(cx, place, type_make_pointer(TYPE_ENUM));
            SsaValue ssa_dst = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            IrInstr *in = ir_emit(cx->fn, IR_STRUCT_COPY);
            in->a = src;
            in->b = dst_addr;
            in->imm = sz;
            in->type = TYPE_ENUM;
            if (cx->ssa_on && ssa_value_valid(ssa_src) && ssa_value_valid(ssa_dst)) {
                ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", TYPE_ENUM,
                                    ssa_invalid(), 0, ssa_src, ssa_dst, 1, sz, 0);
            } else if (cx->ssa_on && cx->ssa_func) {
                cx->ssa_func->incomplete = 1;
            }
            return;
        }
    }

    VarType rhs_t = expr_type_cx(cx, node->assign_expr);
    check_str_rune_implicit_conv(node, rhs_t, target_vt, node->assign_expr);
    IrOperand val = lower_expr_expected(cx, node->assign_expr, target_vt);
    val = convert_to(cx, val, rhs_t, target_vt);
    if (cx->ssa_on) {
        if (av && !av->is_array && ssa_scalar_ok(target_vt)) {
            ssa_bind_local(cx, node->assign_name, cx->ssa_last);
        } else if (place.kind == IRV_GLOBAL && ssa_scalar_ok(target_vt) &&
                   ssa_value_valid(cx->ssa_last)) {
            SsaValue gv = ssa_place_value(&place);
            ssa_block_add_instr(cx->ssa_cur, IR_STORE, "store", target_vt, gv, 1, cx->ssa_last,
                                ssa_invalid(), 0, 0, 0);
        } else if (cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
    }
    IrInstr *in = ir_emit(cx->fn, IR_STORE);
    in->dst = place;
    in->a = val;
    in->type = target_vt;
}

static void lower_field_assign(GenCtx *cx, ASTNode *node) {
    if (type_strip_const(expr_type_cx(cx, node->field_object)) == TYPE_STR) {
        irgen_error_at(node, "str is immutable and cannot be mutated");
        return;
    }
    const char *obj_struct = expr_struct_name_cx(cx, node->field_object);
    int off = obj_struct ? struct_registry_field_offset(obj_struct, node->field_name) : -1;
    if (off < 0) {
        irgen_error_at(node, "unknown field in field assignment");
        return;
    }
    VarType ft = struct_registry_field_type(obj_struct, node->field_name);
    StructDef *obj_def = obj_struct ? struct_registry_lookup(obj_struct) : NULL;
    if (obj_def && obj_def->is_bitfield) {
        int bw = struct_registry_field_bit_width(obj_struct, node->field_name);
        int boff = struct_registry_field_bit_offset(obj_struct, node->field_name);
        VarType bt = bitfield_backing_type(obj_def->total_size);
        unsigned long long raw_mask = bitfield_raw_mask(bw);
        unsigned long long shifted_mask = (boff >= 64) ? 0ULL : (raw_mask << boff);
        IrOperand base = lower_struct_base(cx, node->field_object);
        SsaValue ssa_base = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrOperand val = lower_expr(cx, node->field_value);
        val = convert_to(cx, val, expr_type_cx(cx, node->field_value), ft);
        IrOperand val_u64 = emit_conv(cx, val, TYPE_U64, IRC_CAST);
        SsaValue ssa_val_u64 = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        if (bw < 64) {
            SsaValue ssa_rmask =
                cx->ssa_on ? ssa_value_imm(g_ssa_prog, TYPE_U64, (long long)raw_mask, NULL)
                           : ssa_invalid();
            val_u64 = emit_bf_binop_ssa(cx, "&", val_u64, ir_imm((long long)raw_mask, TYPE_U64),
                                        ssa_val_u64, ssa_rmask, TYPE_U64, IRF_WIDE | IRF_UNSIGNED,
                                        &ssa_val_u64);
        }
        if (boff > 0) {
            SsaValue ssa_boff =
                cx->ssa_on ? ssa_value_imm(g_ssa_prog, TYPE_U64, boff, NULL) : ssa_invalid();
            val_u64 = emit_bf_binop_ssa(cx, "<<", val_u64, ir_imm(boff, TYPE_U64), ssa_val_u64,
                                        ssa_boff, TYPE_U64, IRF_WIDE | IRF_UNSIGNED, &ssa_val_u64);
        }
        IrOperand new_u64 = val_u64;
        SsaValue ssa_new_u64 = ssa_val_u64;
        if (bw < 64) {
            IrOperand old_small = ir_new_temp(cx->fn, bt);
            IrInstr *ld = ir_emit(cx->fn, IR_LOAD_IND);
            ld->dst = old_small;
            ld->a = base;
            ld->type = bt;
            SsaValue ssa_old = ssa_invalid();
            if (cx->ssa_on && ssa_scalar_ok(bt) && ssa_value_valid(ssa_base)) {
                ssa_old = ssa_value_new(g_ssa_prog, bt, ssa_temp_name(g_ssa_prog));
                ssa_block_add_instr(cx->ssa_cur, IR_LOAD_IND, "load_ind", bt, ssa_old, 1, ssa_base,
                                    ssa_invalid(), 0, 0, 0);
                cx->ssa_last = ssa_old;
            } else {
                cx->ssa_last = ssa_invalid();
            }
            IrOperand old_u64 = emit_conv(cx, old_small, TYPE_U64, IRC_CAST);
            SsaValue ssa_old_u64 = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            SsaValue ssa_cmask =
                cx->ssa_on ? ssa_value_imm(g_ssa_prog, TYPE_U64, (long long)(~shifted_mask), NULL)
                           : ssa_invalid();
            SsaValue ssa_cleared = ssa_invalid();
            IrOperand cleared = emit_bf_binop_ssa(
                cx, "&", old_u64, ir_imm((long long)(~shifted_mask), TYPE_U64), ssa_old_u64,
                ssa_cmask, TYPE_U64, IRF_WIDE | IRF_UNSIGNED, &ssa_cleared);
            new_u64 = emit_bf_binop_ssa(cx, "|", cleared, val_u64, ssa_cleared, ssa_val_u64,
                                        TYPE_U64, IRF_WIDE | IRF_UNSIGNED, &ssa_new_u64);
        }
        cx->ssa_last = ssa_new_u64;
        IrOperand new_small = emit_conv(cx, new_u64, bt, IRC_CAST);
        SsaValue ssa_new_small = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrInstr *st = ir_emit(cx->fn, IR_STORE_IND);
        st->dst = base;
        st->a = new_small;
        st->type = bt;
        if (cx->ssa_on && ssa_value_valid(ssa_base) && ssa_value_valid(ssa_new_small)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", bt, ssa_invalid(), 0,
                                ssa_base, ssa_new_small, 1, 0, 0);
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
        return;
    }
    IrOperand base = lower_struct_base(cx, node->field_object);
    SsaValue ssa_base = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand addr = ir_new_temp(cx->fn, type_make_pointer(ft));
    IrInstr *add = ir_emit(cx->fn, IR_ADD_IMM);
    add->dst = addr;
    add->a = base;
    add->imm = off;
    add->type = addr.type;

    SsaValue ssa_addr = ssa_invalid();
    if (cx->ssa_on && ssa_value_valid(ssa_base)) {
        ssa_addr = ssa_value_new(g_ssa_prog, type_make_pointer(ft), ssa_temp_name(g_ssa_prog));
        ssa_block_add_instr(cx->ssa_cur, IR_ADD_IMM, "add_imm", type_make_pointer(ft), ssa_addr, 1,
                            ssa_base, ssa_invalid(), 0, off, 0);
        cx->ssa_last = ssa_addr;
    }

    if (type_is_struct(ft)) {
        int sz = type_size_named(TYPE_STRUCT,
                                 struct_registry_field_struct_name(obj_struct, node->field_name));
        IrOperand src = lower_struct_base(cx, node->field_value);
        SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrInstr *in = ir_emit(cx->fn, IR_STRUCT_COPY);
        in->a = src;
        in->b = addr;
        in->imm = sz;
        in->type = TYPE_STRUCT;
        if (cx->ssa_on && ssa_value_valid(ssa_src) && ssa_value_valid(ssa_addr)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", TYPE_STRUCT,
                                ssa_invalid(), 0, ssa_src, ssa_addr, 1, sz, 0);
        }
        return;
    }

    IrOperand val = lower_expr_expected(cx, node->field_value, ft);
    val = convert_to(cx, val, expr_type_cx(cx, node->field_value), ft);
    SsaValue ssa_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrInstr *in = ir_emit(cx->fn, IR_STORE_IND);
    in->dst = addr;
    in->a = val;
    in->type = ft;
    if (cx->ssa_on && ssa_scalar_ok(ft) && ssa_value_valid(ssa_addr) && ssa_value_valid(ssa_val)) {
        ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", ft, ssa_invalid(), 0, ssa_addr,
                            ssa_val, 1, 0, 0);
    } else if (cx->ssa_on && cx->ssa_func) {
        cx->ssa_func->incomplete = 1;
    }
}

static void lower_deref_assign(GenCtx *cx, ASTNode *node) {
    VarType pointer_type = expr_type_cx(cx, node->deref_target);
    if (!type_is_pointer(pointer_type)) {
        irgen_error_at(node, "dereference assignment requires a pointer");
        return;
    }
    if (!type_is_ref(pointer_type) && !type_is_mref(pointer_type) && cx->unsafe_depth < 1) {
        irgen_error_at(node, "'dereference' requires an unsafe block or function");
        return;
    }
    if (type_is_readonly_ptr(pointer_type)) {
        irgen_error_at(node, type_is_ref(type_strip_const(pointer_type))
                                 ? "cannot write through read-only reference"
                                 : "cannot write through read-only pointer");
        return;
    }
    check_extern_immut_write_through(cx, node, node->deref_target);
    VarType value_type = type_pointee(pointer_type);
    if (value_type == TYPE_VOID) {
        irgen_error_at(node, "cannot assign through pointer(void)");
        return;
    }
    IrOperand ptr = lower_expr(cx, node->deref_target);
    SsaValue ssa_addr = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand val = lower_expr_expected(cx, node->deref_value, value_type);
    val = convert_to(cx, val, expr_type_cx(cx, node->deref_value), value_type);
    SsaValue ssa_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrInstr *in = ir_emit(cx->fn, IR_STORE_IND);
    in->dst = ptr;
    in->a = val;
    in->type = value_type;
    if (cx->ssa_on && ssa_scalar_ok(value_type) && ssa_value_valid(ssa_addr) &&
        ssa_value_valid(ssa_val)) {
        int na_flag = ssa_addr.is_noalias ? IRF_NOALIAS : 0;
        ssa_block_add_instr(cx->ssa_cur, IR_STORE_IND, "store_ind", value_type, ssa_invalid(), 0,
                            ssa_addr, ssa_val, 1, 0, na_flag);
    } else if (cx->ssa_on && cx->ssa_func) {
        cx->ssa_func->incomplete = 1;
    }
}

static void lower_array_assign(GenCtx *cx, ASTNode *node) {
    IrOperand idx = lower_expr(cx, node->array_index);
    SsaValue ssa_idx = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    GenLocal *arr_v = gen_find_local(cx, node->array_assign_name);
    long long arr_len =
        arr_v ? (long long)arr_v->array_size : find_global_array_size(node->array_assign_name);
    if (arr_len > 0) {
        if (check_array_bounds(cx, node, node->array_index, idx, ssa_idx, arr_len))
            return;
    }
    VarType elem_t = arr_v ? arr_v->type : find_global_array_type(node->array_assign_name);
    if (arr_v && !arr_v->is_array && type_is_pointer(type_strip_const(arr_v->type)))
        elem_t = type_pointee(type_strip_const(arr_v->type));
    if (type_is_dyn_trait(type_strip_const(elem_t))) {
        IrOperand dst = ir_new_temp(cx->fn, type_make_pointer(elem_t));
        IrInstr *ea = ir_emit(cx->fn, IR_ELEM_ADDR);
        ea->dst = dst;
        ea->a = idx;
        ea->c = array_place_operand(cx, node->array_assign_name, node);
        ea->type = elem_t;
        ea->imm = 16;
        SsaValue ssa_dst = ssa_invalid();
        if (cx->ssa_on && ssa_value_valid(ssa_idx)) {
            SsaValue base_v = ssa_place_value(&ea->c);
            ssa_dst =
                ssa_value_new(g_ssa_prog, type_make_pointer(elem_t), ssa_temp_name(g_ssa_prog));
            ssa_block_add_instr(cx->ssa_cur, IR_ELEM_ADDR, "elem_addr", type_make_pointer(elem_t),
                                ssa_dst, 1, base_v, ssa_idx, 1, 16, 0);
            cx->ssa_last = ssa_dst;
        }
        IrOperand src = lower_struct_base_ex(cx, node->array_assign_expr, NULL);
        SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
        IrInstr *cp = ir_emit(cx->fn, IR_STRUCT_COPY);
        cp->a = src;
        cp->b = dst;
        cp->imm = 16;
        cp->type = TYPE_STRUCT;
        if (cx->ssa_on && ssa_value_valid(ssa_src) && ssa_value_valid(ssa_dst)) {
            ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", TYPE_STRUCT,
                                ssa_invalid(), 0, ssa_src, ssa_dst, 1, 16, 0);
        } else if (cx->ssa_on && cx->ssa_func) {
            cx->ssa_func->incomplete = 1;
        }
        return;
    }
    IrOperand val = lower_expr_expected(cx, node->array_assign_expr, elem_t);
    val = convert_to(cx, val, expr_type_cx(cx, node->array_assign_expr), elem_t);
    SsaValue ssa_val = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrInstr *in = ir_emit(cx->fn, IR_STORE_ARR);
    in->a = idx;
    in->b = val;
    in->c = array_place_operand(cx, node->array_assign_name, node);
    in->type = elem_t;
    if (cx->ssa_on && ssa_scalar_ok(elem_t) && ssa_value_valid(ssa_idx) &&
        ssa_value_valid(ssa_val)) {
        SsaValue base_v = ssa_place_value(&in->c);
        SsaValue args[3];
        args[0] = base_v;
        args[1] = ssa_idx;
        args[2] = ssa_val;
        ssa_block_add_instr_args(cx->ssa_cur, IR_STORE_ARR, "store_arr", elem_t, ssa_invalid(), 0,
                                 args, 3);
    } else if (cx->ssa_on && cx->ssa_func) {
        cx->ssa_func->incomplete = 1;
    }
}

static void lower_if(GenCtx *cx, ASTNode *node) {
    int else_label = ir_new_label(cx->fn);
    int end_label = ir_new_label(cx->fn);
    IrOperand cond = lower_expr(cx, node->if_cond);
    IrOperand t = emit_tobool(cx, cond);
    IrInstr *jz = ir_emit(cx->fn, IR_JZ);
    jz->a = t;
    jz->label = node->else_body ? else_label : end_label;

    /* ---- SSA 双发射：if/else 拆成 then/else/join 三个块，用块参数合并活跃值。
     * 注意：ssa_func_add_block 会 realloc 块数组，任何 SsaBlock* 指针都可能在下一次
     * 加块（含嵌套 if/while 触发）后失效，故一律保存块下标、使用前再按下标重取指针，
     * 避免悬垂指针写坏堆。同时线性 IR 与 SSA 在同一趟遍历内完成，if_body/else_body
     * 只 lower 一次，杜绝重复发射。 ---- */
    int do_ssa = cx->ssa_on && ssa_value_valid(cx->ssa_last);

    SsaFunc *sf = NULL;
    int head_idx = -1, then_idx = -1, else_idx = -1, join_idx = -1;
    SsaValue ssa_cond = ssa_invalid();
    SsaEnvEntry *entry_snap = NULL, *then_snap = NULL, *else_snap = NULL;
    int entry_count = 0, then_count = 0, else_count = 0;
    SsaValue *entry_args = NULL;
    int then_id = -1, else_id = -1, join_id = -1;
    int then_end_idx = -1, else_end_idx = -1;

    if (do_ssa) {
        sf = &g_ssa_prog->funcs[g_ssa_prog->func_count - 1];
        head_idx = (int)(cx->ssa_cur - sf->blocks);
        ssa_cond = cx->ssa_last;
        ssa_snapshot_env(cx, &entry_snap, &entry_count);
        entry_args = ssa_snapshot_values(entry_snap, entry_count);

        then_id = cx->ssa_next_block_id++;
        join_id = cx->ssa_next_block_id++;
        else_id = node->else_body ? cx->ssa_next_block_id++ : -1;

        int base = sf->block_count;
        (void)ssa_func_add_block(sf, then_id);
        (void)ssa_func_add_block(sf, join_id);
        if (node->else_body)
            (void)ssa_func_add_block(sf, else_id);

        then_idx = base;
        join_idx = base + 1;
        else_idx = node->else_body ? base + 2 : -1;

        ssa_enter_block(cx, &sf->blocks[then_idx], entry_snap, entry_count);
    }

    lower_stmt(cx, node->if_body);

    if (do_ssa) {
        ssa_snapshot_env(cx, &then_snap, &then_count);
        then_end_idx = (int)(cx->ssa_cur - sf->blocks);
    }

    if (node->else_body) {
        IrInstr *jp = ir_emit(cx->fn, IR_JMP);
        jp->label = end_label;
        IrInstr *lbl = ir_emit(cx->fn, IR_LABEL);
        lbl->label = else_label;
        if (do_ssa)
            ssa_enter_block(cx, &sf->blocks[else_idx], entry_snap, entry_count);
        lower_stmt(cx, node->else_body);
        if (do_ssa) {
            ssa_snapshot_env(cx, &else_snap, &else_count);
            else_end_idx = (int)(cx->ssa_cur - sf->blocks);
        }
    }

    IrInstr *end = ir_emit(cx->fn, IR_LABEL);
    end->label = end_label;

    if (do_ssa) {
        SsaEnvEntry *keys = NULL;
        int key_count = 0;
        if (node->else_body)
            keys = ssa_merge_envs(then_snap, then_count, else_snap, else_count, &key_count);
        else
            keys = ssa_merge_envs(then_snap, then_count, entry_snap, entry_count, &key_count);

        SsaValue *then_args = ssa_args_for_keys(then_snap, then_count, keys, key_count);
        SsaBlock *then_end = &sf->blocks[then_end_idx];
        if (then_end->term.kind == SSA_TERM_UNREACHABLE)
            ssa_term_jump(then_end, join_id, then_args, key_count);

        SsaBlock *head = &sf->blocks[head_idx];
        if (node->else_body) {
            SsaValue *else_args = ssa_args_for_keys(else_snap, else_count, keys, key_count);
            SsaBlock *else_end = &sf->blocks[else_end_idx];
            if (else_end->term.kind == SSA_TERM_UNREACHABLE)
                ssa_term_jump(else_end, join_id, else_args, key_count);
            ssa_term_branch(head, ssa_cond, then_id, entry_args, entry_count, else_id, entry_args,
                            entry_count);
            free(else_args);
        } else {
            SsaValue *else_args = ssa_args_for_keys(entry_snap, entry_count, keys, key_count);
            ssa_term_branch(head, ssa_cond, then_id, entry_args, entry_count, join_id, else_args,
                            key_count);
            free(else_args);
        }

        ssa_enter_block(cx, &sf->blocks[join_idx], keys, key_count);

        free(entry_snap);
        free(entry_args);
        free(then_snap);
        free(then_args);
        free(else_snap);
        free(keys);
    }
}

static void lower_stmt(GenCtx *cx, ASTNode *node);

static void validate_errdefer_expr(const ASTNode *n) {
    if (!n)
        return;
    if (n->type == AST_QUESTION) {
        irgen_error_at(n, "'?' is not allowed inside an errdefer block");
        return;
    }
    switch (n->type) {
    case AST_BINARY:
        validate_errdefer_expr(n->left);
        validate_errdefer_expr(n->right);
        break;
    case AST_UNARY:
        validate_errdefer_expr(n->unary_expr);
        break;
    case AST_CAST:
    case AST_FIELD_ACCESS:
        validate_errdefer_expr(n->expr ? n->expr : n->field_object);
        break;
    case AST_ARRAY_ACCESS:
        validate_errdefer_expr(n->array_access_index);
        break;
    case AST_FUNC_CALL:
        for (int i = 0; i < n->arg_count; i++)
            validate_errdefer_expr(n->args[i]);
        break;
    case AST_METHOD_CALL:
        validate_errdefer_expr(n->receiver);
        for (int i = 0; i < n->arg_count; i++)
            validate_errdefer_expr(n->args[i]);
        break;
    case AST_MATCH:
        validate_errdefer_expr(n->expr);
        for (int i = 0; i < n->match_arm_count; i++) {
            const ASTNode *arm = n->match_arms[i];
            if (arm && arm->expr)
                validate_errdefer_expr(arm->expr);
        }
        break;
    default:
        break;
    }
}

static void validate_errdefer_stmt(const ASTNode *n, int loop_depth) {
    if (!n)
        return;
    switch (n->type) {
    case AST_BLOCK:
        for (int i = 0; i < n->stmt_count; i++)
            validate_errdefer_stmt(n->stmts[i], loop_depth);
        break;
    case AST_RETURN:
        irgen_error_at(n, "'return' is not allowed inside an errdefer block");
        break;
    case AST_BREAK:
        if (loop_depth == 0)
            irgen_error_at(n, "'break' cannot exit an errdefer block");
        break;
    case AST_CONTINUE:
        if (loop_depth == 0)
            irgen_error_at(n, "'continue' cannot exit an errdefer block");
        break;
    case AST_IF:
        validate_errdefer_expr(n->if_cond);
        validate_errdefer_stmt(n->if_body, loop_depth);
        validate_errdefer_stmt(n->else_body, loop_depth);
        break;
    case AST_WHILE:
        validate_errdefer_expr(n->while_cond);
        validate_errdefer_stmt(n->while_body, loop_depth + 1);
        break;
    case AST_VAR_DECL:
        validate_errdefer_expr(n->var_init);
        break;
    case AST_ASSIGN:
        validate_errdefer_expr(n->assign_expr);
        break;
    case AST_FIELD_ASSIGN:
        validate_errdefer_expr(n->field_object);
        validate_errdefer_expr(n->field_value);
        break;
    case AST_ARRAY_ASSIGN:
        validate_errdefer_expr(n->array_index);
        validate_errdefer_expr(n->array_assign_expr);
        break;
    case AST_DEREF_ASSIGN:
        validate_errdefer_expr(n->deref_target);
        validate_errdefer_expr(n->deref_value);
        break;
    case AST_EXPR_STMT:
        validate_errdefer_expr(n->expr);
        break;
    case AST_DEFER:
    case AST_ERRDEFER:
        validate_errdefer_stmt(n->expr, loop_depth);
        break;
    default:
        break;
    }
}

static int has_errdefer_in_range(GenCtx *cx, int min_idx) {
    for (int i = min_idx; i < cx->defer_count; i++) {
        if (cx->defer_is_err[i])
            return 1;
    }
    return 0;
}

static void emit_defer_slice(GenCtx *cx, int min_idx, int include_err) {
    int top = cx->defer_count;
    for (int i = top - 1; i >= min_idx; i--) {
        if (!include_err && cx->defer_is_err[i])
            continue;
        if (cx->defer_active_depth < 16) {
            cx->defer_while_bases[cx->defer_active_depth] = cx->while_depth;
            cx->defer_active_is_err[cx->defer_active_depth] = cx->defer_is_err[i];
        }
        cx->defer_active_depth++;
        lower_stmt(cx, cx->defer_stmts[i]);
        cx->defer_active_depth--;
    }
}

static void lower_while(GenCtx *cx, ASTNode *node) {
    int start_label = ir_new_label(cx->fn);
    int end_label = ir_new_label(cx->fn);

    cx->while_labels[cx->while_depth][0] = start_label;
    cx->while_labels[cx->while_depth][1] = end_label;
    cx->while_defer_bases[cx->while_depth] = cx->defer_count;

    /* ---- SSA 双发射：header/body/exit 三块结构，循环携带变量经 header 块参数合并。
     * 与 lower_if 一致：只保存块下标，使用前按下标重取指针，避免 realloc 悬垂。 ---- */
    int do_ssa = cx->ssa_on;
    SsaFunc *sf = NULL;
    int pre_idx = -1, header_idx = -1, body_idx = -1, exit_idx = -1;
    int header_id = -1, body_id = -1, exit_id = -1;
    SsaEnvEntry *entry_snap = NULL;
    int entry_count = 0;

    if (do_ssa) {
        sf = &g_ssa_prog->funcs[g_ssa_prog->func_count - 1];
        pre_idx = (int)(cx->ssa_cur - sf->blocks);
        ssa_snapshot_env(cx, &entry_snap, &entry_count);

        header_id = cx->ssa_next_block_id++;
        body_id = cx->ssa_next_block_id++;
        exit_id = cx->ssa_next_block_id++;

        int base = sf->block_count;
        (void)ssa_func_add_block(sf, header_id);
        (void)ssa_func_add_block(sf, body_id);
        (void)ssa_func_add_block(sf, exit_id);
        header_idx = base;
        body_idx = base + 1;
        exit_idx = base + 2;

        SsaValue *entry_args = ssa_snapshot_values(entry_snap, entry_count);
        ssa_term_jump(&sf->blocks[pre_idx], header_id, entry_args, entry_count);
        free(entry_args);

        /* header 块参数 = 循环携带键集（entry 快照） */
        ssa_enter_block(cx, &sf->blocks[header_idx], entry_snap, entry_count);

        cx->while_ssa_header[cx->while_depth] = header_id;
        cx->while_ssa_exit[cx->while_depth] = exit_id;
        if (entry_count > 0) {
            cx->while_ssa_keys[cx->while_depth] =
                (SsaEnvEntry *)malloc(sizeof(SsaEnvEntry) * entry_count);
            memcpy(cx->while_ssa_keys[cx->while_depth], entry_snap,
                   sizeof(SsaEnvEntry) * entry_count);
        } else {
            cx->while_ssa_keys[cx->while_depth] = NULL;
        }
        cx->while_ssa_key_count[cx->while_depth] = entry_count;
    }

    cx->while_depth++;

    IrInstr *lbl = ir_emit(cx->fn, IR_LABEL);
    lbl->label = start_label;

    IrOperand cond = lower_expr(cx, node->while_cond);
    SsaValue ssa_cond = cx->ssa_on ? cx->ssa_last : ssa_invalid();
    IrOperand t = emit_tobool(cx, cond);

    if (do_ssa) {
        if (!ssa_value_valid(ssa_cond)) {
            if (cx->ssa_func)
                cx->ssa_func->incomplete = 1;
            ssa_cond = ssa_value_imm(g_ssa_prog, TYPE_I32, 0, "0");
        }
        SsaEnvEntry *header_snap = NULL;
        int header_count = 0;
        ssa_snapshot_env(cx, &header_snap, &header_count);
        SsaValue *header_args =
            ssa_args_for_keys(header_snap, header_count, entry_snap, entry_count);
        ssa_term_branch(cx->ssa_cur, ssa_cond, body_id, header_args, entry_count, exit_id,
                        header_args, entry_count);
        free(header_args);
        free(header_snap);
    }

    IrInstr *jz = ir_emit(cx->fn, IR_JZ);
    jz->a = t;
    jz->label = end_label;

    if (do_ssa)
        ssa_enter_block(cx, &sf->blocks[body_idx], entry_snap, entry_count);

    lower_stmt(cx, node->while_body);

    if (do_ssa) {
        /* 回边：body 末尾块 -> header，实参按 header 键集对齐 */
        SsaEnvEntry *body_snap = NULL;
        int body_count = 0;
        ssa_snapshot_env(cx, &body_snap, &body_count);
        SsaValue *back_args = ssa_args_for_keys(body_snap, body_count, entry_snap, entry_count);
        if (cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE)
            ssa_term_jump(cx->ssa_cur, header_id, back_args, entry_count);
        free(back_args);
        free(body_snap);
    }

    IrInstr *jp = ir_emit(cx->fn, IR_JMP);
    jp->label = start_label;
    IrInstr *end = ir_emit(cx->fn, IR_LABEL);
    end->label = end_label;

    cx->while_depth--;

    if (do_ssa) {
        /* exit 块参数 = 循环携带键集（跳出后值继续活跃） */
        ssa_enter_block(cx, &sf->blocks[exit_idx], entry_snap, entry_count);
        free(entry_snap);
        free(cx->while_ssa_keys[cx->while_depth]);
        cx->while_ssa_keys[cx->while_depth] = NULL;
    }
}

static void lower_return(GenCtx *cx, ASTNode *node) {
    if (cx->defer_active_depth > 0) {
        if (cx->defer_active_is_err[cx->defer_active_depth - 1])
            irgen_error_at(node, "'return' is not allowed inside an errdefer block");
        else
            irgen_error_at(node, "return is not allowed inside defer");
        return;
    }
    if (cx->ret_type == TYPE_NEVER) {
        irgen_error_at(node, "function returning 'never' must not return");
        return;
    }
    if (node->expr) {
        int is_struct_sret = (type_is_struct(cx->ret_type) && cx->ret_struct[0]);
        EnumDef *ret_enum =
            is_struct_sret ? NULL : payload_enum_lookup(cx->ret_type, cx->ret_struct);
        if (is_struct_sret || ret_enum) {
            if (is_struct_sret) {
                const char *src_sname = expr_struct_name_cx(cx, node->expr);
                if (src_sname && cx->ret_struct[0] && node->expr->type != AST_TUPLE_LIT &&
                    !agg_names_equal(cx->ret_type, cx->ret_struct, src_sname) &&
                    (type_is_tuple(cx->ret_type) || type_is_tuple(expr_type_cx(cx, node->expr)))) {
                    irgen_error_at(node,
                                   "type mismatch: tuple is nominally distinct from named struct");
                    return;
                }
            }
            int sz =
                is_struct_sret ? struct_registry_total_size(cx->ret_struct) : ret_enum->total_size;
            IrOperand src;
            if (ret_enum && node->expr->type == AST_ENUM_VARIANT)
                src = emit_enum_variant_construct(cx, node->expr, ret_enum);
            else
                src = lower_struct_base_ex(cx, node->expr, is_struct_sret ? cx->ret_struct : NULL);
            SsaValue ssa_src = cx->ssa_on ? cx->ssa_last : ssa_invalid();
            /* 目标必须是 sret 槽中保存的指针值（调用者提供的缓冲区地址），
             * 而不是 sret 槽自身的地址。 */
            IrOperand sret_place = ir_local_op("__sret", type_make_pointer(TYPE_VOID), 0, 0, 0);
            IrOperand dst = ir_new_temp(cx->fn, type_make_pointer(TYPE_VOID));
            IrInstr *ld = ir_emit(cx->fn, IR_LOAD);
            ld->dst = dst;
            ld->a = sret_place;
            ld->type = dst.type;
            IrInstr *cp = ir_emit(cx->fn, IR_STRUCT_COPY);
            cp->a = src;
            cp->b = dst;
            cp->imm = sz;
            cp->type = is_struct_sret ? TYPE_STRUCT : TYPE_ENUM;
            if (cx->ssa_on && cx->ssa_cur) {
                SsaValue ssa_dst = ssa_env_get(cx, "__sret");
                if (ssa_value_valid(ssa_src) && ssa_value_valid(ssa_dst)) {
                    ssa_block_add_instr(cx->ssa_cur, IR_STRUCT_COPY, "struct_copy", cp->type,
                                        ssa_invalid(), 0, ssa_src, ssa_dst, 1, sz, 0);
                } else if (cx->ssa_func) {
                    cx->ssa_func->incomplete = 1;
                }
            }
            int fn_ok = -1, fn_err = -1;
            int is_res = ret_enum && enum_is_result_shape(ret_enum, &fn_ok, &fn_err);
            if (is_res && has_errdefer_in_range(cx, 0)) {
                if (node->expr->type == AST_ENUM_VARIANT && node->expr->value) {
                    if (strcmp(node->expr->value, "Err") == 0) {
                        /* 路径 B：显式 return Err(...) */
                        emit_defer_slice(cx, 0, 1);
                    } else {
                        /* 路径 A：显式 return Ok(...)，跳过 errdefer（0 条指令） */
                        emit_defer_slice(cx, 0, 0);
                    }
                    if (cx->ssa_on && cx->ssa_cur && cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE)
                        ssa_term_return(cx->ssa_cur, ssa_invalid(), 0);
                    IrInstr *in = ir_emit(cx->fn, IR_RET);
                    in->flags |= IRF_SRET;
                    return;
                }
                /* 路径 C：动态 Result 变量返回，读取偏移 0 的 i32 判别位与 Err 比较 */
                if (cx->ssa_on && cx->ssa_func)
                    cx->ssa_func->incomplete = 1;
                IrOperand tag = ir_new_temp(cx->fn, TYPE_I32);
                IrInstr *ldtag = ir_emit(cx->fn, IR_LOAD_IND);
                ldtag->dst = tag;
                ldtag->a = dst;
                ldtag->type = TYPE_I32;

                IrOperand cmp = ir_new_temp(cx->fn, TYPE_I32);
                IrInstr *bin = ir_emit(cx->fn, IR_BINOP);
                bin->dst = cmp;
                bin->a = tag;
                bin->b = ir_imm(ret_enum->variant_values[fn_err], TYPE_I32);
                bin->text = "==";
                bin->type = TYPE_I32;

                int ok_label = ir_new_label(cx->fn);
                IrInstr *jz = ir_emit(cx->fn, IR_JZ);
                jz->a = cmp;
                jz->label = ok_label;

                emit_defer_slice(cx, 0, 1);
                IrInstr *err_ret = ir_emit(cx->fn, IR_RET);
                err_ret->flags |= IRF_SRET;

                IrInstr *lbl = ir_emit(cx->fn, IR_LABEL);
                lbl->label = ok_label;
                emit_defer_slice(cx, 0, 0);
                IrInstr *ok_ret = ir_emit(cx->fn, IR_RET);
                ok_ret->flags |= IRF_SRET;
                return;
            }
            emit_defer_slice(cx, 0, 0);
            if (cx->ssa_on && cx->ssa_cur && cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE)
                ssa_term_return(cx->ssa_cur, ssa_invalid(), 0);
            IrInstr *in = ir_emit(cx->fn, IR_RET);
            in->flags |= IRF_SRET;
            return;
        }
        VarType ret_expr_t = expr_type_cx(cx, node->expr);
        if ((cx->ret_type == TYPE_VOID || cx->ret_type == TYPE_UNIT) && ret_expr_t == TYPE_UNIT) {
            (void)lower_expr(cx, node->expr);
            emit_defer_slice(cx, 0, 0);
            IrInstr *in = ir_emit(cx->fn, IR_RET);
            in->type = TYPE_VOID;
            return;
        }
        check_str_rune_implicit_conv(node, ret_expr_t, cx->ret_type, node->expr);
        IrOperand val = lower_expr_expected(cx, node->expr, cx->ret_type);
        val = convert_to(cx, val, ret_expr_t, cx->ret_type);
        if (cx->ssa_on && cx->ssa_cur && cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE)
            ssa_term_return(cx->ssa_cur, cx->ssa_last, ssa_value_valid(cx->ssa_last));
        emit_defer_slice(cx, 0, 0);
        IrInstr *in = ir_emit(cx->fn, IR_RET);
        in->a = val;
        in->type = cx->ret_type;
        in->flags |= IRF_RET_VAL;
        return;
    }
    emit_defer_slice(cx, 0, 0);
    if (cx->ssa_on && cx->ssa_cur && cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE) {
        SsaValue none = ssa_invalid();
        ssa_term_return(cx->ssa_cur, none, 0);
    }
    IrInstr *in = ir_emit(cx->fn, IR_RET);
    in->type = TYPE_VOID;
}

static void check_must_use_expr(GenCtx *cx, ASTNode *expr) {
    if (!expr)
        return;
    ASTNode *decl = NULL;
    const char *kind = "function";
    const char *name = NULL;
    if (expr->type == AST_FUNC_CALL) {
        if (type_is_fn(fn_var_type(cx, expr->call_name)))
            return; /* 间接调用没有 must_use 声明可查 */
        decl = resolve_function_call(cx, expr);
        name = expr->call_name;
    } else if (expr->type == AST_METHOD_CALL) {
        if (is_builtin_arr_or_slice_method(cx, expr))
            return;
        const char *obj_struct = expr_struct_name_cx(cx, expr->receiver);
        if (obj_struct && type_is_fn(struct_registry_field_type(obj_struct, expr->call_name)))
            return;
        decl = resolve_method_call(cx, expr);
        kind = "method";
        name = expr->call_name;
    } else {
        return;
    }
    if (!decl)
        return;
    if (decl->is_must_use) {
        char msg[256];
        snprintf(msg, sizeof(msg), "unused return value of must_use %s '%s'", kind,
                 name ? name : "");
        irgen_error_at(expr, msg);
        return;
    }
    if (type_is_struct(decl->func_ret_type)) {
        const char *ret_s = type_struct_name(decl->func_ret_type);
        StructDef *sd = ret_s ? struct_registry_lookup(ret_s) : NULL;
        if (sd && sd->is_must_use) {
            char msg[256];
            snprintf(msg, sizeof(msg), "unused return value of must_use type '%s'", ret_s);
            irgen_error_at(expr, msg);
        }
    }
}

static void lower_stmt(GenCtx *cx, ASTNode *node) {
    if (!node)
        return;
    int saved_line = cx->fn ? cx->fn->cur_line : 0;
    if (cx->fn && node->line > 0)
        cx->fn->cur_line = node->line;
    ssa_set_cur_line(cx->fn ? cx->fn->cur_line : 0);
    switch (node->type) {
    case AST_BLOCK: {
        cx->scope_depth++;
        if (node->is_unsafe)
            cx->unsafe_depth++;
        for (int i = 0; i < node->stmt_count; i++)
            lower_stmt(cx, node->stmts[i]);
        int pop_to = cx->defer_count;
        while (pop_to > 0 && cx->defer_scopes[pop_to - 1] == cx->scope_depth)
            pop_to--;
        /* 若当前 SSA 块已由 return/break/continue 终结，块尾清理不再写入该 SSA 块。 */
        int saved_ssa_on = cx->ssa_on;
        if (cx->ssa_on && cx->ssa_cur && cx->ssa_cur->term.kind != SSA_TERM_UNREACHABLE)
            cx->ssa_on = 0;
        emit_defer_slice(cx, pop_to, 0);
        cx->ssa_on = saved_ssa_on;
        cx->defer_count = pop_to;
        if (node->is_unsafe)
            cx->unsafe_depth--;
        cx->scope_depth--;
        break;
    }
    case AST_DEFER:
        if (cx->defer_count >= 128) {
            irgen_error_at(node, "too many defer statements in function (max 128)");
            break;
        }
        cx->defer_stmts[cx->defer_count] = node->expr;
        cx->defer_scopes[cx->defer_count] = cx->scope_depth;
        cx->defer_is_err[cx->defer_count] = 0;
        cx->defer_count++;
        break;
    case AST_ERRDEFER: {
        EnumDef *fn_def = payload_enum_lookup(cx->ret_type, cx->ret_struct);
        int fn_ok = -1, fn_err = -1;
        if (!enum_is_result_shape(fn_def, &fn_ok, &fn_err)) {
            irgen_error_at(node, "'errdefer' can only be used in a function returning a Result");
            break;
        }
        validate_errdefer_stmt(node->expr, 0);
        if (cx->defer_count >= 128) {
            irgen_error_at(node, "too many defer statements in function (max 128)");
            break;
        }
        cx->defer_stmts[cx->defer_count] = node->expr;
        cx->defer_scopes[cx->defer_count] = cx->scope_depth;
        cx->defer_is_err[cx->defer_count] = 1;
        cx->defer_count++;
        break;
    }
    case AST_VAR_DECL:
        lower_var_decl(cx, node);
        break;
    case AST_ARRAY_DECL:
        lower_array_decl(cx, node);
        break;
    case AST_ASSIGN:
        lower_assign(cx, node);
        break;
    case AST_FIELD_ASSIGN:
        lower_field_assign(cx, node);
        break;
    case AST_DEREF_ASSIGN:
        lower_deref_assign(cx, node);
        break;
    case AST_ARRAY_ASSIGN:
        lower_array_assign(cx, node);
        break;
    case AST_IF:
        lower_if(cx, node);
        break;
    case AST_WHILE:
        lower_while(cx, node);
        break;
    case AST_RETURN:
        lower_return(cx, node);
        break;
    case AST_CONTINUE: {
        if (cx->defer_active_depth > 0 &&
            cx->while_depth <= cx->defer_while_bases[cx->defer_active_depth - 1]) {
            if (cx->defer_active_is_err[cx->defer_active_depth - 1])
                irgen_error_at(node, "'continue' cannot exit an errdefer block");
            else
                irgen_error_at(node, "continue cannot escape defer");
            break;
        }
        if (cx->while_depth > 0) {
            emit_defer_slice(cx, cx->while_defer_bases[cx->while_depth - 1], 0);
            IrInstr *j = ir_emit(cx->fn, IR_JMP);
            j->label = cx->while_labels[cx->while_depth - 1][0];
            if (cx->ssa_on && cx->ssa_cur && cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE) {
                int d = cx->while_depth - 1;
                SsaValue *args =
                    ssa_args_for_keys(cx->ssa_env, cx->ssa_env_count, cx->while_ssa_keys[d],
                                      cx->while_ssa_key_count[d]);
                ssa_term_jump(cx->ssa_cur, cx->while_ssa_header[d], args,
                              cx->while_ssa_key_count[d]);
                free(args);
            }
        }
        break;
    }
    case AST_BREAK: {
        if (cx->defer_active_depth > 0 &&
            cx->while_depth <= cx->defer_while_bases[cx->defer_active_depth - 1]) {
            if (cx->defer_active_is_err[cx->defer_active_depth - 1])
                irgen_error_at(node, "'break' cannot exit an errdefer block");
            else
                irgen_error_at(node, "break cannot escape defer");
            break;
        }
        if (cx->while_depth > 0) {
            emit_defer_slice(cx, cx->while_defer_bases[cx->while_depth - 1], 0);
            IrInstr *j = ir_emit(cx->fn, IR_JMP);
            j->label = cx->while_labels[cx->while_depth - 1][1];
            if (cx->ssa_on && cx->ssa_cur && cx->ssa_cur->term.kind == SSA_TERM_UNREACHABLE) {
                int d = cx->while_depth - 1;
                SsaValue *args =
                    ssa_args_for_keys(cx->ssa_env, cx->ssa_env_count, cx->while_ssa_keys[d],
                                      cx->while_ssa_key_count[d]);
                ssa_term_jump(cx->ssa_cur, cx->while_ssa_exit[d], args, cx->while_ssa_key_count[d]);
                free(args);
            }
        }
        break;
    }
    case AST_STATIC_ASSERT:
        check_static_assert(node);
        break;
    case AST_ASM: {
        if (cx->unsafe_depth < 1) {
            irgen_error_at(node, "'asm' requires an unsafe block or function");
            break;
        }
        IrInstr *in = ir_emit(cx->fn, IR_ASM);
        in->text = node->value;
        in->line = node->line; /* 'asm' 关键字所在行，backend 据此换算块内行号 */
        if (cx->ssa_on && cx->ssa_func)
            cx->ssa_func->incomplete = 1;
        break;
    }
    case AST_EXPR_STMT:
        check_must_use_expr(cx, node->expr);
        lower_expr(cx, node->expr);
        break;
    default:
        break;
    }
    if (cx->fn)
        cx->fn->cur_line = saved_line;
    ssa_set_cur_line(saved_line);
}

/* ---- C4 局部逃逸分析（TC-0181 / NP-12，ADR-0032 & ADR-0033） ----
 * 纯 AST 层的保守 may-escape 检查：拒绝函数返回指向本函数局部栈变量的
 * ref(T)/mut ref(T) 引用。不引入 borrow checker、生命周期标注或独占性检查；
 * 裸指针 address(local) 的返回仍归 unsafe 边界（ADR-0033），不在本检查范围。
 * 跨函数调用的返回值视为非本函数局部（不做全程序别名分析）。 */

#define ESC_MAX_VARS 256

typedef struct {
    char name[64];
    int is_local; /* 本函数局部栈变量（含局部数组） */
    int tainted;  /* 当前可能持有指向本函数局部栈的引用 */
} EscapeVar;

typedef struct {
    EscapeVar vars[ESC_MAX_VARS];
    int count;
} EscapeCtx;

static EscapeVar *esc_find(EscapeCtx *e, const char *name) {
    if (!name)
        return NULL;
    for (int i = 0; i < e->count; i++) {
        if (strcmp(e->vars[i].name, name) == 0)
            return &e->vars[i];
    }
    return NULL;
}

static EscapeVar *esc_intern(EscapeCtx *e, const char *name) {
    EscapeVar *v = esc_find(e, name);
    if (v)
        return v;
    if (e->count >= ESC_MAX_VARS || !name || strlen(name) >= sizeof(e->vars[0].name))
        return NULL;
    v = &e->vars[e->count++];
    snprintf(v->name, sizeof(v->name), "%s", name);
    v->is_local = 0;
    v->tainted = 0;
    return v;
}

static int esc_lvalue_is_local(EscapeCtx *e, const ASTNode *n) {
    if (!n)
        return 0;
    switch (n->type) {
    case AST_IDENT:
        return n->value && esc_find(e, n->value) && esc_find(e, n->value)->is_local;
    case AST_ARRAY_ACCESS:
        return n->array_access_name && esc_find(e, n->array_access_name) &&
               esc_find(e, n->array_access_name)->is_local;
    case AST_FIELD_ACCESS:
        return esc_lvalue_is_local(e, n->field_object);
    default:
        return 0;
    }
}

static int esc_expr_has_local(EscapeCtx *e, const ASTNode *n) {
    if (!n)
        return 0;
    switch (n->type) {
    case AST_UNARY:
        if (n->unary_op &&
            (strcmp(n->unary_op, "borrow") == 0 || strcmp(n->unary_op, "borrow_mut") == 0))
            return esc_lvalue_is_local(e, n->unary_expr);
        return 0;
    case AST_IDENT: {
        EscapeVar *v = n->value ? esc_find(e, n->value) : NULL;
        return v && v->tainted ? 1 : 0;
    }
    case AST_ARRAY_ACCESS: {
        EscapeVar *v = n->array_access_name ? esc_find(e, n->array_access_name) : NULL;
        return v && v->tainted ? 1 : 0;
    }
    case AST_FIELD_ACCESS:
        return esc_expr_has_local(e, n->field_object);
    case AST_CAST:
    case AST_QUESTION:
        return esc_expr_has_local(e, n->expr);
    default:
        return 0;
    }
}

static void esc_check_stmt(EscapeCtx *e, const ASTNode *n) {
    if (!n)
        return;
    switch (n->type) {
    case AST_BLOCK:
        for (int i = 0; i < n->stmt_count; i++)
            esc_check_stmt(e, n->stmts[i]);
        break;
    case AST_VAR_DECL: {
        int t = esc_expr_has_local(e, n->var_init);
        EscapeVar *v = esc_intern(e, n->var_name);
        if (v) {
            v->is_local = 1;
            if (t)
                v->tainted = 1;
        }
        break;
    }
    case AST_ARRAY_DECL: {
        EscapeVar *v = esc_intern(e, n->array_name);
        if (v)
            v->is_local = 1;
        break;
    }
    case AST_ASSIGN: {
        int t = esc_expr_has_local(e, n->assign_expr);
        EscapeVar *v = esc_find(e, n->assign_name);
        if (v && v->is_local)
            v->tainted = t;
        break;
    }
    case AST_FIELD_ASSIGN: {
        if (esc_expr_has_local(e, n->field_value) && n->field_object &&
            n->field_object->type == AST_IDENT) {
            EscapeVar *v = esc_find(e, n->field_object->value);
            if (v && v->is_local)
                v->tainted = 1;
        }
        break;
    }
    case AST_IF:
        esc_check_stmt(e, n->if_body);
        esc_check_stmt(e, n->else_body);
        break;
    case AST_WHILE:
        esc_check_stmt(e, n->while_body);
        break;
    case AST_DEFER:
    case AST_ERRDEFER:
        esc_check_stmt(e, n->expr);
        break;
    case AST_RETURN:
        if (n->expr && esc_expr_has_local(e, n->expr))
            irgen_error_at(n, "cannot return a reference to a local variable");
        break;
    default:
        break;
    }
}

static void check_local_escape(const ASTNode *decl) {
    if (!decl || !decl->func_body)
        return;
    /* 参数是调用方持有的存储，借用参数返回是合法的，故不登记为局部栈变量。 */
    EscapeCtx e;
    memset(&e, 0, sizeof(e));
    esc_check_stmt(&e, decl->func_body);
}

/* ---- ADR-0058 决策 1 & ADR-0059 决策 3/4：三态初始化与线性资源消费检查 ---- */

#define DI_MAX_VARS 256
#define DI_MAX_LOOPS 16

enum {
    DI_UNINIT = 0,
    DI_INIT = 1,
    DI_CONSUMED = 2,
};

typedef struct {
    const char *name;
    const char *struct_name;       /* 结构体名（用于字段级初始化掩码；非结构体/超宽为 NULL） */
    unsigned long long field_mask; /* 已初始化字段位掩码（ADR-0061 M4a，<=64 字段） */
    int field_count;               /* 字段总数（0 = 未启用字段级掩码） */
    unsigned char init;            /* 0 = Uninit, 1 = Init, 2 = Consumed */
    unsigned char is_agg;          /* 1 = struct/class/array（M1 过渡规则） */
    unsigned char is_array;        /* 1 = local array (decays to pointer when passed to calls) */
    unsigned char is_linear;       /* 1 = linear type (ADR-0059) */
    unsigned char defer_c;         /* 1 = consumed by DEFER_ALWAYS */
    unsigned char errdefer_c;      /* 1 = consumed by DEFER_ON_ERR */
} DiVar;

typedef struct {
    unsigned char init[DI_MAX_VARS];
    unsigned char defer_c[DI_MAX_VARS];
    unsigned char errdefer_c[DI_MAX_VARS];
    unsigned long long field_mask[DI_MAX_VARS];
} DiSnap;

typedef struct {
    DiVar vars[DI_MAX_VARS];
    int count;
    int in_defer;     /* 0 = normal, 1 = DEFER_ALWAYS, 2 = DEFER_ON_ERR */
    int in_ok_return; /* 1 = inside return Ok(...) */
    int in_unsafe;    /* >0 = inside unsafe function/block (ADR-0061 M4a) */
    int loop_depth;
    int loop_var_limit[DI_MAX_LOOPS];
} DiCtx;

static int ir_type_is_maybe_uninit(VarType t) {
    VarType base = type_strip_const(t);
    const char *name = type_struct_name(base);
    if (!name)
        return 0;
    const char *dot = strrchr(name, '.');
    if (dot)
        name = dot + 1;
    const char *colon = strstr(name, "::");
    while (colon) {
        name = colon + 2;
        colon = strstr(name, "::");
    }
    for (;;) {
        const char *dunder = strstr(name, "__");
        if (!dunder)
            break;
        if (dunder[2] == 'T')
            break;
        name = dunder + 2;
    }
    if (strcmp(name, "MaybeUninit") == 0)
        return 1;
    if (strncmp(name, "MaybeUninit__T", 14) == 0)
        return 1;
    return 0;
}

static unsigned long long di_all_fields_mask(int n) {
    if (n <= 0)
        return 0ULL;
    if (n >= 64)
        return ~0ULL;
    return (1ULL << n) - 1ULL;
}

static int di_field_index(const DiVar *v, const char *fname) {
    if (!v || !v->struct_name || v->field_count <= 0 || !fname)
        return -1;
    StructDef *sd = struct_registry_lookup(v->struct_name);
    if (!sd || sd->field_count != v->field_count)
        return -1;
    for (int i = 0; i < sd->field_count; i++) {
        if (sd->field_names && sd->field_names[i] && strcmp(sd->field_names[i], fname) == 0)
            return i;
    }
    return -1;
}

static int ir_type_is_linear(VarType t) {
    VarType base = type_strip_const(t);
    if (!type_is_struct(base))
        return 0;
    const char *sname = type_struct_name(base);
    if (!sname)
        return 0;
    EnumDef *ed = enum_registry_lookup(sname);
    if (ed && ed->is_linear)
        return 1;
    StructDef *sd = struct_registry_lookup(sname);
    if (sd && sd->is_linear)
        return 1;
    return 0;
}

static void check_linear_decls(const ASTNode *program) {
    if (!program)
        return;
    for (int i = 0; i < program->stmt_count; i++) {
        const ASTNode *stmt = program->stmts[i];
        if (!stmt)
            continue;
        if (stmt->type == AST_STRUCT_DECL) {
            if (stmt->is_union)
                continue;
            if (!stmt->is_linear) {
                for (int f = 0; f < stmt->field_count; f++) {
                    if (ir_type_is_linear(stmt->field_types[f])) {
                        char msg[256];
                        snprintf(
                            msg, sizeof(msg),
                            "struct '%s' contains linear field '%s' and must be declared linear",
                            stmt->struct_name ? stmt->struct_name : "",
                            stmt->field_names[f] ? stmt->field_names[f] : "");
                        irgen_error_at(stmt, msg);
                    }
                }
            }
        } else if (stmt->type == AST_ENUM_DECL) {
            if (!stmt->is_linear && stmt->enum_variant_payload_counts &&
                stmt->enum_variant_payload_types) {
                for (int v = 0; v < stmt->enum_variant_count; v++) {
                    int pc = stmt->enum_variant_payload_counts[v];
                    for (int j = 0; j < pc; j++) {
                        if (ir_type_is_linear(stmt->enum_variant_payload_types[v][j])) {
                            char msg[256];
                            snprintf(msg, sizeof(msg),
                                     "enum '%s' contains linear payload in variant '%s' and must "
                                     "be declared linear",
                                     stmt->enum_name ? stmt->enum_name : "",
                                     stmt->enum_variant_names[v] ? stmt->enum_variant_names[v]
                                                                 : "");
                            irgen_error_at(stmt, msg);
                            break;
                        }
                    }
                }
            }
        } else if ((stmt->type == AST_VAR_DECL || stmt->type == AST_ARRAY_DECL) &&
                   !stmt->is_extern_let) {
            if (ir_type_is_linear(stmt->var_type)) {
                const char *gname = top_var_decl_name(stmt);
                char msg[256];
                snprintf(msg, sizeof(msg), "global variable '%s' cannot have linear type",
                         gname ? gname : "");
                irgen_error_at(stmt, msg);
            }
        }
    }
}

static int di_find_idx(const DiCtx *d, const char *name) {
    if (!name)
        return -1;
    for (int i = d->count - 1; i >= 0; i--) {
        if (strcmp(d->vars[i].name, name) == 0)
            return i;
    }
    return -1;
}

static DiVar *di_find(DiCtx *d, const char *name) {
    int idx = di_find_idx(d, name);
    return idx >= 0 ? &d->vars[idx] : NULL;
}

static void di_push(DiCtx *d, const char *name, int init, int is_agg, int is_array, int is_linear,
                    const char *struct_name) {
    if (!name || d->count >= DI_MAX_VARS)
        return;
    DiVar *v = &d->vars[d->count++];
    v->name = name;
    v->struct_name = NULL;
    v->field_count = 0;
    v->field_mask = 0ULL;
    if (is_agg && !is_array && struct_name) {
        StructDef *sd = struct_registry_lookup(struct_name);
        if (sd && !sd->base_name && sd->field_count > 0 && sd->field_count <= 64) {
            v->struct_name = sd->name;
            v->field_count = sd->field_count;
            if (init)
                v->field_mask = di_all_fields_mask(sd->field_count);
            else if (sd->is_bitfield) {
                for (int fi = 0; fi < sd->field_count; fi++) {
                    if (sd->field_names[fi] && strcmp(sd->field_names[fi], "_") == 0)
                        v->field_mask |= (1ULL << fi);
                }
            }
        }
    }
    v->init = (unsigned char)(init ? DI_INIT : DI_UNINIT);
    v->is_agg = (unsigned char)(is_agg ? 1 : 0);
    v->is_array = (unsigned char)(is_array ? 1 : 0);
    v->is_linear = (unsigned char)(is_linear ? 1 : 0);
    v->defer_c = 0;
    v->errdefer_c = 0;
}

static void di_save_snap(const DiCtx *d, DiSnap *out, int n) {
    for (int i = 0; i < n; i++) {
        out->init[i] = d->vars[i].init;
        out->defer_c[i] = d->vars[i].defer_c;
        out->errdefer_c[i] = d->vars[i].errdefer_c;
        out->field_mask[i] = d->vars[i].field_mask;
    }
}

static void di_restore_snap(DiCtx *d, const DiSnap *in, int n) {
    for (int i = 0; i < n; i++) {
        d->vars[i].init = in->init[i];
        d->vars[i].defer_c = in->defer_c[i];
        d->vars[i].errdefer_c = in->errdefer_c[i];
        d->vars[i].field_mask = in->field_mask[i];
    }
}

static void di_report_uninit(const ASTNode *node, const char *name) {
    char msg[256];
    snprintf(msg, sizeof(msg), "use of uninitialized local variable '%s'", name);
    irgen_error_at(node, msg);
}

static void di_report_linear(const ASTNode *node, const char *fmt, const char *name) {
    char msg[256];
    snprintf(msg, sizeof(msg), fmt, name ? name : "");
    irgen_error_at(node, msg);
}

static void di_consume_var(DiCtx *d, const ASTNode *node, int idx) {
    if (idx < 0 || idx >= d->count)
        return;
    DiVar *v = &d->vars[idx];
    if (!v->is_linear)
        return;
    if (v->init == DI_UNINIT) {
        di_report_uninit(node, v->name);
        return;
    }
    if (v->init == DI_CONSUMED) {
        di_report_linear(node, "use of consumed linear variable '%s'", v->name);
        return;
    }
    if (d->in_defer == 1) {
        if (v->defer_c) {
            di_report_linear(node, "linear variable '%s' is already consumed by defer", v->name);
            return;
        }
        v->defer_c = 1;
        return;
    }
    if (d->in_defer == 2) {
        if (v->errdefer_c) {
            di_report_linear(node, "linear variable '%s' is already consumed by errdefer", v->name);
            return;
        }
        v->errdefer_c = 1;
        return;
    }
    if (v->defer_c) {
        di_report_linear(node, "linear variable '%s' is already consumed by defer", v->name);
        return;
    }
    if (v->errdefer_c && !d->in_ok_return) {
        di_report_linear(node, "linear variable '%s' is already consumed by errdefer", v->name);
        return;
    }
    if (d->loop_depth > 0 && idx < d->loop_var_limit[d->loop_depth - 1]) {
        di_report_linear(node, "cannot consume outer linear variable '%s' inside loop", v->name);
        return;
    }
    v->init = DI_CONSUMED;
}

static void di_check_scope_exit(DiCtx *d, const ASTNode *node, int from_idx, int to_idx,
                                int is_err_exit) {
    for (int i = to_idx - 1; i >= from_idx; i--) {
        DiVar *v = &d->vars[i];
        if (!v->is_linear || v->init != DI_INIT)
            continue;
        if (v->defer_c)
            continue;
        if (is_err_exit && v->errdefer_c)
            continue;
        di_report_linear(node, "linear variable '%s' is not consumed before scope exit", v->name);
    }
}

static int di_type_is_agg(VarType t) { return type_is_struct(type_strip_const(t)); }

static const char *di_lvalue_root_name(const ASTNode *n) {
    while (n) {
        if (n->type == AST_IDENT)
            return n->value;
        if (n->type == AST_ARRAY_ACCESS)
            return n->array_access_name;
        if (n->type == AST_FIELD_ACCESS) {
            n = n->field_object;
            continue;
        }
        break;
    }
    return NULL;
}

static void di_mark_init_root(DiCtx *d, const ASTNode *n) {
    const char *root = di_lvalue_root_name(n);
    if (!root)
        return;
    DiVar *v = di_find(d, root);
    if (v) {
        v->init = DI_INIT;
        if (v->field_count > 0)
            v->field_mask = di_all_fields_mask(v->field_count);
    }
}

static int di_check_stmt(DiCtx *d, const ASTNode *n);
static void di_check_expr_mode(DiCtx *d, const ASTNode *n, int consume);

static void di_check_expr(DiCtx *d, const ASTNode *n) { di_check_expr_mode(d, n, 0); }

static int di_check_match(DiCtx *d, const ASTNode *n) {
    di_check_expr_mode(d, n->expr, 1);
    if (n->match_arm_count <= 0)
        return 0;
    int orig_count = d->count;
    DiSnap entry_snap;
    DiSnap merged_snap;
    di_save_snap(d, &entry_snap, orig_count);
    int has_merged = 0;
    for (int i = 0; i < n->match_arm_count; i++) {
        const ASTNode *arm = n->match_arms[i];
        if (!arm)
            continue;
        d->count = orig_count;
        di_restore_snap(d, &entry_snap, orig_count);
        for (int b = 0; b < arm->param_count; b++) {
            if (arm->params[b] && arm->params[b]->value)
                di_push(d, arm->params[b]->value, 1, 0, 0, 0, NULL);
        }
        int arm_term = 0;
        if (arm->expr) {
            if (arm->expr->type == AST_BLOCK)
                arm_term = di_check_stmt(d, arm->expr);
            else
                di_check_expr_mode(d, arm->expr, 0);
        }
        if (!arm_term) {
            if (!has_merged) {
                di_save_snap(d, &merged_snap, orig_count);
                has_merged = 1;
            } else {
                for (int k = 0; k < orig_count; k++) {
                    if (d->vars[k].is_linear) {
                        if (merged_snap.init[k] != d->vars[k].init)
                            di_report_linear(
                                n,
                                "linear variable '%s' has inconsistent consumption state across "
                                "branches",
                                d->vars[k].name);
                        merged_snap.defer_c[k] =
                            (unsigned char)(merged_snap.defer_c[k] && d->vars[k].defer_c);
                        merged_snap.errdefer_c[k] =
                            (unsigned char)(merged_snap.errdefer_c[k] && d->vars[k].errdefer_c);
                    } else {
                        merged_snap.init[k] = (unsigned char)((merged_snap.init[k] == DI_INIT) &&
                                                              (d->vars[k].init == DI_INIT));
                        if (d->vars[k].field_count > 0)
                            merged_snap.field_mask[k] &= d->vars[k].field_mask;
                    }
                }
            }
        }
    }
    d->count = orig_count;
    if (!has_merged) {
        di_restore_snap(d, &entry_snap, orig_count);
        return 1;
    }
    di_restore_snap(d, &merged_snap, orig_count);
    return 0;
}

static void di_check_expr_mode(DiCtx *d, const ASTNode *n, int consume) {
    if (!n)
        return;
    switch (n->type) {
    case AST_IDENT: {
        int idx = di_find_idx(d, n->value);
        if (idx >= 0) {
            DiVar *v = &d->vars[idx];
            if (v->init == DI_UNINIT)
                di_report_uninit(n, n->value);
            else if (v->init == DI_CONSUMED)
                di_report_linear(n, "use of consumed linear variable '%s'", n->value);
            else if (consume && v->is_linear)
                di_consume_var(d, n, idx);
        }
        break;
    }
    case AST_ARRAY_ACCESS: {
        di_check_expr(d, n->array_access_index);
        DiVar *v = di_find(d, n->array_access_name);
        if (v && v->init == DI_UNINIT)
            di_report_uninit(n, n->array_access_name);
        else if (v && v->init == DI_CONSUMED)
            di_report_linear(n, "use of consumed linear variable '%s'", n->array_access_name);
        break;
    }
    case AST_BINARY:
        di_check_expr(d, n->left);
        di_check_expr(d, n->right);
        break;
    case AST_UNARY:
        if (n->unary_op && strcmp(n->unary_op, "address") == 0) {
            /* ADR-0061 M4a 策略 A：安全区禁止对未初始化局部变量取址；unsafe 内放行并视作 Init。 */
            if (n->unary_expr && n->unary_expr->type == AST_ARRAY_ACCESS)
                di_check_expr(d, n->unary_expr->array_access_index);
            const char *root = di_lvalue_root_name(n->unary_expr);
            DiVar *v = root ? di_find(d, root) : NULL;
            if (v && v->init == DI_UNINIT && !d->in_unsafe) {
                char msg[256];
                snprintf(
                    msg, sizeof(msg),
                    "cannot take address of uninitialized local variable '%s' outside unsafe block",
                    root);
                irgen_error_at(n, msg);
                break;
            }
            di_mark_init_root(d, n->unary_expr);
            break;
        }
        if (n->unary_op &&
            (strcmp(n->unary_op, "borrow") == 0 || strcmp(n->unary_op, "borrow_mut") == 0)) {
            /* 非消费借用：不改变 Init 状态，但拦截 Uninit / Consumed。 */
            di_check_expr_mode(d, n->unary_expr, 0);
            break;
        }
        di_check_expr(d, n->unary_expr);
        break;
    case AST_CAST:
    case AST_QUESTION:
        di_check_expr_mode(d, n->expr, consume);
        break;
    case AST_ENUM_VARIANT:
        for (int i = 0; i < n->arg_count; i++)
            di_check_expr_mode(d, n->args[i], 1);
        break;
    case AST_FUNC_CALL:
        for (int i = 0; i < n->arg_count; i++) {
            const ASTNode *arg = n->args[i];
            if (arg && arg->type == AST_IDENT) {
                int idx = di_find_idx(d, arg->value);
                if (idx >= 0 && d->vars[idx].is_array && d->vars[idx].init == DI_UNINIT) {
                    /* M1 过渡兼容边界：数组名作实参退化为裸指针，等价于 address(arr)。 */
                    d->vars[idx].init = DI_INIT;
                    continue;
                }
            }
            /* 按值传递实参消费线性变量；linear_into_raw 同理。 */
            di_check_expr_mode(d, arg, 1);
        }
        break;
    case AST_METHOD_CALL: {
        for (int i = 0; i < n->arg_count; i++) {
            const ASTNode *arg = n->args[i];
            if (arg && arg->type == AST_IDENT) {
                int idx = di_find_idx(d, arg->value);
                if (idx >= 0 && d->vars[idx].is_array && d->vars[idx].init == DI_UNINIT) {
                    d->vars[idx].init = DI_INIT;
                    continue;
                }
            }
            di_check_expr_mode(d, arg, 1);
        }
        /* M1 过渡规则：对未初始化聚合局部变量调用方法（如 b.init()）视作初始化。 */
        if (n->receiver && n->receiver->type == AST_IDENT) {
            DiVar *v = di_find(d, n->receiver->value);
            if (v && v->is_agg && !v->is_linear && v->init == DI_UNINIT) {
                v->init = DI_INIT;
                break;
            }
        }
        di_check_expr_mode(d, n->receiver, 0);
        break;
    }
    case AST_FIELD_ACCESS: {
        /* ADR-0061 M4a：逐字段检查已初始化掩码；已置位顶层字段允许读取（含嵌套 p.inner.value）。 */
        const ASTNode *cur = n;
        const ASTNode *top_field = NULL;
        while (cur && cur->type == AST_FIELD_ACCESS) {
            top_field = cur;
            cur = cur->field_object;
        }
        if (cur && cur->type == AST_IDENT && top_field) {
            DiVar *v = di_find(d, cur->value);
            if (v && v->init == DI_UNINIT && v->field_count > 0) {
                int fidx = di_field_index(v, top_field->field_name);
                if (fidx >= 0 && (v->field_mask & (1ULL << fidx)) != 0ULL)
                    break;
                di_report_uninit(n, cur->value);
                break;
            }
        }
        di_check_expr_mode(d, n->field_object, 0);
        break;
    }
    case AST_MATCH:
        (void)di_check_match(d, n);
        break;
    default:
        break;
    }
}

static int di_is_panic_call(const ASTNode *expr) {
    return expr && expr->type == AST_FUNC_CALL && expr->call_name &&
           strcmp(expr->call_name, "panic") == 0;
}

static int di_is_variant_call(const ASTNode *expr, const char *vname) {
    if (!expr || !vname)
        return 0;
    if (expr->type == AST_FUNC_CALL && expr->call_name && strcmp(expr->call_name, vname) == 0)
        return 1;
    if (expr->type == AST_ENUM_VARIANT && expr->value && strcmp(expr->value, vname) == 0)
        return 1;
    return 0;
}

static int di_check_stmt(DiCtx *d, const ASTNode *n) {
    if (!n)
        return 0;
    switch (n->type) {
    case AST_BLOCK: {
        int saved = d->count;
        int term = 0;
        if (n->is_unsafe)
            d->in_unsafe++;
        for (int i = 0; i < n->stmt_count; i++) {
            if (di_check_stmt(d, n->stmts[i])) {
                term = 1;
                break;
            }
        }
        if (n->is_unsafe)
            d->in_unsafe--;
        if (!term)
            di_check_scope_exit(d, n, saved, d->count, 0);
        d->count = saved;
        return term;
    }
    case AST_VAR_DECL: {
        int is_agg = di_type_is_agg(n->var_type);
        int is_lin = ir_type_is_linear(n->var_type);
        int is_mu = ir_type_is_maybe_uninit(n->var_type);
        const char *sname =
            (is_agg && !is_mu) ? type_struct_name(type_strip_const(n->var_type)) : NULL;
        if (n->var_init) {
            di_check_expr_mode(d, n->var_init, 1);
            di_push(d, n->var_name, 1, is_agg, 0, is_lin, sname);
        } else {
            di_push(d, n->var_name, is_mu ? 1 : 0, is_agg, 0, is_lin, sname);
        }
        return 0;
    }
    case AST_ARRAY_DECL:
        di_push(d, n->array_name, 0, 1, 1, ir_type_is_linear(n->var_type), NULL);
        return 0;
    case AST_ASSIGN: {
        di_check_expr_mode(d, n->assign_expr, 1);
        int idx = di_find_idx(d, n->assign_name);
        if (idx >= 0) {
            DiVar *v = &d->vars[idx];
            if (v->is_linear && v->init == DI_INIT) {
                di_report_linear(n, "cannot overwrite unconsumed linear variable '%s'", v->name);
                return 0;
            }
            v->init = DI_INIT;
            if (v->field_count > 0)
                v->field_mask = di_all_fields_mask(v->field_count);
            v->defer_c = 0;
            v->errdefer_c = 0;
        }
        return 0;
    }
    case AST_ARRAY_ASSIGN: {
        di_check_expr(d, n->array_index);
        di_check_expr_mode(d, n->array_assign_expr, 1);
        DiVar *v = di_find(d, n->array_assign_name);
        if (v && v->is_agg)
            v->init = DI_INIT;
        else if (v && v->init == DI_UNINIT)
            di_report_uninit(n, n->array_assign_name);
        return 0;
    }
    case AST_FIELD_ASSIGN: {
        di_check_expr_mode(d, n->field_value, 1);
        if (n->field_object) {
            const ASTNode *cur = n->field_object;
            const char *top_fname = n->field_name;
            while (cur && cur->type == AST_FIELD_ACCESS) {
                top_fname = cur->field_name;
                cur = cur->field_object;
            }
            if (cur && cur->type == AST_IDENT) {
                DiVar *v = di_find(d, cur->value);
                if (v && v->is_agg && v->field_count > 0) {
                    int fidx = di_field_index(v, top_fname);
                    if (fidx >= 0) {
                        StructDef *sd =
                            v->struct_name ? struct_registry_lookup(v->struct_name) : NULL;
                        if (sd && sd->is_union) {
                            v->field_mask = di_all_fields_mask(v->field_count);
                            v->init = DI_INIT;
                        } else {
                            v->field_mask |= (1ULL << fidx);
                            if (v->field_mask == di_all_fields_mask(v->field_count))
                                v->init = DI_INIT;
                        }
                    }
                    return 0;
                }
                if (v && v->is_agg) {
                    v->init = DI_INIT;
                    return 0;
                }
            }
            const char *root = di_lvalue_root_name(n->field_object);
            DiVar *v = root ? di_find(d, root) : NULL;
            if (v && v->is_agg && v->field_count == 0)
                v->init = DI_INIT;
            else
                di_check_expr(d, n->field_object);
        }
        return 0;
    }
    case AST_DEREF_ASSIGN:
        di_check_expr(d, n->deref_value);
        if (n->deref_target) {
            const ASTNode *tgt = n->deref_target;
            if (tgt->type == AST_BINARY && tgt->left && tgt->left->type == AST_IDENT) {
                DiVar *v = di_find(d, tgt->left->value);
                if (v && v->is_array && v->init == DI_UNINIT) {
                    di_check_expr(d, tgt->right);
                    v->init = DI_INIT;
                    return 0;
                }
            } else if (tgt->type == AST_IDENT) {
                DiVar *v = di_find(d, tgt->value);
                if (v && v->is_array && v->init == DI_UNINIT) {
                    v->init = DI_INIT;
                    return 0;
                }
            }
            di_check_expr(d, tgt);
        }
        return 0;
    case AST_EXPR_STMT:
        di_check_expr(d, n->expr);
        return di_is_panic_call(n->expr);
    case AST_RETURN: {
        int is_err = 0;
        int is_ok = 0;
        if (n->expr) {
            if (di_is_variant_call(n->expr, "Ok"))
                is_ok = 1;
            else if (di_is_variant_call(n->expr, "Err"))
                is_err = 1;
            int prev_ok = d->in_ok_return;
            if (is_ok)
                d->in_ok_return = 1;
            di_check_expr_mode(d, n->expr, 1);
            d->in_ok_return = prev_ok;
        }
        di_check_scope_exit(d, n, 0, d->count, is_err);
        return 1;
    }
    case AST_BREAK:
    case AST_CONTINUE:
        if (d->loop_depth > 0)
            di_check_scope_exit(d, n, d->loop_var_limit[d->loop_depth - 1], d->count, 0);
        return 1;
    case AST_DEFER:
    case AST_ERRDEFER: {
        int saved = d->count;
        int prev_defer = d->in_defer;
        DiSnap entry_snap;
        di_save_snap(d, &entry_snap, saved);
        d->in_defer = (n->type == AST_ERRDEFER) ? 2 : 1;
        (void)di_check_stmt(d, n->expr);
        d->in_defer = prev_defer;
        d->count = saved;
        /* 仅保留 defer/errdefer 对外层线性变量的消费承诺标记，不改 init 状态。 */
        for (int k = 0; k < saved; k++) {
            unsigned char dc = d->vars[k].defer_c;
            unsigned char ec = d->vars[k].errdefer_c;
            d->vars[k].init = entry_snap.init[k];
            d->vars[k].defer_c = (unsigned char)(dc || entry_snap.defer_c[k]);
            d->vars[k].errdefer_c = (unsigned char)(ec || entry_snap.errdefer_c[k]);
        }
        return 0;
    }
    case AST_IF: {
        di_check_expr(d, n->if_cond);
        int orig_count = d->count;
        DiSnap entry_snap;
        DiSnap then_snap;
        di_save_snap(d, &entry_snap, orig_count);
        int then_term = di_check_stmt(d, n->if_body);
        di_save_snap(d, &then_snap, orig_count);
        d->count = orig_count;
        di_restore_snap(d, &entry_snap, orig_count);
        int else_term = n->else_body ? di_check_stmt(d, n->else_body) : 0;
        if (then_term && else_term) {
            d->count = orig_count;
            for (int k = 0; k < orig_count; k++) {
                if (d->vars[k].is_agg && !d->vars[k].is_linear)
                    d->vars[k].init = (unsigned char)(then_snap.init[k] || d->vars[k].init);
                else
                    d->vars[k].init = entry_snap.init[k];
            }
            return 1;
        }
        if (then_term && !else_term) {
            d->count = orig_count;
            for (int k = 0; k < orig_count; k++) {
                if (d->vars[k].is_agg && !d->vars[k].is_linear && then_snap.init[k] == DI_INIT)
                    d->vars[k].init = DI_INIT;
            }
            return 0;
        }
        if (!then_term && else_term) {
            d->count = orig_count;
            for (int k = 0; k < orig_count; k++) {
                if (d->vars[k].is_agg && !d->vars[k].is_linear)
                    d->vars[k].init = (unsigned char)(then_snap.init[k] || d->vars[k].init);
                else
                    d->vars[k].init = then_snap.init[k];
            }
            return 0;
        }
        d->count = orig_count;
        for (int k = 0; k < orig_count; k++) {
            if (d->vars[k].is_linear) {
                if (then_snap.init[k] != d->vars[k].init)
                    di_report_linear(
                        n,
                        "linear variable '%s' has inconsistent consumption state across branches",
                        d->vars[k].name);
                d->vars[k].defer_c = (unsigned char)(then_snap.defer_c[k] && d->vars[k].defer_c);
                d->vars[k].errdefer_c =
                    (unsigned char)(then_snap.errdefer_c[k] && d->vars[k].errdefer_c);
            } else if (d->vars[k].is_agg && d->vars[k].field_count > 0) {
                d->vars[k].field_mask &= then_snap.field_mask[k];
                d->vars[k].init =
                    (unsigned char)((then_snap.init[k] == DI_INIT) && (d->vars[k].init == DI_INIT));
            } else if (d->vars[k].is_agg) {
                d->vars[k].init = (unsigned char)(then_snap.init[k] || d->vars[k].init);
            } else {
                d->vars[k].init =
                    (unsigned char)((then_snap.init[k] == DI_INIT) && (d->vars[k].init == DI_INIT));
            }
        }
        return 0;
    }
    case AST_WHILE: {
        di_check_expr(d, n->while_cond);
        int orig_count = d->count;
        DiSnap entry_snap;
        di_save_snap(d, &entry_snap, orig_count);
        if (d->loop_depth < DI_MAX_LOOPS)
            d->loop_var_limit[d->loop_depth] = orig_count;
        d->loop_depth++;
        (void)di_check_stmt(d, n->while_body);
        d->loop_depth--;
        /* 保守规则：循环体可能执行 0 次，不提升外部标量 Uninit 变量状态；
         * M1 过渡规则：非线性的聚合局部缓冲保留其 Init 提升。 */
        d->count = orig_count;
        for (int k = 0; k < orig_count; k++) {
            if (!d->vars[k].is_agg || d->vars[k].is_linear)
                d->vars[k].init = entry_snap.init[k];
        }
        return 0;
    }
    case AST_MATCH:
        return di_check_match(d, n);
    default:
        return 0;
    }
}

static void check_definite_init(const ASTNode *decl) {
    if (!decl || !decl->func_body)
        return;
    DiCtx d;
    memset(&d, 0, sizeof(d));
    d.in_unsafe = decl->is_unsafe ? 1 : 0;
    for (int i = 0; i < decl->param_count; i++) {
        if (decl->params && decl->params[i] && decl->params[i]->value) {
            int is_agg = di_type_is_agg(decl->param_types[i]);
            const char *sname =
                is_agg ? type_struct_name(type_strip_const(decl->param_types[i])) : NULL;
            di_push(&d, decl->params[i]->value, 1, is_agg, 0,
                    ir_type_is_linear(decl->param_types[i]), sname);
        }
    }
    int term = di_check_stmt(&d, decl->func_body);
    if (!term)
        di_check_scope_exit(&d, decl, 0, d.count, 0);
}

/* ---- ADR-0060 M3a：B1 非逃逸引用禁令与 G2 裸可变全局 unsafe 隔离 ---- */

static int ir_type_is_ref_any(VarType t) {
    VarType base = type_strip_const(t);
    return type_is_ref(base) || type_is_mref(base);
}

static int ir_type_is_view(VarType t) {
    VarType base = type_strip_const(t);
    if (base == TYPE_STR)
        return 1;
    const char *name = type_struct_name(base);
    if (!name)
        return 0;
    const char *dot = strrchr(name, '.');
    if (dot)
        name = dot + 1;
    const char *colon = strstr(name, "::");
    while (colon) {
        name = colon + 2;
        colon = strstr(name, "::");
    }
    for (;;) {
        if (strcmp(name, "Slice") == 0 || strcmp(name, "Str") == 0 ||
            strncmp(name, "Slice__T", 8) == 0)
            return 1;
        const char *du = strstr(name, "__");
        if (!du)
            return 0;
        name = du + 2;
    }
}

static int ir_type_is_non_escaping(VarType t) {
    return ir_type_is_ref_any(t) || ir_type_is_view(t);
}

static int ir_type_contains_string(VarType t) {
    t = type_strip_const(t);
    if (t == TYPE_STRING)
        return 1;
    if (type_is_pointer(t) || type_is_ref(t) || type_is_mref(t) || type_is_pimmut(t) ||
        type_is_fn(t))
        return 0;
    const char *sn = type_struct_name(t);
    if (sn) {
        const StructDef *sd = struct_registry_lookup(sn);
        if (sd) {
            for (int f = 0; f < sd->field_count; f++) {
                if (ir_type_contains_string(sd->field_types[f]))
                    return 1;
            }
        }
    }
    return 0;
}

static void check_union_def(const StructDef *sd, const ASTNode *site) {
    if (!sd || !sd->is_union)
        return;
    for (int f = 0; f < sd->field_count; f++) {
        VarType ft = sd->field_types[f];
        const char *fn = sd->field_names[f] ? sd->field_names[f] : "";
        char msg[256];
        if (type_strip_const(ft) == TYPE_NEVER) {
            snprintf(msg, sizeof(msg), "union field '%s' cannot have type 'never'", fn);
            irgen_error_at(site, msg);
        } else if (ir_type_is_linear(ft)) {
            snprintf(msg, sizeof(msg), "union field '%s' cannot have linear type", fn);
            irgen_error_at(site, msg);
        } else if (ir_type_is_non_escaping(ft)) {
            snprintf(msg, sizeof(msg), "union field '%s' cannot have reference type", fn);
            irgen_error_at(site, msg);
        } else if (ir_type_contains_string(ft)) {
            snprintf(msg, sizeof(msg), "union field '%s' cannot have type 'String'", fn);
            irgen_error_at(site, msg);
        }
    }
}

static void check_union_decls(const ASTNode *program) {
    /* 先检查所有顶层声明（能带精准源码行号），再兜底扫描所有注册表中的 union（覆盖泛型实例） */
    int checked_count = 0;
    const char *checked_names[256];
    if (program) {
        for (int i = 0; i < program->stmt_count; i++) {
            const ASTNode *stmt = program->stmts[i];
            if (!stmt || stmt->type != AST_STRUCT_DECL || !stmt->is_union)
                continue;
            const StructDef *sd = struct_registry_lookup(stmt->struct_name);
            check_union_def(sd, stmt);
            if (sd && sd->name && checked_count < 256)
                checked_names[checked_count++] = sd->name;
        }
    }
    int total = struct_registry_count();
    for (int i = 0; i < total; i++) {
        const StructDef *sd = struct_registry_at(i);
        if (!sd || !sd->is_union)
            continue;
        int seen = 0;
        for (int k = 0; k < checked_count; k++) {
            if (checked_names[k] && strcmp(checked_names[k], sd->name) == 0) {
                seen = 1;
                break;
            }
        }
        if (!seen)
            check_union_def(sd, program);
    }
}

static void check_b1_decls(const ASTNode *program) {
    if (!program)
        return;
    for (int i = 0; i < program->stmt_count; i++) {
        const ASTNode *stmt = program->stmts[i];
        if (!stmt)
            continue;
        if (stmt->type == AST_STRUCT_DECL) {
            if (stmt->is_union)
                continue;
            for (int f = 0; f < stmt->field_count; f++) {
                if (type_strip_const(stmt->field_types[f]) == TYPE_NEVER) {
                    irgen_error_at(stmt, "struct field cannot have type 'never'");
                }
                if (ir_type_is_non_escaping(stmt->field_types[f])) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "reference type cannot be stored in struct field '%s'",
                             stmt->field_names[f] ? stmt->field_names[f] : "");
                    irgen_error_at(stmt, msg);
                }
            }
        } else if ((stmt->type == AST_VAR_DECL || stmt->type == AST_ARRAY_DECL) &&
                   !stmt->is_extern_let) {
            if (ir_type_is_non_escaping(stmt->var_type)) {
                const char *gname = top_var_decl_name(stmt);
                char msg[256];
                snprintf(msg, sizeof(msg), "reference type cannot be used in global variable '%s'",
                         gname ? gname : "");
                irgen_error_at(stmt, msg);
            }
        }
    }
}

#define G2_MAX_LOCALS 512

typedef struct {
    const char *locals[G2_MAX_LOCALS];
    int local_count;
    int unsafe_depth;
} G2Ctx;

static int g2_is_local(const G2Ctx *g, const char *name) {
    if (!name)
        return 0;
    for (int i = g->local_count - 1; i >= 0; i--) {
        if (strcmp(g->locals[i], name) == 0)
            return 1;
    }
    return 0;
}

static void g2_push_local(G2Ctx *g, const char *name) {
    if (!name || g->local_count >= G2_MAX_LOCALS)
        return;
    g->locals[g->local_count++] = name;
}

static void g2_check_ident(const G2Ctx *g, const ASTNode *n, const char *name) {
    if (!name || g->unsafe_depth >= 1)
        return;
    if (g2_is_local(g, name))
        return;
    if (name_in_list(g_extern_var_names, g_extern_var_count, name))
        return;
    int is_mut_global = 0;
    if (is_global_var(name) && !type_is_const(find_global_var_type(name)))
        is_mut_global = 1;
    else if (is_global_array(name) && !type_is_const(find_global_array_type(name)))
        is_mut_global = 1;
    if (is_mut_global) {
        char msg[256];
        snprintf(msg, sizeof(msg), "access to mutable global '%s' requires unsafe block", name);
        irgen_error_at(n, msg);
    }
}

static void g2_check_expr(const G2Ctx *g, const ASTNode *n) {
    if (!n)
        return;
    switch (n->type) {
    case AST_IDENT:
        g2_check_ident(g, n, n->value);
        return;
    case AST_ARRAY_ACCESS:
        g2_check_ident(g, n, n->array_access_name);
        g2_check_expr(g, n->array_access_index);
        return;
    case AST_BINARY:
        g2_check_expr(g, n->left);
        g2_check_expr(g, n->right);
        return;
    case AST_UNARY:
        g2_check_expr(g, n->unary_expr);
        return;
    case AST_CAST:
    case AST_QUESTION:
        g2_check_expr(g, n->expr);
        return;
    case AST_FUNC_CALL:
    case AST_ENUM_VARIANT:
        for (int i = 0; i < n->arg_count; i++)
            g2_check_expr(g, n->args[i]);
        return;
    case AST_FIELD_ACCESS:
        g2_check_expr(g, n->field_object);
        return;
    case AST_METHOD_CALL:
        g2_check_expr(g, n->receiver);
        for (int i = 0; i < n->arg_count; i++)
            g2_check_expr(g, n->args[i]);
        return;
    case AST_MATCH: {
        g2_check_expr(g, n->expr);
        G2Ctx arm_g;
        for (int i = 0; i < n->stmt_count; i++) {
            const ASTNode *arm = n->stmts[i];
            if (!arm)
                continue;
            arm_g = *g;
            if (arm->arg_count > 0 && arm->args) {
                for (int b = 0; b < arm->arg_count; b++) {
                    if (arm->args[b] && arm->args[b]->value)
                        g2_push_local(&arm_g, arm->args[b]->value);
                }
            }
            if (arm->expr)
                g2_check_expr(&arm_g, arm->expr);
        }
        return;
    }
    default:
        return;
    }
}

static void g2_check_stmt(G2Ctx *g, const ASTNode *n) {
    if (!n)
        return;
    switch (n->type) {
    case AST_BLOCK: {
        int saved_count = g->local_count;
        if (n->is_unsafe)
            g->unsafe_depth++;
        for (int i = 0; i < n->stmt_count; i++)
            g2_check_stmt(g, n->stmts[i]);
        if (n->is_unsafe)
            g->unsafe_depth--;
        g->local_count = saved_count;
        return;
    }
    case AST_VAR_DECL:
        g2_check_expr(g, n->var_init);
        g2_push_local(g, n->var_name);
        return;
    case AST_ARRAY_DECL:
        g2_push_local(g, n->array_name);
        return;
    case AST_ASSIGN:
        g2_check_ident(g, n, n->assign_name);
        g2_check_expr(g, n->assign_expr);
        return;
    case AST_ARRAY_ASSIGN:
        g2_check_ident(g, n, n->array_assign_name);
        g2_check_expr(g, n->array_index);
        g2_check_expr(g, n->array_assign_expr);
        return;
    case AST_FIELD_ASSIGN:
        g2_check_expr(g, n->field_object);
        g2_check_expr(g, n->field_value);
        return;
    case AST_DEREF_ASSIGN:
        g2_check_expr(g, n->deref_target);
        g2_check_expr(g, n->deref_value);
        return;
    case AST_RETURN:
    case AST_EXPR_STMT:
        g2_check_expr(g, n->expr);
        return;
    case AST_DEFER:
    case AST_ERRDEFER:
        g2_check_stmt(g, n->expr);
        return;
    case AST_IF:
        g2_check_expr(g, n->if_cond);
        g2_check_stmt(g, n->if_body);
        g2_check_stmt(g, n->else_body);
        return;
    case AST_WHILE:
        g2_check_expr(g, n->while_cond);
        g2_check_stmt(g, n->while_body);
        return;
    case AST_MATCH: {
        g2_check_expr(g, n->expr);
        for (int i = 0; i < n->stmt_count; i++) {
            const ASTNode *arm = n->stmts[i];
            if (!arm)
                continue;
            int saved = g->local_count;
            if (arm->arg_count > 0 && arm->args) {
                for (int b = 0; b < arm->arg_count; b++) {
                    if (arm->args[b] && arm->args[b]->value)
                        g2_push_local(g, arm->args[b]->value);
                }
            }
            if (arm->expr) {
                if (arm->expr->type == AST_BLOCK)
                    g2_check_stmt(g, arm->expr);
                else
                    g2_check_expr(g, arm->expr);
            }
            g->local_count = saved;
        }
        return;
    }
    default:
        return;
    }
}

static void check_g2_globals(const ASTNode *decl) {
    if (!decl || !decl->func_body)
        return;
    G2Ctx g;
    memset(&g, 0, sizeof(g));
    g.unsafe_depth = decl->is_unsafe ? 1 : 0;
    for (int i = 0; i < decl->param_count; i++) {
        if (decl->params && decl->params[i] && decl->params[i]->value)
            g2_push_local(&g, decl->params[i]->value);
    }
    g2_check_stmt(&g, decl->func_body);
}

/* ---- ADR-0060 M3b-1 / M3b-2: 函数内精简版 Polonius CFG/loan 数据流、XOR 独占、字段拆分、R1 与
 * linear 冻结 ---- */

#define BX_WORDS 4
#define BX_BITS_PER_WORD 30
#define BX_MAX_ORIGINS (BX_WORDS * BX_BITS_PER_WORD)
#define BX_MAX_PLACES 128
#define BX_MAX_FIELD_DEPTH 4
#define BX_MAX_LOANS 128
#define BX_MAX_POINTS 512
#define BX_MAX_EDGES 1024
#define BX_MAX_SCOPES 256
#define BX_MAX_CALL_DEPS 8
#define BX_MAX_CALL_ARGS 16

enum {
    BX_EV_NONE = 0,
    BX_EV_ISSUE = 1,
    BX_EV_ASSIGN_LOAN = 2,
    BX_EV_SUBSET = 3,
    BX_EV_KILL_ORIGIN = 4,
    BX_EV_USE_ORIGIN = 5,
    BX_EV_READ_PLACE = 6,
    BX_EV_WRITE_PLACE = 7,
    BX_EV_RETURN_ORIGIN = 8,
    BX_EV_CONSUME_LINEAR = 9,
    BX_EV_ADD_LOAN = 10,
    BX_EV_ADD_SUBSET = 11
};

enum { BX_RES_NONE = 0, BX_RES_LOAN = 1, BX_RES_ORIGIN = 2, BX_RES_CALL_DEPS = 3 };

typedef struct {
    const char *root;
    int depth;
    const char *fields[BX_MAX_FIELD_DEPTH];
} BxPlace;

typedef struct {
    int w[BX_WORDS];
} BxSet;

typedef struct {
    int kind;
    int id; /* loan_id or origin_id */
} BxRes;

typedef struct {
    int ev;
    int a; /* loan_id / place_id / dst_origin */
    int b; /* src_origin / is_mut */
    const ASTNode *node;
} BxPoint;

typedef struct {
    int from;
    int to;
} BxEdge;

typedef struct {
    int place_id;
    int is_mut;
    int issue_pt;
    const ASTNode *node;
} BxLoan;

typedef struct {
    const char *name;
    int origin_id;
} BxScope;

typedef struct {
    BxPlace places[BX_MAX_PLACES];
    int place_count;

    BxScope scopes[BX_MAX_SCOPES];
    int scope_count;
    int origin_count;
    unsigned char orig_is_linear[BX_MAX_ORIGINS];

    BxLoan loans[BX_MAX_LOANS];
    int loan_count;

    BxPoint points[BX_MAX_POINTS];
    int point_count;

    BxEdge edges[BX_MAX_EDGES];
    int edge_count;

    BxSet in_live[BX_MAX_POINTS];
    BxSet out_live[BX_MAX_POINTS];
    BxSet in_hold[BX_MAX_POINTS];
    BxSet out_hold[BX_MAX_POINTS];
    unsigned char reported[BX_MAX_POINTS];

    int call_dep_kinds[BX_MAX_CALL_DEPS];
    int call_dep_ids[BX_MAX_CALL_DEPS];
    int call_dep_count;

    int exit_pt;
    int break_pt;
    int continue_pt;
    int overflow;
} BxCtx;

static void bx_set_zero(BxSet *s) {
    for (int i = 0; i < BX_WORDS; i++)
        s->w[i] = 0;
}

static int bx_set_empty(const BxSet *s) {
    for (int i = 0; i < BX_WORDS; i++) {
        if (s->w[i] != 0)
            return 0;
    }
    return 1;
}

static int bx_set_has(const BxSet *s, int id) {
    if (id < 0 || id >= BX_MAX_ORIGINS)
        return 0;
    int wi = id / BX_BITS_PER_WORD;
    int bi = id % BX_BITS_PER_WORD;
    return (s->w[wi] & (1 << bi)) != 0;
}

static int bx_set_add(BxSet *s, int id) {
    if (id < 0 || id >= BX_MAX_ORIGINS)
        return 0;
    int wi = id / BX_BITS_PER_WORD;
    int bi = id % BX_BITS_PER_WORD;
    int mask = 1 << bi;
    if ((s->w[wi] & mask) != 0)
        return 0;
    s->w[wi] |= mask;
    return 1;
}

static void bx_set_clear(BxSet *s, int id) {
    if (id < 0 || id >= BX_MAX_ORIGINS)
        return;
    int wi = id / BX_BITS_PER_WORD;
    int bi = id % BX_BITS_PER_WORD;
    s->w[wi] &= ~(1 << bi);
}

static int bx_set_or_into(BxSet *dst, const BxSet *src) {
    int changed = 0;
    for (int i = 0; i < BX_WORDS; i++) {
        int nv = dst->w[i] | src->w[i];
        if (nv != dst->w[i]) {
            dst->w[i] = nv;
            changed = 1;
        }
    }
    return changed;
}

static void bx_set_and_into(BxSet *dst, const BxSet *src) {
    for (int i = 0; i < BX_WORDS; i++)
        dst->w[i] &= src->w[i];
}

static int bx_set_eq(const BxSet *a, const BxSet *b) {
    for (int i = 0; i < BX_WORDS; i++) {
        if (a->w[i] != b->w[i])
            return 0;
    }
    return 1;
}

static int bx_place_eq(const BxPlace *a, const BxPlace *b) {
    if (a->depth != b->depth)
        return 0;
    if (strcmp(a->root, b->root) != 0)
        return 0;
    for (int i = 0; i < a->depth; i++) {
        if (strcmp(a->fields[i], b->fields[i]) != 0)
            return 0;
    }
    return 1;
}

static int bx_places_overlap(const BxCtx *bx, int pid_a, int pid_b) {
    if (pid_a < 0 || pid_b < 0 || pid_a >= bx->place_count || pid_b >= bx->place_count)
        return 0;
    const BxPlace *a = &bx->places[pid_a];
    const BxPlace *b = &bx->places[pid_b];
    if (strcmp(a->root, b->root) != 0)
        return 0;
    int m = a->depth < b->depth ? a->depth : b->depth;
    for (int i = 0; i < m; i++) {
        if (strcmp(a->fields[i], b->fields[i]) != 0)
            return 0;
    }
    return 1;
}

static void bx_format_place(const BxPlace *p, char *buf, size_t cap) {
    size_t n = 0;
    n += (size_t)snprintf(buf, cap, "%s", p->root ? p->root : "");
    for (int i = 0; i < p->depth && n + 2 < cap; i++) {
        n += (size_t)snprintf(buf + n, cap - n, ".%s", p->fields[i]);
    }
}

static int bx_intern_place_ex(BxCtx *bx, const BxPlace *pl) {
    if (!pl->root || !pl->root[0])
        return -1;
    for (int i = 0; i < bx->place_count; i++) {
        if (bx_place_eq(&bx->places[i], pl))
            return i;
    }
    if (bx->place_count >= BX_MAX_PLACES) {
        bx->overflow = 1;
        return -1;
    }
    int id = bx->place_count++;
    bx->places[id] = *pl;
    return id;
}

static int bx_intern_place(BxCtx *bx, const char *name) {
    if (!name || !name[0])
        return -1;
    BxPlace pl;
    memset(&pl, 0, sizeof(pl));
    pl.root = name;
    pl.depth = 0;
    return bx_intern_place_ex(bx, &pl);
}

static int bx_extract_place(const ASTNode *n, BxPlace *out) {
    const char *rev[64];
    int rlen = 0;
    memset(out, 0, sizeof(*out));
    while (n) {
        if (n->type == AST_IDENT) {
            if (!n->value || !n->value[0])
                return 0;
            out->root = n->value;
            break;
        }
        if (n->type == AST_ARRAY_ACCESS) {
            if (!n->array_access_name || !n->array_access_name[0])
                return 0;
            /* 数组下标借用保守折叠至数组根路径 */
            out->root = n->array_access_name;
            rlen = 0;
            break;
        }
        if (n->type == AST_FIELD_ACCESS) {
            if (n->field_name && rlen < 64)
                rev[rlen++] = n->field_name;
            n = n->field_object;
            continue;
        }
        if (n->type == AST_CAST) {
            n = n->expr;
            continue;
        }
        return 0;
    }
    if (!out->root)
        return 0;
    int d = 0;
    for (int i = rlen - 1; i >= 0 && d < BX_MAX_FIELD_DEPTH; i--) {
        out->fields[d++] = rev[i];
    }
    out->depth = d;
    return 1;
}

static int bx_find_origin(const BxCtx *bx, const char *name) {
    if (!name || !name[0])
        return -1;
    for (int i = bx->scope_count - 1; i >= 0; i--) {
        if (strcmp(bx->scopes[i].name, name) == 0)
            return bx->scopes[i].origin_id;
    }
    return -1;
}

static int bx_new_origin(BxCtx *bx, const char *name, int is_linear) {
    if (!name || !name[0])
        return -1;
    if (bx->origin_count >= BX_MAX_ORIGINS || bx->scope_count >= BX_MAX_SCOPES) {
        bx->overflow = 1;
        return -1;
    }
    int oid = bx->origin_count++;
    bx->orig_is_linear[oid] = (unsigned char)(is_linear ? 1 : 0);
    bx->scopes[bx->scope_count].name = name;
    bx->scopes[bx->scope_count].origin_id = oid;
    bx->scope_count++;
    return oid;
}

static int bx_new_point(BxCtx *bx, int ev, int a, int b, const ASTNode *node) {
    if (bx->point_count >= BX_MAX_POINTS) {
        bx->overflow = 1;
        return -1;
    }
    int p = bx->point_count++;
    bx->points[p].ev = ev;
    bx->points[p].a = a;
    bx->points[p].b = b;
    bx->points[p].node = node;
    return p;
}

static void bx_add_edge(BxCtx *bx, int from, int to) {
    if (from < 0 || to < 0)
        return;
    if (bx->edge_count >= BX_MAX_EDGES) {
        bx->overflow = 1;
        return;
    }
    bx->edges[bx->edge_count].from = from;
    bx->edges[bx->edge_count].to = to;
    bx->edge_count++;
}

static int bx_emit(BxCtx *bx, int cur, int ev, int a, int b, const ASTNode *node) {
    if (cur < 0)
        return -1;
    int p = bx_new_point(bx, ev, a, b, node);
    bx_add_edge(bx, cur, p);
    return p;
}

static int bx_new_loan(BxCtx *bx, int place_id, int is_mut, int issue_pt, const ASTNode *node) {
    if (bx->loan_count >= BX_MAX_LOANS) {
        bx->overflow = 1;
        return -1;
    }
    int lid = bx->loan_count++;
    bx->loans[lid].place_id = place_id;
    bx->loans[lid].is_mut = is_mut;
    bx->loans[lid].issue_pt = issue_pt;
    bx->loans[lid].node = node;
    return lid;
}

static void bx_bind_res_to_origin(BxCtx *bx, int *cur, int oid, BxRes rhs, const ASTNode *node) {
    if (oid < 0)
        return;
    if (rhs.kind == BX_RES_LOAN) {
        int p = bx_emit(bx, *cur, BX_EV_ASSIGN_LOAN, oid, rhs.id, node);
        *cur = p;
        bx->loans[rhs.id].issue_pt = p;
    } else if (rhs.kind == BX_RES_ORIGIN) {
        *cur = bx_emit(bx, *cur, BX_EV_SUBSET, oid, rhs.id, node);
    } else if (rhs.kind == BX_RES_CALL_DEPS) {
        if (bx->call_dep_count == 1) {
            if (bx->call_dep_kinds[0] == BX_RES_LOAN) {
                int p = bx_emit(bx, *cur, BX_EV_ASSIGN_LOAN, oid, bx->call_dep_ids[0], node);
                *cur = p;
                bx->loans[bx->call_dep_ids[0]].issue_pt = p;
            } else {
                *cur = bx_emit(bx, *cur, BX_EV_SUBSET, oid, bx->call_dep_ids[0], node);
            }
        } else if (bx->call_dep_count > 1) {
            *cur = bx_emit(bx, *cur, BX_EV_KILL_ORIGIN, oid, 0, node);
            for (int i = 0; i < bx->call_dep_count; i++) {
                if (bx->call_dep_kinds[i] == BX_RES_LOAN) {
                    int p = bx_emit(bx, *cur, BX_EV_ADD_LOAN, oid, bx->call_dep_ids[i], node);
                    *cur = p;
                    bx->loans[bx->call_dep_ids[i]].issue_pt = p;
                } else {
                    *cur = bx_emit(bx, *cur, BX_EV_ADD_SUBSET, oid, bx->call_dep_ids[i], node);
                }
            }
        } else {
            *cur = bx_emit(bx, *cur, BX_EV_KILL_ORIGIN, oid, 0, node);
        }
    } else {
        *cur = bx_emit(bx, *cur, BX_EV_KILL_ORIGIN, oid, 0, node);
    }
}

static void bx_maybe_consume_linear(BxCtx *bx, int *cur, BxRes r, const ASTNode *node) {
    if (r.kind != BX_RES_ORIGIN || r.id < 0 || r.id >= bx->origin_count)
        return;
    if (!bx->orig_is_linear[r.id] || !node)
        return;
    if (node->type == AST_IDENT && node->value) {
        int pid = bx_intern_place(bx, node->value);
        if (pid >= 0)
            *cur = bx_emit(bx, *cur, BX_EV_CONSUME_LINEAR, pid, 0, node);
    }
}

static int bx_expr_has_borrow(const ASTNode *n) {
    if (!n)
        return 0;
    if (n->type == AST_UNARY && n->unary_op &&
        (strcmp(n->unary_op, "borrow") == 0 || strcmp(n->unary_op, "borrow_mut") == 0))
        return 1;
    switch (n->type) {
    case AST_BINARY:
        return bx_expr_has_borrow(n->left) || bx_expr_has_borrow(n->right);
    case AST_UNARY:
        return bx_expr_has_borrow(n->unary_expr);
    case AST_CAST:
    case AST_QUESTION:
    case AST_RETURN:
    case AST_EXPR_STMT:
        return bx_expr_has_borrow(n->expr);
    case AST_VAR_DECL:
        return bx_expr_has_borrow(n->var_init);
    case AST_ASSIGN:
        return bx_expr_has_borrow(n->assign_expr);
    case AST_ARRAY_ASSIGN:
        return bx_expr_has_borrow(n->array_index) || bx_expr_has_borrow(n->array_assign_expr);
    case AST_ARRAY_ACCESS:
        return bx_expr_has_borrow(n->array_access_index);
    case AST_FIELD_ACCESS:
        return bx_expr_has_borrow(n->field_object);
    case AST_FIELD_ASSIGN:
        return bx_expr_has_borrow(n->field_object) || bx_expr_has_borrow(n->field_value);
    case AST_DEREF_ASSIGN:
        return bx_expr_has_borrow(n->deref_target) || bx_expr_has_borrow(n->deref_value);
    case AST_BLOCK:
        for (int i = 0; i < n->stmt_count; i++) {
            if (bx_expr_has_borrow(n->stmts[i]))
                return 1;
        }
        return 0;
    case AST_IF:
        return bx_expr_has_borrow(n->if_cond) || bx_expr_has_borrow(n->if_body) ||
               bx_expr_has_borrow(n->else_body);
    case AST_WHILE:
        return bx_expr_has_borrow(n->while_cond) || bx_expr_has_borrow(n->while_body);
    case AST_MATCH:
        if (bx_expr_has_borrow(n->expr))
            return 1;
        for (int i = 0; i < n->stmt_count; i++) {
            if (n->stmts[i] && bx_expr_has_borrow(n->stmts[i]->expr))
                return 1;
        }
        return 0;
    case AST_FUNC_CALL:
    case AST_ENUM_VARIANT:
        for (int i = 0; i < n->arg_count; i++) {
            if (bx_expr_has_borrow(n->args[i]))
                return 1;
        }
        return 0;
    case AST_METHOD_CALL:
        if (bx_expr_has_borrow(n->receiver))
            return 1;
        for (int i = 0; i < n->arg_count; i++) {
            if (bx_expr_has_borrow(n->args[i]))
                return 1;
        }
        return 0;
    default:
        return 0;
    }
}

static void bx_check_call_aliasing(BxCtx *bx, const int *place_ids, const int *is_muts,
                                   const ASTNode *const *nodes, int count) {
    char pbuf[128];
    char msg[256];
    for (int i = 0; i < count; i++) {
        for (int j = i + 1; j < count; j++) {
            if (!bx_places_overlap(bx, place_ids[i], place_ids[j]))
                continue;
            if (!is_muts[i] && !is_muts[j])
                continue;
            bx_format_place(&bx->places[place_ids[i]], pbuf, sizeof(pbuf));
            if (is_muts[j]) {
                snprintf(msg, sizeof(msg),
                         "cannot mutably borrow '%s' while it is already borrowed", pbuf);
                irgen_error_at(nodes[j], msg);
            } else {
                snprintf(msg, sizeof(msg),
                         "cannot immutably borrow '%s' while it is mutably borrowed", pbuf);
                irgen_error_at(nodes[j], msg);
            }
        }
    }
}

static BxRes bx_build_expr(BxCtx *bx, int *cur, const ASTNode *n) {
    BxRes none = {BX_RES_NONE, -1};
    if (!n || *cur < 0 || bx->overflow)
        return none;
    switch (n->type) {
    case AST_IDENT: {
        int oid = bx_find_origin(bx, n->value);
        int pid = bx_intern_place(bx, n->value);
        if (pid >= 0)
            *cur = bx_emit(bx, *cur, BX_EV_READ_PLACE, pid, 0, n);
        if (oid >= 0) {
            BxRes r = {BX_RES_ORIGIN, oid};
            return r;
        }
        return none;
    }
    case AST_ARRAY_ACCESS: {
        bx_build_expr(bx, cur, n->array_access_index);
        int pid = bx_intern_place(bx, n->array_access_name);
        if (pid >= 0)
            *cur = bx_emit(bx, *cur, BX_EV_READ_PLACE, pid, 0, n);
        return none;
    }
    case AST_FIELD_ACCESS: {
        BxPlace pl;
        if (bx_extract_place(n, &pl)) {
            int pid = bx_intern_place_ex(bx, &pl);
            if (pid >= 0)
                *cur = bx_emit(bx, *cur, BX_EV_READ_PLACE, pid, 0, n);
            int oid = bx_find_origin(bx, pl.root);
            if (oid >= 0)
                *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, oid, 0, n);
            return none;
        }
        BxRes obj = bx_build_expr(bx, cur, n->field_object);
        if (obj.kind == BX_RES_ORIGIN)
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, obj.id, 0, n);
        return none;
    }
    case AST_UNARY: {
        if (n->unary_op &&
            (strcmp(n->unary_op, "borrow") == 0 || strcmp(n->unary_op, "borrow_mut") == 0)) {
            int is_mut = (strcmp(n->unary_op, "borrow_mut") == 0) ? 1 : 0;
            const ASTNode *target = n->unary_expr;
            if (target && target->type == AST_ARRAY_ACCESS)
                bx_build_expr(bx, cur, target->array_access_index);
            BxPlace pl;
            if (!bx_extract_place(target, &pl))
                return none;
            int pid = bx_intern_place_ex(bx, &pl);
            if (pid < 0)
                return none;
            int p = bx_new_point(bx, BX_EV_ISSUE, pid, is_mut, n);
            bx_add_edge(bx, *cur, p);
            *cur = p;
            int lid = bx_new_loan(bx, pid, is_mut, p, n);
            if (lid >= 0) {
                BxRes r = {BX_RES_LOAN, lid};
                return r;
            }
            return none;
        }
        BxRes inner = bx_build_expr(bx, cur, n->unary_expr);
        if (n->unary_op && strcmp(n->unary_op, "dereference") == 0 && inner.kind == BX_RES_ORIGIN) {
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, inner.id, 0, n);
        }
        return none;
    }
    case AST_BINARY: {
        BxRes lr = bx_build_expr(bx, cur, n->left);
        if (lr.kind == BX_RES_ORIGIN)
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, lr.id, 0, n->left);
        BxRes rr = bx_build_expr(bx, cur, n->right);
        if (rr.kind == BX_RES_ORIGIN)
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, rr.id, 0, n->right);
        return none;
    }
    case AST_CAST:
        return bx_build_expr(bx, cur, n->expr);
    case AST_QUESTION: {
        BxRes r = bx_build_expr(bx, cur, n->expr);
        if (r.kind == BX_RES_ORIGIN)
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, r.id, 0, n->expr);
        return none;
    }
    case AST_FUNC_CALL:
    case AST_METHOD_CALL:
    case AST_ENUM_VARIANT: {
        int alias_pids[BX_MAX_CALL_ARGS];
        int alias_muts[BX_MAX_CALL_ARGS];
        const ASTNode *alias_nodes[BX_MAX_CALL_ARGS];
        int alias_cnt = 0;

        int dep_kinds[BX_MAX_CALL_DEPS];
        int dep_ids[BX_MAX_CALL_DEPS];
        int dep_cnt = 0;

        if (n->type == AST_METHOD_CALL) {
            BxRes rr = bx_build_expr(bx, cur, n->receiver);
            if (rr.kind == BX_RES_LOAN && alias_cnt < BX_MAX_CALL_ARGS) {
                alias_pids[alias_cnt] = bx->loans[rr.id].place_id;
                alias_muts[alias_cnt] = bx->loans[rr.id].is_mut;
                alias_nodes[alias_cnt] = n->receiver;
                alias_cnt++;
            }
            if ((rr.kind == BX_RES_LOAN || rr.kind == BX_RES_ORIGIN) &&
                dep_cnt < BX_MAX_CALL_DEPS) {
                dep_kinds[dep_cnt] = rr.kind;
                dep_ids[dep_cnt] = rr.id;
                dep_cnt++;
            }
            if (rr.kind == BX_RES_ORIGIN)
                *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, rr.id, 0, n->receiver);
        }
        for (int i = 0; i < n->arg_count; i++) {
            BxRes ar = bx_build_expr(bx, cur, n->args[i]);
            if (ar.kind == BX_RES_LOAN && alias_cnt < BX_MAX_CALL_ARGS) {
                alias_pids[alias_cnt] = bx->loans[ar.id].place_id;
                alias_muts[alias_cnt] = bx->loans[ar.id].is_mut;
                alias_nodes[alias_cnt] = n->args[i];
                alias_cnt++;
            }
            if ((ar.kind == BX_RES_LOAN || ar.kind == BX_RES_ORIGIN) &&
                dep_cnt < BX_MAX_CALL_DEPS) {
                dep_kinds[dep_cnt] = ar.kind;
                dep_ids[dep_cnt] = ar.id;
                dep_cnt++;
            }
            if (ar.kind == BX_RES_ORIGIN) {
                *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, ar.id, 0, n->args[i]);
                bx_maybe_consume_linear(bx, cur, ar, n->args[i]);
            }
        }
        if (alias_cnt >= 2)
            bx_check_call_aliasing(bx, alias_pids, alias_muts, alias_nodes, alias_cnt);
        if (dep_cnt > 0) {
            bx->call_dep_count = dep_cnt;
            for (int i = 0; i < dep_cnt; i++) {
                bx->call_dep_kinds[i] = dep_kinds[i];
                bx->call_dep_ids[i] = dep_ids[i];
            }
            BxRes cr = {BX_RES_CALL_DEPS, dep_cnt};
            return cr;
        }
        return none;
    }
    default:
        return none;
    }
}

static void bx_build_stmt(BxCtx *bx, int *cur, const ASTNode *n) {
    if (!n || *cur < 0 || bx->overflow)
        return;
    switch (n->type) {
    case AST_BLOCK: {
        int saved_scope = bx->scope_count;
        for (int i = 0; i < n->stmt_count; i++) {
            if (*cur < 0)
                break;
            bx_build_stmt(bx, cur, n->stmts[i]);
        }
        bx->scope_count = saved_scope;
        return;
    }
    case AST_VAR_DECL: {
        BxRes init = bx_build_expr(bx, cur, n->var_init);
        if (init.kind == BX_RES_ORIGIN)
            bx_maybe_consume_linear(bx, cur, init, n->var_init);
        int is_lin = ir_type_is_linear(n->var_type);
        int oid = bx_new_origin(bx, n->var_name, is_lin);
        if (oid >= 0 && n->var_init)
            bx_bind_res_to_origin(bx, cur, oid, init, n);
        return;
    }
    case AST_ARRAY_DECL:
        bx_new_origin(bx, n->array_name, 0);
        return;
    case AST_ASSIGN: {
        BxRes rhs = bx_build_expr(bx, cur, n->assign_expr);
        if (rhs.kind == BX_RES_ORIGIN)
            bx_maybe_consume_linear(bx, cur, rhs, n->assign_expr);
        int pid = bx_intern_place(bx, n->assign_name);
        if (pid >= 0)
            *cur = bx_emit(bx, *cur, BX_EV_WRITE_PLACE, pid, 0, n);
        int oid = bx_find_origin(bx, n->assign_name);
        if (oid >= 0)
            bx_bind_res_to_origin(bx, cur, oid, rhs, n);
        return;
    }
    case AST_ARRAY_ASSIGN: {
        bx_build_expr(bx, cur, n->array_index);
        BxRes rhs = bx_build_expr(bx, cur, n->array_assign_expr);
        if (rhs.kind == BX_RES_ORIGIN) {
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, rhs.id, 0, n->array_assign_expr);
            bx_maybe_consume_linear(bx, cur, rhs, n->array_assign_expr);
        }
        int pid = bx_intern_place(bx, n->array_assign_name);
        if (pid >= 0)
            *cur = bx_emit(bx, *cur, BX_EV_WRITE_PLACE, pid, 0, n);
        return;
    }
    case AST_FIELD_ASSIGN: {
        BxRes rhs = bx_build_expr(bx, cur, n->field_value);
        if (rhs.kind == BX_RES_ORIGIN) {
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, rhs.id, 0, n->field_value);
            bx_maybe_consume_linear(bx, cur, rhs, n->field_value);
        }
        BxPlace pl;
        if (bx_extract_place(n->field_object, &pl)) {
            if (n->field_name && pl.depth < BX_MAX_FIELD_DEPTH)
                pl.fields[pl.depth++] = n->field_name;
            int pid = bx_intern_place_ex(bx, &pl);
            if (pid >= 0)
                *cur = bx_emit(bx, *cur, BX_EV_WRITE_PLACE, pid, 0, n);
        } else {
            BxRes obj = bx_build_expr(bx, cur, n->field_object);
            if (obj.kind == BX_RES_ORIGIN)
                *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, obj.id, 0, n->field_object);
        }
        return;
    }
    case AST_DEREF_ASSIGN: {
        BxRes rhs = bx_build_expr(bx, cur, n->deref_value);
        if (rhs.kind == BX_RES_ORIGIN) {
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, rhs.id, 0, n->deref_value);
            bx_maybe_consume_linear(bx, cur, rhs, n->deref_value);
        }
        BxRes tgt = bx_build_expr(bx, cur, n->deref_target);
        if (tgt.kind == BX_RES_ORIGIN)
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, tgt.id, 0, n->deref_target);
        return;
    }
    case AST_EXPR_STMT: {
        BxRes r = bx_build_expr(bx, cur, n->expr);
        if (r.kind == BX_RES_ORIGIN)
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, r.id, 0, n->expr);
        return;
    }
    case AST_RETURN: {
        BxRes r = bx_build_expr(bx, cur, n->expr);
        if (r.kind == BX_RES_ORIGIN) {
            bx_maybe_consume_linear(bx, cur, r, n->expr);
            *cur = bx_emit(bx, *cur, BX_EV_RETURN_ORIGIN, r.id, 0, n);
        }
        bx_add_edge(bx, *cur, bx->exit_pt);
        *cur = -1;
        return;
    }
    case AST_BREAK:
        if (bx->break_pt >= 0)
            bx_add_edge(bx, *cur, bx->break_pt);
        *cur = -1;
        return;
    case AST_CONTINUE:
        if (bx->continue_pt >= 0)
            bx_add_edge(bx, *cur, bx->continue_pt);
        *cur = -1;
        return;
    case AST_IF: {
        BxRes cr = bx_build_expr(bx, cur, n->if_cond);
        if (cr.kind == BX_RES_ORIGIN)
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, cr.id, 0, n->if_cond);
        int branch_pt = *cur;
        int join_pt = bx_new_point(bx, BX_EV_NONE, 0, 0, n);
        int then_cur = bx_new_point(bx, BX_EV_NONE, 0, 0, n);
        bx_add_edge(bx, branch_pt, then_cur);
        bx_build_stmt(bx, &then_cur, n->if_body);
        if (then_cur >= 0)
            bx_add_edge(bx, then_cur, join_pt);
        if (n->else_body) {
            int else_cur = bx_new_point(bx, BX_EV_NONE, 0, 0, n);
            bx_add_edge(bx, branch_pt, else_cur);
            bx_build_stmt(bx, &else_cur, n->else_body);
            if (else_cur >= 0)
                bx_add_edge(bx, else_cur, join_pt);
        } else {
            bx_add_edge(bx, branch_pt, join_pt);
        }
        *cur = join_pt;
        return;
    }
    case AST_WHILE: {
        int cond_entry = bx_new_point(bx, BX_EV_NONE, 0, 0, n);
        int after_pt = bx_new_point(bx, BX_EV_NONE, 0, 0, n);
        bx_add_edge(bx, *cur, cond_entry);
        int cond_cur = cond_entry;
        BxRes cr = bx_build_expr(bx, &cond_cur, n->while_cond);
        if (cr.kind == BX_RES_ORIGIN)
            cond_cur = bx_emit(bx, cond_cur, BX_EV_USE_ORIGIN, cr.id, 0, n->while_cond);
        bx_add_edge(bx, cond_cur, after_pt);
        int body_cur = bx_new_point(bx, BX_EV_NONE, 0, 0, n);
        bx_add_edge(bx, cond_cur, body_cur);
        int saved_break = bx->break_pt;
        int saved_cont = bx->continue_pt;
        bx->break_pt = after_pt;
        bx->continue_pt = cond_entry;
        bx_build_stmt(bx, &body_cur, n->while_body);
        bx->break_pt = saved_break;
        bx->continue_pt = saved_cont;
        if (body_cur >= 0)
            bx_add_edge(bx, body_cur, cond_entry);
        *cur = after_pt;
        return;
    }
    case AST_MATCH: {
        BxRes sr = bx_build_expr(bx, cur, n->expr);
        if (sr.kind == BX_RES_ORIGIN)
            *cur = bx_emit(bx, *cur, BX_EV_USE_ORIGIN, sr.id, 0, n->expr);
        int branch_pt = *cur;
        int join_pt = bx_new_point(bx, BX_EV_NONE, 0, 0, n);
        for (int i = 0; i < n->stmt_count; i++) {
            const ASTNode *arm = n->stmts[i];
            if (!arm)
                continue;
            int saved_scope = bx->scope_count;
            if (arm->arg_count > 0 && arm->args) {
                for (int b = 0; b < arm->arg_count; b++) {
                    if (arm->args[b] && arm->args[b]->value)
                        bx_new_origin(bx, arm->args[b]->value, 0);
                }
            }
            int arm_cur = bx_new_point(bx, BX_EV_NONE, 0, 0, arm);
            bx_add_edge(bx, branch_pt, arm_cur);
            if (arm->expr) {
                if (arm->expr->type == AST_BLOCK)
                    bx_build_stmt(bx, &arm_cur, arm->expr);
                else {
                    BxRes ar = bx_build_expr(bx, &arm_cur, arm->expr);
                    if (ar.kind == BX_RES_ORIGIN)
                        arm_cur = bx_emit(bx, arm_cur, BX_EV_USE_ORIGIN, ar.id, 0, arm->expr);
                }
            }
            if (arm_cur >= 0)
                bx_add_edge(bx, arm_cur, join_pt);
            bx->scope_count = saved_scope;
        }
        *cur = join_pt;
        return;
    }
    case AST_DEFER:
    case AST_ERRDEFER:
        return;
    default:
        return;
    }
}

static void bx_report_conflict(BxCtx *bx, int p, const BxLoan *loan) {
    if (bx->reported[p])
        return;
    const BxPoint *pt = &bx->points[p];
    if (!bx_places_overlap(bx, pt->a, loan->place_id))
        return;
    char pname[128];
    bx_format_place(&bx->places[loan->place_id], pname, sizeof(pname));
    char msg[256];
    if (pt->ev == BX_EV_ISSUE) {
        if (pt->b == 1) {
            snprintf(msg, sizeof(msg), "cannot mutably borrow '%s' while it is already borrowed",
                     pname);
            bx->reported[p] = 1;
            irgen_error_at(pt->node, msg);
        } else if (loan->is_mut) {
            snprintf(msg, sizeof(msg), "cannot immutably borrow '%s' while it is mutably borrowed",
                     pname);
            bx->reported[p] = 1;
            irgen_error_at(pt->node, msg);
        }
    } else if (pt->ev == BX_EV_READ_PLACE && loan->is_mut) {
        snprintf(msg, sizeof(msg), "cannot access '%s' while it is mutably borrowed", pname);
        bx->reported[p] = 1;
        irgen_error_at(pt->node, msg);
    } else if (pt->ev == BX_EV_WRITE_PLACE) {
        snprintf(msg, sizeof(msg), "cannot assign to '%s' while it is borrowed", pname);
        bx->reported[p] = 1;
        irgen_error_at(pt->node, msg);
    } else if (pt->ev == BX_EV_CONSUME_LINEAR) {
        snprintf(msg, sizeof(msg), "cannot consume linear variable '%s' while it is borrowed",
                 bx->places[pt->a].root);
        bx->reported[p] = 1;
        irgen_error_at(pt->node, msg);
    }
}

static void check_borrow_xor(const ASTNode *decl) {
    if (!decl || !decl->func_body)
        return;

    /* R1：返回引用必须至少有一个引用形参；安全函数返回 Slice/Str 视图须至少有一个引用/视图形参 */
    if (ir_type_is_ref_any(decl->func_ret_type)) {
        int has_ref_param = 0;
        for (int i = 0; i < decl->param_count; i++) {
            if (decl->param_types && ir_type_is_ref_any(decl->param_types[i])) {
                has_ref_param = 1;
                break;
            }
        }
        if (!has_ref_param) {
            irgen_error_at(decl, "cannot return reference without an input reference parameter");
            return;
        }
    } else if (!decl->is_unsafe && ir_type_is_view(decl->func_ret_type)) {
        int has_view_param = 0;
        for (int i = 0; i < decl->param_count; i++) {
            if (decl->param_types && ir_type_is_non_escaping(decl->param_types[i])) {
                has_view_param = 1;
                break;
            }
        }
        if (!has_view_param) {
            irgen_error_at(decl, "cannot return reference without an input reference parameter");
            return;
        }
    }

    if (!bx_expr_has_borrow(decl->func_body))
        return;

    BxCtx *bx = (BxCtx *)calloc(1, sizeof(BxCtx));
    if (!bx)
        return;
    bx->break_pt = -1;
    bx->continue_pt = -1;
    bx->exit_pt = bx_new_point(bx, BX_EV_NONE, 0, 0, decl);
    int entry_pt = bx_new_point(bx, BX_EV_NONE, 0, 0, decl);
    for (int i = 0; i < decl->param_count; i++) {
        if (decl->params && decl->params[i] && decl->params[i]->value) {
            int is_lin = (decl->param_types && ir_type_is_linear(decl->param_types[i]));
            bx_new_origin(bx, decl->params[i]->value, is_lin);
        }
    }
    int cur = entry_pt;
    bx_build_stmt(bx, &cur, decl->func_body);
    if (cur >= 0)
        bx_add_edge(bx, cur, bx->exit_pt);

    if (bx->overflow || bx->loan_count == 0) {
        free(bx);
        return;
    }

    /* 1. 后向数据流：计算每个程序点入口/出口的活跃 origin 集合 */
    int changed = 1;
    while (changed) {
        changed = 0;
        for (int e = 0; e < bx->edge_count; e++) {
            int u = bx->edges[e].from;
            int v = bx->edges[e].to;
            if (bx_set_or_into(&bx->out_live[u], &bx->in_live[v]))
                changed = 1;
        }
        for (int p = 0; p < bx->point_count; p++) {
            BxSet nv = bx->out_live[p];
            const BxPoint *pt = &bx->points[p];
            if (pt->ev == BX_EV_KILL_ORIGIN || pt->ev == BX_EV_ASSIGN_LOAN) {
                bx_set_clear(&nv, pt->a);
            } else if (pt->ev == BX_EV_SUBSET) {
                int dst_live = bx_set_has(&bx->out_live[p], pt->a);
                bx_set_clear(&nv, pt->a);
                if (dst_live)
                    bx_set_add(&nv, pt->b);
            } else if (pt->ev == BX_EV_ADD_SUBSET) {
                if (bx_set_has(&bx->out_live[p], pt->a))
                    bx_set_add(&nv, pt->b);
            } else if (pt->ev == BX_EV_USE_ORIGIN || pt->ev == BX_EV_RETURN_ORIGIN) {
                bx_set_add(&nv, pt->a);
            }
            if (!bx_set_eq(&nv, &bx->in_live[p])) {
                bx->in_live[p] = nv;
                changed = 1;
            }
        }
    }

    /* 2. 逐 loan 前向传播（经 backward liveness 预掩码单调过滤）并检测 XOR 冲突 */
    for (int lid = 0; lid < bx->loan_count; lid++) {
        const BxLoan *loan = &bx->loans[lid];
        int ip = loan->issue_pt;
        if (ip < 0 ||
            (bx->points[ip].ev != BX_EV_ASSIGN_LOAN && bx->points[ip].ev != BX_EV_ADD_LOAN))
            continue;
        int init_o = bx->points[ip].a;
        for (int p = 0; p < bx->point_count; p++) {
            bx_set_zero(&bx->in_hold[p]);
            bx_set_zero(&bx->out_hold[p]);
        }
        if (bx_set_has(&bx->out_live[ip], init_o))
            bx_set_add(&bx->out_hold[ip], init_o);
        if (bx_set_empty(&bx->out_hold[ip]))
            continue;

        changed = 1;
        while (changed) {
            changed = 0;
            for (int e = 0; e < bx->edge_count; e++) {
                int u = bx->edges[e].from;
                int v = bx->edges[e].to;
                BxSet masked = bx->out_hold[u];
                bx_set_and_into(&masked, &bx->in_live[v]);
                if (bx_set_or_into(&bx->in_hold[v], &masked))
                    changed = 1;
            }
            for (int p = 0; p < bx->point_count; p++) {
                BxSet cur_s = bx->in_hold[p];
                const BxPoint *pt = &bx->points[p];
                if (pt->ev == BX_EV_KILL_ORIGIN) {
                    bx_set_clear(&cur_s, pt->a);
                } else if (pt->ev == BX_EV_ASSIGN_LOAN) {
                    if (pt->b == lid)
                        bx_set_add(&cur_s, pt->a);
                    else
                        bx_set_clear(&cur_s, pt->a);
                } else if (pt->ev == BX_EV_ADD_LOAN) {
                    if (pt->b == lid)
                        bx_set_add(&cur_s, pt->a);
                } else if (pt->ev == BX_EV_SUBSET) {
                    if (bx_set_has(&cur_s, pt->b))
                        bx_set_add(&cur_s, pt->a);
                    else
                        bx_set_clear(&cur_s, pt->a);
                } else if (pt->ev == BX_EV_ADD_SUBSET) {
                    if (bx_set_has(&cur_s, pt->b))
                        bx_set_add(&cur_s, pt->a);
                }
                bx_set_and_into(&cur_s, &bx->out_live[p]);
                if (!bx_set_eq(&cur_s, &bx->out_hold[p])) {
                    bx->out_hold[p] = cur_s;
                    changed = 1;
                }
            }
        }

        for (int p = 0; p < bx->point_count; p++) {
            if (p != ip && !bx_set_empty(&bx->in_hold[p]))
                bx_report_conflict(bx, p, loan);
        }
    }

    free(bx);
}

/* ---- 函数降级 ---- */

static int g_label_seed = 0;

/* 输入文件在合并后程序中的起始语句下标（-1 表示全部视为输入）；
 * 仅用于标记 IrFunc/IrGlobal 的 from_input（--ir 调试输出过滤）。 */
static int g_user_stmt_start = -1;

static int stmt_contains_break(const ASTNode *s) {
    if (!s)
        return 0;
    if (s->type == AST_BREAK)
        return 1;
    if (s->type == AST_WHILE)
        return 0; /* break inside nested loop only breaks inner loop */
    if (s->type == AST_BLOCK) {
        for (int i = 0; i < s->stmt_count; i++) {
            if (stmt_contains_break(s->stmts[i]))
                return 1;
        }
        return 0;
    }
    if (s->type == AST_IF) {
        return stmt_contains_break(s->if_body) || stmt_contains_break(s->else_body);
    }
    return 0;
}

static int stmt_contains_return(const ASTNode *s) {
    if (!s)
        return 0;
    if (s->type == AST_RETURN)
        return 1;
    if (s->type == AST_BLOCK) {
        for (int i = 0; i < s->stmt_count; i++) {
            if (stmt_contains_return(s->stmts[i]))
                return 1;
        }
        return 0;
    }
    if (s->type == AST_IF)
        return stmt_contains_return(s->if_body) || stmt_contains_return(s->else_body);
    if (s->type == AST_WHILE)
        return stmt_contains_return(s->while_body);
    return 0;
}

static int cond_is_const_true(const ASTNode *c) {
    if (!c)
        return 0;
    if ((c->type == AST_NUMBER || c->type == AST_IDENT) && c->value)
        return strcmp(c->value, "1") == 0 || strcmp(c->value, "true") == 0;
    return 0;
}

static int stmt_always_diverges(GenCtx *cx, const ASTNode *s) {
    if (!s)
        return 0;
    if (s->type == AST_EXPR_STMT && s->expr)
        return expr_type_cx(cx, s->expr) == TYPE_NEVER;
    if (s->type == AST_BLOCK) {
        for (int i = 0; i < s->stmt_count; i++) {
            if (stmt_always_diverges(cx, s->stmts[i]))
                return 1;
        }
        return 0;
    }
    if (s->type == AST_WHILE) {
        if (cond_is_const_true(s->while_cond) && !stmt_contains_break(s->while_body))
            return 1;
        return 0;
    }
    if (s->type == AST_IF) {
        if (!s->else_body)
            return 0;
        return stmt_always_diverges(cx, s->if_body) && stmt_always_diverges(cx, s->else_body);
    }
    return 0;
}

static void lower_function(ASTNode *decl, int from_input) {
    check_local_escape(decl);
    check_definite_init(decl);
    check_g2_globals(decl);
    check_borrow_xor(decl);
    IrFunc *fn = ir_new_func(P);
    fn->next_label = g_label_seed;
    fn->from_input = from_input;
    fn->is_from_lib = decl->is_from_lib;
    fn->name = safe_strdup(decl->func_name);
    FunctionSymbol *symbol = function_symbol_for_decl(decl);
    fn->sym_overloaded = (symbol && symbol->overload_count > 1) ? 1 : 0;
    fn->sym_overload_index = symbol ? symbol->overload_index : 0;
    fn->sym_is_user = is_user_func(decl->func_name);
    fn->sym_plain_extern = (decl->type == AST_EXTERN_DECL && decl->is_extern_decl == 1) ? 1 : 0;
    fn->is_exported = decl->is_exported;
    fn->is_naked = decl->is_naked;
    fn->is_interrupt = decl->is_interrupt;
    fn->is_panic_handler = decl->is_panic_handler;
    fn->export_name = decl->export_name ? safe_strdup(decl->export_name) : NULL;
    fn->section = decl->section_name ? safe_strdup(decl->section_name) : NULL;
    fn->call_abi = decl->call_abi;
    /* #[panic_handler] 的 unsafe/签名校验在 resolve_panic_handler 里按符号做一次。 */
    if (decl->is_naked && !decl->is_unsafe)
        irgen_error_at(decl, "'#[naked]' function must be declared 'unsafe function'");
    if (decl->is_interrupt && !decl->is_unsafe)
        irgen_error_at(decl, "'#[interrupt]' function must be declared 'unsafe function'");

    const char *ret_agg = type_aggregate_name(decl->func_ret_type);
    fn->ret_type = decl->func_ret_type;
    fn->is_void = (decl->func_ret_type == TYPE_VOID || decl->func_ret_type == TYPE_UNIT ||
                   decl->func_ret_type == TYPE_NEVER);
    fn->sret = (type_is_struct(decl->func_ret_type) && ret_agg && ret_agg[0]) ||
               (payload_enum_lookup(decl->func_ret_type, ret_agg) != NULL);
    fn->sret_name = fn->sret ? "__sret" : NULL;

    if (decl->param_count > 0) {
        fn->params = (IrParam *)malloc(sizeof(IrParam) * decl->param_count);
        fn->param_count = decl->param_count;
    }

    GenCtx cx;
    genctx_init(&cx, fn);
    cx.ret_type = decl->func_ret_type;
    cx.unsafe_depth = decl->is_unsafe ? 1 : 0;
    if (ret_agg)
        snprintf(cx.ret_struct, sizeof(cx.ret_struct), "%s", ret_agg);

    /* SSA 双发射：仅对输入文件且非库模块的受控子集（整型返回、有函数体）开启，未开启时零影响。 */
    if (g_build_ssa && from_input && !decl->is_from_lib && decl->func_body &&
        ssa_scalar_ok(decl->func_ret_type)) {
        cx.ssa_on = 1;
        cx.ssa_next_block_id = 1;
        SsaFunc *sf = ssa_program_add_func(g_ssa_prog, decl->func_name, decl->func_ret_type);
        sf->sym_overload_index = fn->sym_overload_index;
        sf->sym_overloaded = fn->sym_overloaded;
        cx.ssa_func = sf;
        cx.ssa_cur = ssa_func_add_block(sf, 0);
        if (fn->sret) {
            SsaValue sret_v =
                ssa_block_add_param(g_ssa_prog, cx.ssa_cur, "__sret", type_make_pointer(TYPE_VOID));
            ssa_env_set(&cx, "__sret", sret_v);
        }
    }

    for (int i = 0; i < decl->param_count; i++) {
        VarType pt = decl->param_types[i];
        const char *param_struct =
            (decl->owner_class && i == 0) ? decl->owner_class : type_agg_name_deep(pt);
        int is_array = decl->is_array_param && decl->is_array_param[i];
        int is_string = pt == TYPE_STRING || pt == TYPE_STR;

        fn->params[i].name = safe_strdup(decl->params[i]->value);
        fn->params[i].type = pt;
        fn->params[i].is_array = is_array;

        gen_add_local_ex(&cx, decl->params[i]->value, pt, param_struct, is_array, is_array,
                         is_string, 0, 0);

        if (cx.ssa_on) {
            if (is_array) {
                /* TC-0384：数组形参在 SSA 中按指针形参建 entry block param，
                 * 由 x64_ssa_func_supported (fn->params[i].is_array) 安全回退到 x64_ir */
                VarType ssa_pt = type_make_pointer(pt);
                SsaValue pv =
                    ssa_block_add_param(g_ssa_prog, cx.ssa_cur, decl->params[i]->value, ssa_pt);
                pv.is_array = 1;
                pv.is_param = 1;
                ssa_env_set(&cx, decl->params[i]->value, pv);
            } else if (ssa_scalar_ok(pt)) {
                SsaValue pv =
                    ssa_block_add_param(g_ssa_prog, cx.ssa_cur, decl->params[i]->value, pt);
                if (type_is_mref(pt)) {
                    pv.is_noalias = 1;
                    cx.ssa_cur->params[cx.ssa_cur->param_count - 1].is_noalias = 1;
                }
                ssa_env_set(&cx, decl->params[i]->value, pv);
            } else if (cx.ssa_func) {
                cx.ssa_func->incomplete = 1;
            }
        }
    }

    if (decl->is_naked && decl->func_body && decl->func_body->type == AST_BLOCK) {
        for (int i = 0; i < decl->func_body->stmt_count; i++) {
            ASTNode *st = decl->func_body->stmts[i];
            if (st->type != AST_ASM) {
                irgen_error_at(st, "naked function body may only contain asm blocks");
                break;
            }
        }
    }

    if (decl->func_ret_type == TYPE_NEVER && !decl->is_panic_handler && decl->func_body &&
        !stmt_contains_return(decl->func_body) && !stmt_always_diverges(&cx, decl->func_body)) {
        irgen_error_at(decl, "function returning 'never' may return");
    }

    lower_stmt(&cx, decl->func_body);

    /* SSA 双发射：函数体未显式终结时补一条隐式返回（块参数 SSA 要求每个块都被终结）。 */
    if (cx.ssa_on && cx.ssa_cur && cx.ssa_cur->term.kind == SSA_TERM_UNREACHABLE) {
        SsaValue none = ssa_invalid();
        ssa_term_return(cx.ssa_cur, none, 0);
    }

    fn->stack_size = 0;
    g_label_seed = fn->next_label;
    genctx_free(&cx);
}

/* ---- 全局数据 ---- */

static void lower_global_var(ASTNode *stmt, int from_input) {
    int is_128 = is_128bit_type(stmt->var_type);
    int is_string = stmt->var_type == TYPE_STRING || stmt->var_type == TYPE_STR;
    IrGlobal *g = ir_add_global(P, stmt->var_name, IRG_VAR);
    g->from_input = from_input;
    g->type = stmt->var_type;
    g->is_string = is_string;
    g->is_external = stmt->is_external_global || stmt->is_extern_let;
    g->is_extern = stmt->is_extern_let;
    g->is_readonly = stmt->is_extern_immut;
    g->is_linker_symbol = stmt->is_linker_symbol;
    g->export_name = stmt->export_name ? safe_strdup(stmt->export_name) : NULL;
    g->section = stmt->section_name ? safe_strdup(stmt->section_name) : NULL;

    g->init_int = 0;
    g->init_int_hi = 0;
    ASTNode *init = stmt->var_init;
    if (!init)
        return;
    if (is_128) {
        int is_neg = 0;
        ASTNode *num = NULL;
        if (init->type == AST_NUMBER) {
            num = init;
        } else if (init->type == AST_UNARY && init->unary_op && init->unary_expr &&
                   init->unary_expr->type == AST_NUMBER) {
            if (strcmp(init->unary_op, "-") == 0) {
                is_neg = 1;
                num = init->unary_expr;
            } else if (strcmp(init->unary_op, "+") == 0) {
                num = init->unary_expr;
            }
        }
        if (!num)
            return;
        unsigned long long lo = 0, hi = 0;
        int uns = 0;
        if (literal_has_int128_suffix(num->value)) {
            if (!parse_int128_literal(num->value, &lo, &hi, &uns)) {
                irgen_error_at(num, uns ? "integer literal out of range for u128"
                                        : "integer literal out of range for i128");
                return;
            }
        } else {
            long long v = parse_int_literal(num->value);
            lo = (unsigned long long)v;
            hi = v < 0 ? ~0ULL : 0ULL;
        }
        if (is_neg) {
            lo = ~lo;
            hi = ~hi;
            lo = lo + 1ULL;
            if (lo == 0ULL)
                hi = hi + 1ULL;
        }
        g->init_kind = IR_INIT_INT;
        g->init_int = (long long)lo;
        g->init_int_hi = (long long)hi;
        return;
    }
    if (init->type == AST_STRING && is_string) {
        g->init_kind = IR_INIT_STRING;
        g->init_str = ir_add_string_len(P, init->value, init->value_len);
    } else if (init->type == AST_BUILD_CONST && is_string) {
        const char *bc_val = irgen_build_const_lookup(init->value, init->value_len);
        if (!bc_val) {
            char bc_msg[600];
            int bc_klen = init->value_len > 500 ? 500 : init->value_len;
            snprintf(bc_msg, sizeof(bc_msg), "unknown build_const key '%.*s'", bc_klen,
                     init->value ? init->value : "");
            irgen_error_at(init, bc_msg);
        } else {
            g->init_kind = IR_INIT_STRING;
            g->init_str = ir_add_string_len(P, bc_val, (int)strlen(bc_val));
        }
    } else if (ast_is_contextual_int_lit(init, NULL, NULL, NULL) &&
               is_contextual_int_type(stmt->var_type)) {
        int_lit_fits_type(init, stmt->var_type, 1);
        long long bits = 0;
        eval_contextual_int_lit_bits(init, stmt->var_type, &bits);
        g->init_kind = IR_INIT_INT;
        g->init_int = bits;
    } else if (init->type == AST_NUMBER) {
        g->init_kind = IR_INIT_INT;
        g->init_int = parse_int_literal(init->value);
    } else if (init->type == AST_UNARY && init->unary_op && strcmp(init->unary_op, "-") == 0 &&
               init->unary_expr && init->unary_expr->type == AST_NUMBER) {
        /* 负数初值在 AST 里是 unary minus，不是 AST_NUMBER。
         * 之前这里没分支，负数全局初值被静默丢成 0（TC-0019 修）。 */
        g->init_kind = IR_INIT_INT;
        g->init_int = -parse_int_literal(init->unary_expr->value);
    } else if (init->type == AST_UNARY && init->unary_op && strcmp(init->unary_op, "+") == 0 &&
               init->unary_expr && init->unary_expr->type == AST_NUMBER) {
        g->init_kind = IR_INIT_INT;
        g->init_int = parse_int_literal(init->unary_expr->value);
    } else if (init->type == AST_ENUM_VARIANT) {
        g->init_kind = IR_INIT_ENUM;
        g->init_int = enum_registry_variant_value(init->enum_name, init->value);
    } else if (init->type == AST_FLOAT) {
        g->init_kind = IR_INIT_FLOAT;
        g->init_float = safe_strdup(init->value);
    }
}

static void lower_global_array(ASTNode *stmt, int from_input) {
    IrGlobal *g = ir_add_global(P, stmt->array_name, IRG_ARRAY);
    g->from_input = from_input;
    g->is_external = stmt->is_external_global || stmt->is_extern_let;
    g->is_extern = stmt->is_extern_let;
    g->is_readonly = stmt->is_extern_immut;
    g->is_linker_symbol = stmt->is_linker_symbol;
    g->export_name = stmt->export_name ? safe_strdup(stmt->export_name) : NULL;
    g->section = stmt->section_name ? safe_strdup(stmt->section_name) : NULL;
    g->type = stmt->var_type;
    g->array_size = stmt->array_size;
    if (stmt->array_init) {
        if (stmt->array_init->type != AST_COMPTIME_BLOCK) {
            irgen_error_at(stmt->array_init, "global array initializer must be a comptime block");
            return;
        }
        long long *vals = NULL;
        int len = 0;
        if (ct_eval_array_root(stmt->array_init, &vals, &len)) {
            if (len != stmt->array_size) {
                irgen_error_at(stmt, "comptime array length mismatch");
                free(vals);
                return;
            }
            g->init_kind = IR_INIT_ARRAY;
            g->init_arr = vals;
            g->init_arr_len = len;
            g->is_rodata = type_is_const(stmt->var_type);
        }
    }
}

static void lower_program(ASTNode *program) {
    /* ADR-0075: evaluate static_assert / comptime checks before lowering function bodies
     * so forbidden calls inside comptime functions report the comptime diagnostic first. */
    for (int i = 0; i < program->stmt_count; i++) {
        if (program->stmts[i]->type == AST_STATIC_ASSERT)
            check_static_assert(program->stmts[i]);
    }
    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *stmt = program->stmts[i];
        int from_input = (g_user_stmt_start >= 0 && i >= g_user_stmt_start);
        switch (stmt->type) {
        case AST_VAR_DECL:
            lower_global_var(stmt, from_input);
            break;
        case AST_ARRAY_DECL:
            lower_global_array(stmt, from_input);
            break;
        case AST_FUNC_DEF:
            /* ADR-0035：泛型模板不直接降级。模板体对类型参数的调用只有在
             * 实例化后才能解析；直接降级模板会让缺实现的约束检查晚于
             * 模板体里的 undeclared 报错。实例化产物（func_type_param_count=0）
             * 由 irgen_build 的定点队列逐个降级。 */
            if (stmt->func_type_param_count > 0)
                break;
            lower_function(stmt, from_input);
            break;
        case AST_STRUCT_DECL:
            for (int m = 0; m < stmt->method_count; m++)
                lower_function(stmt->methods[m], from_input);
            break;
        case AST_STATIC_ASSERT:
            break;
        default:
            break;
        }
    }

    /* 内建缓冲：由目标后端按实际符号是否存在决定是否发射 */
    int found_src_buf = 0, found_out_buf = 0, found_src_name = 0;
    for (int i = 0; i < g_global_var_count; i++) {
        if (strcmp(g_global_var_names[i], "src_buf") == 0)
            found_src_buf = 1;
        if (strcmp(g_global_var_names[i], "out_buf") == 0)
            found_out_buf = 1;
        if (strcmp(g_global_var_names[i], "src_name") == 0)
            found_src_name = 1;
    }
    for (int i = 0; i < g_global_array_count; i++) {
        if (strcmp(g_global_arrays[i], "src_buf") == 0)
            found_src_buf = 1;
        if (strcmp(g_global_arrays[i], "out_buf") == 0)
            found_out_buf = 1;
        if (strcmp(g_global_arrays[i], "src_name") == 0)
            found_src_name = 1;
    }
    P->need_src_buf = !found_src_buf;
    P->need_out_buf = !found_out_buf;
    P->need_src_name = !found_src_name;
}

static void check_export_and_sections(ASTNode *program) {
    const char **seen_exports = NULL;
    int seen_export_count = 0;
    int seen_export_cap = 0;

    typedef struct {
        const char *name;
        int kind; /* 0 = code, 1 = init data, 2 = bss */
    } SecUsage;
    SecUsage *secs = NULL;
    int sec_count = 0;
    int sec_cap = 0;

    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *stmt = program->stmts[i];
        if (!stmt)
            continue;
        if (stmt->type != AST_FUNC_DEF && stmt->type != AST_VAR_DECL &&
            stmt->type != AST_ARRAY_DECL)
            continue;
        if (stmt->is_external_global || stmt->is_extern_let)
            continue;

        if (stmt->export_name && stmt->export_name[0]) {
            int dup = 0;
            for (int k = 0; k < seen_export_count; k++) {
                if (strcmp(seen_exports[k], stmt->export_name) == 0) {
                    dup = 1;
                    break;
                }
            }
            if (dup) {
                char msg[256];
                snprintf(msg, sizeof(msg), "duplicate exported symbol '%s'", stmt->export_name);
                irgen_error_at(stmt, msg);
            } else {
                if (seen_export_count >= seen_export_cap) {
                    seen_exports =
                        (const char **)grow_array(seen_exports, &seen_export_cap,
                                                  seen_export_count + 1, sizeof(const char *));
                }
                seen_exports[seen_export_count++] = stmt->export_name;
            }
        }

        if (stmt->section_name && stmt->section_name[0]) {
            int kind = 0;
            if (stmt->type == AST_FUNC_DEF)
                kind = 0;
            else if (stmt->type == AST_VAR_DECL && stmt->var_init != NULL)
                kind = 1;
            else
                kind = 2;

            int found = 0;
            for (int k = 0; k < sec_count; k++) {
                if (strcmp(secs[k].name, stmt->section_name) == 0) {
                    found = 1;
                    if (secs[k].kind != kind) {
                        char msg[256];
                        snprintf(msg, sizeof(msg),
                                 "section '%s' cannot mix code, initialized data, and "
                                 "uninitialized data",
                                 stmt->section_name);
                        irgen_error_at(stmt, msg);
                    }
                    break;
                }
            }
            if (!found) {
                if (sec_count >= sec_cap) {
                    secs = (SecUsage *)grow_array(secs, &sec_cap, sec_count + 1, sizeof(SecUsage));
                }
                secs[sec_count].name = stmt->section_name;
                secs[sec_count].kind = kind;
                sec_count++;
            }
        }
    }

    free(seen_exports);
    free(secs);
}

IrProgram *irgen_build(ASTNode *program, int user_stmt_start, const char *src_path) {
    g_irgen_error = 0;
    g_src_path = src_path;
    g_label_seed = 0;
    g_user_stmt_start = user_stmt_start;
    P = (IrProgram *)malloc(sizeof(IrProgram));
    memset(P, 0, sizeof(*P));
    g_pending_inst_count = 0;

    /* SSA 双发射：仅当 --ssa 开启时构建程序级容器，否则保持 NULL（零影响）。 */
    ssa_free_program(g_ssa_prog);
    g_ssa_prog = g_build_ssa ? ssa_new_program() : NULL;

    check_extern_let_decls(program);
    check_export_and_sections(program);
    check_linear_decls(program);
    check_b1_decls(program);
    check_union_decls(program);
    collect_symbols(program);
    for (int i = 0; i < program->stmt_count; i++) {
        ASTNode *stmt = program->stmts[i];
        const char *nm = top_var_decl_name(stmt);
        if (nm && stmt->is_extern_let &&
            !name_in_list(g_extern_var_names, g_extern_var_count, nm)) {
            g_extern_var_names = (char (*)[64])grow_array(g_extern_var_names, &g_extern_var_cap,
                                                          g_extern_var_count + 1, 64);
            snprintf(g_extern_var_names[g_extern_var_count], 64, "%s", nm);
            g_extern_var_count++;
        }
        if (nm && stmt->is_extern_let && stmt->is_extern_immut &&
            !name_in_list(g_extern_immut_names, g_extern_immut_count, nm)) {
            g_extern_immut_names = (char (*)[64])grow_array(
                g_extern_immut_names, &g_extern_immut_cap, g_extern_immut_count + 1, 64);
            snprintf(g_extern_immut_names[g_extern_immut_count], 64, "%s", nm);
            g_extern_immut_count++;
        }
        if (nm && stmt->is_extern_let && stmt->is_linker_symbol &&
            !name_in_list(g_extern_linker_names, g_extern_linker_count, nm)) {
            g_extern_linker_names = (char (*)[64])grow_array(
                g_extern_linker_names, &g_extern_linker_cap, g_extern_linker_count + 1, 64);
            snprintf(g_extern_linker_names[g_extern_linker_count], 64, "%s", nm);
            g_extern_linker_count++;
        }
    }

    /* 用户声明的 extern 全部记录，是否需要在程序头声明由后端过滤 */
    for (int i = 0; i < g_extern_count; i++)
        ir_add_extern(P, g_externs[i]);

    g_comptime_program = program;
    lower_program(program);

    /* 泛型单态化定点（ADR-0028）：逐个降级被实例化的泛型函数；
     * 降级过程中可能递归触发新的实例化，故用索引推进直到队列排空。 */
    int gi = 0;
    while (gi < g_pending_inst_count) {
        PendingInstantiation pi = g_pending_inst[gi++];
        lower_function(pi.inst, pi.from_input);
    }
    return P;
}
