#include <stdio.h>
#include <stdlib.h>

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
/* --ssa / --ssa-opt / --ssa-regalloc / --ssa-x64-regalloc / --ssa-stats 调试输出配置（ADR-0029） */
static int g_dump_ssa = 0;
static int g_dump_ssa_opt = 0;
static int g_dump_ssa_regalloc = 0;
static int g_dump_ssa_x64_regalloc = 0;
static int g_dump_ssa_stats = 0;
static const char *g_src_path = NULL; /* 输入文件路径，用于语义诊断定位 */

void codegen_set_user_program(int enabled) { x64_emit_set_user_program(enabled); }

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

/* 打印块参数 SSA 观察器 dump：读取 irgen 双发射产出的真实 SSA 并先做结构校验。
 * --ssa 保持输出原始 SSA；--ssa-opt 运行 NP-11 S2 优化遍并复验后打印；
 * --ssa-regalloc 运行 NP-11 S3a 平台无关线性扫描分配并打印抽象槽位方案；
 * --ssa-x64-regalloc 运行 NP-11 S3b x86-64 ABI 感知物理寄存器映射；
 * --ssa-stats 运行 NP-11 S3c 优化/分配前后块数、指令数、栈帧字节数对比。
 * 标题在此打印（而非 main.c），确保与 --ir 的内容顺序一致、互不干扰。 */
static int codegen_dump_ssa(const BackendAbi *abi) {
    if (!g_dump_ssa && !g_dump_ssa_opt && !g_dump_ssa_regalloc && !g_dump_ssa_x64_regalloc &&
        !g_dump_ssa_stats)
        return 0;
    const SsaProgram *ssa = irgen_get_ssa();
    if (!ssa)
        return 0;
    if (ssa_validate_program(ssa, g_src_path) != 0)
        return -1;
    IrProgram *lowered = ssa_lower_to_ir(ssa);
    if (!lowered)
        return -1;
    ir_free_program(lowered);
    if (g_dump_ssa) {
        printf("=== IR (SSA) ===\n");
        ssa_print_program(ssa);
    }
    if (g_dump_ssa_opt || g_dump_ssa_regalloc || g_dump_ssa_x64_regalloc || g_dump_ssa_stats) {
        X64SsaFuncStat *stats_before = NULL;
        int stats_before_n = 0;
        if (g_dump_ssa_stats && abi)
            stats_before = x64_ssa_collect_stats(ssa, abi, &stats_before_n);
        ssa_optimize_program((SsaProgram *)ssa);
        if (ssa_validate_program(ssa, g_src_path) != 0) {
            free(stats_before);
            return -1;
        }
        IrProgram *opt_lowered = ssa_lower_to_ir(ssa);
        if (!opt_lowered) {
            free(stats_before);
            return -1;
        }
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
                       g_dump_ssa_x64_regalloc || g_dump_ssa_stats);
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
    if (codegen_dump_ssa(is_sysv ? &backend_abi_sysv : &backend_abi_win64) != 0) {
        ir_free_program(ir);
        g_codegen_error = 1;
        return NULL;
    }

    x64_emit_set_source_path(g_src_path);
    char *asm_text = x64_emit_program(ir, target);
    if (x64_emit_had_error()) { /* 内联汇编渲染失败：诊断已输出 */
        free(asm_text);
        ir_free_program(ir);
        g_codegen_error = 1;
        return NULL;
    }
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
                       g_dump_ssa_x64_regalloc || g_dump_ssa_stats);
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
    if (codegen_dump_ssa(NULL) != 0) {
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
