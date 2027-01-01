/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef ROM8086_H
#define ROM8086_H

#include <stddef.h>

/*
 * 16 位 8086 ROM 目标的平台层（ADR-0014）。
 *
 * 只做一件事：把后端产出的 NASM 文本交给**外部**汇编器 NASM
 * （`nasm -f bin`），得到 flat 的 64KB ROM 镜像。
 * 不写自研汇编器/链接器（宪章 §3.2、ADR-0006、I-04）。
 *
 * NASM 的查找顺序：
 *   1. 环境变量 MATUM_NASM（完整路径）
 *   2. PATH 里的 nasm
 * 都找不到时输出 `error: nasm not found ...` 并返回 -1。
 */
int rom8086_assemble(const char *asm_file, const char *bin_file);

/* ADR-0052 / TC-0174：用内存中的汇编文本构建 ROM 镜像（驱动不再把过渡汇编写在
 * 源文件旁）。文本落平台层自己的临时文件，成败都在返回前删除。成功返回 0。 */
int rom8086_build_from_asm(const char *asm_code, size_t asm_len, const char *bin_file);

#endif /* ROM8086_H */
