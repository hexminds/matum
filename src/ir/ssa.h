#ifndef MATUM_SSA_H
#define MATUM_SSA_H

#include "ir.h"   /* IrOp（复用语义动作）、VarType（经 ir.h 引入 ast.h）*/

/*
 * 块参数 SSA 中间表示（ADR-0029，C1 第一切片：数据结构 + 观察器）。
 *
 * 与线性三地址码（ir.h）的关系：
 * - 块参数 SSA 用「基本块 + 块参数 + 带实参的跳转」取代「label + goto」，
 *   跨块的活跃值通过块参数传递，跳转处显式传实参，不使用 phi 指令。
 * - 全部为平台无关 IR（I-02）：无寄存器名、无段名、无 ABI 常量。
 * - 符号名保持逻辑名，由目标后端在发射时完成命名（mangle）。
 */

/* SSA 值引用：块参数或某条指令的结果，本切片用唯一编号 + 类型表达。
 * name 为展示名（如 "%t0"、"%arg0"、"x"），仅用于 --ssa 打印，
 * 由构造方保证其生命周期稳定（本切片探针使用字符串字面量）。 */
typedef struct {
    int         id;      /* 全程序唯一编号 */
    VarType     type;    /* 值的类型 */
    const char *name;    /* 展示名（仅打印用） */
} SsaValue;

/* 块参数：基本块入口处接收的跨块活跃值 */
typedef struct {
    const char *name;    /* 块内引用名 */
    VarType     type;
} SsaBlockArg;

/* 终结符种类 */
typedef enum {
    SSA_TERM_JUMP,        /* jump 目标块(实参...) */
    SSA_TERM_BRANCH,      /* br 条件值, then 块(实参...), else 块(实参...) */
    SSA_TERM_RETURN,      /* ret [返回值] */
    SSA_TERM_ASM,         /* 内联汇编原文，延续线性 IR 的 IR_ASM 承载 */
    SSA_TERM_UNREACHABLE
} SsaTermKind;

/* 块终结符：基本块的最后一条语义动作 */
typedef struct {
    SsaTermKind kind;
    /* BRANCH */
    SsaValue   cond;          /* 条件值 */
    int        then_block;    /* then 目标块编号 */
    int        else_block;    /* else 目标块编号 */
    SsaValue  *then_args;     /* then 侧实参 */
    int        then_arg_count;
    SsaValue  *else_args;     /* else 侧实参 */
    int        else_arg_count;
    /* JUMP */
    int        jump_block;    /* 目标块编号 */
    SsaValue  *jump_args;     /* 实参列表 */
    int        jump_arg_count;
    /* RETURN */
    SsaValue   ret_value;
    int        has_ret_value;
    /* ASM */
    const char *asm_text;
} SsaTerminator;

/* SSA 指令：每条至多一个运算符、若干值源、一个值结果 */
typedef struct {
    IrOp        op;          /* 复用现行 IrOp 语义动作 */
    const char *text;        /* 运算符 / 辅助名字（如 "+"、"cmp"） */
    SsaValue    result;
    int         has_result;
    SsaValue    lhs;         /* 源操作数 */
    SsaValue    rhs;         /* 源操作数 */
    int         has_rhs;
    VarType     type;        /* 结果/操作值类型 */
    long long   imm;         /* 立即数（IR_ADD_IMM 等） */
    int         line;        /* 源行号（ASM 用；0 = 未知） */
} SsaInstr;

/* 基本块 */
typedef struct {
    int           id;
    SsaBlockArg  *params;
    int           param_count;
    SsaInstr     *instrs;
    int           instr_count;
    SsaTerminator term;
} SsaBlock;

/* SSA 函数 */
typedef struct {
    const char *name;
    VarType     ret_type;
    SsaBlock   *blocks;
    int         block_count;
} SsaFunc;

/* SSA 程序 */
typedef struct {
    SsaFunc *funcs;
    int      func_count;
    int      next_value_id;
} SsaProgram;

/* ---- 构造/释放 ---- */
SsaProgram *ssa_new_program(void);
void ssa_free_program(SsaProgram *p);

/* 结构化探针：对一个受控的 if/else 控制流形态构建最小 SSA
 * （两个后继块各带块参数，BRANCH 两侧显式传实参）。
 * 本切片 TDD 的可观察锚点；irgen 直出 SSA 落地后由真实降级路径取代。 */
SsaProgram *ssa_probe_structured(void);

/* 调试输出：把块参数 SSA 打印为稳定文本（--ssa 观察器用） */
void ssa_print_program(const SsaProgram *p);

#endif /* MATUM_SSA_H */
