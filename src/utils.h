/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef UTILS_H
#define UTILS_H

#include <stddef.h>

extern int g_verbose;

/* 统一诊断出口（`06-low-level-design.md` §6）：输出
 *   <file>:<line>:<col>: error: <原因>
 * line <= 0 时省略行号，col <= 0 时省略列号，file 为 NULL 或空时只输出
 * `error: <原因>`（用于没有源位置的命令行/工具链错误）。
 * 原因文本由调用方给，函数不自带换行。 */
void diag_error(const char *file, int line, int col, const char *fmt, ...);

/* 返回本次进程内通过 diag_error 输出的错误累计次数。 */
int diag_error_count(void);

char *read_file(const char *path);

/* 解析整数字面量：十进制、0x 十六进制、0o 八进制、0b 二进制；
 * 允许数字之间的 '_' 分隔符。返回解析后的值（不处理负号）。 */
long long parse_int_literal(const char *text);

/* TC-0164 S2：解析带可选 i128/u128 后缀的 128 位整数字面量。
 * 成功返回 1，溢出或非法返回 0；*out_lo/*out_hi 为 little-endian 双 64 位字，
 * *is_unsigned 标记 u128 后缀（无后缀按有符号 i128 范围校验）。 */
int parse_int128_literal(const char *text, unsigned long long *out_lo, unsigned long long *out_hi,
                         int *is_unsigned);

/* 判断整数字面量文本是否带 i128/u128 后缀 */
int literal_has_int128_suffix(const char *text);

/* NULL 安全的字符串复制，返回 malloc 的字符串（输入为 NULL 时返回 NULL） */
char *safe_strdup(const char *s);

/* 写入字符串到文件 */
int write_file(const char *path, const char *content);

/* 动态数组扩容：needed 为需要的元素个数，容量不足时按 2 倍增长。
 * 返回（可能已移动的）新数组指针；内存不足时直接终止进程。
 * 用于替换固定上限的符号表，避免超限后静默截断。 */
void *grow_array(void *array, int *capacity, int needed, size_t element_size);

/* MSVC: strdup 已弃用，映射到 _strdup */
#ifdef _MSC_VER
#define strdup _strdup
#endif

#endif /* UTILS_H */
