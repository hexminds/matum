/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MATUM_INLINE_ASM_H
#define MATUM_INLINE_ASM_H

#include "../backend/backend.h"
#include "../codebuf.h"

/*
 * 内联汇编渲染器（ADR-0013）。
 *
 * `asm { ... }` 的文本在词法阶段按花括号深度原样捕获，不带方言信息；
 * 这里按 tatum 汇编语法的一个明确子集解析，再按目标方言渲染成文本：
 *
 *   MASM：`dword ptr [sym]`
 *   Tatum（Linux ELF64 / macOS Mach-O）：`dword [rel sym]`（不写 ptr；全局符号
 *         `matum_g_<名字>` 映射到 POSIX 后端实际标签 `<名字>`；`lea reg, sym`
 *         渲染为 `lea reg, [rel sym]`）
 *
 * 方言规则只出现在 backend 层，不回流到 `src/ir/`（I-02）。
 */

/* 渲染一个 asm 块并追加到 cb。
 *
 * text       : 块内原始文本（'{' 之后、'}' 之前）
 * first_line : 'asm' 关键字所在行；块内第 n 行按 first_line + n 计算
 * path       : 输入文件路径，仅用于诊断；NULL 时诊断退化为 `error: ...`
 *
 * 返回 0 = 成功；-1 = 已通过 diag_error 报错，调用方应放弃本次代码生成。
 * 诊断形状：`<文件>:<行>: error: inline asm: <原因>`。 */
int inline_asm_render(CodeBuf *cb, const char *text, int first_line, const char *path,
                      CodegenTarget target);

#endif /* MATUM_INLINE_ASM_H */
