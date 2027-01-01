/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* depspec.h — ADR-0019 D1 依赖 spec 语法（TC-0031）
 *
 * 只做语法判定与归一化输出：不获取依赖、不访问网络、不读文件（ADR-0019 D5）。
 * 属 C 前端编译驱动层；自举前端不解析清单/依赖（ADR-0018 D2 / ADR-0019 C1）。 */

#ifndef MATUM_DESPEC_H
#define MATUM_DESPEC_H

#include <stddef.h>

#include "semver.h"

typedef enum {
    DEPSPEC_NONE = 0,
    DEPSPEC_PATH = 1,
    DEPSPEC_REGISTRY = 2,
    DEPSPEC_GIT = 3
} DepScheme;

typedef struct {
    DepScheme scheme;
    char *path;        /* DEPSPEC_PATH：相对路径原文 */
    char *package_id;  /* DEPSPEC_REGISTRY：owner.name */
    char *version_req; /* DEPSPEC_REGISTRY：精确 semver、范围表达式或 "*"（省略时归一化为 "*"） */
    char *url;         /* DEPSPEC_GIT：https://... */
    char *rev;         /* DEPSPEC_GIT：7～40 位 hex；省略时为 NULL */
    SemRange range;    /* DEPSPEC_REGISTRY：解析后的范围（has_range=1 时有效） */
    int has_range;     /* 1 = version_req 是范围表达式；0 = 精确版本或 "*" */
} DepSpec;

void depspec_init(DepSpec *s);
void depspec_free(DepSpec *s);

/* 解析一条 spec。失败时经 diag_error 报
 *   <path>:<line>: error: invalid dependency spec '<spec>' for alias '<alias>': <detail>
 * 返回 1 成功 / 0 失败（失败时 out 已 depspec_init，无需调用方清理）。 */
int depspec_parse(const char *spec, const char *alias, const char *path, int line, DepSpec *out);

/* 归一化输出（TC-0031 测试契约，每条依赖一行）：
 *   spec=<alias> scheme=<path|registry|git> target=<...> version=<v|-> rev=<r|->
 * 只有 registry 的 version 非 "-"（省略时打印 "*"）；只有 git 的 rev 可能非 "-"。 */
void depspec_print(const char *alias, const DepSpec *s);
void depspec_print_range(const char *alias, const DepSpec *s);

/* 把已解析的 spec 归一化为与 matum.lock 的 source 同形的键（ADR-0019 D2 三型）：
 *   path:<rel>            -> local:<rel>
 *   registry:<id>[@req]   -> registry:<id>     （丢弃版本约束）
 *   git:<url>[#rev]       -> git:<url>         （丢弃 rev）
 * 成功返回 1；scheme 无法归一或缓冲区不足返回 0。
 * 单一出处：depverify（一致性比对）与 fetch（获取编排）都调它，避免两份归一化漂移。 */
int depspec_source_key(const DepSpec *s, char *out, size_t cap);

#endif
