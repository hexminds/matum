#ifndef UTILS_H
#define UTILS_H

/* 读取整个文件内容，返回 malloc 的字符串 */
char *read_file(const char *path);

/* NULL 安全的字符串复制，返回 malloc 的字符串（输入为 NULL 时返回 NULL） */
char *safe_strdup(const char *s);

/* 写入字符串到文件 */
int write_file(const char *path, const char *content);

/* MSVC: strdup 已弃用，映射到 _strdup */
#ifdef _MSC_VER
#define strdup _strdup
#endif

#endif /* UTILS_H */
