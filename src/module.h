#ifndef MODULE_H
#define MODULE_H

#include "ast.h"

/* Takes ownership of root_ast and returns it merged with imported modules. */
ASTNode *module_load_program(const char *root_path, ASTNode *root_ast,
                             int *had_error);

#endif
