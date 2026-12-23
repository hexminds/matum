#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "backend.h"
#include "x64_common.h"

/* ============================================================
 * x86-64 Linux ELF64 后端（tatum --syntax=nasm -f elf64 + tatum-link）
 * 调用约定：完整 System V AMD64 ABI（rdi/rsi/rdx/rcx/r8/r9，xmm0-7，0 影子空间）。
 * OS I/O 原语：纯 Linux x86-64 syscall（零 libc 静态链接）。
 * ============================================================ */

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
    buf_appendf(cb, "    lea %s, [rel %s]\n", reg, sym);
}

static void gas_load_global(CodeBuf *cb, const char *sym, VarType type) {
    if (is_64bit_type(type)) {
        buf_appendf(cb, "    mov rax, qword [rel %s]\n", sym);
    } else if (is_1byte_type(type) || is_2byte_type(type)) {
        char addr[160];
        snprintf(addr, sizeof(addr), "[rel %s]", sym);
        emit_load_narrow_typed(cb, type, addr);
    } else {
        buf_appendf(cb, "    mov eax, dword [rel %s]\n", sym);
    }
}

static void gas_store_global(CodeBuf *cb, const char *sym, VarType type) {
    if (is_64bit_type(type))
        buf_appendf(cb, "    mov qword [rel %s], rax\n", sym);
    else if (is_1byte_type(type))
        buf_appendf(cb, "    mov byte [rel %s], al\n", sym);
    else if (is_2byte_type(type))
        buf_appendf(cb, "    mov word [rel %s], ax\n", sym);
    else
        buf_appendf(cb, "    mov dword [rel %s], eax\n", sym);
}

static void gas_load_global_string(CodeBuf *cb, const char *sym) {
    buf_appendf(cb, "    mov rax, qword [rel %s]\n", sym);
    buf_appendf(cb, "    mov rdx, qword [rel %s + 8]\n", sym);
}

static void gas_store_global_string(CodeBuf *cb, const char *sym) {
    buf_appendf(cb, "    mov qword [rel %s], rax\n", sym);
    buf_appendf(cb, "    mov qword [rel %s + 8], rdx\n", sym);
}

static void gas_load_global_string_ptr(CodeBuf *cb, const char *sym) {
    buf_appendf(cb, "    mov rdx, qword [rel %s]\n", sym);
}

static void gas_load_global_float(CodeBuf *cb, const char *sym, int is_f64) {
    if (is_f64)
        buf_appendf(cb, "    movsd xmm0, qword [rel %s]\n", sym);
    else
        buf_appendf(cb, "    movss xmm0, dword [rel %s]\n", sym);
}

static void gas_store_global_float(CodeBuf *cb, const char *sym, int is_f64) {
    if (is_f64)
        buf_appendf(cb, "    movsd qword [rel %s], xmm0\n", sym);
    else
        buf_appendf(cb, "    movss dword [rel %s], xmm0\n", sym);
}

static void gas_load_float_literal(CodeBuf *cb, const char *label, int is_f64) {
    if (is_f64)
        buf_appendf(cb, "    movsd xmm0, qword [rel %s]\n", label);
    else
        buf_appendf(cb, "    movss xmm0, dword [rel %s]\n", label);
}

/* ---- OS I/O 原语：Linux x86-64 syscall (sys_write=1, sys_read=0) ---- */

static void gas_os_write(CodeBuf *cb, int len_in_place) {
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    mov edi, 1\n");
    buf_append(cb, "    mov rsi, rsp\n");
    if (!len_in_place)
        buf_append(cb, "    mov edx, 1\n");
    buf_append(cb, "    syscall\n");
}

static void gas_os_read(CodeBuf *cb) {
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    xor edi, edi\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    mov edx, 1\n");
    buf_append(cb, "    syscall\n");
}

/* ---- 程序结构（NASM 语法，tatum --syntax=nasm -f elf64） ---- */

static void gas_file_header(CodeBuf *cb) {
    buf_append(cb, "bits 64\n");
    buf_append(cb, "default rel\n");
}

static void gas_code_header(CodeBuf *cb, char (*externs)[64], int count,
                            BackendNameFilter need_extern_decl) {
    (void)externs; (void)count; (void)need_extern_decl;
    buf_append(cb, "section .text\n");
    buf_append(cb, "global _start\n");
    buf_append(cb, "global main\n\n");
    buf_append(cb, "_start:\n");
    buf_append(cb, "    mov rax, [rsp]\n");
    buf_append(cb, "    mov [rel __matum_argc], rax\n");
    buf_append(cb, "    lea rax, [rsp + 8]\n");
    buf_append(cb, "    mov [rel __matum_argv], rax\n");
    buf_append(cb, "    xor rbp, rbp\n");
    buf_append(cb, "    call main\n");
    buf_append(cb, "    mov edi, eax\n");
    buf_append(cb, "    mov eax, 60\n");
    buf_append(cb, "    syscall\n\n");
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
    (void)need_src_buf; (void)need_out_buf; (void)need_src_name;
    buf_append(cb, "\nsection .text\n");
    buf_append(cb, "memcpy:\n");
    buf_append(cb, "    mov rax, rdi\n");
    buf_append(cb, "    mov rcx, rdx\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "memset:\n");
    buf_append(cb, "    mov r10, rdi\n");
    buf_append(cb, "    mov eax, esi\n");
    buf_append(cb, "    mov rcx, rdx\n");
    buf_append(cb, "    rep stosb\n");
    buf_append(cb, "    mov rax, r10\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "memmove:\n");
    buf_append(cb, "    mov rax, rdi\n");
    buf_append(cb, "    mov rcx, rdx\n");
    buf_append(cb, "    cmp rdi, rsi\n");
    buf_append(cb, "    jbe .mm_fwd\n");
    buf_append(cb, "    lea rdi, [rdi + rcx - 1]\n");
    buf_append(cb, "    lea rsi, [rsi + rcx - 1]\n");
    buf_append(cb, "    std\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    cld\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".mm_fwd:\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "memcmp:\n");
    buf_append(cb, "    mov rcx, rdx\n");
    buf_append(cb, "    test rcx, rcx\n");
    buf_append(cb, "    jz .mc_eq\n");
    buf_append(cb, "    repe cmpsb\n");
    buf_append(cb, "    movzx eax, byte [rdi - 1]\n");
    buf_append(cb, "    movzx edx, byte [rsi - 1]\n");
    buf_append(cb, "    sub eax, edx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".mc_eq:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    /* Bump allocator via Linux sys_brk(12) for zero-libc malloc/calloc/realloc/free */
    buf_append(cb, "malloc:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    mov rbx, rdi\n");
    buf_append(cb, "    add rbx, 15\n");
    buf_append(cb, "    and rbx, -16\n");
    buf_append(cb, "    mov rax, [rel __matum_brk_cur]\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jnz .ma_have\n");
    buf_append(cb, "    mov eax, 12\n");
    buf_append(cb, "    xor edi, edi\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    mov [rel __matum_brk_cur], rax\n");
    buf_append(cb, ".ma_have:\n");
    buf_append(cb, "    mov r8, rax\n");
    buf_append(cb, "    lea rdi, [rax + rbx]\n");
    buf_append(cb, "    mov eax, 12\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    cmp rax, rdi\n");
    buf_append(cb, "    jb .ma_fail\n");
    buf_append(cb, "    mov [rel __matum_brk_cur], rax\n");
    buf_append(cb, "    mov rax, r8\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".ma_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "calloc:\n");
    buf_append(cb, "    imul rdi, rsi\n");
    buf_append(cb, "    jmp malloc\n");
    buf_append(cb, "realloc:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    mov r12, rdi\n");
    buf_append(cb, "    mov rbx, rsi\n");
    buf_append(cb, "    mov rdi, rsi\n");
    buf_append(cb, "    call malloc\n");
    buf_append(cb, "    test r12, r12\n");
    buf_append(cb, "    jz .ra_done\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .ra_done\n");
    buf_append(cb, "    mov rdi, rax\n");
    buf_append(cb, "    mov rsi, r12\n");
    buf_append(cb, "    mov rcx, rbx\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, ".ra_done:\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "free:\n");
    buf_append(cb, "    ret\n");
    if (cb->buf && strstr(cb->buf, "call read_file_arg") != NULL) {
        buf_append(cb, "read_file_arg:\n");
        buf_append(cb, "    push rbp\n");
        buf_append(cb, "    mov rbp, rsp\n");
        buf_append(cb, "    push rbx\n");
        buf_append(cb, "    push r12\n");
        buf_append(cb, "    push r13\n");
        buf_append(cb, "    sub rsp, 24\n");
        buf_append(cb, "    mov rax, [rel __matum_argc]\n");
        buf_append(cb, "    cmp rax, 2\n");
        buf_append(cb, "    jl .rfa_none\n");
        buf_append(cb, "    mov rbx, [rel __matum_argv]\n");
        buf_append(cb, "    mov rbx, [rbx + 8]\n");
        buf_append(cb, "    test rbx, rbx\n");
        buf_append(cb, "    jz .rfa_none\n");
        /* Copy argv[1] bytes into src_name (32-bit char elements) */
        buf_append(cb, "    mov r11, rbx\n");
        buf_append(cb, "    lea r10, [rel src_name]\n");
        buf_append(cb, ".rfa_cp:\n");
        buf_append(cb, "    movzx eax, byte [r11]\n");
        buf_append(cb, "    mov byte [r10], al\n");
        buf_append(cb, "    inc r11\n");
        buf_append(cb, "    inc r10\n");
        buf_append(cb, "    test eax, eax\n");
        buf_append(cb, "    jnz .rfa_cp\n");
        /* sys_open(argv[1], O_RDONLY=0, 0) */
        buf_append(cb, "    mov rdi, rbx\n");
        buf_append(cb, "    xor esi, esi\n");
        buf_append(cb, "    xor edx, edx\n");
        buf_append(cb, "    mov eax, 2\n");
        buf_append(cb, "    syscall\n");
        buf_append(cb, "    test rax, rax\n");
        buf_append(cb, "    js .rfa_none\n");
        buf_append(cb, "    mov r12, rax\n");
        buf_append(cb, "    xor r13d, r13d\n");
        buf_append(cb, ".rfa_loop:\n");
        buf_append(cb, "    mov rdi, r12\n");
        buf_append(cb, "    lea rsi, [rsp]\n");
        buf_append(cb, "    mov edx, 1\n");
        buf_append(cb, "    xor eax, eax\n");
        buf_append(cb, "    syscall\n");
        buf_append(cb, "    cmp rax, 1\n");
        buf_append(cb, "    jne .rfa_done\n");
        buf_append(cb, "    movzx eax, byte [rsp]\n");
        buf_append(cb, "    lea rdx, [rel src_buf]\n");
        buf_append(cb, "    mov byte [rdx + r13], al\n");
        buf_append(cb, "    inc r13d\n");
        buf_append(cb, "    cmp r13d, 131072\n");
        buf_append(cb, "    jl .rfa_loop\n");
        buf_append(cb, ".rfa_done:\n");
        buf_append(cb, "    mov dword [rel src_len], r13d\n");
        buf_append(cb, "    mov rdi, r12\n");
        buf_append(cb, "    mov eax, 3\n");
        buf_append(cb, "    syscall\n");
        buf_append(cb, "    mov eax, r13d\n");
        buf_append(cb, "    jmp .rfa_ret\n");
        buf_append(cb, ".rfa_none:\n");
        buf_append(cb, "    mov eax, -1\n");
        buf_append(cb, ".rfa_ret:\n");
        buf_append(cb, "    add rsp, 24\n");
        buf_append(cb, "    pop r13\n");
        buf_append(cb, "    pop r12\n");
        buf_append(cb, "    pop rbx\n");
        buf_append(cb, "    pop rbp\n");
        buf_append(cb, "    ret\n");
    }
    buf_append(cb, "section .bss\n");
    buf_append(cb, "__matum_brk_cur: resq 1\n");
    buf_append(cb, "__matum_argc: resq 1\n");
    buf_append(cb, "__matum_argv: resq 1\n");
}

/* ---- 数据段发射 ---- */

static void gas_rodata_section(CodeBuf *cb) {
    buf_append(cb, "\nsection .data\n");
}

static void gas_bss_section(CodeBuf *cb) {
    buf_append(cb, "\nsection .bss\n");
}

static void gas_db(CodeBuf *cb, unsigned int byte) {
    buf_appendf(cb, "    db %u\n", byte);
}

static void gas_float_const(CodeBuf *cb, const char *value, int is_f64) {
    if (is_f64) {
        double d = atof(value);
        unsigned long long bits;
        memcpy(&bits, &d, 8);
        buf_appendf(cb, "    dq 0x%016llX\n", bits);
    } else {
        float f = (float)atof(value);
        unsigned int bits;
        memcpy(&bits, &f, 4);
        buf_appendf(cb, "    dd 0x%08X\n", bits);
    }
}

static void gas_public(CodeBuf *cb, const char *sym) {
    buf_appendf(cb, "global %s\n", sym);
}

static void gas_data_sym_qword(CodeBuf *cb, const char *label) {
    buf_appendf(cb, "    dq %s\n", label);
}

static void gas_data_int(CodeBuf *cb, int size, long long value) {
    if (size == 8)      buf_appendf(cb, "    dq %lld\n", value);
    else if (size == 2) buf_appendf(cb, "    dw %d\n", (int)value);
    else if (size == 1) buf_appendf(cb, "    db %d\n", (int)value);
    else                buf_appendf(cb, "    dd %d\n", (int)value);
}

static void gas_bss_var(CodeBuf *cb, const char *sym, int size,
                        int is_string, int is_struct) {
    (void)sym; (void)is_struct;
    if (is_string)
        buf_append(cb, "    resb 16\n");
    else
        buf_appendf(cb, "    resb %d\n", size);
}

static void gas_bss_array(CodeBuf *cb, const char *sym, int elem_size,
                          int count) {
    (void)sym;
    buf_appendf(cb, "    resb %d\n", elem_size * count);
}

/* ---- ABI 表：System V AMD64 ABI ---- */

static const char *gas_param_regs32[] = {"edi", "esi", "edx", "ecx", "r8d", "r9d"};
static const char *gas_param_regs64[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};

static const char *gas_call_gp[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
static const char *gas_call_xmm[] = {"xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7"};

const Backend backend_gas = {
    "x86_64-linux-gas",

    gas_param_regs32,
    gas_param_regs64,
    6,      /* max_param_slots */
    16,     /* stack_param_base: [rbp + 16 + n*8] */
    1,      /* read_stack_params */

    gas_call_gp,
    gas_call_xmm,
    6,      /* call_max_gp */
    8,      /* call_max_xmm */
    0,      /* call_shadow_space */
    0,      /* call_spill_base */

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
