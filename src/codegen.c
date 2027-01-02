/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "backend/backend_8086.h"
#include "backend/x64_common.h"
#include "backend/x64_ir.h"
#include "codegen.h"
#include "ir/irgen.h"
#include "ir/ssa.h"

/*
 * 代码生成入口（编排层）。
 *
 * 流水线：
 *   AST --irgen_build--> 三地址码 IR --x64_emit_program--> 目标汇编文本
 *
 * 全部语义解析（符号表、类型推断、重载/方法解析、字段偏移）
 * 均在 ir/irgen.c 中完成；平台相关的发射细节由 backend/x64_ir.c
 * 通过目标后端接口（backend/backend.h）完成。
 */

static int g_codegen_error = 0;

/* --ir 调试输出配置：是否打印、输入文件起始语句下标（-1 = 不筛选） */
static int g_win64_tatum = 0;
static int g_dump_ir = 0;
static int g_user_stmt_start = -1;
/* --ssa / --ssa-opt / --ssa-regalloc / --ssa-x64-regalloc / --ssa-stats / --ssa-lower
 * 调试输出配置（ADR-0029） */
static int g_dump_ssa = 0;
static int g_dump_ssa_opt = 0;
static int g_dump_ssa_regalloc = 0;
static int g_dump_ssa_x64_regalloc = 0;
static int g_dump_ssa_stats = 0;
static int g_dump_ssa_lower = 0;
static int g_ssa_codegen = 0;
static int g_ssa_regalloc_codegen = 0;
static const char *g_src_path = NULL; /* 输入文件路径，用于语义诊断定位 */

void codegen_set_user_program(int enabled) { x64_emit_set_user_program(enabled); }

void codegen_set_debug_info(int enabled) { x64_emit_set_debug_info(enabled); }

void codegen_set_target_features(int mask) { x64_emit_set_target_features(mask); }

void codegen_set_opt_level(int level) { x64_emit_set_opt_level(level); }

void codegen_set_win64_tatum(int enabled) {
    g_win64_tatum = enabled ? 1 : 0;
    x64_emit_set_win64_tatum(enabled);
}

void codegen_set_ir_dump(int enabled, int user_stmt_start) {
    g_dump_ir = enabled;
    g_user_stmt_start = user_stmt_start;
}

void codegen_set_ssa_dump(int enabled) { g_dump_ssa = enabled; }

void codegen_set_ssa_opt_dump(int enabled) { g_dump_ssa_opt = enabled; }

void codegen_set_ssa_regalloc_dump(int enabled) { g_dump_ssa_regalloc = enabled; }

void codegen_set_ssa_x64_regalloc_dump(int enabled) { g_dump_ssa_x64_regalloc = enabled; }

void codegen_set_ssa_stats_dump(int enabled) { g_dump_ssa_stats = enabled; }

void codegen_set_ssa_lower_dump(int enabled) { g_dump_ssa_lower = enabled; }

void codegen_set_ssa_codegen(int enabled) { g_ssa_codegen = enabled ? 1 : 0; }

void codegen_set_ssa_regalloc_codegen(int enabled) { g_ssa_regalloc_codegen = enabled ? 1 : 0; }

static void codegen_print_ssa_lower_summary(const IrProgram *ir) {
    printf("=== IR (SSA LOWERED) ===\n");
    printf("meta globals=%d strings=%d floats=%d externs=%d funcs=%d\n", ir->global_count,
           ir->string_count, ir->float_count, ir->extern_count, ir->func_count);
    for (int i = 0; i < ir->func_count; i++) {
        const IrFunc *f = &ir->funcs[i];
        int labels = 0, calls = 0, intrinsics = 0, jumps = 0;
        for (int k = 0; k < f->code_count; k++) {
            const IrInstr *in = &f->code[k];
            if (in->op == IR_LABEL)
                labels++;
            else if (in->op == IR_JMP || in->op == IR_JZ)
                jumps++;
            else if (in->op == IR_CALL)
                calls++;
            else if (in->op == IR_INTRINSIC)
                intrinsics++;
        }
        if (f->from_input) {
            printf("func @%s from_input=%d params=%d labels=%d jumps=%d calls=%d intrinsics=%d"
                   " sret=%d abi=%d\n",
                   f->name ? f->name : "?", f->from_input, f->param_count, labels, jumps, calls,
                   intrinsics, f->sret, f->call_abi);
            for (int k = 0; k < f->code_count; k++) {
                const IrInstr *in = &f->code[k];
                if (in->op == IR_LABEL)
                    printf("  L%d:\n", in->label);
                else if (in->op == IR_JMP)
                    printf("  jmp L%d\n", in->label);
                else if (in->op == IR_JZ)
                    printf("  jz L%d\n", in->label);
                else if (in->op == IR_CALL)
                    printf("  call @%s args=%d\n", in->sym_name ? in->sym_name : "?",
                           in->arg_count);
                else if (in->op == IR_INTRINSIC)
                    printf("  intrinsic id=%d args=%d\n", in->intrinsic, in->arg_count);
            }
        }
    }
}

static int codegen_ir_func_max_label(const IrProgram *p) {
    int max_lbl = 0;
    for (int i = 0; i < p->func_count; i++) {
        const IrFunc *f = &p->funcs[i];
        if (f->next_label > max_lbl)
            max_lbl = f->next_label;
        for (int k = 0; k < f->code_count; k++) {
            const IrInstr *in = &f->code[k];
            if ((in->op == IR_LABEL || in->op == IR_JMP || in->op == IR_JZ) && in->label >= max_lbl)
                max_lbl = in->label + 1;
        }
    }
    return max_lbl;
}

static int codegen_ssa_func_eligible(const IrFunc *bf, const IrFunc *sf) {
    if (!bf || !sf || !bf->from_input)
        return 0;
    if (bf->sret || bf->is_naked || bf->is_interrupt || bf->is_panic_handler || bf->sym_overloaded)
        return 0;
    /* 确保降级后的调用/标签/返回完整（防止未双发射表达式导致空 ret） */
    for (int k = 0; k < sf->code_count; k++) {
        const IrInstr *in = &sf->code[k];
        if (in->op == IR_CALL && !(in->flags & IRF_INDIRECT) && !in->sym_name)
            return 0;
        if (in->op == IR_RET && !bf->is_void && !(in->flags & IRF_RET_VAL))
            return 0;
    }
    return 1;
}

static int codegen_ssa_func_incomplete(const SsaProgram *ssa, const char *name,
                                       int sym_overload_index) {
    if (!ssa || !name)
        return 1;
    for (int i = 0; i < ssa->func_count; i++) {
        const SsaFunc *sf = &ssa->funcs[i];
        if (sf->name && strcmp(sf->name, name) == 0 && sf->sym_overload_index == sym_overload_index)
            return sf->incomplete;
    }
    return 1;
}

/* 将优化并降级后的 SSA 用户函数安全替换进 base IrProgram（swap 所有权，零泄漏）。
 * 同时将替换函数的整数标签整体平移到 base 现有最大标签之上，避免与预置库 matum_L%d 冲突。 */
static int codegen_splice_ssa_funcs(IrProgram *base, const SsaProgram *ssa, IrProgram *ssa_ir) {
    int label_bias = codegen_ir_func_max_label(base);
    int replaced = 0;
    for (int i = 0; i < base->func_count; i++) {
        IrFunc *bf = &base->funcs[i];
        if (!bf->from_input || !bf->name)
            continue;
        if (codegen_ssa_func_incomplete(ssa, bf->name, bf->sym_overload_index))
            continue;
        for (int j = 0; j < ssa_ir->func_count; j++) {
            IrFunc *sf = &ssa_ir->funcs[j];
            if (!sf->name || strcmp(bf->name, sf->name) != 0)
                continue;
            if (bf->sym_overload_index != sf->sym_overload_index)
                continue;
            if (!codegen_ssa_func_eligible(bf, sf))
                break;
            for (int k = 0; k < sf->code_count; k++) {
                IrInstr *in = &sf->code[k];
                if (in->op == IR_LABEL || in->op == IR_JMP || in->op == IR_JZ)
                    in->label += label_bias;
            }
            sf->next_label += label_bias;
            /* swap：让 ir_free_program(ssa_ir) 回收旧函数体，base 持有优化降级后的函数体 */
            IrFunc tmp = *bf;
            *bf = *sf;
            *sf = tmp;
            replaced++;
            break;
        }
    }
    /* ssa_lower_to_ir_with_meta may append new string literals (e.g. "index out of bounds")
     * that were not present in base->strings; preserve indices when splicing. */
    for (int i = base->string_count; i < ssa_ir->string_count; i++) {
        ir_add_string_len(base, ssa_ir->strings[i].value, ssa_ir->strings[i].len);
    }
    return replaced;
}

/* 打印块参数 SSA 观察器 dump：读取 irgen 双发射产出的真实 SSA 并先做结构校验。
 * --ssa 保持输出原始 SSA；--ssa-opt 运行 NP-11 S2 优化遍并复验后打印；
 * --ssa-regalloc 运行 NP-11 S3a 平台无关线性扫描分配并打印抽象槽位方案；
 * --ssa-x64-regalloc 运行 NP-11 S3b x86-64 ABI 感知物理寄存器映射；
 * --ssa-stats 运行 NP-11 S3c 优化/分配前后块数、指令数、栈帧字节数对比；
 * --ssa-lower 运行 NP-11 S4a 元数据补全后的 SSA->IR 降级并输出摘要。
 * 标题在此打印（而非 main.c），确保与 --ir 的内容顺序一致、互不干扰。 */
static int codegen_dump_ssa(const BackendAbi *abi, const IrProgram *meta) {
    if (!g_dump_ssa && !g_dump_ssa_opt && !g_dump_ssa_regalloc && !g_dump_ssa_x64_regalloc &&
        !g_dump_ssa_stats && !g_dump_ssa_lower)
        return 0;
    const SsaProgram *ssa = irgen_get_ssa();
    if (!ssa)
        return 0;
    if (ssa_validate_program(ssa, g_src_path) != 0)
        return -1;
    IrProgram *lowered = ssa_lower_to_ir_with_meta(ssa, meta);
    if (!lowered)
        return -1;
    ir_free_program(lowered);
    if (g_dump_ssa) {
        printf("=== IR (SSA) ===\n");
        ssa_print_program(ssa);
    }
    if (g_dump_ssa_opt || g_dump_ssa_regalloc || g_dump_ssa_x64_regalloc || g_dump_ssa_stats ||
        g_dump_ssa_lower) {
        X64SsaFuncStat *stats_before = NULL;
        int stats_before_n = 0;
        if (g_dump_ssa_stats && abi)
            stats_before = x64_ssa_collect_stats(ssa, abi, &stats_before_n);
        ssa_optimize_program((SsaProgram *)ssa);
        if (ssa_validate_program(ssa, g_src_path) != 0) {
            free(stats_before);
            return -1;
        }
        IrProgram *opt_lowered = ssa_lower_to_ir_with_meta(ssa, meta);
        if (!opt_lowered) {
            free(stats_before);
            return -1;
        }
        if (g_dump_ssa_lower)
            codegen_print_ssa_lower_summary(opt_lowered);
        ir_free_program(opt_lowered);
        if (g_dump_ssa_opt) {
            printf("=== IR (SSA OPT) ===\n");
            ssa_print_program(ssa);
        }
        if (g_dump_ssa_regalloc) {
            printf("=== SSA REGALLOC (abstract) ===\n");
            ssa_print_regalloc_program(ssa, 8, 8);
        }
        if (g_dump_ssa_x64_regalloc && abi) {
            printf("=== SSA REGALLOC (x64 %s) ===\n", abi->is_sysv ? "sysv" : "win64");
            x64_ssa_print_regalloc_map(ssa, abi);
        }
        if (g_dump_ssa_stats && abi) {
            int stats_after_n = 0;
            X64SsaFuncStat *stats_after = x64_ssa_collect_stats(ssa, abi, &stats_after_n);
            x64_ssa_print_stats_diff(stats_before, stats_before_n, stats_after, stats_after_n, abi);
            free(stats_after);
        }
        free(stats_before);
    }
    return 0;
}

void codegen_set_source_path(const char *path) { g_src_path = path; }

void codegen_set_unit_mode(int is_library_unit, int emit_package_publics) {
    x64_emit_set_unit_mode(is_library_unit, emit_package_publics);
}

void codegen_set_freestanding(int enabled, const char *entry_symbol) {
    x64_emit_set_freestanding(enabled, entry_symbol);
    irgen_set_freestanding(enabled);
}

int codegen_had_error(void) { return g_codegen_error || irgen_had_error(); }

char *codegen_generate(ASTNode *program, CodegenTarget target) {
    g_codegen_error = 0;

    /* 目标默认调用约定（ADR-0053 S2）：GAS/Darwin 非 win64-tatum 为 SysV，
     * 其余（MASM / win64-tatum）为 Win64。 */
    int is_sysv = (target == CODEGEN_GAS || target == CODEGEN_DARWIN) && !g_win64_tatum;
    irgen_set_target_default_abi(is_sysv);
    irgen_set_ssa_dump(g_dump_ssa || g_dump_ssa_opt || g_dump_ssa_regalloc ||
                       g_dump_ssa_x64_regalloc || g_dump_ssa_stats || g_dump_ssa_lower ||
                       g_ssa_codegen || g_ssa_regalloc_codegen);
    IrProgram *ir = irgen_build(program, g_user_stmt_start, g_src_path);
    if (!ir) {
        g_codegen_error = 1;
        return NULL;
    }
    if (irgen_had_error()) {
        ir_free_program(ir);
        g_codegen_error = 1;
        return NULL;
    }

    if (g_dump_ir)
        ir_print_program(ir, 1);
    if (codegen_dump_ssa(is_sysv ? &backend_abi_sysv : &backend_abi_win64, ir) != 0) {
        ir_free_program(ir);
        g_codegen_error = 1;
        return NULL;
    }

    IrProgram *emit_ir = ir;
    IrProgram *ssa_emit_ir = NULL;
    const SsaProgram *ssa_for_regalloc = NULL;
    if (g_ssa_codegen || g_ssa_regalloc_codegen) {
        const SsaProgram *ssa = irgen_get_ssa();
        if (!ssa || ssa_validate_program(ssa, g_src_path) != 0) {
            ir_free_program(ir);
            g_codegen_error = 1;
            return NULL;
        }
        ssa_optimize_program((SsaProgram *)ssa);
        if (ssa_validate_program(ssa, g_src_path) != 0) {
            ir_free_program(ir);
            g_codegen_error = 1;
            return NULL;
        }
        if (g_ssa_codegen) {
            ssa_emit_ir = ssa_lower_to_ir_with_meta(ssa, ir);
            if (!ssa_emit_ir) {
                ir_free_program(ir);
                g_codegen_error = 1;
                return NULL;
            }
            codegen_splice_ssa_funcs(ir, ssa, ssa_emit_ir);
            ir_free_program(ssa_emit_ir);
            ssa_emit_ir = NULL;
        }
        if (g_ssa_regalloc_codegen)
            ssa_for_regalloc = ssa;
    }

    x64_emit_set_source_path(g_src_path);
    x64_emit_set_ssa_regalloc_program(ssa_for_regalloc);
    char *asm_text = x64_emit_program(emit_ir, target);
    x64_emit_set_ssa_regalloc_program(NULL);
    if (x64_emit_had_error()) { /* 内联汇编渲染失败：诊断已输出 */
        free(asm_text);
        if (ssa_emit_ir)
            ir_free_program(ssa_emit_ir);
        ir_free_program(ir);
        g_codegen_error = 1;
        return NULL;
    }
    if (ssa_emit_ir)
        ir_free_program(ssa_emit_ir);
    ir_free_program(ir);
    return asm_text;
}

char *codegen_generate_8086(ASTNode *program) {
    g_codegen_error = 0;

    /* 能力门禁放在最前面：AST 带行号，能在用户写错类型的那一行报错；
     * 只走 IR 的话行号在 IR 阶段已经丢了（IrInstr 只有 IR_ASM 带 line）。 */
    if (target8086_check_ast(program, g_user_stmt_start, g_src_path) != 0) {
        g_codegen_error = 1;
        return NULL;
    }

    irgen_set_target_default_abi(0);
    irgen_set_ssa_dump(g_dump_ssa || g_dump_ssa_opt || g_dump_ssa_regalloc ||
                       g_dump_ssa_x64_regalloc || g_dump_ssa_stats || g_dump_ssa_lower);
    IrProgram *ir = irgen_build(program, g_user_stmt_start, g_src_path);
    if (!ir) {
        g_codegen_error = 1;
        return NULL;
    }
    if (irgen_had_error()) {
        ir_free_program(ir);
        g_codegen_error = 1;
        return NULL;
    }

    if (g_dump_ir)
        ir_print_program(ir, 1);
    if (codegen_dump_ssa(NULL, ir) != 0) {
        ir_free_program(ir);
        g_codegen_error = 1;
        return NULL;
    }

    char *asm_text = emit8086_program(ir, g_src_path);
    ir_free_program(ir);
    if (!asm_text || emit8086_had_error()) {
        free(asm_text);
        g_codegen_error = 1;
        return NULL;
    }
    return asm_text;
}
