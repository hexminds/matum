#ifndef X64_COMMON_H
#define X64_COMMON_H

#include "../ast.h"
#include "../codebuf.h"

/*
 * x86-64 目标共享助手：类型尺寸/分类谓词与窄类型加载指令片段。
 * 与汇编方言（MASM/GAS）无关，codegen.c 与各后端共同使用。
 */

int type_size(VarType t);
int type_size_named(VarType t, const char *struct_name);
int is_string_type(VarType t);
int is_128bit_type(VarType t);
int is_64bit_type(VarType t);
int is_float_type(VarType t);
int is_1byte_type(VarType t);
int is_2byte_type(VarType t);
int is_signed_integer_type(VarType t);
int is_unsigned_32_type(VarType t);
int is_unsigned_64_type(VarType t);

/* 读取 1/2 字节值：有符号按声明类型符号扩展，无符号零扩展 */
void emit_load_narrow_typed(CodeBuf *cb, VarType type, const char *addr);

/* 结构体内存拷贝：rax = 源地址, r11 = 目标地址；破坏 r10、rax、r11 */
void emit_struct_copy_regs(CodeBuf *cb, int sz);

#endif /* X64_COMMON_H */
