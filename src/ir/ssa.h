/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATUM_SSA_H
#define MATUM_SSA_H

#include "ir.h" /* IrOp（复用语义动作）、VarType（经 ir.h 引入 ast.h）*/

/*
 * 块参数 SSA 中间表示（ADR-0029，C1 第一切片：数据结构 + 观察器）。
 *
 * 与线性三地址码（ir.h）的关系：
 * - 块参数 SSA 用「基本块 + 块参数 + 带实参的跳转」取代「label + goto」，
 *   跨块的活跃值通过块参数传递，跳转处显式传实参，不使用 phi 指令。
 * - 全部为平台无关 IR（I-02）：无寄存器名、无段名、无 ABI 常量。
 * - 符号名保持逻辑名，由目标后端在发射时完成命名（mangle）。
 */

/* SSA 值引用：块参数或某条指令的结果，携带完整 IrVarKind 元数据（TC-0242），
 * 供后续常量折叠（S2）与无损 Lowering 到 IrProgram 使用。
 * name 为展示名（如 "%t0"、"%arg0"、"x"），仅用于 --ssa 打印，
 * 由构造方经 ssa_intern 保证其生命周期稳定。 */
typedef struct {
    int id;           /* 全程序唯一编号 */
    VarType type;     /* 值的类型 */
    const char *name; /* 展示名（仅打印用） */
    IrVarKind kind;   /* IRV_TEMP / IRV_IMM / IRV_FLOAT / IRV_STR / IRV_GLOBAL / IRV_LOCAL */
    long long imm;    /* IRV_IMM（128 位时为低 64 位） */
    long long imm_hi; /* IRV_IMM 的 128 位高 64 位 */
    int lit_index;    /* IRV_FLOAT / IRV_STR */
    int is_array;
    int is_param;
    int is_string;
    int is_noalias; /* 1 = 独占无别名（ADR-0064 M4d-1：mut ref(T) 形参等） */
} SsaValue;

/* 块参数：基本块入口处接收的跨块活跃值 */
typedef struct {
    const char *name; /* 块内引用名 */
    VarType type;
    int value_id;   /* 对应的全程序唯一 SsaValue.id（TC-0243） */
    int is_noalias; /* 1 = 独占无别名（ADR-0064 M4d-1） */
} SsaBlockArg;

/* 终结符种类 */
typedef enum {
    SSA_TERM_JUMP,   /* jump 目标块(实参...) */
    SSA_TERM_BRANCH, /* br 条件值, then 块(实参...), else 块(实参...) */
    SSA_TERM_RETURN, /* ret [返回值] */
    SSA_TERM_ASM,    /* 内联汇编原文，延续线性 IR 的 IR_ASM 承载 */
    SSA_TERM_UNREACHABLE
} SsaTermKind;

/* 块终结符：基本块的最后一条语义动作 */
typedef struct {
    SsaTermKind kind;
    /* BRANCH */
    SsaValue cond;       /* 条件值 */
    int then_block;      /* then 目标块编号 */
    int else_block;      /* else 目标块编号 */
    SsaValue *then_args; /* then 侧实参 */
    int then_arg_count;
    SsaValue *else_args; /* else 侧实参 */
    int else_arg_count;
    /* JUMP */
    int jump_block;      /* 目标块编号 */
    SsaValue *jump_args; /* 实参列表 */
    int jump_arg_count;
    /* RETURN */
    SsaValue ret_value;
    int has_ret_value;
    /* ASM */
    const char *asm_text;
} SsaTerminator;

/* SSA 指令：每条至多一个运算符、若干值源、一个值结果 */
typedef struct {
    IrOp op;          /* 复用现行 IrOp 语义动作 */
    const char *text; /* 运算符 / 辅助名字（如 "+"、"cmp"） */
    SsaValue result;
    int has_result;
    SsaValue lhs; /* 源操作数 */
    SsaValue rhs; /* 源操作数 */
    int has_rhs;
    SsaValue *args; /* 实参列表（IR_CALL 的 N 个实参） */
    int arg_count;
    VarType type;                /* 结果/操作值类型 */
    long long imm;               /* 立即数（IR_ADD_IMM 等） */
    int flags;                   /* IRF_* 与 IRC_* 元数据（浮点/宽/无符号/转换模式） */
    int line;                    /* 源行号（ASM 用；0 = 未知） */
    int sym_overload_index;      /* IR_CALL 目标的重载序号（0 = 非重载/首重载） */
    int sym_plain_extern;        /* 1 = 未修饰外部符号（extern function） */
    const char *sym_export_name; /* #[export_name = "..."] 覆盖符号名（NULL = 未指定） */
    int call_abi;                /* CALL_ABI_* 调用约定（0 = CALL_ABI_DEFAULT） */
    int atomic_order;            /* IR_ORD_*（ADR-0063 M4c-1，仅原子/屏障指令） */
    int atomic_fail_order;       /* IR_ORD_*（仅 IR_ATOMIC_CMPXCHG 失败内存序） */
} SsaInstr;

/* 基本块 */
typedef struct {
    int id;
    SsaBlockArg *params;
    int param_count;
    SsaInstr *instrs;
    int instr_count;
    SsaTerminator term;
} SsaBlock;

/* SSA 函数 */
typedef struct {
    const char *name;
    VarType ret_type;
    int sym_overload_index;
    int sym_overloaded;
    int incomplete; /* 1 = 函数体内含跳过 SSA 双发射的构筑，禁止在 --ssa-codegen 中替换 */
    SsaBlock *blocks;
    int block_count;
} SsaFunc;

/* SSA 程序 */
typedef struct {
    SsaFunc *funcs;
    int func_count;
    int next_value_id;
    int next_temp; /* %tN 展示名计数器 */
    char **names;  /* 动态展示名池（ssa_intern 分配，释放时统一回收） */
    int name_count;
    int name_cap;
} SsaProgram;

/* ---- 构造/释放 ---- */
SsaProgram *ssa_new_program(void);
void ssa_free_program(SsaProgram *p);

/* 名称池：把展示名拷贝进程序并返回稳定指针（打印期间有效）。 */
const char *ssa_intern(SsaProgram *p, const char *name);

/* 分配一个新的临时展示名（%t0/%t1…），已 intern。 */
const char *ssa_temp_name(SsaProgram *p);

/* 分配一个 SSA 值引用（唯一编号 + 类型 + 展示名，展示名已 intern，默认 IRV_TEMP）。 */
SsaValue ssa_value_new(SsaProgram *p, VarType type, const char *name);

/* 分配一个整数/枚举/null 立即数 SSA 值（kind = IRV_IMM）。 */
SsaValue ssa_value_imm(SsaProgram *p, VarType type, long long imm, const char *name);

/* 分配一个字符串字面量 SSA 值（kind = IRV_STR）。 */
SsaValue ssa_value_str(SsaProgram *p, int lit_index, const char *name);

/* 分配一个 C 字符串字面量 SSA 值（kind = IRV_CSTR）。 */
SsaValue ssa_value_cstr(SsaProgram *p, int lit_index, const char *name);

/* 分配一个浮点字面量 SSA 值（kind = IRV_FLOAT）。 */
SsaValue ssa_value_float(SsaProgram *p, VarType type, int lit_index, const char *name);

/* 分配一个全局变量/数组符号 SSA 值（kind = IRV_GLOBAL）。 */
SsaValue ssa_value_global(SsaProgram *p, VarType type, const char *name, int is_array,
                          int is_string);

/* 构造一个局部变量/数组引用 SSA 值（IRV_LOCAL，保留 is_array/is_param/is_string 元数据） */
SsaValue ssa_value_local(SsaProgram *p, VarType type, const char *name, int is_array, int is_param,
                         int is_string);

/* 追加一个函数，返回其内部存储指针（f->name 由调用方保证生命周期）。 */
SsaFunc *ssa_program_add_func(SsaProgram *p, const char *name, VarType ret_type);

/* 追加一个基本块（id 为块内唯一编号）。 */
SsaBlock *ssa_func_add_block(SsaFunc *f, int id);

/* 追加一个块参数，返回其值引用（参数名已 intern，值名与参数名一致）。 */
void ssa_set_cur_line(int line);
SsaValue ssa_block_add_param(SsaProgram *p, SsaBlock *blk, const char *name, VarType type);

/* 向当前块追加一条 SSA 指令（单结果、至多两个源操作数）。 */
void ssa_block_add_instr(SsaBlock *blk, IrOp op, const char *text, VarType type, SsaValue result,
                         int has_result, SsaValue lhs, SsaValue rhs, int has_rhs, long long imm,
                         int flags);

/* 追加一条调用指令（op=IR_CALL，text=callee，args 承载 N 个实参）。
 * 实参数组由构造器内部拷贝，调用方负责释放传入的 args 内存。 */
void ssa_block_add_call(SsaBlock *blk, const char *callee, VarType ret_type, SsaValue result,
                        int has_result, const SsaValue *args, int arg_count);

/* 追加一条多实参指令（如 IR_STORE_ARR），args 承载 N 个源操作数。
 * 实参数组由构造器内部拷贝，调用方负责释放传入的 args 内存。 */
void ssa_block_add_instr_args(SsaBlock *blk, IrOp op, const char *text, VarType type,
                              SsaValue result, int has_result, const SsaValue *args, int arg_count);

/* 终结符：无条件跳转（带实参）。 */
void ssa_term_jump(SsaBlock *blk, int target, const SsaValue *args, int arg_count);

/* 终结符：条件分支（cond, then(实参…), else(实参…)）。 */
void ssa_term_branch(SsaBlock *blk, SsaValue cond, int then_block, const SsaValue *then_args,
                     int then_arg_count, int else_block, const SsaValue *else_args,
                     int else_arg_count);

/* 终结符：返回（可带返回值）。 */
void ssa_term_return(SsaBlock *blk, SsaValue value, int has_value);

/* 调试输出：把块参数 SSA 打印为稳定文本（--ssa 观察器用） */
void ssa_print_program(const SsaProgram *p);

/* 结构合法性校验（ADR-0029 / TC-0241）：
 * 检查每个函数至少有一个基本块、块编号唯一、跳转/分支目标块存在、
 * 跳转实参数量与目标块参数数量严格匹配、非空引用与条件值 id >= 0。
 * 错误确定性输出至 stderr，返回错误数（0 = 合法）。 */
int ssa_validate_program(const SsaProgram *p, const char *src_path);

/* 基础 Lowering（ADR-0029 / TC-0241 / TC-0248）：
 * 将 Block-Argument SSA 确定性降级为线性 IrProgram（块标签 + 边上块参数
 * 并行 IR_MOVE 临时快照 + IR_JZ/IR_JMP/IR_RET/IR_ASM）。
 * 平台无关（I-02），返回新分配的 IrProgram*，由调用方 ir_free_program()。
 * meta != NULL 时完整复制 globals/strings/floats/externs 及函数/调用元数据，
 * 并为 IR_LABEL/IR_JMP/IR_JZ 分配确定性整数 label 编号。 */
IrProgram *ssa_lower_to_ir(const SsaProgram *p);
IrProgram *ssa_lower_to_ir_with_meta(const SsaProgram *p, const IrProgram *meta);

/* 基础优化遍（ADR-0029 / NP-11 S2 / TC-0243；ADR-0064 M4d-2 / TC-0277）：
 * 确定性固定点执行：整数常量传播与折叠、分支折叠（br const -> jump）、
 * 不可达基本块清理、保守边界检查消除（IR_BOUNDS_CHECK）、
 * 级联死代码消除（保护副作用、volatile/atomic 与未消除的 IR_BOUNDS_CHECK）。
 * 平台无关（I-02），返回本轮改写/消除总数。 */
int ssa_optimize_program(SsaProgram *p);

/* 统计单函数的 noalias 值数量与 IR_BOUNDS_CHECK 指令数量（ADR-0064 M4d-2）。 */
int ssa_func_count_noalias(const SsaFunc *f);
int ssa_func_count_bounds_checks(const SsaFunc *f);

/* ---- 平台无关活跃区间与线性扫描寄存器分配（ADR-0029 / NP-11 S3a / TC-0245） ---- */
typedef struct {
    int value_id;
    const char *name;
    int is_float;
    int start;        /* 定义点线性位置 */
    int end;          /* 最后使用点线性位置 */
    int crosses_call; /* 是否跨越 IR_CALL */
    int reg;          /* 抽象寄存器槽编号 >= 0；-1 表示溢出 */
    int spill_slot;   /* 溢出槽编号 >= 0；-1 表示在寄存器中 */
} SsaLiveInterval;

typedef struct {
    const char *func_name;
    SsaLiveInterval *intervals;
    int interval_count;
    int gp_reg_budget;
    int fp_reg_budget;
    int gp_regs_used;
    int fp_regs_used;
    int gp_spill_count;
    int fp_spill_count;
} SsaRegAllocPlan;

SsaRegAllocPlan *ssa_linear_scan_func(const SsaFunc *f, int max_value_id, int gp_budget,
                                      int fp_budget);
void ssa_free_regalloc_plan(SsaRegAllocPlan *plan);
void ssa_print_regalloc_program(const SsaProgram *p, int gp_budget, int fp_budget);

/* ---- Platform-independent f64 reduction loop vectorization analysis (ADR-0084 S3) ---- */
#define SSA_VEC_MAX_OPS 32
#define SSA_VEC_MAX_INV 16

typedef enum {
    SSAVEC_OP_CAST_IV = 0, /* convert induction variable i64 lane -> f64 lane */
    SSAVEC_OP_ADD,         /* a + b */
    SSAVEC_OP_SUB,         /* a - b */
    SSAVEC_OP_MUL,         /* a * b */
    SSAVEC_OP_DIV,         /* a / b */
    SSAVEC_OP_NEG,         /* -a */
    SSAVEC_OP_FMA          /* a * b + c (fused multiply-add when target supports FMA) */
} SsaVecOpKind;

typedef enum {
    SSAVEC_SRC_NONE = 0,
    SSAVEC_SRC_INV,   /* broadcast loop-invariant f64 param inv_value_ids[idx] */
    SSAVEC_SRC_FLOAT, /* broadcast float literal pool entry idx */
    SSAVEC_SRC_TEMP,  /* vector result of ops[idx] */
    SSAVEC_SRC_IV     /* vector induction variable (cast to f64) */
} SsaVecSrcKind;

typedef struct {
    SsaVecSrcKind kind;
    int idx;
} SsaVecSrc;

typedef struct {
    SsaVecOpKind kind;
    SsaVecSrc a;
    SsaVecSrc b;
    SsaVecSrc c;
} SsaVecOp;

typedef struct {
    int valid;
    int preheader_idx; /* block index jumping into hdr_id before the loop */
    int hdr_idx;       /* loop header block index */
    int body_idx;      /* loop body block index */
    int hdr_id;
    int body_id;
    int exit_id;
    int iv_value_id;  /* header block param value_id for i64 induction var */
    int red_value_id; /* header block param value_id for f64 additive reduction */
    SsaValue bound;   /* loop upper bound value (i < bound) */
    int inv_value_ids[SSA_VEC_MAX_INV];
    int inv_count;
    SsaVecOp ops[SSA_VEC_MAX_OPS];
    int op_count;
    SsaVecSrc red_term; /* value added to reduction accumulator each iteration */
    int uses_fma;
} SsaVecLoop;

int ssa_analyze_f64_vec_loop(const SsaFunc *f, int enable_fma, SsaVecLoop *out);

#endif /* MATUM_SSA_H */
