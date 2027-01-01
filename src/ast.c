/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ast.h"
#include "utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 结构体/枚举注册表按需扩容，不再受固定条目数限制
 * （此前超过 256/128 会静默丢弃，导致后续查找报 "unknown struct"）。 */
static StructDef *g_struct_defs = NULL;
static int g_struct_count = 0;
static int g_struct_cap = 0;

/* 同一个声明会被注册两次（parser 解析后一次、module 命名空间重写后一次），
 * 记住上次报过缺失基类的声明，避免同一句诊断打印两遍、路径风格还不一致。 */
static const ASTNode *g_missing_base_reported = NULL;

static int struct_field_type_size(VarType t) {
    t = type_strip_const(t);
    if (type_is_pointer(t))
        return 8;
    if (type_is_fn(t))
        return 8; /* 函数指针字段（ADR-0026）：x64 指针宽度 */
    if (type_is_dyn_trait(t))
        return 16; /* dynamic(Trait) 胖指针：{data_ptr, vtable_ptr}（ADR-0077） */
    if (type_is_struct(t)) {
        const char *sn = type_struct_name(t);
        int size = sn ? struct_registry_total_size(sn) : 0;
        return size > 0 ? size : 4;
    }
    if (type_is_enum(t)) {
        const char *en = type_enum_name(t);
        EnumDef *edef = en ? enum_registry_lookup(en) : NULL;
        return (edef && edef->total_size > 0) ? edef->total_size : 4;
    }
    switch (t) {
    case TYPE_VOID:
    case TYPE_UNIT:
    case TYPE_NEVER:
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
        return 16;
    case TYPE_STRING:
    case TYPE_STR:
        return 16;
    case TYPE_CSTR:
        return 8;
    case TYPE_RUNE:
        return 4;
    default:
        return 4;
    }
}

static int bitfield_base_bits(VarType t) {
    t = type_strip_const(t);
    if (type_is_pointer(t) || type_is_fn(t) || type_is_struct(t) || type_is_enum(t))
        return 0;
    switch (t) {
    case TYPE_BOOL:
        return 1;
    case TYPE_I8:
    case TYPE_U8:
        return 8;
    case TYPE_I16:
    case TYPE_U16:
        return 16;
    case TYPE_I32:
    case TYPE_U32:
        return 32;
    case TYPE_I64:
    case TYPE_U64:
        return 64;
    default:
        return 0;
    }
}

static void struct_def_free(StructDef *def) {
    free(def->name);
    free(def->base_name);
    for (int j = 0; j < def->field_count; j++) {
        free(def->field_names[j]);
    }
    free(def->field_names);
    free(def->field_types);
    free(def->field_offsets);
    free(def->field_bit_widths);
    free(def->field_bit_offsets);
    def->name = NULL;
    def->base_name = NULL;
    def->field_count = 0;
}

void struct_registry_reset(void) {
    for (int i = 0; i < g_struct_count; i++) {
        struct_def_free(&g_struct_defs[i]);
    }
    g_struct_count = 0;
}

void struct_registry_register(ASTNode *struct_decl, const char *path) {
    for (int i = 0; i < g_struct_count; i++) {
        if (strcmp(g_struct_defs[i].name, struct_decl->struct_name) == 0) {
            struct_def_free(&g_struct_defs[i]);
            g_struct_defs[i] = g_struct_defs[--g_struct_count];
            break;
        }
    }
    g_struct_defs = (StructDef *)grow_array(g_struct_defs, &g_struct_cap, g_struct_count + 1,
                                            sizeof(StructDef));

    /* 单继承：基类字段排在最前面，派生类字段依次追加 */
    StructDef *base =
        struct_decl->base_name ? struct_registry_lookup(struct_decl->base_name) : NULL;
    if (struct_decl->base_name && !base && struct_decl != g_missing_base_reported) {
        g_missing_base_reported = struct_decl;
        diag_error(path, struct_decl->line, 0, "unknown base struct '%s' for '%s'",
                   struct_decl->base_name, struct_decl->struct_name);
    }
    int base_count = base ? base->field_count : 0;
    int own_count = struct_decl->field_count;
    int total_fields = base_count + own_count;

    StructDef *def = &g_struct_defs[g_struct_count++];
    def->name = strdup(struct_decl->struct_name);
    def->base_name = struct_decl->base_name ? strdup(struct_decl->base_name) : NULL;
    def->field_names = (char **)malloc(sizeof(char *) * (total_fields + 1));
    def->field_types = (VarType *)malloc(sizeof(VarType) * (total_fields + 1));
    def->field_offsets = (int *)malloc(sizeof(int) * (total_fields + 1));
    def->field_bit_widths = (int *)calloc((size_t)(total_fields + 1), sizeof(int));
    def->field_bit_offsets = (int *)calloc((size_t)(total_fields + 1), sizeof(int));
    def->field_count = total_fields;
    def->total_size = struct_decl->struct_size;
    def->is_must_use = struct_decl->is_must_use;
    def->is_linear = struct_decl->is_linear;
    def->is_union = struct_decl->is_union;
    def->is_bitfield = 0;

    if (def->is_union && own_count == 0) {
        diag_error(path, struct_decl->line, 0, "union '%s' must have at least one field",
                   struct_decl->struct_name ? struct_decl->struct_name : "");
    }

    for (int i = 0; i < base_count; i++) {
        def->field_names[i] = strdup(base->field_names[i]);
        def->field_types[i] = base->field_types[i];
        def->field_offsets[i] = 0;
    }
    for (int i = 0; i < own_count; i++) {
        int j = base_count + i;
        def->field_names[j] = strdup(struct_decl->field_names[i]);
        def->field_types[j] = struct_decl->field_types[i];
        def->field_offsets[j] = 0;
        def->field_bit_widths[j] =
            struct_decl->field_bit_widths ? struct_decl->field_bit_widths[i] : 0;
        def->field_bit_offsets[j] = 0;
    }

    int offset = 0;
    StructLayout layout = struct_decl->struct_layout;
    int bf_count = 0;
    int non_bf_count = 0;
    for (int i = 0; i < def->field_count; i++) {
        if (def->field_bit_widths[i] != 0)
            bf_count++;
        else
            non_bf_count++;
    }
    if (bf_count > 0) {
        def->is_bitfield = 1;
        if (layout != LAYOUT_PACKED) {
            diag_error(path, struct_decl->line, 0, "bitfield requires a #[packed] struct");
        }
        if (non_bf_count > 0) {
            diag_error(path, struct_decl->line, 0,
                       "cannot mix bitfield and non-bitfield fields in the same struct");
        }
        int total_bits = 0;
        int valid_all = 1;
        for (int i = 0; i < def->field_count; i++) {
            int w = def->field_bit_widths[i];
            if (w == 0) {
                valid_all = 0;
                continue;
            }
            if (w < 0 && w != -2) {
                diag_error(path, struct_decl->line, 0,
                           "bitfield width must be a compile-time integer constant");
                valid_all = 0;
                continue;
            }
            VarType bt = type_strip_const(def->field_types[i]);
            int max_bits = bitfield_base_bits(bt);
            if (max_bits == 0) {
                diag_error(path, struct_decl->line, 0, "unsupported bitfield base type");
                valid_all = 0;
                continue;
            }
            if (bt == TYPE_BOOL && w != 1) {
                diag_error(path, struct_decl->line, 0, "bool bitfield must have width 1");
                valid_all = 0;
                continue;
            }
            if (w <= 0 || w > max_bits) {
                diag_error(path, struct_decl->line, 0,
                           "bitfield width out of range for field type");
                valid_all = 0;
                continue;
            }
            def->field_bit_offsets[i] = total_bits;
            def->field_offsets[i] = total_bits / 8;
            total_bits += w;
        }
        if (valid_all &&
            !(total_bits == 8 || total_bits == 16 || total_bits == 32 || total_bits == 64)) {
            diag_error(path, struct_decl->line, 0,
                       "packed bitfield struct total width must be 8, 16, 32, or 64 bits");
        }
        int total_align = struct_decl->explicit_align > 1 ? struct_decl->explicit_align : 1;
        def->total_align = total_align;
        def->total_size = (total_bits > 0) ? ((total_bits + 7) / 8) : 1;
        if (def->total_size < 1)
            def->total_size = 1;
        struct_decl->struct_size = def->total_size;
        return;
    }
    if (layout == LAYOUT_AUTO && own_count > 1) {
        /* 按对齐降序稳定排序（仅重排本 struct 自有字段，保留基类前缀） */
        for (int i = base_count + 1; i < def->field_count; i++) {
            char *fn = def->field_names[i];
            VarType ft = def->field_types[i];
            int sz_i = struct_field_type_size(ft);
            int al_i = sz_i > 8 ? 8 : (sz_i < 1 ? 1 : sz_i);
            int j = i - 1;
            while (j >= base_count) {
                int sz_j = struct_field_type_size(def->field_types[j]);
                int al_j = sz_j > 8 ? 8 : (sz_j < 1 ? 1 : sz_j);
                if (al_j >= al_i)
                    break;
                def->field_names[j + 1] = def->field_names[j];
                def->field_types[j + 1] = def->field_types[j];
                j--;
            }
            def->field_names[j + 1] = fn;
            def->field_types[j + 1] = ft;
        }
    }

    int max_align = 1;
    if (def->is_union) {
        int max_sz = 0;
        for (int i = 0; i < def->field_count; i++) {
            int sz = struct_field_type_size(def->field_types[i]);
            int align;
            if (layout == LAYOUT_PACKED) {
                align = 1;
            } else {
                if (type_is_struct(def->field_types[i]) && type_struct_name(def->field_types[i])) {
                    const char *fsn = type_struct_name(def->field_types[i]);
                    StructDef *sub = struct_registry_lookup(fsn);
                    align = (sub && sub->total_align > 0) ? sub->total_align : (sz > 8 ? 8 : sz);
                } else {
                    align = sz > 8 ? 8 : sz;
                }
                if (align < 1)
                    align = 1;
            }
            if (align > max_align)
                max_align = align;
            if (sz > max_sz)
                max_sz = sz;
            def->field_offsets[i] = 0;
        }
        offset = max_sz;
    } else {
        for (int i = 0; i < def->field_count; i++) {
            int sz = struct_field_type_size(def->field_types[i]);
            int align;
            if (layout == LAYOUT_PACKED) {
                align = 1;
            } else {
                if (type_is_struct(def->field_types[i]) && type_struct_name(def->field_types[i])) {
                    const char *fsn = type_struct_name(def->field_types[i]);
                    StructDef *sub = struct_registry_lookup(fsn);
                    align = (sub && sub->total_align > 0) ? sub->total_align : (sz > 8 ? 8 : sz);
                } else {
                    align = sz > 8 ? 8 : sz;
                }
                if (align < 1)
                    align = 1;
            }
            if (align > max_align)
                max_align = align;
            offset = (offset + align - 1) & ~(align - 1);
            def->field_offsets[i] = offset;
            offset += sz;
        }
    }
    int total_align = (layout == LAYOUT_PACKED) ? 1 : max_align;
    if (struct_decl->explicit_align > total_align)
        total_align = struct_decl->explicit_align;
    if (total_align < 1)
        total_align = 1;
    def->total_align = total_align;
    def->total_size = (offset + total_align - 1) & ~(total_align - 1);
    if (!def->is_union && layout == LAYOUT_DEFAULT && def->total_size < 8)
        def->total_size = 8;
    else if (def->total_size < 1)
        def->total_size = 1;
    struct_decl->struct_size = def->total_size;
}

int struct_registry_count(void) { return g_struct_count; }

const StructDef *struct_registry_at(int index) {
    if (index < 0 || index >= g_struct_count)
        return NULL;
    return &g_struct_defs[index];
}

/* ADR-0048：名义类型名可能未带模块前缀（如 "Str"），而注册表保存规范名
 * （如 "core_memory__Str"）。精确命中优先；否则按唯一 "<prefix>__<name>" 后缀匹配。
 * 同一短名可能同时残留未改写条目与规范条目时，取更限定的唯一规范名。 */
static int registry_name_suffix_match(const char *full, const char *name) {
    if (!full || !name || !name[0])
        return 0;
    size_t fl = strlen(full);
    size_t nl = strlen(name);
    if (fl <= nl + 2)
        return 0;
    return full[fl - nl - 2] == '_' && full[fl - nl - 1] == '_' &&
           strcmp(full + (fl - nl), name) == 0;
}

const char *struct_registry_resolve_name(const char *name) {
    if (!name || !name[0])
        return NULL;
    const char *best = NULL;
    const char *exact = NULL;
    size_t best_len = 0;
    int ties = 0;
    for (int i = 0; i < g_struct_count; i++) {
        const char *n = g_struct_defs[i].name;
        if (!n)
            continue;
        if (strcmp(n, name) == 0)
            exact = n;
        else if (!registry_name_suffix_match(n, name))
            continue;
        size_t len = strlen(n);
        if (len > best_len) {
            best = n;
            best_len = len;
            ties = 1;
        } else if (len == best_len && best && strcmp(n, best) != 0) {
            ties++;
        }
    }
    if (best && ties == 1)
        return best;
    return exact;
}

StructDef *struct_registry_lookup(const char *name) {
    const char *canon = struct_registry_resolve_name(name);
    if (!canon)
        return NULL;
    for (int i = 0; i < g_struct_count; i++) {
        if (strcmp(g_struct_defs[i].name, canon) == 0)
            return &g_struct_defs[i];
    }
    return NULL;
}

int struct_registry_field_offset(const char *struct_name, const char *field_name) {
    StructDef *def = struct_registry_lookup(struct_name);
    if (!def)
        return -1;
    for (int i = 0; i < def->field_count; i++) {
        if (strcmp(def->field_names[i], field_name) == 0)
            return def->field_offsets[i];
    }
    return -1;
}

int struct_registry_field_bit_width(const char *struct_name, const char *field_name) {
    StructDef *def = struct_registry_lookup(struct_name);
    if (!def || !def->is_bitfield || !def->field_bit_widths)
        return 0;
    for (int i = 0; i < def->field_count; i++) {
        if (strcmp(def->field_names[i], field_name) == 0)
            return def->field_bit_widths[i];
    }
    return 0;
}

int struct_registry_field_bit_offset(const char *struct_name, const char *field_name) {
    StructDef *def = struct_registry_lookup(struct_name);
    if (!def || !def->is_bitfield || !def->field_bit_offsets)
        return -1;
    for (int i = 0; i < def->field_count; i++) {
        if (strcmp(def->field_names[i], field_name) == 0)
            return def->field_bit_offsets[i];
    }
    return -1;
}

VarType struct_registry_field_type(const char *struct_name, const char *field_name) {
    StructDef *def = struct_registry_lookup(struct_name);
    if (!def)
        return TYPE_INT;
    for (int i = 0; i < def->field_count; i++) {
        if (strcmp(def->field_names[i], field_name) == 0)
            return def->field_types[i];
    }
    return TYPE_INT;
}

const char *struct_registry_field_struct_name(const char *struct_name, const char *field_name) {
    StructDef *def = struct_registry_lookup(struct_name);
    if (!def)
        return NULL;
    for (int i = 0; i < def->field_count; i++) {
        if (strcmp(def->field_names[i], field_name) == 0)
            return type_agg_name_deep(def->field_types[i]);
    }
    return NULL;
}

int struct_registry_total_size(const char *struct_name) {
    StructDef *def = struct_registry_lookup(struct_name);
    return def ? def->total_size : 0;
}

static void append_fmt(char *buf, size_t cap, int *pos, const char *s) {
    if (*pos >= (int)cap - 1)
        return;
    int n = snprintf(buf + *pos, cap - (size_t)*pos, "%s", s);
    if (n > 0) {
        *pos += n;
        if (*pos >= (int)cap)
            *pos = (int)cap - 1;
    }
}

static void format_var_type(VarType t, char *buf, size_t cap, int *pos) {
    if (type_is_const(t)) {
        append_fmt(buf, cap, pos, "const ");
        format_var_type(type_strip_const(t), buf, cap, pos);
        return;
    }
    if (type_is_ref(t)) {
        append_fmt(buf, cap, pos, "ref(");
        format_var_type(type_pointee(t), buf, cap, pos);
        append_fmt(buf, cap, pos, ")");
        return;
    }
    if (type_is_mref(t)) {
        append_fmt(buf, cap, pos, "mut ref(");
        format_var_type(type_pointee(t), buf, cap, pos);
        append_fmt(buf, cap, pos, ")");
        return;
    }
    if (type_is_pimmut(t)) {
        append_fmt(buf, cap, pos, "pointer(immut ");
        format_var_type(type_pointee(t), buf, cap, pos);
        append_fmt(buf, cap, pos, ")");
        return;
    }
    if (type_is_param(t)) {
        char tmp[32];
        snprintf(tmp, sizeof(tmp), "T%d", type_param_index(t));
        append_fmt(buf, cap, pos, tmp);
        return;
    }
    if (type_is_pointer(t)) {
        append_fmt(buf, cap, pos, "pointer(");
        format_var_type(type_pointee(t), buf, cap, pos);
        append_fmt(buf, cap, pos, ")");
        return;
    }
    if (type_is_fn(t)) {
        const FnSig *sig = fn_sig_lookup(type_fn_sig(t));
        if (!sig) {
            append_fmt(buf, cap, pos, "function");
            return;
        }
        append_fmt(buf, cap, pos, "function(");
        for (int i = 0; i < sig->param_count; i++) {
            if (i > 0)
                append_fmt(buf, cap, pos, ", ");
            format_var_type(sig->param_types[i], buf, cap, pos);
        }
        append_fmt(buf, cap, pos, "): ");
        format_var_type(sig->ret_type, buf, cap, pos);
        return;
    }
    {
        const TypeDesc *d = type_table_get(type_strip_const(t));
        if (d && d->kind == TYK_STRUCT) {
            append_fmt(buf, cap, pos, "struct");
            return;
        }
        if (d && d->kind == TYK_ENUM) {
            append_fmt(buf, cap, pos, "enum");
            return;
        }
        if (d && d->kind == TYK_DYN_TRAIT) {
            append_fmt(buf, cap, pos, "dynamic(");
            append_fmt(buf, cap, pos, d->name ? d->name : "?");
            append_fmt(buf, cap, pos, ")");
            return;
        }
    }
    append_fmt(buf, cap, pos, var_type_name(t));
}

const char *var_type_name(VarType t) {
    if (t >= TYPE_PRIM_COUNT) {
        static char bufs[4][256];
        static int next_buf = 0;
        char *buf = bufs[next_buf & 3];
        next_buf++;
        int pos = 0;
        buf[0] = '\0';
        format_var_type(t, buf, sizeof(bufs[0]), &pos);
        return buf;
    }
    switch (t) {
    case TYPE_INT:
        return "int";
    case TYPE_CHAR:
        return "char";
    case TYPE_STRING:
        return "String";
    case TYPE_VOID:
        return "void";
    case TYPE_BOOL:
        return "bool";
    case TYPE_I8:
        return "i8";
    case TYPE_I16:
        return "i16";
    case TYPE_I32:
        return "i32";
    case TYPE_I64:
        return "i64";
    case TYPE_I128:
        return "i128";
    case TYPE_U8:
        return "u8";
    case TYPE_U16:
        return "u16";
    case TYPE_U32:
        return "u32";
    case TYPE_U64:
        return "u64";
    case TYPE_U128:
        return "u128";
    case TYPE_F32:
        return "f32";
    case TYPE_F64:
        return "f64";
    case TYPE_BYTE:
        return "byte";
    case TYPE_USIZE:
        return "usize";
    case TYPE_ISIZE:
        return "isize";
    case TYPE_STRUCT:
        return "struct";
    case TYPE_ENUM:
        return "enum";
    case TYPE_STR:
        return "str";
    case TYPE_CSTR:
        return "cstr";
    case TYPE_RUNE:
        return "rune";
    case TYPE_UNIT:
        return "()";
    case TYPE_NEVER:
        return "never";
    default:
        return "unknown";
    }
}

VarType type_strip_const(VarType type) {
    const TypeDesc *d = type_table_get(type);
    if (d && d->kind == TYK_CONST)
        return d->inner;
    return type;
}

int type_is_const(VarType type) {
    const TypeDesc *d = type_table_get(type);
    return (d && d->kind == TYK_CONST) ? 1 : 0;
}

int type_is_ref(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    return (d && d->kind == TYK_REF) ? 1 : 0;
}

int type_is_mref(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    return (d && d->kind == TYK_MREF) ? 1 : 0;
}

int type_is_pimmut(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    return (d && d->kind == TYK_POINTER_IMMUT) ? 1 : 0;
}

int type_is_readonly_ptr(VarType type) {
    type = type_strip_const(type);
    return type_is_ref(type) || type_is_pimmut(type);
}

int type_is_pointer(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    if (!d)
        return 0;
    return d->kind == TYK_POINTER || d->kind == TYK_POINTER_IMMUT || d->kind == TYK_REF ||
           d->kind == TYK_MREF;
}

VarType type_make_pointer(VarType pointee) {
    return type_table_make_unary(TYK_POINTER, type_strip_const(pointee));
}

VarType type_pointee(VarType pointer_type) {
    const TypeDesc *d = type_table_get(type_strip_const(pointer_type));
    if (!d)
        return TYPE_VOID;
    if (d->kind == TYK_POINTER || d->kind == TYK_POINTER_IMMUT || d->kind == TYK_REF ||
        d->kind == TYK_MREF)
        return d->inner;
    return TYPE_VOID;
}

VarType type_make_ref(VarType pointee) {
    return type_table_make_unary(TYK_REF, type_strip_const(pointee));
}

VarType type_make_mref(VarType pointee) {
    return type_table_make_unary(TYK_MREF, type_strip_const(pointee));
}

VarType type_make_pimmut(VarType pointee) {
    return type_table_make_unary(TYK_POINTER_IMMUT, type_strip_const(pointee));
}

VarType type_make_const(VarType t) {
    if (type_is_const(t))
        return t;
    return type_table_make_unary(TYK_CONST, t);
}

int type_is_integer(VarType type) {
    type = type_strip_const(type);
    switch (type) {
    case TYPE_INT:
    case TYPE_CHAR:
    case TYPE_BOOL:
    case TYPE_I8:
    case TYPE_I16:
    case TYPE_I32:
    case TYPE_I64:
    case TYPE_I128:
    case TYPE_U8:
    case TYPE_U16:
    case TYPE_U32:
    case TYPE_U64:
    case TYPE_U128:
    case TYPE_BYTE:
    case TYPE_USIZE:
    case TYPE_ISIZE:
        return 1;
    default:
        return 0;
    }
}

int type_is_fn(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    return (d && d->kind == TYK_FN) ? 1 : 0;
}

VarType type_make_fn(int sig_id) {
    if (sig_id < 0)
        return TYPE_VOID;
    return type_table_make_indexed(TYK_FN, (uint32_t)sig_id);
}

static const char *ast_nominal_resolver(TypeKind kind, const char *name) {
    if (!name || !name[0])
        return NULL;
    if (kind == TYK_STRUCT)
        return struct_registry_resolve_name(name);
    if (kind == TYK_ENUM)
        return enum_registry_resolve_name(name);
    return NULL;
}

static void ensure_nominal_resolver(void) {
    static int installed = 0;
    if (!installed) {
        type_table_set_nominal_resolver(ast_nominal_resolver);
        installed = 1;
    }
}

VarType type_make_struct(const char *name) {
    ensure_nominal_resolver();
    if (!name || !name[0])
        return TYPE_STRUCT;
    return type_make_nominal(TYK_STRUCT, name);
}

VarType type_make_enum(const char *name) {
    ensure_nominal_resolver();
    if (!name || !name[0])
        return TYPE_ENUM;
    return type_make_nominal(TYK_ENUM, name);
}

VarType type_make_dyn_trait(const char *name) {
    ensure_nominal_resolver();
    if (!name || !name[0])
        return TYPE_ID_INVALID;
    return type_make_nominal(TYK_DYN_TRAIT, name);
}

int type_is_struct(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    return (d && d->kind == TYK_STRUCT) || type_strip_const(type) == TYPE_STRUCT;
}

int type_is_enum(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    return (d && d->kind == TYK_ENUM) || type_strip_const(type) == TYPE_ENUM;
}

int type_is_dyn_trait(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    return d && d->kind == TYK_DYN_TRAIT;
}

int type_is_aggregate(VarType type) { return type_is_struct(type) || type_is_enum(type); }

const char *type_aggregate_name(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    if (!d || (d->kind != TYK_STRUCT && d->kind != TYK_ENUM))
        return NULL;
    if (!d->name)
        return NULL;
    const char *canon = ast_nominal_resolver(d->kind, d->name);
    return canon ? canon : d->name;
}

const char *type_struct_name(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    if (!d || d->kind != TYK_STRUCT)
        return NULL;
    return type_aggregate_name(type);
}

const char *type_enum_name(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    if (!d || d->kind != TYK_ENUM)
        return NULL;
    return type_aggregate_name(type);
}

const char *type_dyn_trait_name(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    if (!d || d->kind != TYK_DYN_TRAIT)
        return NULL;
    return d->name;
}

const char *type_agg_name_deep(VarType type) {
    for (;;) {
        type = type_strip_const(type);
        const char *n = type_aggregate_name(type);
        if (n)
            return n;
        const TypeDesc *d = type_table_get(type);
        if (!d)
            return NULL;
        if (d->kind == TYK_POINTER || d->kind == TYK_POINTER_IMMUT || d->kind == TYK_REF ||
            d->kind == TYK_MREF) {
            type = d->inner;
            continue;
        }
        return NULL;
    }
}

int type_fn_sig(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    if (d && d->kind == TYK_FN)
        return (int)d->index;
    return -1;
}

int type_is_param(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    return (d && d->kind == TYK_PARAM) ? 1 : 0;
}

int type_is_param_ptr(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    if (!d || d->kind != TYK_POINTER)
        return 0;
    const TypeDesc *inner = type_table_get(d->inner);
    return (inner && inner->kind == TYK_PARAM) ? 1 : 0;
}

VarType type_make_param(int index) {
    if (index < 0)
        return TYPE_VOID;
    return type_table_make_indexed(TYK_PARAM, (uint32_t)index);
}

int type_param_index(VarType type) {
    const TypeDesc *d = type_table_get(type_strip_const(type));
    if (!d)
        return -1;
    if (d->kind == TYK_PARAM)
        return (int)d->index;
    if (d->kind == TYK_POINTER) {
        const TypeDesc *inner = type_table_get(d->inner);
        if (inner && inner->kind == TYK_PARAM)
            return (int)inner->index;
    }
    return -1;
}

static ASTNode *ast_alloc(ASTNodeType type) {
    ASTNode *node = (ASTNode *)calloc(1, sizeof(ASTNode));
    node->type = type;
    node->var_type = TYPE_INT; /* 默认 */
    return node;
}

ASTNode *ast_new_program(void) {
    ASTNode *node = ast_alloc(AST_PROGRAM);
    node->stmt_cap = 16;
    node->stmts = (ASTNode **)malloc(sizeof(ASTNode *) * node->stmt_cap);
    node->stmt_count = 0;
    return node;
}

ASTNode *ast_new_import(const char *path) {
    ASTNode *node = ast_alloc(AST_IMPORT);
    node->value = safe_strdup(path);
    return node;
}

ASTNode *ast_new_use(const char *path) {
    ASTNode *node = ast_alloc(AST_USE);
    node->value = safe_strdup(path);
    return node;
}

ASTNode *ast_new_block(void) {
    ASTNode *node = ast_alloc(AST_BLOCK);
    node->stmt_cap = 8;
    node->stmts = (ASTNode **)malloc(sizeof(ASTNode *) * node->stmt_cap);
    node->stmt_count = 0;
    return node;
}

ASTNode *ast_new_func_def(VarType ret_type, const char *name, ASTNode **params,
                          VarType *param_types, int param_count, int *is_array_param,
                          ASTNode *body) {
    ASTNode *node = ast_alloc(AST_FUNC_DEF);
    node->func_ret_type = ret_type;
    node->func_name = strdup(name);
    node->params = params;
    node->param_types = param_types;
    node->param_count = param_count;
    node->is_array_param = is_array_param;
    node->func_body = body;
    return node;
}

ASTNode *ast_new_extern_decl(VarType ret_type, const char *name, ASTNode **params,
                             VarType *param_types, int param_count, int *is_array_param,
                             int is_extern_decl) {
    ASTNode *node = ast_alloc(AST_EXTERN_DECL);
    node->func_ret_type = ret_type;
    node->func_name = strdup(name);
    node->params = params;
    node->param_types = param_types;
    node->param_count = param_count;
    node->is_array_param = is_array_param;
    node->is_extern_decl = is_extern_decl;
    node->func_body = NULL;
    return node;
}

ASTNode *ast_new_var_decl(VarType type, const char *name, ASTNode *init) {
    ASTNode *node = ast_alloc(AST_VAR_DECL);
    node->var_type = type;
    node->var_name = safe_strdup(name);
    node->var_init = init;
    return node;
}

ASTNode *ast_new_array_decl(VarType type, const char *name, int size) {
    ASTNode *node = ast_alloc(AST_ARRAY_DECL);
    node->var_type = type;
    node->array_name = safe_strdup(name);
    node->array_size = size;
    return node;
}

ASTNode *ast_new_assign(const char *name, ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_ASSIGN);
    node->assign_name = safe_strdup(name);
    node->assign_expr = expr;
    return node;
}

ASTNode *ast_new_array_assign(const char *name, ASTNode *index, ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_ARRAY_ASSIGN);
    node->array_assign_name = safe_strdup(name);
    node->array_index = index;
    node->array_assign_expr = expr;
    return node;
}

ASTNode *ast_new_if(ASTNode *cond, ASTNode *body, ASTNode *else_body) {
    ASTNode *node = ast_alloc(AST_IF);
    node->if_cond = cond;
    node->if_body = body;
    node->else_body = else_body;
    return node;
}

ASTNode *ast_new_while(ASTNode *cond, ASTNode *body) {
    ASTNode *node = ast_alloc(AST_WHILE);
    node->while_cond = cond;
    node->while_body = body;
    return node;
}

ASTNode *ast_new_match(ASTNode *scrutinee) {
    ASTNode *node = ast_alloc(AST_MATCH);
    node->expr = scrutinee;
    node->var_type = TYPE_VOID; /* 未降级前的哨兵；lower_match 写入结果类型 */
    return node;
}

ASTNode *ast_new_match_arm(const char *variant, ASTNode **bindings, int binding_count,
                           ASTNode *body) {
    ASTNode *node = ast_alloc(AST_MATCH_ARM);
    node->value = safe_strdup(variant ? variant : "");
    node->expr = body;
    node->param_count = binding_count;
    if (binding_count > 0) {
        node->params = (ASTNode **)malloc(sizeof(ASTNode *) * binding_count);
        for (int i = 0; i < binding_count; i++)
            node->params[i] = bindings ? bindings[i] : NULL;
    }
    return node;
}

void ast_match_add_arm(ASTNode *match, ASTNode *arm) {
    if (!match || !arm)
        return;
    int n = match->match_arm_count;
    match->match_arms = (ASTNode **)realloc(match->match_arms, sizeof(ASTNode *) * (n + 1));
    match->match_arms[n] = arm;
    match->match_arm_count = n + 1;
}

ASTNode *ast_new_question(ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_QUESTION);
    node->expr = expr;
    node->var_type = TYPE_VOID; /* 未降级前的哨兵；lower_question_expr 写入 Ok 负载类型 */
    return node;
}

ASTNode *ast_new_return(ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_RETURN);
    node->expr = expr;
    return node;
}

ASTNode *ast_new_continue(void) { return ast_alloc(AST_CONTINUE); }

ASTNode *ast_new_break(void) { return ast_alloc(AST_BREAK); }

ASTNode *ast_new_defer(ASTNode *body) {
    ASTNode *node = ast_alloc(AST_DEFER);
    node->expr = body;
    return node;
}

ASTNode *ast_new_errdefer(ASTNode *body) {
    ASTNode *node = ast_alloc(AST_ERRDEFER);
    node->expr = body;
    return node;
}

ASTNode *ast_new_expr_stmt(ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_EXPR_STMT);
    node->expr = expr;
    return node;
}

ASTNode *ast_new_asm(const char *text) {
    ASTNode *node = ast_alloc(AST_ASM);
    node->value = safe_strdup(text ? text : "");
    return node;
}

ASTNode *ast_new_type_decl(const char *name) {
    ASTNode *node = ast_alloc(AST_TYPE_DECL);
    node->type_decl_name = safe_strdup(name ? name : "");
    return node;
}

ASTNode *ast_new_trait_decl(const char *name) {
    ASTNode *node = ast_alloc(AST_TRAIT_DECL);
    node->trait_name = safe_strdup(name ? name : "");
    return node;
}

ASTNode *ast_new_impl_trait(const char *trait_name, const char *target_type) {
    ASTNode *node = ast_alloc(AST_IMPL_TRAIT);
    node->impl_trait_name = safe_strdup(trait_name ? trait_name : "");
    node->impl_target_type = safe_strdup(target_type ? target_type : "");
    return node;
}

ASTNode *ast_new_binary(const char *op, ASTNode *left, ASTNode *right) {
    ASTNode *node = ast_alloc(AST_BINARY);
    node->binary_op = safe_strdup(op);
    node->left = left;
    node->right = right;
    return node;
}

ASTNode *ast_new_unary(const char *op, ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_UNARY);
    node->unary_op = safe_strdup(op);
    node->unary_expr = expr;
    return node;
}

ASTNode *ast_new_number(const char *value) {
    ASTNode *node = ast_alloc(AST_NUMBER);
    node->value = strdup(value);
    return node;
}

ASTNode *ast_new_float(const char *value) {
    ASTNode *node = ast_alloc(AST_FLOAT);
    node->value = strdup(value);
    return node;
}

ASTNode *ast_new_string_len(const char *value, int len) {
    ASTNode *node = ast_alloc(AST_STRING);
    if (len < 0)
        len = value ? (int)strlen(value) : 0;
    node->value = (char *)malloc((size_t)len + 1);
    if (value && len > 0)
        memcpy(node->value, value, (size_t)len);
    node->value[len] = '\0';
    node->value_len = len;
    return node;
}

ASTNode *ast_new_string(const char *value) { return ast_new_string_len(value, -1); }

ASTNode *ast_new_build_const(const char *key, int len) {
    ASTNode *node = ast_alloc(AST_BUILD_CONST);
    if (len < 0)
        len = key ? (int)strlen(key) : 0;
    node->value = (char *)malloc((size_t)len + 1);
    if (key && len > 0)
        memcpy(node->value, key, (size_t)len);
    node->value[len] = '\0';
    node->value_len = len;
    return node;
}

ASTNode *ast_new_cstring(const char *value) {
    ASTNode *node = ast_alloc(AST_CSTRING);
    node->value = strdup(value);
    node->var_type = TYPE_CSTR;
    return node;
}

ASTNode *ast_new_rune(const char *value) {
    ASTNode *node = ast_alloc(AST_RUNE);
    node->value = strdup(value);
    node->var_type = TYPE_RUNE;
    return node;
}

ASTNode *ast_new_unit(void) {
    ASTNode *node = ast_alloc(AST_UNIT);
    node->var_type = TYPE_UNIT;
    return node;
}

ASTNode *ast_new_tuple_lit(ASTNode **elems, int elem_count) {
    ASTNode *node = ast_alloc(AST_TUPLE_LIT);
    node->arg_count = elem_count;
    if (elem_count > 0) {
        node->args = (ASTNode **)malloc(sizeof(ASTNode *) * elem_count);
        for (int i = 0; i < elem_count; i++)
            node->args[i] = elems[i];
    }
    return node;
}

ASTNode *ast_new_range(int is_inclusive, ASTNode *left, ASTNode *right) {
    ASTNode *node = ast_alloc(AST_RANGE);
    node->binary_op = safe_strdup(is_inclusive ? "..=" : "..");
    node->left = left;
    node->right = right;
    return node;
}

/* 可逆编码：把 '_' 编为 "_u"、其它非字母数字编为 "_xHH"，使元组名内部不出现
 * "__"，避免触发 struct_registry_resolve_name 的 "<prefix>__<name>" 后缀归属匹配。 */
static void append_sanitized_type_id(char *buf, size_t cap, size_t *pos, const char *s) {
    for (size_t i = 0; s && s[i] && *pos + 1 < cap; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            buf[(*pos)++] = (char)c;
        } else if (c == '(' && s[i + 1] == ')') {
            const char *u = "unit";
            for (size_t k = 0; u[k] && *pos + 1 < cap; k++)
                buf[(*pos)++] = u[k];
            i++;
        } else if (c == '_') {
            if (*pos + 2 < cap) {
                buf[(*pos)++] = '_';
                buf[(*pos)++] = 'u';
            }
        } else if (*pos + 4 < cap) {
            int n = snprintf(buf + *pos, cap - *pos, "_x%02x", c);
            if (n > 0)
                *pos += (size_t)n;
        }
    }
    buf[*pos] = '\0';
}

VarType tuple_register_type(const VarType *elems, int count) {
    if (!elems || count <= 0)
        return TYPE_UNIT;
    char name[512];
    size_t pos = 0;
    pos += (size_t)snprintf(name + pos, sizeof(name) - pos, "__tuple_%d", count);
    for (int i = 0; i < count; i++) {
        VarType et = elems[i];
        if (pos + 1 < sizeof(name)) {
            name[pos++] = '_';
            name[pos] = '\0';
        }
        if (type_is_struct(et) && type_struct_name(et)) {
            append_sanitized_type_id(name, sizeof(name), &pos, type_struct_name(et));
        } else if (type_is_enum(et) && type_enum_name(et)) {
            append_sanitized_type_id(name, sizeof(name), &pos, type_enum_name(et));
        } else if (et == TYPE_UNIT) {
            append_sanitized_type_id(name, sizeof(name), &pos, "unit");
        } else {
            append_sanitized_type_id(name, sizeof(name), &pos, var_type_name(et));
        }
    }
    if (!struct_registry_lookup(name)) {
        ASTNode *decl = ast_new_struct_decl(name);
        decl->struct_layout = LAYOUT_C;
        for (int i = 0; i < count; i++) {
            char fname[32];
            snprintf(fname, sizeof(fname), "_%d", i);
            ast_struct_add_field(decl, fname, elems[i]);
        }
        struct_registry_register(decl, "");
        ast_free(decl);
    }
    return type_make_struct(name);
}

int type_is_tuple(VarType t) {
    if (!type_is_struct(t))
        return 0;
    const char *sn = type_struct_name(t);
    return sn && strncmp(sn, "__tuple_", 8) == 0;
}

ASTNode *ast_new_ident(const char *name) {
    ASTNode *node = ast_alloc(AST_IDENT);
    node->value = strdup(name);
    return node;
}

ASTNode *ast_new_array_access(const char *name, ASTNode *index) {
    ASTNode *node = ast_alloc(AST_ARRAY_ACCESS);
    node->array_access_name = safe_strdup(name);
    node->array_access_index = index;
    return node;
}

ASTNode *ast_new_func_call(const char *name, ASTNode **args, int arg_count) {
    ASTNode *node = ast_alloc(AST_FUNC_CALL);
    node->call_name = safe_strdup(name);
    node->args = args;
    node->arg_count = arg_count;
    return node;
}

ASTNode *ast_new_null(void) { return ast_alloc(AST_NULL); }

ASTNode *ast_new_cast(VarType target_type, ASTNode *expr) {
    ASTNode *node = ast_alloc(AST_CAST);
    node->var_type = target_type;
    node->expr = expr;
    return node;
}

ASTNode *ast_new_sizeof(VarType target_type) {
    ASTNode *node = ast_alloc(AST_SIZEOF);
    node->var_type = target_type;
    return node;
}

ASTNode *ast_new_alignof(VarType target_type) {
    ASTNode *node = ast_alloc(AST_ALIGNOF);
    node->var_type = target_type;
    return node;
}

ASTNode *ast_new_offsetof(VarType struct_type, const char *field_name) {
    ASTNode *node = ast_alloc(AST_OFFSETOF);
    node->var_type = struct_type;
    if (field_name)
        node->field_name = strdup(field_name);
    return node;
}

ASTNode *ast_new_static_assert(ASTNode *cond, const char *msg) {
    ASTNode *node = ast_alloc(AST_STATIC_ASSERT);
    node->expr = cond;
    if (msg)
        node->value = strdup(msg);
    return node;
}

ASTNode *ast_new_comptime_block(ASTNode *body) {
    ASTNode *node = ast_alloc(AST_COMPTIME_BLOCK);
    node->expr = body;
    return node;
}

ASTNode *ast_new_deref_assign(ASTNode *target, ASTNode *value) {
    ASTNode *node = ast_alloc(AST_DEREF_ASSIGN);
    node->deref_target = target;
    node->deref_value = value;
    return node;
}

ASTNode *ast_new_struct_decl(const char *name) {
    ASTNode *node = ast_alloc(AST_STRUCT_DECL);
    node->struct_name = strdup(name);
    node->field_cap = 4;
    node->field_names = (char **)malloc(sizeof(char *) * node->field_cap);
    node->field_types = (VarType *)malloc(sizeof(VarType) * node->field_cap);
    node->field_bit_widths = (int *)calloc((size_t)node->field_cap, sizeof(int));
    node->field_count = 0;
    node->struct_size = 0;
    node->is_class = 0;
    node->base_name = NULL;
    node->methods = (ASTNode **)malloc(sizeof(ASTNode *) * 4);
    node->method_count = 0;
    node->method_cap = 4;
    return node;
}

void ast_struct_add_field(ASTNode *struct_decl, const char *name, VarType type) {
    if (struct_decl->field_count >= struct_decl->field_cap) {
        int old_cap = struct_decl->field_cap;
        struct_decl->field_cap *= 2;
        struct_decl->field_names =
            (char **)realloc(struct_decl->field_names, sizeof(char *) * struct_decl->field_cap);
        struct_decl->field_types =
            (VarType *)realloc(struct_decl->field_types, sizeof(VarType) * struct_decl->field_cap);
        struct_decl->field_bit_widths =
            (int *)realloc(struct_decl->field_bit_widths, sizeof(int) * struct_decl->field_cap);
        for (int i = old_cap; i < struct_decl->field_cap; i++)
            struct_decl->field_bit_widths[i] = 0;
    }
    struct_decl->field_names[struct_decl->field_count] = strdup(name);
    struct_decl->field_types[struct_decl->field_count] = type;
    if (struct_decl->field_bit_widths)
        struct_decl->field_bit_widths[struct_decl->field_count] = 0;
    struct_decl->field_count++;
}

void ast_struct_set_last_field_bitfield(ASTNode *struct_decl, int bit_width) {
    if (!struct_decl || struct_decl->field_count <= 0 || !struct_decl->field_bit_widths)
        return;
    struct_decl->field_bit_widths[struct_decl->field_count - 1] = bit_width;
}

void ast_struct_add_method(ASTNode *struct_decl, ASTNode *method) {
    if (struct_decl->method_count >= struct_decl->method_cap) {
        struct_decl->method_cap *= 2;
        struct_decl->methods =
            (ASTNode **)realloc(struct_decl->methods, sizeof(ASTNode *) * struct_decl->method_cap);
    }
    struct_decl->methods[struct_decl->method_count++] = method;
}

ASTNode *ast_new_enum_decl(const char *name) {
    ASTNode *node = ast_alloc(AST_ENUM_DECL);
    node->enum_name = strdup(name);
    node->enum_variant_cap = 8;
    node->enum_variant_names = (char **)malloc(sizeof(char *) * node->enum_variant_cap);
    node->enum_variant_values = (int *)malloc(sizeof(int) * node->enum_variant_cap);
    node->enum_variant_count = 0;
    return node;
}

void ast_enum_add_variant(ASTNode *enum_decl, const char *name, int value) {
    if (enum_decl->enum_variant_count >= enum_decl->enum_variant_cap) {
        enum_decl->enum_variant_cap *= 2;
        enum_decl->enum_variant_names = (char **)realloc(
            enum_decl->enum_variant_names, sizeof(char *) * enum_decl->enum_variant_cap);
        enum_decl->enum_variant_values = (int *)realloc(enum_decl->enum_variant_values,
                                                        sizeof(int) * enum_decl->enum_variant_cap);
    }
    enum_decl->enum_variant_names[enum_decl->enum_variant_count] = strdup(name);
    enum_decl->enum_variant_values[enum_decl->enum_variant_count] = value;
    enum_decl->enum_variant_count++;
    /* 负载数组在首次设置负载后才分配，须始终与变体容量同步（ADR-0037） */
    if (enum_decl->enum_variant_payload_counts) {
        int n = enum_decl->enum_variant_cap;
        enum_decl->enum_variant_payload_counts =
            (int *)realloc(enum_decl->enum_variant_payload_counts, sizeof(int) * n);
        enum_decl->enum_variant_payload_types =
            (VarType **)realloc(enum_decl->enum_variant_payload_types, sizeof(VarType *) * n);
        memset(enum_decl->enum_variant_payload_counts + enum_decl->enum_variant_count, 0,
               sizeof(int) * (n - enum_decl->enum_variant_count));
        memset(enum_decl->enum_variant_payload_types + enum_decl->enum_variant_count, 0,
               sizeof(VarType *) * (n - enum_decl->enum_variant_count));
    }
}

void ast_enum_set_type_params(ASTNode *enum_decl, char **type_params, int count) {
    for (int i = 0; i < enum_decl->enum_type_param_count; i++)
        free(enum_decl->enum_type_params[i]);
    free(enum_decl->enum_type_params);
    enum_decl->enum_type_params = NULL;
    enum_decl->enum_type_param_count = 0;
    if (count <= 0 || !type_params)
        return;
    enum_decl->enum_type_params = (char **)malloc(sizeof(char *) * count);
    for (int i = 0; i < count; i++)
        enum_decl->enum_type_params[i] = strdup(type_params[i]);
    enum_decl->enum_type_param_count = count;
}

void ast_enum_set_variant_payload(ASTNode *enum_decl, int variant_index, const VarType *types,
                                  int count) {
    if (variant_index < 0 || variant_index >= enum_decl->enum_variant_count)
        return;
    if (!enum_decl->enum_variant_payload_counts) {
        int cap = enum_decl->enum_variant_count > enum_decl->enum_variant_cap
                      ? enum_decl->enum_variant_count
                      : enum_decl->enum_variant_cap;
        enum_decl->enum_variant_payload_counts = (int *)calloc(cap, sizeof(int));
        enum_decl->enum_variant_payload_types = (VarType **)calloc(cap, sizeof(VarType *));
    }
    if (enum_decl->enum_variant_payload_types[variant_index]) {
        free(enum_decl->enum_variant_payload_types[variant_index]);
    }
    enum_decl->enum_variant_payload_counts[variant_index] = count;
    enum_decl->enum_variant_payload_types[variant_index] = NULL;
    if (count <= 0)
        return;
    enum_decl->enum_variant_payload_types[variant_index] =
        (VarType *)malloc(sizeof(VarType) * count);
    for (int i = 0; i < count; i++) {
        enum_decl->enum_variant_payload_types[variant_index][i] = types[i];
    }
}

ASTNode *ast_new_enum_variant(const char *enum_name, const char *variant_name) {
    ASTNode *node = ast_alloc(AST_ENUM_VARIANT);
    node->enum_name = strdup(enum_name);
    node->value = strdup(variant_name);
    return node;
}

static EnumDef *g_enum_defs = NULL;
static int g_enum_count = 0;
static int g_enum_cap = 0;

static void enum_def_free(EnumDef *def) {
    ast_free(def->template_decl);
    def->template_decl = NULL;
    free(def->name);
    for (int j = 0; j < def->variant_count; j++) {
        free(def->variant_names[j]);
        if (def->variant_payload_types)
            free(def->variant_payload_types[j]);
    }
    free(def->variant_names);
    free(def->variant_values);
    for (int j = 0; j < def->param_count; j++)
        free(def->param_names[j]);
    free(def->param_names);
    free(def->variant_payload_types);
    free(def->variant_payload_counts);
}

void enum_payload_layout(VarType t, int *out_size, int *out_align) {
    t = type_strip_const(t);
    const char *struct_name = type_agg_name_deep(t);
    int align;
    if (type_is_pointer(t) || type_is_fn(t))
        align = 8;
    else if (type_is_struct(t)) {
        StructDef *sub = struct_registry_lookup(struct_name);
        align = (sub && sub->total_align > 0) ? sub->total_align : 4;
    } else if (type_is_enum(t)) {
        EnumDef *sub = struct_name ? enum_registry_lookup(struct_name) : NULL;
        align = (sub && sub->total_align > 0) ? sub->total_align : 4;
    } else
        switch (t) {
        case TYPE_BOOL:
        case TYPE_I8:
        case TYPE_U8:
        case TYPE_BYTE:
        case TYPE_CHAR:
            align = 1;
            break;
        case TYPE_I16:
        case TYPE_U16:
            align = 2;
            break;
        case TYPE_I64:
        case TYPE_U64:
        case TYPE_F64:
        case TYPE_USIZE:
        case TYPE_ISIZE:
            align = 8;
            break;
        case TYPE_I128:
        case TYPE_U128:
            align = 16;
            break;
        case TYPE_STRING:
        case TYPE_STR:
        case TYPE_CSTR:
            align = 8;
            break;
        case TYPE_RUNE:
            align = 4;
            break;
        case TYPE_UNIT:
        case TYPE_NEVER:
            align = 1;
            break;
        default:
            align = 4;
            break;
        }
    if (out_size)
        *out_size = struct_field_type_size(t);
    if (out_align)
        *out_align = align;
}

void enum_registry_reset(void) {
    for (int i = 0; i < g_enum_count; i++)
        enum_def_free(&g_enum_defs[i]);
    g_enum_count = 0;
}

void enum_registry_register(ASTNode *enum_decl) {
    for (int i = 0; i < g_enum_count; i++) {
        if (strcmp(g_enum_defs[i].name, enum_decl->enum_name) == 0) {
            enum_def_free(&g_enum_defs[i]);
            g_enum_defs[i] = g_enum_defs[--g_enum_count];
            break;
        }
    }
    g_enum_defs =
        (EnumDef *)grow_array(g_enum_defs, &g_enum_cap, g_enum_count + 1, sizeof(EnumDef));

    EnumDef *def = &g_enum_defs[g_enum_count++];
    def->name = strdup(enum_decl->enum_name);
    def->pre_registered = 0;
    def->is_linear = enum_decl->is_linear;
    if (enum_decl->enum_type_param_count > 0) {
        TypeArg *identity =
            (TypeArg *)calloc((size_t)enum_decl->enum_type_param_count, sizeof(TypeArg));
        if (identity) {
            for (int k = 0; k < enum_decl->enum_type_param_count; k++)
                identity[k].type = type_make_param(k);
            def->template_decl =
                ast_clone_subst(enum_decl, identity, enum_decl->enum_type_param_count);
            free(identity);
        }
    } else {
        def->template_decl = ast_clone_subst(enum_decl, NULL, 0);
    }
    def->variant_count = enum_decl->enum_variant_count;
    def->variant_names = (char **)malloc(sizeof(char *) * def->variant_count);
    def->variant_values = (int *)malloc(sizeof(int) * def->variant_count);
    for (int i = 0; i < def->variant_count; i++) {
        def->variant_names[i] = strdup(enum_decl->enum_variant_names[i]);
        def->variant_values[i] = enum_decl->enum_variant_values[i];
    }

    /* ADR-0037：类型参数 + 每变体负载类型 */
    def->param_count = enum_decl->enum_type_param_count;
    def->param_names = NULL;
    if (def->param_count > 0) {
        def->param_names = (char **)malloc(sizeof(char *) * def->param_count);
        for (int i = 0; i < def->param_count; i++)
            def->param_names[i] = strdup(enum_decl->enum_type_params[i]);
    }
    def->variant_payload_types = NULL;
    def->variant_payload_counts = NULL;
    if (enum_decl->enum_variant_payload_counts) {
        def->variant_payload_counts = (int *)malloc(sizeof(int) * def->variant_count);
        def->variant_payload_types = (VarType **)calloc(def->variant_count, sizeof(VarType *));
        for (int i = 0; i < def->variant_count; i++) {
            int pc = enum_decl->enum_variant_payload_counts[i];
            def->variant_payload_counts[i] = pc;
            if (pc > 0) {
                def->variant_payload_types[i] = (VarType *)malloc(sizeof(VarType) * pc);
                for (int j = 0; j < pc; j++) {
                    def->variant_payload_types[i][j] = enum_decl->enum_variant_payload_types[i][j];
                }
            }
        }
    }

    /* ADR-0037：布局 —— 判别位 4 字节 + 负载 union（大小/对齐取各变体最大值） */
    int union_size = 0;
    int union_align = 1;
    for (int i = 0; i < def->variant_count; i++) {
        int pc = def->variant_payload_counts ? def->variant_payload_counts[i] : 0;
        int off = 0;
        int valign = 1;
        for (int j = 0; j < pc; j++) {
            VarType pt = def->variant_payload_types[i][j];
            int sz = 0, al = 1;
            enum_payload_layout(pt, &sz, &al);
            off = (off + al - 1) & ~(al - 1);
            off += sz;
            if (al > valign)
                valign = al;
        }
        if (off > union_size)
            union_size = off;
        if (valign > union_align)
            union_align = valign;
    }
    def->payload_offset = (4 + union_align - 1) & ~(union_align - 1);
    int total_align = union_align > 4 ? union_align : 4;
    def->payload_size = union_size;
    def->payload_align = union_align;
    def->total_align = total_align;
    def->total_size = ((def->payload_offset + union_size + total_align - 1) & ~(total_align - 1));
    if (def->total_size < 4)
        def->total_size = 4;
}

/* TC-0160：模块预注册扫描写入的短名占位条目。命名空间重写后规范条目为
 * "<mod>__<Name>"，短名占位仅作解析期后备，精确同名真实定义（如根文件本地
 * enum Option）优先于该占位及规范名后缀匹配。 */
void enum_registry_register_pre(ASTNode *enum_decl) {
    if (!enum_decl || !enum_decl->enum_name)
        return;
    enum_registry_register(enum_decl);
    for (int i = 0; i < g_enum_count; i++) {
        if (strcmp(g_enum_defs[i].name, enum_decl->enum_name) == 0) {
            g_enum_defs[i].pre_registered = 1;
            return;
        }
    }
}

void enum_registry_rename_instance(const char *from_name, const char *to_name) {
    if (!from_name || !to_name)
        return;
    for (int i = 0; i < g_enum_count; i++) {
        if (strcmp(g_enum_defs[i].name, from_name) == 0) {
            char *next = strdup(to_name);
            if (!next)
                return;
            free(g_enum_defs[i].name);
            g_enum_defs[i].name = next;
            return;
        }
    }
}

const char *enum_registry_resolve_name(const char *name) {
    if (!name || !name[0])
        return NULL;
    const char *best = NULL;
    const char *exact = NULL;
    size_t best_len = 0;
    int ties = 0;
    int exact_pre = 0;
    for (int i = 0; i < g_enum_count; i++) {
        const char *n = g_enum_defs[i].name;
        if (!n)
            continue;
        if (strcmp(n, name) == 0) {
            exact = n;
            exact_pre = g_enum_defs[i].pre_registered;
        } else if (!registry_name_suffix_match(n, name))
            continue;
        size_t len = strlen(n);
        if (len > best_len) {
            best = n;
            best_len = len;
            ties = 1;
        } else if (len == best_len && best && strcmp(n, best) != 0) {
            ties++;
        }
    }
    if (exact && !exact_pre)
        return exact;
    if (best && ties == 1)
        return best;
    return exact;
}

EnumDef *enum_registry_lookup(const char *name) {
    const char *canon = enum_registry_resolve_name(name);
    if (!canon)
        return NULL;
    for (int i = 0; i < g_enum_count; i++) {
        if (strcmp(g_enum_defs[i].name, canon) == 0)
            return &g_enum_defs[i];
    }
    return NULL;
}

int enum_registry_variant_value(const char *enum_name, const char *variant_name) {
    EnumDef *def = enum_registry_lookup(enum_name);
    if (!def)
        return -1;
    for (int i = 0; i < def->variant_count; i++) {
        if (strcmp(def->variant_names[i], variant_name) == 0)
            return def->variant_values[i];
    }
    return -1;
}

/* ---- 函数签名注册表（ADR-0026） ---- */

static FnSig *g_fn_sigs = NULL;
static int g_fn_sig_count = 0;
static int g_fn_sig_cap = 0;

void fn_sig_reset(void) {
    for (int i = 0; i < g_fn_sig_count; i++)
        free(g_fn_sigs[i].param_types);
    g_fn_sig_count = 0;
}

int fn_sig_count(void) { return g_fn_sig_count; }

static int fn_sig_equal(const FnSig *a, VarType ret_type, const VarType *param_types,
                        int param_count) {
    if (a->ret_type != ret_type || a->param_count != param_count)
        return 0;
    for (int i = 0; i < param_count; i++) {
        if (a->param_types[i] != param_types[i])
            return 0;
    }
    return 1;
}

int fn_sig_register(VarType ret_type, const VarType *param_types, int param_count) {
    for (int i = 0; i < g_fn_sig_count; i++) {
        if (fn_sig_equal(&g_fn_sigs[i], ret_type, param_types, param_count))
            return i;
    }

    g_fn_sigs = (FnSig *)grow_array(g_fn_sigs, &g_fn_sig_cap, g_fn_sig_count + 1, sizeof(FnSig));
    FnSig *sig = &g_fn_sigs[g_fn_sig_count++];
    memset(sig, 0, sizeof(*sig));
    sig->ret_type = ret_type;
    sig->param_count = param_count;
    int slots = param_count > 0 ? param_count : 1;
    sig->param_types = (VarType *)malloc(sizeof(VarType) * (size_t)slots);
    for (int i = 0; i < param_count; i++)
        sig->param_types[i] = param_types[i];
    return g_fn_sig_count - 1;
}

const FnSig *fn_sig_lookup(int sig_id) {
    if (sig_id < 0 || sig_id >= g_fn_sig_count)
        return NULL;
    return &g_fn_sigs[sig_id];
}

ASTNode *ast_new_field_access(ASTNode *object, const char *field) {
    ASTNode *node = ast_alloc(AST_FIELD_ACCESS);
    node->field_object = object;
    node->field_name = strdup(field);
    return node;
}

ASTNode *ast_new_field_assign(ASTNode *object, const char *field, ASTNode *value) {
    ASTNode *node = ast_alloc(AST_FIELD_ASSIGN);
    node->field_object = object;
    node->field_name = strdup(field);
    node->field_value = value;
    return node;
}

ASTNode *ast_new_method_call(ASTNode *receiver, const char *name, ASTNode **args, int arg_count) {
    ASTNode *node = ast_alloc(AST_METHOD_CALL);
    node->receiver = receiver;
    node->call_name = safe_strdup(name);
    node->args = args;
    node->arg_count = arg_count;
    return node;
}

void ast_add_stmt(ASTNode *block, ASTNode *stmt) {
    if (block->stmt_count >= block->stmt_cap) {
        block->stmt_cap *= 2;
        block->stmts = (ASTNode **)realloc(block->stmts, sizeof(ASTNode *) * block->stmt_cap);
    }
    block->stmts[block->stmt_count++] = stmt;
}

void ast_free(ASTNode *node) {
    if (!node)
        return;

    free(node->section_name);
    free(node->export_name);

    int i;
    switch (node->type) {
    case AST_IMPORT:
    case AST_USE:
        free(node->value);
        free(node->import_alias);
        break;

    case AST_PROGRAM:
        free(node->namespace_name);
        for (i = 0; i < node->stmt_count; i++) {
            ast_free(node->stmts[i]);
        }
        free(node->stmts);
        break;

    case AST_BLOCK:
        for (i = 0; i < node->stmt_count; i++) {
            ast_free(node->stmts[i]);
        }
        free(node->stmts);
        break;

    case AST_EXTERN_DECL:
        free(node->func_name);
        for (i = 0; i < node->param_count; i++) {
            ast_free(node->params[i]);
        }
        free(node->params);
        free(node->param_types);
        free(node->is_array_param);
        break;

    case AST_FUNC_DEF:
        free(node->func_name);
        free(node->owner_class);
        for (i = 0; i < node->param_count; i++) {
            ast_free(node->params[i]);
        }
        free(node->params);
        free(node->param_types);
        free(node->is_array_param);
        ast_free(node->func_body);
        if (node->func_type_params) {
            for (i = 0; i < node->func_type_param_count; i++)
                free(node->func_type_params[i]);
            free(node->func_type_params);
        }
        break;

    case AST_VAR_DECL:
        free(node->var_name);
        ast_free(node->var_init);
        ast_free(node->match_pattern);
        break;

    case AST_ARRAY_DECL:
        free(node->array_name);
        ast_free(node->array_init);
        break;

    case AST_ASSIGN:
        free(node->assign_name);
        ast_free(node->assign_expr);
        break;

    case AST_ARRAY_ASSIGN:
        free(node->array_assign_name);
        ast_free(node->array_index);
        ast_free(node->array_assign_expr);
        break;

    case AST_DEREF_ASSIGN:
        ast_free(node->deref_target);
        ast_free(node->deref_value);
        break;

    case AST_STRUCT_DECL:
        free(node->struct_name);
        free(node->base_name);
        for (i = 0; i < node->field_count; i++) {
            free(node->field_names[i]);
        }
        free(node->field_names);
        free(node->field_types);
        free(node->field_bit_widths);
        for (i = 0; i < node->method_count; i++) {
            ast_free(node->methods[i]);
        }
        free(node->methods);
        break;

    case AST_ENUM_DECL:
        free(node->enum_name);
        for (i = 0; i < node->enum_variant_count; i++) {
            free(node->enum_variant_names[i]);
            if (node->enum_variant_payload_types)
                free(node->enum_variant_payload_types[i]);
        }
        free(node->enum_variant_names);
        free(node->enum_variant_values);
        for (i = 0; i < node->enum_type_param_count; i++)
            free(node->enum_type_params[i]);
        free(node->enum_type_params);
        free(node->enum_variant_payload_types);
        free(node->enum_variant_payload_counts);
        break;

    case AST_ENUM_VARIANT:
        free(node->enum_name);
        free(node->value);
        for (i = 0; i < node->arg_count; i++)
            ast_free(node->args[i]);
        free(node->args);
        break;

    case AST_FIELD_ACCESS:
        ast_free(node->field_object);
        free(node->field_name);
        break;

    case AST_FIELD_ASSIGN:
        ast_free(node->field_object);
        free(node->field_name);
        ast_free(node->field_value);
        break;

    case AST_METHOD_CALL:
        ast_free(node->receiver);
        free(node->call_name);
        for (i = 0; i < node->arg_count; i++) {
            ast_free(node->args[i]);
        }
        free(node->args);
        break;

    case AST_IF:
        ast_free(node->if_cond);
        ast_free(node->if_body);
        ast_free(node->else_body);
        break;

    case AST_WHILE:
        ast_free(node->while_cond);
        ast_free(node->while_body);
        break;

    case AST_MATCH:
        ast_free(node->expr);
        for (i = 0; i < node->match_arm_count; i++)
            ast_free(node->match_arms[i]);
        free(node->match_arms);
        break;

    case AST_MATCH_ARM:
        free(node->value);
        for (i = 0; i < node->param_count; i++)
            ast_free(node->params[i]);
        free(node->params);
        ast_free(node->match_pattern);
        ast_free(node->expr);
        break;

    case AST_TUPLE_LIT:
        for (i = 0; i < node->arg_count; i++)
            ast_free(node->args[i]);
        free(node->args);
        break;

    case AST_RANGE:
        free(node->binary_op);
        ast_free(node->left);
        ast_free(node->right);
        break;

    case AST_QUESTION:
        ast_free(node->expr);
        break;

    case AST_RETURN:
    case AST_EXPR_STMT:
    case AST_DEFER:
    case AST_ERRDEFER:
    case AST_CAST:
        ast_free(node->expr);
        break;

    case AST_SIZEOF:
    case AST_ALIGNOF:
        break;

    case AST_OFFSETOF:
        free(node->field_name);
        break;

    case AST_STATIC_ASSERT:
        ast_free(node->expr);
        free(node->value);
        break;

    case AST_BINARY:
        free(node->binary_op);
        ast_free(node->left);
        ast_free(node->right);
        break;

    case AST_UNARY:
        free(node->unary_op);
        ast_free(node->unary_expr);
        break;

    case AST_NUMBER:
    case AST_FLOAT:
    case AST_IDENT:
    case AST_STRING:
    case AST_BUILD_CONST:
    case AST_RUNE:
    case AST_NULL:
    case AST_ASM:
        free(node->value);
        break;

    case AST_ARRAY_ACCESS:
        free(node->array_access_name);
        ast_free(node->array_access_index);
        break;

    case AST_FUNC_CALL:
        free(node->call_name);
        for (i = 0; i < node->arg_count; i++) {
            ast_free(node->args[i]);
        }
        free(node->args);
        break;

    case AST_TYPE_DECL:
        free(node->type_decl_name);
        if (node->type_params) {
            for (i = 0; i < node->type_param_count; i++)
                free(node->type_params[i]);
            free(node->type_params);
        }
        ast_free(node->type_body);
        break;

    default:
        break;
    }

    free(node);
}

/* ---- type alias registry and generic monomorphization (ADR-0028) ---- */

static TypeAliasDef *g_type_aliases = NULL;
static int g_type_alias_count = 0;
static int g_type_alias_cap = 0;

static unsigned int fnv1a_32(const char *str) {
    unsigned int hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)str; *p; p++) {
        hash ^= (unsigned int)*p;
        hash *= 16777619u;
    }
    return hash;
}

static const char *type_arg_display_name(const TypeArg *a) {
    if (type_is_aggregate(a->type)) {
        const char *n = type_agg_name_deep(a->type);
        if (n)
            return n;
        return type_is_enum(a->type) ? "enum" : "struct";
    }
    return var_type_name(a->type);
}

static char *generic_canonical_name(const TypeArg *args, int arg_count) {
    size_t len = 1;
    for (int i = 0; i < arg_count; i++)
        len += strlen(type_arg_display_name(&args[i])) + 1;
    char *buf = (char *)malloc(len);
    if (!buf)
        return NULL;
    size_t off = 0;
    for (int i = 0; i < arg_count; i++) {
        if (i > 0)
            buf[off++] = ',';
        const char *disp = type_arg_display_name(&args[i]);
        size_t n = strlen(disp);
        memcpy(buf + off, disp, n);
        off += n;
    }
    buf[off] = '\0';
    return buf;
}

static void type_alias_def_free(TypeAliasDef *def) {
    ast_free(def->template_struct);
    def->template_struct = NULL;
    free(def->name);
    if (def->param_names) {
        for (int i = 0; i < def->param_count; i++)
            free(def->param_names[i]);
        free(def->param_names);
    }
}

void type_alias_register(ASTNode *decl) {
    if (!decl || decl->type != AST_TYPE_DECL)
        return;
    for (int i = 0; i < g_type_alias_count; i++) {
        if (strcmp(g_type_aliases[i].name, decl->type_decl_name) == 0) {
            type_alias_def_free(&g_type_aliases[i]);
            g_type_aliases[i] = g_type_aliases[--g_type_alias_count];
            break;
        }
    }
    g_type_aliases = (TypeAliasDef *)grow_array(g_type_aliases, &g_type_alias_cap,
                                                g_type_alias_count + 1, sizeof(TypeAliasDef));
    TypeAliasDef *def = &g_type_aliases[g_type_alias_count++];
    memset(def, 0, sizeof(*def));
    def->name = strdup(decl->type_decl_name);
    def->param_count = decl->type_param_count;
    if (decl->type_param_count > 0) {
        def->param_names = (char **)malloc(sizeof(char *) * decl->type_param_count);
        for (int i = 0; i < decl->type_param_count; i++)
            def->param_names[i] = strdup(decl->type_params[i]);
    }
    def->template_struct = NULL;
    if (decl->type_body) {
        if (decl->type_param_count > 0) {
            TypeArg *identity = (TypeArg *)calloc((size_t)decl->type_param_count, sizeof(TypeArg));
            if (identity) {
                for (int k = 0; k < decl->type_param_count; k++)
                    identity[k].type = type_make_param(k);
                def->template_struct =
                    ast_clone_subst(decl->type_body, identity, decl->type_param_count);
                free(identity);
            }
        } else {
            def->template_struct = ast_clone_subst(decl->type_body, NULL, 0);
        }
    }
    def->alias_type = decl->alias_target_type;
}

TypeAliasDef *type_alias_lookup(const char *name) {
    for (int i = 0; i < g_type_alias_count; i++) {
        if (strcmp(g_type_aliases[i].name, name) == 0)
            return &g_type_aliases[i];
    }
    return NULL;
}

char *generic_mangled_name(const char *base, const TypeArg *args, int arg_count) {
    char *canonical = generic_canonical_name(args, arg_count);
    if (!canonical)
        return NULL;
    unsigned int hash = fnv1a_32(canonical);
    free(canonical);
    size_t len = strlen(base) + 16;
    char *mangled = (char *)malloc(len);
    if (mangled)
        snprintf(mangled, len, "%s__T%08x", base, hash);
    return mangled;
}

char *generic_struct_instantiate(TypeAliasDef *def, const TypeArg *args, int arg_count) {
    if (!def || !def->template_struct || arg_count != def->param_count)
        return NULL;
    char *mangled = generic_mangled_name(def->name, args, arg_count);
    if (!mangled)
        return NULL;
    if (struct_registry_lookup(mangled) != NULL)
        return mangled;

    ASTNode *inst = ast_clone_subst(def->template_struct, args, arg_count);
    if (!inst) {
        free(mangled);
        return NULL;
    }
    free(inst->struct_name);
    inst->struct_name = strdup(mangled);
    struct_registry_register(inst, "");
    ast_free(inst);
    return mangled;
}

char *generic_enum_instantiate(EnumDef *def, const TypeArg *args, int arg_count) {
    if (!def || !def->template_decl || arg_count != def->param_count)
        return NULL;
    char *mangled = generic_mangled_name(def->name, args, arg_count);
    if (!mangled)
        return NULL;
    if (enum_registry_lookup(mangled) != NULL)
        return mangled;

    ASTNode *inst = ast_clone_subst(def->template_decl, args, arg_count);
    if (!inst) {
        free(mangled);
        return NULL;
    }
    free(inst->enum_name);
    inst->enum_name = strdup(mangled);
    /* 单态化实例不再带类型参数，注册表 param_count 必须为 0（ADR-0037） */
    for (int k = 0; k < inst->enum_type_param_count; k++)
        free(inst->enum_type_params[k]);
    free(inst->enum_type_params);
    inst->enum_type_params = NULL;
    inst->enum_type_param_count = 0;
    enum_registry_register(inst);
    ast_free(inst);
    return mangled;
}

void type_alias_reset(void) {
    for (int i = 0; i < g_type_alias_count; i++)
        type_alias_def_free(&g_type_aliases[i]);
    free(g_type_aliases);
    g_type_aliases = NULL;
    g_type_alias_count = 0;
    g_type_alias_cap = 0;
}

static VarType subst_var_type(VarType t, const TypeArg *args, int argc) {
    if (type_is_param(t) || type_is_param_ptr(t)) {
        int k = type_param_index(t);
        if (k >= argc)
            return TYPE_VOID;
        return type_is_param_ptr(t) ? type_make_pointer(args[k].type) : args[k].type;
    }
    return t;
}

ASTNode *ast_clone_subst(const ASTNode *node, const TypeArg *args, int argc) {
    if (!node)
        return NULL;
    ASTNode *n = ast_alloc(node->type);
    n->line = node->line;
    n->var_type = subst_var_type(node->var_type, args, argc);
    n->is_exported = node->is_exported;
    n->visibility = node->visibility;
    n->has_explicit_vis = node->has_explicit_vis;
    n->is_external_global = node->is_external_global;
    n->is_extern_let = node->is_extern_let;
    n->is_extern_immut = node->is_extern_immut;
    n->is_linker_symbol = node->is_linker_symbol;
    n->struct_layout = node->struct_layout;
    n->explicit_align = node->explicit_align;
    n->is_must_use = node->is_must_use;
    n->is_naked = node->is_naked;
    n->is_interrupt = node->is_interrupt;
    n->is_panic_handler = node->is_panic_handler;
    n->is_unsafe = node->is_unsafe;
    n->call_abi = node->call_abi;

    int i;
    switch (node->type) {
    case AST_IMPORT:
    case AST_USE:
        n->value = safe_strdup(node->value);
        n->import_alias = node->import_alias ? strdup(node->import_alias) : NULL;
        break;

    case AST_PROGRAM:
        n->namespace_name = node->namespace_name ? strdup(node->namespace_name) : NULL;
        n->namespace_line = node->namespace_line;
        n->stmt_count = node->stmt_count;
        n->stmt_cap = node->stmt_count;
        n->stmts =
            (ASTNode **)malloc(sizeof(ASTNode *) * (node->stmt_count ? node->stmt_count : 1));
        for (i = 0; i < node->stmt_count; i++)
            n->stmts[i] = ast_clone_subst(node->stmts[i], args, argc);
        break;

    case AST_BLOCK:
        n->stmt_count = node->stmt_count;
        n->stmt_cap = node->stmt_count;
        n->stmts =
            (ASTNode **)malloc(sizeof(ASTNode *) * (node->stmt_count ? node->stmt_count : 1));
        for (i = 0; i < node->stmt_count; i++)
            n->stmts[i] = ast_clone_subst(node->stmts[i], args, argc);
        break;

    case AST_EXTERN_DECL:
        n->func_name = safe_strdup(node->func_name);
        n->func_ret_type = subst_var_type(node->func_ret_type, args, argc);
        n->param_count = node->param_count;
        n->is_extern_decl = node->is_extern_decl;
        n->params =
            (ASTNode **)malloc(sizeof(ASTNode *) * (node->param_count ? node->param_count : 1));
        for (i = 0; i < node->param_count; i++)
            n->params[i] = ast_clone_subst(node->params[i], args, argc);
        if (node->param_count) {
            n->param_types = (VarType *)malloc(sizeof(VarType) * node->param_count);
            n->is_array_param = (int *)malloc(sizeof(int) * node->param_count);
            for (i = 0; i < node->param_count; i++) {
                n->param_types[i] = subst_var_type(node->param_types[i], args, argc);
                n->is_array_param[i] = node->is_array_param[i];
            }
        }
        break;

    case AST_FUNC_DEF:
        n->func_name = safe_strdup(node->func_name);
        n->owner_class = node->owner_class ? strdup(node->owner_class) : NULL;
        n->func_ret_type = subst_var_type(node->func_ret_type, args, argc);
        n->param_count = node->param_count;
        n->params =
            (ASTNode **)malloc(sizeof(ASTNode *) * (node->param_count ? node->param_count : 1));
        for (i = 0; i < node->param_count; i++)
            n->params[i] = ast_clone_subst(node->params[i], args, argc);
        if (node->param_count) {
            n->param_types = (VarType *)malloc(sizeof(VarType) * node->param_count);
            n->is_array_param = (int *)malloc(sizeof(int) * node->param_count);
            for (i = 0; i < node->param_count; i++) {
                n->param_types[i] = subst_var_type(node->param_types[i], args, argc);
                n->is_array_param[i] = node->is_array_param[i];
            }
        }
        n->func_body = ast_clone_subst(node->func_body, args, argc);
        if (node->func_type_param_count > 0) {
            n->func_type_param_count = node->func_type_param_count;
            n->func_type_params = (char **)malloc(sizeof(char *) * node->func_type_param_count);
            for (i = 0; i < node->func_type_param_count; i++)
                n->func_type_params[i] = strdup(node->func_type_params[i]);
        }
        break;

    case AST_VAR_DECL:
        n->var_name = safe_strdup(node->var_name);
        n->var_init = ast_clone_subst(node->var_init, args, argc);
        n->match_pattern = ast_clone_subst(node->match_pattern, args, argc);
        break;

    case AST_ARRAY_DECL:
        n->array_name = safe_strdup(node->array_name);
        n->array_size = node->array_size;
        n->array_init = ast_clone_subst(node->array_init, args, argc);
        break;

    case AST_ASSIGN:
        n->assign_name = safe_strdup(node->assign_name);
        n->assign_expr = ast_clone_subst(node->assign_expr, args, argc);
        break;

    case AST_ARRAY_ASSIGN:
        n->array_assign_name = safe_strdup(node->array_assign_name);
        n->array_index = ast_clone_subst(node->array_index, args, argc);
        n->array_assign_expr = ast_clone_subst(node->array_assign_expr, args, argc);
        break;

    case AST_DEREF_ASSIGN:
        n->deref_target = ast_clone_subst(node->deref_target, args, argc);
        n->deref_value = ast_clone_subst(node->deref_value, args, argc);
        break;

    case AST_STRUCT_DECL:
        n->struct_name = safe_strdup(node->struct_name);
        n->base_name = node->base_name ? strdup(node->base_name) : NULL;
        n->is_class = node->is_class;
        n->is_linear = node->is_linear;
        n->is_union = node->is_union;
        n->is_must_use = node->is_must_use;
        n->struct_layout = node->struct_layout;
        n->explicit_align = node->explicit_align;
        n->field_count = node->field_count;
        n->struct_size = node->struct_size;
        n->field_names =
            (char **)malloc(sizeof(char *) * (node->field_count ? node->field_count : 1));
        n->field_types =
            (VarType *)malloc(sizeof(VarType) * (node->field_count ? node->field_count : 1));
        n->field_bit_widths =
            (int *)calloc((size_t)(node->field_count ? node->field_count : 1), sizeof(int));
        for (i = 0; i < node->field_count; i++) {
            n->field_names[i] = strdup(node->field_names[i]);
            n->field_types[i] = subst_var_type(node->field_types[i], args, argc);
            if (node->field_bit_widths)
                n->field_bit_widths[i] = node->field_bit_widths[i];
        }
        n->method_count = node->method_count;
        n->methods =
            (ASTNode **)malloc(sizeof(ASTNode *) * (node->method_count ? node->method_count : 1));
        for (i = 0; i < node->method_count; i++)
            n->methods[i] = ast_clone_subst(node->methods[i], args, argc);
        break;

    case AST_ENUM_DECL:
        n->enum_name = safe_strdup(node->enum_name);
        n->is_linear = node->is_linear;
        n->enum_variant_count = node->enum_variant_count;
        n->enum_variant_names = (char **)malloc(
            sizeof(char *) * (node->enum_variant_count ? node->enum_variant_count : 1));
        n->enum_variant_values =
            (int *)malloc(sizeof(int) * (node->enum_variant_count ? node->enum_variant_count : 1));
        for (i = 0; i < node->enum_variant_count; i++) {
            n->enum_variant_names[i] = strdup(node->enum_variant_names[i]);
            n->enum_variant_values[i] = node->enum_variant_values[i];
        }
        if (node->enum_type_param_count > 0) {
            n->enum_type_param_count = node->enum_type_param_count;
            n->enum_type_params = (char **)malloc(sizeof(char *) * node->enum_type_param_count);
            for (i = 0; i < node->enum_type_param_count; i++)
                n->enum_type_params[i] = strdup(node->enum_type_params[i]);
        }
        if (node->enum_variant_payload_counts) {
            n->enum_variant_payload_counts = (int *)malloc(
                sizeof(int) * (node->enum_variant_count ? node->enum_variant_count : 1));
            n->enum_variant_payload_types = (VarType **)calloc(
                node->enum_variant_count ? node->enum_variant_count : 1, sizeof(VarType *));
            for (i = 0; i < node->enum_variant_count; i++) {
                int pc = node->enum_variant_payload_counts[i];
                n->enum_variant_payload_counts[i] = pc;
                if (pc > 0) {
                    n->enum_variant_payload_types[i] = (VarType *)malloc(sizeof(VarType) * pc);
                    for (int j = 0; j < pc; j++) {
                        VarType pt = node->enum_variant_payload_types[i][j];
                        n->enum_variant_payload_types[i][j] = subst_var_type(pt, args, argc);
                    }
                }
            }
        }
        break;

    case AST_ENUM_VARIANT:
        n->enum_name = safe_strdup(node->enum_name);
        n->value = safe_strdup(node->value);
        if (node->arg_count > 0) {
            n->arg_count = node->arg_count;
            n->args = (ASTNode **)malloc(sizeof(ASTNode *) * node->arg_count);
            for (i = 0; i < node->arg_count; i++)
                n->args[i] = ast_clone_subst(node->args[i], args, argc);
        }
        break;

    case AST_FIELD_ACCESS:
        n->field_object = ast_clone_subst(node->field_object, args, argc);
        n->field_name = safe_strdup(node->field_name);
        break;

    case AST_FIELD_ASSIGN:
        n->field_object = ast_clone_subst(node->field_object, args, argc);
        n->field_name = safe_strdup(node->field_name);
        n->field_value = ast_clone_subst(node->field_value, args, argc);
        break;

    case AST_METHOD_CALL:
        n->receiver = ast_clone_subst(node->receiver, args, argc);
        n->call_name = safe_strdup(node->call_name);
        n->arg_count = node->arg_count;
        n->args = (ASTNode **)malloc(sizeof(ASTNode *) * (node->arg_count ? node->arg_count : 1));
        for (i = 0; i < node->arg_count; i++)
            n->args[i] = ast_clone_subst(node->args[i], args, argc);
        break;

    case AST_IF:
        n->if_cond = ast_clone_subst(node->if_cond, args, argc);
        n->if_body = ast_clone_subst(node->if_body, args, argc);
        n->else_body = ast_clone_subst(node->else_body, args, argc);
        break;

    case AST_WHILE:
        n->while_cond = ast_clone_subst(node->while_cond, args, argc);
        n->while_body = ast_clone_subst(node->while_body, args, argc);
        break;

    case AST_MATCH:
        n->expr = ast_clone_subst(node->expr, args, argc);
        n->var_type = node->var_type;
        n->match_arm_count = node->match_arm_count;
        if (node->match_arm_count > 0) {
            n->match_arms = (ASTNode **)malloc(sizeof(ASTNode *) * node->match_arm_count);
            for (i = 0; i < node->match_arm_count; i++)
                n->match_arms[i] = ast_clone_subst(node->match_arms[i], args, argc);
        }
        break;

    case AST_MATCH_ARM:
        n->value = safe_strdup(node->value);
        n->expr = ast_clone_subst(node->expr, args, argc);
        n->match_pattern = ast_clone_subst(node->match_pattern, args, argc);
        n->param_count = node->param_count;
        if (node->param_count > 0) {
            n->params = (ASTNode **)malloc(sizeof(ASTNode *) * node->param_count);
            for (i = 0; i < node->param_count; i++)
                n->params[i] = ast_clone_subst(node->params[i], args, argc);
        }
        break;

    case AST_TUPLE_LIT:
        n->var_type = node->var_type;
        n->arg_count = node->arg_count;
        if (node->arg_count > 0) {
            n->args = (ASTNode **)malloc(sizeof(ASTNode *) * node->arg_count);
            for (i = 0; i < node->arg_count; i++)
                n->args[i] = ast_clone_subst(node->args[i], args, argc);
        }
        break;

    case AST_RANGE:
        n->binary_op = safe_strdup(node->binary_op);
        n->left = ast_clone_subst(node->left, args, argc);
        n->right = ast_clone_subst(node->right, args, argc);
        break;

    case AST_QUESTION:
        n->expr = ast_clone_subst(node->expr, args, argc);
        n->var_type = node->var_type;
        break;

    case AST_RETURN:
    case AST_EXPR_STMT:
    case AST_DEFER:
    case AST_ERRDEFER:
        n->expr = ast_clone_subst(node->expr, args, argc);
        break;

    case AST_CAST:
        n->expr = ast_clone_subst(node->expr, args, argc);
        break;

    case AST_SIZEOF:
    case AST_ALIGNOF:
        break;

    case AST_OFFSETOF:
        n->field_name = safe_strdup(node->field_name);
        break;

    case AST_STATIC_ASSERT:
        n->expr = ast_clone_subst(node->expr, args, argc);
        n->value = safe_strdup(node->value);
        break;

    case AST_BINARY:
        n->binary_op = safe_strdup(node->binary_op);
        n->left = ast_clone_subst(node->left, args, argc);
        n->right = ast_clone_subst(node->right, args, argc);
        break;

    case AST_UNARY:
        n->unary_op = safe_strdup(node->unary_op);
        n->unary_expr = ast_clone_subst(node->unary_expr, args, argc);
        break;

    case AST_NUMBER:
    case AST_FLOAT:
    case AST_IDENT:
    case AST_STRING:
    case AST_RUNE:
    case AST_NULL:
    case AST_ASM:
        n->value = safe_strdup(node->value);
        break;

    case AST_BUILD_CONST:
        n->value = safe_strdup(node->value);
        n->value_len = node->value_len;
        break;

    case AST_ARRAY_ACCESS:
        n->array_access_name = safe_strdup(node->array_access_name);
        n->array_access_index = ast_clone_subst(node->array_access_index, args, argc);
        break;

    case AST_FUNC_CALL:
        n->call_name = safe_strdup(node->call_name);
        n->arg_count = node->arg_count;
        n->args = (ASTNode **)malloc(sizeof(ASTNode *) * (node->arg_count ? node->arg_count : 1));
        for (i = 0; i < node->arg_count; i++)
            n->args[i] = ast_clone_subst(node->args[i], args, argc);
        break;

    case AST_TYPE_DECL:
        n->type_decl_name = safe_strdup(node->type_decl_name);
        n->type_param_count = node->type_param_count;
        if (node->type_param_count > 0) {
            n->type_params = (char **)malloc(sizeof(char *) * node->type_param_count);
            for (i = 0; i < node->type_param_count; i++)
                n->type_params[i] = strdup(node->type_params[i]);
        }
        n->type_body = ast_clone_subst(node->type_body, args, argc);
        n->alias_target_type = subst_var_type(node->alias_target_type, args, argc);
        break;

    default:
        break;
    }

    return n;
}
static void print_indent(int indent) {
    for (int i = 0; i < indent; i++)
        printf("  ");
}

void ast_print(ASTNode *node, int indent) {
    if (!node)
        return;
    print_indent(indent);

    switch (node->type) {
    case AST_IMPORT:
        printf("IMPORT: %s\n", node->value);
        break;

    case AST_USE:
        printf("USE: %s\n", node->value);
        break;

    case AST_PROGRAM:
        if (node->namespace_name)
            printf("PROGRAM: %s\n", node->namespace_name);
        else
            printf("PROGRAM\n");
        for (int i = 0; i < node->stmt_count; i++)
            ast_print(node->stmts[i], indent + 1);
        break;

    case AST_EXTERN_DECL:
        printf("EXTERN_DECL: %s %s (params: %d)\n", var_type_name(node->func_ret_type),
               node->func_name, node->param_count);
        break;

    case AST_FUNC_DEF:
        printf("FUNC_DEF: %s %s (params: %d)\n", var_type_name(node->func_ret_type),
               node->func_name, node->param_count);
        ast_print(node->func_body, indent + 1);
        break;

    case AST_BLOCK:
        printf("BLOCK\n");
        for (int i = 0; i < node->stmt_count; i++)
            ast_print(node->stmts[i], indent + 1);
        break;

    case AST_VAR_DECL:
        printf("VAR_DECL: %s %s\n", var_type_name(node->var_type), node->var_name);
        if (node->var_init)
            ast_print(node->var_init, indent + 1);
        break;

    case AST_ARRAY_DECL:
        printf("ARRAY_DECL: %s %s[%d]\n", var_type_name(node->var_type), node->array_name,
               node->array_size);
        break;

    case AST_ASSIGN:
        printf("ASSIGN: %s\n", node->assign_name);
        ast_print(node->assign_expr, indent + 1);
        break;

    case AST_ARRAY_ASSIGN:
        printf("ARRAY_ASSIGN: %s\n", node->array_assign_name);
        ast_print(node->array_index, indent + 1);
        ast_print(node->array_assign_expr, indent + 1);
        break;

    case AST_DEREF_ASSIGN:
        printf("DEREFERENCE_ASSIGN\n");
        ast_print(node->deref_target, indent + 1);
        ast_print(node->deref_value, indent + 1);
        break;

    case AST_IF:
        printf("IF\n");
        printf("  COND:\n");
        ast_print(node->if_cond, indent + 2);
        printf("  THEN:\n");
        ast_print(node->if_body, indent + 2);
        if (node->else_body) {
            printf("  ELSE:\n");
            ast_print(node->else_body, indent + 2);
        }
        break;

    case AST_WHILE:
        printf("WHILE\n");
        ast_print(node->while_cond, indent + 1);
        ast_print(node->while_body, indent + 1);
        break;

    case AST_MATCH:
        printf("MATCH\n");
        printf("  SCRUTINEE:\n");
        ast_print(node->expr, indent + 2);
        for (int mi = 0; mi < node->match_arm_count; mi++) {
            printf("  ARM:\n");
            ast_print(node->match_arms[mi], indent + 2);
        }
        break;

    case AST_MATCH_ARM:
        printf("MATCH_ARM: %s\n", node->value ? node->value : "");
        if (node->match_pattern) {
            print_indent(indent + 1);
            printf("PAT:\n");
            ast_print(node->match_pattern, indent + 2);
        }
        for (int bi = 0; bi < node->param_count; bi++) {
            print_indent(indent + 1);
            printf("BIND:\n");
            ast_print(node->params[bi], indent + 2);
        }
        printf("  BODY:\n");
        ast_print(node->expr, indent + 2);
        break;

    case AST_TUPLE_LIT:
        printf("TUPLE_LIT (elems: %d)\n", node->arg_count);
        for (int ti = 0; ti < node->arg_count; ti++)
            ast_print(node->args[ti], indent + 1);
        break;

    case AST_RANGE:
        printf("RANGE: %s\n", node->binary_op ? node->binary_op : "..");
        ast_print(node->left, indent + 1);
        ast_print(node->right, indent + 1);
        break;

    case AST_QUESTION:
        printf("QUESTION\n");
        ast_print(node->expr, indent + 1);
        break;

    case AST_RETURN:
        printf("RETURN\n");
        if (node->expr)
            ast_print(node->expr, indent + 1);
        break;
    case AST_CONTINUE:
        printf("CONTINUE\n");
        break;
    case AST_BREAK:
        printf("BREAK\n");
        break;
    case AST_ASM:
        printf("ASM: %d bytes\n", (int)strlen(node->value));
        break;
    case AST_DEFER:
        printf("DEFER\n");
        ast_print(node->expr, indent + 1);
        break;
    case AST_ERRDEFER:
        printf("ERRDEFER\n");
        ast_print(node->expr, indent + 1);
        break;

    case AST_EXPR_STMT:
        printf("EXPR_STMT\n");
        ast_print(node->expr, indent + 1);
        break;

    case AST_BINARY:
        printf("BINARY: %s\n", node->binary_op);
        ast_print(node->left, indent + 1);
        ast_print(node->right, indent + 1);
        break;

    case AST_UNARY:
        printf("UNARY: %s\n", node->unary_op);
        ast_print(node->unary_expr, indent + 1);
        break;

    case AST_CAST:
        printf("CAST: %s\n", var_type_name(node->var_type));
        ast_print(node->expr, indent + 1);
        break;

    case AST_SIZEOF: {
        const char *agg = type_agg_name_deep(node->var_type);
        printf("SIZEOF: %s\n", agg ? agg : var_type_name(node->var_type));
        break;
    }

    case AST_ALIGNOF: {
        const char *agg = type_agg_name_deep(node->var_type);
        printf("ALIGNOF: %s\n", agg ? agg : var_type_name(node->var_type));
        break;
    }

    case AST_OFFSETOF: {
        const char *agg = type_agg_name_deep(node->var_type);
        printf("OFFSETOF: %s.%s\n", agg ? agg : "", node->field_name ? node->field_name : "");
        break;
    }

    case AST_STATIC_ASSERT:
        printf("STATIC_ASSERT%s%s\n", node->value ? ": " : "", node->value ? node->value : "");
        ast_print(node->expr, indent + 1);
        break;

    case AST_NULL:
        printf("NULL\n");
        break;

    case AST_NUMBER:
        printf("NUMBER: %s\n", node->value);
        break;

    case AST_FLOAT:
        printf("FLOAT: %s\n", node->value);
        break;

    case AST_STRING:
        printf("STRING: \"%s\"\n", node->value);
        break;

    case AST_BUILD_CONST:
        printf("BUILD_CONST: \"%s\"\n", node->value);
        break;

    case AST_RUNE:
        printf("RUNE: %s\n", node->value);
        break;

    case AST_IDENT:
        printf("IDENT: %s\n", node->value);
        break;

    case AST_ARRAY_ACCESS:
        printf("ARRAY_ACCESS: %s\n", node->array_access_name);
        ast_print(node->array_access_index, indent + 1);
        break;

    case AST_FUNC_CALL:
        printf("FUNC_CALL: %s\n", node->call_name);
        for (int i = 0; i < node->arg_count; i++)
            ast_print(node->args[i], indent + 1);
        break;

    case AST_STRUCT_DECL:
        printf("%s_DECL: %s%s (fields: %d, size: %d)\n", node->is_class ? "CLASS" : "STRUCT",
               node->struct_name, node->base_name ? " (extends)" : "", node->field_count,
               node->struct_size);
        if (node->base_name) {
            print_indent(indent + 1);
            printf("BASE: %s\n", node->base_name);
        }
        for (int i = 0; i < node->field_count; i++) {
            print_indent(indent + 1);
            const char *fn = type_agg_name_deep(node->field_types[i]);
            if (fn)
                printf("FIELD: %s : %s (%s)\n", node->field_names[i],
                       var_type_name(node->field_types[i]), fn);
            else
                printf("FIELD: %s : %s\n", node->field_names[i],
                       var_type_name(node->field_types[i]));
        }
        for (int i = 0; i < node->method_count; i++) {
            print_indent(indent + 1);
            printf("METHOD:\n");
            ast_print(node->methods[i], indent + 2);
        }
        break;

    case AST_ENUM_DECL:
        printf("ENUM_DECL: %s (variants: %d)\n", node->enum_name, node->enum_variant_count);
        for (int i = 0; i < node->enum_variant_count; i++) {
            print_indent(indent + 1);
            printf("VARIANT: %s = %d\n", node->enum_variant_names[i], node->enum_variant_values[i]);
        }
        break;

    case AST_ENUM_VARIANT:
        printf("ENUM_VARIANT: %s.%s\n", node->enum_name, node->value);
        break;

    case AST_FIELD_ACCESS:
        printf("FIELD_ACCESS: %s\n", node->field_name);
        ast_print(node->field_object, indent + 1);
        break;

    case AST_FIELD_ASSIGN:
        printf("FIELD_ASSIGN: %s\n", node->field_name);
        ast_print(node->field_object, indent + 1);
        ast_print(node->field_value, indent + 1);
        break;

    case AST_METHOD_CALL:
        printf("METHOD_CALL: %s (args: %d)\n", node->call_name, node->arg_count);
        print_indent(indent + 1);
        printf("RECEIVER:\n");
        ast_print(node->receiver, indent + 2);
        for (int i = 0; i < node->arg_count; i++)
            ast_print(node->args[i], indent + 1);
        break;

    default:
        printf("UNKNOWN\n");
        break;
    }
}
