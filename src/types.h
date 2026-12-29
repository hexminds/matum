#ifndef MATUM_TYPES_H
#define MATUM_TYPES_H

#include <stdint.h>

/* Interned TypeId / TypeTable (ADR-0057, NP-09 / T3a).
 *
 * Primitive type IDs 0..21 are reserved to match the legacy VarType enum values
 * exactly. Slots 22..63 are reserved for future primitive types (e.g. str, rune,
 * unit, never). All composite and qualified types are interned dynamically from
 * TYPE_DYNAMIC_BASE upward with no 8-bit field limits or bitmask collisions.
 */
typedef uint32_t TypeId;

#define TYPE_ID_INVALID 0xFFFFFFFFu
#define TYPE_PRIM_COUNT 22u
#define TYPE_DYNAMIC_BASE 64u

typedef enum {
    TYK_PRIM = 0,
    TYK_POINTER,
    TYK_POINTER_IMMUT,
    TYK_REF,
    TYK_MREF,
    TYK_CONST,
    TYK_FN,
    TYK_PARAM,
    /* Reserved for S3 nominal/aggregate convergence */
    TYK_STRUCT,
    TYK_ENUM,
    TYK_ARRAY,
} TypeKind;

typedef struct {
    TypeKind kind;
    TypeId inner;   /* pointee / referent / wrapped / element type */
    uint32_t index; /* fn sig_id, generic param index, or nominal id */
    uint64_t len;   /* array length (TYK_ARRAY) */
} TypeDesc;

void type_table_reset(void);
TypeId type_table_intern(const TypeDesc *desc);
const TypeDesc *type_table_get(TypeId id);
uint32_t type_table_count(void);

TypeId type_table_make_unary(TypeKind kind, TypeId inner);
TypeId type_table_make_indexed(TypeKind kind, uint32_t index);

#endif /* MATUM_TYPES_H */
