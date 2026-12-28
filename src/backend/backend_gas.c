#include "backend.h"
#include "x64_common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================
 * x86-64 Tatum 语法后端（POSIX 两种目标）：
 *   - backend_gas     : Linux ELF64（tatum -f elf64 + tatum-link）- 本文件主体
 *   - backend_darwin  : macOS Mach-O 64（ADR-0054，tatum -f macho64 + tatum-link），
 *                       复用本文件的语法/数据段发射器，仅替换入口退出、OS I/O 与运行时 trailer。
 * 调用约定：完整 System V AMD64 ABI（rdi/rsi/rdx/rcx/r8/r9，xmm0-7，0 影子空间）。
 * OS I/O 与多模块运行时：纯系统调用（零 libc 静态链接）。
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
           strcmp(name, "SetEnvironmentVariableA") == 0 || strcmp(name, "GetTickCount") == 0 ||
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

/* ---- TC-0188 / MAC-08：Linux 与 Darwin 共用的 Win32 环境垫片 ----
 * 两端使用同一份发射文本与同一组符号（覆写表用 malloc 拷贝，语义一致）：
 *   __matum_env_n / __matum_env_names[32] / __matum_env_vals[32]
 * 槽位一经占用不回收；vals[i] == 0 为已删除墓碑，Get 命中墓碑返回 0。
 * 被覆写的原环境项与新增项在子进程 envp 中合并（__matum_child_envp）。 */
static void gas_emit_env_shims(CodeBuf *cb) {
    /* __matum_env_slot_find：rdi=name -> rax=槽位号或 -1 */
    buf_append(cb, "__matum_env_slot_find:\n");
    buf_append(cb, "    mov r8, rdi\n");
    buf_append(cb, "    xor r9d, r9d\n");
    buf_append(cb, "    lea r10, [rel __matum_env_names]\n");
    buf_append(cb, ".esf_loop:\n");
    buf_append(cb, "    cmp r9, [rel __matum_env_n]\n");
    buf_append(cb, "    jae .esf_none\n");
    buf_append(cb, "    mov rax, [r10 + r9*8]\n");
    buf_append(cb, "    mov rcx, r8\n");
    buf_append(cb, ".esf_cmp:\n");
    buf_append(cb, "    mov dl, [rcx]\n");
    buf_append(cb, "    cmp dl, [rax]\n");
    buf_append(cb, "    jne .esf_next\n");
    buf_append(cb, "    test dl, dl\n");
    buf_append(cb, "    jz .esf_found\n");
    buf_append(cb, "    inc rcx\n");
    buf_append(cb, "    inc rax\n");
    buf_append(cb, "    jmp .esf_cmp\n");
    buf_append(cb, ".esf_next:\n");
    buf_append(cb, "    inc r9\n");
    buf_append(cb, "    jmp .esf_loop\n");
    buf_append(cb, ".esf_found:\n");
    buf_append(cb, "    mov rax, r9\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".esf_none:\n");
    buf_append(cb, "    mov rax, -1\n");
    buf_append(cb, "    ret\n");

    /* __matum_env_dupz：rdi=NUL 结尾串 -> rax=新拷（malloc）或 0 */
    buf_append(cb, "__matum_env_dupz:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    mov rbx, rdi\n");
    buf_append(cb, "    xor r12d, r12d\n");
    buf_append(cb, ".ed_len:\n");
    buf_append(cb, "    cmp byte [rbx + r12], 0\n");
    buf_append(cb, "    je .ed_len_done\n");
    buf_append(cb, "    inc r12\n");
    buf_append(cb, "    jmp .ed_len\n");
    buf_append(cb, ".ed_len_done:\n");
    buf_append(cb, "    lea rdi, [r12 + 1]\n");
    buf_append(cb, "    call malloc\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .ed_done\n");
    buf_append(cb, "    mov r13, rax\n");
    buf_append(cb, "    mov rdi, rax\n");
    buf_append(cb, "    mov rsi, rbx\n");
    buf_append(cb, "    lea rcx, [r12 + 1]\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    mov rax, r13\n");
    buf_append(cb, ".ed_done:\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* __matum_env_get_override：rdi=name -> rax=0 未覆写 / 1 墓碑 / 其余为值指针 */
    buf_append(cb, "__matum_env_get_override:\n");
    buf_append(cb, "    sub rsp, 8\n");
    buf_append(cb, "    call __matum_env_slot_find\n");
    buf_append(cb, "    add rsp, 8\n");
    buf_append(cb, "    cmp rax, -1\n");
    buf_append(cb, "    je .ego_none\n");
    buf_append(cb, "    lea rdx, [rel __matum_env_vals]\n");
    buf_append(cb, "    mov rax, [rdx + rax*8]\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .ego_tomb\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".ego_tomb:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".ego_none:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");

    /* __matum_child_envp：-> rax=新的 NULL 结尾 envp（malloc），失败 0 */
    buf_append(cb, "__matum_child_envp:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    push r14\n");
    buf_append(cb, "    push r15\n");
    buf_append(cb, "    sub rsp, 48\n");
    buf_append(cb, "    mov rbx, [rel __matum_envp]\n");
    buf_append(cb, "    xor r12d, r12d\n");
    buf_append(cb, "    test rbx, rbx\n");
    buf_append(cb, "    jz .ce_orig_counted\n");
    buf_append(cb, ".ce_orig_cnt:\n");
    buf_append(cb, "    cmp qword [rbx + r12*8], 0\n");
    buf_append(cb, "    je .ce_orig_counted\n");
    buf_append(cb, "    inc r12\n");
    buf_append(cb, "    jmp .ce_orig_cnt\n");
    buf_append(cb, ".ce_orig_counted:\n");
    buf_append(cb, "    mov [rsp+0], r12\n");
    buf_append(cb, "    xor r12d, r12d\n");
    buf_append(cb, "    xor r13d, r13d\n");
    buf_append(cb, "    mov r14, [rel __matum_env_n]\n");
    buf_append(cb, "    lea r15, [rel __matum_env_vals]\n");
    buf_append(cb, ".ce_ov_cnt:\n");
    buf_append(cb, "    cmp r12, r14\n");
    buf_append(cb, "    jae .ce_ov_counted\n");
    buf_append(cb, "    cmp qword [r15 + r12*8], 0\n");
    buf_append(cb, "    je .ce_ov_cnt_next\n");
    buf_append(cb, "    inc r13\n");
    buf_append(cb, ".ce_ov_cnt_next:\n");
    buf_append(cb, "    inc r12\n");
    buf_append(cb, "    jmp .ce_ov_cnt\n");
    buf_append(cb, ".ce_ov_counted:\n");
    buf_append(cb, "    mov [rsp+8], r13\n");
    buf_append(cb, "    mov rax, [rsp+0]\n");
    buf_append(cb, "    add rax, r13\n");
    buf_append(cb, "    inc rax\n");
    buf_append(cb, "    shl rax, 3\n");
    buf_append(cb, "    mov rdi, rax\n");
    buf_append(cb, "    call malloc\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .ce_fail\n");
    buf_append(cb, "    mov [rsp+16], rax\n");
    buf_append(cb, "    mov qword [rsp+24], 0\n");
    buf_append(cb, "    xor r12d, r12d\n");
    buf_append(cb, ".ce_copy_orig:\n");
    buf_append(cb, "    cmp r12, [rsp+0]\n");
    buf_append(cb, "    jae .ce_copy_ov\n");
    buf_append(cb, "    mov rbx, [rel __matum_envp]\n");
    buf_append(cb, "    mov rbx, [rbx + r12*8]\n");
    buf_append(cb, "    xor r13d, r13d\n");
    buf_append(cb, "    mov r14, [rel __matum_env_n]\n");
    buf_append(cb, "    lea r15, [rel __matum_env_names]\n");
    buf_append(cb, ".ce_chk_k:\n");
    buf_append(cb, "    cmp r13, r14\n");
    buf_append(cb, "    jae .ce_keep_orig\n");
    buf_append(cb, "    mov rax, [r15 + r13*8]\n");
    buf_append(cb, "    mov rcx, rbx\n");
    buf_append(cb, ".ce_chk_cmp:\n");
    buf_append(cb, "    mov dl, [rax]\n");
    buf_append(cb, "    test dl, dl\n");
    buf_append(cb, "    jz .ce_chk_name_end\n");
    buf_append(cb, "    cmp dl, [rcx]\n");
    buf_append(cb, "    jne .ce_chk_nextk\n");
    buf_append(cb, "    inc rax\n");
    buf_append(cb, "    inc rcx\n");
    buf_append(cb, "    jmp .ce_chk_cmp\n");
    buf_append(cb, ".ce_chk_name_end:\n");
    buf_append(cb, "    cmp byte [rcx], 61\n");
    buf_append(cb, "    je .ce_drop_orig\n");
    buf_append(cb, ".ce_chk_nextk:\n");
    buf_append(cb, "    inc r13\n");
    buf_append(cb, "    jmp .ce_chk_k\n");
    buf_append(cb, ".ce_drop_orig:\n");
    buf_append(cb, "    jmp .ce_copy_orig_next\n");
    buf_append(cb, ".ce_keep_orig:\n");
    buf_append(cb, "    mov rax, [rsp+16]\n");
    buf_append(cb, "    mov rcx, [rsp+24]\n");
    buf_append(cb, "    mov [rax + rcx*8], rbx\n");
    buf_append(cb, "    inc rcx\n");
    buf_append(cb, "    mov [rsp+24], rcx\n");
    buf_append(cb, ".ce_copy_orig_next:\n");
    buf_append(cb, "    inc r12\n");
    buf_append(cb, "    jmp .ce_copy_orig\n");
    buf_append(cb, ".ce_copy_ov:\n");
    buf_append(cb, "    xor r12d, r12d\n");
    buf_append(cb, ".ce_ov_loop:\n");
    buf_append(cb, "    cmp r12, [rel __matum_env_n]\n");
    buf_append(cb, "    jae .ce_finish\n");
    buf_append(cb, "    lea r15, [rel __matum_env_vals]\n");
    buf_append(cb, "    mov rbx, [r15 + r12*8]\n");
    buf_append(cb, "    test rbx, rbx\n");
    buf_append(cb, "    jz .ce_ov_next\n");
    buf_append(cb, "    lea r15, [rel __matum_env_names]\n");
    buf_append(cb, "    mov r14, [r15 + r12*8]\n");
    buf_append(cb, "    xor r13d, r13d\n");
    buf_append(cb, ".ce_len_name:\n");
    buf_append(cb, "    cmp byte [r14 + r13], 0\n");
    buf_append(cb, "    je .ce_len_name_done\n");
    buf_append(cb, "    inc r13\n");
    buf_append(cb, "    jmp .ce_len_name\n");
    buf_append(cb, ".ce_len_name_done:\n");
    buf_append(cb, "    xor r15d, r15d\n");
    buf_append(cb, ".ce_len_val:\n");
    buf_append(cb, "    cmp byte [rbx + r15], 0\n");
    buf_append(cb, "    je .ce_len_val_done\n");
    buf_append(cb, "    inc r15\n");
    buf_append(cb, "    jmp .ce_len_val\n");
    buf_append(cb, ".ce_len_val_done:\n");
    buf_append(cb, "    lea rdi, [r13 + r15 + 2]\n");
    buf_append(cb, "    call malloc\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .ce_fail\n");
    buf_append(cb, "    mov [rsp+32], rax\n");
    buf_append(cb, "    mov rdi, rax\n");
    buf_append(cb, "    mov rsi, r14\n");
    buf_append(cb, "    mov rcx, r13\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    mov byte [rdi], 61\n");
    buf_append(cb, "    inc rdi\n");
    buf_append(cb, "    mov rsi, rbx\n");
    buf_append(cb, "    mov rcx, r15\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    mov byte [rdi], 0\n");
    buf_append(cb, "    mov rax, [rsp+16]\n");
    buf_append(cb, "    mov rcx, [rsp+24]\n");
    buf_append(cb, "    mov rdx, [rsp+32]\n");
    buf_append(cb, "    mov [rax + rcx*8], rdx\n");
    buf_append(cb, "    inc rcx\n");
    buf_append(cb, "    mov [rsp+24], rcx\n");
    buf_append(cb, ".ce_ov_next:\n");
    buf_append(cb, "    inc r12\n");
    buf_append(cb, "    jmp .ce_ov_loop\n");
    buf_append(cb, ".ce_finish:\n");
    buf_append(cb, "    mov rax, [rsp+16]\n");
    buf_append(cb, "    mov rcx, [rsp+24]\n");
    buf_append(cb, "    mov qword [rax + rcx*8], 0\n");
    buf_append(cb, "    jmp .ce_ret\n");
    buf_append(cb, ".ce_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".ce_ret:\n");
    buf_append(cb, "    add rsp, 48\n");
    buf_append(cb, "    pop r15\n");
    buf_append(cb, "    pop r14\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* SetEnvironmentVariableA(name=rdi, value=rsi)：NULL 删除，成功 1 失败 0 */
    buf_append(cb, "SetEnvironmentVariableA:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    push r14\n");
    buf_append(cb, "    push r15\n");
    buf_append(cb, "    sub rsp, 16\n");
    buf_append(cb, "    mov rbx, rdi\n");
    buf_append(cb, "    mov r12, rsi\n");
    buf_append(cb, "    test rbx, rbx\n");
    buf_append(cb, "    jz .sev_fail\n");
    buf_append(cb, "    xor r13d, r13d\n");
    buf_append(cb, ".sev_nscan:\n");
    buf_append(cb, "    mov al, [rbx + r13]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz .sev_nend\n");
    buf_append(cb, "    cmp al, 61\n");
    buf_append(cb, "    je .sev_fail\n");
    buf_append(cb, "    inc r13\n");
    buf_append(cb, "    cmp r13, 255\n");
    buf_append(cb, "    ja .sev_fail\n");
    buf_append(cb, "    jmp .sev_nscan\n");
    buf_append(cb, ".sev_nend:\n");
    buf_append(cb, "    test r13, r13\n");
    buf_append(cb, "    jz .sev_fail\n");
    buf_append(cb, "    test r12, r12\n");
    buf_append(cb, "    jz .sev_lookup\n");
    buf_append(cb, "    xor r14d, r14d\n");
    buf_append(cb, ".sev_vscan:\n");
    buf_append(cb, "    cmp byte [r12 + r14], 0\n");
    buf_append(cb, "    je .sev_lookup\n");
    buf_append(cb, "    inc r14\n");
    buf_append(cb, "    cmp r14, 4095\n");
    buf_append(cb, "    ja .sev_fail\n");
    buf_append(cb, "    jmp .sev_vscan\n");
    buf_append(cb, ".sev_lookup:\n");
    buf_append(cb, "    mov rdi, rbx\n");
    buf_append(cb, "    call __matum_env_slot_find\n");
    buf_append(cb, "    mov r14, rax\n");
    buf_append(cb, "    test r12, r12\n");
    buf_append(cb, "    jz .sev_delete\n");
    buf_append(cb, "    cmp r14, -1\n");
    buf_append(cb, "    je .sev_new\n");
    buf_append(cb, "    mov rdi, r12\n");
    buf_append(cb, "    call __matum_env_dupz\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .sev_fail\n");
    buf_append(cb, "    lea rdx, [rel __matum_env_vals]\n");
    buf_append(cb, "    mov [rdx + r14*8], rax\n");
    buf_append(cb, "    jmp .sev_ok\n");
    buf_append(cb, ".sev_new:\n");
    buf_append(cb, "    mov rax, [rel __matum_env_n]\n");
    buf_append(cb, "    cmp rax, 32\n");
    buf_append(cb, "    jae .sev_fail\n");
    buf_append(cb, "    mov r14, rax\n");
    buf_append(cb, "    mov rdi, r12\n");
    buf_append(cb, "    call __matum_env_dupz\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .sev_fail\n");
    buf_append(cb, "    mov [rsp+0], rax\n");
    buf_append(cb, "    mov rdi, rbx\n");
    buf_append(cb, "    call __matum_env_dupz\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .sev_fail\n");
    buf_append(cb, "    lea rdx, [rel __matum_env_names]\n");
    buf_append(cb, "    mov [rdx + r14*8], rax\n");
    buf_append(cb, "    lea rdx, [rel __matum_env_vals]\n");
    buf_append(cb, "    mov rcx, [rsp+0]\n");
    buf_append(cb, "    mov [rdx + r14*8], rcx\n");
    buf_append(cb, "    mov rax, [rel __matum_env_n]\n");
    buf_append(cb, "    inc rax\n");
    buf_append(cb, "    mov [rel __matum_env_n], rax\n");
    buf_append(cb, "    jmp .sev_ok\n");
    buf_append(cb, ".sev_delete:\n");
    buf_append(cb, "    cmp r14, -1\n");
    buf_append(cb, "    jne .sev_del_clear\n");
    /* 删除未登记在覆写表中的名字（可能来自原始 envp）：新建墓碑槽以遮蔽继承项 */
    buf_append(cb, "    mov rax, [rel __matum_env_n]\n");
    buf_append(cb, "    cmp rax, 32\n");
    buf_append(cb, "    jae .sev_fail\n");
    buf_append(cb, "    mov r14, rax\n");
    buf_append(cb, "    mov rdi, rbx\n");
    buf_append(cb, "    call __matum_env_dupz\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .sev_fail\n");
    buf_append(cb, "    lea rdx, [rel __matum_env_names]\n");
    buf_append(cb, "    mov [rdx + r14*8], rax\n");
    buf_append(cb, "    lea rdx, [rel __matum_env_vals]\n");
    buf_append(cb, "    mov qword [rdx + r14*8], 0\n");
    buf_append(cb, "    mov rax, [rel __matum_env_n]\n");
    buf_append(cb, "    inc rax\n");
    buf_append(cb, "    mov [rel __matum_env_n], rax\n");
    buf_append(cb, "    jmp .sev_ok\n");
    buf_append(cb, ".sev_del_clear:\n");
    buf_append(cb, "    lea rdx, [rel __matum_env_vals]\n");
    buf_append(cb, "    mov qword [rdx + r14*8], 0\n");
    buf_append(cb, "    jmp .sev_ok\n");
    buf_append(cb, ".sev_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    jmp .sev_ret\n");
    buf_append(cb, ".sev_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".sev_ret:\n");
    buf_append(cb, "    add rsp, 16\n");
    buf_append(cb, "    pop r15\n");
    buf_append(cb, "    pop r14\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* GetEnvironmentVariableA(name=rdi, buf=rsi, size=edx)：先查覆写表，再回落 envp */
    buf_append(cb, "GetEnvironmentVariableA:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    sub rsp, 8\n");
    buf_append(cb, "    mov r12d, edx\n");
    buf_append(cb, "    mov rbx, rsi\n");
    buf_append(cb, "    call __matum_env_get_override\n");
    buf_append(cb, "    cmp rax, 0\n");
    buf_append(cb, "    je .gev_fallback\n");
    buf_append(cb, "    cmp rax, 1\n");
    buf_append(cb, "    je .gev_zero\n");
    buf_append(cb, "    mov r8, rax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".gev_ov_cp:\n");
    buf_append(cb, "    mov cl, [r8 + rax]\n");
    buf_append(cb, "    test cl, cl\n");
    buf_append(cb, "    jz .gev_ov_term\n");
    buf_append(cb, "    lea r9d, [eax + 1]\n");
    buf_append(cb, "    cmp r9d, r12d\n");
    buf_append(cb, "    jae .gev_ov_term\n");
    buf_append(cb, "    mov [rbx + rax], cl\n");
    buf_append(cb, "    inc eax\n");
    buf_append(cb, "    jmp .gev_ov_cp\n");
    buf_append(cb, ".gev_ov_term:\n");
    buf_append(cb, "    test r12d, r12d\n");
    buf_append(cb, "    jz .gev_return\n");
    buf_append(cb, "    mov byte [rbx + rax], 0\n");
    buf_append(cb, "    jmp .gev_return\n");
    buf_append(cb, ".gev_fallback:\n");
    buf_append(cb, "    mov r8, [rel __matum_envp]\n");
    buf_append(cb, "    test r8, r8\n");
    buf_append(cb, "    jz .gev_zero\n");
    buf_append(cb, ".gev_loop:\n");
    buf_append(cb, "    mov r9, [r8]\n");
    buf_append(cb, "    test r9, r9\n");
    buf_append(cb, "    jz .gev_zero\n");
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
    buf_append(cb, "    cmp r10d, r12d\n");
    buf_append(cb, "    jae .gev_term\n");
    buf_append(cb, "    mov [rbx + rax], cl\n");
    buf_append(cb, "    inc eax\n");
    buf_append(cb, "    jmp .gev_cp\n");
    buf_append(cb, ".gev_term:\n");
    buf_append(cb, "    test r12d, r12d\n");
    buf_append(cb, "    jz .gev_return\n");
    buf_append(cb, "    mov byte [rbx + rax], 0\n");
    buf_append(cb, "    jmp .gev_return\n");
    buf_append(cb, ".gev_next:\n");
    buf_append(cb, "    add r8, 8\n");
    buf_append(cb, "    jmp .gev_loop\n");
    buf_append(cb, ".gev_zero:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".gev_return:\n");
    buf_append(cb, "    add rsp, 8\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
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
    buf_append(cb, "global SetEnvironmentVariableA\n");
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
    buf_append(cb, "global GetTickCount\n");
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

    /* 共享环境垫片（Get/SetEnvironmentVariableA + __matum_child_envp），见 gas_emit_env_shims */
    gas_emit_env_shims(cb);

    /* CreateProcessA(app=rdi, cmdline=rsi, ..., pi=[rsp0+32]) via fork(57)+execve(59) /bin/sh -c */
    buf_append(cb, "CreateProcessA:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    push r14\n");
    buf_append(cb, "    mov r12, rsi\n");
    buf_append(cb, "    mov r14, [rsp + 56]\n");
    buf_append(cb, "    mov rbx, [rsp + 64]\n");
    buf_append(cb, "    call __matum_child_envp\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jnz .cp_have_env\n");
    buf_append(cb, "    mov rax, [rel __matum_envp]\n");
    buf_append(cb, ".cp_have_env:\n");
    buf_append(cb, "    mov r13, rax\n");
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
    buf_append(cb, "    pop r14\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".cp_child:\n");
    /* TC-0210 / BUG-090：STARTUPINFOA 含 STARTF_USESTDHANDLES(0x100) 时以 dup2(33)
     * 把 si+80/88/96 映射到 0/1/2（Linux 侧按系统调用表代码审查，未在宿主实跑）。 */
    buf_append(cb, "    test r14, r14\n");
    buf_append(cb, "    jz .cp_child_redir_done\n");
    buf_append(cb, "    test dword [r14 + 60], 0x100\n");
    buf_append(cb, "    jz .cp_child_redir_done\n");
    buf_append(cb, "    mov edi, dword [r14 + 80]\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    mov eax, 33\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    mov edi, dword [r14 + 88]\n");
    buf_append(cb, "    mov esi, 1\n");
    buf_append(cb, "    mov eax, 33\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    mov edi, dword [r14 + 96]\n");
    buf_append(cb, "    mov esi, 2\n");
    buf_append(cb, "    mov eax, 33\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, ".cp_child_redir_done:\n");
    buf_append(cb, "    sub rsp, 32\n");
    buf_append(cb, "    lea rax, [rel __sh_path]\n");
    buf_append(cb, "    mov [rsp], rax\n");
    buf_append(cb, "    lea rax, [rel __sh_flag]\n");
    buf_append(cb, "    mov [rsp + 8], rax\n");
    buf_append(cb, "    mov [rsp + 16], r12\n");
    buf_append(cb, "    mov qword [rsp + 24], 0\n");
    buf_append(cb, "    lea rdi, [rel __sh_path]\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    mov rdx, r13\n");
    buf_append(cb, "    mov eax, 59\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    mov edi, 127\n");
    buf_append(cb, "    mov eax, 60\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, ".cp_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    pop r14\n");
    buf_append(cb, "    pop r13\n");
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
    buf_append(cb, "    jns .ldfa_ok\n");
    buf_append(cb, "    neg rax\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".ldfa_ok:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");

    buf_append(cb, "CreateDirectoryA:\n");
    buf_append(cb, "    mov esi, 0x1ED\n");
    buf_append(cb, "    mov eax, 83\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jns .lcda_ok\n");
    buf_append(cb, "    neg rax\n");
    buf_append(cb, "    cmp eax, 17\n");
    buf_append(cb, "    jne .lcda_store\n");
    buf_append(cb, "    mov eax, 183\n");
    buf_append(cb, ".lcda_store:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".lcda_ok:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");

    buf_append(cb, "RemoveDirectoryA:\n");
    buf_append(cb, "    mov eax, 84\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jns .lrda_ok\n");
    buf_append(cb, "    neg rax\n");
    buf_append(cb, "    cmp eax, 39\n");
    buf_append(cb, "    jne .lrda_store\n");
    buf_append(cb, "    mov eax, 145\n");
    buf_append(cb, ".lrda_store:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".lrda_ok:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], 0\n");
    buf_append(cb, "    mov eax, 1\n");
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

    /* ===== TC-0208 / BUG-077：Linux POSIX 垫片（目录枚举/管道/复制/终止） =====
     * 目录枚举：open(2) + getdents64(217)，16 槽状态机（__matum_dfind_*），每槽 1024 字节
     * dirent 缓冲；填充 320 字节 WIN32_FIND_DATAA（attr@0，cFileName@44）。
     * linux_dirent64 布局：d_reclen@16、d_type@18、d_name@19。 */
    buf_append(cb, "__matum_dfind_fill:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    push r14\n");
    buf_append(cb, "    push r15\n");
    buf_append(cb, "    sub rsp, 16\n");
    buf_append(cb, "    mov r12d, edi\n");
    buf_append(cb, "    mov r13, rsi\n");
    buf_append(cb, "    lea rax, [rel __matum_dfind_fd]\n");
    buf_append(cb, "    mov rdx, [rax + r12*8]\n");
    buf_append(cb, "    test rdx, rdx\n");
    buf_append(cb, "    jz .dff_end\n");
    buf_append(cb, "    mov r14, rdx\n");
    buf_append(cb, ".dff_load:\n");
    buf_append(cb, "    lea rax, [rel __matum_dfind_off]\n");
    buf_append(cb, "    mov eax, dword [rax + r12*4]\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_len]\n");
    buf_append(cb, "    mov ecx, dword [rcx + r12*4]\n");
    buf_append(cb, "    cmp eax, ecx\n");
    buf_append(cb, "    jb .dff_have\n");
    buf_append(cb, "    lea r15, [rel __matum_dfind_buf]\n");
    buf_append(cb, "    mov rdx, r12\n");
    buf_append(cb, "    shl rdx, 10\n");
    buf_append(cb, "    add r15, rdx\n");
    buf_append(cb, "    mov rdi, r14\n");
    buf_append(cb, "    dec rdi\n");
    buf_append(cb, "    mov rsi, r15\n");
    buf_append(cb, "    mov edx, 1024\n");
    buf_append(cb, "    mov eax, 217\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jle .dff_end\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_len]\n");
    buf_append(cb, "    mov dword [rcx + r12*4], eax\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_off]\n");
    buf_append(cb, "    mov dword [rcx + r12*4], 0\n");
    buf_append(cb, "    jmp .dff_load\n");
    buf_append(cb, ".dff_have:\n");
    buf_append(cb, "    lea r15, [rel __matum_dfind_buf]\n");
    buf_append(cb, "    mov rdx, r12\n");
    buf_append(cb, "    shl rdx, 10\n");
    buf_append(cb, "    add r15, rdx\n");
    buf_append(cb, "    lea rbx, [r15 + rax]\n");
    buf_append(cb, "    movzx ecx, word [rbx + 16]\n");
    buf_append(cb, "    add eax, ecx\n");
    buf_append(cb, "    lea rdx, [rel __matum_dfind_off]\n");
    buf_append(cb, "    mov dword [rdx + r12*4], eax\n");
    buf_append(cb, "    movzx edx, byte [rbx + 18]\n");
    buf_append(cb, "    mov r8d, 0x80\n");
    buf_append(cb, "    cmp edx, 4\n");
    buf_append(cb, "    jne .dff_chk_lnk\n");
    buf_append(cb, "    mov r8d, 0x10\n");
    buf_append(cb, "    jmp .dff_attr_done\n");
    buf_append(cb, ".dff_chk_lnk:\n");
    buf_append(cb, "    cmp edx, 10\n");
    buf_append(cb, "    jne .dff_attr_done\n");
    buf_append(cb, "    mov r8d, 0x400\n");
    buf_append(cb, ".dff_attr_done:\n");
    buf_append(cb, "    xor r15d, r15d\n");
    buf_append(cb, "    lea rsi, [rbx + 19]\n");
    buf_append(cb, ".dff_nlen:\n");
    buf_append(cb, "    cmp byte [rsi + r15], 0\n");
    buf_append(cb, "    je .dff_nlen_done\n");
    buf_append(cb, "    inc r15d\n");
    buf_append(cb, "    cmp r15d, 255\n");
    buf_append(cb, "    jb .dff_nlen\n");
    buf_append(cb, ".dff_nlen_done:\n");
    buf_append(cb, "    mov rdi, r13\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    mov ecx, 320\n");
    buf_append(cb, "    rep stosb\n");
    buf_append(cb, "    mov dword [r13], r8d\n");
    buf_append(cb, "    mov ecx, r15d\n");
    buf_append(cb, "    cmp ecx, 259\n");
    buf_append(cb, "    jbe .dff_cp\n");
    buf_append(cb, "    mov ecx, 259\n");
    buf_append(cb, ".dff_cp:\n");
    buf_append(cb, "    lea rsi, [rbx + 19]\n");
    buf_append(cb, "    lea rdi, [r13 + 44]\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    mov byte [rdi], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    jmp .dff_ret\n");
    buf_append(cb, ".dff_end:\n");
    buf_append(cb, "    mov rdi, r13\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    mov ecx, 320\n");
    buf_append(cb, "    rep stosb\n");
    buf_append(cb, "    mov dword [r13], 0\n");
    buf_append(cb, "    mov byte [r13 + 44], 46\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".dff_ret:\n");
    buf_append(cb, "    add rsp, 16\n");
    buf_append(cb, "    pop r15\n");
    buf_append(cb, "    pop r14\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* FindFirstFileA(pattern=rdi, out=rsi) -> slot+1 / -1 */
    buf_append(cb, "FindFirstFileA:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    push r14\n");
    buf_append(cb, "    push r15\n");
    buf_append(cb, "    sub rsp, 1040\n");
    buf_append(cb, "    mov r12, rdi\n");
    buf_append(cb, "    mov r13, rsi\n");
    buf_append(cb, "    xor r14d, r14d\n");
    buf_append(cb, ".ffa_len:\n");
    buf_append(cb, "    mov al, byte [r12 + r14]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz .ffa_copy\n");
    buf_append(cb, "    inc r14d\n");
    buf_append(cb, "    cmp r14d, 1019\n");
    buf_append(cb, "    jb .ffa_len\n");
    buf_append(cb, ".ffa_copy:\n");
    buf_append(cb, "    mov rdi, rsp\n");
    buf_append(cb, "    mov rsi, r12\n");
    buf_append(cb, "    mov ecx, r14d\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    mov byte [rsp + r14], 0\n");
    buf_append(cb, ".ffa_strip_star:\n");
    buf_append(cb, "    test r14d, r14d\n");
    buf_append(cb, "    jz .ffa_strip_sep\n");
    buf_append(cb, "    lea rdx, [rsp + r14 - 1]\n");
    buf_append(cb, "    cmp byte [rdx], 42\n");
    buf_append(cb, "    jne .ffa_strip_sep\n");
    buf_append(cb, "    dec r14d\n");
    buf_append(cb, "    jmp .ffa_strip_star\n");
    buf_append(cb, ".ffa_strip_sep:\n");
    buf_append(cb, "    cmp r14d, 1\n");
    buf_append(cb, "    jbe .ffa_done_strip\n");
    buf_append(cb, "    lea rdx, [rsp + r14 - 1]\n");
    buf_append(cb, "    mov al, byte [rdx]\n");
    buf_append(cb, "    cmp al, 47\n");
    buf_append(cb, "    je .ffa_drop\n");
    buf_append(cb, "    cmp al, 92\n");
    buf_append(cb, "    jne .ffa_done_strip\n");
    buf_append(cb, ".ffa_drop:\n");
    buf_append(cb, "    dec r14d\n");
    buf_append(cb, "    jmp .ffa_strip_sep\n");
    buf_append(cb, ".ffa_done_strip:\n");
    buf_append(cb, "    mov byte [rsp + r14], 0\n");
    buf_append(cb, "    xor r15d, r15d\n");
    buf_append(cb, "    lea rax, [rel __matum_dfind_fd]\n");
    buf_append(cb, ".ffa_slot:\n");
    buf_append(cb, "    cmp r15d, 16\n");
    buf_append(cb, "    jae .ffa_fail\n");
    buf_append(cb, "    cmp qword [rax + r15*8], 0\n");
    buf_append(cb, "    je .ffa_got\n");
    buf_append(cb, "    inc r15d\n");
    buf_append(cb, "    jmp .ffa_slot\n");
    buf_append(cb, ".ffa_got:\n");
    buf_append(cb, "    mov rdi, rsp\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov eax, 2\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .ffa_open_fail\n");
    buf_append(cb, "    inc eax\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_fd]\n");
    buf_append(cb, "    mov [rcx + r15*8], rax\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_off]\n");
    buf_append(cb, "    mov dword [rcx + r15*4], 0\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_len]\n");
    buf_append(cb, "    mov dword [rcx + r15*4], 0\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_base]\n");
    buf_append(cb, "    mov qword [rcx + r15*8], 0\n");
    buf_append(cb, "    mov rdi, r15\n");
    buf_append(cb, "    mov rsi, r13\n");
    buf_append(cb, "    call __matum_dfind_fill\n");
    buf_append(cb, "    mov eax, r15d\n");
    buf_append(cb, "    inc eax\n");
    buf_append(cb, "    jmp .ffa_ret\n");
    buf_append(cb, ".ffa_open_fail:\n");
    buf_append(cb, "    neg rax\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, ".ffa_fail:\n");
    buf_append(cb, "    mov rax, -1\n");
    buf_append(cb, ".ffa_ret:\n");
    buf_append(cb, "    add rsp, 1040\n");
    buf_append(cb, "    pop r15\n");
    buf_append(cb, "    pop r14\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* FindNextFileA(handle=rdi, out=rsi) -> 1 / 0 */
    buf_append(cb, "FindNextFileA:\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    mov r12, rsi\n");
    buf_append(cb, "    mov eax, edi\n");
    buf_append(cb, "    dec eax\n");
    buf_append(cb, "    cmp eax, 16\n");
    buf_append(cb, "    jae .fna_fail\n");
    buf_append(cb, "    mov rdi, rax\n");
    buf_append(cb, "    mov rsi, r12\n");
    buf_append(cb, "    call __matum_dfind_fill\n");
    buf_append(cb, "    jmp .fna_ret\n");
    buf_append(cb, ".fna_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".fna_ret:\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    ret\n");

    /* FindClose(handle=rdi) -> close(fd)，清槽，返回 1 / 0 */
    buf_append(cb, "FindClose:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    mov eax, edi\n");
    buf_append(cb, "    dec eax\n");
    buf_append(cb, "    cmp eax, 16\n");
    buf_append(cb, "    jae .fcl_fail\n");
    buf_append(cb, "    mov rbx, rax\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_fd]\n");
    buf_append(cb, "    mov rdx, [rcx + rbx*8]\n");
    buf_append(cb, "    test rdx, rdx\n");
    buf_append(cb, "    jz .fcl_fail\n");
    buf_append(cb, "    mov rdi, rdx\n");
    buf_append(cb, "    dec rdi\n");
    buf_append(cb, "    mov eax, 3\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_fd]\n");
    buf_append(cb, "    mov qword [rcx + rbx*8], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    jmp .fcl_ret\n");
    buf_append(cb, ".fcl_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".fcl_ret:\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* CreatePipe(phRead=rdi, phWrite=rsi) -> pipe(22) 写 int[2]，句柄即 fd */
    buf_append(cb, "CreatePipe:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    sub rsp, 16\n");
    buf_append(cb, "    test rdi, rdi\n");
    buf_append(cb, "    jz .cpipe_fail\n");
    buf_append(cb, "    test rsi, rsi\n");
    buf_append(cb, "    jz .cpipe_fail\n");
    buf_append(cb, "    mov r12, rdi\n");
    buf_append(cb, "    mov rbx, rsi\n");
    buf_append(cb, "    mov rdi, rsp\n");
    buf_append(cb, "    mov eax, 22\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .cpipe_err\n");
    buf_append(cb, "    mov eax, dword [rsp]\n");
    buf_append(cb, "    mov [r12], rax\n");
    buf_append(cb, "    mov eax, dword [rsp + 4]\n");
    buf_append(cb, "    mov [rbx], rax\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    jmp .cpipe_ret\n");
    buf_append(cb, ".cpipe_err:\n");
    buf_append(cb, "    neg rax\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, ".cpipe_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".cpipe_ret:\n");
    buf_append(cb, "    add rsp, 16\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* SetHandleInformation(handle=rdi, mask=esi, flags=edx) -> fcntl(72) 映射
     * HANDLE_FLAG_INHERIT(1) <-> FD_CLOEXEC(1)（互逆） */
    buf_append(cb, "SetHandleInformation:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    test esi, 1\n");
    buf_append(cb, "    jz .shi_ok\n");
    buf_append(cb, "    mov rbx, rdx\n");
    buf_append(cb, "    mov esi, 1\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov eax, 72\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .shi_err\n");
    buf_append(cb, "    test ebx, 1\n");
    buf_append(cb, "    jz .shi_set\n");
    buf_append(cb, "    and eax, 0xFFFFFFFE\n");
    buf_append(cb, "    jmp .shi_setfd\n");
    buf_append(cb, ".shi_set:\n");
    buf_append(cb, "    or eax, 1\n");
    buf_append(cb, ".shi_setfd:\n");
    buf_append(cb, "    mov edx, eax\n");
    buf_append(cb, "    mov esi, 2\n");
    buf_append(cb, "    mov eax, 72\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .shi_err\n");
    buf_append(cb, ".shi_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".shi_err:\n");
    buf_append(cb, "    neg rax\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* TerminateProcess(pid=rdi, exit_code=esi ignored) -> kill(pid, SIGKILL=9) */
    buf_append(cb, "TerminateProcess:\n");
    buf_append(cb, "    mov esi, 9\n");
    buf_append(cb, "    mov eax, 62\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .tproc_err\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".tproc_err:\n");
    buf_append(cb, "    neg rax\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");

    /* CopyFileA(src=rdi, dst=rsi, failIfExists=edx) -> 4096 字节分块拷贝；
     * Linux O_WRONLY|O_CREAT|O_TRUNC=0x241，O_EXCL=0x80，mode 0644。 */
    buf_append(cb, "CopyFileA:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    push r14\n");
    buf_append(cb, "    push r15\n");
    buf_append(cb, "    sub rsp, 4112\n");
    buf_append(cb, "    mov r12, rdi\n");
    buf_append(cb, "    mov r13, rsi\n");
    buf_append(cb, "    mov r14d, edx\n");
    buf_append(cb, "    mov rdi, r12\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov eax, 2\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .cf_fail_src_open\n");
    buf_append(cb, "    mov ebx, eax\n");
    buf_append(cb, "    mov esi, 0x241\n");
    buf_append(cb, "    test r14d, r14d\n");
    buf_append(cb, "    jz .cf_open_dst\n");
    buf_append(cb, "    or esi, 0x80\n");
    buf_append(cb, ".cf_open_dst:\n");
    buf_append(cb, "    mov rdi, r13\n");
    buf_append(cb, "    mov edx, 0x1A4\n");
    buf_append(cb, "    mov eax, 2\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .cf_fail_dst_open\n");
    buf_append(cb, "    mov r15d, eax\n");
    buf_append(cb, ".cf_loop:\n");
    buf_append(cb, "    mov rdi, rbx\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    mov edx, 4096\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .cf_fail_both\n");
    buf_append(cb, "    jz .cf_done\n");
    buf_append(cb, "    mov r8, rax\n");
    buf_append(cb, "    mov r9, rsp\n");
    buf_append(cb, ".cf_write_loop:\n");
    buf_append(cb, "    mov rdi, r15\n");
    buf_append(cb, "    mov rsi, r9\n");
    buf_append(cb, "    mov rdx, r8\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jle .cf_zero_write\n");
    buf_append(cb, "    add r9, rax\n");
    buf_append(cb, "    sub r8, rax\n");
    buf_append(cb, "    jnz .cf_write_loop\n");
    buf_append(cb, "    jmp .cf_loop\n");
    buf_append(cb, ".cf_zero_write:\n");
    buf_append(cb, "    mov rax, -5\n");
    buf_append(cb, "    jmp .cf_fail_both\n");
    buf_append(cb, ".cf_done:\n");
    buf_append(cb, "    mov rdi, rbx\n");
    buf_append(cb, "    mov eax, 3\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    mov rdi, r15\n");
    buf_append(cb, "    mov eax, 3\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    jmp .cf_ret\n");
    buf_append(cb, ".cf_fail_both:\n");
    buf_append(cb, "    mov [rsp + 4096], rax\n");
    buf_append(cb, "    mov rdi, r15\n");
    buf_append(cb, "    mov eax, 3\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jmp .cf_fail_report\n");
    buf_append(cb, ".cf_fail_dst_open:\n");
    buf_append(cb, "    mov [rsp + 4096], rax\n");
    buf_append(cb, "    mov rdi, rbx\n");
    buf_append(cb, "    mov eax, 3\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jmp .cf_fail_report\n");
    buf_append(cb, ".cf_fail_src_open:\n");
    buf_append(cb, "    mov [rsp + 4096], rax\n");
    buf_append(cb, ".cf_fail_report:\n");
    buf_append(cb, "    mov rax, [rsp + 4096]\n");
    buf_append(cb, "    neg rax\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".cf_ret:\n");
    buf_append(cb, "    add rsp, 4112\n");
    buf_append(cb, "    pop r15\n");
    buf_append(cb, "    pop r14\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* GetLastError：返回最近一次目录/文件垫片写入的 Win32 错误码 */
    buf_append(cb, "GetLastError:\n");
    buf_append(cb, "    mov eax, dword [rel __matum_last_error]\n");
    buf_append(cb, "    ret\n");

    /* Sleep(ms) via nanosleep(35)，timespec{tv_sec, tv_nsec} */
    buf_append(cb, "Sleep:\n");
    buf_append(cb, "    test edi, edi\n");
    buf_append(cb, "    jz .lsl_done\n");
    buf_append(cb, "    sub rsp, 16\n");
    buf_append(cb, "    mov eax, edi\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov ecx, 1000\n");
    buf_append(cb, "    div ecx\n");
    buf_append(cb, "    mov [rsp], rax\n");
    buf_append(cb, "    imul rdx, rdx, 1000000\n");
    buf_append(cb, "    mov [rsp + 8], rdx\n");
    buf_append(cb, "    mov rdi, rsp\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    mov eax, 35\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    add rsp, 16\n");
    buf_append(cb, ".lsl_done:\n");
    buf_append(cb, "    ret\n");

    /* GetTickCount：gettimeofday(96) 换算毫秒低 32 位 */
    buf_append(cb, "GetTickCount:\n");
    buf_append(cb, "    sub rsp, 24\n");
    buf_append(cb, "    mov rdi, rsp\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    mov eax, 96\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    js .lgt_fail\n");
    buf_append(cb, "    mov rax, [rsp]\n");
    buf_append(cb, "    imul rax, rax, 1000\n");
    buf_append(cb, "    mov r8, rax\n");
    buf_append(cb, "    mov rax, [rsp + 8]\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov ecx, 1000\n");
    buf_append(cb, "    div rcx\n");
    buf_append(cb, "    add rax, r8\n");
    buf_append(cb, "    add rsp, 24\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".lgt_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    add rsp, 24\n");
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
    buf_append(cb, "__matum_last_error: resd 1\n");
    buf_append(cb, "__matum_env_n: resq 1\n");
    buf_append(cb, "__matum_env_names: resq 32\n");
    buf_append(cb, "__matum_env_vals: resq 32\n");
    buf_append(cb, "__matum_cmdline_init: resb 1\n");
    buf_append(cb, "__matum_cmdline: resb 8192\n");
    buf_append(cb, "__matum_dfind_fd: resq 16\n");
    buf_append(cb, "__matum_dfind_off: resd 16\n");
    buf_append(cb, "__matum_dfind_len: resd 16\n");
    buf_append(cb, "__matum_dfind_base: resq 16\n");
    buf_append(cb, "__matum_dfind_buf: resb 16384\n");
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

/* ABI 表见 backend.c（backend_abi_sysv / backend_abi_win64）。 */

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
    &backend_abi_sysv,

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

/* ============================================================
 * Darwin（macOS x86_64）目标：复用上面的 Tatum 语法/数据段发射器，
 * 仅替换 OS 边界（入口退出、OS I/O、运行时 trailer）。
 * 系统调用约定：rax = 0x2000000 + 类号，进位置位（CF=1）表示失败且 rax=errno。
 * ============================================================ */

/* Darwin 读系统调用失败时 CF=1 且 rax=errno；上层按 Linux 约定 `cmp eax, 1`
 * 判是否读到 1 字节，故失败分支把 eax 清 0（标签全局单调计数，避免重名）。 */
static int g_darwin_read_label = 0;

static void darwin_os_write(CodeBuf *cb, int len_in_place) {
    buf_append(cb, "    mov eax, 0x2000004\n");
    buf_append(cb, "    mov edi, 1\n");
    buf_append(cb, "    mov rsi, rsp\n");
    if (!len_in_place)
        buf_append(cb, "    mov edx, 1\n");
    buf_append(cb, "    syscall\n");
}

static void darwin_os_read(CodeBuf *cb) {
    int id = ++g_darwin_read_label;
    buf_append(cb, "    mov eax, 0x2000003\n");
    buf_append(cb, "    xor edi, edi\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    mov edx, 1\n");
    buf_append(cb, "    syscall\n");
    buf_appendf(cb, "    jnc matum_drd%d\n", id);
    buf_append(cb, "    xor eax, eax\n");
    buf_appendf(cb, "matum_drd%d:\n", id);
}

static void darwin_code_header(CodeBuf *cb, char (*externs)[64], int count,
                               BackendNameFilter need_extern_decl) {
    gas_emit_externs(cb, externs, count, need_extern_decl, 0);
    /* TC-0188 / MAC-08：CreateProcessA 的 Darwin 实现按需调用 libSystem _posix_spawn
     * （未引用时不产生未定义引用，由链接参数 -l system 解析）。 */
    buf_append(cb, "extern _posix_spawn\n");
    /* TC-0210 / BUG-090：STARTF_USESTDHANDLES 管道重定向使用 libSystem file_actions。 */
    buf_append(cb, "extern _posix_spawn_file_actions_init\n");
    buf_append(cb, "extern _posix_spawn_file_actions_adddup2\n");
    buf_append(cb, "extern _posix_spawn_file_actions_destroy\n");
    buf_append(cb, "section .text\n");
    buf_append(cb, "global _start\n");
    buf_append(cb, "global main\n\n");
    buf_append(cb, "_start:\n");
    /* Mach-O 经 LC_MAIN 由 dyld 以函数调用形式进入 _start：argc/argv/envp 在
     * rdi/rsi/rdx（不是 Linux 内核入口的 [rsp] 栈布局）。实测本机 rsp 上是返回
     * 地址，原按 [rsp] 读取会得到垃圾 argc/argv，导致使用命令行参数的产物在
     * 入口即崩溃（TC-0188 实测发现）。 */
    buf_append(cb, "    mov [rel __matum_argc], rdi\n");
    buf_append(cb, "    mov [rel __matum_argv], rsi\n");
    buf_append(cb, "    mov [rel __matum_envp], rdx\n");
    /* Darwin 进程入口 rsp 为 16n+8（与 Linux 入口 16n 不同）：实测本机
     * 入口 rsp&15==8，直接 call main 会让 main 帧 rbp 偏 8 字节，SysV 的
     * 16 字节对齐局部变量（#[align(16)] 等）随之失准。先对齐再调用。 */
    buf_append(cb, "    and rsp, -16\n");
    buf_append(cb, "    xor rbp, rbp\n");
    buf_append(cb, "    call main\n");
    buf_append(cb, "    mov edi, eax\n");
    buf_append(cb, "    mov eax, 0x2000001\n");
    buf_append(cb, "    syscall\n\n");
}

/* Darwin：暂把 BSS 也放进 .data（resb 在 .data 里是文件内零填充）。
 * 原因：tatum-link 当前 Mach-O 写出的 __LINKEDIT vmaddr 只按 __DATA 的
 * filesize 推进，未计入 __bss 的 zerofill 页，__bss 跨页时 __LINKEDIT 与
 * __DATA 虚拟地址重叠，内核以 SIGKILL 拒绝加载（实测 100 字节 bss 无 .data
 * 即触发；跨仓缺陷见 tatum/.ai/inbox/，本仓先规避）。 */
static void darwin_bss_section(CodeBuf *cb) { buf_append(cb, "\nsection .data\n"); }

static void darwin_file_trailer(CodeBuf *cb, int need_src_buf, int need_out_buf,
                                int need_src_name) {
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
    buf_append(cb, "global SetEnvironmentVariableA\n");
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
    buf_append(cb, "global GetTickCount\n");
    buf_append(cb, "global FindFirstFileA\n");
    buf_append(cb, "global FindNextFileA\n");
    buf_append(cb, "global FindClose\n");
    buf_append(cb, "global CreatePipe\n");
    buf_append(cb, "global SetHandleInformation\n");
    buf_append(cb, "global TerminateProcess\n");

    /* 纯用户态内存例程：与 Linux/Darwin 无关，保持与 backend_gas 相同实现。 */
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
    buf_append(cb, "    jbe .dmm_fwd\n");
    buf_append(cb, "    lea rdi, [rdi + rcx - 1]\n");
    buf_append(cb, "    lea rsi, [rsi + rcx - 1]\n");
    buf_append(cb, "    std\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    cld\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dmm_fwd:\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "memcmp:\n");
    buf_append(cb, "    mov rcx, rdx\n");
    buf_append(cb, "    test rcx, rcx\n");
    buf_append(cb, "    jz .dmc_eq\n");
    buf_append(cb, "    repe cmpsb\n");
    buf_append(cb, "    movzx eax, byte [rdi - 1]\n");
    buf_append(cb, "    movzx edx, byte [rsi - 1]\n");
    buf_append(cb, "    sub eax, edx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dmc_eq:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");

    /* Bump allocator via Darwin mmap(197)：1 MiB arena，16 字节头存分配大小。 */
    buf_append(cb, "malloc:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    mov rbx, rdi\n");
    buf_append(cb, "    add rbx, 31\n");
    buf_append(cb, "    and rbx, -16\n");
    buf_append(cb, "    mov rax, [rel __matum_brk_cur]\n");
    buf_append(cb, "    lea rdi, [rax + rbx]\n");
    buf_append(cb, "    cmp rdi, [rel __matum_brk_end]\n");
    buf_append(cb, "    jbe .dma_have\n");
    buf_append(cb, "    mov rsi, rbx\n");
    buf_append(cb, "    cmp rsi, 1048576\n");
    buf_append(cb, "    jae .dma_sz\n");
    buf_append(cb, "    mov rsi, 1048576\n");
    buf_append(cb, ".dma_sz:\n");
    buf_append(cb, "    add rsi, 4095\n");
    buf_append(cb, "    and rsi, -4096\n");
    buf_append(cb, "    xor edi, edi\n");
    buf_append(cb, "    mov edx, 3\n");
    buf_append(cb, "    mov r10d, 0x1002\n");
    buf_append(cb, "    mov r8, -1\n");
    buf_append(cb, "    xor r9d, r9d\n");
    buf_append(cb, "    mov eax, 0x20000C5\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .dma_fail\n");
    buf_append(cb, "    mov [rel __matum_brk_cur], rax\n");
    buf_append(cb, "    lea rdx, [rax + rsi]\n");
    buf_append(cb, "    mov [rel __matum_brk_end], rdx\n");
    buf_append(cb, ".dma_have:\n");
    buf_append(cb, "    mov r8, rax\n");
    buf_append(cb, "    lea rdx, [rax + rbx]\n");
    buf_append(cb, "    mov [rel __matum_brk_cur], rdx\n");
    buf_append(cb, "    sub rbx, 16\n");
    buf_append(cb, "    mov [r8], rbx\n");
    buf_append(cb, "    lea rax, [r8 + 16]\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dma_fail:\n");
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
    buf_append(cb, "    jz .dra_done\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .dra_done\n");
    buf_append(cb, "    mov rcx, [r12 - 16]\n");
    buf_append(cb, "    cmp rcx, rbx\n");
    buf_append(cb, "    jbe .dra_cp\n");
    buf_append(cb, "    mov rcx, rbx\n");
    buf_append(cb, ".dra_cp:\n");
    buf_append(cb, "    mov rdi, rax\n");
    buf_append(cb, "    mov rsi, r12\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, ".dra_done:\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "free:\n");
    buf_append(cb, "    ret\n");

    /* ---- Darwin syscall shims for compiler/ Win32 surface ---- */
    /* GetCommandLineA(): join argv[0..argc-1] with spaces into __matum_cmdline */
    buf_append(cb, "GetCommandLineA:\n");
    buf_append(cb, "    cmp byte [rel __matum_cmdline_init], 0\n");
    buf_append(cb, "    jnz .dgcl_done\n");
    buf_append(cb, "    mov byte [rel __matum_cmdline_init], 1\n");
    buf_append(cb, "    lea rdi, [rel __matum_cmdline]\n");
    buf_append(cb, "    mov r8, [rel __matum_argc]\n");
    buf_append(cb, "    mov r9, [rel __matum_argv]\n");
    buf_append(cb, "    xor r10, r10\n");
    buf_append(cb, ".dgcl_arg:\n");
    buf_append(cb, "    cmp r10, r8\n");
    buf_append(cb, "    jge .dgcl_end\n");
    buf_append(cb, "    test r10, r10\n");
    buf_append(cb, "    jz .dgcl_nosp\n");
    buf_append(cb, "    mov byte [rdi], 32\n");
    buf_append(cb, "    inc rdi\n");
    buf_append(cb, ".dgcl_nosp:\n");
    buf_append(cb, "    mov rsi, [r9 + r10*8]\n");
    buf_append(cb, ".dgcl_cp:\n");
    buf_append(cb, "    mov al, [rsi]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz .dgcl_next\n");
    buf_append(cb, "    mov [rdi], al\n");
    buf_append(cb, "    inc rsi\n");
    buf_append(cb, "    inc rdi\n");
    buf_append(cb, "    jmp .dgcl_cp\n");
    buf_append(cb, ".dgcl_next:\n");
    buf_append(cb, "    inc r10\n");
    buf_append(cb, "    jmp .dgcl_arg\n");
    buf_append(cb, ".dgcl_end:\n");
    buf_append(cb, "    mov byte [rdi], 0\n");
    buf_append(cb, ".dgcl_done:\n");
    buf_append(cb, "    lea rax, [rel __matum_cmdline]\n");
    buf_append(cb, "    ret\n");

    /* GetStdHandle(-10=0, -11=1, -12=2) */
    buf_append(cb, "GetStdHandle:\n");
    buf_append(cb, "    cmp edi, -10\n");
    buf_append(cb, "    je .dgsh_in\n");
    buf_append(cb, "    cmp edi, -12\n");
    buf_append(cb, "    je .dgsh_err\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dgsh_in:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dgsh_err:\n");
    buf_append(cb, "    mov eax, 2\n");
    buf_append(cb, "    ret\n");

    /* CreateFileA(path=rdi, access=esi, ...): GENERIC_WRITE -> O_WRONLY|O_CREAT|O_TRUNC (0x601) */
    buf_append(cb, "CreateFileA:\n");
    buf_append(cb, "    mov eax, esi\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    test eax, 0x40000000\n");
    buf_append(cb, "    jz .dcfa_rd\n");
    buf_append(cb, "    mov esi, 0x601\n");
    buf_append(cb, ".dcfa_rd:\n");
    buf_append(cb, "    mov edx, 0x1A4\n");
    buf_append(cb, "    mov eax, 0x2000005\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jnc .dcfa_ok\n");
    buf_append(cb, "    mov rax, -1\n");
    buf_append(cb, ".dcfa_ok:\n");
    buf_append(cb, "    ret\n");

    /* ReadFile(fd=rdi, buf=rsi, count=edx, &nread=rcx, ov=r8) */
    buf_append(cb, "ReadFile:\n");
    buf_append(cb, "    push rcx\n");
    buf_append(cb, "    mov edx, edx\n");
    buf_append(cb, "    mov eax, 0x2000003\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    pop rcx\n");
    buf_append(cb, "    jc .drf_err\n");
    buf_append(cb, "    test rcx, rcx\n");
    buf_append(cb, "    jz .drf_ok\n");
    buf_append(cb, "    mov dword [rcx], eax\n");
    buf_append(cb, ".drf_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".drf_err:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");

    /* WriteFile(fd=rdi, buf=rsi, count=edx, &nwritten=rcx, ov=r8) */
    buf_append(cb, "WriteFile:\n");
    buf_append(cb, "    push rcx\n");
    buf_append(cb, "    mov edx, edx\n");
    buf_append(cb, "    mov eax, 0x2000004\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    pop rcx\n");
    buf_append(cb, "    jc .dwf_err\n");
    buf_append(cb, "    test rcx, rcx\n");
    buf_append(cb, "    jz .dwf_ok\n");
    buf_append(cb, "    mov dword [rcx], eax\n");
    buf_append(cb, ".dwf_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dwf_err:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");

    /* CloseHandle(fd=rdi) */
    buf_append(cb, "CloseHandle:\n");
    buf_append(cb, "    cmp rdi, 3\n");
    buf_append(cb, "    jl .dch_ok\n");
    buf_append(cb, "    mov eax, 0x2000006\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, ".dch_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");

    /* 共享环境垫片（Get/SetEnvironmentVariableA + __matum_child_envp），见 gas_emit_env_shims */
    gas_emit_env_shims(cb);

    /* CreateProcessA：仅当本单元出现 call CreateProcessA 时发射 libSystem _posix_spawn 实现
     * （raw fork(2) 实测 ENOSYS，raw posix_spawn(244) 与 libc 签名不一致）；否则保持静态
     * 失败桩，使不使用进程创建的 macOS 产物仍为静态 Mach-O。 */
    if (cb->buf && strstr(cb->buf, "call CreateProcessA") != NULL) {
        /* TC-0210 / BUG-090：解析 STARTUPINFOA 的 STARTF_USESTDHANDLES(0x100)，
         * 用 _posix_spawn_file_actions_adddup2 把 si+80/88/96 映射到子进程 0/1/2。 */
        buf_append(cb, "CreateProcessA:\n");
        buf_append(cb, "    push rbx\n");
        buf_append(cb, "    push r12\n");
        buf_append(cb, "    push r13\n");
        buf_append(cb, "    push r14\n");
        buf_append(cb, "    push r15\n");
        buf_append(cb, "    sub rsp, 80\n");
        buf_append(cb, "    mov r12, rsi\n");
        buf_append(cb, "    mov r14, [rsp + 144]\n");
        buf_append(cb, "    mov r13, [rsp + 152]\n");
        buf_append(cb, "    call __matum_child_envp\n");
        buf_append(cb, "    test rax, rax\n");
        buf_append(cb, "    jnz .dcp_have_env\n");
        buf_append(cb, "    mov rax, [rel __matum_envp]\n");
        buf_append(cb, ".dcp_have_env:\n");
        buf_append(cb, "    mov rbx, rax\n");
        buf_append(cb, "    mov qword [rsp], 0\n");
        buf_append(cb, "    xor r15d, r15d\n");
        buf_append(cb, "    test r14, r14\n");
        buf_append(cb, "    jz .dcp_spawn\n");
        buf_append(cb, "    test dword [r14 + 60], 0x100\n");
        buf_append(cb, "    jz .dcp_spawn\n");
        buf_append(cb, "    lea rdi, [rsp]\n");
        buf_append(cb, "    call _posix_spawn_file_actions_init\n");
        buf_append(cb, "    test eax, eax\n");
        buf_append(cb, "    jnz .dcp_fail\n");
        buf_append(cb, "    mov r15d, 1\n");
        buf_append(cb, "    lea rdi, [rsp]\n");
        buf_append(cb, "    mov esi, dword [r14 + 80]\n");
        buf_append(cb, "    xor edx, edx\n");
        buf_append(cb, "    call _posix_spawn_file_actions_adddup2\n");
        buf_append(cb, "    test eax, eax\n");
        buf_append(cb, "    jnz .dcp_fail_fa\n");
        buf_append(cb, "    lea rdi, [rsp]\n");
        buf_append(cb, "    mov esi, dword [r14 + 88]\n");
        buf_append(cb, "    mov edx, 1\n");
        buf_append(cb, "    call _posix_spawn_file_actions_adddup2\n");
        buf_append(cb, "    test eax, eax\n");
        buf_append(cb, "    jnz .dcp_fail_fa\n");
        buf_append(cb, "    lea rdi, [rsp]\n");
        buf_append(cb, "    mov esi, dword [r14 + 96]\n");
        buf_append(cb, "    mov edx, 2\n");
        buf_append(cb, "    call _posix_spawn_file_actions_adddup2\n");
        buf_append(cb, "    test eax, eax\n");
        buf_append(cb, "    jnz .dcp_fail_fa\n");
        buf_append(cb, ".dcp_spawn:\n");
        buf_append(cb, "    lea rax, [rel __sh_path]\n");
        buf_append(cb, "    mov [rsp + 16], rax\n");
        buf_append(cb, "    lea rax, [rel __sh_flag]\n");
        buf_append(cb, "    mov [rsp + 24], rax\n");
        buf_append(cb, "    mov [rsp + 32], r12\n");
        buf_append(cb, "    mov qword [rsp + 40], 0\n");
        buf_append(cb, "    lea rdi, [rsp + 8]\n");
        buf_append(cb, "    lea rsi, [rel __sh_path]\n");
        buf_append(cb, "    lea rdx, [rsp]\n");
        buf_append(cb, "    xor ecx, ecx\n");
        buf_append(cb, "    lea r8, [rsp + 16]\n");
        buf_append(cb, "    mov r9, rbx\n");
        buf_append(cb, "    call _posix_spawn\n");
        buf_append(cb, "    mov r14d, eax\n");
        buf_append(cb, "    test r15d, r15d\n");
        buf_append(cb, "    jz .dcp_no_destroy\n");
        buf_append(cb, "    lea rdi, [rsp]\n");
        buf_append(cb, "    call _posix_spawn_file_actions_destroy\n");
        buf_append(cb, "    mov qword [rsp], 0\n");
        buf_append(cb, ".dcp_no_destroy:\n");
        buf_append(cb, "    test r14d, r14d\n");
        buf_append(cb, "    jnz .dcp_fail\n");
        buf_append(cb, "    test r13, r13\n");
        buf_append(cb, "    jz .dcp_ok\n");
        buf_append(cb, "    mov edx, dword [rsp + 8]\n");
        buf_append(cb, "    mov [r13], rdx\n");
        buf_append(cb, "    mov qword [r13 + 8], 0\n");
        buf_append(cb, ".dcp_ok:\n");
        buf_append(cb, "    mov eax, 1\n");
        buf_append(cb, "    jmp .dcp_ret\n");
        buf_append(cb, ".dcp_fail_fa:\n");
        buf_append(cb, "    lea rdi, [rsp]\n");
        buf_append(cb, "    call _posix_spawn_file_actions_destroy\n");
        buf_append(cb, "    mov qword [rsp], 0\n");
        buf_append(cb, ".dcp_fail:\n");
        buf_append(cb, "    xor eax, eax\n");
        buf_append(cb, ".dcp_ret:\n");
        buf_append(cb, "    add rsp, 80\n");
        buf_append(cb, "    pop r15\n");
        buf_append(cb, "    pop r14\n");
        buf_append(cb, "    pop r13\n");
        buf_append(cb, "    pop r12\n");
        buf_append(cb, "    pop rbx\n");
        buf_append(cb, "    ret\n");
    } else {
        buf_append(cb, "CreateProcessA:\n");
        buf_append(cb, "    xor eax, eax\n");
        buf_append(cb, "    ret\n");
    }

    /* WaitForSingleObject(pid=rdi, ms=esi) via wait4(7) */
    buf_append(cb, "WaitForSingleObject:\n");
    buf_append(cb, "    sub rsp, 16\n");
    buf_append(cb, "    mov dword [rsp], 0\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    xor r10d, r10d\n");
    buf_append(cb, "    mov eax, 0x2000007\n");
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
    buf_append(cb, "    jz .dgec_ok\n");
    buf_append(cb, "    mov dword [rsi], eax\n");
    buf_append(cb, ".dgec_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");

    /* GetFileAttributesA：Darwin struct stat 144 字节，st_mode 在偏移 4（16 位） */
    buf_append(cb, "GetFileAttributesA:\n");
    buf_append(cb, "    sub rsp, 160\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    mov eax, 0x20000BC\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .dgfa_err\n");
    buf_append(cb, "    movzx eax, word [rsp + 4]\n");
    buf_append(cb, "    and eax, 0xF000\n");
    buf_append(cb, "    cmp eax, 0x4000\n");
    buf_append(cb, "    jne .dgfa_file\n");
    buf_append(cb, "    mov eax, 16\n");
    buf_append(cb, "    add rsp, 160\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dgfa_file:\n");
    buf_append(cb, "    mov eax, 128\n");
    buf_append(cb, "    add rsp, 160\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dgfa_err:\n");
    buf_append(cb, "    mov eax, -1\n");
    buf_append(cb, "    add rsp, 160\n");
    buf_append(cb, "    ret\n");

    /* DeleteFileA(unlink 10)，失败记录 errno 到 __matum_last_error */
    buf_append(cb, "DeleteFileA:\n");
    buf_append(cb, "    mov eax, 0x200000A\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jnc .ddfa_ok\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".ddfa_ok:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");

    /* CreateDirectoryA(path=rdi, mode=esi ignored) -> mkdir(path, 0755)；
     * EEXIST(17) 映射为 Win32 ERROR_ALREADY_EXISTS(183)。 */
    buf_append(cb, "CreateDirectoryA:\n");
    buf_append(cb, "    mov esi, 0x1ED\n");
    buf_append(cb, "    mov eax, 0x2000088\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jnc .dcda_ok\n");
    buf_append(cb, "    cmp eax, 17\n");
    buf_append(cb, "    jne .dcda_store\n");
    buf_append(cb, "    mov eax, 183\n");
    buf_append(cb, ".dcda_store:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dcda_ok:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");

    /* RemoveDirectoryA(rmdir 137)；ENOTEMPTY(66) 映射为 Win32 ERROR_DIR_NOT_EMPTY(145)。 */
    buf_append(cb, "RemoveDirectoryA:\n");
    buf_append(cb, "    mov eax, 0x2000089\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jnc .drda_ok\n");
    buf_append(cb, "    cmp eax, 66\n");
    buf_append(cb, "    jne .drda_store\n");
    buf_append(cb, "    mov eax, 145\n");
    buf_append(cb, ".drda_store:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".drda_ok:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");

    /* MoveFileA(old=rdi, new=rsi) -> rename 128 */
    buf_append(cb, "MoveFileA:\n");
    buf_append(cb, "    mov eax, 0x2000080\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jnc .dmva_ok\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dmva_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");

    /* GetCurrentProcessId -> getpid 20 */
    buf_append(cb, "GetCurrentProcessId:\n");
    buf_append(cb, "    mov eax, 0x2000014\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    ret\n");

    /* ===== TC-0208 / BUG-077：Darwin POSIX 垫片（目录枚举/管道/复制/终止） =====
     * 目录枚举：open(5) + getdirentries64(344)，16 槽状态机（__matum_dfind_*），每槽
     * 1024 字节 dirent 缓冲；填充 320 字节 WIN32_FIND_DATAA（attr@0，cFileName@44）。
     * Darwin struct dirent：d_reclen@16、d_namlen@18、d_type@20、d_name@21。 */
    buf_append(cb, "__matum_dfind_fill:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    push r14\n");
    buf_append(cb, "    push r15\n");
    buf_append(cb, "    sub rsp, 16\n");
    buf_append(cb, "    mov r12d, edi\n");
    buf_append(cb, "    mov r13, rsi\n");
    buf_append(cb, "    lea rax, [rel __matum_dfind_fd]\n");
    buf_append(cb, "    mov rdx, [rax + r12*8]\n");
    buf_append(cb, "    test rdx, rdx\n");
    buf_append(cb, "    jz .dff_end\n");
    buf_append(cb, "    mov r14, rdx\n");
    buf_append(cb, ".dff_load:\n");
    buf_append(cb, "    lea rax, [rel __matum_dfind_off]\n");
    buf_append(cb, "    mov eax, dword [rax + r12*4]\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_len]\n");
    buf_append(cb, "    mov ecx, dword [rcx + r12*4]\n");
    buf_append(cb, "    cmp eax, ecx\n");
    buf_append(cb, "    jb .dff_have\n");
    buf_append(cb, "    lea r15, [rel __matum_dfind_buf]\n");
    buf_append(cb, "    mov rdx, r12\n");
    buf_append(cb, "    shl rdx, 10\n");
    buf_append(cb, "    add r15, rdx\n");
    buf_append(cb, "    lea r10, [rel __matum_dfind_base]\n");
    buf_append(cb, "    lea r10, [r10 + r12*8]\n");
    buf_append(cb, "    mov rdi, r14\n");
    buf_append(cb, "    dec rdi\n");
    buf_append(cb, "    mov rsi, r15\n");
    buf_append(cb, "    mov edx, 1024\n");
    buf_append(cb, "    mov eax, 0x2000158\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .dff_end\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .dff_end\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_len]\n");
    buf_append(cb, "    mov dword [rcx + r12*4], eax\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_off]\n");
    buf_append(cb, "    mov dword [rcx + r12*4], 0\n");
    buf_append(cb, "    jmp .dff_load\n");
    buf_append(cb, ".dff_have:\n");
    buf_append(cb, "    lea r15, [rel __matum_dfind_buf]\n");
    buf_append(cb, "    mov rdx, r12\n");
    buf_append(cb, "    shl rdx, 10\n");
    buf_append(cb, "    add r15, rdx\n");
    buf_append(cb, "    lea rbx, [r15 + rax]\n");
    buf_append(cb, "    movzx ecx, word [rbx + 16]\n");
    buf_append(cb, "    add eax, ecx\n");
    buf_append(cb, "    lea rdx, [rel __matum_dfind_off]\n");
    buf_append(cb, "    mov dword [rdx + r12*4], eax\n");
    buf_append(cb, "    movzx ecx, word [rbx + 18]\n");
    buf_append(cb, "    mov r15d, ecx\n");
    buf_append(cb, "    movzx edx, byte [rbx + 20]\n");
    buf_append(cb, "    mov r8d, 0x80\n");
    buf_append(cb, "    cmp edx, 4\n");
    buf_append(cb, "    jne .dff_chk_lnk\n");
    buf_append(cb, "    mov r8d, 0x10\n");
    buf_append(cb, "    jmp .dff_attr_done\n");
    buf_append(cb, ".dff_chk_lnk:\n");
    buf_append(cb, "    cmp edx, 10\n");
    buf_append(cb, "    jne .dff_attr_done\n");
    buf_append(cb, "    mov r8d, 0x400\n");
    buf_append(cb, ".dff_attr_done:\n");
    buf_append(cb, "    mov rdi, r13\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    mov ecx, 320\n");
    buf_append(cb, "    rep stosb\n");
    buf_append(cb, "    mov dword [r13], r8d\n");
    buf_append(cb, "    mov ecx, r15d\n");
    buf_append(cb, "    cmp ecx, 259\n");
    buf_append(cb, "    jbe .dff_cp\n");
    buf_append(cb, "    mov ecx, 259\n");
    buf_append(cb, ".dff_cp:\n");
    buf_append(cb, "    lea rsi, [rbx + 21]\n");
    buf_append(cb, "    lea rdi, [r13 + 44]\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    mov byte [rdi], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    jmp .dff_ret\n");
    buf_append(cb, ".dff_end:\n");
    buf_append(cb, "    mov rdi, r13\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    mov ecx, 320\n");
    buf_append(cb, "    rep stosb\n");
    buf_append(cb, "    mov dword [r13], 0\n");
    buf_append(cb, "    mov byte [r13 + 44], 46\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".dff_ret:\n");
    buf_append(cb, "    add rsp, 16\n");
    buf_append(cb, "    pop r15\n");
    buf_append(cb, "    pop r14\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* FindFirstFileA(pattern=rdi, out=rsi) -> slot+1 / -1 */
    buf_append(cb, "FindFirstFileA:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    push r14\n");
    buf_append(cb, "    push r15\n");
    buf_append(cb, "    sub rsp, 1040\n");
    buf_append(cb, "    mov r12, rdi\n");
    buf_append(cb, "    mov r13, rsi\n");
    buf_append(cb, "    xor r14d, r14d\n");
    buf_append(cb, ".ffa_len:\n");
    buf_append(cb, "    mov al, byte [r12 + r14]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz .ffa_copy\n");
    buf_append(cb, "    inc r14d\n");
    buf_append(cb, "    cmp r14d, 1019\n");
    buf_append(cb, "    jb .ffa_len\n");
    buf_append(cb, ".ffa_copy:\n");
    buf_append(cb, "    mov rdi, rsp\n");
    buf_append(cb, "    mov rsi, r12\n");
    buf_append(cb, "    mov ecx, r14d\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    mov byte [rsp + r14], 0\n");
    buf_append(cb, ".ffa_strip_star:\n");
    buf_append(cb, "    test r14d, r14d\n");
    buf_append(cb, "    jz .ffa_strip_sep\n");
    buf_append(cb, "    lea rdx, [rsp + r14 - 1]\n");
    buf_append(cb, "    cmp byte [rdx], 42\n");
    buf_append(cb, "    jne .ffa_strip_sep\n");
    buf_append(cb, "    dec r14d\n");
    buf_append(cb, "    jmp .ffa_strip_star\n");
    buf_append(cb, ".ffa_strip_sep:\n");
    buf_append(cb, "    cmp r14d, 1\n");
    buf_append(cb, "    jbe .ffa_done_strip\n");
    buf_append(cb, "    lea rdx, [rsp + r14 - 1]\n");
    buf_append(cb, "    mov al, byte [rdx]\n");
    buf_append(cb, "    cmp al, 47\n");
    buf_append(cb, "    je .ffa_drop\n");
    buf_append(cb, "    cmp al, 92\n");
    buf_append(cb, "    jne .ffa_done_strip\n");
    buf_append(cb, ".ffa_drop:\n");
    buf_append(cb, "    dec r14d\n");
    buf_append(cb, "    jmp .ffa_strip_sep\n");
    buf_append(cb, ".ffa_done_strip:\n");
    buf_append(cb, "    mov byte [rsp + r14], 0\n");
    buf_append(cb, "    xor r15d, r15d\n");
    buf_append(cb, "    lea rax, [rel __matum_dfind_fd]\n");
    buf_append(cb, ".ffa_slot:\n");
    buf_append(cb, "    cmp r15d, 16\n");
    buf_append(cb, "    jae .ffa_fail\n");
    buf_append(cb, "    cmp qword [rax + r15*8], 0\n");
    buf_append(cb, "    je .ffa_got\n");
    buf_append(cb, "    inc r15d\n");
    buf_append(cb, "    jmp .ffa_slot\n");
    buf_append(cb, ".ffa_got:\n");
    buf_append(cb, "    mov rdi, rsp\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov eax, 0x2000005\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .ffa_open_fail\n");
    buf_append(cb, "    inc eax\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_fd]\n");
    buf_append(cb, "    mov [rcx + r15*8], rax\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_off]\n");
    buf_append(cb, "    mov dword [rcx + r15*4], 0\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_len]\n");
    buf_append(cb, "    mov dword [rcx + r15*4], 0\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_base]\n");
    buf_append(cb, "    mov qword [rcx + r15*8], 0\n");
    buf_append(cb, "    mov rdi, r15\n");
    buf_append(cb, "    mov rsi, r13\n");
    buf_append(cb, "    call __matum_dfind_fill\n");
    buf_append(cb, "    mov eax, r15d\n");
    buf_append(cb, "    inc eax\n");
    buf_append(cb, "    jmp .ffa_ret\n");
    buf_append(cb, ".ffa_open_fail:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, ".ffa_fail:\n");
    buf_append(cb, "    mov rax, -1\n");
    buf_append(cb, ".ffa_ret:\n");
    buf_append(cb, "    add rsp, 1040\n");
    buf_append(cb, "    pop r15\n");
    buf_append(cb, "    pop r14\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* FindNextFileA(handle=rdi, out=rsi) -> 1 / 0 */
    buf_append(cb, "FindNextFileA:\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    mov r12, rsi\n");
    buf_append(cb, "    mov eax, edi\n");
    buf_append(cb, "    dec eax\n");
    buf_append(cb, "    cmp eax, 16\n");
    buf_append(cb, "    jae .fna_fail\n");
    buf_append(cb, "    mov rdi, rax\n");
    buf_append(cb, "    mov rsi, r12\n");
    buf_append(cb, "    call __matum_dfind_fill\n");
    buf_append(cb, "    jmp .fna_ret\n");
    buf_append(cb, ".fna_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".fna_ret:\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    ret\n");

    /* FindClose(handle=rdi) -> close(fd)，清槽，返回 1 / 0 */
    buf_append(cb, "FindClose:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    mov eax, edi\n");
    buf_append(cb, "    dec eax\n");
    buf_append(cb, "    cmp eax, 16\n");
    buf_append(cb, "    jae .fcl_fail\n");
    buf_append(cb, "    mov rbx, rax\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_fd]\n");
    buf_append(cb, "    mov rdx, [rcx + rbx*8]\n");
    buf_append(cb, "    test rdx, rdx\n");
    buf_append(cb, "    jz .fcl_fail\n");
    buf_append(cb, "    mov rdi, rdx\n");
    buf_append(cb, "    dec rdi\n");
    buf_append(cb, "    mov eax, 0x2000006\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    lea rcx, [rel __matum_dfind_fd]\n");
    buf_append(cb, "    mov qword [rcx + rbx*8], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    jmp .fcl_ret\n");
    buf_append(cb, ".fcl_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".fcl_ret:\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* CreatePipe(phRead=rdi, phWrite=rsi) -> pipe(42) 双返回值（rax=读端，rdx=写端） */
    buf_append(cb, "CreatePipe:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    sub rsp, 16\n");
    buf_append(cb, "    test rdi, rdi\n");
    buf_append(cb, "    jz .cpipe_fail\n");
    buf_append(cb, "    test rsi, rsi\n");
    buf_append(cb, "    jz .cpipe_fail\n");
    buf_append(cb, "    mov r12, rdi\n");
    buf_append(cb, "    mov r13, rsi\n");
    buf_append(cb, "    mov eax, 0x200002A\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .cpipe_err\n");
    buf_append(cb, "    mov [r12], rax\n");
    buf_append(cb, "    mov [r13], rdx\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    jmp .cpipe_ret\n");
    buf_append(cb, ".cpipe_err:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, ".cpipe_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".cpipe_ret:\n");
    buf_append(cb, "    add rsp, 16\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* SetHandleInformation(handle=rdi, mask=esi, flags=edx) -> fcntl(92) 映射
     * HANDLE_FLAG_INHERIT(1) <-> FD_CLOEXEC(1)（互逆） */
    buf_append(cb, "SetHandleInformation:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    test esi, 1\n");
    buf_append(cb, "    jz .shi_ok\n");
    buf_append(cb, "    mov rbx, rdx\n");
    buf_append(cb, "    mov esi, 1\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov eax, 0x200005C\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .shi_err\n");
    buf_append(cb, "    test ebx, 1\n");
    buf_append(cb, "    jz .shi_set\n");
    buf_append(cb, "    and eax, 0xFFFFFFFE\n");
    buf_append(cb, "    jmp .shi_setfd\n");
    buf_append(cb, ".shi_set:\n");
    buf_append(cb, "    or eax, 1\n");
    buf_append(cb, ".shi_setfd:\n");
    buf_append(cb, "    mov edx, eax\n");
    buf_append(cb, "    mov esi, 2\n");
    buf_append(cb, "    mov eax, 0x200005C\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .shi_err\n");
    buf_append(cb, ".shi_ok:\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".shi_err:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* TerminateProcess(pid=rdi, exit_code=esi ignored) -> kill(pid, SIGKILL=9) */
    buf_append(cb, "TerminateProcess:\n");
    buf_append(cb, "    mov esi, 9\n");
    buf_append(cb, "    mov eax, 0x2000025\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .tproc_err\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".tproc_err:\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    ret\n");

    /* CopyFileA(src=rdi, dst=rsi, failIfExists=edx) -> 4096 字节分块拷贝；
     * Darwin O_WRONLY|O_CREAT|O_TRUNC=0x601，O_EXCL=0x800，mode 0644。 */
    buf_append(cb, "CopyFileA:\n");
    buf_append(cb, "    push rbx\n");
    buf_append(cb, "    push r12\n");
    buf_append(cb, "    push r13\n");
    buf_append(cb, "    push r14\n");
    buf_append(cb, "    push r15\n");
    buf_append(cb, "    sub rsp, 4112\n");
    buf_append(cb, "    mov r12, rdi\n");
    buf_append(cb, "    mov r13, rsi\n");
    buf_append(cb, "    mov r14d, edx\n");
    buf_append(cb, "    mov rdi, r12\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov eax, 0x2000005\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .cf_fail_src_open\n");
    buf_append(cb, "    mov ebx, eax\n");
    buf_append(cb, "    mov esi, 0x601\n");
    buf_append(cb, "    test r14d, r14d\n");
    buf_append(cb, "    jz .cf_open_dst\n");
    buf_append(cb, "    or esi, 0x800\n");
    buf_append(cb, ".cf_open_dst:\n");
    buf_append(cb, "    mov rdi, r13\n");
    buf_append(cb, "    mov edx, 0x1A4\n");
    buf_append(cb, "    mov eax, 0x2000005\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .cf_fail_dst_open\n");
    buf_append(cb, "    mov r15d, eax\n");
    buf_append(cb, ".cf_loop:\n");
    buf_append(cb, "    mov rdi, rbx\n");
    buf_append(cb, "    mov rsi, rsp\n");
    buf_append(cb, "    mov edx, 4096\n");
    buf_append(cb, "    mov eax, 0x2000003\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .cf_fail_both\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .cf_done\n");
    buf_append(cb, "    mov r8, rax\n");
    buf_append(cb, "    mov r9, rsp\n");
    buf_append(cb, ".cf_write_loop:\n");
    buf_append(cb, "    mov rdi, r15\n");
    buf_append(cb, "    mov rsi, r9\n");
    buf_append(cb, "    mov rdx, r8\n");
    buf_append(cb, "    mov eax, 0x2000004\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .cf_fail_both\n");
    buf_append(cb, "    test rax, rax\n");
    buf_append(cb, "    jz .cf_zero_write\n");
    buf_append(cb, "    add r9, rax\n");
    buf_append(cb, "    sub r8, rax\n");
    buf_append(cb, "    jnz .cf_write_loop\n");
    buf_append(cb, "    jmp .cf_loop\n");
    buf_append(cb, ".cf_zero_write:\n");
    buf_append(cb, "    mov eax, 5\n");
    buf_append(cb, "    jmp .cf_fail_both_rax\n");
    buf_append(cb, ".cf_done:\n");
    buf_append(cb, "    mov rdi, rbx\n");
    buf_append(cb, "    mov eax, 0x2000006\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    mov rdi, r15\n");
    buf_append(cb, "    mov eax, 0x2000006\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], 0\n");
    buf_append(cb, "    mov eax, 1\n");
    buf_append(cb, "    jmp .cf_ret\n");
    buf_append(cb, ".cf_fail_both:\n");
    buf_append(cb, ".cf_fail_both_rax:\n");
    buf_append(cb, "    mov dword [rsp + 4096], eax\n");
    buf_append(cb, "    mov rdi, r15\n");
    buf_append(cb, "    mov eax, 0x2000006\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jmp .cf_fail_report\n");
    buf_append(cb, ".cf_fail_dst_open:\n");
    buf_append(cb, "    mov dword [rsp + 4096], eax\n");
    buf_append(cb, "    mov rdi, rbx\n");
    buf_append(cb, "    mov eax, 0x2000006\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jmp .cf_fail_report\n");
    buf_append(cb, ".cf_fail_src_open:\n");
    buf_append(cb, "    mov dword [rsp + 4096], eax\n");
    buf_append(cb, ".cf_fail_report:\n");
    buf_append(cb, "    mov eax, dword [rsp + 4096]\n");
    buf_append(cb, "    mov dword [rel __matum_last_error], eax\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, ".cf_ret:\n");
    buf_append(cb, "    add rsp, 4112\n");
    buf_append(cb, "    pop r15\n");
    buf_append(cb, "    pop r14\n");
    buf_append(cb, "    pop r13\n");
    buf_append(cb, "    pop r12\n");
    buf_append(cb, "    pop rbx\n");
    buf_append(cb, "    ret\n");

    /* GetLastError：返回最近一次目录/文件垫片写入的 Win32 错误码 */
    buf_append(cb, "GetLastError:\n");
    buf_append(cb, "    mov eax, dword [rel __matum_last_error]\n");
    buf_append(cb, "    ret\n");

    /* Sleep(ms) via select(93, 0, 0, 0, &timeval)（Darwin timeval{tv_sec, tv_usec}） */
    buf_append(cb, "Sleep:\n");
    buf_append(cb, "    test edi, edi\n");
    buf_append(cb, "    jz .dsl_done\n");
    buf_append(cb, "    sub rsp, 16\n");
    buf_append(cb, "    mov eax, edi\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov ecx, 1000\n");
    buf_append(cb, "    div ecx\n");
    buf_append(cb, "    mov [rsp], rax\n");
    buf_append(cb, "    imul edx, edx, 1000\n");
    buf_append(cb, "    mov [rsp + 8], rdx\n");
    buf_append(cb, "    xor edi, edi\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    xor r10d, r10d\n");
    buf_append(cb, "    mov r8, rsp\n");
    buf_append(cb, "    mov eax, 0x200005D\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    add rsp, 16\n");
    buf_append(cb, ".dsl_done:\n");
    buf_append(cb, "    ret\n");

    /* GetTickCount：gettimeofday(116) 换算毫秒低 32 位 */
    buf_append(cb, "GetTickCount:\n");
    buf_append(cb, "    sub rsp, 24\n");
    buf_append(cb, "    mov rdi, rsp\n");
    buf_append(cb, "    xor esi, esi\n");
    buf_append(cb, "    mov eax, 0x2000074\n");
    buf_append(cb, "    syscall\n");
    buf_append(cb, "    jc .dgt_fail\n");
    buf_append(cb, "    mov rax, [rsp]\n");
    buf_append(cb, "    imul rax, rax, 1000\n");
    buf_append(cb, "    mov r8, rax\n");
    buf_append(cb, "    mov ecx, [rsp + 8]\n");
    buf_append(cb, "    mov rax, rcx\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov ecx, 1000\n");
    buf_append(cb, "    div rcx\n");
    buf_append(cb, "    add rax, r8\n");
    buf_append(cb, "    add rsp, 24\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, ".dgt_fail:\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    add rsp, 24\n");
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
        buf_append(cb, "    jl .drfa_none\n");
        buf_append(cb, "    mov rbx, [rel __matum_argv]\n");
        buf_append(cb, "    mov rbx, [rbx + 8]\n");
        buf_append(cb, "    test rbx, rbx\n");
        buf_append(cb, "    jz .drfa_none\n");
        buf_append(cb, "    mov r11, rbx\n");
        buf_append(cb, "    lea r10, [rel src_name]\n");
        buf_append(cb, ".drfa_cp:\n");
        buf_append(cb, "    movzx eax, byte [r11]\n");
        buf_append(cb, "    mov byte [r10], al\n");
        buf_append(cb, "    inc r11\n");
        buf_append(cb, "    inc r10\n");
        buf_append(cb, "    test eax, eax\n");
        buf_append(cb, "    jnz .drfa_cp\n");
        buf_append(cb, "    mov rdi, rbx\n");
        buf_append(cb, "    xor esi, esi\n");
        buf_append(cb, "    xor edx, edx\n");
        buf_append(cb, "    mov eax, 0x2000005\n");
        buf_append(cb, "    syscall\n");
        buf_append(cb, "    jc .drfa_none\n");
        buf_append(cb, "    mov r12, rax\n");
        buf_append(cb, "    xor r13d, r13d\n");
        buf_append(cb, ".drfa_loop:\n");
        buf_append(cb, "    mov rdi, r12\n");
        buf_append(cb, "    lea rsi, [rsp]\n");
        buf_append(cb, "    mov edx, 1\n");
        buf_append(cb, "    mov eax, 0x2000003\n");
        buf_append(cb, "    syscall\n");
        buf_append(cb, "    jc .drfa_done\n");
        buf_append(cb, "    cmp rax, 1\n");
        buf_append(cb, "    jne .drfa_done\n");
        buf_append(cb, "    movzx eax, byte [rsp]\n");
        buf_append(cb, "    lea rdx, [rel src_buf]\n");
        buf_append(cb, "    mov byte [rdx + r13], al\n");
        buf_append(cb, "    inc r13d\n");
        buf_append(cb, "    cmp r13d, 131072\n");
        buf_append(cb, "    jl .drfa_loop\n");
        buf_append(cb, ".drfa_done:\n");
        buf_append(cb, "    mov dword [rel src_len], r13d\n");
        buf_append(cb, "    mov rdi, r12\n");
        buf_append(cb, "    mov eax, 0x2000006\n");
        buf_append(cb, "    syscall\n");
        buf_append(cb, "    mov eax, r13d\n");
        buf_append(cb, "    jmp .drfa_ret\n");
        buf_append(cb, ".drfa_none:\n");
        buf_append(cb, "    mov eax, -1\n");
        buf_append(cb, ".drfa_ret:\n");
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
    /* 仍在 .data 内（见 darwin_bss_section 注释：规避 tatum-link __bss 跨页重叠）。 */
    buf_append(cb, "__matum_brk_cur: resq 1\n");
    buf_append(cb, "__matum_brk_end: resq 1\n");
    buf_append(cb, "__matum_argc: resq 1\n");
    buf_append(cb, "__matum_argv: resq 1\n");
    buf_append(cb, "__matum_envp: resq 1\n");
    buf_append(cb, "__matum_last_exit: resd 1\n");
    buf_append(cb, "__matum_last_error: resd 1\n");
    buf_append(cb, "__matum_env_n: resq 1\n");
    buf_append(cb, "__matum_env_names: resq 32\n");
    buf_append(cb, "__matum_env_vals: resq 32\n");
    buf_append(cb, "__matum_cmdline_init: resb 1\n");
    buf_append(cb, "__matum_cmdline: resb 8192\n");
    buf_append(cb, "__matum_dfind_fd: resq 16\n");
    buf_append(cb, "__matum_dfind_off: resd 16\n");
    buf_append(cb, "__matum_dfind_len: resd 16\n");
    buf_append(cb, "__matum_dfind_base: resq 16\n");
    buf_append(cb, "__matum_dfind_buf: resb 16384\n");
}

const Backend backend_darwin = {
    "x86_64-darwin-tatum",
    &backend_abi_sysv,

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

    darwin_os_write,
    darwin_os_read,

    gas_file_header,
    darwin_code_header,
    gas_func_label,
    gas_func_end,
    darwin_file_trailer,

    gas_rodata_section,
    gas_data_section,
    darwin_bss_section,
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
