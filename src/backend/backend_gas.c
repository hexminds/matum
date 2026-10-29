#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "backend.h"
#include "x64_common.h"

/* ============================================================
 * x86-64 GAS 后端（Linux / MinGW）
 * 汇编器：GNU as（Intel 语法）；函数序言参数寄存器用 System V AMD64 ABI。
 *
 * 已知限制（与重构前一致，未改变行为）：
 * - call 落位仍按 Microsoft x64 约定（4 个 GP 寄存器 + 影子空间），
 *   因此 GAS 输出目前仅适用于同样按该约定代码生成的场景（如 MinGW）；
 *   完整 SysV 调用约定留待后续完善本后端时实现。
 * - 溢出到栈的参数在被调方序言中不读取（read_stack_params = 0）。
 * - I/O intrinsic 使用 POSIX write/read；__file_* 仍是 Win32 API，
 *   仅在提供这些符号的环境（MinGW）下可用。
 * ============================================================ */

/* ---- 命名 ---- */

static void gas_mangle_func(const char *name, int is_user_func, int overloaded,
                            int overload_index, int is_plain_extern,
                            char *out, size_t out_size) {
    (void)is_user_func;
    if (overloaded && !is_plain_extern)
        snprintf(out, out_size, "%s__ov%d", name, overload_index);
    else
        snprintf(out, out_size, "%s", name);
}

static void gas_mangle_global(const char *name, char *out, size_t out_size) {
    snprintf(out, out_size, "%s", name);
}

/* ---- 指令级发射 ---- */

static void gas_symbol_lea(CodeBuf *cb, const char *reg, const char *sym) {
    buf_appendf(cb, "    lea %s, [rip + %s]\n", reg, sym);
}

static void gas_load_global(CodeBuf *cb, const char *sym, VarType type) {
    if (is_64bit_type(type)) {
        buf_appendf(cb, "    mov rax, qword ptr [rip + %s]\n", sym);
    } else if (is_1byte_type(type) || is_2byte_type(type)) {
        char addr[160];
        snprintf(addr, sizeof(addr), "[rip + %s]", sym);
        emit_load_narrow_typed(cb, type, addr);
    } else {
        buf_appendf(cb, "    mov eax, dword ptr [rip + %s]\n", sym);
    }
}

static void gas_store_global(CodeBuf *cb, const char *sym, VarType type) {
    if (is_64bit_type(type))
        buf_appendf(cb, "    mov qword ptr [rip + %s], rax\n", sym);
    else if (is_1byte_type(type))
        buf_appendf(cb, "    mov byte ptr [rip + %s], al\n", sym);
    else if (is_2byte_type(type))
        buf_appendf(cb, "    mov word ptr [rip + %s], ax\n", sym);
    else
        buf_appendf(cb, "    mov dword ptr [rip + %s], eax\n", sym);
}

static void gas_load_global_string(CodeBuf *cb, const char *sym) {
    buf_appendf(cb, "    mov rax, qword ptr [rip + %s]\n", sym);
    buf_appendf(cb, "    mov rdx, qword ptr [rip + %s + 8]\n", sym);
}

static void gas_store_global_string(CodeBuf *cb, const char *sym) {
    buf_appendf(cb, "    mov qword ptr [rip + %s], rax\n", sym);
    buf_appendf(cb, "    mov qword ptr [rip + %s + 8], rdx\n", sym);
}

static void gas_load_global_string_ptr(CodeBuf *cb, const char *sym) {
    buf_appendf(cb, "    mov rdx, qword ptr [rip + %s]\n", sym);
}

static void gas_load_global_float(CodeBuf *cb, const char *sym, int is_f64) {
    if (is_f64)
        buf_appendf(cb, "    movsd xmm0, qword ptr [rip + %s]\n", sym);
    else
        buf_appendf(cb, "    movss xmm0, dword ptr [rip + %s]\n", sym);
}

static void gas_store_global_float(CodeBuf *cb, const char *sym, int is_f64) {
    if (is_f64)
        buf_appendf(cb, "    movsd qword ptr [rip + %s], xmm0\n", sym);
    else
        buf_appendf(cb, "    movss dword ptr [rip + %s], xmm0\n", sym);
}

static void gas_load_float_literal(CodeBuf *cb, const char *label, int is_f64) {
    if (is_f64)
        buf_appendf(cb, "    movsd xmm0, qword ptr [rip + %s]\n", label);
    else
        buf_appendf(cb, "    movss xmm0, dword ptr [rip + %s]\n", label);
}

/* ---- OS I/O 原语：POSIX write/read ---- */

static void gas_os_write(CodeBuf *cb, int len_in_place) {
    buf_append(cb, "    mov edi, 1\n");
    buf_append(cb, "    mov rsi, rsp\n");
    if (!len_in_place)
        buf_append(cb, "    mov edx, 1\n");
    buf_append(cb, "    call write\n");
}

static void gas_os_read(CodeBuf *cb) {
    buf_append(cb, "    mov edi, 0\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    mov edx, 1\n");
    buf_append(cb, "    call read\n");
}

/* ---- 程序结构 ---- */

static void gas_file_header(CodeBuf *cb) {
    buf_append(cb, "    .intel_syntax noprefix\n");
}

static void gas_code_header(CodeBuf *cb, char (*externs)[64], int count,
                            BackendNameFilter need_extern_decl) {
    (void)externs; (void)count; (void)need_extern_decl;
    buf_append(cb, "    .text\n");
    buf_append(cb, "    .globl main\n");
    buf_append(cb, "\n");
}

static void gas_func_label(CodeBuf *cb, const char *fname) {
    buf_appendf(cb, "%s:\n", fname);
}

static void gas_func_end(CodeBuf *cb, const char *fname) {
    (void)fname;
    buf_append(cb, "\n");
}

static void gas_file_trailer(CodeBuf *cb, int need_src_buf, int need_out_buf,
                             int need_src_name) {
    (void)cb; (void)need_src_buf; (void)need_out_buf; (void)need_src_name;
}

/* ---- 数据段发射 ---- */

static void gas_rodata_section(CodeBuf *cb) {
    buf_append(cb, "\n    .section .rodata\n");
}

static void gas_bss_section(CodeBuf *cb) {
    buf_append(cb, "\n    .bss\n");
}

static void gas_db(CodeBuf *cb, unsigned int byte) {
    buf_appendf(cb, "    .byte %u\n", byte);
}

static void gas_float_const(CodeBuf *cb, const char *value, int is_f64) {
    if (is_f64) {
        double d = atof(value);
        unsigned long long bits;
        memcpy(&bits, &d, 8);
        buf_appendf(cb, "    .quad 0x%016llX\n", bits);
    } else {
        float f = (float)atof(value);
        unsigned int bits;
        memcpy(&bits, &f, 4);
        buf_appendf(cb, "    .long 0x%08X\n", bits);
    }
}

static void gas_public(CodeBuf *cb, const char *sym) {
    buf_appendf(cb, "    .globl %s\n", sym);
}

static void gas_data_sym_qword(CodeBuf *cb, const char *label) {
    buf_appendf(cb, "    .quad %s\n", label);
}

static void gas_data_int(CodeBuf *cb, int size, long long value) {
    if (size == 8)      buf_appendf(cb, "    .quad %lld\n", value);
    else if (size == 2) buf_appendf(cb, "    .short %d\n", (int)value);
    else if (size == 1) buf_appendf(cb, "    .byte %d\n", (int)value);
    else                buf_appendf(cb, "    .long %d\n", (int)value);
}

static void gas_bss_var(CodeBuf *cb, const char *sym, int size,
                        int is_string, int is_struct) {
    (void)sym; (void)is_struct;
    if (is_string)
        buf_append(cb, "    .zero 16\n");
    else
        buf_appendf(cb, "    .zero %d\n", size);
}

static void gas_bss_array(CodeBuf *cb, const char *sym, int elem_size,
                          int count) {
    (void)sym;
    buf_appendf(cb, "    .zero %d\n", elem_size * count);
}

/* ---- ABI 表 ---- */

static const char *gas_param_regs32[] = {"edi", "esi", "edx", "ecx", "r8d", "r9d"};
static const char *gas_param_regs64[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};

/* 调用点落位表：与 MASM 相同（Microsoft x64），见文件头「已知限制」 */
static const char *gas_call_gp[] = {"rcx", "rdx", "r8", "r9"};
static const char *gas_call_xmm[] = {"xmm0", "xmm1", "xmm2", "xmm3"};

const Backend backend_gas = {
    "x86_64-linux-gas",

    gas_param_regs32,
    gas_param_regs64,
    6,      /* max_param_slots */
    48,     /* stack_param_base（未使用：read_stack_params = 0） */
    0,      /* read_stack_params */

    gas_call_gp,
    gas_call_xmm,
    4,      /* call_max_gp */
    4,      /* call_max_xmm */
    32,     /* call_shadow_space */
    32,     /* call_spill_base */

    0,      /* io_buf_offset */
    16,     /* io_frame_size */
    "edx",  /* io_len_reg32 */

    NULL,   /* builtin_externs */
    0,

    gas_mangle_func,
    gas_mangle_global,

    gas_symbol_lea,
    gas_load_global,
    gas_store_global,
    gas_load_global_string,
    gas_store_global_string,
    gas_load_global_string_ptr,
    gas_load_global_float,
    gas_store_global_float,
    gas_load_float_literal,

    gas_os_write,
    gas_os_read,

    gas_file_header,
    gas_code_header,
    gas_func_label,
    gas_func_end,
    gas_file_trailer,

    gas_rodata_section,
    gas_bss_section,
    gas_db,
    gas_float_const,
    gas_public,
    gas_data_sym_qword,
    gas_data_int,
    gas_bss_var,
    gas_bss_array,
};
