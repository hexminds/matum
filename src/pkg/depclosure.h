/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* depclosure.h — ADR-0043 D1–D8 依赖闭包展开与 --resolve 闭包化（TC-0138）
 *
 * 从根清单出发按声明序 BFS 逐层展开依赖闭包：依赖包有 matum.toml 时身份以清单为准并做
 * 一致性校验，无清单时视为叶子（与 TC-0137 现状逐字节相同）；逐层贪心求解，跨层冲突
 * 报错不回溯；输出每包一行 resolved=… 与末尾汇总 resolved=<n>。
 *
 * 只打印、不写任何文件（不写 matum.lock，ADR-0019 D5 / ADR-0020 D7）。属 C 前端编译
 * 驱动层；自举前端不参与（ADR-0043 C6）。 */

#ifndef MATUM_DEPCLOSURE_H
#define MATUM_DEPCLOSURE_H

#include "lockfile.h"
#include "manifest.h"

/* 求解并打印闭包：
 *   resolved=<alias-or-id> id=<id> version=<v> source=<key> checksum=sha256:<hex>
 *   ...
 *   resolved=<n>
 *
 * registry_root 为 NULL 或空串时用默认根 <清单所在目录>/registry；lf 为 NULL 表示无锁可比
 * （走无锁求解路径）。全部有解返回 1（末尾打印汇总行）；任一失败经 diag_error 报错并返回 0。 */
int depclosure_resolve(const Manifest *root, const LockFile *lf, const char *manifest_path,
                       const char *registry_root);

/* 获取闭包中的依赖，按声明序输出，不写锁。 */
int depclosure_fetch(const Manifest *root, const LockFile *lf, const char *manifest_path,
                     const char *registry_root);

/* ADR-0045 D1–D4 / ADR-0046：求解闭包、逐包复算 checksum、按 (name, version) 升序
 * 原子写出 <lock_path>（全量重写）。lf 为既有锁（锁优先求解，只读），可为 NULL。
 * 成功打印 updated=<n> 并返回 1；任一依赖满足不了 / git 未缓存 / 写盘失败经 diag_error 报错并返回
 * 0。 */
int depclosure_write_lock(const Manifest *root, const LockFile *lf, const char *manifest_path,
                          const char *registry_root, const char *lock_path);

#endif /* MATUM_DEPCLOSURE_H */
