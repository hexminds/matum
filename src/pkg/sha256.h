/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* sha256.h — FIPS 180-4 SHA-256（ADR-0019 C2：零第三方依赖，自写）
 *
 * 只服务源树摘要（TC-0032）；不用于任何安全敏感场景（签名/口令），
 * 供应链可信来源另见 ADR-0019 D5 非目标。 */

#ifndef MATUM_SHA256_H
#define MATUM_SHA256_H

#include <stddef.h>

typedef struct {
    unsigned int h[8];
    unsigned long long total; /* 已喂入的字节数（长度字段按位计） */
    unsigned char buf[64];
    size_t buf_len;
} Sha256Ctx;

void sha256_init(Sha256Ctx *ctx);
void sha256_update(Sha256Ctx *ctx, const void *data, size_t len);
void sha256_final(Sha256Ctx *ctx, unsigned char out[32]);

/* 便捷入口：一次算完，out 需 65 字节（64 位小写 hex + NUL）。 */
void sha256_hex(const unsigned char *data, size_t len, char out[65]);

#endif /* MATUM_SHA256_H */
