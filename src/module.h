#ifndef MODULE_H
#define MODULE_H

#include "ast.h"
#include "manifest.h"

/* Takes ownership of root_ast and returns it merged with imported modules. */
ASTNode *module_load_program(const char *root_path, ASTNode *root_ast,
                             int *had_error);

/* Loads and merges a multi-module package defined in matum.toml. */
ASTNode *module_load_package(const char *manifest_path, const Manifest *manifest,
                             int *had_error);

/* Library search paths used to resolve imports written as bare library
 * names, e.g. import "stdio"; -> <dir>/stdio.mtm. Paths are searched in the
 * order they were added. */
void module_clear_search_paths(void);
int module_add_search_path(const char *dir);
int module_search_path_count(void);
const char *module_search_path_at(int index);

#endif
