/* resolve.h — ADR-0042 D3–D7 依赖求解器与 --resolve 只读输出（TC-0137）
 *
 * 求解 registry: 依赖的选定版本（候选枚举 + 锁优先 → 约束求交 → 就高不就低），
 * 并打印每个依赖的选定结果。只打印、不写任何文件（不写 matum.lock，
 * ADR-0019 D5 / ADR-0020 D7）；不做依赖树递归（D9）。属 C 前端编译驱动层；
 * 自举前端不参与（ADR-0019 C1 / ADR-0042 C6）。 */

#ifndef MATUM_RESOLVE_H
#define MATUM_RESOLVE_H

#include "manifest.h"
#include "lockfile.h"

/* 对清单每条依赖求解选定版本并打印：
 *   resolved=<alias> id=<id> version=<v> source=<key> checksum=sha256:<hex>
 *   ...
 *   resolved=<n>
 *
 * registry_root 为 NULL 或空串时使用默认根 `<manifest 所在目录>/registry`；
 * 否则按调用方解析好的根（`--registry` > `MATUM_REGISTRY` > 配置 `registry_root`）使用。
 * lf 为 NULL 表示没有锁文件可比（走无锁求解路径）。
 *
 * 全部有解返回 1（末尾打印汇总行）；任一失败经 diag_error 报错并返回 0。 */
int resolve_deps(const Manifest *m, const LockFile *lf, const char *manifest_path,
                 const char *registry_root);

#endif /* MATUM_RESOLVE_H */