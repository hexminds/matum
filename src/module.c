/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "module.h"
#include "lexer.h"
#include "parser.h"
#include "platform/platform.h"
#include "utils.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MODULE_PATH_CAP 4096
#define MODULE_MAX_SEARCH_PATHS 32

static char *g_search_paths[MODULE_MAX_SEARCH_PATHS];
static int g_search_path_count = 0;

void module_clear_search_paths(void) {
    for (int i = 0; i < g_search_path_count; i++) {
        free(g_search_paths[i]);
        g_search_paths[i] = NULL;
    }
    g_search_path_count = 0;
}

int module_add_search_path(const char *dir) {
    if (!dir || !*dir)
        return 0;
    for (int i = 0; i < g_search_path_count; i++) {
        if (strcmp(g_search_paths[i], dir) == 0)
            return 1;
    }
    if (g_search_path_count >= MODULE_MAX_SEARCH_PATHS) {
        diag_error(NULL, 0, 0, "too many library search paths (max %d)", MODULE_MAX_SEARCH_PATHS);
        return 0;
    }
    g_search_paths[g_search_path_count++] = strdup(dir);
    return 1;
}

int module_search_path_count(void) { return g_search_path_count; }

const char *module_search_path_at(int index) {
    if (index < 0 || index >= g_search_path_count)
        return NULL;
    return g_search_paths[index];
}

/* 一个顶层符号（函数、全局变量、数组、类型）。 */
typedef struct {
    char *name;      /* 源码中声明的名字 */
    char *ns_name;   /* 逻辑 namespace（来自声明所在源文件，放宽模式） */
    char *canonical; /* 命名空间化后的名字 */
    ASTNode *decl;   /* 声明节点 */
    int is_function;
    int is_type;
    int is_enum;
    int is_exported;
    Visibility visibility;
    int is_external; /* extern 声明，或本模块内没有定义的前向声明 */
} ModuleSymbol;

typedef struct {
    char *alias;
    int module_index;
} ModuleAlias;

typedef struct {
    char *local_name;
    int target_mod;
    ModuleSymbol *sym;
} UseBinding;

typedef struct {
    char *path;
    ASTNode *ast;
    int state;
    char *package_id;   /* [package].id（仅 matum.toml 声明的 [[module]] 使用） */
    int is_root;        /* 1 = 入口/根模块（保留原名以维持入口点） */
    int is_prelude;     /* 1 = C11 前端按文件独立加载的预置库单元 */
    int is_from_lib;    /* 1 = 通过模块搜索路径加载的库模块（如 src/lib/*.mtm） */
    int emit_order;     /* 合并到最终 AST 时的稳定排序键；-1 = 默认逆序 */
    char *pkg_mod_name; /* [[module]].name（仅多文件包模块使用） */
    char *pkg_layer;    /* [[module]].layer（可选：core/alloc/std） */
    int pkg_layer_line;
    char **pkg_deps; /* [[module]].deps（清单模式依赖图边界） */
    int pkg_dep_count;
    char *ns_name;  /* 单文件逻辑 namespace（或包模块首个 namespace 兼容字段） */
    char **stmt_ns; /* 包模块中每条 stmt 的来源源文件 namespace */
    int stmt_ns_count;
    int stmt_ns_cap;
    char *prefix; /* 命名空间前缀；根模块为空串 */
    ModuleSymbol *syms;
    int sym_count;
    int sym_cap;
    ModuleAlias *aliases;
    int alias_count;
    int alias_cap;
    UseBinding *uses;
    int use_count;
    int use_cap;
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
    return platform_canonicalize_path(path, out, out_size);
}

static int import_path_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

/* A bare library name contains no directory separator, drive letter or dot,
 * e.g. "stdio" or "stdio_intrinsics". Such names are looked up as
 * <search dir>/<name>.mtm. */
static int is_bare_library_name(const char *name) {
    if (!name || !*name)
        return 0;
    for (const char *p = name; *p; p++) {
        if (*p == '/' || *p == '\\' || *p == ':' || *p == '.')
            return 0;
    }
    return 1;
}

static int resolve_relative_import(const char *module_path, const char *relative, int append_mtm,
                                   char *out, size_t out_size) {
    const char *slash = strrchr(module_path, '/');
    const char *backslash = strrchr(module_path, '\\');
    if (backslash && (!slash || backslash > slash))
        slash = backslash;
    size_t directory_length = slash ? (size_t)(slash - module_path + 1) : 0;
    char candidate[MODULE_PATH_CAP];
    size_t needed = directory_length + strlen(relative) + (append_mtm ? 4 : 0) + 1;
    if (needed > sizeof(candidate))
        return 0;
    memcpy(candidate, module_path, directory_length);
    strcpy(candidate + directory_length, relative);
    if (append_mtm)
        strcat(candidate, ".mtm");
    if (!import_path_exists(candidate))
        return 0;
    return canonicalize_path(candidate, out, out_size);
}

static int resolve_import_path(const char *module_path, const char *import_path, char *out,
                               size_t out_size, int *out_from_lib) {
    if (out_from_lib)
        *out_from_lib = 0;
    if (is_bare_library_name(import_path)) {
        char candidate[MODULE_PATH_CAP];
        for (int i = 0; i < module_search_path_count(); i++) {
            const char *dir = module_search_path_at(i);
            if (!dir)
                continue;
            if (snprintf(candidate, sizeof(candidate), "%s/%s.mtm", dir, import_path) >=
                (int)sizeof(candidate))
                continue;
            if (!import_path_exists(candidate))
                continue;
            if (canonicalize_path(candidate, out, out_size)) {
                if (out_from_lib)
                    *out_from_lib = 1;
                return 1;
            }
        }
        /* Fall back to a sibling file next to the importing module. */
        return resolve_relative_import(module_path, import_path, 1, out, out_size);
    }

    int absolute = platform_is_abs_path(import_path);
    char candidate[MODULE_PATH_CAP];
    if (absolute) {
        if (snprintf(candidate, sizeof(candidate), "%s", import_path) >= (int)sizeof(candidate))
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

/* ADR-0030 decision 5: freestanding admits only core/alloc layers. */
static int g_reject_std_layer = 0;

void module_set_reject_std_layer(int enable) { g_reject_std_layer = enable ? 1 : 0; }

static int is_std_layer_name(const char *name) {
    return name && (strcmp(name, "std") == 0 || strncmp(name, "std::", 5) == 0 ||
                    strncmp(name, "std.", 4) == 0);
}

static void diag_std_layer_rejected(const char *path, int line, const char *name) {
    diag_error(
        path, line, 0,
        "std layer module '%s' is not allowed for --target=x64-freestanding (only core/alloc)",
        name);
}

static int find_module(const ModuleList *modules, const char *path) {
    for (int i = 0; i < modules->count; i++) {
        if (strcmp(modules->items[i].path, path) == 0)
            return i;
    }
    return -1;
}

static ASTNode *parse_module_source(const char *source, const char *path, int *had_error) {
    Lexer *lexer = lexer_new(source, path);
    int token_count = 0;
    Token **tokens = lexer_tokenize(lexer, &token_count);
    Parser *parser = parser_new(tokens, token_count, path);
    ASTNode *ast = parser_parse_program(parser);
    *had_error = parser->had_error;

    parser_free(parser);
    for (int i = 0; i < token_count; i++)
        token_free(tokens[i]);
    free(tokens);
    lexer_free(lexer);
    return ast;
}

static int find_pkg_module(const ModuleList *modules, const char *name) {
    if (!name)
        return -1;
    for (int i = 0; i < modules->count; i++) {
        if (modules->items[i].pkg_mod_name && strcmp(modules->items[i].pkg_mod_name, name) == 0)
            return i;
    }
    return -1;
}

static int load_module(ModuleList *modules, const char *path, ASTNode *provided_ast,
                       int import_line);

static void load_module_imports(ModuleList *modules, int module_index, const char *canonical_path) {
    ASTNode *ast = modules->items[module_index].ast;
    for (int i = 0; i < ast->stmt_count && !modules->had_error; i++) {
        ASTNode *stmt = ast->stmts[i];
        if (stmt->type != AST_IMPORT)
            continue;
        int pkg_idx = find_pkg_module(modules, stmt->value);
        if (pkg_idx >= 0)
            continue;
        char imported_path[MODULE_PATH_CAP];
        int from_lib = 0;
        if (!resolve_import_path(canonical_path, stmt->value, imported_path, sizeof(imported_path),
                                 &from_lib)) {
            diag_error(canonical_path, stmt->line, 0, "cannot resolve import '%s'", stmt->value);
            modules->had_error = 1;
            break;
        }
        /* 循环导入在发起这一侧报告：只有这里的 path/line 指向真正越界的
           import 语句；交给下一层 load_module 报会把行号挂到被导入文件上。 */
        int target = find_module(modules, imported_path);
        if (target >= 0 && modules->items[target].state == 1) {
            diag_error(canonical_path, stmt->line, 0, "circular import");
            modules->had_error = 1;
            break;
        }
        int target_idx = load_module(modules, imported_path, NULL, stmt->line);
        if (target_idx < 0)
            break;
        if (from_lib)
            modules->items[target_idx].is_from_lib = 1;
        if (g_reject_std_layer && modules->items[target_idx].ast &&
            is_std_layer_name(modules->items[target_idx].ast->namespace_name)) {
            diag_std_layer_rejected(canonical_path, stmt->line,
                                    modules->items[target_idx].ast->namespace_name);
            modules->had_error = 1;
            break;
        }
    }
}

static int load_module(ModuleList *modules, const char *path, ASTNode *provided_ast,
                       int import_line) {
    char canonical_path[MODULE_PATH_CAP];
    if (!canonicalize_path(path, canonical_path, sizeof(canonical_path))) {
        diag_error(NULL, 0, 0, "cannot resolve module path '%s'", path);
        modules->had_error = 1;
        ast_free(provided_ast);
        return -1;
    }

    int existing = find_module(modules, canonical_path);
    if (existing >= 0) {
        if (provided_ast)
            ast_free(provided_ast);
        if (modules->items[existing].state == 1) {
            diag_error(canonical_path, import_line, 0, "circular import");
            modules->had_error = 1;
            return -1;
        }
        return existing;
    }

    if (modules->count == modules->capacity) {
        int next_capacity = modules->capacity ? modules->capacity * 2 : 8;
        Module *next_items =
            (Module *)realloc(modules->items, sizeof(Module) * (size_t)next_capacity);
        if (!next_items) {
            diag_error(NULL, 0, 0, "out of memory while loading modules");
            modules->had_error = 1;
            ast_free(provided_ast);
            return -1;
        }
        modules->items = next_items;
        modules->capacity = next_capacity;
    }

    int module_index = modules->count++;
    memset(&modules->items[module_index], 0, sizeof(Module));
    modules->items[module_index].emit_order = -1;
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
        modules->items[module_index].ast =
            parse_module_source(source, canonical_path, &parse_error);
        free(source);
        if (parse_error) {
            diag_error(canonical_path, 0, 0, "parse failed");
            modules->had_error = 1;
            return -1;
        }
    }

    load_module_imports(modules, module_index, canonical_path);

    if (!modules->had_error)
        modules->items[module_index].state = 2;
    return module_index;
}

static int module_import_index(const ModuleList *modules, int module_index,
                               const char *import_path) {
    int pkg_idx = find_pkg_module(modules, import_path);
    if (pkg_idx >= 0)
        return pkg_idx;
    char resolved[MODULE_PATH_CAP];
    if (!resolve_import_path(modules->items[module_index].path, import_path, resolved,
                             sizeof(resolved), NULL))
        return -1;
    return find_module(modules, resolved);
}

static int validate_module_names(const ModuleList *modules) {
    /* 逻辑 namespace 允许多个源文件/模块共同贡献（ADR-0016 v0.4）；
     * 物理 [[module]].name 唯一性由 manifest_validate_modules 校验。 */
    (void)modules;
    return 0;
}

static char *concat_names(const char *first, const char *second) {
    size_t size = strlen(first) + strlen(second) + 1;
    char *result = (char *)malloc(size);
    if (result)
        snprintf(result, size, "%s%s", first, second);
    return result;
}

/* 默认导入别名：取文件名，去掉 .mtm，其它字符替换为 '_'。
 * parser.c 使用同一规则，两者必须保持一致。 */
static char *default_alias_from_path(const char *path) {
    const char *base = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\')
            base = p + 1;
    }
    size_t length = strlen(base);
    if (length > 4 && strcmp(base + length - 4, ".mtm") == 0)
        length -= 4;

    char *alias = (char *)malloc(length + 3);
    if (!alias)
        return NULL;
    size_t out = 0;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)base[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')
            alias[out++] = (char)c;
        else
            alias[out++] = '_';
    }
    alias[out] = '\0';
    if (out == 0 || (alias[0] >= '0' && alias[0] <= '9')) {
        char *fixed = (char *)malloc(out + 3);
        if (fixed)
            snprintf(fixed, out + 3, "m_%s", alias);
        free(alias);
        return fixed;
    }
    return alias;
}

/* 根模块与预置库单元保留原名字以维持入口点和运行时符号；
 * 其它模块使用 <规范化模块名>__ 前缀。 */
static char *module_prefix_for(const char *module_name, int index, int is_root, int is_prelude) {
    if (is_root || is_prelude)
        return strdup("");

    char sanitized[520];
    size_t out = 0;
    if (module_name && *module_name) {
        for (const char *p = module_name; *p && out + 1 < sizeof(sanitized); p++) {
            unsigned char c = (unsigned char)*p;
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                c == '_')
                sanitized[out++] = (char)c;
            else
                sanitized[out++] = '_';
        }
    }
    sanitized[out] = '\0';
    if (out == 0)
        snprintf(sanitized, sizeof(sanitized), "m%d", index);
    if (!(isalpha((unsigned char)sanitized[0]) || sanitized[0] == '_')) {
        char temp[520];
        snprintf(temp, sizeof(temp), "m_%s", sanitized);
        memcpy(sanitized, temp, strlen(temp) + 1);
    }
    return concat_names(sanitized, "__");
}

static void module_add_symbol(Module *module, ASTNode *decl, const char *name, const char *ns_name,
                              int is_function, int is_type, int is_enum, int is_exported,
                              Visibility visibility) {
    if (!name)
        return;
    if (module->sym_count == module->sym_cap) {
        int next_cap = module->sym_cap ? module->sym_cap * 2 : 16;
        ModuleSymbol *next =
            (ModuleSymbol *)realloc(module->syms, sizeof(ModuleSymbol) * (size_t)next_cap);
        if (!next)
            return;
        module->syms = next;
        module->sym_cap = next_cap;
    }
    ModuleSymbol *symbol = &module->syms[module->sym_count++];
    memset(symbol, 0, sizeof(*symbol));
    symbol->name = strdup(name);
    symbol->ns_name = ns_name ? strdup(ns_name) : NULL;
    symbol->decl = decl;
    symbol->is_function = is_function;
    symbol->is_type = is_type;
    symbol->is_enum = is_enum;
    symbol->is_exported = is_exported;
    symbol->visibility = visibility;
}

/* 堆钩子保留符号（ADR-0027）：malloc/realloc/free 不参与 <模块>__<原名> 名字改编。 */
static int is_heap_hook_name(const char *name) {
    return strcmp(name, "malloc") == 0 || strcmp(name, "realloc") == 0 || strcmp(name, "free") == 0;
}

static const char *module_stmt_ns(const Module *module, int stmt_idx) {
    if (module->stmt_ns && stmt_idx >= 0 && stmt_idx < module->stmt_ns_count &&
        module->stmt_ns[stmt_idx])
        return module->stmt_ns[stmt_idx];
    if (module->ns_name)
        return module->ns_name;
    return module->ast ? module->ast->namespace_name : NULL;
}

static void module_collect_symbols(ModuleList *modules, int index) {
    Module *module = &modules->items[index];
    ASTNode *ast = module->ast;

    for (int i = 0; i < ast->stmt_count; i++) {
        ASTNode *stmt = ast->stmts[i];
        const char *ns = module_stmt_ns(module, i);
        Visibility type_vis = stmt->has_explicit_vis ? stmt->visibility : VIS_PUBLIC;
        switch (stmt->type) {
        case AST_FUNC_DEF:
            module_add_symbol(module, stmt, stmt->func_name, ns, 1, 0, 0, stmt->is_exported,
                              stmt->visibility);
            break;
        case AST_EXTERN_DECL:
            module_add_symbol(module, stmt, stmt->func_name, ns, 1, 0, 0, stmt->is_exported,
                              stmt->visibility);
            break;
        case AST_VAR_DECL:
            module_add_symbol(module, stmt, stmt->var_name, ns, 0, 0, 0, stmt->is_exported,
                              stmt->visibility);
            break;
        case AST_ARRAY_DECL:
            module_add_symbol(module, stmt, stmt->array_name, ns, 0, 0, 0, stmt->is_exported,
                              stmt->visibility);
            break;
        case AST_STRUCT_DECL:
            module_add_symbol(module, stmt, stmt->struct_name, ns, 0, 1, 0, type_vis != VIS_PRIVATE,
                              type_vis);
            break;
        case AST_TRAIT_DECL:
            module_add_symbol(module, stmt, stmt->trait_name, ns, 0, 1, 0, type_vis != VIS_PRIVATE,
                              type_vis);
            break;
        case AST_ENUM_DECL:
            module_add_symbol(module, stmt, stmt->enum_name, ns, 0, 1, 1, type_vis != VIS_PRIVATE,
                              type_vis);
            break;
        default:
            break;
        }
    }

    /* extern 声明和本模块内没有定义的前向声明都保持外部名字，
     * 例如 stdio_intrinsics 提供的编译器内建函数。 */
    for (int i = 0; i < module->sym_count; i++) {
        ModuleSymbol *symbol = &module->syms[i];
        if (symbol->decl &&
            (symbol->decl->type == AST_VAR_DECL || symbol->decl->type == AST_ARRAY_DECL) &&
            symbol->decl->is_extern_let) {
            symbol->is_external = 1;
            continue;
        }
        if (!symbol->decl || symbol->decl->type != AST_EXTERN_DECL)
            continue;
        if (symbol->decl->is_extern_decl) {
            symbol->is_external = 1;
        } else {
            int defined = 0;
            for (int j = 0; j < module->sym_count; j++) {
                if (j != i && module->syms[j].decl && module->syms[j].decl->type == AST_FUNC_DEF &&
                    strcmp(module->syms[j].name, symbol->name) == 0) {
                    defined = 1;
                    break;
                }
            }
            symbol->is_external = !defined;
        }
    }

    for (int i = 0; i < module->sym_count; i++) {
        ModuleSymbol *symbol = &module->syms[i];
        if (!module->prefix[0] || symbol->is_external || is_heap_hook_name(symbol->name))
            symbol->canonical = strdup(symbol->name);
        else
            symbol->canonical = concat_names(module->prefix, symbol->name);
    }
}

static ModuleSymbol *module_find_symbol(const Module *module, const char *name, int want_type,
                                        int want_function) {
    for (int i = 0; i < module->sym_count; i++) {
        ModuleSymbol *symbol = &module->syms[i];
        if (symbol->is_type != want_type)
            continue;
        if (strcmp(symbol->name, name) != 0)
            continue;
        if (!want_type && want_function >= 0 && symbol->is_function != want_function)
            continue;
        return symbol;
    }
    return NULL;
}

static void module_add_alias(Module *module, const char *alias, int module_index) {
    if (!alias)
        return;
    if (module->alias_count == module->alias_cap) {
        int next_cap = module->alias_cap ? module->alias_cap * 2 : 8;
        ModuleAlias *next =
            (ModuleAlias *)realloc(module->aliases, sizeof(ModuleAlias) * (size_t)next_cap);
        if (!next)
            return;
        module->aliases = next;
        module->alias_cap = next_cap;
    }
    module->aliases[module->alias_count].alias = strdup(alias);
    module->aliases[module->alias_count].module_index = module_index;
    module->alias_count++;
}

static int symbol_accessible(const Module *from_mod, const Module *target_mod,
                             const ModuleSymbol *symbol);

static void module_add_use(Module *module, const char *local_name, int target_mod,
                           ModuleSymbol *sym) {
    if (!local_name || !sym)
        return;
    if (module->use_count == module->use_cap) {
        int next_cap = module->use_cap ? module->use_cap * 2 : 8;
        UseBinding *next =
            (UseBinding *)realloc(module->uses, sizeof(UseBinding) * (size_t)next_cap);
        if (!next)
            return;
        module->uses = next;
        module->use_cap = next_cap;
    }
    module->uses[module->use_count].local_name = strdup(local_name);
    module->uses[module->use_count].target_mod = target_mod;
    module->uses[module->use_count].sym = sym;
    module->use_count++;
}

static ModuleSymbol *module_find_use(const Module *module, const char *name, int want_type,
                                     int want_function) {
    for (int i = 0; i < module->use_count; i++) {
        ModuleSymbol *sym = module->uses[i].sym;
        if (strcmp(module->uses[i].local_name, name) != 0)
            continue;
        if (sym->is_type != want_type)
            continue;
        if (!want_type && want_function >= 0 && sym->is_function != want_function)
            continue;
        return sym;
    }
    return NULL;
}

static int modules_same_package(const Module *a, const Module *b) {
    if (!a->package_id || !b->package_id || !a->package_id[0] || !b->package_id[0])
        return 0;
    return strcmp(a->package_id, b->package_id) == 0;
}

static int module_can_use_target(const Module *from_mod, const Module *target_mod) {
    if (from_mod == target_mod)
        return 1;
    if (modules_same_package(from_mod, target_mod)) {
        if (!target_mod->pkg_mod_name)
            return 1;
        for (int d = 0; d < from_mod->pkg_dep_count; d++) {
            if (strcmp(from_mod->pkg_deps[d], target_mod->pkg_mod_name) == 0)
                return 1;
        }
        return 0;
    }
    return 1;
}

static int module_has_any_symbol_in_ns(const Module *mod, const char *ns) {
    if (!ns)
        return 0;
    for (int i = 0; i < mod->sym_count; i++) {
        if (mod->syms[i].ns_name && strcmp(mod->syms[i].ns_name, ns) == 0)
            return 1;
    }
    return 0;
}

static ModuleSymbol *module_find_symbol_in_ns(const Module *mod, const char *ns, const char *name,
                                              int want_type, int want_function) {
    for (int i = 0; i < mod->sym_count; i++) {
        ModuleSymbol *symbol = &mod->syms[i];
        if (symbol->is_type != want_type)
            continue;
        if (!symbol->ns_name || strcmp(symbol->ns_name, ns) != 0)
            continue;
        if (strcmp(symbol->name, name) != 0)
            continue;
        if (!want_type && want_function >= 0 && symbol->is_function != want_function)
            continue;
        return symbol;
    }
    return NULL;
}

static void module_build_aliases(ModuleList *modules, int index) {
    Module *module = &modules->items[index];
    ASTNode *ast = module->ast;

    for (int i = 0; i < ast->stmt_count && !modules->had_error; i++) {
        ASTNode *stmt = ast->stmts[i];
        if (stmt->type == AST_USE) {
            const char *path = stmt->value;
            const char *sep = NULL;
            for (const char *p = path; *p; p++) {
                if (p[0] == ':' && p[1] == ':')
                    sep = p;
            }
            /* 先尝试把 path 作为完整 namespace（use demo::math [as alias];） */
            int ns_matched = 0;
            const char *ns_alias = stmt->import_alias ? stmt->import_alias : (sep ? sep + 2 : path);
            for (int m = 0; m < modules->count; m++) {
                if (m == index)
                    continue;
                if (!module_has_any_symbol_in_ns(&modules->items[m], path))
                    continue;
                if (!module_can_use_target(module, &modules->items[m]))
                    continue;
                module_add_alias(module, ns_alias, m);
                ns_matched = 1;
            }
            if (ns_matched)
                continue;
            if (!sep) {
                diag_error(module->path, stmt->line, 0, "unknown namespace '%s'", path);
                modules->had_error = 1;
                continue;
            }
            size_t ns_len = (size_t)(sep - path);
            char *ns_prefix = (char *)malloc(ns_len + 1);
            if (!ns_prefix)
                continue;
            memcpy(ns_prefix, path, ns_len);
            ns_prefix[ns_len] = '\0';
            const char *sym_name = sep + 2;
            const char *local_name = stmt->import_alias ? stmt->import_alias : sym_name;

            int hits = 0, denied = 0, blocked_dep = 0;
            int hit_mod = -1;
            ModuleSymbol *hit_sym = NULL;
            for (int m = 0; m < modules->count; m++) {
                if (m == index)
                    continue;
                ModuleSymbol *sym =
                    module_find_symbol_in_ns(&modules->items[m], ns_prefix, sym_name, 0, -1);
                if (!sym)
                    sym = module_find_symbol_in_ns(&modules->items[m], ns_prefix, sym_name, 1, -1);
                if (!sym)
                    continue;
                if (!module_can_use_target(module, &modules->items[m])) {
                    blocked_dep = 1;
                    continue;
                }
                if (!symbol_accessible(module, &modules->items[m], sym)) {
                    denied = 1;
                    continue;
                }
                hit_mod = m;
                hit_sym = sym;
                hits++;
            }
            free(ns_prefix);
            if (hits > 1) {
                diag_error(module->path, stmt->line, 0, "ambiguous symbol '%s'", path);
                modules->had_error = 1;
            } else if (hits == 1) {
                module_add_use(module, local_name, hit_mod, hit_sym);
            } else {
                diag_error(module->path, stmt->line, 0,
                           denied ? "symbol '%s' is private"
                                  : (blocked_dep ? "module dependency not declared for '%s'"
                                                 : "unknown symbol '%s'"),
                           path);
                modules->had_error = 1;
            }
            continue;
        }
        if (stmt->type != AST_IMPORT)
            continue;
        int imported = module_import_index(modules, index, stmt->value);
        if (imported < 0)
            continue;
        char *alias =
            stmt->import_alias ? strdup(stmt->import_alias) : default_alias_from_path(stmt->value);
        if (!alias)
            continue;

        int existing = -1;
        for (int j = 0; j < module->alias_count; j++) {
            if (strcmp(module->aliases[j].alias, alias) == 0) {
                existing = j;
                break;
            }
        }
        if (existing >= 0) {
            if (module->aliases[existing].module_index == imported) {
                free(alias);
                continue;
            }
            diag_error(module->path, stmt->line, 0, "ambiguous import alias '%s'", alias);
            modules->had_error = 1;
            free(alias);
            continue;
        }
        if (module_find_symbol(module, alias, 0, -1) || module_find_symbol(module, alias, 1, -1)) {
            diag_error(module->path, stmt->line, 0,
                       "import alias '%s' conflicts with a local declaration", alias);
            modules->had_error = 1;
        }
        module_add_alias(module, alias, imported);
        free(alias);
    }
}

static int module_alias_index(const Module *module, const char *alias) {
    for (int i = 0; i < module->alias_count; i++) {
        if (strcmp(module->aliases[i].alias, alias) == 0)
            return module->aliases[i].module_index;
    }
    return -1;
}

static char *qualified_prefix(const char *name, const char **rest) {
    const char *dot = strchr(name, '.');
    if (!dot)
        return NULL;
    size_t length = (size_t)(dot - name);
    char *prefix = (char *)malloc(length + 1);
    if (!prefix)
        return NULL;
    memcpy(prefix, name, length);
    prefix[length] = '\0';
    *rest = dot + 1;
    return prefix;
}

/* 解析类型名，返回 1=找到，0=保持原名（外部/运行时类型），-1=错误。 */
static int resolve_type_symbol(ModuleList *modules, int index, const char *name, int line,
                               ModuleSymbol **out) {
    Module *module = &modules->items[index];
    const char *rest = NULL;
    char *alias = qualified_prefix(name, &rest);
    if (alias) {
        int matched_alias = 0;
        int hits = 0;
        ModuleSymbol *found = NULL;
        for (int i = 0; i < module->alias_count; i++) {
            if (strcmp(module->aliases[i].alias, alias) != 0)
                continue;
            matched_alias = 1;
            int imported = module->aliases[i].module_index;
            ModuleSymbol *symbol = module_find_symbol(&modules->items[imported], rest, 1, -1);
            if (!symbol)
                continue;
            found = symbol;
            hits++;
        }
        free(alias);
        if (!matched_alias)
            return 0;
        if (hits > 1) {
            diag_error(module->path, line, 0, "ambiguous type '%s'", name);
            return -1;
        }
        if (hits == 1) {
            *out = found;
            return 1;
        }
        diag_error(module->path, line, 0, "unknown type '%s'", name);
        return -1;
    }

    ModuleSymbol *own = module_find_symbol(module, name, 1, -1);
    if (own) {
        *out = own;
        return 1;
    }
    ModuleSymbol *used = module_find_use(module, name, 1, -1);
    if (used) {
        *out = used;
        return 1;
    }

    int hits = 0;
    ModuleSymbol *found = NULL;
    for (int i = 0; i < module->alias_count; i++) {
        int imported = module->aliases[i].module_index;
        if (imported == index)
            continue;
        ModuleSymbol *symbol = module_find_symbol(&modules->items[imported], name, 1, -1);
        if (symbol) {
            hits++;
            found = symbol;
        }
    }
    if (hits == 1) {
        *out = found;
        return 1;
    }
    if (hits > 1) {
        diag_error(module->path, line, 0, "ambiguous type '%s'", name);
        return -1;
    }
    return 0;
}

static int symbol_accessible(const Module *from_mod, const Module *target_mod,
                             const ModuleSymbol *symbol) {
    if (from_mod == target_mod)
        return 1;
    if (from_mod->is_prelude && target_mod->is_prelude)
        return 1;
    /* ADR-0027 堆钩子是未修饰的外部符号，不施加模块私有可见性门禁
     * （如 alloc.buffer 经 alloc.heap 使用 extern realloc）。 */
    if (symbol->is_external && is_heap_hook_name(symbol->name))
        return 1;
    if (symbol->visibility == VIS_PUBLIC)
        return 1;
    if (symbol->visibility == VIS_PACKAGE)
        return modules_same_package(from_mod, target_mod);
    return 0;
}

/* 解析值符号（函数/全局变量/数组），返回 1=找到，0=保持原名，-1=错误。 */
static int resolve_value_symbol(ModuleList *modules, int index, const char *name, int want_function,
                                int line, ModuleSymbol **out) {
    Module *module = &modules->items[index];
    const char *rest = NULL;
    char *alias = qualified_prefix(name, &rest);
    if (alias) {
        int matched_alias = 0;
        int hits = 0;
        int private_seen = 0;
        int private_mod = -1;
        ModuleSymbol *found = NULL;
        for (int i = 0; i < module->alias_count; i++) {
            if (strcmp(module->aliases[i].alias, alias) != 0)
                continue;
            matched_alias = 1;
            int imported = module->aliases[i].module_index;
            ModuleSymbol *symbol =
                module_find_symbol(&modules->items[imported], rest, 0, want_function);
            if (!symbol)
                continue;
            if (!symbol_accessible(module, &modules->items[imported], symbol)) {
                private_seen = 1;
                private_mod = imported;
                continue;
            }
            found = symbol;
            hits++;
        }
        free(alias);
        if (!matched_alias)
            return 0;
        if (hits > 1) {
            diag_error(module->path, line, 0, "ambiguous symbol '%s'", name);
            return -1;
        }
        if (hits == 1) {
            *out = found;
            return 1;
        }
        if (private_seen) {
            diag_error(module->path, line, 0, "symbol '%s' is private in '%s'", name,
                       modules->items[private_mod].path);
            return -1;
        }
        diag_error(module->path, line, 0, "unknown symbol '%s'", name);
        return -1;
    }

    ModuleSymbol *own = module_find_symbol(module, name, 0, want_function);
    if (own) {
        *out = own;
        return 1;
    }
    ModuleSymbol *used = module_find_use(module, name, 0, want_function);
    if (used) {
        *out = used;
        return 1;
    }

    int hits = 0;
    ModuleSymbol *found = NULL;
    int private_seen = 0;
    for (int i = 0; i < module->alias_count; i++) {
        int imported = module->aliases[i].module_index;
        if (imported == index)
            continue;
        ModuleSymbol *symbol =
            module_find_symbol(&modules->items[imported], name, 0, want_function);
        if (!symbol)
            continue;
        if (!symbol_accessible(module, &modules->items[imported], symbol)) {
            private_seen = 1;
            continue;
        }
        hits++;
        found = symbol;
    }
    if (hits == 1) {
        *out = found;
        return 1;
    }
    if (hits > 1) {
        diag_error(module->path, line, 0, "ambiguous symbol '%s'", name);
        return -1;
    }
    if (private_seen) {
        diag_error(module->path, line, 0, "symbol '%s' is private", name);
        return -1;
    }
    return 0;
}

static int has_value_symbol(ModuleList *modules, int index, const char *name) {
    const char *rest = NULL;
    char *alias = qualified_prefix(name, &rest);
    if (alias) {
        int found = 0;
        const Module *mod = &modules->items[index];
        for (int i = 0; i < mod->alias_count; i++) {
            if (strcmp(mod->aliases[i].alias, alias) != 0)
                continue;
            int imported = mod->aliases[i].module_index;
            if (module_find_symbol(&modules->items[imported], rest, 0, -1)) {
                found = 1;
                break;
            }
        }
        free(alias);
        return found;
    }
    if (module_find_symbol(&modules->items[index], name, 0, -1))
        return 1;
    Module *module = &modules->items[index];
    for (int i = 0; i < module->alias_count; i++) {
        int imported = module->aliases[i].module_index;
        if (imported == index)
            continue;
        if (module_find_symbol(&modules->items[imported], name, 0, -1))
            return 1;
    }
    return 0;
}

static void replace_name(char **slot, const char *name) {
    if (!slot || !*slot)
        return;
    if (strcmp(*slot, name) == 0)
        return;
    free(*slot);
    *slot = strdup(name);
}

static void rewrite_type_slot(ModuleList *modules, int index, char **slot, int line) {
    if (!slot || !*slot)
        return;
    const char *instance_marker = strstr(*slot, "__T");
    if (instance_marker) {
        size_t base_len = (size_t)(instance_marker - *slot);
        char *base_name = (char *)malloc(base_len + 1);
        if (base_name) {
            memcpy(base_name, *slot, base_len);
            base_name[base_len] = '\0';
            ModuleSymbol *base_symbol = NULL;
            int base_result = resolve_type_symbol(modules, index, base_name, line, &base_symbol);
            if (base_result == 1 && base_symbol && base_symbol->is_enum) {
                char *canonical = concat_names(base_symbol->canonical, instance_marker);
                if (canonical) {
                    enum_registry_rename_instance(*slot, canonical);
                    replace_name(slot, canonical);
                    free(canonical);
                }
            }
            free(base_name);
            if (base_result == 1)
                return;
        }
    }
    ModuleSymbol *symbol = NULL;
    int result = resolve_type_symbol(modules, index, *slot, line, &symbol);
    if (result < 0) {
        modules->had_error = 1;
        return;
    }
    if (result == 0)
        return;
    replace_name(slot, symbol->canonical);
}

static void rewrite_var_type(ModuleList *modules, int index, VarType *type, int line) {
    if (!type)
        return;
    VarType t = *type;
    const TypeDesc *d = type_table_get(t);
    if (!d)
        return;
    if (d->kind == TYK_CONST || d->kind == TYK_POINTER || d->kind == TYK_POINTER_IMMUT ||
        d->kind == TYK_REF || d->kind == TYK_MREF) {
        VarType inner = d->inner;
        rewrite_var_type(modules, index, &inner, line);
        if (inner != d->inner)
            *type = type_table_make_unary(d->kind, inner);
        return;
    }
    if ((d->kind == TYK_STRUCT || d->kind == TYK_ENUM) && d->name && d->name[0]) {
        const char *orig = d->name;
        char *tmp = strdup(orig);
        if (!tmp)
            return;
        int is_enum = (d->kind == TYK_ENUM);
        const char *instance_marker = strstr(tmp, "__T");
        if (instance_marker) {
            size_t base_len = (size_t)(instance_marker - tmp);
            char *base_name = (char *)malloc(base_len + 1);
            if (base_name) {
                memcpy(base_name, tmp, base_len);
                base_name[base_len] = '\0';
                ModuleSymbol *base_symbol = NULL;
                int base_result =
                    resolve_type_symbol(modules, index, base_name, line, &base_symbol);
                if (base_result == 1 && base_symbol && base_symbol->is_enum) {
                    char *canonical = concat_names(base_symbol->canonical, instance_marker);
                    if (canonical) {
                        enum_registry_rename_instance(tmp, canonical);
                        replace_name(&tmp, canonical);
                        free(canonical);
                        is_enum = 1;
                    }
                }
                free(base_name);
                if (base_result == 1) {
                    if (strcmp(tmp, orig) != 0 || is_enum != (d->kind == TYK_ENUM))
                        *type = is_enum ? type_make_enum(tmp) : type_make_struct(tmp);
                    free(tmp);
                    return;
                }
            }
        }
        ModuleSymbol *symbol = NULL;
        int result = resolve_type_symbol(modules, index, tmp, line, &symbol);
        if (result < 0) {
            modules->had_error = 1;
            free(tmp);
            return;
        }
        if (result == 1 && symbol && symbol->canonical) {
            *type = symbol->is_enum ? type_make_enum(symbol->canonical)
                                    : type_make_struct(symbol->canonical);
        }
        free(tmp);
    }
}

static void rewrite_value_ref(ModuleList *modules, int index, char **slot, int want_function,
                              int line) {
    if (!slot || !*slot)
        return;
    ModuleSymbol *symbol = NULL;
    int result = resolve_value_symbol(modules, index, *slot, want_function, line, &symbol);
    if (result < 0) {
        modules->had_error = 1;
        return;
    }
    if (result == 1)
        replace_name(slot, symbol->canonical);
}

static int enum_decl_has_variant(const ASTNode *enum_decl, const char *variant) {
    if (!enum_decl)
        return 0;
    for (int i = 0; i < enum_decl->enum_variant_count; i++) {
        if (strcmp(enum_decl->enum_variant_names[i], variant) == 0)
            return 1;
    }
    return 0;
}

static void rewrite_enum_variant_node(ModuleList *modules, int index, ASTNode *node) {
    ModuleSymbol *symbol = NULL;
    int result = resolve_type_symbol(modules, index, node->enum_name, node->line, &symbol);
    if (result < 0) {
        modules->had_error = 1;
        return;
    }
    if (result == 0 || !symbol->is_enum)
        return;
    if (!enum_decl_has_variant(symbol->decl, node->value)) {
        diag_error(modules->items[index].path, node->line, 0, "unknown variant '%s' in enum '%s'",
                   node->value, node->enum_name);
        modules->had_error = 1;
        return;
    }
    replace_name(&node->enum_name, symbol->canonical);
}

/* 把 `alias.globalVar` 写成字段访问、但实际是跨模块全局变量引用的表达式，
 * 或 `alias.EnumName.VARIANT`，在命名空间解析后修正。 */
static void try_convert_enum_field(ModuleList *modules, int index, ASTNode *node) {
    if (node->type != AST_FIELD_ACCESS || !node->field_object ||
        node->field_object->type != AST_IDENT)
        return;
    if (has_value_symbol(modules, index, node->field_object->value))
        return;

    ModuleSymbol *symbol = NULL;
    int result =
        resolve_type_symbol(modules, index, node->field_object->value, node->line, &symbol);
    if (result != 1 || !symbol->is_enum)
        return;
    if (!enum_decl_has_variant(symbol->decl, node->field_name)) {
        diag_error(modules->items[index].path, node->line, 0, "unknown variant '%s' in enum '%s'",
                   node->field_name, symbol->canonical);
        modules->had_error = 1;
        return;
    }

    ASTNode *object = node->field_object;
    char *variant = strdup(node->field_name);
    node->type = AST_ENUM_VARIANT;
    node->enum_name = strdup(symbol->canonical);
    node->value = variant;
    free(node->field_name);
    node->field_name = NULL;
    node->field_object = NULL;
    ast_free(object);
}

static int local_contains(const LocalNames *locals, const char *name) {
    for (int i = 0; i < locals->count; i++) {
        if (strcmp(locals->names[i], name) == 0)
            return 1;
    }
    return 0;
}

static void local_push(LocalNames *locals, const char *name) {
    if (locals->count < 512)
        locals->names[locals->count++] = name;
}

static void rewrite_expr(ASTNode *node, ModuleList *modules, int index, LocalNames *locals);

static void rewrite_block(ASTNode *block, ModuleList *modules, int index, LocalNames *locals) {
    if (!block)
        return;
    int base = locals->count;

    for (int i = 0; i < block->stmt_count; i++) {
        ASTNode *stmt = block->stmts[i];
        switch (stmt->type) {
        case AST_BLOCK:
            rewrite_block(stmt, modules, index, locals);
            break;
        case AST_VAR_DECL:
            rewrite_var_type(modules, index, &stmt->var_type, stmt->line);
            rewrite_expr(stmt->var_init, modules, index, locals);
            local_push(locals, stmt->var_name);
            break;
        case AST_ARRAY_DECL:
            local_push(locals, stmt->array_name);
            break;
        case AST_ASSIGN:
            if (!local_contains(locals, stmt->assign_name))
                rewrite_value_ref(modules, index, &stmt->assign_name, -1, stmt->line);
            rewrite_expr(stmt->assign_expr, modules, index, locals);
            break;
        case AST_ARRAY_ASSIGN:
            if (!local_contains(locals, stmt->array_assign_name))
                rewrite_value_ref(modules, index, &stmt->array_assign_name, -1, stmt->line);
            rewrite_expr(stmt->array_index, modules, index, locals);
            rewrite_expr(stmt->array_assign_expr, modules, index, locals);
            break;
        case AST_IF:
            rewrite_expr(stmt->if_cond, modules, index, locals);
            rewrite_block(stmt->if_body, modules, index, locals);
            for (ASTNode *eb = stmt->else_body; eb;) {
                if (eb->type == AST_IF) {
                    rewrite_expr(eb->if_cond, modules, index, locals);
                    rewrite_block(eb->if_body, modules, index, locals);
                    eb = eb->else_body;
                } else {
                    rewrite_block(eb, modules, index, locals);
                    break;
                }
            }
            break;
        case AST_WHILE:
            rewrite_expr(stmt->while_cond, modules, index, locals);
            rewrite_block(stmt->while_body, modules, index, locals);
            break;
        case AST_RETURN:
        case AST_EXPR_STMT:
            rewrite_expr(stmt->expr, modules, index, locals);
            break;
        case AST_FIELD_ASSIGN:
            rewrite_expr(stmt, modules, index, locals);
            break;
        case AST_DEREF_ASSIGN:
            rewrite_expr(stmt->deref_target, modules, index, locals);
            rewrite_expr(stmt->deref_value, modules, index, locals);
            break;
        case AST_DEFER:
            if (stmt->expr) {
                if (stmt->expr->type == AST_BLOCK) {
                    rewrite_block(stmt->expr, modules, index, locals);
                } else if (stmt->expr->expr) {
                    rewrite_expr(stmt->expr->expr, modules, index, locals);
                } else {
                    rewrite_expr(stmt->expr, modules, index, locals);
                }
            }
            break;
        default:
            break;
        }
    }

    locals->count = base;
}

static void rewrite_expr(ASTNode *node, ModuleList *modules, int index, LocalNames *locals) {
    if (!node)
        return;
    switch (node->type) {
    case AST_IDENT:
        if (!local_contains(locals, node->value))
            rewrite_value_ref(modules, index, &node->value, -1, node->line);
        break;
    case AST_ARRAY_ACCESS:
        if (!local_contains(locals, node->array_access_name))
            rewrite_value_ref(modules, index, &node->array_access_name, -1, node->line);
        rewrite_expr(node->array_access_index, modules, index, locals);
        break;
    case AST_FUNC_CALL:
        rewrite_value_ref(modules, index, &node->call_name, 1, node->line);
        for (int i = 0; i < node->arg_count; i++)
            rewrite_expr(node->args[i], modules, index, locals);
        break;
    case AST_BINARY:
        rewrite_expr(node->left, modules, index, locals);
        rewrite_expr(node->right, modules, index, locals);
        break;
    case AST_UNARY:
        rewrite_expr(node->unary_expr, modules, index, locals);
        break;
    case AST_CAST:
        rewrite_expr(node->expr, modules, index, locals);
        break;
    case AST_METHOD_CALL:
        rewrite_expr(node->receiver, modules, index, locals);
        for (int i = 0; i < node->arg_count; i++)
            rewrite_expr(node->args[i], modules, index, locals);
        break;
    case AST_FIELD_ACCESS:
        if (node->field_object && node->field_object->type == AST_IDENT &&
            !local_contains(locals, node->field_object->value))
            try_convert_enum_field(modules, index, node);
        if (node->type == AST_FIELD_ACCESS)
            rewrite_expr(node->field_object, modules, index, locals);
        break;
    case AST_FIELD_ASSIGN: {
        /* alias.global = value 实际是对导入模块全局变量的赋值 */
        if (node->field_object && node->field_object->type == AST_IDENT &&
            module_alias_index(&modules->items[index], node->field_object->value) >= 0) {
            ASTNode *object = node->field_object;
            char *qualified = concat_names(object->value, ".");
            char *full = concat_names(qualified, node->field_name);
            free(qualified);
            ModuleSymbol *symbol = NULL;
            int result = resolve_value_symbol(modules, index, full, -1, node->line, &symbol);
            free(full);
            if (result < 0) {
                modules->had_error = 1;
                break;
            }
            if (result == 1) {
                node->type = AST_ASSIGN;
                node->assign_name = strdup(symbol->canonical);
                node->assign_expr = node->field_value;
                node->field_value = NULL;
                free(node->field_name);
                node->field_name = NULL;
                node->field_object = NULL;
                ast_free(object);
                rewrite_expr(node->assign_expr, modules, index, locals);
                break;
            }
        }
        rewrite_expr(node->field_object, modules, index, locals);
        rewrite_expr(node->field_value, modules, index, locals);
        break;
    }
    case AST_ENUM_VARIANT:
        rewrite_enum_variant_node(modules, index, node);
        break;
    case AST_MATCH: {
        rewrite_expr(node->expr, modules, index, locals);
        for (int i = 0; i < node->match_arm_count; i++) {
            ASTNode *arm = node->match_arms[i];
            int base = locals->count;
            for (int j = 0; j < arm->param_count; j++) {
                const char *bn = arm->params[j] ? arm->params[j]->value : NULL;
                if (bn && strcmp(bn, "_") != 0)
                    local_push(locals, bn);
            }
            rewrite_expr(arm->expr, modules, index, locals);
            locals->count = base;
        }
        break;
    }
    case AST_QUESTION:
        rewrite_expr(node->expr, modules, index, locals);
        break;
    case AST_DEREF_ASSIGN:
        rewrite_expr(node->deref_target, modules, index, locals);
        rewrite_expr(node->deref_value, modules, index, locals);
        break;
    default:
        break;
    }
}

static void rename_methods(ASTNode *struct_decl, const char *original_class) {
    for (int i = 0; i < struct_decl->method_count; i++) {
        ASTNode *method = struct_decl->methods[i];
        if (!method->func_name)
            continue;
        const char *method_name = method->func_name;
        size_t class_length = original_class ? strlen(original_class) : 0;
        if (class_length && strncmp(method_name, original_class, class_length) == 0 &&
            method_name[class_length] == '_')
            method_name += class_length + 1;

        size_t size = strlen(struct_decl->struct_name) + strlen(method_name) + 2;
        char *new_name = (char *)malloc(size);
        if (!new_name)
            continue;
        snprintf(new_name, size, "%s_%s", struct_decl->struct_name, method_name);
        replace_name(&method->func_name, new_name);
        free(new_name);
        replace_name(&method->owner_class, struct_decl->struct_name);
    }
}

static void rename_top_level_declarations(ModuleList *modules, int index) {
    Module *module = &modules->items[index];
    ASTNode *ast = module->ast;

    for (int i = 0; i < ast->stmt_count; i++) {
        ASTNode *stmt = ast->stmts[i];
        switch (stmt->type) {
        case AST_FUNC_DEF:
        case AST_EXTERN_DECL: {
            ModuleSymbol *symbol = module_find_symbol(module, stmt->func_name, 0, 1);
            if (symbol)
                replace_name(&stmt->func_name, symbol->canonical);
            for (int p = 0; stmt->param_types && p < stmt->param_count; p++)
                rewrite_var_type(modules, index, &stmt->param_types[p], stmt->line);
            rewrite_var_type(modules, index, &stmt->func_ret_type, stmt->line);
            for (int b = 0; stmt->func_type_bounds && b < stmt->func_type_param_count; b++) {
                if (!stmt->func_type_bounds[b])
                    continue;
                ModuleSymbol *bsym = NULL;
                int br = resolve_type_symbol(modules, index, stmt->func_type_bounds[b], stmt->line,
                                             &bsym);
                if (br == 1 && bsym)
                    replace_name(&stmt->func_type_bounds[b], bsym->canonical);
            }
            break;
        }
        case AST_VAR_DECL: {
            ModuleSymbol *symbol = module_find_symbol(module, stmt->var_name, 0, 0);
            if (symbol)
                replace_name(&stmt->var_name, symbol->canonical);
            rewrite_var_type(modules, index, &stmt->var_type, stmt->line);
            break;
        }
        case AST_ARRAY_DECL: {
            ModuleSymbol *symbol = module_find_symbol(module, stmt->array_name, 0, 0);
            if (symbol)
                replace_name(&stmt->array_name, symbol->canonical);
            rewrite_var_type(modules, index, &stmt->var_type, stmt->line);
            break;
        }
        case AST_STRUCT_DECL: {
            char *original_class = stmt->struct_name ? strdup(stmt->struct_name) : NULL;
            ModuleSymbol *symbol = module_find_symbol(module, stmt->struct_name, 1, -1);
            if (symbol)
                replace_name(&stmt->struct_name, symbol->canonical);
            rewrite_type_slot(modules, index, &stmt->base_name, stmt->line);
            for (int f = 0; f < stmt->field_count; f++)
                rewrite_var_type(modules, index, &stmt->field_types[f], stmt->line);
            for (int m = 0; m < stmt->method_count; m++) {
                ASTNode *method = stmt->methods[m];
                for (int p = 0; method->param_types && p < method->param_count; p++)
                    rewrite_var_type(modules, index, &method->param_types[p], method->line);
                rewrite_var_type(modules, index, &method->func_ret_type, method->line);
            }
            rename_methods(stmt, original_class);
            free(original_class);
            break;
        }
        case AST_ENUM_DECL: {
            ModuleSymbol *symbol = module_find_symbol(module, stmt->enum_name, 1, -1);
            if (symbol)
                replace_name(&stmt->enum_name, symbol->canonical);
            break;
        }
        case AST_TRAIT_DECL: {
            ModuleSymbol *tsym = module_find_symbol(module, stmt->trait_name, 1, -1);
            if (tsym)
                replace_name(&stmt->trait_name, tsym->canonical);
            for (int s = 0; s < stmt->trait_super_count; s++) {
                ModuleSymbol *ssym = module_find_symbol(module, stmt->trait_supers[s], 1, -1);
                if (ssym)
                    replace_name(&stmt->trait_supers[s], ssym->canonical);
            }
            for (int m = 0; m < stmt->trait_method_count; m++) {
                ASTNode *method = stmt->trait_methods[m];
                ModuleSymbol *msym = module_find_symbol(module, method->func_name, 0, 1);
                if (msym)
                    replace_name(&method->func_name, msym->canonical);
                for (int p = 0; method->param_types && p < method->param_count; p++)
                    rewrite_var_type(modules, index, &method->param_types[p], method->line);
                rewrite_var_type(modules, index, &method->func_ret_type, method->line);
            }
            break;
        }
        case AST_IMPL_TRAIT: {
            ModuleSymbol *tsym = module_find_symbol(module, stmt->impl_trait_name, 1, -1);
            if (tsym)
                replace_name(&stmt->impl_trait_name, tsym->canonical);
            ModuleSymbol *gsym = module_find_symbol(module, stmt->impl_target_type, 1, -1);
            if (gsym)
                replace_name(&stmt->impl_target_type, gsym->canonical);
            break;
        }
        default:
            break;
        }
    }
}

static void rewrite_module_bodies(ModuleList *modules, int index) {
    Module *module = &modules->items[index];
    ASTNode *ast = module->ast;

    for (int i = 0; i < ast->stmt_count; i++) {
        ASTNode *stmt = ast->stmts[i];
        if (stmt->type == AST_FUNC_DEF) {
            LocalNames locals = {0};
            for (int p = 0; p < stmt->param_count; p++)
                local_push(&locals, stmt->params[p]->value);
            rewrite_block(stmt->func_body, modules, index, &locals);
        } else if (stmt->type == AST_VAR_DECL) {
            LocalNames locals = {0};
            rewrite_expr(stmt->var_init, modules, index, &locals);
        } else if (stmt->type == AST_STRUCT_DECL) {
            for (int m = 0; m < stmt->method_count; m++) {
                ASTNode *method = stmt->methods[m];
                LocalNames locals = {0};
                for (int p = 0; p < method->param_count; p++)
                    local_push(&locals, method->params[p]->value);
                rewrite_block(method->func_body, modules, index, &locals);
            }
        }
    }
}

/* 在命名空间重写完成后，按依赖顺序重新注册类型定义，
 * 使 struct 的大小和字段偏移基于规范化后的类型名重新计算。 */
static void register_module_types(ModuleList *modules) {
    for (int index = modules->count - 1; index >= 0; index--) {
        ASTNode *ast = modules->items[index].ast;
        for (int i = 0; i < ast->stmt_count; i++) {
            ASTNode *stmt = ast->stmts[i];
            if (stmt->type == AST_STRUCT_DECL)
                struct_registry_register(stmt, modules->items[index].path);
            else if (stmt->type == AST_ENUM_DECL)
                enum_registry_register(stmt);
        }
    }
}

static void validate_module_prefixes(ModuleList *modules) {
    /* 无清单单文件模式下前缀由文件名/下标决定；若有冲突仅诊断物理模块名。 */
    for (int i = 1; i < modules->count; i++) {
        if (modules->items[i].is_prelude)
            continue;
        for (int j = i + 1; j < modules->count; j++) {
            if (modules->items[j].is_prelude)
                continue;
            if (strcmp(modules->items[i].prefix, modules->items[j].prefix) == 0) {
                diag_error(modules->items[i].path, modules->items[i].ast->namespace_line, 0,
                           "module prefixes for '%s' and '%s' collide on '%s'",
                           modules->items[i].path, modules->items[j].path,
                           modules->items[i].prefix);
                modules->had_error = 1;
                return;
            }
        }
    }
}

static void free_module_metadata(Module *module) {
    free(module->package_id);
    module->package_id = NULL;
    free(module->pkg_mod_name);
    module->pkg_mod_name = NULL;
    free(module->pkg_layer);
    module->pkg_layer = NULL;
    for (int i = 0; i < module->pkg_dep_count; i++)
        free(module->pkg_deps[i]);
    free(module->pkg_deps);
    module->pkg_deps = NULL;
    module->pkg_dep_count = 0;
    free(module->ns_name);
    module->ns_name = NULL;
    for (int i = 0; i < module->stmt_ns_count; i++)
        free(module->stmt_ns[i]);
    free(module->stmt_ns);
    module->stmt_ns = NULL;
    module->stmt_ns_count = 0;
    module->stmt_ns_cap = 0;
    free(module->prefix);
    module->prefix = NULL;
    for (int i = 0; i < module->use_count; i++)
        free(module->uses[i].local_name);
    free(module->uses);
    module->uses = NULL;
    module->use_count = 0;
    module->use_cap = 0;
    for (int i = 0; i < module->sym_count; i++) {
        free(module->syms[i].name);
        free(module->syms[i].ns_name);
        free(module->syms[i].canonical);
    }
    free(module->syms);
    module->syms = NULL;
    module->sym_count = 0;
    module->sym_cap = 0;
    for (int i = 0; i < module->alias_count; i++)
        free(module->aliases[i].alias);
    free(module->aliases);
    module->aliases = NULL;
    module->alias_count = 0;
    module->alias_cap = 0;
}

static void free_modules(ModuleList *modules) {
    for (int i = 0; i < modules->count; i++) {
        free(modules->items[i].path);
        ast_free(modules->items[i].ast);
        free_module_metadata(&modules->items[i]);
    }
    free(modules->items);
}

static ASTNode *finalize_modules(ModuleList *modules, int *had_error, int *out_prelude_stmt_count) {
    if (g_reject_std_layer) {
        for (int i = 0; i < modules->count; i++) {
            const Module *m = &modules->items[i];
            if (m->pkg_layer && strcmp(m->pkg_layer, "std") == 0) {
                diag_std_layer_rejected(m->path, m->pkg_layer_line,
                                        m->pkg_mod_name ? m->pkg_mod_name : "std");
                modules->had_error = 1;
                break;
            }
            if (!m->is_root || !m->ast)
                continue;
            const char *name = m->ast->namespace_name;
            if (is_std_layer_name(name)) {
                diag_std_layer_rejected(m->path, m->ast->namespace_line, name);
                modules->had_error = 1;
                break;
            }
        }
    }
    if (!modules->had_error && validate_module_names(modules))
        modules->had_error = 1;

    if (!modules->had_error) {
        for (int i = 0; i < modules->count; i++) {
            if (modules->items[i].pkg_mod_name) {
                modules->items[i].prefix =
                    module_prefix_for(modules->items[i].pkg_mod_name, i, modules->items[i].is_root,
                                      modules->items[i].is_prelude);
            } else {
                char *base = default_alias_from_path(modules->items[i].path);
                modules->items[i].prefix = module_prefix_for(base, i, modules->items[i].is_root,
                                                             modules->items[i].is_prelude);
                free(base);
            }
        }
        validate_module_prefixes(modules);
    }
    if (!modules->had_error) {
        for (int i = 0; i < modules->count; i++)
            module_collect_symbols(modules, i);
        for (int i = 0; i < modules->count && !modules->had_error; i++)
            module_build_aliases(modules, i);
    }
    if (!modules->had_error) {
        for (int i = 0; i < modules->count; i++)
            rename_top_level_declarations(modules, i);
        for (int i = 0; i < modules->count && !modules->had_error; i++)
            rewrite_module_bodies(modules, i);
    }
    if (!modules->had_error)
        register_module_types(modules);

    if (modules->had_error) {
        *had_error = 1;
        free_modules(modules);
        return NULL;
    }

    int *order = (int *)malloc(sizeof(int) * (size_t)(modules->count > 0 ? modules->count : 1));
    if (!order) {
        *had_error = 1;
        free_modules(modules);
        return NULL;
    }
    for (int i = 0; i < modules->count; i++)
        order[i] = i;
    /* 按 emit_order 稳定排序；未设置时保持原逆序（与既有行为逐字节一致）。 */
    for (int i = 1; i < modules->count; i++) {
        int idx = order[i];
        int key = modules->items[idx].emit_order >= 0 ? modules->items[idx].emit_order
                                                      : modules->count - 1 - idx;
        int j = i - 1;
        while (j >= 0) {
            int prev = order[j];
            int pkey = modules->items[prev].emit_order >= 0 ? modules->items[prev].emit_order
                                                            : modules->count - 1 - prev;
            if (pkey <= key)
                break;
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = idx;
    }

    int root_idx = (modules->count > 0) ? order[modules->count - 1] : -1;
    if (out_prelude_stmt_count)
        *out_prelude_stmt_count = 0;
    ASTNode *program = ast_new_program();
    if (root_idx >= 0 && modules->items[root_idx].ast->namespace_name)
        program->namespace_name = strdup(modules->items[root_idx].ast->namespace_name);
    for (int k = 0; k < modules->count; k++) {
        int m = order[k];
        ASTNode *module_ast = modules->items[m].ast;
        int is_prelude_stmt =
            modules->items[m].emit_order >= 0 && modules->items[m].emit_order < 100;
        int is_lib_mod = modules->items[m].is_prelude || modules->items[m].is_from_lib;
        for (int i = 0; i < module_ast->stmt_count; i++) {
            ASTNode *stmt = module_ast->stmts[i];
            if (stmt->type == AST_IMPORT) {
                ast_free(stmt);
                continue;
            }
            if (is_lib_mod) {
                if (stmt->type == AST_FUNC_DEF)
                    stmt->is_from_lib = 1;
                else if (stmt->type == AST_STRUCT_DECL) {
                    for (int mi = 0; mi < stmt->method_count; mi++) {
                        if (stmt->methods[mi])
                            stmt->methods[mi]->is_from_lib = 1;
                    }
                }
            }
            ast_add_stmt(program, stmt);
            if (is_prelude_stmt && out_prelude_stmt_count)
                (*out_prelude_stmt_count)++;
        }
        free(module_ast->stmts);
        free(module_ast->namespace_name);
        free(module_ast);
        modules->items[m].ast = NULL;
    }
    free(order);
    for (int i = 0; i < modules->count; i++) {
        free(modules->items[i].path);
        free_module_metadata(&modules->items[i]);
    }
    free(modules->items);
    *had_error = 0;
    return program;
}

ASTNode *module_load_program(const char *root_path, ASTNode *root_ast, int *had_error) {
    ModuleList modules = {0};
    if (load_module(&modules, root_path, root_ast, 0) < 0)
        modules.had_error = 1;
    else
        modules.items[0].is_root = 1;
    return finalize_modules(&modules, had_error, NULL);
}

ASTNode *module_load_program_with_prelude(const char *root_path, ASTNode *root_ast,
                                          const PreludeUnit *prelude, int prelude_count,
                                          int *had_error, int *out_prelude_stmt_count) {
    ModuleList modules = {0};
    /* 预置单元按文件独立加载，各自保留 module 声明；与 L2 maybe_add_prelude
     * 一样不参与跨模块符号修饰和可见性门禁，避免改动既有预置符号 ABI。 */
    for (int i = 0; i < prelude_count; i++) {
        if (modules.had_error) {
            ast_free(prelude[i].ast);
            continue;
        }
        int idx = load_module(&modules, prelude[i].path, prelude[i].ast, 0);
        if (idx >= 0)
            modules.items[idx].is_prelude = 1;
    }
    if (root_ast) {
        if (modules.had_error)
            ast_free(root_ast);
        else if (load_module(&modules, root_path, root_ast, 0) < 0)
            modules.had_error = 1;
    }
    if (!modules.had_error) {
        int root_idx = -1;
        if (root_ast) {
            char canon[MODULE_PATH_CAP];
            if (canonicalize_path(root_path, canon, sizeof(canon)))
                root_idx = find_module(&modules, canon);
        }
        /* 预置单元的导入（如 stdio_intrinsics / core）排在最前，其后按原
         * 串联顺序排 6 个预置文件；用户导入次之，用户入口最后。 */
        for (int i = 0; i < modules.count; i++) {
            int pu = -1;
            for (int p = 0; p < prelude_count; p++) {
                char canon[MODULE_PATH_CAP];
                if (canonicalize_path(prelude[p].path, canon, sizeof(canon)) &&
                    strcmp(modules.items[i].path, canon) == 0) {
                    pu = p;
                    break;
                }
            }
            if (pu >= 0)
                modules.items[i].emit_order = 1 + pu;
            else if (i == root_idx) {
                modules.items[i].is_root = 1;
                modules.items[i].emit_order = 1000;
            } else if (root_idx >= 0 && i > root_idx)
                modules.items[i].emit_order = 100 + (modules.count - 1 - i);
            else
                modules.items[i].emit_order = 0;
        }
    }
    return finalize_modules(&modules, had_error, out_prelude_stmt_count);
}

static int find_entry_manifest_module(const Manifest *manifest) {
    for (int i = manifest->module_count - 1; i >= 0; i--) {
        const char *name = manifest->modules[i].name;
        int depended = 0;
        for (int j = 0; j < manifest->module_count; j++) {
            for (int d = 0; d < manifest->modules[j].dep_count; d++) {
                if (strcmp(manifest->modules[j].deps[d], name) == 0) {
                    depended = 1;
                    break;
                }
            }
            if (depended)
                break;
        }
        if (!depended)
            return i;
    }
    return 0;
}

static int prepare_package_modules(const char *manifest_path, const Manifest *manifest,
                                   ModuleList *modules, int *out_pkg_count) {
    if (!manifest || manifest->module_count <= 0) {
        diag_error(manifest_path, 0, 0, "no [[module]] entries in manifest");
        return 0;
    }

    int entry_idx = find_entry_manifest_module(manifest);
    int *order = (int *)malloc(sizeof(int) * (size_t)manifest->module_count);
    if (!order)
        return 0;
    int pos = 0;
    order[pos++] = entry_idx;
    for (int i = 0; i < manifest->module_count; i++) {
        if (i != entry_idx)
            order[pos++] = i;
    }

    for (int k = 0; k < manifest->module_count && !modules->had_error; k++) {
        const ManifestModule *mm = &manifest->modules[order[k]];
        ASTNode *merged = ast_new_program();
        char first_src_path[MODULE_PATH_CAP] = "";
        char *declared_ns = NULL;
        char **stmt_ns = NULL;
        int stmt_ns_count = 0;
        int stmt_ns_cap = 0;

        for (int s = 0; s < mm->source_count && !modules->had_error; s++) {
            char resolved[MODULE_PATH_CAP];
            if (!resolve_import_path(manifest_path, mm->sources[s], resolved, sizeof(resolved),
                                     NULL)) {
                diag_error(manifest_path, mm->sources_line ? mm->sources_line : mm->line, 0,
                           "cannot resolve module source '%s'", mm->sources[s]);
                modules->had_error = 1;
                break;
            }
            if (s == 0)
                snprintf(first_src_path, sizeof(first_src_path), "%s", resolved);
            char *source = read_file(resolved);
            if (!source) {
                modules->had_error = 1;
                break;
            }
            int parse_err = 0;
            ASTNode *part = parse_module_source(source, resolved, &parse_err);
            free(source);
            if (parse_err || !part) {
                diag_error(resolved, 0, 0, "parse failed");
                ast_free(part);
                modules->had_error = 1;
                break;
            }
            if (g_reject_std_layer && is_std_layer_name(part->namespace_name)) {
                diag_std_layer_rejected(resolved, part->namespace_line, part->namespace_name);
                ast_free(part);
                modules->had_error = 1;
                break;
            }
            if (!declared_ns && part->namespace_name)
                declared_ns = strdup(part->namespace_name);
            for (int j = 0; j < part->stmt_count; j++) {
                ast_add_stmt(merged, part->stmts[j]);
                if (stmt_ns_count == stmt_ns_cap) {
                    int ncap = stmt_ns_cap ? stmt_ns_cap * 2 : 16;
                    char **next_ns = (char **)realloc(stmt_ns, sizeof(char *) * (size_t)ncap);
                    if (next_ns) {
                        stmt_ns = next_ns;
                        stmt_ns_cap = ncap;
                    }
                }
                if (stmt_ns_count < stmt_ns_cap)
                    stmt_ns[stmt_ns_count++] =
                        part->namespace_name ? strdup(part->namespace_name) : NULL;
            }
            free(part->stmts);
            free(part->namespace_name);
            free(part);
        }

        if (modules->had_error) {
            for (int i = 0; i < stmt_ns_count; i++)
                free(stmt_ns[i]);
            free(stmt_ns);
            free(declared_ns);
            ast_free(merged);
            break;
        }
        if (modules->count == modules->capacity) {
            int next_cap = modules->capacity ? modules->capacity * 2 : 8;
            Module *next = (Module *)realloc(modules->items, sizeof(Module) * (size_t)next_cap);
            if (!next) {
                for (int i = 0; i < stmt_ns_count; i++)
                    free(stmt_ns[i]);
                free(stmt_ns);
                free(declared_ns);
                ast_free(merged);
                modules->had_error = 1;
                break;
            }
            modules->items = next;
            modules->capacity = next_cap;
        }
        int idx = modules->count++;
        memset(&modules->items[idx], 0, sizeof(Module));
        modules->items[idx].path = strdup(first_src_path);
        modules->items[idx].ast = merged;
        modules->items[idx].state = 2;
        modules->items[idx].package_id =
            (manifest->id && manifest->id[0]) ? strdup(manifest->id) : NULL;
        modules->items[idx].pkg_mod_name = strdup(mm->name);
        modules->items[idx].pkg_layer = mm->layer ? strdup(mm->layer) : NULL;
        modules->items[idx].pkg_layer_line = mm->layer_line;
        if (mm->dep_count > 0) {
            modules->items[idx].pkg_deps = (char **)calloc((size_t)mm->dep_count, sizeof(char *));
            if (modules->items[idx].pkg_deps) {
                modules->items[idx].pkg_dep_count = mm->dep_count;
                for (int d = 0; d < mm->dep_count; d++)
                    modules->items[idx].pkg_deps[d] = strdup(mm->deps[d]);
            }
        }
        modules->items[idx].ns_name = declared_ns;
        modules->items[idx].stmt_ns = stmt_ns;
        modules->items[idx].stmt_ns_count = stmt_ns_count;
        modules->items[idx].stmt_ns_cap = stmt_ns_cap;
    }
    free(order);

    /* 解析各 [[module]] 内的外部库 import（如 "stdio"），同包模块已在列表中 */
    int pkg_mod_count = modules->count;
    for (int i = 0; i < pkg_mod_count && !modules->had_error; i++) {
        load_module_imports(modules, i, modules->items[i].path);
    }
    *out_pkg_count = pkg_mod_count;
    return !modules->had_error;
}

ASTNode *module_load_package(const char *manifest_path, const Manifest *manifest, int *had_error) {
    ModuleList modules = {0};
    int pkg_mod_count = 0;
    if (!prepare_package_modules(manifest_path, manifest, &modules, &pkg_mod_count)) {
        *had_error = 1;
        free_modules(&modules);
        return NULL;
    }
    return finalize_modules(&modules, had_error, NULL);
}

static ASTNode *clone_extern_from_func(const ASTNode *fn_decl, const char *canonical_name) {
    int pc = fn_decl->param_count;
    ASTNode **params = pc > 0 ? (ASTNode **)calloc((size_t)pc, sizeof(ASTNode *)) : NULL;
    VarType *ptypes = pc > 0 ? (VarType *)calloc((size_t)pc, sizeof(VarType)) : NULL;
    int *parrays = pc > 0 ? (int *)calloc((size_t)pc, sizeof(int)) : NULL;
    for (int i = 0; i < pc; i++) {
        params[i] =
            ast_new_ident(fn_decl->params[i]->var_name ? fn_decl->params[i]->var_name : "arg");
        ptypes[i] = fn_decl->param_types[i];
        parrays[i] = fn_decl->is_array_param ? fn_decl->is_array_param[i] : 0;
    }
    ASTNode *ext =
        ast_new_extern_decl(fn_decl->func_ret_type, canonical_name, params, ptypes, pc, parrays, 2);
    ext->is_must_use = fn_decl->is_must_use;
    /* 属性随定义一起带给导入方：#[panic_handler] 的解析与 unsafe 校验作用在这个 extern 克隆上
     * （ADR-0051 决策 2：处理器可定义在任意模块；BUG-070 / TC-0173）。 */
    ext->is_panic_handler = fn_decl->is_panic_handler;
    ext->is_unsafe = fn_decl->is_unsafe;
    ext->call_abi = fn_decl->call_abi;
    if (fn_decl->export_name)
        ext->export_name = strdup(fn_decl->export_name);
    return ext;
}

static const char *vis_label(Visibility v) {
    if (v == VIS_PUBLIC)
        return "public";
    if (v == VIS_PACKAGE)
        return "package";
    return "private";
}

static char *build_mtmi_text(const Manifest *manifest, const Module *mod) {
    CodeBuf cb;
    buf_init(&cb);
    buf_append(&cb, "mtmi_version = 1\n");
    buf_appendf(&cb, "package_id = \"%s\"\n", manifest->id ? manifest->id : "");
    buf_appendf(&cb, "module = \"%s\"\n\n[symbols]\n", mod->pkg_mod_name ? mod->pkg_mod_name : "");
    for (int i = 0; i < mod->sym_count; i++) {
        const ModuleSymbol *sym = &mod->syms[i];
        if (sym->visibility == VIS_PRIVATE)
            continue;
        const char *kind = "let";
        if (sym->is_function)
            kind = "fn";
        else if (sym->is_enum)
            kind = "enum";
        else if (sym->is_type)
            kind = "struct";
        if (sym->ns_name && sym->ns_name[0])
            buf_appendf(&cb, "%s %s %s::%s canonical=%s\n", vis_label(sym->visibility), kind,
                        sym->ns_name, sym->name, sym->canonical ? sym->canonical : sym->name);
        else
            buf_appendf(&cb, "%s %s %s canonical=%s\n", vis_label(sym->visibility), kind, sym->name,
                        sym->canonical ? sym->canonical : sym->name);
    }
    return cb.buf;
}

int module_build_package(const char *manifest_path, const Manifest *manifest, PackageBuild *out) {
    memset(out, 0, sizeof(*out));
    ModuleList modules = {0};
    int pkg_mod_count = 0;
    if (!prepare_package_modules(manifest_path, manifest, &modules, &pkg_mod_count)) {
        free_modules(&modules);
        return 0;
    }

    if (!modules.had_error && validate_module_names(&modules))
        modules.had_error = 1;
    if (!modules.had_error) {
        for (int i = 0; i < modules.count; i++)
            modules.items[i].prefix =
                module_prefix_for(modules.items[i].pkg_mod_name, i, i == 0, 0);
        validate_module_prefixes(&modules);
    }
    if (!modules.had_error) {
        for (int i = 0; i < modules.count; i++)
            module_collect_symbols(&modules, i);
        for (int i = 0; i < modules.count && !modules.had_error; i++)
            module_build_aliases(&modules, i);
    }
    if (!modules.had_error) {
        for (int i = 0; i < modules.count; i++)
            rename_top_level_declarations(&modules, i);
        for (int i = 0; i < modules.count && !modules.had_error; i++)
            rewrite_module_bodies(&modules, i);
    }
    if (!modules.had_error)
        register_module_types(&modules);

    if (modules.had_error) {
        free_modules(&modules);
        return 0;
    }

    out->units = (ModuleUnit *)calloc((size_t)pkg_mod_count, sizeof(ModuleUnit));
    if (!out->units) {
        free_modules(&modules);
        return 0;
    }
    out->count = pkg_mod_count;

    for (int k = 0; k < pkg_mod_count; k++) {
        Module *mod = &modules.items[k];
        out->units[k].name = strdup(mod->pkg_mod_name ? mod->pkg_mod_name : "mod");
        out->units[k].is_entry = (k == 0);
        out->units[k].mtmi_text = build_mtmi_text(manifest, mod);

        ASTNode *uast = ast_new_program();
        if (mod->ast->namespace_name)
            uast->namespace_name = strdup(mod->ast->namespace_name);

        /* 为非本模块定义的可见函数与标量全局变量添加 extern 签名声明 */
        for (int other = 0; other < modules.count; other++) {
            if (other == k)
                continue;
            /* k==0 入口单元会内联外部导入库的实现，无需再发 extern */
            if (k == 0 && other >= pkg_mod_count)
                continue;
            const Module *om = &modules.items[other];
            for (int s = 0; s < om->sym_count; s++) {
                const ModuleSymbol *sym = &om->syms[s];
                if (!sym->decl || !symbol_accessible(mod, om, sym))
                    continue;
                if (sym->is_function && sym->decl->type == AST_FUNC_DEF) {
                    ast_add_stmt(uast, clone_extern_from_func(
                                           sym->decl, sym->canonical ? sym->canonical : sym->name));
                } else if (!sym->is_function && !sym->is_type && sym->decl->is_extern_let &&
                           (sym->decl->type == AST_VAR_DECL || sym->decl->type == AST_ARRAY_DECL)) {
                    ASTNode *ext_g = NULL;
                    const char *cname = sym->canonical ? sym->canonical : sym->name;
                    if (sym->decl->type == AST_ARRAY_DECL) {
                        ext_g =
                            ast_new_array_decl(sym->decl->var_type, cname, sym->decl->array_size);
                    } else {
                        ext_g = ast_new_var_decl(sym->decl->var_type, cname, NULL);
                    }
                    if (ext_g) {
                        ext_g->is_extern_let = 1;
                        ext_g->is_extern_immut = sym->decl->is_extern_immut;
                        ext_g->is_linker_symbol = sym->decl->is_linker_symbol;
                        ext_g->is_external_global = 1;
                        ext_g->visibility = sym->decl->visibility;
                        ext_g->is_exported = sym->decl->is_exported;
                        ast_add_stmt(uast, ext_g);
                    }
                } else if (!sym->is_function && !sym->is_type && sym->decl->type == AST_VAR_DECL &&
                           sym->decl->var_type != TYPE_STRING &&
                           !type_is_struct(sym->decl->var_type)) {
                    ASTNode *ext_g = ast_new_var_decl(
                        sym->decl->var_type, sym->canonical ? sym->canonical : sym->name, NULL);
                    ext_g->is_external_global = 1;
                    ast_add_stmt(uast, ext_g);
                }
            }
        }

        /* 入口单元（k==0）纳入外部导入库（如 stdio）的函数定义 */
        if (k == 0) {
            for (int ext_m = modules.count - 1; ext_m >= pkg_mod_count; ext_m--) {
                ASTNode *mast = modules.items[ext_m].ast;
                for (int i = 0; i < mast->stmt_count; i++) {
                    ASTNode *stmt = mast->stmts[i];
                    if (stmt->type == AST_IMPORT || stmt->type == AST_USE) {
                        ast_free(stmt);
                        continue;
                    }
                    ast_add_stmt(uast, stmt);
                }
                free(mast->stmts);
                free(mast->namespace_name);
                free(mast);
                modules.items[ext_m].ast = NULL;
            }
        }

        /* 移入本模块自己的声明 */
        ASTNode *mast = mod->ast;
        for (int i = 0; i < mast->stmt_count; i++) {
            ASTNode *stmt = mast->stmts[i];
            if (stmt->type == AST_IMPORT || stmt->type == AST_USE) {
                ast_free(stmt);
                continue;
            }
            ast_add_stmt(uast, stmt);
        }
        free(mast->stmts);
        free(mast->namespace_name);
        free(mast);
        mod->ast = NULL;
        out->units[k].ast = uast;
    }

    for (int i = 0; i < modules.count; i++) {
        free(modules.items[i].path);
        free_module_metadata(&modules.items[i]);
    }
    free(modules.items);
    return 1;
}

void module_package_build_free(PackageBuild *build) {
    if (!build)
        return;
    for (int i = 0; i < build->count; i++) {
        free(build->units[i].name);
        free(build->units[i].mtmi_text);
        ast_free(build->units[i].ast);
    }
    free(build->units);
    build->units = NULL;
    build->count = 0;
}
