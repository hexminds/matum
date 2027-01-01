/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* resolve.h — ADR-0042 D3–D7 依赖版本求解器（TC-0137）+ 闭包复用（TC-0138）
 *
 * 求解 registry: 依赖的选定版本（候选枚举 + 锁优先 → 约束求交 → 就高不就低），并把选定
 * 版本与源树摘要交给调用方。只读、不写任何文件（不写 matum.lock，ADR-0019 D5 / ADR-0020 D7）。
 * 属 C 前端编译驱动层；自举前端不参与（ADR-0019 C1 / ADR-0042 C6 / ADR-0043 C6）。 */

#ifndef MATUM_RESOLVE_H
#define MATUM_RESOLVE_H

#include <stddef.h>

#include "depspec.h"
#include "lockfile.h"

/* 单条约束的声明来源：诊断定位（文件:行:）与闭包冲突的来源行都用它。 */
typedef struct {
    const char *path;  /* 声明该依赖的清单文件路径 */
    int line;          /* 清单内行号 */
    const char *alias; /* 声明方：根清单别名或引入方包 id */
} DepOrigin;

/* 求解一组同 id 的 registry 约束（ADR-0042 D4 三层算法：锁优先 → 约束求交 → 就高不就低）。
 * members[i] 是已解析的 spec，origins[i] 是它的声明来源（诊断锚点）。
 * 成功：out_version / out_checksum 写入选定版本与摘要（sha256:<hex>），返回 1。
 * 失败：经 diag_error 报错（锚在对应成员的清单行），返回 0。 */
int resolve_solve_registry(const char *package_id, DepSpec *const *members,
                           const DepOrigin *origins, int member_count, const LockFile *lf,
                           const char *regroot, char *out_version, size_t version_cap,
                           char *out_checksum, size_t checksum_cap);

/* 锁条目查找：按归一化 source 键精确匹配（registry:<id> / local:<rel>）；
 * 找不到返回 -1，唯一命中返回下标，重复 source 返回 -2（SL-05 歧义）。 */
int resolve_lock_find(const LockFile *lf, const char *key);

/* 带诊断的锁查找：唯一命中或未找到返回 1（*out_index 写入下标或 -1）；
 * 重复 source 报与 depverify.c 一致的文案并返回 0。 */
int resolve_lock_find_checked(const LockFile *lf, const char *key, const char *lock_path,
                              int *out_index);

/* 锁条目查找：git:<url>#<40hex> 按「前缀 + 分隔符」匹配 URL；找不到返回 -1，
 * 重复返回 -2（SL-05）。 */
int resolve_lock_find_git(const LockFile *lf, const char *url);

/* git 锁查找带诊断版：重复 source 报错并返回 0，否则返回 1。 */
int resolve_lock_find_git_checked(const LockFile *lf, const char *url, const char *lock_path,
                                  int *out_index);

#endif /* MATUM_RESOLVE_H */
