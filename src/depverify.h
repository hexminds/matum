/* depverify.h — ADR-0019 D4 清单与锁文件一致性校验（TC-0033）
 *
 * 按已有源码树清单展开闭包并判定一致性：不获取依赖、不求解版本、
 * 不计算/比对校验和、不写锁文件（ADR-0019 D5）。 */

#ifndef MATUM_DEPVERIFY_H
#define MATUM_DEPVERIFY_H

#include "manifest.h"
#include "lockfile.h"

/* 匹配键是**归一化 source 串**，不用别名也不用包 ID：
 * 别名只在清单内有效（D2），`path:` 依赖在清单里根本没有包 ID。
 *   path:X        -> local:X
 *   registry:id   -> registry:id   （丢弃版本约束）
 *   git:url#rev   -> git:url       （丢弃 rev）
 *
 * 成功：逐条打印 `dep=<alias> source=<s> version=<v|->`，末尾 `verified=<n>`，返回 1。
 * 失败：经 diag_error 报错（缺条目 / 多余条目 / 版本不符 / 同 source 多条目），返回 0。 */
int depverify_check(const Manifest *m, const LockFile *lf,
                    const char *manifest_path, const char *lock_path,
                    const char *registry_root);

#endif /* MATUM_DEPVERIFY_H */
