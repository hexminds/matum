/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* checksum.h — ADR-0019 D3 源文件树规范化摘要（TC-0032）
 *
 * 纯本地计算：不获取依赖、不读写 matum.lock、不联网（ADR-0019 D5）。 */

#ifndef MATUM_CHECKSUM_H
#define MATUM_CHECKSUM_H

/* 对 root 下每个普通文件按
 *     <相对路径>\0<十进制字节数>\0<内容 SHA-256 hex>\n
 * 拼成记录流（按相对路径字节序升序），再对整段求一次 SHA-256。
 *
 * 排除：任一路径段以 '.' 开头的文件或目录；根目录下的 matum.lock。
 * 符号链接不跟随、不参与，遇到即报错。
 *
 * 成功返回 1，out_hex 写入 64 位小写 hex（+NUL，共 65 字节）；
 * 失败经 diag_error 报错并返回 0。 */
int checksum_tree(const char *root, char out_hex[65]);

/* root 是否存在且是目录：1 是 / 0 否（不存在、不是目录、无权限都返回 0，不报错）。
 * 供调用方在算摘要之前把「目标不存在」与「摘要失败」区分成两条不同诊断
 * （TC-0034：ADR-0020 D1 的 path: 分支需要它）。 */
int checksum_is_dir(const char *path);

#endif /* MATUM_CHECKSUM_H */
