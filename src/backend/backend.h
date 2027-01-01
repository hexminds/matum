/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef BACKEND_H
#define BACKEND_H

#include "../ast.h"
#include "../codebuf.h"
#include <stddef.h>

/*
 * 目标后端抽象：把「汇编方言 + 调用约定 + 平台内建」从 codegen.c 分离。
 *
 * codegen.c 只负责 AST 遍历、类型推断与指令选择，所有与目标相关的
 * 文本发射与 ABI 数据都经由 Backend 结构的字段和钩子完成。
 * 新增目标（如 32 位 x86、macOS GAS）只需添加一个新的后端文件，
 * 并在 backend_select() 中登记。
 */

/* 输出汇编方言：
 *   CODEGEN_GAS    - Linux / MinGW，GAS Intel 语法
 *   CODEGEN_MASM   - Windows / Visual Studio ml64，MASM 语法
 *   CODEGEN_DARWIN - macOS x86_64 hosted（ADR-0054），Tatum 语法 + SysV ABI +
 *                    Darwin 系统调用（0x2000000 + 类号，进位置位表示错误）
 *   CODEGEN_NASM16 - 16 位 8086 实模式 ROM（ADR-0014），NASM `-f bin` 语法：
 *                    无 `ptr` 关键字、无 `rip` 相对寻址
 */
typedef enum { CODEGEN_GAS, CODEGEN_MASM, CODEGEN_DARWIN, CODEGEN_NASM16 } CodegenTarget;

/* codegen 侧过滤器：判断 extern 名是否需要显式声明 */
typedef int (*BackendNameFilter)(const char *name);

/* 自定义节用途类别（ADR-0053 决策 4，平台无关枚举） */
enum {
    BACKEND_SEC_CODE = 0,
    BACKEND_SEC_DATA = 1,
    BACKEND_SEC_BSS = 2,
};

/* 调用约定维度（ADR-0053 决策 8）：与输出方言正交，x64_ir 依函数/调用点标签选表。
 * 方言（GAS/MASM/tatum）只决定语法与宿主钩子，不再携带约定字段。 */
typedef struct {
    int is_sysv; /* 1 = System V AMD64，0 = Microsoft x64 */

    /* ---- 被调函数序言中参数落入栈槽 ---- */
    const char **param_regs32; /* 整数参数寄存器（32 位名） */
    const char **param_regs64; /* 整数参数寄存器（64 位名） */
    int max_param_slots;       /* GP 寄存器参数槽数 */
    int stack_param_base;      /* 调用者栈上溢出参数：[rbp + base + n*8] */
    int read_stack_params;     /* 1 = 溢出参数可从调用者栈帧读取 */

    /* ---- call 前的参数落位 ---- */
    const char **call_gp_regs;
    const char **call_xmm_regs;
    int call_max_gp;
    int call_max_xmm;
    int call_shadow_space; /* 被调方影子空间（未使用也要预留） */
    int call_spill_base;   /* 溢出槽相对 rsp 的起始偏移 */

    /* ---- SSA 线性扫描物理寄存器分配池（NP-11 S3b / TC-0246） ---- */
    const char **alloc_gp_callee;
    int alloc_gp_callee_count;
    const char **alloc_gp_caller;
    int alloc_gp_caller_count;
    const char **alloc_xmm_callee;
    int alloc_xmm_callee_count;
    const char **alloc_xmm_caller;
    int alloc_xmm_caller_count;
} BackendAbi;

typedef struct Backend {
    const char *name;              /* 目标标识，用于诊断 */
    const BackendAbi *default_abi; /* 目标默认调用约定 */

    /* ---- I/O intrinsic 的栈帧布局 ---- */
    int io_buf_offset;        /* 临时缓冲区相对 rsp 的偏移 */
    int io_frame_size;        /* intrinsic 调用的栈帧大小 */
    const char *io_len_reg32; /* write 第 3 参数（长度）寄存器 */

    /* ---- 每个程序都隐式声明的 extern 符号 ---- */
    const char **builtin_externs;
    int builtin_extern_count;

    /* ---- 符号命名 ---- */
    void (*mangle_func)(const char *name, int is_user_func, int overloaded, int overload_index,
                        int is_plain_extern, char *out, size_t out_size);
    void (*mangle_global)(const char *name, char *out, size_t out_size);

    /* ---- 指令级发射：全局符号寻址 ---- */
    void (*emit_symbol_lea)(CodeBuf *cb, const char *reg, const char *sym);
    void (*emit_load_global)(CodeBuf *cb, const char *sym, VarType type);
    void (*emit_store_global)(CodeBuf *cb, const char *sym, VarType type);
    void (*emit_load_global_string)(CodeBuf *cb, const char *sym);
    void (*emit_store_global_string)(CodeBuf *cb, const char *sym);
    /* 全局 String 的 ptr 字段载入 rdx（数组基址路径专用） */
    void (*emit_load_global_string_ptr)(CodeBuf *cb, const char *sym);
    void (*emit_load_global_float)(CodeBuf *cb, const char *sym, int is_f64);
    void (*emit_store_global_float)(CodeBuf *cb, const char *sym, int is_f64);
    void (*emit_load_float_literal)(CodeBuf *cb, const char *label, int is_f64);

    /* ---- OS I/O 原语（缓冲区/帧布局由上文字段描述） ---- */
    /* write(1, buf, len)；len_in_place=1 表示长度已装入 len 寄存器 */
    void (*emit_os_write)(CodeBuf *cb, int len_in_place);
    /* read(0, buf, 1)，返回值在 eax */
    void (*emit_os_read)(CodeBuf *cb);

    /* ---- 程序结构 ---- */
    void (*emit_file_header)(CodeBuf *cb);
    void (*emit_code_header)(CodeBuf *cb, char (*externs)[64], int count,
                             BackendNameFilter need_extern_decl);
    void (*emit_func_label)(CodeBuf *cb, const char *fname);
    void (*emit_func_end)(CodeBuf *cb, const char *fname);
    /* 文件尾：内建 BSS 缓冲、平台运行时例程、模块结束标记 */
    void (*emit_file_trailer)(CodeBuf *cb, int need_src_buf, int need_out_buf, int need_src_name);

    /* ---- 数据段发射 ---- */
    void (*emit_rodata_section)(CodeBuf *cb);
    void (*emit_data_section)(CodeBuf *cb);
    void (*emit_bss_section)(CodeBuf *cb);
    void (*emit_db)(CodeBuf *cb, unsigned int byte);
    void (*emit_float_const)(CodeBuf *cb, const char *value, int is_f64);
    void (*emit_public)(CodeBuf *cb, const char *sym);
    void (*emit_data_sym_qword)(CodeBuf *cb, const char *label);
    void (*emit_data_int)(CodeBuf *cb, int size, long long value);
    void (*emit_bss_var)(CodeBuf *cb, const char *sym, int size, int is_string, int is_struct);
    void (*emit_bss_array)(CodeBuf *cb, const char *sym, int elem_size, int count);

    /* ---- 独立库模块（非入口 .obj）可选钩子 ---- */
    void (*emit_library_code_header)(CodeBuf *cb, char (*externs)[64], int count,
                                     BackendNameFilter need_extern_decl);
    void (*emit_library_trailer)(CodeBuf *cb);
    void (*emit_extern_data)(CodeBuf *cb, const char *sym, int size);

    /* 数据段符号标签前的对齐伪指令（ADR-0049，align 为 2 的幂字节数） */
    void (*emit_data_align)(CodeBuf *cb, int align);

    /* 默认代码节与自定义命名节发射（ADR-0053 决策 4） */
    void (*emit_code_section)(CodeBuf *cb);
    void (*emit_named_section)(CodeBuf *cb, const char *name, int kind);
} Backend;

/* 按方言选择目标后端；未知值回退到 GAS */
const Backend *backend_select(CodegenTarget target);
const Backend *backend_select_win64_tatum(void);

/* 调用约定描述表（ADR-0053 S2）：与方言正交，由 x64_ir 按函数/调用点标签选择。 */
extern const BackendAbi backend_abi_win64;
extern const BackendAbi backend_abi_sysv;

#endif /* BACKEND_H */
