/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef CODEGEN_H
#define CODEGEN_H

#include "ast.h"
#include "backend/backend.h"

/* CodegenTarget 枚举已移至 backend/backend.h（目标后端抽象的一部分） */

char *codegen_generate(ASTNode *program, CodegenTarget target);

/* 16 位 8086 实模式 ROM 目标（ADR-0014）：先做带行号的能力门禁，
 * 再走 IR，最后由 backend_8086 发射 NASM 文本。 */
char *codegen_generate_8086(ASTNode *program);

int codegen_had_error(void);

/* 调试支持（--ir）：enabled 为真时把三地址码打印到 stdout；
 * user_stmt_start 是输入文件在合并程序中的起始语句下标，
 * 用于只输出输入文件的函数/全局变量（传 -1 表示不筛选）。 */
void codegen_set_ir_dump(int enabled, int user_stmt_start);

/* 调试支持（--ssa）：enabled 为真时打印块参数 SSA 观察器 dump（ADR-0029，
 * C1 第一切片）。本切片走「线性 IR → 结构化探针 → ssa_print_program」的
 * 最小可观察路径，不接真实 irgen 降级、不改现有发射路径。 */
void codegen_set_ssa_dump(int enabled);

/* 调试支持（--ssa-opt）：enabled 为真时在校验后执行 ssa_optimize_program()
 * （常量传播/折叠 + 分支折叠 + 不可达块清理 + 级联 DCE）并打印优化后 SSA。 */
void codegen_set_ssa_opt_dump(int enabled);

/* 调试支持（--ssa-regalloc）：enabled 为真时打印平台无关线性扫描寄存器分配方案（NP-11 S3a）。 */
void codegen_set_ssa_regalloc_dump(int enabled);

/* 调试支持（--ssa-x64-regalloc）：enabled 为真时打印 x86-64 ABI
 * 感知物理寄存器映射与溢出槽布局（NP-11 S3b）。 */
void codegen_set_ssa_x64_regalloc_dump(int enabled);

/* 调试支持（--ssa-stats）：enabled 为真时打印 SSA 优化与寄存器分配前后
 * 指令数/栈帧对比（NP-11 S3c）。 */
void codegen_set_ssa_stats_dump(int enabled);

/* 调试支持（--ssa-lower）：enabled 为真时打印元数据补全后的 SSA->IR 降级摘要
 * （NP-11 S4a / TC-0248）。 */
void codegen_set_ssa_lower_dump(int enabled);

/* 实验开关（--ssa-codegen）：enabled 为真时将优化并降级后的 SSA IR
 * 实际送入目标后端发射代码（NP-11 S4b / TC-0249，默认关闭）。 */
void codegen_set_ssa_codegen(int enabled);

/* 实验开关（--ssa-regalloc-codegen）：enabled 为真时由 ssa_linear_scan_func +
 * x64_ssa_map_regalloc 驱动合格函数的物理寄存器分配发射（CM-08 / TC-0294，默认关闭）。 */
void codegen_set_ssa_regalloc_codegen(int enabled);

/* 登记输入文件路径：语义阶段（irgen）的诊断用它输出 `<文件>:<行>: error: …`。
 * 传 NULL 时诊断退化为 `error: …`。 */
void codegen_set_source_path(const char *path);
void codegen_set_unit_mode(int is_library_unit, int emit_package_publics);
void codegen_set_freestanding(int enabled, const char *entry_symbol);

void codegen_set_win64_tatum(int enabled);

void codegen_set_user_program(int enabled);

/* Debug info (-g / --debug-info, ADR-0071): emit Tatum %line markers when enabled. */
void codegen_set_debug_info(int enabled);

/* Target feature mask (ADR-0084) and optimization level (-O0/-O1). */
void codegen_set_target_features(int mask);
void codegen_set_opt_level(int level);

#endif
