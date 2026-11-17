#ifndef ROM8086_H
#define ROM8086_H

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

#endif /* ROM8086_H */
