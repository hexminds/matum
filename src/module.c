#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lexer.h"
#include "module.h"
#include "parser.h"
#include "utils.h"

#define MODULE_PATH_CAP 4096

typedef struct {
    char *path;
    ASTNode *ast;
    int state;
} Module;

typedef struct {
    Module *items;
    int count;
    int capacity;
    int had_error;
} ModuleList;

typedef struct {
    const char *names[512];
    int count;
} LocalNames;

static int canonicalize_path(const char *path, char *out, size_t out_size) {
#ifdef _WIN32
    return _fullpath(out, path, out_size) != NULL;
#else
    return realpath(path, out) != NULL;
#endif
}

static int resolve_import_path(const char *module_path, const char *import_path,
                               char *out, size_t out_size) {
    int absolute = import_path[0] == '/' || import_path[0] == '\\';
#ifdef _WIN32
    absolute = absolute || (isalpha((unsigned char)import_path[0]) &&
                            import_path[1] == ':');
#endif
    char candidate[MODULE_PATH_CAP];
    if (absolute) {
        if (snprintf(candidate, sizeof(candidate), "%s", import_path) >=
            (int)sizeof(candidate))
            return 0;
    } else {
        const char *slash = strrchr(module_path, '/');
        const char *backslash = strrchr(module_path, '\\');
        if (backslash && (!slash || backslash > slash))
            slash = backslash;
        size_t directory_length = slash ? (size_t)(slash - module_path + 1) : 0;
        if (directory_length + strlen(import_path) + 1 > sizeof(candidate))
            return 0;
        memcpy(candidate, module_path, directory_length);
        strcpy(candidate + directory_length, import_path);
    }
    return canonicalize_path(candidate, out, out_size);
}

static int find_module(const ModuleList *modules, const char *path) {
    for (int i = 0; i < modules->count; i++) {
        if (strcmp(modules->items[i].path, path) == 0)
            return i;
    }
    return -1;
}

static ASTNode *parse_module_source(const char *source, int *had_error) {
    Lexer *lexer = lexer_new(source);
    int token_count = 0;
    Token **tokens = lexer_tokenize(lexer, &token_count);
    Parser *parser = parser_new(tokens, token_count);
    ASTNode *ast = parser_parse_program(parser);
    *had_error = parser->had_error;

    parser_free(parser);
    for (int i = 0; i < token_count; i++)
        token_free(tokens[i]);
    free(tokens);
    lexer_free(lexer);
    return ast;
}

static int load_module(ModuleList *modules, const char *path, ASTNode *provided_ast) {
    char canonical_path[MODULE_PATH_CAP];
    if (!canonicalize_path(path, canonical_path, sizeof(canonical_path))) {
        fprintf(stderr, "module error: cannot resolve module path '%s'\n", path);
        modules->had_error = 1;
        ast_free(provided_ast);
        return -1;
    }

    int existing = find_module(modules, canonical_path);
    if (existing >= 0) {
        if (provided_ast)
            ast_free(provided_ast);
        if (modules->items[existing].state == 1) {
            fprintf(stderr, "module error: circular import involving '%s'\n",
                    canonical_path);
            modules->had_error = 1;
            return -1;
        }
        return existing;
    }

    if (modules->count == modules->capacity) {
        int next_capacity = modules->capacity ? modules->capacity * 2 : 8;
        Module *next_items = (Module *)realloc(
            modules->items, sizeof(Module) * (size_t)next_capacity);
        if (!next_items) {
            fprintf(stderr, "module error: out of memory while loading modules\n");
            modules->had_error = 1;
            ast_free(provided_ast);
            return -1;
        }
        modules->items = next_items;
        modules->capacity = next_capacity;
    }

    int module_index = modules->count++;
    modules->items[module_index].path = strdup(canonical_path);
    modules->items[module_index].ast = provided_ast;
    modules->items[module_index].state = 1;

    if (!provided_ast) {
        char *source = read_file(canonical_path);
        if (!source) {
            modules->had_error = 1;
            return -1;
        }
        int parse_error = 0;
        modules->items[module_index].ast = parse_module_source(source, &parse_error);
        free(source);
        if (parse_error) {
            fprintf(stderr, "module error: parse failed in '%s'\n", canonical_path);
            modules->had_error = 1;
            return -1;
        }
    }

    ASTNode *ast = modules->items[module_index].ast;
    for (int i = 0; i < ast->stmt_count && !modules->had_error; i++) {
        ASTNode *stmt = ast->stmts[i];
        if (stmt->type != AST_IMPORT)
            continue;
        char imported_path[MODULE_PATH_CAP];
        if (!resolve_import_path(canonical_path, stmt->value,
                                 imported_path, sizeof(imported_path))) {
            fprintf(stderr, "module error: cannot resolve import '%s' from '%s'\n",
                    stmt->value, canonical_path);
            modules->had_error = 1;
            break;
        }
        load_module(modules, imported_path, NULL);
    }

    if (!modules->had_error)
        modules->items[module_index].state = 2;
    return module_index;
}

static int module_import_index(const ModuleList *modules, int module_index,
                               const char *import_path) {
    char resolved[MODULE_PATH_CAP];
    if (!resolve_import_path(modules->items[module_index].path, import_path,
                             resolved, sizeof(resolved)))
        return -1;
    return find_module(modules, resolved);
}

static int is_function_decl(const ASTNode *node) {
    return node->type == AST_FUNC_DEF || node->type == AST_EXTERN_DECL;
}

static const char *decl_name(const ASTNode *node) {
    if (is_function_decl(node))
        return node->func_name;
    if (node->type == AST_VAR_DECL)
        return node->var_name;
    if (node->type == AST_ARRAY_DECL)
        return node->array_name;
    return NULL;
}

static int module_has_symbol(const Module *module, const char *name,
                             int want_function, int want_exported,
                             int want_private) {
    ASTNode *ast = module->ast;
    for (int i = 0; i < ast->stmt_count; i++) {
        ASTNode *node = ast->stmts[i];
        const char *name_in_decl = decl_name(node);
        if (!name_in_decl || strcmp(name_in_decl, name) != 0)
            continue;
        if (want_function != is_function_decl(node))
            continue;
        if (want_exported && !node->is_exported)
            continue;
        if (want_private && node->is_exported)
            continue;
        if (node->type == AST_EXTERN_DECL && node->is_extern_decl)
            continue;
        return 1;
    }
    return 0;
}

static int module_has_local_function(const Module *module, const char *name) {
    return module_has_symbol(module, name, 1, 0, 0);
}

static int module_has_local_variable(const Module *module, const char *name) {
    return module_has_symbol(module, name, 0, 0, 0);
}

static int module_has_private_variable(const Module *module, const char *name) {
    return module_has_symbol(module, name, 0, 0, 1);
}

static int module_imports_symbol(const ModuleList *modules, int module_index,
                                 const char *name, int want_function,
                                 int want_exported, int want_private) {
    ASTNode *ast = modules->items[module_index].ast;
    for (int i = 0; i < ast->stmt_count; i++) {
        ASTNode *stmt = ast->stmts[i];
        if (stmt->type != AST_IMPORT)
            continue;
        int imported = module_import_index(modules, module_index, stmt->value);
        if (imported >= 0 &&
            module_has_symbol(&modules->items[imported], name, want_function,
                              want_exported, want_private))
            return 1;
    }
    return 0;
}

static int validate_module_imports(const ModuleList *modules) {
    int failed = 0;
    for (int m = 0; m < modules->count; m++) {
        ASTNode *ast = modules->items[m].ast;
        for (int i = 0; i < ast->stmt_count; i++) {
            ASTNode *import_a = ast->stmts[i];
            if (import_a->type != AST_IMPORT)
                continue;
            int module_a = module_import_index(modules, m, import_a->value);
            if (module_a < 0)
                continue;
            ASTNode *ast_a = modules->items[module_a].ast;
            for (int j = 0; j < ast_a->stmt_count; j++) {
                ASTNode *symbol_a = ast_a->stmts[j];
                const char *name_a = decl_name(symbol_a);
                if (!name_a || !symbol_a->is_exported)
                    continue;
                for (int k = i + 1; k < ast->stmt_count; k++) {
                    ASTNode *import_b = ast->stmts[k];
                    if (import_b->type != AST_IMPORT)
                        continue;
                    int module_b = module_import_index(modules, m, import_b->value);
                    if (module_b < 0 || module_b == module_a)
                        continue;
                    ASTNode *ast_b = modules->items[module_b].ast;
                    for (int n = 0; n < ast_b->stmt_count; n++) {
                        ASTNode *symbol_b = ast_b->stmts[n];
                        const char *name_b = decl_name(symbol_b);
                        if (name_b && symbol_b->is_exported &&
                            strcmp(name_a, name_b) == 0) {
                            fprintf(stderr,
                                    "module error: imported symbol '%s' is ambiguous in '%s'\n",
                                    name_a, modules->items[m].path);
                            failed = 1;
                        }
                    }
                }
                if (module_has_symbol(&modules->items[m], name_a,
                                      is_function_decl(symbol_a), 0, 0)) {
                    fprintf(stderr,
                            "module error: local symbol '%s' conflicts with an imported export in '%s'\n",
                            name_a, modules->items[m].path);
                    failed = 1;
                }
            }
        }
    }
    return failed;
}

static int validate_module_names(const ModuleList *modules) {
    int failed = 0;
    for (int i = 0; i < modules->count; i++) {
        const char *name = modules->items[i].ast->module_name;
        if (!name)
            continue;
        for (int j = 0; j < i; j++) {
            const char *other_name = modules->items[j].ast->module_name;
            if (other_name && strcmp(name, other_name) == 0) {
                fprintf(stderr,
                        "module error: duplicate module name '%s' in '%s' and '%s'\n",
                        name, modules->items[j].path, modules->items[i].path);
                failed = 1;
            }
        }
    }
    return failed;
}

static int local_contains(const LocalNames *locals, const char *name) {
    for (int i = 0; i < locals->count; i++) {
        if (strcmp(locals->names[i], name) == 0)
            return 1;
    }
    return 0;
}

static void replace_name(char **target, const char *new_name) {
    free(*target);
    *target = strdup(new_name);
}

static void mangle_name(char **target, int module_index) {
    char mangled[MODULE_PATH_CAP];
    snprintf(mangled, sizeof(mangled), "__m%d_%s", module_index, *target);
    replace_name(target, mangled);
}

static void rewrite_expr(ASTNode *node, ModuleList *modules, int module_index,
                         LocalNames *locals);

static void report_private_variable_access(ModuleList *modules, int module_index,
                                           const char *name) {
    if (module_imports_symbol(modules, module_index, name, 0, 0, 1) &&
        !module_imports_symbol(modules, module_index, name, 0, 1, 0)) {
        fprintf(stderr,
                "module error: variable '%s' is private in an imported module of '%s'\n",
                name, modules->items[module_index].path);
        modules->had_error = 1;
    }
}

static void rewrite_block(ASTNode *block, ModuleList *modules, int module_index,
                          LocalNames *locals) {
    int scope_start = locals->count;
    for (int i = 0; i < block->stmt_count; i++) {
        ASTNode *stmt = block->stmts[i];
        switch (stmt->type) {
            case AST_VAR_DECL:
                rewrite_expr(stmt->var_init, modules, module_index, locals);
                if (locals->count < (int)(sizeof(locals->names) / sizeof(locals->names[0])))
                    locals->names[locals->count++] = stmt->var_name;
                break;
            case AST_ARRAY_DECL:
                if (locals->count < (int)(sizeof(locals->names) / sizeof(locals->names[0])))
                    locals->names[locals->count++] = stmt->array_name;
                break;
            case AST_ASSIGN:
                if (!local_contains(locals, stmt->assign_name) &&
                    module_index != 0 &&
                    module_has_private_variable(&modules->items[module_index],
                                               stmt->assign_name))
                    mangle_name(&stmt->assign_name, module_index);
                else if (!local_contains(locals, stmt->assign_name) &&
                         !module_has_local_variable(&modules->items[module_index],
                                                    stmt->assign_name))
                    report_private_variable_access(modules, module_index,
                                                   stmt->assign_name);
                rewrite_expr(stmt->assign_expr, modules, module_index, locals);
                break;
            case AST_ARRAY_ASSIGN:
                if (!local_contains(locals, stmt->array_assign_name) &&
                    module_index != 0 &&
                    module_has_private_variable(&modules->items[module_index],
                                               stmt->array_assign_name))
                    mangle_name(&stmt->array_assign_name, module_index);
                else if (!local_contains(locals, stmt->array_assign_name) &&
                         !module_has_local_variable(&modules->items[module_index],
                                                    stmt->array_assign_name))
                    report_private_variable_access(modules, module_index,
                                                   stmt->array_assign_name);
                rewrite_expr(stmt->array_index, modules, module_index, locals);
                rewrite_expr(stmt->array_assign_expr, modules, module_index, locals);
                break;
            case AST_IF:
                rewrite_expr(stmt->if_cond, modules, module_index, locals);
                rewrite_block(stmt->if_body, modules, module_index, locals);
                if (stmt->else_body)
                    rewrite_block(stmt->else_body, modules, module_index, locals);
                break;
            case AST_WHILE:
                rewrite_expr(stmt->while_cond, modules, module_index, locals);
                rewrite_block(stmt->while_body, modules, module_index, locals);
                break;
            case AST_RETURN:
            case AST_EXPR_STMT:
                rewrite_expr(stmt->expr, modules, module_index, locals);
                break;
            case AST_DEREF_ASSIGN:
                rewrite_expr(stmt->deref_target, modules, module_index, locals);
                rewrite_expr(stmt->deref_value, modules, module_index, locals);
                break;
            case AST_BLOCK:
                rewrite_block(stmt, modules, module_index, locals);
                break;
            default:
                break;
        }
    }
    locals->count = scope_start;
}

static void rewrite_expr(ASTNode *node, ModuleList *modules, int module_index,
                         LocalNames *locals) {
    if (!node)
        return;
    Module *module = &modules->items[module_index];
    switch (node->type) {
        case AST_IDENT:
            if (!local_contains(locals, node->value) &&
                module_index != 0 &&
                module_has_private_variable(module, node->value))
                mangle_name(&node->value, module_index);
            else if (!local_contains(locals, node->value) &&
                     !module_has_local_variable(module, node->value))
                report_private_variable_access(modules, module_index, node->value);
            break;
        case AST_ARRAY_ACCESS:
            if (!local_contains(locals, node->array_access_name) &&
                module_index != 0 &&
                module_has_private_variable(module, node->array_access_name))
                mangle_name(&node->array_access_name, module_index);
            else if (!local_contains(locals, node->array_access_name) &&
                     !module_has_local_variable(module, node->array_access_name))
                report_private_variable_access(modules, module_index,
                                               node->array_access_name);
            rewrite_expr(node->array_access_index, modules, module_index, locals);
            break;
        case AST_FUNC_CALL:
            if (module_has_local_function(module, node->call_name)) {
                ASTNode *decl = NULL;
                for (int i = 0; i < module->ast->stmt_count; i++) {
                    ASTNode *candidate = module->ast->stmts[i];
                    if (is_function_decl(candidate) &&
                        strcmp(candidate->func_name, node->call_name) == 0) {
                        decl = candidate;
                        break;
                    }
                }
                if (module_index != 0 && decl && !decl->is_exported &&
                    !(decl->type == AST_EXTERN_DECL && decl->is_extern_decl))
                    mangle_name(&node->call_name, module_index);
            } else if (module_imports_symbol(modules, module_index,
                                             node->call_name, 1, 0, 1) &&
                       !module_imports_symbol(modules, module_index,
                                              node->call_name, 1, 1, 0)) {
                fprintf(stderr,
                        "module error: function '%s' is private in an imported module of '%s'\n",
                        node->call_name, module->path);
                modules->had_error = 1;
            }
            for (int i = 0; i < node->arg_count; i++)
                rewrite_expr(node->args[i], modules, module_index, locals);
            break;
        case AST_BINARY:
            rewrite_expr(node->left, modules, module_index, locals);
            rewrite_expr(node->right, modules, module_index, locals);
            break;
        case AST_UNARY:
            rewrite_expr(node->unary_expr, modules, module_index, locals);
            break;
        case AST_CAST:
        case AST_RETURN:
        case AST_EXPR_STMT:
            rewrite_expr(node->expr, modules, module_index, locals);
            break;
        default:
            break;
    }
}

static void rewrite_module_private_symbols(ModuleList *modules, int module_index) {
    Module *module = &modules->items[module_index];
    for (int i = 0; i < module->ast->stmt_count; i++) {
        ASTNode *stmt = module->ast->stmts[i];
        if (stmt->type == AST_FUNC_DEF) {
            LocalNames locals = {{0}, 0};
            for (int p = 0; p < stmt->param_count &&
                            locals.count < (int)(sizeof(locals.names) / sizeof(locals.names[0])); p++)
                locals.names[locals.count++] = stmt->params[p]->value;
            rewrite_block(stmt->func_body, modules, module_index, &locals);
        } else if (stmt->type == AST_VAR_DECL) {
            LocalNames locals = {{0}, 0};
            rewrite_expr(stmt->var_init, modules, module_index, &locals);
        }
    }
    if (module_index == 0)
        return;
    for (int i = 0; i < module->ast->stmt_count; i++) {
        ASTNode *stmt = module->ast->stmts[i];
        if (!stmt->is_exported) {
            if (stmt->type == AST_FUNC_DEF ||
                (stmt->type == AST_EXTERN_DECL && !stmt->is_extern_decl))
                mangle_name(&stmt->func_name, module_index);
            else if (stmt->type == AST_VAR_DECL)
                mangle_name(&stmt->var_name, module_index);
            else if (stmt->type == AST_ARRAY_DECL)
                mangle_name(&stmt->array_name, module_index);
        }
    }
}

static void free_modules(ModuleList *modules) {
    for (int i = 0; i < modules->count; i++) {
        free(modules->items[i].path);
        ast_free(modules->items[i].ast);
    }
    free(modules->items);
}

ASTNode *module_load_program(const char *root_path, ASTNode *root_ast,
                             int *had_error) {
    ModuleList modules = {0};
    if (load_module(&modules, root_path, root_ast) < 0)
        modules.had_error = 1;

    if (!modules.had_error && validate_module_names(&modules))
        modules.had_error = 1;
    if (!modules.had_error && validate_module_imports(&modules))
        modules.had_error = 1;
    for (int i = 0; i < modules.count && !modules.had_error; i++)
        rewrite_module_private_symbols(&modules, i);

    if (modules.had_error) {
        *had_error = 1;
        free_modules(&modules);
        return NULL;
    }

    ASTNode *program = ast_new_program();
    if (modules.count > 0 && modules.items[0].ast->module_name)
        program->module_name = strdup(modules.items[0].ast->module_name);
    for (int m = modules.count - 1; m >= 0; m--) {
        ASTNode *module_ast = modules.items[m].ast;
        for (int i = 0; i < module_ast->stmt_count; i++) {
            ASTNode *stmt = module_ast->stmts[i];
            if (stmt->type == AST_IMPORT) {
                ast_free(stmt);
                continue;
            }
            ast_add_stmt(program, stmt);
        }
        free(module_ast->stmts);
        free(module_ast->module_name);
        free(module_ast);
        modules.items[m].ast = NULL;
    }
    for (int i = 0; i < modules.count; i++)
        free(modules.items[i].path);
    free(modules.items);
    *had_error = 0;
    return program;
}
