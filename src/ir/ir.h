/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATUM_IR_H
#define MATUM_IR_H

#include <stddef.h>

#include "../ast.h"

/*
 * 三地址码（TAC / IR）中间表示。
 *
 * 流水线：
 *   AST  --irgen-->  IR  --backend/x64_ir-->  目标汇编
 *
 * 设计要点：
 * - IR 只描述语义动作，不包含任何汇编方言/平台细节；
 *   符号名保持逻辑名（重载索引、用户/外部标志随指令携带），
 *   由目标后端在发射时完成命名（mangle）。
 * - 每条指令至多一个运算符、两个源操作数（a、b）和一个目标（dst），
 *   满足三地址码形式；复杂语言结构（结构体、类方法、new 等）
 *   在 AST→IR 阶段被拆解为地址计算 + 载入/存储/调用。
 * - 操作数可以是临时变量、具名局部变量、全局符号、立即数、
 *   浮点/字符串字面量索引或标签。
 */

typedef enum {
    IRV_NONE,
    IRV_TEMP,   /* 编译器生成的临时变量 */
    IRV_LOCAL,  /* 具名局部变量/形参 */
    IRV_GLOBAL, /* 全局变量/数组符号（逻辑名） */
    IRV_IMM,    /* 整数立即数 */
    IRV_FLOAT,  /* 浮点字面量（lit_index 指向 IrProgram.floats） */
    IRV_STR,    /* 字符串字面量（lit_index 指向 IrProgram.strings） */
    IRV_CSTR,   /* C 字符串字面量单指针（lit_index 指向 IrProgram.strings，ADR-0079） */
    IRV_FUNC,   /* 函数符号（取地址用，暂未使用） */
    IRV_LABEL
} IrVarKind;

typedef struct {
    IrVarKind kind;
    VarType type;     /* 操作数自身的类型 */
    const char *name; /* TEMP/LOCAL/GLOBAL/FUNC/LABEL 的名字 */
    long long imm;    /* IRV_IMM（128 位时为低 64 位字） */
    long long imm_hi; /* IRV_IMM 的 128 位高 64 位字（TC-0164） */
    int lit_index;    /* IRV_FLOAT / IRV_STR */
    int is_array;     /* 数组（栈上数组或数组形参） */
    int is_param;     /* 数组形参：栈槽中保存的是指针 */
    int is_string;    /* String 切片（ptr + len 两个槽） */
} IrOperand;

typedef enum {
    IR_ARG_GP,    /* 整数寄存器槽 */
    IR_ARG_XMM,   /* 浮点寄存器槽 */
    IR_ARG_STRUCT /* 按值结构体：操作数是指向源结构体的地址 */
} IrArgMode;

typedef struct {
    IrOperand op;
    VarType pass_type; /* ABI 落位时使用的类型 */
    IrArgMode mode;
} IrCallArg;

typedef enum {
    /* 数据与赋值 */
    IR_MOVE,      /* dst = a */
    IR_LOAD,      /* dst = 变量 a 的值（a 为 LOCAL/GLOBAL） */
    IR_STORE,     /* 变量 dst = a */
    IR_LEA,       /* dst = &a（局部/全局符号地址） */
    IR_LOAD_IND,  /* dst = *a（按 type 载入） */
    IR_STORE_IND, /* *dst = a（按 type 存储） */
    IR_LOAD_ARR,  /* dst = c[ a ]（c 为数组操作数，type 为元素类型） */
    IR_STORE_ARR, /* c[ a ] = b */
    IR_ELEM_ADDR, /* dst = c + a * sizeof(type) */
    IR_ADD_IMM,   /* dst = a + imm */
    IR_PTR_ADD,   /* dst = a + b * imm（指针算术，imm 为元素大小） */
    IR_PTR_SUB,   /* dst = a - b * imm */
    IR_PTR_DIFF,  /* dst = (a - b) / imm */
    /* 运算 */
    IR_BINOP,  /* dst = a text b */
    IR_UNOP,   /* dst = text a */
    IR_CAST,   /* dst = 转换(a)，转换模式见 IRC_*；flags 记录方向 */
    IR_TOBOOL, /* dst = (a != 0 / 非 NaN) ? 1 : 0 */
    /* 内存块 */
    IR_STRUCT_COPY, /* *(b) <- *(a)，大小为 imm 字节 */
    IR_ZERO_MEM,    /* *(a) <- 0，大小为 imm 字节 */
    /* 调用与堆 */
    IR_CALL,      /* dst = sym_name(args...)，flags 可含 IRF_SRET；IRF_INDIRECT 时 a 为函数指针值 */
    IR_INTRINSIC, /* dst = 内建操作(intrinsic) */
    IR_ATOMIC_FETCH_ADD, /* dst = 旧值；*a += b（type 为元素类型） */
    IR_ATOMIC_EXCHANGE,  /* dst = 旧值；*a = b（原子交换） */
    IR_ATOMIC_CMPXCHG,   /* dst = (*a == b) ? (*a = c, 1) : 0；type 为元素类型 */
    IR_FENCE,            /* 全内存屏障（seq_cst） */
    IR_BOUNDS_CHECK,     /* 边界检查（ADR-0064 M4d-2）：unsigned(a) >= unsigned(b) 则 panic+trap */
    /* 控制流 */
    IR_LABEL, /* label */
    IR_JMP,   /* goto label */
    IR_JZ,    /* if (a == 0) goto label */
    IR_RET,   /* return a（flags 可含 IRF_SRET / IRF_RET_VAL） */
    IR_ASM,   /* 内联汇编文本（text）+ 起始行（line） */
    /* 声明 */
    IR_LOCAL_DECL, /* 声明局部变量 a；imm = 数组元素个数（0 表示标量） */
    IR_NOP
} IrOp;

/* IR_CAST 的转换模式 */
enum {
    IRC_CAST = 1,     /* 显式 cast() 语义 */
    IRC_ASSIGN = 2,   /* 赋值/初始化/返回的隐式转换 */
    IRC_TO_FLOAT = 3, /* 转换为浮点目标类型 */
    IRC_CALL_ARG = 4  /* 函数调用实参转换 */
};

/* 指令标志 */
enum {
    IRF_FLOAT = 1,    /* 浮点路径 */
    IRF_F64 = 2,      /* 双精度 */
    IRF_WIDE = 4,     /* 64 位整数路径 */
    IRF_UNSIGNED = 8, /* 无符号比较/除法/右移 */
    IRF_SRET = 16,    /* 结构体返回/调用使用隐藏 sret 指针 */
    IRF_RET_VAL = 32, /* return 带返回值 */
    IRF_VOLATILE =
        64, /* volatile 访问（ADR-0024）：IR_LOAD_IND/IR_STORE_IND 不可被优化遍消除或合并 */
    IRF_ATOMIC = 128,   /* 原子访问（ADR-0025）：IR_LOAD_IND/IR_STORE_IND 为 seq_cst 原子读写 */
    IRF_INDIRECT = 256, /* 间接调用（ADR-0026）：IR_CALL 的 a 为函数指针值，而非符号名 */
    IRF_WIDE128 = 512,  /* 128 位整数路径（TC-0164）：双 64 位值（low/high 两字） */
    IRF_NOALIAS = 1024  /* 独占无别名访问（ADR-0064 M4d-1）：源自 M3 XOR 校验的 mut ref(T) */
};

/* 原子内存序（ADR-0063 M4c-1，平台无关；0 默认 SeqCst 兼容零初始化 IrInstr） */
enum {
    IR_ORD_SEQ_CST = 0,
    IR_ORD_RELAXED = 1,
    IR_ORD_ACQUIRE = 2,
    IR_ORD_RELEASE = 3,
    IR_ORD_ACQ_REL = 4
};

/* 内建操作编号 */
enum {
    IRI_WRITE_CP = 0,
    IRI_READ_BYTE,
    IRI_STR_LEN,
    IRI_WRITE_BYTE,
    IRI_STR_SLICE,
    IRI_FILE_OPEN,
    IRI_FILE_CLOSE,
    IRI_FILE_READ,
    IRI_FILE_WRITE,
    /* ADR-0051：panic 内建（追加在末尾，既有编号不变）。两者均为平台无关的终止类内建，
     * 目标序列由后端发射（hosted：ExitProcess(101)；freestanding：ud2）。 */
    IRI_PANIC_DEFAULT, /* hosted 缺处理器：stderr 打印 `panic: <msg>` 后终止 */
    IRI_TRAP,          /* 终止兜底：panic 调用点之后与处理器 RET 点 */
    /* ADR-0055 S1：原始系统调用内建 __syscall6(nr, a1..a6): i64（追加在末尾，既有编号不变）。
     * 平台无关：只携带 7 个标量操作数；系统调用号与错误惯例由平台实现文件决定，
     * 目标序列由后端按目标发射（POSIX hosted 有效；Windows/freestanding/8086 在语义阶段拒绝）。 */
    IRI_SYSCALL6,
    /* ADR-0084 S2: compile-time-only bit-manipulation intrinsics (safe, integer -> u64). */
    IRI_POPCNT,
    IRI_TZCNT,
    IRI_LZCNT
};

typedef struct {
    IrOp op;
    IrOperand dst;
    IrOperand a;
    IrOperand b;
    IrOperand c;
    const char *text; /* 运算符 / 原始汇编 / 辅助名字 */
    VarType type;     /* 结果类型或操作值类型 */
    int flags;
    int atomic_order;      /* IR_ORD_*（ADR-0063 M4c-1，仅原子/屏障指令） */
    int atomic_fail_order; /* IR_ORD_*（仅 IR_ATOMIC_CMPXCHG 失败路径） */
    int label;             /* 跳转目标编号 */
    long long imm;         /* 偏移 / 尺寸 / scale / 元素个数 */
    int intrinsic;         /* IRI_* */
    int line;              /* 源行号（IR_ASM 用；0 = 未知） */

    /* IR_CALL 的被调函数符号信息（命名由后端完成） */
    const char *sym_name;
    const char *sym_export_name; /* #[export_name] 显式链接名（ADR-0053，NULL = 走默认 mangle） */
    int call_abi; /* extern "<abi>" 调用约定标签（ADR-0053 S2，仅 IR_CALL，0 = 默认） */
    int sym_overload_index;
    int sym_overloaded;
    int sym_is_user;
    int sym_plain_extern;

    IrCallArg *args;
    int arg_count;
} IrInstr;

typedef struct {
    char *name;
    VarType type;
    int is_array;
} IrParam;

typedef struct {
    char *name; /* 逻辑函数名 */
    int sym_overload_index;
    int sym_overloaded;
    int sym_is_user;
    int sym_plain_extern;
    int is_exported;
    int is_naked;
    int is_interrupt;
    int is_panic_handler;    /* #[panic_handler]（ADR-0051）：RET 点追加终止序列 */
    const char *export_name; /* #[export_name("SYM")]（ADR-0053，NULL = 默认） */
    const char *section;     /* #[section("NAME")]（ADR-0053，NULL = 默认节） */
    int call_abi;            /* extern "<abi>" 调用约定标签（ADR-0053 S2，0 = 默认） */

    VarType ret_type;
    int is_void;
    int sret; /* 结构体返回值：隐藏 sret 指针 */
    const char *sret_name;

    IrParam *params;
    int param_count;

    IrInstr *code;
    int code_count;
    int code_cap;

    int next_temp;
    int next_label;
    int cur_line;    /* 当前正在降级的源码行号（ir_emit 默认写入 IrInstr.line） */
    int stack_size;  /* 由目标后端分配栈帧后填写 */
    int from_input;  /* 调试用：定义来自输入文件（而非预置库） */
    int is_from_lib; /* 来自预置库或 search_path 导入的库模块（TC-0282 可达性裁剪） */
} IrFunc;

typedef enum { IRG_VAR = 0, IRG_ARRAY = 1 } IrGlobalKind;

/* 全局初始化数据的种类 */
enum {
    IR_INIT_NONE = 0,
    IR_INIT_INT,
    IR_INIT_FLOAT,
    IR_INIT_STRING,
    IR_INIT_ENUM,
    IR_INIT_ARRAY,
    IR_INIT_SYMS
};

typedef struct {
    const char *name;
    const char *export_name;
    int is_user;
    int overloaded;
    int overload_index;
    int is_plain_extern;
} IrSymInit;

typedef struct {
    const char *name; /* 逻辑名 */
    IrGlobalKind kind;
    VarType type; /* 变量类型或数组元素类型 */
    int array_size;
    int is_string; /* 全局 String（16 字节 ptr+len） */
    int init_kind;
    long long init_int;
    long long init_int_hi; /* 128 位全局初值的高 64 位（TC-0164 S3） */
    const char *init_float;
    int init_str;            /* IrProgram.strings 索引 */
    long long *init_arr;     /* IR_INIT_ARRAY 元素列表（CM-13 S3） */
    int init_arr_len;        /* IR_INIT_ARRAY 元素个数 */
    IrSymInit *init_syms;    /* IR_INIT_SYMS 符号指针列表（CM-15 S2 vtable） */
    int init_sym_count;      /* IR_INIT_SYMS 元素个数 */
    int is_rodata;           /* 1 = 只读数据节（.const / .rodata） */
    int from_input;          /* 调试用：声明来自输入文件（而非预置库） */
    int is_external;         /* 1 = 外部全局，不分配本单元存储 */
    int is_extern;           /* 1 = 外部数据符号引用（保留原始链接名、按需发射声明） */
    int is_readonly;         /* 1 = 只读外部数据符号（extern let immut） */
    int is_linker_symbol;    /* 1 = 链接脚本纯地址符号（#[linker_symbol]，只允许 address()） */
    const char *export_name; /* #[export_name("SYM")]（ADR-0053，NULL = 默认） */
    const char *section;     /* #[section("NAME")]（ADR-0053，NULL = 默认节） */
} IrGlobal;

typedef struct {
    char *label;
    char *value;
    int len; /* 字符串字节长度（含内嵌 '\0'） */
    int is_f64;
} IrLit;

typedef struct {
    IrFunc *funcs;
    int func_count;
    int func_cap;

    IrGlobal *globals;
    int global_count;
    int global_cap;

    IrLit *strings;
    int string_count;
    int string_cap;

    IrLit *floats;
    int float_count;
    int float_cap;

    char (*externs)[64];
    int extern_count;
    int extern_cap;

    /* 文件尾需要的运行时缓冲（目标后端据此发射 BSS 声明） */
    int need_src_buf;
    int need_out_buf;
    int need_src_name;
} IrProgram;

/* ---- 构造/释放 ---- */
IrOperand ir_none(void);
IrOperand ir_imm(long long value, VarType type);
IrOperand ir_imm128(unsigned long long lo, unsigned long long hi, VarType type);
IrOperand ir_null(void);
IrOperand ir_temp_op(const char *name, VarType type);
IrOperand ir_local_op(const char *name, VarType type, int is_array, int is_param, int is_string);
IrOperand ir_global_op(const char *name, VarType type, int is_array, int is_string);
IrOperand ir_func_op(const char *name, VarType type); /* 函数符号（IR_LEA 取地址） */

IrFunc *ir_new_func(IrProgram *p);
IrInstr *ir_emit(IrFunc *f, IrOp op);
IrOperand ir_new_temp(IrFunc *f, VarType type);
int ir_new_label(IrFunc *f);

int ir_add_string(IrProgram *p, const char *value);
int ir_add_string_len(IrProgram *p, const char *value, int len);
int ir_add_float(IrProgram *p, const char *value, int is_f64);

IrGlobal *ir_add_global(IrProgram *p, const char *name, IrGlobalKind kind);
void ir_add_extern(IrProgram *p, const char *name);
void ir_free_program(IrProgram *p);

/* 调试输出：把三地址码打印为文本（一行一条指令）。
 * input_only 为真时只输出 from_input 为真的函数/全局变量。 */
void ir_print_program(const IrProgram *p, int input_only);

#endif /* MATUM_IR_H */
