#ifndef AST_H
#define AST_H

/* AST 节点类型 */
typedef enum {
    AST_PROGRAM,        /* 程序根节点 */
    AST_IMPORT,         /* import "path.mtm"; */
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
    AST_EXPR_STMT,      /* 表达式语句（如函数调用） */
    AST_BINARY,         /* 二元运算 */
    AST_UNARY,          /* 一元运算 */
    AST_NUMBER,         /* 数字字面量 */
    AST_FLOAT,          /* 浮点字面量 */
    AST_STRING,         /* 字符串字面量 */
    AST_IDENT,          /* 标识符 */
    AST_ARRAY_ACCESS,   /* 数组访问: arr[expr] */
    AST_FUNC_CALL,      /* 函数调用 */
    AST_NULL,           /* null pointer literal */
    AST_CAST,           /* explicit cast */
    AST_DEREF_ASSIGN,   /* dereference(p) = expr */
} ASTNodeType;

/* 变量类型 */
typedef enum {
    /* legacy aliases */
    TYPE_INT,       /* alias for i32 */
    TYPE_CHAR,      /* alias for i8 */
    TYPE_STRING,
    TYPE_VOID,
    /* primitive types */
    TYPE_BOOL,
    TYPE_I8,
    TYPE_I16,
    TYPE_I32,
    TYPE_I64,
    TYPE_U8,
    TYPE_U16,
    TYPE_U32,
    TYPE_U64,
    TYPE_F32,
    TYPE_F64,
    TYPE_BYTE,      /* alias for u8 */
    TYPE_USIZE,     /* target-dependent: 64-bit on x86-64 */
    TYPE_ISIZE,     /* target-dependent: 64-bit on x86-64 */
} VarType;

#define TYPE_POINTER_FLAG 0x10000
#define TYPE_POINTER_DEPTH_SHIFT 8
#define TYPE_POINTER_BASE_MASK 0xFF

int type_is_pointer(VarType type);
VarType type_make_pointer(VarType pointee);
VarType type_pointee(VarType pointer_type);
int type_is_integer(VarType type);

/* AST 节点 */
typedef struct ASTNode {
    ASTNodeType type;
    VarType var_type;       /* 用于变量声明和函数返回类型 */
    int is_exported;        /* 顶层函数或变量是否导出 */

    /* AST_PROGRAM, AST_BLOCK */
    char *module_name;      /* AST_PROGRAM: optional declared module name */
    struct ASTNode **stmts;
    int stmt_count;
    int stmt_cap;

    /* AST_FUNC_DEF */
    char *func_name;
    VarType func_ret_type;        /* 返回类型 */
    struct ASTNode **params;      /* 参数名列表 (AST_IDENT) */
    VarType *param_types;         /* 参数类型列表 */
    int param_count;
    int *is_array_param;          /* 参数是否为数组 (1=是, 0=否) */
    int is_extern_decl;           /* AST_EXTERN_DECL: 1=extern声明, 0=前向声明 */
    struct ASTNode *func_body;    /* AST_BLOCK */

    /* AST_VAR_DECL */
    char *var_name;
    struct ASTNode *var_init;     /* 初始化表达式，可为 NULL */

    /* AST_ARRAY_DECL */
    char *array_name;
    int array_size;               /* 数组大小 */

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
    struct ASTNode *if_body;      /* AST_BLOCK */
    struct ASTNode *else_body;    /* AST_BLOCK 或 NULL */

    /* AST_WHILE */
    struct ASTNode *while_cond;
    struct ASTNode *while_body;   /* AST_BLOCK */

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

    /* AST_ARRAY_ACCESS */
    char *array_access_name;
    struct ASTNode *array_access_index;

    /* AST_FUNC_CALL */
    char *call_name;
    struct ASTNode **args;
    int arg_count;

} ASTNode;

/* 创建 AST 节点 */
ASTNode *ast_new_program(void);
ASTNode *ast_new_import(const char *path);
ASTNode *ast_new_block(void);
ASTNode *ast_new_extern_decl(VarType ret_type, const char *name,
                             ASTNode **params, VarType *param_types, int param_count,
                             int *is_array_param, int is_extern_decl);
ASTNode *ast_new_func_def(VarType ret_type, const char *name,
                          ASTNode **params, VarType *param_types, int param_count,
                          int *is_array_param, ASTNode *body);
ASTNode *ast_new_var_decl(VarType type, const char *name, ASTNode *init);
ASTNode *ast_new_array_decl(VarType type, const char *name, int size);
ASTNode *ast_new_assign(const char *name, ASTNode *expr);
ASTNode *ast_new_array_assign(const char *name, ASTNode *index, ASTNode *expr);
ASTNode *ast_new_if(ASTNode *cond, ASTNode *body, ASTNode *else_body);
ASTNode *ast_new_while(ASTNode *cond, ASTNode *body);
ASTNode *ast_new_return(ASTNode *expr);
ASTNode *ast_new_continue(void);
ASTNode *ast_new_break(void);
ASTNode *ast_new_expr_stmt(ASTNode *expr);
ASTNode *ast_new_binary(const char *op, ASTNode *left, ASTNode *right);
ASTNode *ast_new_unary(const char *op, ASTNode *expr);
ASTNode *ast_new_number(const char *value);
ASTNode *ast_new_float(const char *value);
ASTNode *ast_new_string(const char *value);
ASTNode *ast_new_ident(const char *name);
ASTNode *ast_new_array_access(const char *name, ASTNode *index);
ASTNode *ast_new_func_call(const char *name, ASTNode **args, int arg_count);
ASTNode *ast_new_null(void);
ASTNode *ast_new_cast(VarType target_type, ASTNode *expr);
ASTNode *ast_new_deref_assign(ASTNode *target, ASTNode *value);

/* 向 program/block 添加语句 */
void ast_add_stmt(ASTNode *block, ASTNode *stmt);

/* 释放 AST */
void ast_free(ASTNode *node);

/* 打印 AST（调试用） */
void ast_print(ASTNode *node, int indent);

/* 类型名称 */
const char *var_type_name(VarType t);

#endif /* AST_H */
