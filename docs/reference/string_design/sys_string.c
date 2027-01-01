/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "sys_string.h"

#include <stdlib.h>
#include <string.h>
#include <limits.h>

static void *default_allocate(void *ctx, size_t size) {
    (void)ctx;
    return malloc(size);
}

static void *default_reallocate(void *ctx, void *ptr,
                                size_t old_size, size_t new_size) {
    (void)ctx;
    (void)old_size;
    return realloc(ptr, new_size);
}

static void default_deallocate(void *ctx, void *ptr, size_t size) {
    (void)ctx;
    (void)size;
    free(ptr);
}

Allocator allocator_default(void) {
    Allocator a = { NULL, default_allocate, default_reallocate,
                    default_deallocate };
    return a;
}

static bool allocator_valid(const Allocator *a) {
    return a && a->allocate && a->reallocate && a->deallocate;
}

static bool add_overflow_size(size_t a, size_t b, size_t *out) {
    if (a > SIZE_MAX - b) return true;
    *out = a + b;
    return false;
}

ByteSlice byte_slice(const void *ptr, size_t len) {
    ByteSlice s = { (const uint8_t *)ptr, len };
    return s;
}

Str str_literal(const char *ptr, size_t len) {
    Str s = { ptr, len };
    return s;
}

/*
 * Strict UTF-8 validation:
 * - rejects continuation bytes used as leading bytes
 * - rejects overlong encodings
 * - rejects UTF-16 surrogate code points
 * - rejects values above U+10FFFF
 */
StringResult utf8_validate(ByteSlice bytes) {
    StringResult result = { STRING_OK, 0 };

    if (bytes.len != 0 && bytes.ptr == NULL) {
        result.error = STRING_ERR_INVALID_ARGUMENT;
        return result;
    }

    size_t i = 0;
    while (i < bytes.len) {
        uint8_t b0 = bytes.ptr[i];

        if (b0 <= 0x7F) {
            i += 1;
            continue;
        }

        if (b0 >= 0xC2 && b0 <= 0xDF) {
            if (i + 1 >= bytes.len ||
                (bytes.ptr[i + 1] & 0xC0) != 0x80) {
                result.error = STRING_ERR_INVALID_UTF8;
                result.offset = i;
                return result;
            }
            i += 2;
            continue;
        }

        if (b0 >= 0xE0 && b0 <= 0xEF) {
            if (i + 2 >= bytes.len) {
                result.error = STRING_ERR_INVALID_UTF8;
                result.offset = i;
                return result;
            }

            uint8_t b1 = bytes.ptr[i + 1];
            uint8_t b2 = bytes.ptr[i + 2];

            if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 ||
                (b0 == 0xE0 && b1 < 0xA0) ||
                (b0 == 0xED && b1 >= 0xA0)) {
                result.error = STRING_ERR_INVALID_UTF8;
                result.offset = i;
                return result;
            }
            i += 3;
            continue;
        }

        if (b0 >= 0xF0 && b0 <= 0xF4) {
            if (i + 3 >= bytes.len) {
                result.error = STRING_ERR_INVALID_UTF8;
                result.offset = i;
                return result;
            }

            uint8_t b1 = bytes.ptr[i + 1];
            uint8_t b2 = bytes.ptr[i + 2];
            uint8_t b3 = bytes.ptr[i + 3];

            if ((b1 & 0xC0) != 0x80 ||
                (b2 & 0xC0) != 0x80 ||
                (b3 & 0xC0) != 0x80 ||
                (b0 == 0xF0 && b1 < 0x90) ||
                (b0 == 0xF4 && b1 > 0x8F)) {
                result.error = STRING_ERR_INVALID_UTF8;
                result.offset = i;
                return result;
            }
            i += 4;
            continue;
        }

        result.error = STRING_ERR_INVALID_UTF8;
        result.offset = i;
        return result;
    }

    return result;
}

StrResult str_from_utf8(ByteSlice bytes) {
    StrResult out;
    out.error = STRING_OK;
    out.value.ptr = NULL;
    out.value.len = 0;
    out.error_offset = 0;

    StringResult validation = utf8_validate(bytes);
    if (validation.error != STRING_OK) {
        out.error = validation.error;
        out.error_offset = validation.offset;
        return out;
    }

    out.value.ptr = (const char *)bytes.ptr;
    out.value.len = bytes.len;
    return out;
}

StringResult byte_slice_sub(ByteSlice source, size_t start, size_t len,
                            ByteSlice *out) {
    StringResult r = { STRING_OK, 0 };
    if (!out || (source.len != 0 && !source.ptr)) {
        r.error = STRING_ERR_INVALID_ARGUMENT;
        return r;
    }
    if (start > source.len || len > source.len - start) {
        r.error = STRING_ERR_OUT_OF_BOUNDS;
        return r;
    }
    out->ptr = source.ptr ? source.ptr + start : NULL;
    out->len = len;
    return r;
}

StringResult str_sub(Str source, size_t start, size_t len, Str *out) {
    StringResult r = { STRING_OK, 0 };
    if (!out || (source.len != 0 && !source.ptr)) {
        r.error = STRING_ERR_INVALID_ARGUMENT;
        return r;
    }
    if (start > source.len || len > source.len - start) {
        r.error = STRING_ERR_OUT_OF_BOUNDS;
        return r;
    }

    /* UTF-8 slices must start and end on code-point boundaries. */
    if ((start < source.len &&
         (((uint8_t)source.ptr[start] & 0xC0) == 0x80)) ||
        (start + len < source.len &&
         (((uint8_t)source.ptr[start + len] & 0xC0) == 0x80))) {
        r.error = STRING_ERR_OUT_OF_BOUNDS;
        return r;
    }

    out->ptr = source.ptr ? source.ptr + start : NULL;
    out->len = len;
    return r;
}

bool str_equal(Str a, Str b) {
    if (a.len != b.len) return false;
    if (a.len == 0) return true;
    if (!a.ptr || !b.ptr) return false;
    return memcmp(a.ptr, b.ptr, a.len) == 0;
}

bool str_equal_ascii(Str a, const char *ascii_z) {
    if (!ascii_z) return false;
    size_t n = strlen(ascii_z);
    return a.len == n && (n == 0 || (a.ptr && memcmp(a.ptr, ascii_z, n) == 0));
}

size_t str_codepoint_count(Str s) {
    /* Precondition: s is valid UTF-8. */
    size_t count = 0;
    for (size_t i = 0; i < s.len; ++count) {
        uint8_t b = (uint8_t)s.ptr[i];
        if (b <= 0x7F) i += 1;
        else if (b <= 0xDF) i += 2;
        else if (b <= 0xEF) i += 3;
        else i += 4;
    }
    return count;
}

CStr cstr_from_z(const char *z) {
    CStr s = { z };
    return s;
}

CStrResult cstr_from_bytes(ByteSlice bytes, Allocator *allocator,
                           char **owned_storage) {
    CStrResult out;
    out.error = STRING_OK;
    out.value.ptr = NULL;
    out.error_offset = 0;

    if (!allocator_valid(allocator) || !owned_storage ||
        (bytes.len != 0 && !bytes.ptr)) {
        out.error = STRING_ERR_INVALID_ARGUMENT;
        return out;
    }

    for (size_t i = 0; i < bytes.len; ++i) {
        if (bytes.ptr[i] == 0) {
            out.error = STRING_ERR_EMBEDDED_NUL;
            out.error_offset = i;
            return out;
        }
    }

    size_t allocation_size;
    if (add_overflow_size(bytes.len, 1, &allocation_size)) {
        out.error = STRING_ERR_OVERFLOW;
        return out;
    }

    char *p = allocator->allocate(allocator->ctx, allocation_size);
    if (!p) {
        out.error = STRING_ERR_OUT_OF_MEMORY;
        return out;
    }

    if (bytes.len) memcpy(p, bytes.ptr, bytes.len);
    p[bytes.len] = '\0';

    *owned_storage = p;
    out.value.ptr = p;
    return out;
}

void byte_buffer_init(ByteBuffer *buffer) {
    if (buffer) {
        buffer->ptr = NULL;
        buffer->len = 0;
        buffer->cap = 0;
    }
}

void byte_buffer_deinit(ByteBuffer *buffer, Allocator *allocator) {
    if (!buffer || !allocator_valid(allocator)) return;
    if (buffer->ptr) allocator->deallocate(allocator->ctx, buffer->ptr, buffer->cap);
    byte_buffer_init(buffer);
}

static StringResult reserve_raw(uint8_t **ptr, size_t *cap, size_t needed,
                                Allocator *allocator) {
    StringResult r = { STRING_OK, 0 };
    if (!allocator_valid(allocator) || !ptr || !cap) {
        r.error = STRING_ERR_INVALID_ARGUMENT;
        return r;
    }
    if (needed <= *cap) return r;

    size_t new_cap = *cap ? *cap : 16;
    while (new_cap < needed) {
        if (new_cap > SIZE_MAX / 2) {
            new_cap = needed;
            break;
        }
        new_cap *= 2;
    }

    void *new_ptr;
    if (*ptr) {
        new_ptr = allocator->reallocate(allocator->ctx, *ptr, *cap, new_cap);
    } else {
        new_ptr = allocator->allocate(allocator->ctx, new_cap);
    }
    if (!new_ptr) {
        r.error = STRING_ERR_OUT_OF_MEMORY;
        return r;
    }

    *ptr = (uint8_t *)new_ptr;
    *cap = new_cap;
    return r;
}

StringResult byte_buffer_reserve(ByteBuffer *buffer, size_t needed,
                                 Allocator *allocator) {
    StringResult r = { STRING_OK, 0 };
    if (!buffer) {
        r.error = STRING_ERR_INVALID_ARGUMENT;
        return r;
    }
    return reserve_raw(&buffer->ptr, &buffer->cap, needed, allocator);
}

StringResult byte_buffer_append(ByteBuffer *buffer, ByteSlice bytes,
                                Allocator *allocator) {
    StringResult r = { STRING_OK, 0 };
    if (!buffer || (bytes.len && !bytes.ptr)) {
        r.error = STRING_ERR_INVALID_ARGUMENT;
        return r;
    }

    size_t needed;
    if (add_overflow_size(buffer->len, bytes.len, &needed)) {
        r.error = STRING_ERR_OVERFLOW;
        return r;
    }

    /* This API does not promise append from a slice into the same buffer. */
    r = byte_buffer_reserve(buffer, needed, allocator);
    if (r.error != STRING_OK) return r;

    if (bytes.len) memcpy(buffer->ptr + buffer->len, bytes.ptr, bytes.len);
    buffer->len = needed;
    return r;
}

void string_init(String *string) {
    if (string) {
        string->ptr = NULL;
        string->len = 0;
        string->cap = 0;
    }
}

void string_deinit(String *string, Allocator *allocator) {
    if (!string || !allocator_valid(allocator)) return;
    if (string->ptr) allocator->deallocate(allocator->ctx, string->ptr, string->cap);
    string_init(string);
}

StringResult string_reserve(String *string, size_t needed,
                            Allocator *allocator) {
    StringResult r = { STRING_OK, 0 };
    if (!string) {
        r.error = STRING_ERR_INVALID_ARGUMENT;
        return r;
    }
    return reserve_raw((uint8_t **)&string->ptr, &string->cap, needed, allocator);
}

StringResult string_append(String *string, Str text, Allocator *allocator) {
    StringResult r = { STRING_OK, 0 };
    if (!string || (text.len && !text.ptr)) {
        r.error = STRING_ERR_INVALID_ARGUMENT;
        return r;
    }

    /* Validate the input at this C API boundary. */
    r = utf8_validate(byte_slice(text.ptr, text.len));
    if (r.error != STRING_OK) return r;

    size_t needed;
    if (add_overflow_size(string->len, text.len, &needed)) {
        r.error = STRING_ERR_OVERFLOW;
        return r;
    }

    /*
     * This API does not support text being a view into string itself:
     * reserve may relocate the allocation. Copy to a temporary if needed.
     */
    if (text.len && string->ptr &&
        (text.ptr >= string->ptr && text.ptr < string->ptr + string->len)) {
        r.error = STRING_ERR_INVALID_ARGUMENT;
        return r;
    }

    r = string_reserve(string, needed, allocator);
    if (r.error != STRING_OK) return r;

    if (text.len) memcpy(string->ptr + string->len, text.ptr, text.len);
    string->len = needed;
    return r;
}

Str string_as_str(const String *string) {
    Str s = { NULL, 0 };
    if (string) {
        s.ptr = string->ptr;
        s.len = string->len;
    }
    return s;
}

CStrResult string_to_cstr(const String *string, Allocator *allocator,
                          char **owned_storage) {
    if (!string) {
        CStrResult r = { STRING_ERR_INVALID_ARGUMENT, { NULL }, 0 };
        return r;
    }
    return cstr_from_bytes(byte_slice(string->ptr, string->len),
                           allocator, owned_storage);
}
