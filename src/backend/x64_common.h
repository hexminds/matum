/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef X64_COMMON_H
#define X64_COMMON_H

#include "../ast.h"
#include "../codebuf.h"
#include "../ir/ssa.h"
#include "backend.h"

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

/* 结构体内存拷贝：rax = 源地址, r11 = 目标地址；破坏 r10 */
void emit_struct_copy_regs(CodeBuf *cb, int sz);

/* x86-64 局部汇编窥孔优化（CM-09b）：按基本块消除自拷贝、冗余 store-then-load、
 * 重复 load 并将 `cmp reg, 0` 折叠为 `test reg, reg`。 */
void x64_peephole_optimize(CodeBuf *cb);

/* 输出 Tatum 源码行号标记 `%line <line> "<norm-path>"`（ADR-0071 / CM-10）。 */
void x64_emit_debug_line(CodeBuf *cb, const char *path, int line, int *io_last_line);

/* ---- NP-11 S3b / TC-0246：x86-64 ABI 感知的 SSA 物理寄存器映射与溢出槽布局 ---- */
typedef struct {
    int value_id;
    const char *name;
    int is_float;
    int start;
    int end;
    int crosses_call;
    int abstract_reg;  /* S3a 抽象槽位；-1 表示 S3a 已溢出 */
    const char *phys;  /* 物理寄存器名（如 "r12" / "r8" / "xmm6"）；NULL 表示溢出到栈 */
    int is_callee;     /* 1 = 落在 callee-saved 集合 */
    int spill_rbp_off; /* > 0 时表示 [rbp - spill_rbp_off] */
    int demoted_spill; /* 1 = S3a 在寄存器中，但因 ABI 池/callee-saved 限制降级到栈 */
} X64SsaRegBinding;

typedef struct {
    const char *func_name;
    const char *abi_name; /* "win64" 或 "sysv" */
    X64SsaRegBinding *bindings;
    int binding_count;
    const char **save_gp;
    int save_gp_count;
    const char **save_xmm;
    int save_xmm_count;
    int spill_slot_count;
    int spill_frame_bytes; /* 按 16 字节向上对齐 */
    int demoted_count;
} X64SsaRegAllocMap;

X64SsaRegAllocMap *x64_ssa_map_regalloc(const SsaRegAllocPlan *plan, const BackendAbi *abi);
void x64_ssa_free_regalloc_map(X64SsaRegAllocMap *map);
void x64_ssa_print_regalloc_map(const SsaProgram *p, const BackendAbi *abi);

/* ---- NP-11 S3c / TC-0247：序言/尾声保存恢复助手与优化/分配前后统计 ---- */
typedef struct {
    const char *func_name;
    int blocks;
    int instrs;
    int spills;
    int spill_frame_bytes;
    int save_gp_count;
    int save_xmm_count;
    int demoted_count;
    int noalias_values;
    int bounds_checks;
} X64SsaFuncStat;

void x64_ssa_emit_prologue_saves(CodeBuf *cb, const X64SsaRegAllocMap *map);
void x64_ssa_emit_epilogue_restores(CodeBuf *cb, const X64SsaRegAllocMap *map);
X64SsaFuncStat *x64_ssa_collect_stats(const SsaProgram *p, const BackendAbi *abi, int *out_count);
void x64_ssa_print_stats_diff(const X64SsaFuncStat *before, int before_count,
                              const X64SsaFuncStat *after, int after_count, const BackendAbi *abi);

#endif /* X64_COMMON_H */
