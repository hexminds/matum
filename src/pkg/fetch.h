/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* fetch.h — ADR-0020 D1/D2/D3/D4 依赖获取编排（TC-0034 / TC-0035 / TC-0036）
 *
 * 实现 `path:`（原地引用、不复制）、`registry:`（本地镜像 → 项目内
 * `.matum/deps/<key>/` 缓存，原子落盘 + 幂等命中）与 `git:`（外部 git.exe
 * `clone` 不浅克隆、不执行脚本 → `rev-parse` 解析 40 位 commit → `checkout` 落
 * 工作树 → 同一套 `.matum/deps/<key>/` 缓存与原子落盘）三支。
 * 不写 matum.lock（D3 / D7）。 */

#ifndef MATUM_FETCH_H
#define MATUM_FETCH_H

#include "depspec.h"
#include "lockfile.h"
#include "manifest.h"

/* 按清单逐条获取依赖并输出结果行。
 *
 * path:      fetched=<alias> source=local:<rel> version=- checksum=sha256:<hex>
 *            cache=- lock=<ok|missing|none>
 * registry:  fetched=<alias> source=registry:<id> version=<v> checksum=sha256:<hex>
 *            cache=.matum/deps/<key> lock=<ok|missing|none>
 * git:       fetched=<alias> source=git:<url> version=<40 hex commit>
 *            checksum=sha256:<hex> cache=.matum/deps/<key> lock=<ok|missing|none>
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

/* 获取一个闭包条目；path 由闭包层在声明目录原地校验。git 成功时写入 40 位 commit。 */
int fetch_closure_item(const DepSpec *spec, const char *version, const char *alias,
                       const char *decl_path, int line, const char *root_path,
                       const char *registry_root, const LockFile *lf, char *commit);

#endif /* MATUM_FETCH_H */
