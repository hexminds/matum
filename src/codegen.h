#ifndef CODEGEN_H
#define CODEGEN_H

#include "ast.h"
#include "backend/backend.h"

/* CodegenTarget 枚举已移至 backend/backend.h（目标后端抽象的一部分） */

char *codegen_generate(ASTNode *program, CodegenTarget target);
int codegen_had_error(void);

#endif
