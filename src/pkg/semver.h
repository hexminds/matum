/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* semver.h — ADR-0042 D1/D2 SemVer 比较器与版本范围表达式解析（TC-0136）
 *
 * 只做纯解析/匹配判定：不枚举候选、不求解、不访问文件系统（ADR-0042 C6）。
 * 属 C 前端编译驱动层；自举前端不参与（ADR-0019 C1 / ADR-0042 C6）。 */

#ifndef MATUM_SEMVER_H
#define MATUM_SEMVER_H

#include <stddef.h>

typedef struct {
    unsigned major;
    unsigned minor;
    unsigned patch;
    char *prerelease; /* NULL = 正式版；否则为 "-" 之后的部分（不含连字符） */
} SemVer;

/* 比较符运算符（`^`/`~` 在解析期展开为下列之一，不进入比较阶段）。 */
typedef enum {
    SEMOP_INVALID = 0,
    SEMOP_EQ,  /* =  */
    SEMOP_GT,  /* >  */
    SEMOP_GTE, /* >= */
    SEMOP_LT,  /* <  */
    SEMOP_LTE  /* <= */
} SemOp;

typedef struct {
    SemOp op;
    SemVer ver;
} SemComparator;

/* 范围 = 若干分句（`||` 分隔，取并集）；每分句含若干比较符（取交集）。
 * comparators 展平存放，按 clause_sizes 切分。 */
typedef struct {
    SemComparator *comparators;
    int comparator_count;
    int comparator_cap;
    int *clause_sizes;
    int clause_count;
    int clause_cap;
} SemRange;

void semver_free(SemVer *v);

/* 严格解析三段式 MAJOR.MINOR.PATCH[-prerelease]；拒绝部分版本、`+build` 元数据。
 * 成功返回 1（out 已填充），失败返回 0。 */
int semver_parse(const char *text, SemVer *out);

/* SemVer 2.0.0 优先级比较：返回 <0 / 0 / >0。预发布版低于同号正式版；
 * 预发布标识符逐段比较（数字段按数值且低于字母段，字母段按 ASCII 序，段少在前）。 */
int semver_compare(const SemVer *a, const SemVer *b);

void semver_range_init(SemRange *r);
void semver_range_free(SemRange *r);

/* 解析版本范围表达式（含裸精确版本）。失败返回 0 并写 detail（不含换行）。
 * 成功返回 1，out 持有解析结果；失败时 out 已回到空状态。
 *
 * 支持的语法严格按 ADR-0042 D1：
 *   "*" | 比较符集（"||" 分句并集，分句内交集）；运算符 ^ ~ >= > <= < =，裸版本等价 "="
 * 明确不支持：`!=`、部分版本（如 >=1.2）、`+build` 元数据、空格、逗号分隔符；
 * 这些输入一律返回 0，不静默放宽或补零。 */
int semver_range_parse(const char *text, SemRange *out, char *detail, size_t detail_cap);

/* 判定版本是否落入范围：分句间取并、分句内取交，各 `||` 分句独立判定。
 * 预发布候选 M.m.p-pre 仅在命中的同一分句内存在至少一个带预发布标识且
 * 同 (M, m, p) 元组的比较符时才可匹配（ADR-0042 D2.1 / SL-08）。 */
int semver_range_matches(const SemRange *r, const SemVer *v);

/* 供 depverify 判断锁中精确版本是否满足清单约束（TC-0137 用）。 */
int semver_range_accepts_exact(const SemRange *r, const char *exact_version);

/* 归一化展开输出（`^`/`~` 已展开为显式比较符），写入 buf；不足返回 0。 */
int semver_range_expand(const SemRange *r, char *buf, size_t cap);

#endif /* MATUM_SEMVER_H */