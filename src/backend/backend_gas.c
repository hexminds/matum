#include "backend.h"
#include "x64_common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================
 * x86-64 Linux ELF64 后端（tatum --syntax=nasm -f elf64 + tatum-link）
 * 调用约定：完整 System V AMD64 ABI（rdi/rsi/rdx/rcx/r8/r9，xmm0-7，0 影子空间）。
 * OS I/O 与多模块运行时：纯 Linux x86-64 syscall（零 libc 静态链接）。
 * ============================================================ */

static void gas_mangle_func(const char *name, int is_user_func, int overloaded, int overload_index,
                            int is_plain_extern, char *out, size_t out_size) {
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
    if (is_128bit_type(type)) {
        buf_appendf(cb, "    mov rax, qword [rel %s]\n", sym);
        buf_appendf(cb, "    mov rdx, qword [rel %s + 8]\n", sym);
    } else if (is_64bit_type(type)) {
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
    if (is_128bit_type(type)) {
        buf_appendf(cb, "    mov qword [rel %s], rax\n", sym);
        buf_appendf(cb, "    mov qword [rel %s + 8], rdx\n", sym);
    } else if (is_64bit_type(type))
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

static int is_gas_local_runtime(const char *name) {
    return strcmp(name, "malloc") == 0 || strcmp(name, "calloc") == 0 ||
           strcmp(name, "realloc") == 0 || strcmp(name, "free") == 0 ||
           strcmp(name, "memcpy") == 0 || strcmp(name, "memmove") == 0 ||
           strcmp(name, "memset") == 0 || strcmp(name, "memcmp") == 0 ||
           strcmp(name, "read_file_arg") == 0 || strcmp(name, "GetCommandLineA") == 0 ||
           strcmp(name, "GetStdHandle") == 0 || strcmp(name, "CreateFileA") == 0 ||
           strcmp(name, "ReadFile") == 0 || strcmp(name, "WriteFile") == 0 ||
           strcmp(name, "CloseHandle") == 0 || strcmp(name, "GetEnvironmentVariableA") == 0 ||
           strcmp(name, "CreateProcessA") == 0 || strcmp(name, "WaitForSingleObject") == 0 ||
           strcmp(name, "GetExitCodeProcess") == 0 || strcmp(name, "GetFileAttributesA") == 0 ||
           strcmp(name, "DeleteFileA") == 0 || strcmp(name, "CreateDirectoryA") == 0 ||
           strcmp(name, "RemoveDirectoryA") == 0 || strcmp(name, "MoveFileA") == 0 ||
           strcmp(name, "CopyFileA") == 0 || strcmp(name, "GetCurrentProcessId") == 0 ||
           strcmp(name, "Sleep") == 0 || strcmp(name, "GetLastError") == 0 ||
           strcmp(name, "FindFirstFileA") == 0 || strcmp(name, "FindNextFileA") == 0 ||
           strcmp(name, "FindClose") == 0 || strcmp(name, "CreatePipe") == 0 ||
           strcmp(name, "SetHandleInformation") == 0 || strcmp(name, "TerminateProcess") == 0;
}

static void gas_emit_externs(CodeBuf *cb, char (*externs)[64], int count,
                             BackendNameFilter need_extern_decl, int is_library) {
    for (int i = 0; i < count; i++) {
        if ((is_library || !is_gas_local_runtime(externs[i])) && need_extern_decl(externs[i])) {
            buf_appendf(cb, "extern %s\n", externs[i]);
        }
    }
}

static void gas_file_header(CodeBuf *cb) {
    buf_append(cb, "#macro matum_public(symbol: ident) { global symbol }\n");
    buf_append(cb, "bits 64\n");
}

static void gas_library_code_header(CodeBuf *cb, char (*externs)[64], int count,
                                    BackendNameFilter need_extern_decl) {
    gas_emit_externs(cb, externs, count, need_extern_decl, 1);
    buf_append(cb, "section .text\n\n");
}

static void gas_library_trailer(CodeBuf *cb) { buf_append(cb, "\n"); }

static void gas_extern_data(CodeBuf *cb, const char *sym, int size) {
    (void)size;
    buf_appendf(cb, "extern %s\n", sym);
}

static void gas_code_header(CodeBuf *cb, char (*externs)[64], int count,
                            BackendNameFilter need_extern_decl) {
    gas_emit_externs(cb, externs, count, need_extern_decl, 0);
    buf_append(cb, "section .text\n");
    buf_append(cb, "global _start\n");
    buf_append(cb, "global main\n\n");
    buf_append(cb, "_start:\n");
    buf_append(cb, "    mov rcx, [rsp]\n");
    buf_append(cb, "    mov [rel __matum_argc], rcx\n");
    buf_append(cb, "    lea rax, [rsp + 8]\n");
    buf_append(cb, "    mov [rel __matum_argv], rax\n");
    buf_append(cb, "    lea rdx, [rax + rcx*8 + 8]\n");
    buf_append(cb, "    mov [rel __matum_envp], rdx\n");
    buf_append(cb, "    xor rbp, rbp\n");
    buf_append(cb, "    call main\n");
    buf_append(cb, "    mov edi, eax\n");
    buf_append(cb, "    mov eax, 60\n");
    buf_append(cb, "    syscall\n\n");
}

static void gas_func_label(CodeBuf *cb, const char *fname) { buf_appendf(cb, "%s:\n", fname); }

static void gas_func_end(CodeBuf *cb, const char *fname) {
    (void)fname;
    buf_append(cb, "\n");
}

static void gas_file_trailer(CodeBuf *cb, int need_src_buf, int need_out_buf, int need_src_name) {
    (void)need_src_buf;
    (void)need_out_buf;
    (void)need_src_name;
    buf_append(cb, "\nsection .text\n");
    buf_append(cb, "global memcpy\n");
    buf_append(cb, "global memset\n");
    buf_append(cb, "global memmove\n");
    buf_append(cb, "global memcmp\n");
    buf_append(cb, "global malloc\n");
    buf_append(cb, "global calloc\n");
    buf_append(cb, "global realloc\n");
    buf_append(cb, "global free\n");
    buf_append(cb, "global GetCommandLineA\n");
    buf_append(cb, "global GetStdHandle\n");
    buf_append(cb, "global CreateFileA\n");
    buf_append(cb, "global ReadFile\n");
    buf_append(cb, "global WriteFile\n");
    buf_append(cb, "global CloseHandle\n");
    buf_append(cb, "global GetEnvironmentVariableA\n");
    buf_append(cb, "global CreateProcessA\n");
    buf_append(cb, "global WaitForSingleObject\n");
    buf_append(cb, "global GetExitCodeProcess\n");
    buf_append(cb, "global GetFileAttributesA\n");
    buf_append(cb, "global DeleteFileA\n");
    buf_append(cb, "global CreateDirectoryA\n");
    buf_append(cb, "global RemoveDirectoryA\n");
    buf_append(cb, "global MoveFileA\n");
    buf_append(cb, "global CopyFileA\n");
    buf_append(cb, "global GetCurrentProcessId\n");
    buf_append(cb, "global Sleep\n");
    buf_append(cb, "global GetLastError\n");
    buf_append(cb, "global FindFirstFileA\n");
    buf_append(cb, "global FindNextFileA\n");
    buf_append(cb, "global FindClose\n");
    buf_append(cb, "global CreatePipe\n");
    buf_append(cb, "global SetHandleInformation\n");
    buf_append(cb, "global TerminateProcess\n");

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

    /* Bump allocator via Linux sys_brk(12) with 16-byte header storing alloc size */
    buf_append(cb, "malloc:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    mov rbx, rdi\n");
    buf_append(cb, "    add rbx, 31\n");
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
    buf_append(cb, "    sub rbx, 16\n");
    buf_append(cb, "    mov [r8], rbx\n");
    buf_append(cb, "    lea rax, [r8 + 16]\n");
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
    buf_append(cb, "    mov rcx, [r12 - 16]\n");
    buf_append(cb, "    cmp rcx, rbx\n");
    buf_append(cb, "    jbe .ra_cp\n");
    buf_append(cb, "    mov rcx, rbx\n");
    buf_append(cb, ".ra_cp:\n");
    buf_append(cb, "    mov rdi, rax\n");
    buf_append(cb, "    mov rsi, r12\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, ".ra_done:\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "free:\n");
    buf_append(cb, "    ret\n");

    /* ---- Linux POSIX syscall shims for compiler/ Win32 surface ---- */
    /* GetCommandLineA(): join argv[0..argc-1] with spaces into __matum_cmdline */
    buf_append(cb, "GetCommandLineA:\n");
    buf_append(cb, "    cmp byte [rel __matum_cmdline_init], 0\n");
    buf_append(cb, "    jnz .gcl_done\n");
    buf_append(cb, "    mov byte [rel __matum_cmdline_init], 1\n");
    buf_append(cb, "    lea rdi, [rel __matum_cmdline]\n");
    buf_append(cb, "    mov r8, [rel __matum_argc]\n");
    buf_append(cb, "    mov r9, [rel __matum_argv]\n");
    buf_append(cb, "    xor r10, r10\n");
    buf_append(cb, ".gcl_arg:\n");
    buf_append(cb, "    cmp r10, r8\n");
    buf_append(cb, "    jge .gcl_end\n");
    buf_append(cb, "    test r10, r10\n");
    buf_append(cb, "    jz .gcl_nosp\n");
    buf_append(cb, "    mov byte [rdi], 32\n");
    buf_append(cb, "    inc rdi\n");
    buf_append(cb, ".gcl_nosp:\n");
    buf_append(cb, "    mov rsi, [r9 + r10*8]\n");
    buf_append(cb, ".gcl_cp:\n");
    buf_append(cb, "    mov al, [rsi]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz .gcl_next\n");
    buf_append(cb, "    mov [rdi], al\n");
    buf_append(cb, "    inc rsi\n");
    buf_append(cb, "    inc rdi\n");
    buf_append(cb, "    jmp .gcl_cp\n");
    buf_append(cb, ".gcl_next:\n");
    buf_append(cb, "    inc r10\n");
    buf_append(cb, "    jmp .gcl_arg\n");
    buf_append(cb, ".gcl_end:\n");
    buf_append(cb, "    mov byte [rdi], 0\n");
    buf_append(cb, ".gcl_done:\n");
    buf_append(cb, "    lea rax, [rel __matum_cmdline]\n");
    buf_append(cb, "    ret\n");

    /* GetStdHandle(-10=0, -11=1, -12=2) */
    buf_append(cb, "GetStdHandle:\n");
    buf_append(cb, "    cmp edi, -10\n");
    buf_append(cb, "    je .gsh_in\n");
    buf_append(cb, "    cmp edi, -12\n");
    buf_append(cb, "    je .gsh_err\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".gsh_in:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".gsh_err:\n");
    buf_append(cb, "    mov eax, 2\n");
    buf_append(cb, "    ret\n");

    /* CreateFileA(path=rdi, access=esi, ...): map GENERIC_WRITE -> O_WRONLY|O_CREAT|O_TRUNC */
    buf_append(cb, "CreateFileA:\n");
    buf_append(cb, "    mov eax, esi\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    test eax, 0x40000000\n");
    buf_append(cb, "    jz .cfa_rd\n");
    buf_append(cb, "    mov esi, 0x241\n");
    buf_append(cb, ".cfa_rd:\n");
    buf_append(cb, "    mov edx, 0x1A4\n");
    buf_append(cb, "    mov eax, 2\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jns .cfa_ok\n");
    buf_append(cb, "    mov rax, -1\n");
    buf_append(cb, ".cfa_ok:\n");
    buf_append(cb, "    ret\n");

    /* ReadFile(fd=rdi, buf=rsi, count=edx, &nread=rcx, ov=r8) */
    buf_append(cb, "ReadFile:\n");
    buf_append(cb, "    push rcx\n");
    buf_append(cb, "    mov edx, edx\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    pop rcx\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .rf_err\n");
    buf_append(cb, "    test rcx, rcx\n");
    buf_append(cb, "    jz .rf_ok\n");
    buf_append(cb, "    mov dword [rcx], eax\n");
    buf_append(cb, ".rf_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".rf_err:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");

    /* WriteFile(fd=rdi, buf=rsi, count=edx, &nwritten=rcx, ov=r8) */
    buf_append(cb, "WriteFile:\n");
    buf_append(cb, "    push rcx\n");
    buf_append(cb, "    mov edx, edx\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    pop rcx\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .wf_err\n");
    buf_append(cb, "    test rcx, rcx\n");
    buf_append(cb, "    jz .wf_ok\n");
    buf_append(cb, "    mov dword [rcx], eax\n");
    buf_append(cb, ".wf_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".wf_err:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");

    /* CloseHandle(fd=rdi) */
    buf_append(cb, "CloseHandle:\n");
    buf_append(cb, "    cmp rdi, 3\n");
    buf_append(cb, "    jl .ch_ok\n");
    buf_append(cb, "    mov eax, 3\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, ".ch_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");

    /* GetEnvironmentVariableA(name=rdi, buf=rsi, size=edx) */
    buf_append(cb, "GetEnvironmentVariableA:\n");
    buf_append(cb, "    mov r8, [rel __matum_envp]\n");
    buf_append(cb, "    test r8, r8\n");
    buf_append(cb, "    jz .gev_none\n");
    buf_append(cb, ".gev_loop:\n");
    buf_append(cb, "    mov r9, [r8]\n");
    buf_append(cb, "    test r9, r9\n");
    buf_append(cb, "    jz .gev_none\n");
    buf_append(cb, "    mov r10, rdi\n");
    buf_append(cb, "    mov r11, r9\n");
    buf_append(cb, ".gev_cmp:\n");
    buf_append(cb, "    mov al, [r10]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz .gev_eq\n");
    buf_append(cb, "    cmp al, [r11]\n");
    buf_append(cb, "    jne .gev_next\n");
    buf_append(cb, "    inc r10\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "    jmp .gev_cmp\n");
    buf_append(cb, ".gev_eq:\n");
    buf_append(cb, "    cmp byte [r11], 61\n");
    buf_append(cb, "    jne .gev_next\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".gev_cp:\n");
    buf_append(cb, "    mov cl, [r11 + rax]\n");
    buf_append(cb, "    test cl, cl\n");
    buf_append(cb, "    jz .gev_term\n");
    buf_append(cb, "    lea r10d, [eax + 1]\n");
    buf_append(cb, "    cmp r10d, edx\n");
    buf_append(cb, "    jae .gev_term\n");
    buf_append(cb, "    mov [rsi + rax], cl\n");
    buf_append(cb, "    inc eax\n");
    buf_append(cb, "    jmp .gev_cp\n");
    buf_append(cb, ".gev_term:\n");
    buf_append(cb, "    test edx, edx\n");
    buf_append(cb, "    jz .gev_ret\n");
    buf_append(cb, "    mov byte [rsi + rax], 0\n");
    buf_append(cb, ".gev_ret:\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".gev_next:\n");
    buf_append(cb, "    add r8, 8\n");
    buf_append(cb, "    jmp .gev_loop\n");
    buf_append(cb, ".gev_none:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");

    /* CreateProcessA(app=rdi, cmdline=rsi, ..., pi=[rsp+32]) via fork(57)+execve(59) /bin/sh -c */
    buf_append(cb, "CreateProcessA:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    mov r12, rsi\n");
    buf_append(cb, "    mov rbx, [rsp + 48]\n");
    buf_append(cb, "    mov eax, 57\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .cp_fail\n");
    buf_append(cb, "    jz .cp_child\n");
    buf_append(cb, "    test rbx, rbx\n");
    buf_append(cb, "    jz .cp_ok\n");
    buf_append(cb, "    mov [rbx], rax\n");
    buf_append(cb, "    mov qword [rbx + 8], 0\n");
    buf_append(cb, ".cp_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".cp_child:\n");
    buf_append(cb, "    sub rsp, 32\n");
    buf_append(cb, "    lea rax, [rel __sh_path]\n");
    buf_append(cb, "    mov [rsp], rax\n");
    buf_append(cb, "    lea rax, [rel __sh_flag]\n");
    buf_append(cb, "    mov [rsp + 8], rax\n");
    buf_append(cb, "    mov [rsp + 16], r12\n");
    buf_append(cb, "    mov qword [rsp + 24], 0\n");
    buf_append(cb, "    lea rdi, [rel __sh_path]\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    mov rdx, [rel __matum_envp]\n");
    buf_append(cb, "    mov eax, 59\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    mov edi, 127\n");
    buf_append(cb, "    mov eax, 60\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, ".cp_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* WaitForSingleObject(pid=rdi, ms=esi) via wait4(61) */
    buf_append(cb, "WaitForSingleObject:\n");
    buf_append(cb, "    sub rsp, 16\n");
    buf_append(cb, "    mov dword [rsp], 0\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    xor r10d, r10d\n");
    buf_append(cb, "    mov eax, 61\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    mov eax, dword [rsp]\n");
    buf_append(cb, "    shr eax, 8\n");
    buf_append(cb, "    and eax, 255\n");
    buf_append(cb, "    mov dword [rel __matum_last_exit], eax\n");
    buf_append(cb, "    add rsp, 16\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");

    /* GetExitCodeProcess(pid=rdi, &code=rsi) */
    buf_append(cb, "GetExitCodeProcess:\n");
    buf_append(cb, "    mov eax, dword [rel __matum_last_exit]\n");
    buf_append(cb, "    test rsi, rsi\n");
    buf_append(cb, "    jz .gec_ok\n");
    buf_append(cb, "    mov dword [rsi], eax\n");
    buf_append(cb, ".gec_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");

    /* Basic file/dir/misc shims */
    buf_append(cb, "GetFileAttributesA:\n");
    buf_append(cb, "    sub rsp, 152\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    mov eax, 4\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .gfa_err\n");
    buf_append(cb, "    mov eax, dword [rsp + 24]\n");
    buf_append(cb, "    and eax, 0xF000\n");
    buf_append(cb, "    cmp eax, 0x4000\n");
    buf_append(cb, "    jne .gfa_file\n");
    buf_append(cb, "    mov eax, 16\n");
    buf_append(cb, "    add rsp, 152\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".gfa_file:\n");
    buf_append(cb, "    mov eax, 128\n");
    buf_append(cb, "    add rsp, 152\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".gfa_err:\n");
    buf_append(cb, "    mov eax, -1\n");
    buf_append(cb, "    add rsp, 152\n");
    buf_append(cb, "    ret\n");

    buf_append(cb, "DeleteFileA:\n");
    buf_append(cb, "    mov eax, 87\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    setns al\n");
    buf_append(cb, "    movzx eax, al\n");
    buf_append(cb, "    ret\n");

    buf_append(cb, "CreateDirectoryA:\n");
    buf_append(cb, "    mov esi, 0x1ED\n");
    buf_append(cb, "    mov eax, 83\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    setns al\n");
    buf_append(cb, "    movzx eax, al\n");
    buf_append(cb, "    ret\n");

    buf_append(cb, "RemoveDirectoryA:\n");
    buf_append(cb, "    mov eax, 84\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    setns al\n");
    buf_append(cb, "    movzx eax, al\n");
    buf_append(cb, "    ret\n");

    buf_append(cb, "MoveFileA:\n");
    buf_append(cb, "    mov eax, 82\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    setns al\n");
    buf_append(cb, "    movzx eax, al\n");
    buf_append(cb, "    ret\n");

    buf_append(cb, "GetCurrentProcessId:\n");
    buf_append(cb, "    mov eax, 39\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    ret\n");

    buf_append(cb, "CopyFileA:\n");
    buf_append(cb, "Sleep:\n");
    buf_append(cb, "GetLastError:\n");
    buf_append(cb, "FindNextFileA:\n");
    buf_append(cb, "FindClose:\n");
    buf_append(cb, "CreatePipe:\n");
    buf_append(cb, "SetHandleInformation:\n");
    buf_append(cb, "TerminateProcess:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "FindFirstFileA:\n");
    buf_append(cb, "    mov rax, -1\n");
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
        buf_append(cb, "    mov r11, rbx\n");
        buf_append(cb, "    lea r10, [rel src_name]\n");
        buf_append(cb, ".rfa_cp:\n");
        buf_append(cb, "    movzx eax, byte [r11]\n");
        buf_append(cb, "    mov byte [r10], al\n");
        buf_append(cb, "    inc r11\n");
        buf_append(cb, "    inc r10\n");
        buf_append(cb, "    test eax, eax\n");
        buf_append(cb, "    jnz .rfa_cp\n");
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

    buf_append(cb, "section .data\n");
    buf_append(cb, "__sh_path: db '/bin/sh', 0\n");
    buf_append(cb, "__sh_flag: db '-c', 0\n");
    buf_append(cb, "section .bss\n");
    buf_append(cb, "__matum_brk_cur: resq 1\n");
    buf_append(cb, "__matum_argc: resq 1\n");
    buf_append(cb, "__matum_argv: resq 1\n");
    buf_append(cb, "__matum_envp: resq 1\n");
    buf_append(cb, "__matum_last_exit: resd 1\n");
    buf_append(cb, "__matum_cmdline_init: resb 1\n");
    buf_append(cb, "__matum_cmdline: resb 8192\n");
}

/* ---- 数据段发射 ---- */

static void gas_rodata_section(CodeBuf *cb) { buf_append(cb, "\nsection .data\n"); }

static void gas_data_section(CodeBuf *cb) { buf_append(cb, "\nsection .data\n"); }

static void gas_bss_section(CodeBuf *cb) { buf_append(cb, "\nsection .bss\n"); }

static void gas_db(CodeBuf *cb, unsigned int byte) { buf_appendf(cb, "    db %u\n", byte); }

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

static void gas_public(CodeBuf *cb, const char *sym) { buf_appendf(cb, "matum_public(%s)\n", sym); }

static void gas_data_sym_qword(CodeBuf *cb, const char *label) {
    buf_appendf(cb, "    dq %s\n", label);
}

static void gas_data_int(CodeBuf *cb, int size, long long value) {
    if (size == 8)
        buf_appendf(cb, "    dq %lld\n", value);
    else if (size == 2)
        buf_appendf(cb, "    dw %d\n", (int)value);
    else if (size == 1)
        buf_appendf(cb, "    db %d\n", (int)value);
    else
        buf_appendf(cb, "    dd %d\n", (int)value);
}

static void gas_bss_var(CodeBuf *cb, const char *sym, int size, int is_string, int is_struct) {
    (void)sym;
    (void)is_struct;
    if (is_string)
        buf_append(cb, "    resb 16\n");
    else
        buf_appendf(cb, "    resb %d\n", size);
}

static void gas_bss_array(CodeBuf *cb, const char *sym, int elem_size, int count) {
    (void)sym;
    buf_appendf(cb, "    resb %d\n", elem_size * count);
}

/* ---- ABI 表：System V AMD64 ABI ---- */

static const char *gas_param_regs32[] = {"edi", "esi", "edx", "ecx", "r8d", "r9d"};
static const char *gas_param_regs64[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};

static const char *gas_call_gp[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
static const char *gas_call_xmm[] = {"xmm0", "xmm1", "xmm2", "xmm3",
                                     "xmm4", "xmm5", "xmm6", "xmm7"};

static void gas_data_align(CodeBuf *cb, int align) { buf_appendf(cb, "    align %d\n", align); }

static void gas_code_section(CodeBuf *cb) { buf_append(cb, "\nsection .text\n"); }

static void gas_named_section(CodeBuf *cb, const char *name, int kind) {
    if (kind == BACKEND_SEC_CODE)
        buf_appendf(cb, "\nsection %s(exec, alloc, align=16)\n", name);
    else if (kind == BACKEND_SEC_BSS)
        buf_appendf(cb, "\nsection %s(nobits, write, alloc)\n", name);
    else
        buf_appendf(cb, "\nsection %s(write, alloc)\n", name);
}

const Backend backend_gas = {
    "x86_64-linux-gas",

    gas_param_regs32,
    gas_param_regs64,
    6,  /* max_param_slots */
    16, /* stack_param_base: [rbp + 16 + n*8] */
    1,  /* read_stack_params */

    gas_call_gp,
    gas_call_xmm,
    6, /* call_max_gp */
    8, /* call_max_xmm */
    0, /* call_shadow_space */
    0, /* call_spill_base */

    0,     /* io_buf_offset */
    16,    /* io_frame_size */
    "edx", /* io_len_reg32 */

    NULL, /* builtin_externs */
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
    gas_data_section,
    gas_bss_section,
    gas_db,
    gas_float_const,
    gas_public,
    gas_data_sym_qword,
    gas_data_int,
    gas_bss_var,
    gas_bss_array,

    gas_library_code_header,
    gas_library_trailer,
    gas_extern_data,
    gas_data_align,
    gas_code_section,
    gas_named_section,
};
