#ifndef UTILS_H
#define UTILS_H

extern int g_verbose;

char *read_file(const char *path);

/* 解析整数字面量：十进制、0x 十六进制、0o 八进制、0b 二进制；
 * 允许数字之间的 '_' 分隔符。返回解析后的值（不处理负号）。 */
long long parse_int_literal(const char *text);

/* NULL 安全的字符串复制，返回 malloc 的字符串（输入为 NULL 时返回 NULL） */
char *safe_strdup(const char *s);

/* 写入字符串到文件 */
int write_file(const char *path, const char *content);

/* MSVC: strdup 已弃用，映射到 _strdup */
#ifdef _MSC_VER
#define strdup _strdup
#endif

#endif /* UTILS_H */
