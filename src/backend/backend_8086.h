/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef BACKEND_8086_H
#define BACKEND_8086_H

#include "../ast.h"
#include "../codebuf.h"
#include "../ir/ir.h"

/*
 * 16 位 8086 实模式 ROM 后端（ADR-0014，S1 阶段）。
 *
 * 与 `x64_ir.c` 的分工：两者都吃同一份平台无关 IR（I-02），
 * 各自做指令选择。本后端只覆盖 S1 探针需要的最小子集：
 *
 *   支持：整数局部变量/全局变量、整数四则与位运算、比较、if/while、
 *         用户函数调用（栈传参）、内联汇编（nasm 方言直通）、return
 *   拒绝：浮点、String、结构体/类、数组、指针解引用、堆（new/delete）、
 *         任何外部/运行时函数（print 等）——一律 `diag_error` 后放弃发射
 *
 * 目标模型（写进 `06-low-level-design.md` §7）：
 *   - 单一 64KB 段：镜像由外部 NASM `-f bin` 产出，`bits 16` + `org 0`，
 *     复位向量在镜像偏移 0xFFF0 处远跳到 `_start`（CS=DS=0xF000）
 *   - 整数宽度按 16 位处理（8086 无 32 位寄存器）；i64 直接拒绝
 *   - 调用约定：实参从右到左压栈，返回值在 AX，调用者清栈
 *
 * 入口：
 *   target8086_check_ast()  先按 AST 做能力门禁（带行号的诊断）
 *   emit8086_program()      再把 IR 发射成 NASM 文本
 */

/* 能力门禁：从 user_stmt_start 起扫描输入文件的声明与语句，
 * 命中该目标不支持的构造就输出 `<文件>:<行>: error: <原因>` 并返回 -1。
 * 预置运行时（`user_stmt_start` 之前的部分）不参与扫描。 */
int target8086_check_ast(ASTNode *program, int user_stmt_start, const char *path);

/* 发射 NASM 16 位文本。失败时返回 NULL，诊断已通过 diag_error 输出。 */
char *emit8086_program(IrProgram *ir, const char *path);

/* 本次发射是否出过错（供 codegen 判定） */
int emit8086_had_error(void);

#endif /* BACKEND_8086_H */
