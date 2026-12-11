/* fetch.h — ADR-0020 D1/D3 依赖获取编排（TC-0034）
 *
 * 本期只实现 `path:` 分支：原地引用、不复制、不进缓存。
 * `registry:` / `git:` 显式报未实现——不发 HTTP、不调外部 git.exe（ADR-0020 D7 未解禁）。
 * 不写 matum.lock（D3 / D7）。 */

#ifndef MATUM_FETCH_H
#define MATUM_FETCH_H

#include "manifest.h"
#include "lockfile.h"

/* 按清单逐条获取依赖并输出结果行：
 *   fetched=<alias> source=<s> version=- checksum=sha256:<hex> cache=- lock=<ok|missing|none>
 *
 * lf 为 NULL 表示没有锁文件可比（一律打印 lock=none）；给了锁但缺该 source 条目时打印
 * lock=missing 并放行（ADR-0020 D3 第 3 条：不写锁，由用户把值填进 matum.lock）。
 *
 * 全部成功返回 1；任一条失败经 diag_error 报错并返回 0（不中断遍历，一次报全）。 */
int fetch_deps(const Manifest *m, const LockFile *lf, const char *manifest_path);

#endif /* MATUM_FETCH_H */
