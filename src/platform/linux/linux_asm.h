/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LINUX_ASM_H
#define LINUX_ASM_H

#include <stddef.h>

#include "../platform.h"

int linux_assemble_link(const char *asm_file, const char *exe_name);
int linux_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name);
int linux_assemble_freestanding(const char *asm_file, const char *out_file);
int linux_assemble_tatum(char *const argv[]);
void linux_set_debug_info(int enabled);

/* ADR-0052: build from in-memory assembly text via a per-build temp file. */
int linux_build_from_asm(const char *asm_code, size_t asm_len, PlatformBuildKind kind,
                         const char *out_path);

#endif
