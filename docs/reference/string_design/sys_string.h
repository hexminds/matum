/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SYS_STRING_H
#define SYS_STRING_H

/*
 * A small, C-compatible string/byte API for systems programming.
 *
 * Invariants:
 * - ByteSlice: arbitrary bytes; no ownership; no terminator required.
 * - Str: borrowed, valid UTF-8; len is a byte count; no terminator required.
 * - CStr: borrowed, NUL-terminated byte string; UTF-8 is NOT implied.
 * - String: owned, valid UTF-8; len/cap count bytes; not NUL-terminated.
 * - ByteBuffer: owned arbitrary bytes; len/cap count bytes.
 *
 * Lifetimes of borrowed views must not outlive their backing storage.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const uint8_t *ptr;
    size_t len;
} ByteSlice;

typedef struct {
    const char *ptr;
    size_t len;
} Str;

typedef struct {
    const char *ptr;
} CStr;

typedef struct {
    uint8_t *ptr;
    size_t len;
    size_t cap;
} ByteBuffer;

typedef struct {
    char *ptr;
    size_t len;
    size_t cap;
} String;

typedef struct {
    void *ctx;
    void *(*allocate)(void *ctx, size_t size);
    void *(*reallocate)(void *ctx, void *ptr, size_t old_size, size_t new_size);
    void (*deallocate)(void *ctx, void *ptr, size_t size);
} Allocator;

typedef enum {
    STRING_OK = 0,
    STRING_ERR_INVALID_ARGUMENT,
    STRING_ERR_OUT_OF_MEMORY,
    STRING_ERR_INVALID_UTF8,
    STRING_ERR_EMBEDDED_NUL,
    STRING_ERR_OUT_OF_BOUNDS,
    STRING_ERR_OVERFLOW
} StringError;

typedef struct {
    StringError error;
    size_t offset; /* useful for UTF-8 errors; otherwise may be 0 */
} StringResult;

typedef struct {
    StringError error;
    Str value;
    size_t error_offset;
} StrResult;

typedef struct {
    StringError error;
    CStr value;
    size_t error_offset;
} CStrResult;

/* Default allocator: malloc/realloc/free. */
Allocator allocator_default(void);

ByteSlice byte_slice(const void *ptr, size_t len);
Str str_literal(const char *ptr, size_t len);

/* Validate bytes as UTF-8 without allocating. */
StringResult utf8_validate(ByteSlice bytes);

/* Converts a byte view to a UTF-8 text view only after validation. */
StrResult str_from_utf8(ByteSlice bytes);

/* Borrowed views. Returned views share the source lifetime. */
StringResult byte_slice_sub(ByteSlice source, size_t start, size_t len,
                            ByteSlice *out);
StringResult str_sub(Str source, size_t start, size_t len, Str *out);
bool str_equal(Str a, Str b);
bool str_equal_ascii(Str a, const char *ascii_z);
size_t str_codepoint_count(Str s); /* assumes s is valid UTF-8 */

/* CStr is NUL-terminated, but not necessarily UTF-8. */
CStr cstr_from_z(const char *z);
CStrResult cstr_from_bytes(ByteSlice bytes, Allocator *allocator,
                           char **owned_storage);

/* Owned arbitrary byte buffer. */
void byte_buffer_init(ByteBuffer *buffer);
void byte_buffer_deinit(ByteBuffer *buffer, Allocator *allocator);
StringResult byte_buffer_reserve(ByteBuffer *buffer, size_t needed,
                                 Allocator *allocator);
StringResult byte_buffer_append(ByteBuffer *buffer, ByteSlice bytes,
                                Allocator *allocator);

/* Owned UTF-8 string; contents are NOT NUL-terminated. */
void string_init(String *string);
void string_deinit(String *string, Allocator *allocator);
StringResult string_reserve(String *string, size_t needed,
                            Allocator *allocator);
StringResult string_append(String *string, Str text, Allocator *allocator);
Str string_as_str(const String *string);

/* Explicit conversion: allocate a NUL-terminated copy. Rejects embedded NUL. */
CStrResult string_to_cstr(const String *string, Allocator *allocator,
                          char **owned_storage);

#ifdef __cplusplus
}
#endif

#endif /* SYS_STRING_H */
