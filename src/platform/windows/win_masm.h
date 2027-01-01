/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef WIN_MASM_H
#define WIN_MASM_H

#include "../platform.h"

int masm_assemble_link(const char *asm_file, const char *exe_name);
int masm_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name);
int masm_assemble_freestanding(const char *asm_file, const char *out_file);

int masm_assemble_win64_tatum(const char *asm_file, const char *out_file);
void masm_set_debug_info(int enabled);

int masm_link_static_kex(const char *obj_file, const char *out_file);
int masm_link_uefi(const char *obj_file, const char *entry_symbol, const char *out_file);

/* ADR-0052: build from in-memory assembly text via a per-build work directory. */
int masm_build_from_asm(const char *asm_code, size_t asm_len, PlatformBuildKind kind,
                        const char *out_path);

#endif /* WIN_MASM_H */
