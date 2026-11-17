#ifndef CODEGEN_H
#define CODEGEN_H

#include "ast.h"
#include "backend/backend.h"

/* CodegenTarget 枚举已移至 backend/backend.h（目标后端抽象的一部分） */

char *codegen_generate(ASTNode *program, CodegenTarget target);
int codegen_had_error(void);

/* 调试支持（--ir）：enabled 为真时把三地址码打印到 stdout；
 * user_stmt_start 是输入文件在合并程序中的起始语句下标，
 * 用于只输出输入文件的函数/全局变量（传 -1 表示不筛选）。 */
void codegen_set_ir_dump(int enabled, int user_stmt_start);

/* 登记输入文件路径：语义阶段（irgen）的诊断用它输出 `<文件>:<行>: error: …`。
 * 传 NULL 时诊断退化为 `error: …`。 */
void codegen_set_source_path(const char *path);

#endif
