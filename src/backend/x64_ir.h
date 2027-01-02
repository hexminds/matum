/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATUM_X64_IR_H
#define MATUM_X64_IR_H

#include "../backend/backend.h"
#include "../ir/ir.h"
#include "../ir/ssa.h"

/* 以 IR（三地址码）为输入，发射目标相关的 x86-64 汇编文本。 */
char *x64_emit_program(const IrProgram *program, CodegenTarget target);

/* 登记输入文件路径：内联汇编渲染器的诊断用它输出 `<文件>:<行>: error: …`。
 * 传 NULL 时诊断退化为 `error: …`。 */
void x64_emit_set_source_path(const char *path);

/* 上一次 x64_emit_program 是否报过错（内联汇编渲染失败）。 */
int x64_emit_had_error(void);

/* 设置当前发射单元模式：is_library_unit=1 跳过入口/运行时定义；emit_package_publics=1
 * 为导出函数发射 PUBLIC。 */
void x64_emit_set_unit_mode(int is_library_unit, int emit_package_publics);

/* 设置裸机（freestanding）模式：enabled=1 不发射宿主运行库符号，可选指定入口符号名。 */
void x64_emit_set_freestanding(int enabled, const char *entry_symbol);

void x64_emit_set_win64_tatum(int enabled);

void x64_emit_set_user_program(int enabled);

/* Enable/disable Tatum %line source marker emission (-g, ADR-0071). */
void x64_emit_set_debug_info(int enabled);

/* Set target feature bitmask (ADR-0084) and optimization level for backend emission. */
void x64_emit_set_target_features(int mask);
void x64_emit_set_opt_level(int level);

/* Optional: drive register-allocated emission from optimized SSA (CM-08 / TC-0294). */
void x64_emit_set_ssa_regalloc_program(const SsaProgram *ssa);

#endif /* MATUM_X64_IR_H */
