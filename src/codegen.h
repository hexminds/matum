#ifndef CODEGEN_H
#define CODEGEN_H

#include "ast.h"

/* 输出汇编方言：
 *   CODEGEN_GAS  - Linux / MinGW，GAS Intel 语法
 *   CODEGEN_MASM - Windows / Visual Studio ml64，MASM 语法
 */
typedef enum {
    CODEGEN_GAS,
    CODEGEN_MASM
} CodegenTarget;

char *codegen_generate(ASTNode *program, CodegenTarget target);
int codegen_had_error(void);

#endif
