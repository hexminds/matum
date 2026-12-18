#ifndef MATUM_IRGEN_H
#define MATUM_IRGEN_H

#include "ir.h"

/*
 * AST -> 三地址码（IR）降级。
 * 语义解析（符号收集、类型推断、重载/方法解析）在降级阶段完成，
 * 输出的 IR 不含 AST 指针，也不依赖具体目标平台。
 *
 * user_stmt_start：输入文件在合并后程序中的起始语句下标（用于标记
 * from_input，仅供 --ir 调试输出过滤；传 -1 表示不标记）。
 * src_path：输入文件路径，仅用于语义诊断定位（可为 NULL）。
 */
IrProgram *irgen_build(ASTNode *program, int user_stmt_start,
                       const char *src_path);
int irgen_had_error(void);

/* 设置裸机（freestanding）模式：enabled=1 时 new/delete 要求用户提供
 * malloc/free（定义或 extern 声明），缺失则在语义阶段报 compile_error。 */
void irgen_set_freestanding(int enabled);

#endif /* MATUM_IRGEN_H */
