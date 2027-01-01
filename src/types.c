/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static TypeDesc *g_dyn_descs = NULL;
static uint32_t g_dyn_count = 0;
static uint32_t g_dyn_cap = 0;

/* Open-addressing hash table: entry stores (dyn_index + 1), 0 = empty. */
static uint32_t *g_buckets = NULL;
static uint32_t g_bucket_cap = 0;

/* Pre-populated descriptors for reserved primitive IDs 0..TYPE_PRIM_COUNT-1. */
static TypeDesc g_prim_descs[TYPE_PRIM_COUNT];
static int g_prims_inited = 0;

static void init_prims(void) {
    if (g_prims_inited)
        return;
    for (uint32_t i = 0; i < TYPE_PRIM_COUNT; i++) {
        g_prim_descs[i].kind = TYK_PRIM;
        g_prim_descs[i].inner = 0;
        g_prim_descs[i].index = i;
        g_prim_descs[i].len = 0;
        g_prim_descs[i].name = NULL;
    }
    g_prims_inited = 1;
}

static uint64_t hash_mix(uint64_t h, uint64_t v) {
    for (int i = 0; i < 8; i++) {
        h ^= (v & 0xFFu);
        h *= 1099511628211ULL;
        v >>= 8;
    }
    return h;
}

static uint64_t hash_name(uint64_t h, const char *s) {
    if (!s)
        return hash_mix(h, 0xFFFFFFFFu);
    while (*s) {
        h ^= (unsigned char)*s++;
        h *= 1099511628211ULL;
    }
    h ^= 0;
    h *= 1099511628211ULL;
    return h;
}

static uint64_t hash_desc(const TypeDesc *d) {
    uint64_t h = 14695981039346656037ULL;
    h = hash_mix(h, (uint64_t)d->kind);
    h = hash_mix(h, (uint64_t)d->inner);
    h = hash_mix(h, (uint64_t)d->index);
    h = hash_mix(h, d->len);
    h = hash_name(h, d->name);
    return h;
}

static int desc_equal(const TypeDesc *a, const TypeDesc *b) {
    if (a->kind != b->kind || a->inner != b->inner || a->index != b->index || a->len != b->len)
        return 0;
    if (a->name == b->name)
        return 1;
    if (!a->name || !b->name)
        return 0;
    return strcmp(a->name, b->name) == 0;
}

typedef struct {
    TypeKind kind;
    char *name;
    TypeId id;
} NominalSlot;

static NominalSlot *g_nominals = NULL;
static uint32_t g_nominal_count = 0;
static uint32_t g_nominal_cap = 0;
static TypeNominalResolver g_nominal_resolver = NULL;

void type_table_set_nominal_resolver(TypeNominalResolver resolver) {
    g_nominal_resolver = resolver;
}

static const char *nominal_resolve(TypeKind kind, const char *name) {
    if (!name)
        return NULL;
    if (g_nominal_resolver) {
        const char *r = g_nominal_resolver(kind, name);
        if (r && r[0])
            return r;
    }
    return name;
}

static int rehash(uint32_t new_cap) {
    uint32_t *nb = (uint32_t *)calloc((size_t)new_cap, sizeof(uint32_t));
    if (!nb) {
        fprintf(stderr, "error: out of memory growing type hash table\n");
        return 0;
    }
    uint32_t mask = new_cap - 1u;
    for (uint32_t i = 0; i < g_dyn_count; i++) {
        uint32_t slot = (uint32_t)(hash_desc(&g_dyn_descs[i]) & mask);
        while (nb[slot] != 0)
            slot = (slot + 1u) & mask;
        nb[slot] = i + 1u;
    }
    free(g_buckets);
    g_buckets = nb;
    g_bucket_cap = new_cap;
    return 1;
}

void type_table_reset(void) {
    for (uint32_t i = 0; i < g_nominal_count; i++)
        free(g_nominals[i].name);
    free(g_nominals);
    g_nominals = NULL;
    g_nominal_count = 0;
    g_nominal_cap = 0;
    free(g_dyn_descs);
    g_dyn_descs = NULL;
    g_dyn_count = 0;
    g_dyn_cap = 0;
    free(g_buckets);
    g_buckets = NULL;
    g_bucket_cap = 0;
}

TypeId type_table_intern(const TypeDesc *desc) {
    init_prims();
    if (!desc)
        return TYPE_ID_INVALID;
    if (desc->kind == TYK_PRIM && desc->index < TYPE_PRIM_COUNT)
        return (TypeId)desc->index;

    if (g_bucket_cap == 0) {
        if (!rehash(256u))
            return TYPE_ID_INVALID;
    } else if ((uint64_t)(g_dyn_count + 1u) * 10ULL >= (uint64_t)g_bucket_cap * 7ULL) {
        if (g_bucket_cap > 0x40000000u || !rehash(g_bucket_cap * 2u))
            return TYPE_ID_INVALID;
    }

    uint32_t mask = g_bucket_cap - 1u;
    uint32_t slot = (uint32_t)(hash_desc(desc) & mask);
    while (g_buckets[slot] != 0) {
        uint32_t idx = g_buckets[slot] - 1u;
        if (desc_equal(&g_dyn_descs[idx], desc))
            return TYPE_DYNAMIC_BASE + idx;
        slot = (slot + 1u) & mask;
    }

    if (g_dyn_count >= g_dyn_cap) {
        uint32_t new_cap = g_dyn_cap == 0 ? 128u : g_dyn_cap * 2u;
        TypeDesc *nd = (TypeDesc *)realloc(g_dyn_descs, (size_t)new_cap * sizeof(TypeDesc));
        if (!nd) {
            fprintf(stderr, "error: out of memory growing type descriptor pool\n");
            return TYPE_ID_INVALID;
        }
        g_dyn_descs = nd;
        g_dyn_cap = new_cap;
    }

    uint32_t idx = g_dyn_count++;
    g_dyn_descs[idx] = *desc;
    g_buckets[slot] = idx + 1u;
    return TYPE_DYNAMIC_BASE + idx;
}

const TypeDesc *type_table_get(TypeId id) {
    init_prims();
    if (id < TYPE_PRIM_COUNT)
        return &g_prim_descs[id];
    if (id >= TYPE_DYNAMIC_BASE) {
        uint32_t idx = id - TYPE_DYNAMIC_BASE;
        if (idx < g_dyn_count)
            return &g_dyn_descs[idx];
    }
    return NULL;
}

uint32_t type_table_count(void) { return TYPE_PRIM_COUNT + g_dyn_count; }

TypeId type_table_make_unary(TypeKind kind, TypeId inner) {
    TypeDesc d;
    memset(&d, 0, sizeof(d));
    d.kind = kind;
    d.inner = inner;
    return type_table_intern(&d);
}

TypeId type_table_make_indexed(TypeKind kind, uint32_t index) {
    TypeDesc d;
    memset(&d, 0, sizeof(d));
    d.kind = kind;
    d.index = index;
    return type_table_intern(&d);
}

TypeId type_make_nominal(TypeKind kind, const char *name) {
    if (kind != TYK_STRUCT && kind != TYK_ENUM && kind != TYK_DYN_TRAIT)
        return TYPE_ID_INVALID;
    if (!name || !name[0])
        return kind == TYK_STRUCT ? 20u : (kind == TYK_ENUM ? 21u : TYPE_ID_INVALID);
    const char *canon = nominal_resolve(kind, name);
    for (uint32_t i = 0; i < g_nominal_count; i++) {
        NominalSlot *slot = &g_nominals[i];
        if (slot->kind != kind)
            continue;
        if (strcmp(slot->name, name) == 0)
            return slot->id;
        const char *sc = nominal_resolve(kind, slot->name);
        if (sc && canon && strcmp(sc, canon) == 0)
            return slot->id;
    }
    if (g_nominal_count >= g_nominal_cap) {
        uint32_t new_cap = g_nominal_cap == 0 ? 16u : g_nominal_cap * 2u;
        NominalSlot *ns = (NominalSlot *)realloc(g_nominals, (size_t)new_cap * sizeof(NominalSlot));
        if (!ns) {
            fprintf(stderr, "error: out of memory growing nominal type table\n");
            return TYPE_ID_INVALID;
        }
        g_nominals = ns;
        g_nominal_cap = new_cap;
    }
    char *owned = (char *)malloc(strlen(name) + 1);
    if (!owned)
        return TYPE_ID_INVALID;
    memcpy(owned, name, strlen(name) + 1);
    TypeDesc d;
    memset(&d, 0, sizeof(d));
    d.kind = kind;
    d.name = owned;
    TypeId id = type_table_intern(&d);
    if (id == TYPE_ID_INVALID) {
        free(owned);
        return TYPE_ID_INVALID;
    }
    g_nominals[g_nominal_count].kind = kind;
    g_nominals[g_nominal_count].name = owned;
    g_nominals[g_nominal_count].id = id;
    g_nominal_count++;
    return id;
}

const char *type_nominal_stored_name(TypeId id) {
    const TypeDesc *d = type_table_get(id);
    if (d && (d->kind == TYK_STRUCT || d->kind == TYK_ENUM || d->kind == TYK_DYN_TRAIT))
        return d->name;
    return NULL;
}
