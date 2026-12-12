/* fetch.h — ADR-0020 D1/D2/D3/D4 依赖获取编排（TC-0034 / TC-0035）
 *
 * 实现 `path:`（原地引用、不复制）与 `registry:`（本地镜像 → 项目内
 * `.matum/deps/<key>/` 缓存，原子落盘 + 幂等命中）两支。
 * `git:` 显式报未实现——不调外部 git.exe（ADR-0020 D7 未解禁，归 TC-0036）。
 * 不写 matum.lock（D3 / D7）。 */

#ifndef MATUM_FETCH_H
#define MATUM_FETCH_H

#include "manifest.h"
#include "lockfile.h"

/* 按清单逐条获取依赖并输出结果行。
 *
 * path:      fetched=<alias> source=local:<rel> version=- checksum=sha256:<hex>
 *            cache=- lock=<ok|missing|none>
 * registry:  fetched=<alias> source=registry:<id> version=<v> checksum=sha256:<hex>
 *            cache=.matum/deps/<key> lock=<ok|missing|none>
 *            命中已有缓存时前缀改为 cached=（ADR-0020 D6）。
 *
 * registry_root 为 NULL 或空串时使用默认根 `<manifest 所在目录>/registry`；
 * 否则按调用方解析好的根（`--registry` > `MATUM_REGISTRY` > 配置 `registry_root`）使用。
 *
 * lf 为 NULL 表示没有锁文件可比（一律打印 lock=none）；给了锁但缺该 source 条目时打印
 * lock=missing 并放行（ADR-0020 D3 第 3 条：不写锁，由用户把值填进 matum.lock）。
 *
 * 全部成功返回 1；任一条失败经 diag_error 报错并返回 0（不中断遍历，一次报全）。 */
int fetch_deps(const Manifest *m, const LockFile *lf, const char *manifest_path,
               const char *registry_root);

#endif /* MATUM_FETCH_H */
