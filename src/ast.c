#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "ast.h"
#include "utils.h"

const char *var_type_name(VarType t) {
    static char pointer_name[64];
    if (type_is_pointer(t)) {
        int depth = ((int)t >> TYPE_POINTER_DEPTH_SHIFT) & 0xFF;
        VarType base = (VarType)((int)t & TYPE_POINTER_BASE_MASK);
        int pointers = depth;
        int used = 0;
        while (pointers-- > 0 && used < (int)sizeof(pointer_name) - 1) {
            used += snprintf(pointer_name + used, sizeof(pointer_name) - (size_t)used,
                             "pointer(");
        }
        used += snprintf(pointer_name + used, sizeof(pointer_name) - (size_t)used,
                         "%s", var_type_name(base));
        while (depth-- > 0 && used < (int)sizeof(pointer_name) - 1) {
            used += snprintf(pointer_name + used, sizeof(pointer_name) - (size_t)used,
                             ")");
        }
        return pointer_name;
    }
    switch (t) {
        case TYPE_INT:    return "int";
        case TYPE_CHAR:   return "char";
        case TYPE_STRING: return "String";
        case TYPE_VOID:   return "void";
        case TYPE_BOOL:   return "bool";
        case TYPE_I8:     return "i8";
        case TYPE_I16:    return "i16";
        case TYPE_I32:    return "i32";
        case TYPE_I64:    return "i64";
        case TYPE_U8:     return "u8";
        case TYPE_U16:    return "u16";
        case TYPE_U32:    return "u32";
        case TYPE_U64:    return "u64";
        case TYPE_F32:    return "f32";
        case TYPE_F64:    return "f64";
        case TYPE_BYTE:   return "byte";
        case TYPE_USIZE:  return "usize";
        case TYPE_ISIZE:  return "isize";
        default:          return "unknown";
    }
}

int type_is_pointer(VarType type) {
    return (((int)type & TYPE_POINTER_FLAG) != 0);
}

VarType type_make_pointer(VarType pointee) {
    int depth = 1;
    int base = (int)pointee;
    if (type_is_pointer(pointee)) {
        depth = (((int)pointee >> TYPE_POINTER_DEPTH_SHIFT) & 0xFF) + 1;
        base = (int)pointee & TYPE_POINTER_BASE_MASK;
    }
    if (depth > 255)
        return TYPE_VOID;
    return (VarType)(TYPE_POINTER_FLAG | (depth << TYPE_POINTER_DEPTH_SHIFT) | base);
}

VarType type_pointee(VarType pointer_type) {
    int depth = ((int)pointer_type >> TYPE_POINTER_DEPTH_SHIFT) & 0xFF;
    int base = (int)pointer_type & TYPE_POINTER_BASE_MASK;
    if (depth <= 1)
        return (VarType)base;
    return (VarType)(TYPE_POINTER_FLAG | ((depth - 1) << TYPE_POINTER_DEPTH_SHIFT) | base);
}

int type_is_integer(VarType type) {
    switch (type) {
        case TYPE_INT:
        case TYPE_CHAR:
        case TYPE_BOOL:
        case TYPE_I8:
        case TYPE_I16:
        case TYPE_I32:
        case TYPE_I64:
        case TYPE_U8:
        case TYPE_U16:
        case TYPE_U32:
        case TYPE_U64:
        case TYPE_BYTE:
        case TYPE_USIZE:
        case TYPE_ISIZE:
            return 1;
        default:
            return 0;
    }
}

static ASTNode *ast_alloc(ASTNodeType type) {
    ASTNode *node = (ASTNode *)calloc(1, sizeof(ASTNode));
    node->type = type;
    node->var_type = TYPE_INT; /* 默认 */
    return node;
}

ASTNode *ast_new_program(void) {
    ASTNode *node = ast_alloc(AST_PROGRAM);
    node->stmt_cap = 16;
    node->stmts = (ASTNode **)malloc(sizeof(ASTNode *) * node->stmt_cap);
    node->stmt_count = 0;
    return node;
}

ASTNode *ast_new_import(const char *path) {
    ASTNode *node = ast_alloc(AST_IMPORT);
    node->value = safe_strdup(path);
    return node;
}

ASTNode *ast_new_block(void) {
    ASTNode *node = ast_alloc(AST_BLOCK);
    node->stmt_cap = 8;
    node->stmts = (ASTNode **)malloc(sizeof(ASTNode *) * node->stmt_cap);
    node->stmt_count = 0;
    return node;
}

ASTNode *ast_new_func_def(VarType ret_type, const char *name,
                          ASTNode **params, VarType *param_types, int param_count,
                          int *is_array_param, ASTNode *body) {
    ASTNode *node = ast_alloc(AST_FUNC_DEF);
    node->func_ret_type = ret_type;
    node->func_name = strdup(name);
    node->params = params;
    node->param_types = param_types;
    node->param_count = param_count;
    node->is_array_param = is_array_param;
    node->func_body = body;
    return node;
}

ASTNode *ast_new_extern_decl(VarType ret_type, const char *name,
                             ASTNode **params, VarType *param_types, int param_count,
                             int *is_array_param, int is_extern_decl) {
    ASTNode *node = ast_alloc(AST_EXTERN_DECL);
    node->func_ret_type = ret_type;
    node->func_name = strdup(name);
    node->params = params;
    node->param_types = param_types;
    node->param_count = param_count;
    node->is_array_param = is_array_param;
    node->is_extern_decl = is_extern_decl;
    node->func_body = NULL;
    return node;
}

ASTNode *ast_new_var_decl(VarType type, const char *name, ASTNode *init) {
    ASTNode *node = ast_alloc(AST_VAR_DECL);
    node->var_type = type;
    node->var_name = safe_strdup(name);
    node->var_init = init;
    return node;
}

ASTNode *ast_new_array_decl(VarType type, const char *name, int size) {
    ASTNode *node = ast_alloc(AST_ARRAY_DECL);
    node->var_type = type;
    node->array_name = safe_strdup(name);
    node->array_size = size;
    return node;
}

ASTNode *ast_new_assign(const char *name, ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_ASSIGN);
    node->assign_name = safe_strdup(name);
    node->assign_expr = expr;
    return node;
}

ASTNode *ast_new_array_assign(const char *name, ASTNode *index, ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_ARRAY_ASSIGN);
    node->array_assign_name = safe_strdup(name);
    node->array_index = index;
    node->array_assign_expr = expr;
    return node;
}

ASTNode *ast_new_if(ASTNode *cond, ASTNode *body, ASTNode *else_body) {
    ASTNode *node = ast_alloc(AST_IF);
    node->if_cond = cond;
    node->if_body = body;
    node->else_body = else_body;
    return node;
}

ASTNode *ast_new_while(ASTNode *cond, ASTNode *body) {
    ASTNode *node = ast_alloc(AST_WHILE);
    node->while_cond = cond;
    node->while_body = body;
    return node;
}

ASTNode *ast_new_return(ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_RETURN);
    node->expr = expr;
    return node;
}

ASTNode *ast_new_continue(void) {
    return ast_alloc(AST_CONTINUE);
}

ASTNode *ast_new_break(void) {
    return ast_alloc(AST_BREAK);
}

ASTNode *ast_new_expr_stmt(ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_EXPR_STMT);
    node->expr = expr;
    return node;
}

ASTNode *ast_new_binary(const char *op, ASTNode *left, ASTNode *right) {
    ASTNode *node = ast_alloc(AST_BINARY);
    node->binary_op = safe_strdup(op);
    node->left = left;
    node->right = right;
    return node;
}

ASTNode *ast_new_unary(const char *op, ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_UNARY);
    node->unary_op = safe_strdup(op);
    node->unary_expr = expr;
    return node;
}

ASTNode *ast_new_number(const char *value) {
    ASTNode *node = ast_alloc(AST_NUMBER);
    node->value = strdup(value);
    return node;
}

ASTNode *ast_new_float(const char *value) {
    ASTNode *node = ast_alloc(AST_FLOAT);
    node->value = strdup(value);
    return node;
}

ASTNode *ast_new_string(const char *value) {
    ASTNode *node = ast_alloc(AST_STRING);
    node->value = strdup(value);
    return node;
}

ASTNode *ast_new_ident(const char *name) {
    ASTNode *node = ast_alloc(AST_IDENT);
    node->value = strdup(name);
    return node;
}

ASTNode *ast_new_array_access(const char *name, ASTNode *index) {
    ASTNode *node = ast_alloc(AST_ARRAY_ACCESS);
    node->array_access_name = safe_strdup(name);
    node->array_access_index = index;
    return node;
}

ASTNode *ast_new_func_call(const char *name, ASTNode **args, int arg_count) {
    ASTNode *node = ast_alloc(AST_FUNC_CALL);
    node->call_name = safe_strdup(name);
    node->args = args;
    node->arg_count = arg_count;
    return node;
}

ASTNode *ast_new_null(void) {
    return ast_alloc(AST_NULL);
}

ASTNode *ast_new_cast(VarType target_type, ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_CAST);
    node->var_type = target_type;
    node->expr = expr;
    return node;
}

ASTNode *ast_new_deref_assign(ASTNode *target, ASTNode *value) {
    ASTNode *node = ast_alloc(AST_DEREF_ASSIGN);
    node->deref_target = target;
    node->deref_value = value;
    return node;
}

void ast_add_stmt(ASTNode *block, ASTNode *stmt) {
    if (block->stmt_count >= block->stmt_cap) {
        block->stmt_cap *= 2;
        block->stmts = (ASTNode **)realloc(block->stmts, sizeof(ASTNode *) * block->stmt_cap);
    }
    block->stmts[block->stmt_count++] = stmt;
}

void ast_free(ASTNode *node) {
    if (!node) return;

    int i;
    switch (node->type) {
        case AST_IMPORT:
            free(node->value);
            break;

        case AST_PROGRAM:
            free(node->module_name);
            for (i = 0; i < node->stmt_count; i++) {
                ast_free(node->stmts[i]);
            }
            free(node->stmts);
            break;

        case AST_BLOCK:
            for (i = 0; i < node->stmt_count; i++) {
                ast_free(node->stmts[i]);
            }
            free(node->stmts);
            break;

        case AST_EXTERN_DECL:
            free(node->func_name);
            for (i = 0; i < node->param_count; i++) {
                ast_free(node->params[i]);
            }
            free(node->params);
            free(node->param_types);
            free(node->is_array_param);
            break;

        case AST_FUNC_DEF:
            free(node->func_name);
            for (i = 0; i < node->param_count; i++) {
                ast_free(node->params[i]);
            }
            free(node->params);
            free(node->param_types);
            free(node->is_array_param);
            ast_free(node->func_body);
            break;

        case AST_VAR_DECL:
            free(node->var_name);
            ast_free(node->var_init);
            break;

        case AST_ARRAY_DECL:
            free(node->array_name);
            break;

        case AST_ASSIGN:
            free(node->assign_name);
            ast_free(node->assign_expr);
            break;

        case AST_ARRAY_ASSIGN:
            free(node->array_assign_name);
            ast_free(node->array_index);
            ast_free(node->array_assign_expr);
            break;

        case AST_DEREF_ASSIGN:
            ast_free(node->deref_target);
            ast_free(node->deref_value);
            break;

        case AST_IF:
            ast_free(node->if_cond);
            ast_free(node->if_body);
            ast_free(node->else_body);
            break;

        case AST_WHILE:
            ast_free(node->while_cond);
            ast_free(node->while_body);
            break;

        case AST_RETURN:
        case AST_EXPR_STMT:
        case AST_CAST:
            ast_free(node->expr);
            break;

        case AST_BINARY:
            free(node->binary_op);
            ast_free(node->left);
            ast_free(node->right);
            break;

        case AST_UNARY:
            free(node->unary_op);
            ast_free(node->unary_expr);
            break;

        case AST_NUMBER:
        case AST_FLOAT:
        case AST_IDENT:
        case AST_STRING:
        case AST_NULL:
            free(node->value);
            break;

        case AST_ARRAY_ACCESS:
            free(node->array_access_name);
            ast_free(node->array_access_index);
            break;

        case AST_FUNC_CALL:
            free(node->call_name);
            for (i = 0; i < node->arg_count; i++) {
                ast_free(node->args[i]);
            }
            free(node->args);
            break;

        default:
            break;
    }

    free(node);
}

static void print_indent(int indent) {
    for (int i = 0; i < indent; i++) printf("  ");
}

void ast_print(ASTNode *node, int indent) {
    if (!node) return;
    print_indent(indent);

    switch (node->type) {
        case AST_IMPORT:
            printf("IMPORT: %s\n", node->value);
            break;

        case AST_PROGRAM:
            if (node->module_name)
                printf("PROGRAM: %s\n", node->module_name);
            else
                printf("PROGRAM\n");
            for (int i = 0; i < node->stmt_count; i++)
                ast_print(node->stmts[i], indent + 1);
            break;

        case AST_EXTERN_DECL:
            printf("EXTERN_DECL: %s %s (params: %d)\n",
                   var_type_name(node->func_ret_type), node->func_name, node->param_count);
            break;

        case AST_FUNC_DEF:
            printf("FUNC_DEF: %s %s (params: %d)\n",
                   var_type_name(node->func_ret_type), node->func_name, node->param_count);
            ast_print(node->func_body, indent + 1);
            break;

        case AST_BLOCK:
            printf("BLOCK\n");
            for (int i = 0; i < node->stmt_count; i++)
                ast_print(node->stmts[i], indent + 1);
            break;

        case AST_VAR_DECL:
            printf("VAR_DECL: %s %s\n", var_type_name(node->var_type), node->var_name);
            if (node->var_init) ast_print(node->var_init, indent + 1);
            break;

        case AST_ARRAY_DECL:
            printf("ARRAY_DECL: %s %s[%d]\n",
                   var_type_name(node->var_type), node->array_name, node->array_size);
            break;

        case AST_ASSIGN:
            printf("ASSIGN: %s\n", node->assign_name);
            ast_print(node->assign_expr, indent + 1);
            break;

        case AST_ARRAY_ASSIGN:
            printf("ARRAY_ASSIGN: %s\n", node->array_assign_name);
            ast_print(node->array_index, indent + 1);
            ast_print(node->array_assign_expr, indent + 1);
            break;

        case AST_DEREF_ASSIGN:
            printf("DEREFERENCE_ASSIGN\n");
            ast_print(node->deref_target, indent + 1);
            ast_print(node->deref_value, indent + 1);
            break;

        case AST_IF:
            printf("IF\n");
            printf("  COND:\n");
            ast_print(node->if_cond, indent + 2);
            printf("  THEN:\n");
            ast_print(node->if_body, indent + 2);
            if (node->else_body) {
                printf("  ELSE:\n");
                ast_print(node->else_body, indent + 2);
            }
            break;

        case AST_WHILE:
            printf("WHILE\n");
            ast_print(node->while_cond, indent + 1);
            ast_print(node->while_body, indent + 1);
            break;

        case AST_RETURN:
            printf("RETURN\n");
            if (node->expr) ast_print(node->expr, indent + 1);
            break;
        case AST_CONTINUE:
            printf("CONTINUE\n");
            break;
        case AST_BREAK:
            printf("BREAK\n");
            break;
        case AST_EXPR_STMT:
            printf("EXPR_STMT\n");
            ast_print(node->expr, indent + 1);
            break;

        case AST_BINARY:
            printf("BINARY: %s\n", node->binary_op);
            ast_print(node->left, indent + 1);
            ast_print(node->right, indent + 1);
            break;

        case AST_UNARY:
            printf("UNARY: %s\n", node->unary_op);
            ast_print(node->unary_expr, indent + 1);
            break;

        case AST_CAST:
            printf("CAST: %s\n", var_type_name(node->var_type));
            ast_print(node->expr, indent + 1);
            break;

        case AST_NULL:
            printf("NULL\n");
            break;

        case AST_NUMBER:
            printf("NUMBER: %s\n", node->value);
            break;

        case AST_FLOAT:
            printf("FLOAT: %s\n", node->value);
            break;

        case AST_STRING:
            printf("STRING: \"%s\"\n", node->value);
            break;

        case AST_IDENT:
            printf("IDENT: %s\n", node->value);
            break;

        case AST_ARRAY_ACCESS:
            printf("ARRAY_ACCESS: %s\n", node->array_access_name);
            ast_print(node->array_access_index, indent + 1);
            break;

        case AST_FUNC_CALL:
            printf("FUNC_CALL: %s\n", node->call_name);
            for (int i = 0; i < node->arg_count; i++)
                ast_print(node->args[i], indent + 1);
            break;

        default:
            printf("UNKNOWN\n");
            break;
    }
}
