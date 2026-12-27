#include "backend.h"
#include "x64_common.h"
#include <stdio.h>
#include <string.h>

/* ============================================================
 * Windows x64 MASM 后端
 * 汇编器：ml64；调用约定：Microsoft x64（rcx/rdx/r8/r9 + 32 字节影子空间）
 * ============================================================ */

/* ---- 命名 ---- */

/* masm 下给用户函数加前缀，避免 add/sub 等与 MASM 指令重名 */
/* 堆钩子保留符号（ADR-0027）：不参与 matum_fn_ 名字改编。 */
static int masm_is_heap_hook(const char *name) {
    return strcmp(name, "malloc") == 0 || strcmp(name, "realloc") == 0 || strcmp(name, "free") == 0;
}

static void masm_mangle_func(const char *name, int is_user_func, int overloaded, int overload_index,
                             int is_plain_extern, char *out, size_t out_size) {
    if (strcmp(name, "main") != 0 && is_user_func && !masm_is_heap_hook(name)) {
        if (overloaded)
            snprintf(out, out_size, "matum_fn_%s__ov%d", name, overload_index);
        else
            snprintf(out, out_size, "matum_fn_%s", name);
    } else if (overloaded && !is_plain_extern) {
        snprintf(out, out_size, "%s__ov%d", name, overload_index);
    } else {
        snprintf(out, out_size, "%s", name);
    }
}

static void masm_mangle_global(const char *name, char *out, size_t out_size) {
    snprintf(out, out_size, "matum_g_%s", name);
}

/* ---- 指令级发射 ---- */

static void masm_symbol_lea(CodeBuf *cb, const char *reg, const char *sym) {
    buf_appendf(cb, "    lea %s, %s\n", reg, sym);
}

static void masm_load_global(CodeBuf *cb, const char *sym, VarType type) {
    masm_symbol_lea(cb, "rdx", sym);
    if (is_128bit_type(type)) {
        buf_append(cb, "    mov rax, qword ptr [rdx]\n    mov rdx, qword ptr [rdx + 8]\n");
        return;
    }
    if (is_64bit_type(type))
        buf_append(cb, "    mov rax, qword ptr [rdx]\n");
    else if (is_1byte_type(type) || is_2byte_type(type))
        emit_load_narrow_typed(cb, type, "[rdx]");
    else
        buf_append(cb, "    mov eax, dword ptr [rdx]\n");
}

static void masm_store_global(CodeBuf *cb, const char *sym, VarType type) {
    if (is_128bit_type(type)) {
        masm_symbol_lea(cb, "r11", sym);
        buf_append(cb, "    mov qword ptr [r11], rax\n    mov qword ptr [r11 + 8], rdx\n");
        return;
    }
    masm_symbol_lea(cb, "rdx", sym);
    if (is_64bit_type(type))
        buf_append(cb, "    mov qword ptr [rdx], rax\n");
    else if (is_1byte_type(type))
        buf_append(cb, "    mov byte ptr [rdx], al\n");
    else if (is_2byte_type(type))
        buf_append(cb, "    mov word ptr [rdx], ax\n");
    else
        buf_append(cb, "    mov dword ptr [rdx], eax\n");
}

static void masm_load_global_string(CodeBuf *cb, const char *sym) {
    masm_symbol_lea(cb, "rdx", sym);
    buf_append(cb, "    mov rax, qword ptr [rdx]\n");
    buf_append(cb, "    mov rdx, qword ptr [rdx + 8]\n");
}

static void masm_store_global_string(CodeBuf *cb, const char *sym) {
    masm_symbol_lea(cb, "r8", sym);
    buf_append(cb, "    mov qword ptr [r8], rax\n");
    buf_append(cb, "    mov qword ptr [r8 + 8], rdx\n");
}

static void masm_load_global_string_ptr(CodeBuf *cb, const char *sym) {
    masm_symbol_lea(cb, "rdx", sym);
    buf_append(cb, "    mov rdx, qword ptr [rdx]\n");
}

static void masm_load_global_float(CodeBuf *cb, const char *sym, int is_f64) {
    masm_symbol_lea(cb, "rax", sym);
    if (is_f64)
        buf_append(cb, "    movsd xmm0, qword ptr [rax]\n");
    else
        buf_append(cb, "    movss xmm0, dword ptr [rax]\n");
}

static void masm_store_global_float(CodeBuf *cb, const char *sym, int is_f64) {
    masm_symbol_lea(cb, "rax", sym);
    if (is_f64)
        buf_append(cb, "    movsd qword ptr [rax], xmm0\n");
    else
        buf_append(cb, "    movss dword ptr [rax], xmm0\n");
}

static void masm_load_float_literal(CodeBuf *cb, const char *label, int is_f64) {
    if (is_f64)
        buf_appendf(cb, "    movsd xmm0, qword ptr [%s]\n", label);
    else
        buf_appendf(cb, "    movss xmm0, dword ptr [%s]\n", label);
}

/* ---- OS I/O 原语：GetStdHandle + WriteFile/ReadFile（kernel32.dll，TC-0039） ---- */

static void masm_os_write(CodeBuf *cb, int len_in_place) {
    /* 调用方帧布局（io_frame_size = 64, io_buf_offset = 48）：
     * [rsp + 32] = QWORD lpOverlapped (0)
     * [rsp + 40] = DWORD bytesWritten
     * [rsp + 44] = DWORD savedLen（len_in_place=1 时暂存 r8d）
     * [rsp + 48..51] = 输出字节缓冲 */
    if (len_in_place)
        buf_append(cb, "    mov dword ptr [rsp + 44], r8d\n");
    buf_append(cb, "    mov ecx, -11\n");
    buf_append(cb, "    call GetStdHandle\n");
    buf_append(cb, "    mov rcx, rax\n");
    buf_append(cb, "    lea rdx, [rsp + 48]\n");
    if (len_in_place)
        buf_append(cb, "    mov r8d, dword ptr [rsp + 44]\n");
    else
        buf_append(cb, "    mov r8d, 1\n");
    buf_append(cb, "    lea r9, [rsp + 40]\n");
    buf_append(cb, "    mov qword ptr [rsp + 32], 0\n");
    buf_append(cb, "    call WriteFile\n");
}

static void masm_os_read(CodeBuf *cb) {
    buf_append(cb, "    mov ecx, -10\n");
    buf_append(cb, "    call GetStdHandle\n");
    buf_append(cb, "    mov rcx, rax\n");
    buf_append(cb, "    lea rdx, [rsp + 48]\n");
    buf_append(cb, "    mov r8d, 1\n");
    buf_append(cb, "    lea r9, [rsp + 40]\n");
    buf_append(cb, "    mov qword ptr [rsp + 32], 0\n");
    buf_append(cb, "    call ReadFile\n");
    buf_append(cb, "    test eax, eax\n");
    buf_append(cb, "    cmovnz eax, dword ptr [rsp + 40]\n");
}

/* ---- 程序结构 ---- */

static void masm_file_header(CodeBuf *cb) { (void)cb; }

static int is_masm_local_runtime(const char *name) {
    return strcmp(name, "malloc") == 0 || strcmp(name, "realloc") == 0 ||
           strcmp(name, "free") == 0 || strcmp(name, "memcpy") == 0 ||
           strcmp(name, "memmove") == 0 || strcmp(name, "memset") == 0 ||
           strcmp(name, "memcmp") == 0 || strcmp(name, "read_file_arg") == 0;
}

static void masm_emit_externs(CodeBuf *cb, char (*externs)[64], int count,
                              BackendNameFilter need_extern_decl, int is_library) {
    for (int i = 0; i < count; i++) {
        if ((is_library || !is_masm_local_runtime(externs[i])) && need_extern_decl(externs[i]))
            buf_appendf(cb, "EXTERN %s:PROC\n", externs[i]);
    }
}

static void masm_library_code_header(CodeBuf *cb, char (*externs)[64], int count,
                                     BackendNameFilter need_extern_decl) {
    masm_emit_externs(cb, externs, count, need_extern_decl, 1);
    buf_append(cb, "    .code\n\n");
}

static void masm_library_trailer(CodeBuf *cb) { buf_append(cb, "\nEND\n"); }

static void masm_extern_data(CodeBuf *cb, const char *sym, int size) {
    const char *kind = "BYTE";
    if (size == 1)
        kind = "BYTE";
    else if (size == 2)
        kind = "WORD";
    else if (size == 4)
        kind = "DWORD";
    else if (size == 8)
        kind = "QWORD";
    buf_appendf(cb, "EXTERN %s:%s\n", sym, kind);
}

static void masm_code_header(CodeBuf *cb, char (*externs)[64], int count,
                             BackendNameFilter need_extern_decl) {
    masm_emit_externs(cb, externs, count, need_extern_decl, 0);
    buf_append(cb, "PUBLIC main\n");
    buf_append(cb, "PUBLIC matum_start\n");
    buf_append(cb, "    .code\n\n");
    buf_append(cb, "matum_start PROC\n");
    buf_append(cb, "    sub rsp, 40\n");
    buf_append(cb, "    call main\n");
    buf_append(cb, "    mov ecx, eax\n");
    buf_append(cb, "    call ExitProcess\n");
    buf_append(cb, "matum_start ENDP\n\n");
    buf_append(cb, "malloc PROC\n");
    buf_append(cb, "    sub rsp, 56\n");
    buf_append(cb, "    mov [rsp+40], rcx\n");
    buf_append(cb, "    call GetProcessHeap\n");
    buf_append(cb, "    mov rcx, rax\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov r8, [rsp+40]\n");
    buf_append(cb, "    call HeapAlloc\n");
    buf_append(cb, "    add rsp, 56\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "malloc ENDP\n\n");
    buf_append(cb, "realloc PROC\n");
    buf_append(cb, "    test rcx, rcx\n");
    buf_append(cb, "    jnz matum_realloc_nonnull\n");
    buf_append(cb, "    mov rcx, rdx\n");
    buf_append(cb, "    jmp malloc\n");
    buf_append(cb, "matum_realloc_nonnull:\n");
    buf_append(cb, "    sub rsp, 56\n");
    buf_append(cb, "    mov [rsp+40], rcx\n");
    buf_append(cb, "    mov [rsp+48], rdx\n");
    buf_append(cb, "    call GetProcessHeap\n");
    buf_append(cb, "    mov rcx, rax\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov r8, [rsp+40]\n");
    buf_append(cb, "    mov r9, [rsp+48]\n");
    buf_append(cb, "    call HeapReAlloc\n");
    buf_append(cb, "    add rsp, 56\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "realloc ENDP\n\n");
    buf_append(cb, "free PROC\n");
    buf_append(cb, "    test rcx, rcx\n");
    buf_append(cb, "    jz matum_free_done\n");
    buf_append(cb, "    sub rsp, 56\n");
    buf_append(cb, "    mov [rsp+40], rcx\n");
    buf_append(cb, "    call GetProcessHeap\n");
    buf_append(cb, "    mov rcx, rax\n");
    buf_append(cb, "    xor edx, edx\n");
    buf_append(cb, "    mov r8, [rsp+40]\n");
    buf_append(cb, "    call HeapFree\n");
    buf_append(cb, "    add rsp, 56\n");
    buf_append(cb, "matum_free_done:\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "free ENDP\n\n");
    buf_append(cb, "memcpy PROC\n");
    buf_append(cb, "    mov rax, rcx\n");
    buf_append(cb, "    push rdi\n");
    buf_append(cb, "    push rsi\n");
    buf_append(cb, "    mov rdi, rcx\n");
    buf_append(cb, "    mov rsi, rdx\n");
    buf_append(cb, "    mov rcx, r8\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    pop rsi\n");
    buf_append(cb, "    pop rdi\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "memcpy ENDP\n\n");
    buf_append(cb, "memmove PROC\n");
    buf_append(cb, "    mov rax, rcx\n");
    buf_append(cb, "    test r8, r8\n");
    buf_append(cb, "    jz matum_mm_ret\n");
    buf_append(cb, "    cmp rcx, rdx\n");
    buf_append(cb, "    je matum_mm_ret\n");
    buf_append(cb, "    push rdi\n");
    buf_append(cb, "    push rsi\n");
    buf_append(cb, "    mov rdi, rcx\n");
    buf_append(cb, "    mov rsi, rdx\n");
    buf_append(cb, "    mov rcx, r8\n");
    buf_append(cb, "    jb matum_mm_fwd\n");
    buf_append(cb, "    lea rdi, [rdi + rcx - 1]\n");
    buf_append(cb, "    lea rsi, [rsi + rcx - 1]\n");
    buf_append(cb, "    std\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "    cld\n");
    buf_append(cb, "    jmp matum_mm_done\n");
    buf_append(cb, "matum_mm_fwd:\n");
    buf_append(cb, "    rep movsb\n");
    buf_append(cb, "matum_mm_done:\n");
    buf_append(cb, "    pop rsi\n");
    buf_append(cb, "    pop rdi\n");
    buf_append(cb, "matum_mm_ret:\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "memmove ENDP\n\n");
    buf_append(cb, "memset PROC\n");
    buf_append(cb, "    mov r9, rcx\n");
    buf_append(cb, "    push rdi\n");
    buf_append(cb, "    mov rdi, rcx\n");
    buf_append(cb, "    mov eax, edx\n");
    buf_append(cb, "    mov rcx, r8\n");
    buf_append(cb, "    rep stosb\n");
    buf_append(cb, "    pop rdi\n");
    buf_append(cb, "    mov rax, r9\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "memset ENDP\n\n");
    buf_append(cb, "memcmp PROC\n");
    buf_append(cb, "    xor eax, eax\n");
    buf_append(cb, "    test r8, r8\n");
    buf_append(cb, "    jz matum_mc_ret\n");
    buf_append(cb, "    push rdi\n");
    buf_append(cb, "    push rsi\n");
    buf_append(cb, "    mov rsi, rcx\n");
    buf_append(cb, "    mov rdi, rdx\n");
    buf_append(cb, "    mov rcx, r8\n");
    buf_append(cb, "    repe cmpsb\n");
    buf_append(cb, "    je matum_mc_done\n");
    buf_append(cb, "    movzx eax, byte ptr [rsi - 1]\n");
    buf_append(cb, "    movzx edx, byte ptr [rdi - 1]\n");
    buf_append(cb, "    sub eax, edx\n");
    buf_append(cb, "matum_mc_done:\n");
    buf_append(cb, "    pop rsi\n");
    buf_append(cb, "    pop rdi\n");
    buf_append(cb, "matum_mc_ret:\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "memcmp ENDP\n\n");
}

static void masm_func_label(CodeBuf *cb, const char *fname) { buf_appendf(cb, "%s PROC\n", fname); }

static void masm_func_end(CodeBuf *cb, const char *fname) { buf_appendf(cb, "%s ENDP\n\n", fname); }

/* MASM 目标的自举运行时：src_buf/out_buf/src_name 内建缓冲与
 * read_file_arg（读取命令行参数指定的源文件）手写例程 */
static void masm_file_trailer(CodeBuf *cb, int need_src_buf, int need_out_buf, int need_src_name) {
    if (need_src_buf) {
        buf_append(cb, "\n    .data?\n");
        buf_append(cb, "PUBLIC matum_g_src_buf\n");
        buf_append(cb, "matum_g_src_buf:\n");
        buf_append(cb, "    DWORD 131072 DUP (?)\n");
        buf_append(cb, "PUBLIC matum_g_src_len\n");
        buf_append(cb, "matum_g_src_len:\n");
        buf_append(cb, "    DWORD ?\n");
    }

    if (need_out_buf) {
        buf_append(cb, "PUBLIC matum_g_out_buf\n");
        buf_append(cb, "matum_g_out_buf:\n");
        buf_append(cb, "    DWORD 1048576 DUP (?)\n");
        buf_append(cb, "PUBLIC matum_g_out_len\n");
        buf_append(cb, "matum_g_out_len:\n");
        buf_append(cb, "    DWORD ?\n");
    }

    if (need_src_name) {
        buf_append(cb, "PUBLIC matum_g_src_name\n");
        buf_append(cb, "matum_g_src_name:\n");
        buf_append(cb, "    DWORD 512 DUP (?)\n");
    }

    buf_append(cb, "\n    .code\n");
    buf_append(cb, "read_file_arg PROC\n");
    buf_append(cb, "    push rbp\n");
    buf_append(cb, "    mov rbp, rsp\n");
    buf_append(cb, "    sub rsp, 640\n");
    buf_append(cb, "    mov [rbp-8], r12\n");
    buf_append(cb, "    mov [rbp-16], r13\n");
    buf_append(cb, "    sub rsp, 32\n");
    buf_append(cb, "    call GetCommandLineA\n");
    buf_append(cb, "    add rsp, 32\n");
    buf_append(cb, "    mov r11, rax\n");
    buf_append(cb, "skip_ws0_rf:\n");
    buf_append(cb, "    movzx eax, byte ptr [r11]\n");
    buf_append(cb, "    cmp al, 32\n");
    buf_append(cb, "    je skip_ws0_next_rf\n");
    buf_append(cb, "    cmp al, 9\n");
    buf_append(cb, "    jne parse_arg0_rf\n");
    buf_append(cb, "skip_ws0_next_rf:\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "    jmp skip_ws0_rf\n");
    buf_append(cb, "parse_arg0_rf:\n");
    buf_append(cb, "    cmp al, 34\n");
    buf_append(cb, "    jne arg0_unquoted_rf\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "arg0_q_loop_rf:\n");
    buf_append(cb, "    movzx eax, byte ptr [r11]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz no_file_arg\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "    cmp al, 34\n");
    buf_append(cb, "    jne arg0_q_loop_rf\n");
    buf_append(cb, "    jmp skip_ws1_rf\n");
    buf_append(cb, "arg0_unquoted_rf:\n");
    buf_append(cb, "    movzx eax, byte ptr [r11]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz no_file_arg\n");
    buf_append(cb, "    cmp al, 32\n");
    buf_append(cb, "    je skip_ws1_rf\n");
    buf_append(cb, "    cmp al, 9\n");
    buf_append(cb, "    je skip_ws1_rf\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "    jmp arg0_unquoted_rf\n");
    buf_append(cb, "skip_ws1_rf:\n");
    buf_append(cb, "    movzx eax, byte ptr [r11]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz no_file_arg\n");
    buf_append(cb, "    cmp al, 32\n");
    buf_append(cb, "    je skip_ws1_next_rf\n");
    buf_append(cb, "    cmp al, 9\n");
    buf_append(cb, "    jne parse_arg1_rf\n");
    buf_append(cb, "skip_ws1_next_rf:\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "    jmp skip_ws1_rf\n");
    buf_append(cb, "parse_arg1_rf:\n");
    buf_append(cb, "    lea r10, [rbp-576]\n");
    buf_append(cb, "    xor ecx, ecx\n");
    buf_append(cb, "    cmp al, 34\n");
    buf_append(cb, "    jne arg1_unquoted_rf\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "arg1_q_loop_rf:\n");
    buf_append(cb, "    movzx eax, byte ptr [r11]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz arg1_done_rf\n");
    buf_append(cb, "    cmp al, 34\n");
    buf_append(cb, "    je arg1_done_rf\n");
    buf_append(cb, "    cmp ecx, 511\n");
    buf_append(cb, "    jge arg1_q_skip_rf\n");
    buf_append(cb, "    mov byte ptr [r10+rcx], al\n");
    buf_append(cb, "    inc ecx\n");
    buf_append(cb, "arg1_q_skip_rf:\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "    jmp arg1_q_loop_rf\n");
    buf_append(cb, "arg1_unquoted_rf:\n");
    buf_append(cb, "    movzx eax, byte ptr [r11]\n");
    buf_append(cb, "    test al, al\n");
    buf_append(cb, "    jz arg1_done_rf\n");
    buf_append(cb, "    cmp al, 32\n");
    buf_append(cb, "    je arg1_done_rf\n");
    buf_append(cb, "    cmp al, 9\n");
    buf_append(cb, "    je arg1_done_rf\n");
    buf_append(cb, "    cmp ecx, 511\n");
    buf_append(cb, "    jge arg1_u_skip_rf\n");
    buf_append(cb, "    mov byte ptr [r10+rcx], al\n");
    buf_append(cb, "    inc ecx\n");
    buf_append(cb, "arg1_u_skip_rf:\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "    jmp arg1_unquoted_rf\n");
    buf_append(cb, "arg1_done_rf:\n");
    buf_append(cb, "    test ecx, ecx\n");
    buf_append(cb, "    jz no_file_arg\n");
    buf_append(cb, "    mov byte ptr [r10+rcx], 0\n");
    buf_append(cb, "    lea rcx, [rbp-576]\n");
    /* copy filename to src_name for out_flush_to_file */
    buf_append(cb, "    mov r11, rcx\n");
    buf_append(cb, "    lea r10, matum_g_src_name\n");
    buf_append(cb, "copy_src_name_rf:\n");
    buf_append(cb, "    movzx eax, byte ptr [r11]\n");
    buf_append(cb, "    mov byte ptr [r10], al\n");
    buf_append(cb, "    inc r11\n");
    buf_append(cb, "    inc r10\n");
    buf_append(cb, "    test eax, eax\n");
    buf_append(cb, "    jnz copy_src_name_rf\n");
    buf_append(cb, "    mov edx, 080000000H\n");
    buf_append(cb, "    mov r8d, 1\n");
    buf_append(cb, "    xor r9d, r9d\n");
    buf_append(cb, "    sub rsp, 32\n");
    buf_append(cb, "    mov qword ptr [rsp+32], 3\n");
    buf_append(cb, "    mov dword ptr [rsp+40], 128\n");
    buf_append(cb, "    mov qword ptr [rsp+48], 0\n");
    buf_append(cb, "    call CreateFileA\n");
    buf_append(cb, "    add rsp, 32\n");
    buf_append(cb, "    cmp rax, -1\n");
    buf_append(cb, "    je file_open_error_rf\n");
    buf_append(cb, "    mov r12, rax\n");
    buf_append(cb, "    xor r13d, r13d\n");
    buf_append(cb, "    mov dword ptr [rbp-32], 0\n");
    buf_append(cb, "read_loop_rf:\n");
    buf_append(cb, "    mov rcx, r12\n");
    buf_append(cb, "    lea rdx, [rbp-24]\n");
    buf_append(cb, "    mov r8d, 1\n");
    buf_append(cb, "    lea r9, [rbp-28]\n");
    buf_append(cb, "    sub rsp, 32\n");
    buf_append(cb, "    mov qword ptr [rsp+32], 0\n");
    buf_append(cb, "    call ReadFile\n");
    buf_append(cb, "    add rsp, 32\n");
    buf_append(cb, "    test eax, eax\n");
    buf_append(cb, "    je read_error_rf\n");
    buf_append(cb, "    cmp dword ptr [rbp-28], 0\n");
    buf_append(cb, "    je read_done_rf\n");
    buf_append(cb, "    movzx eax, byte ptr [rbp-24]\n");
    buf_append(cb, "    lea rdx, matum_g_src_buf\n");
    buf_append(cb, "    mov byte ptr [rdx+r13], al\n");
    buf_append(cb, "    inc r13d\n");
    buf_append(cb, "    cmp r13d, 131071\n");
    buf_append(cb, "    jl read_loop_rf\n");
    buf_append(cb, "    mov rcx, r12\n");
    buf_append(cb, "    lea rdx, [rbp-24]\n");
    buf_append(cb, "    mov r8d, 1\n");
    buf_append(cb, "    lea r9, [rbp-28]\n");
    buf_append(cb, "    sub rsp, 32\n");
    buf_append(cb, "    mov qword ptr [rsp+32], 0\n");
    buf_append(cb, "    call ReadFile\n");
    buf_append(cb, "    add rsp, 32\n");
    buf_append(cb, "    test eax, eax\n");
    buf_append(cb, "    je read_error_rf\n");
    buf_append(cb, "    cmp dword ptr [rbp-28], 0\n");
    buf_append(cb, "    je read_done_rf\n");
    buf_append(cb, "    mov dword ptr [rbp-32], -3\n");
    buf_append(cb, "    jmp read_done_rf\n");
    buf_append(cb, "read_error_rf:\n");
    buf_append(cb, "    mov dword ptr [rbp-32], -2\n");
    buf_append(cb, "read_done_rf:\n");
    buf_append(cb, "    lea rax, matum_g_src_len\n");
    buf_append(cb, "    mov dword ptr [rax], r13d\n");
    buf_append(cb, "    mov rcx, r12\n");
    buf_append(cb, "    sub rsp, 32\n");
    buf_append(cb, "    call CloseHandle\n");
    buf_append(cb, "    add rsp, 32\n");
    buf_append(cb, "    cmp dword ptr [rbp-32], 0\n");
    buf_append(cb, "    jne file_read_error_rf\n");
    buf_append(cb, "    mov eax, r13d\n");
    buf_append(cb, "    jmp exit_read_rf\n");
    buf_append(cb, "no_file_arg:\n");
    buf_append(cb, "    mov eax, -1\n");
    buf_append(cb, "    jmp exit_read_rf\n");
    buf_append(cb, "file_open_error_rf:\n");
    buf_append(cb, "    mov eax, -2\n");
    buf_append(cb, "    jmp exit_read_rf\n");
    buf_append(cb, "file_read_error_rf:\n");
    buf_append(cb, "    mov eax, dword ptr [rbp-32]\n");
    buf_append(cb, "exit_read_rf:\n");
    buf_append(cb, "    mov r12, [rbp-8]\n");
    buf_append(cb, "    mov r13, [rbp-16]\n");
    buf_append(cb, "    mov rsp, rbp\n");
    buf_append(cb, "    pop rbp\n");
    buf_append(cb, "    ret\n");
    buf_append(cb, "read_file_arg ENDP\n");
    buf_append(cb, "\nEND\n");
}

/* ---- 数据段发射 ---- */

static void masm_rodata_section(CodeBuf *cb) { buf_append(cb, "\n    .const\n"); }

static void masm_data_section(CodeBuf *cb) { buf_append(cb, "\n    .data\n"); }

static void masm_bss_section(CodeBuf *cb) { buf_append(cb, "\n    .data?\n"); }

static void masm_db(CodeBuf *cb, unsigned int byte) { buf_appendf(cb, "    db %u\n", byte); }

static void masm_float_const(CodeBuf *cb, const char *value, int is_f64) {
    if (is_f64)
        buf_appendf(cb, "    REAL8 %s\n", value);
    else
        buf_appendf(cb, "    REAL4 %s\n", value);
}

static void masm_public(CodeBuf *cb, const char *sym) { buf_appendf(cb, "PUBLIC %s\n", sym); }

static void masm_data_sym_qword(CodeBuf *cb, const char *label) {
    buf_appendf(cb, "    QWORD %s\n", label);
}

static void masm_data_int(CodeBuf *cb, int size, long long value) {
    if (size == 8)
        buf_appendf(cb, "    QWORD %lld\n", value);
    else if (size == 2)
        buf_appendf(cb, "    WORD %d\n", (int)value);
    else if (size == 1)
        buf_appendf(cb, "    BYTE %d\n", (int)value);
    else
        buf_appendf(cb, "    DWORD %d\n", (int)value);
}

static void masm_bss_var(CodeBuf *cb, const char *sym, int size, int is_string, int is_struct) {
    (void)sym;
    if (is_string)
        buf_append(cb, "    QWORD 2 DUP (?)\n");
    else if (is_struct || size > 8)
        buf_appendf(cb, "    QWORD %d DUP (?)\n", (size + 7) / 8);
    else if (size == 8)
        buf_append(cb, "    QWORD ?\n");
    else if (size == 2)
        buf_append(cb, "    WORD ?\n");
    else if (size == 1)
        buf_append(cb, "    BYTE ?\n");
    else
        buf_append(cb, "    DWORD ?\n");
}

static void masm_bss_array(CodeBuf *cb, const char *sym, int elem_size, int count) {
    (void)sym;
    if (elem_size == 8)
        buf_appendf(cb, "    QWORD %d DUP (?)\n", count);
    else if (elem_size > 8)
        buf_appendf(cb, "    QWORD %d DUP (?)\n", count * ((elem_size + 7) / 8));
    else if (elem_size == 2)
        buf_appendf(cb, "    WORD %d DUP (?)\n", count);
    else if (elem_size == 1)
        buf_appendf(cb, "    BYTE %d DUP (?)\n", count);
    else
        buf_appendf(cb, "    DWORD %d DUP (?)\n", count);
}

/* ---- ABI 表 ---- */

static const char *masm_param_regs32[] = {"ecx", "edx", "r8d", "r9d"};
static const char *masm_param_regs64[] = {"rcx", "rdx", "r8", "r9"};
static const char *masm_call_xmm[] = {"xmm0", "xmm1", "xmm2", "xmm3"};

static const char *masm_builtin_externs[] = {
    "GetStdHandle", "GetCommandLineA", "ExitProcess", "GetProcessHeap", "HeapAlloc", "HeapReAlloc",
    "HeapFree",     "CreateFileA",     "CloseHandle", "ReadFile",       "WriteFile"};

static void masm_data_align(CodeBuf *cb, int align) { buf_appendf(cb, "    ALIGN %d\n", align); }

static void masm_code_section(CodeBuf *cb) { buf_append(cb, "\n.code\n"); }

static void masm_named_section(CodeBuf *cb, const char *name, int kind) {
    if (kind == BACKEND_SEC_CODE)
        buf_appendf(cb, "\nsection %s(exec, alloc, align=16)\n", name);
    else if (kind == BACKEND_SEC_BSS)
        buf_appendf(cb, "\nsection %s(nobits, write, alloc)\n", name);
    else
        buf_appendf(cb, "\nsection %s(write, alloc)\n", name);
}

const Backend backend_masm = {
    "x86_64-windows-masm",

    masm_param_regs32,
    masm_param_regs64,
    4,  /* max_param_slots */
    48, /* stack_param_base: [rbp + 48 + n*8] */
    1,  /* read_stack_params */

    masm_param_regs64, /* call_gp_regs */
    masm_call_xmm,
    4,  /* call_max_gp */
    4,  /* call_max_xmm */
    32, /* call_shadow_space */
    32, /* call_spill_base */

    48,    /* io_buf_offset */
    64,    /* io_frame_size */
    "r8d", /* io_len_reg32 */

    masm_builtin_externs,
    11,

    masm_mangle_func,
    masm_mangle_global,

    masm_symbol_lea,
    masm_load_global,
    masm_store_global,
    masm_load_global_string,
    masm_store_global_string,
    masm_load_global_string_ptr,
    masm_load_global_float,
    masm_store_global_float,
    masm_load_float_literal,

    masm_os_write,
    masm_os_read,

    masm_file_header,
    masm_code_header,
    masm_func_label,
    masm_func_end,
    masm_file_trailer,

    masm_rodata_section,
    masm_data_section,
    masm_bss_section,
    masm_db,
    masm_float_const,
    masm_public,
    masm_data_sym_qword,
    masm_data_int,
    masm_bss_var,
    masm_bss_array,
    masm_library_code_header,
    masm_library_trailer,
    masm_extern_data,
    masm_data_align,
    masm_code_section,
    masm_named_section,
};
