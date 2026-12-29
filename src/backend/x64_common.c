#include "x64_common.h"

int type_size(VarType t) {
    t = type_strip_const(t);
    if (type_is_pointer(t))
        return 8;
    if (type_is_fn(t))
        return 8; /* 函数指针（ADR-0026）：x64 下与指针同宽 */
    switch (t) {
    case TYPE_VOID:
        return 0;
    case TYPE_BOOL:
    case TYPE_I8:
    case TYPE_U8:
    case TYPE_BYTE:
    case TYPE_CHAR:
        return 1;
    case TYPE_I16:
    case TYPE_U16:
        return 2;
    case TYPE_I32:
    case TYPE_U32:
    case TYPE_F32:
    case TYPE_INT:
        return 4;
    case TYPE_I64:
    case TYPE_U64:
    case TYPE_F64:
    case TYPE_USIZE:
    case TYPE_ISIZE:
        return 8;
    case TYPE_I128:
    case TYPE_U128:
    case TYPE_STRING:
        return 16;
    case TYPE_ENUM:
        return 4;
    default:
        return 4;
    }
}

/* 带结构体名的尺寸查询：TYPE_STRUCT 需要结构体/类名才能查到真实大小 */
int type_size_named(VarType t, const char *struct_name) {
    if (type_is_struct(t) && struct_name && struct_name[0]) {
        int sz = struct_registry_total_size(struct_name);
        if (sz > 0)
            return sz;
    }
    if (type_is_enum(t) && struct_name && struct_name[0]) {
        EnumDef *edef = enum_registry_lookup(struct_name);
        if (edef && edef->total_size > 0)
            return edef->total_size;
    }
    return type_size(t);
}

int is_string_type(VarType t) { return type_strip_const(t) == TYPE_STRING; }

/* TC-0164：128 位整数在 x64 上占 16 字节，rax=low / rdx=high */
int is_128bit_type(VarType t) {
    t = type_strip_const(t);
    return t == TYPE_I128 || t == TYPE_U128;
}

int is_64bit_type(VarType t) {
    t = type_strip_const(t);
    if (type_is_pointer(t))
        return 1;
    if (type_is_fn(t))
        return 1; /* 函数指针（ADR-0026）：按 64 位整数载入/存储 */
    switch (t) {
    case TYPE_I64:
    case TYPE_U64:
    case TYPE_F64:
        return 1;
    /* usize/isize 的语义是「指针宽度」，按实际宽度判断，
     * 这样即便将来引入 32 位后端（usize = 4 字节）也不会被当成 64 位处理 */
    case TYPE_USIZE:
    case TYPE_ISIZE:
        return type_size(t) == 8;
    default:
        return 0;
    }
}

int is_float_type(VarType t) {
    t = type_strip_const(t);
    return t == TYPE_F32 || t == TYPE_F64;
}

int is_1byte_type(VarType t) {
    t = type_strip_const(t);
    switch (t) {
    case TYPE_BOOL:
    case TYPE_I8:
    case TYPE_U8:
    case TYPE_BYTE:
    case TYPE_CHAR:
        return 1;
    default:
        return 0;
    }
}

int is_2byte_type(VarType t) {
    return type_strip_const(t) == TYPE_I16 || type_strip_const(t) == TYPE_U16;
}

int is_signed_integer_type(VarType t) {
    t = type_strip_const(t);
    switch (t) {
    case TYPE_INT:
    case TYPE_CHAR:
    case TYPE_I8:
    case TYPE_I16:
    case TYPE_I32:
    case TYPE_I64:
    case TYPE_I128:
    case TYPE_ISIZE:
        return 1;
    default:
        return 0;
    }
}

/* 「无符号 32 位」按宽度判定，而不是只认 TYPE_U32：
 * usize 若与 32 位指针同宽，也归入这一类。 */
int is_unsigned_32_type(VarType t) {
    t = type_strip_const(t);
    return t == TYPE_U32 || (t == TYPE_USIZE && type_size(t) == 4);
}

int is_unsigned_64_type(VarType t) {
    t = type_strip_const(t);
    return t == TYPE_U64 || (t == TYPE_USIZE && type_size(t) == 8);
}

void emit_load_narrow_typed(CodeBuf *cb, VarType type, const char *addr) {
    int is_signed = is_signed_integer_type(type);
    if (type_size(type) == 1)
        buf_appendf(cb, is_signed ? "    movsx rax, byte ptr %s\n" : "    movzx eax, byte ptr %s\n",
                    addr);
    else
        buf_appendf(cb, is_signed ? "    movsx rax, word ptr %s\n" : "    movzx eax, word ptr %s\n",
                    addr);
}

void emit_struct_copy_regs(CodeBuf *cb, int sz) {
    for (int k = 0; k < sz;) {
        int chunk = sz - k;
        if (chunk >= 8) {
            buf_append(cb, "    mov r10, qword ptr [rax]\n");
            buf_append(cb, "    mov qword ptr [r11], r10\n");
            buf_append(cb, "    add rax, 8\n    add r11, 8\n");
            k += 8;
        } else if (chunk >= 4) {
            buf_append(cb, "    mov r10d, dword ptr [rax]\n");
            buf_append(cb, "    mov dword ptr [r11], r10d\n");
            buf_append(cb, "    add rax, 4\n    add r11, 4\n");
            k += 4;
        } else if (chunk >= 2) {
            buf_append(cb, "    mov r10w, word ptr [rax]\n");
            buf_append(cb, "    mov word ptr [r11], r10w\n");
            buf_append(cb, "    add rax, 2\n    add r11, 2\n");
            k += 2;
        } else {
            buf_append(cb, "    mov r10b, byte ptr [rax]\n");
            buf_append(cb, "    mov byte ptr [r11], r10b\n");
            buf_append(cb, "    inc rax\n    inc r11\n");
            k += 1;
        }
    }
}
