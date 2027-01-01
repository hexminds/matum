/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "sys_string.h"

#include <stdio.h>
#include <string.h>

static void print_error(const char *where, StringError error, size_t offset) {
    fprintf(stderr, "%s failed: error=%d offset=%zu\n",
            where, (int)error, offset);
}

int main(void) {
    Allocator allocator = allocator_default();

    /* Arbitrary bytes: this is valid ByteSlice, but not valid UTF-8. */
    const uint8_t raw[] = { 'H', 'i', 0x00, 0xFF };
    ByteSlice bytes = byte_slice(raw, sizeof raw);

    StringResult validation = utf8_validate(bytes);
    printf("raw bytes: len=%zu, utf8_error=%d, offset=%zu\n",
           bytes.len, (int)validation.error, validation.offset);

    /* Valid UTF-8 text view. */
    const char greeting[] = "Hello, 世界";
    Str text = str_literal(greeting, sizeof greeting - 1);
    printf("text bytes=%zu, codepoints=%zu\n",
           text.len, str_codepoint_count(text));

    /* Dynamic UTF-8 string owns its memory; it is not NUL-terminated. */
    String message;
    string_init(&message);

    StringResult append_result = string_append(
        &message, str_literal("Kernel", 6), &allocator);
    if (append_result.error != STRING_OK) {
        print_error("append", append_result.error, append_result.offset);
        string_deinit(&message, &allocator);
        return 1;
    }

    append_result = string_append(
        &message, str_literal(" log", 4), &allocator);
    if (append_result.error != STRING_OK) {
        print_error("append", append_result.error, append_result.offset);
        string_deinit(&message, &allocator);
        return 1;
    }

    /* Convert explicitly to a temporary owned C string for printf. */
    char *owned_c_string = NULL;
    CStrResult c_result = string_to_cstr(&message, &allocator, &owned_c_string);
    if (c_result.error != STRING_OK) {
        print_error("string_to_cstr", c_result.error, c_result.error_offset);
        string_deinit(&message, &allocator);
        return 1;
    }

    printf("message: %s\n", c_result.value.ptr);

    /* The returned CStr points at owned_c_string; free via same allocator. */
    allocator.deallocate(allocator.ctx, owned_c_string, message.len + 1);
    string_deinit(&message, &allocator);
    return 0;
}
