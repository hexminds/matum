/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MODULE_H
#define MODULE_H

#include "ast.h"
#include "manifest.h"

/* Takes ownership of root_ast and returns it merged with imported modules. */
ASTNode *module_load_program(const char *root_path, ASTNode *root_ast, int *had_error);

/* 一个已按文件独立解析的预置单元（C11 前端按文件加载，避免源码级串联
 * 导致每缓冲只能有一条 module 声明的约束；与 L2 maybe_add_prelude 对齐）。 */
typedef struct {
    const char *path;
    ASTNode *ast;
} PreludeUnit;

/* Takes ownership of root_ast and all prelude[].ast (on every path).
 * root_path/root_ast may both be NULL to load only the prelude units.
 * When out_prelude_stmt_count is non-NULL, receives the number of statements
 * originating from prelude units (used by --ir to skip runtime functions). */
ASTNode *module_load_program_with_prelude(const char *root_path, ASTNode *root_ast,
                                          const PreludeUnit *prelude, int prelude_count,
                                          int *had_error, int *out_prelude_stmt_count);

/* Loads and merges a multi-module package defined in matum.toml. */
ASTNode *module_load_package(const char *manifest_path, const Manifest *manifest, int *had_error);

typedef struct {
    char *name;      /* [[module]].name */
    int is_entry;    /* 1 = 入口模块, 0 = 库模块 */
    ASTNode *ast;    /* 该模块自己的编译单元 AST */
    char *mtmi_text; /* 确定的 .mtmi 接口文本 */
} ModuleUnit;

typedef struct {
    ModuleUnit *units;
    int count;
} PackageBuild;

/* 按独立编译单元构建包：为每个 [[module]] 产出独立的 AST 与 .mtmi 接口文本。 */
int module_build_package(const char *manifest_path, const Manifest *manifest, PackageBuild *out);
void module_package_build_free(PackageBuild *build);

/* Library search paths used to resolve imports written as bare library
 * names, e.g. import "stdio"; -> <dir>/stdio.mtm. Paths are searched in the
 * order they were added. */
void module_clear_search_paths(void);
int module_add_search_path(const char *dir);

/* ADR-0030 decision 5: when enabled (--target=x64-freestanding), modules
 * declaring `std` / `std.*` are rejected on import with a diagnostic. */
void module_set_reject_std_layer(int enable);
int module_search_path_count(void);
const char *module_search_path_at(int index);

#endif
