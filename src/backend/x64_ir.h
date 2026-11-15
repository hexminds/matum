#ifndef MATUM_X64_IR_H
#define MATUM_X64_IR_H

#include "../ir/ir.h"
#include "../backend/backend.h"

/* 以 IR（三地址码）为输入，发射目标相关的 x86-64 汇编文本。 */
char *x64_emit_program(const IrProgram *program, CodegenTarget target);

#endif /* MATUM_X64_IR_H */
