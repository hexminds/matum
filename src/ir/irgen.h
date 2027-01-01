/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATUM_IRGEN_H
#define MATUM_IRGEN_H

#include "ir.h"
#include "ssa.h"

/*
 * AST -> 三地址码（IR）降级。
 * 语义解析（符号收集、类型推断、重载/方法解析）在降级阶段完成，
 * 输出的 IR 不含 AST 指针，也不依赖具体目标平台。
 *
 * user_stmt_start：输入文件在合并后程序中的起始语句下标（用于标记
 * from_input，仅供 --ir 调试输出过滤；传 -1 表示不标记）。
 * src_path：输入文件路径，仅用于语义诊断定位（可为 NULL）。
 */
IrProgram *irgen_build(ASTNode *program, int user_stmt_start, const char *src_path);
int irgen_had_error(void);

/* 设置裸机（freestanding）模式：enabled=1 时 new/delete 要求用户提供
 * malloc/free（定义或 extern 声明），缺失则在语义阶段报 compile_error。 */
void irgen_set_freestanding(int enabled);

/* 设置目标默认调用约定：is_sysv=1 表示 System V AMD64，0 表示 Microsoft x64。
 * ADR-0053 S2。 */
void irgen_set_target_default_abi(int is_sysv);

/* 启用/关闭 SSA 双发射：enabled=1 时 irgen 在降级同步构建块参数 SSA，
 * 供 --ssa 观察器读取；关闭（默认）时完全不执行任何 SSA 逻辑（零影响）。 */
void irgen_set_ssa_dump(int enabled);

/* 获取最近一次 irgen_build 产出的 SSA 程序（未开启双发射时为 NULL）。 */
const SsaProgram *irgen_get_ssa(void);

/* 安装 build_const 键值表（ADR-0082 / FR-38）。按值拷贝字符串；
 * 必须在 irgen_build 之前调用，键值表对整个编译（含导入模块）生效。 */
void irgen_set_build_consts(const char *const *names, const char *const *values, int count);

#endif /* MATUM_IRGEN_H */
