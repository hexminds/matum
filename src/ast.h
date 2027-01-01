/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef AST_H
#define AST_H

#include "types.h"

/* AST 节点类型 */
typedef enum {
    AST_PROGRAM,        /* 程序根节点 */
    AST_IMPORT,         /* import "path.mtm"; */
    AST_USE,            /* use ns::sym [as alias]; */
    AST_EXTERN_DECL,    /* extern 函数声明 */
    AST_FUNC_DEF,       /* 函数定义 */
    AST_BLOCK,          /* 语句块 { ... } */
    AST_VAR_DECL,       /* 变量声明 */
    AST_ARRAY_DECL,     /* 数组声明: int arr[size] */
    AST_ASSIGN,         /* 赋值: x = expr */
    AST_ARRAY_ASSIGN,   /* 数组元素赋值: arr[idx] = expr */
    AST_IF,             /* if 语句 */
    AST_WHILE,          /* while 语句 */
    AST_RETURN,         /* return 语句 */
    AST_CONTINUE,       /* continue 语句 */
    AST_BREAK,          /* break 语句 */
    AST_DEFER,          /* defer 语句 */
    AST_ERRDEFER,       /* errdefer 语句（ADR-0058） */
    AST_EXPR_STMT,      /* 表达式语句（如函数调用） */
    AST_BINARY,         /* 二元运算 */
    AST_UNARY,          /* 一元运算 */
    AST_NUMBER,         /* 数字字面量 */
    AST_FLOAT,          /* 浮点字面量 */
    AST_STRING,         /* 字符串字面量 */
    AST_CSTRING,        /* C 字符串字面量 c"..." (ADR-0079) */
    AST_RUNE,           /* 单引号 rune 字符字面量（ADR-0065 S2） */
    AST_IDENT,          /* 标识符 */
    AST_ARRAY_ACCESS,   /* 数组访问: arr[expr] */
    AST_FUNC_CALL,      /* 函数调用 */
    AST_NULL,           /* null pointer literal */
    AST_CAST,           /* explicit cast */
    AST_SIZEOF,         /* size_of(Type) */
    AST_ALIGNOF,        /* align_of(Type) */
    AST_OFFSETOF,       /* offset_of(Struct, field) */
    AST_STATIC_ASSERT,  /* static_assert(cond); */
    AST_DEREF_ASSIGN,   /* dereference(p) = expr */
    AST_STRUCT_DECL,    /* struct/class 声明 */
    AST_ENUM_DECL,      /* enum 声明 */
    AST_ENUM_VARIANT,   /* enum 变体引用: Color.RED */
    AST_FIELD_ACCESS,   /* 字段访问: obj.field */
    AST_FIELD_ASSIGN,   /* 字段赋值: obj.field = expr */
    AST_METHOD_CALL,    /* 方法调用: obj.method(args) */
    AST_ASM,            /* asm { ... } 内联汇编（原始文本透传） */
    AST_TYPE_DECL,      /* type Name[T...] = <type-expr>（ADR-0028） */
    AST_TRAIT_DECL,     /* trait Name[: Super] { function m(...): R; ... }（ADR-0035/0062） */
    AST_IMPL_TRAIT,     /* impl Trait for Type;（ADR-0062） */
    AST_MATCH,          /* match 表达式（ADR-0038 S2） */
    AST_MATCH_ARM,      /* match 臂：value=变体名/"_"，params=绑定名，expr=臂表达式 */
    AST_QUESTION,       /* expr? 后缀错误传播（ADR-0039 S3） */
    AST_UNIT,           /* () 单元字面量（ADR-0066 S1） */
    AST_TUPLE_LIT,      /* (e0, ...) 元组字面量或元组解构模式（ADR-0066 S2） */
    AST_RANGE,          /* start..end / start..=end 范围表达式（ADR-0069） */
    AST_COMPTIME_BLOCK, /* comptime { ... } 编译期求值块（ADR-0075） */
    AST_BUILD_CONST,    /* build_const("KEY") 构建输入常量（ADR-0082 / FR-38） */
} ASTNodeType;

/* 变量类型（ADR-0057：基础类型保留固定 TypeId 0..21，复合与限定类型由 TypeTable 动态驻留） */
enum {
    /* legacy aliases */
    TYPE_INT = 0, /* alias for i32 */
    TYPE_CHAR,    /* alias for i8 */
    TYPE_STRING,
    TYPE_VOID,
    /* primitive types */
    TYPE_BOOL,
    TYPE_I8,
    TYPE_I16,
    TYPE_I32,
    TYPE_I64,
    TYPE_I128,
    TYPE_U8,
    TYPE_U16,
    TYPE_U32,
    TYPE_U64,
    TYPE_U128,
    TYPE_F32,
    TYPE_F64,
    TYPE_BYTE,   /* alias for u8 */
    TYPE_USIZE,  /* target-dependent: 64-bit on x86-64 */
    TYPE_ISIZE,  /* target-dependent: 64-bit on x86-64 */
    TYPE_STRUCT, /* user-defined struct type */
    TYPE_ENUM,   /* user-defined enum type */
    TYPE_STR,    /* zero-heap immutable UTF-8 slice (ADR-0065) */
    TYPE_RUNE,   /* standalone Unicode scalar value (ADR-0065) */
    TYPE_UNIT,   /* zero-sized unit type () (ADR-0066 S1) */
    TYPE_NEVER,  /* uninhabited bottom type never (ADR-0067) */
    TYPE_CSTR,   /* nominal NUL-terminated C string pointer (ADR-0079) */
};

typedef TypeId VarType;

int type_is_pointer(VarType type);
int type_is_param(VarType type);
int type_is_param_ptr(VarType type);
VarType type_make_param(int index);
int type_param_index(VarType type);
VarType type_make_pointer(VarType pointee);
VarType type_pointee(VarType pointer_type);
int type_is_ref(VarType type);
int type_is_mref(VarType type);
int type_is_pimmut(VarType type);
int type_is_const(VarType type);
/* 只读引用或只读原始指针：不可写透（dereference(...) = 报错） */
int type_is_readonly_ptr(VarType type);
/* 剥掉 const 限定符，返回结构性类型 */
VarType type_strip_const(VarType type);
VarType type_make_ref(VarType pointee);
VarType type_make_mref(VarType pointee);
VarType type_make_pimmut(VarType pointee);
VarType type_make_const(VarType t);
int type_is_integer(VarType type);
int type_is_fn(VarType type);
VarType type_make_fn(int sig_id);
int type_fn_sig(VarType type);

/* 名义聚合类型（ADR-0057 S3）：struct/enum 身份随 TypeId 携带，不再旁路字符串。 */
VarType type_make_struct(const char *name);
VarType type_make_enum(const char *name);
VarType type_make_dyn_trait(const char *name);
int type_is_struct(VarType type);
int type_is_enum(VarType type);
int type_is_dyn_trait(VarType type);
int type_is_aggregate(VarType type);
const char *type_struct_name(VarType type);
const char *type_enum_name(VarType type);
const char *type_dyn_trait_name(VarType type);
const char *type_aggregate_name(VarType type);
/* 沿 const / pointer / ref / mut ref / pointer(immut) 链下钻，返回首个聚合名义名。 */
const char *type_agg_name_deep(VarType type);

/* 结构体内存布局策略（TC-0046） */
typedef enum {
    LAYOUT_DEFAULT = 0,
    LAYOUT_C = 1,
    LAYOUT_AUTO = 2,
    LAYOUT_PACKED = 3,
} StructLayout;

/* 三层可见性（ADR-0016 / T-16 ②） */
typedef enum {
    VIS_PRIVATE = 0,
    VIS_PACKAGE = 1,
    VIS_PUBLIC = 2,
} Visibility;

/* 显式调用约定标签（ADR-0053 决策 1.2/5/8，与 IR 侧同序）：DEFAULT 表示未标注。
 * C 表示目标默认 ABI；win64/efiapi 归 Microsoft x64；sysv64 归 System V AMD64。 */
typedef enum {
    CALL_ABI_DEFAULT = 0,
    CALL_ABI_C = 1,
    CALL_ABI_WIN64 = 2,
    CALL_ABI_SYSV64 = 3,
    CALL_ABI_EFIAPI = 4,
} CallAbi;

/* AST 节点 */
typedef struct ASTNode {
    ASTNodeType type;
    VarType var_type;       /* 用于变量声明和函数返回类型 */
    int is_exported;        /* 顶层函数或变量是否导出 */
    int is_from_lib;        /* 来自预置库或 search_path 导入的库模块（TC-0282 可达性裁剪） */
    Visibility visibility;  /* 三层可见性：private / package / public */
    int has_explicit_vis;   /* 是否显式标注了可见性修饰符 */
    int is_external_global; /* 1 = 跨模块外部全局变量（仅声明 EXTERN，不分配存储） */
    int is_extern_let;      /* 1 = ADR-0047 extern let 外部数据符号声明（不分配存储、原名链接） */
    int is_extern_immut;    /* 1 = extern let immut：只读外部数据符号，禁止写入（TC-0168） */
    int is_linker_symbol;   /* 1 = #[linker_symbol]：纯地址符号，禁止直接读写值（TC-0168） */
    StructLayout struct_layout; /* AST_STRUCT_DECL: default / C / auto / packed */
    int explicit_align;         /* AST_STRUCT_DECL: #[align(N)] 字节数 N，0 = 未指定（ADR-0049） */
    int is_must_use;            /* #[must_use] on function / extern / struct / class */
    int is_linear;              /* linear struct / enum / type（ADR-0059） */
    int is_union;               /* 非标签 union 声明（ADR-0068） */
    int is_naked;               /* #[naked] on function */
    int is_interrupt;           /* #[interrupt] on function */
    int is_panic_handler;       /* #[panic_handler] on function（ADR-0051：全程序至多一个） */
    int is_unsafe;              /* 1 = unsafe function (body is always unsafe context) */
    int is_comptime;            /* 1 = comptime function (ADR-0075) */
    char *section_name;         /* #[section("NAME")] 自定义节名（ADR-0053，NULL = 默认节） */
    char *export_name;          /* #[export_name("SYM")] 显式导出符号名（ADR-0053，NULL = 默认） */
    int call_abi;               /* extern "<abi>" 标签（CallAbi，ADR-0053 S2，0 = 未标注） */
    int line;                   /* 源码行号（0 = 未知），仅用于诊断定位 */

    /* AST_PROGRAM, AST_BLOCK */
    char *namespace_name; /* AST_PROGRAM: optional declared logical namespace */
    int namespace_line;   /* AST_PROGRAM: `namespace` 关键字所在行（0 = 未声明） */
    struct ASTNode **stmts;
    int stmt_count;
    int stmt_cap;

    /* AST_FUNC_DEF */
    char *func_name;
    VarType func_ret_type;   /* 返回类型 */
    struct ASTNode **params; /* 参数名列表 (AST_IDENT) */
    VarType *param_types;    /* 参数类型列表 */
    int param_count;
    int *is_array_param;       /* 参数是否为数组 (1=是, 0=否) */
    int is_extern_decl;        /* AST_EXTERN_DECL: 1=extern声明, 0=前向声明 */
    struct ASTNode *func_body; /* AST_BLOCK */

    /* AST_VAR_DECL */
    char *var_name;
    struct ASTNode *var_init; /* 初始化表达式，可为 NULL */

    /* AST_ARRAY_DECL */
    char *array_name;
    int array_size;             /* 数组大小 */
    struct ASTNode *array_init; /* 可选编译期数组初值（CM-13 S3） */

    /* AST_ASSIGN */
    char *assign_name;
    struct ASTNode *assign_expr;

    /* AST_ARRAY_ASSIGN */
    char *array_assign_name;
    struct ASTNode *array_index;
    struct ASTNode *array_assign_expr;
    struct ASTNode *deref_target;
    struct ASTNode *deref_value;

    /* AST_IF */
    struct ASTNode *if_cond;
    struct ASTNode *if_body;   /* AST_BLOCK */
    struct ASTNode *else_body; /* AST_BLOCK 或 NULL */

    /* AST_WHILE */
    struct ASTNode *while_cond;
    struct ASTNode *while_body; /* AST_BLOCK */

    /* AST_RETURN, AST_EXPR_STMT */
    struct ASTNode *expr;

    /* AST_BINARY */
    char *binary_op;
    struct ASTNode *left;
    struct ASTNode *right;

    /* AST_UNARY */
    char *unary_op;
    struct ASTNode *unary_expr;

    /* AST_NUMBER, AST_IDENT, AST_STRING */
    char *value;
    int value_len; /* 字节长度（AST_STRING 含内嵌 '\0'，0 = 默认用 strlen） */

    /* AST_IMPORT: 可选的导入别名（import "x" as alias;） */
    char *import_alias;

    /* AST_ARRAY_ACCESS */
    char *array_access_name;
    struct ASTNode *array_access_index;

    /* AST_FUNC_CALL */
    char *call_name;
    struct ASTNode **args;
    int arg_count;

    /* AST_STRUCT_DECL */
    char *struct_name;
    char **field_names;    /* field name strings */
    VarType *field_types;  /* field type of each field */
    int *field_bit_widths; /* ADR-0076: 0 = regular, >0 = bit width, -1 = invalid/non-const */
    int field_count;
    int field_cap;
    int struct_size;          /* total byte size, computed after declaration */
    int is_class;             /* 1 = class, 0 = struct */
    char *base_name;          /* 单继承基类名（class 时可用，否则 NULL） */
    struct ASTNode **methods; /* 类内方法（AST_FUNC_DEF） */
    int method_count;
    int method_cap;

    /* AST_ENUM_DECL */
    char *enum_name;           /* enum type name */
    char **enum_variant_names; /* variant identifier strings */
    int *enum_variant_values;  /* variant integer values */
    int enum_variant_count;
    int enum_variant_cap;
    /* ADR-0037 带负载枚举（判别联合） */
    char **enum_type_params; /* 泛型类型参数名列表（无参为 NULL） */
    int enum_type_param_count;
    VarType **enum_variant_payload_types; /* [variant_count]，每变体负载类型数组（无负载为 NULL） */
    int *enum_variant_payload_counts;     /* [variant_count]，每变体负载个数（0 = 无负载） */

    /* AST_FIELD_ACCESS & AST_FIELD_ASSIGN */
    struct ASTNode *field_object; /* the struct expression */
    char *field_name;             /* the field being accessed */

    /* AST_FIELD_ASSIGN */
    struct ASTNode *field_value; /* the value being assigned */

    /* AST_FUNC_DEF: 方法所属的类名（普通函数为 NULL） */
    char *owner_class;

    /* AST_METHOD_CALL */
    struct ASTNode *receiver; /* 接收者表达式 */

    /* AST_TYPE_DECL（ADR-0028） */
    char *type_decl_name; /* 别名名 */
    char **type_params;   /* 类型参数名列表（无参为 NULL） */
    int type_param_count;
    struct ASTNode *type_body; /* 参数化 struct 模板（AST_STRUCT_DECL），普通别名为 NULL */
    VarType alias_target_type; /* 普通别名目标类型 */

    /* AST_FUNC_DEF: 泛型函数模板的类型参数（普通函数为 NULL） */
    char **func_type_params; /* 类型参数名列表 */
    int func_type_param_count;
    char **
        func_type_bounds; /* 各类型参数的 trait 约束名（NULL = 无约束），与 func_type_params 等长 */

    /*     AST_TRAIT_DECL（ADR-0035 / ADR-0062） */
    char *trait_name;               /* trait 名 */
    struct ASTNode **trait_methods; /* 签名列表（AST_EXTERN_DECL 形状，无函数体） */
    int trait_method_count;
    char **trait_supers; /* 父 trait 名列表（可为 NULL，ADR-0062） */
    int trait_super_count;

    /*     AST_IMPL_TRAIT（ADR-0062）：impl Trait for Type; */
    char *impl_trait_name;
    char *impl_target_type;

    /* AST_MATCH（ADR-0038 S2）：expr 为 scrutinee，match_arms 为 AST_MATCH_ARM 数组 */
    struct ASTNode **match_arms;
    int match_arm_count;

    /* ADR-0048：聚合结果表达式（match / ?）的结构体或枚举注册名（借用，不释放） */
    const char *agg_struct_name;

    /* ADR-0066 S2：let 元组解构模式 / match 元组模式（AST_TUPLE_LIT / AST_IDENT / AST_NUMBER） */
    struct ASTNode *match_pattern;

} ASTNode;

/* 创建 AST 节点 */
ASTNode *ast_new_program(void);
ASTNode *ast_new_import(const char *path);
ASTNode *ast_new_use(const char *path);
ASTNode *ast_new_block(void);
ASTNode *ast_new_extern_decl(VarType ret_type, const char *name, ASTNode **params,
                             VarType *param_types, int param_count, int *is_array_param,
                             int is_extern_decl);
ASTNode *ast_new_func_def(VarType ret_type, const char *name, ASTNode **params,
                          VarType *param_types, int param_count, int *is_array_param,
                          ASTNode *body);
ASTNode *ast_new_trait_decl(const char *name);
ASTNode *ast_new_impl_trait(const char *trait_name, const char *target_type);
ASTNode *ast_new_var_decl(VarType type, const char *name, ASTNode *init);
ASTNode *ast_new_array_decl(VarType type, const char *name, int size);
ASTNode *ast_new_assign(const char *name, ASTNode *expr);
ASTNode *ast_new_array_assign(const char *name, ASTNode *index, ASTNode *expr);
ASTNode *ast_new_if(ASTNode *cond, ASTNode *body, ASTNode *else_body);
ASTNode *ast_new_while(ASTNode *cond, ASTNode *body);
ASTNode *ast_new_match(ASTNode *scrutinee);
ASTNode *ast_new_match_arm(const char *variant, ASTNode **bindings, int binding_count,
                           ASTNode *body);
void ast_match_add_arm(ASTNode *match, ASTNode *arm);
ASTNode *ast_new_question(ASTNode *expr);
ASTNode *ast_new_return(ASTNode *expr);
ASTNode *ast_new_continue(void);
ASTNode *ast_new_break(void);
ASTNode *ast_new_defer(ASTNode *body);
ASTNode *ast_new_errdefer(ASTNode *body);
ASTNode *ast_new_expr_stmt(ASTNode *expr);
ASTNode *ast_new_binary(const char *op, ASTNode *left, ASTNode *right);
ASTNode *ast_new_range(int is_inclusive, ASTNode *left, ASTNode *right);
ASTNode *ast_new_unary(const char *op, ASTNode *expr);
ASTNode *ast_new_number(const char *value);
ASTNode *ast_new_float(const char *value);
ASTNode *ast_new_string(const char *value);
ASTNode *ast_new_string_len(const char *value, int len);
ASTNode *ast_new_cstring(const char *value);
ASTNode *ast_new_rune(const char *value);
ASTNode *ast_new_unit(void);
ASTNode *ast_new_tuple_lit(ASTNode **elems, int elem_count);
/* ADR-0066 S2：注册确定性匿名元组结构体（__tuple_<arity>__...，LAYOUT_C），返回 struct TypeId */
VarType tuple_register_type(const VarType *elems, int count);
int type_is_tuple(VarType t);
ASTNode *ast_new_ident(const char *name);
ASTNode *ast_new_array_access(const char *name, ASTNode *index);
ASTNode *ast_new_func_call(const char *name, ASTNode **args, int arg_count);
ASTNode *ast_new_null(void);
ASTNode *ast_new_cast(VarType target_type, ASTNode *expr);
ASTNode *ast_new_sizeof(VarType target_type);
ASTNode *ast_new_alignof(VarType target_type);
ASTNode *ast_new_offsetof(VarType struct_type, const char *field_name);
ASTNode *ast_new_static_assert(ASTNode *cond, const char *msg);
ASTNode *ast_new_comptime_block(ASTNode *body);
ASTNode *ast_new_build_const(const char *key, int len);
ASTNode *ast_new_deref_assign(ASTNode *target, ASTNode *value);
ASTNode *ast_new_struct_decl(const char *name);
ASTNode *ast_new_enum_decl(const char *name);
ASTNode *ast_new_enum_variant(const char *enum_name, const char *variant_name);
ASTNode *ast_new_field_access(ASTNode *object, const char *field);
ASTNode *ast_new_field_assign(ASTNode *object, const char *field, ASTNode *value);
ASTNode *ast_new_method_call(ASTNode *receiver, const char *name, ASTNode **args, int arg_count);
ASTNode *ast_new_asm(const char *text);
ASTNode *ast_new_type_decl(const char *name);

/* 泛型单态化的类型实参：type 为具体类型，type_name 为 struct/enum 名（无则 NULL） */
typedef struct {
    VarType type;
    char *type_name; /* 拥有所有权 */
} TypeArg;

/* 深克隆 AST 并对类型参数做替换（ADR-0028 单态化）。 */
ASTNode *ast_clone_subst(const ASTNode *node, const TypeArg *args, int arg_count);

/* type 别名注册表（ADR-0028）：参数化 struct 模板与无参别名 */
typedef struct {
    char *name;
    char **param_names; /* 参数化模板的类型参数名（无参为 NULL） */
    int param_count;
    ASTNode *template_struct; /* 参数化 struct 的 AST_STRUCT_DECL 模板（深拷贝自有；无参为 NULL） */
    VarType alias_type;       /* 无参别名目标类型 */
} TypeAliasDef;

void type_alias_register(ASTNode *type_decl);
TypeAliasDef *type_alias_lookup(const char *name);
/* 实例化参数化 struct 别名，返回具体结构体名（mangled）；失败返回 NULL 并置 had_error 语义。 */
char *generic_struct_instantiate(TypeAliasDef *def, const TypeArg *args, int arg_count);
/* 计算泛型实例的 mangled 名（base__T%08x，FNV-1a 32 位，仅由类型实参列表决定）。 */
char *generic_mangled_name(const char *base, const TypeArg *args, int arg_count);
void type_alias_reset(void);

/* struct field management */
void ast_struct_add_field(ASTNode *struct_decl, const char *name, VarType type);
void ast_struct_set_last_field_bitfield(ASTNode *struct_decl, int bit_width);
void ast_struct_add_method(ASTNode *struct_decl, ASTNode *method);
void ast_enum_add_variant(ASTNode *enum_decl, const char *name, int value);
/* ADR-0037：设置泛型 enum 类型参数名（深拷贝） */
void ast_enum_set_type_params(ASTNode *enum_decl, char **type_params, int count);
/* ADR-0037：为已添加的变体设置负载类型（深拷贝）。variant_index 从 0 起。 */
void ast_enum_set_variant_payload(ASTNode *enum_decl, int variant_index, const VarType *types,
                                  int count);

/* 向 program/block 添加语句 */
void ast_add_stmt(ASTNode *block, ASTNode *stmt);

/* 释放 AST */
void ast_free(ASTNode *node);

/* 打印 AST（调试用） */
void ast_print(ASTNode *node, int indent);

/* 类型名称 */
const char *var_type_name(VarType t);

/* struct type registry - global table of struct definitions */
typedef struct {
    char *name;
    char *base_name; /* 单继承基类名（无则 NULL） */
    char **field_names;
    VarType *field_types;
    int *field_offsets;
    int *field_bit_widths;  /* ADR-0076: 0 = regular, >0 = bit width */
    int *field_bit_offsets; /* ADR-0076: LSB-first bit offset from byte 0 */
    int field_count;
    int total_size;
    int total_align;
    int is_must_use;
    int is_linear;   /* linear struct/class（ADR-0059） */
    int is_union;    /* 非标签 union（ADR-0068） */
    int is_bitfield; /* ADR-0076: 1 if packed bitfield struct */
} StructDef;

/* register/lookup struct definitions by name */
void struct_registry_register(ASTNode *struct_decl, const char *path);
StructDef *struct_registry_lookup(const char *name);
int struct_registry_count(void);
const StructDef *struct_registry_at(int index);
int struct_registry_field_offset(const char *struct_name, const char *field_name);
int struct_registry_field_bit_width(const char *struct_name, const char *field_name);
int struct_registry_field_bit_offset(const char *struct_name, const char *field_name);
VarType struct_registry_field_type(const char *struct_name, const char *field_name);
const char *struct_registry_field_struct_name(const char *struct_name, const char *field_name);
int struct_registry_total_size(const char *struct_name);
/* ADR-0048：名义类型名归一化（精确优先；未带模块前缀的简名按唯一后缀匹配） */
const char *struct_registry_resolve_name(const char *name);
const char *enum_registry_resolve_name(const char *name);
void struct_registry_reset(void);

/* enum registry - global table of enum definitions */
typedef struct {
    char *name;
    char **variant_names;
    int *variant_values;
    int variant_count;
    /* ADR-0037 带负载枚举 */
    char **param_names;
    int param_count;
    VarType **variant_payload_types;
    int *variant_payload_counts;
    int total_size; /* 判别位 + 负载 union 的布局总大小 */
    int total_align;
    int payload_offset;     /* 负载 union 偏移（判别位之后对齐） */
    int payload_size;       /* union 大小 = max 各变体负载大小 */
    int payload_align;      /* union 对齐 = max 各变体负载对齐 */
    ASTNode *template_decl; /* 泛型模板 AST（注册表自有深拷贝） */
    int pre_registered;     /* 非 0 表示模块预注册短名占位条目（精确同名真定义优先） */
    int is_linear;          /* linear enum（ADR-0059） */
} EnumDef;

/* 实例化参数化 enum，返回具体枚举名（mangled）；失败返回 NULL。 */
char *generic_enum_instantiate(EnumDef *def, const TypeArg *args, int arg_count);
/* 带负载枚举负载类型的尺寸/对齐（布局唯一计算入口，ADR-0037） */
void enum_payload_layout(VarType t, int *out_size, int *out_align);
void enum_registry_register(ASTNode *enum_decl);
void enum_registry_register_pre(ASTNode *enum_decl);
void enum_registry_rename_instance(const char *from_name, const char *to_name);
EnumDef *enum_registry_lookup(const char *name);
int enum_registry_variant_value(const char *enum_name, const char *variant_name);
void enum_registry_reset(void);

/* function signature registry - 函数指针签名表（ADR-0026） */
typedef struct {
    VarType ret_type;
    VarType *param_types; /* 参数类型列表（struct/enum 名义身份随 TypeId 携带） */
    int param_count;
} FnSig;

/* 注册函数签名并去重，返回签名索引（可传给 type_make_fn） */
int fn_sig_register(VarType ret_type, const VarType *param_types, int param_count);
const FnSig *fn_sig_lookup(int sig_id);
int fn_sig_count(void);
void fn_sig_reset(void);

#endif /* AST_H */
