/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MACOS_ASM_H
#define MACOS_ASM_H

#include <stddef.h>

#include "../platform.h"

/* Darwin 平台层的汇编与链接驱动：统一调用 tatum (macho64) 与 tatum-link。 */
int macos_assemble_link(const char *asm_file, const char *exe_name);
int macos_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name);
int macos_assemble_freestanding(const char *asm_file, const char *out_file);
int macos_assemble_win64_tatum(const char *asm_file, const char *out_file);
int macos_link_static_kex(const char *obj_file, const char *out_file);
int macos_link_uefi(const char *obj_file, const char *entry_symbol, const char *out_file);
void macos_set_debug_info(int enabled);

/* ADR-0052: build from in-memory assembly text inside a per-build temp directory. */
int macos_build_from_asm(const char *asm_code, size_t asm_len, PlatformBuildKind kind,
                         const char *out_path);

#endif
