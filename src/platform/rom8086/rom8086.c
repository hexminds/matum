/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "rom8086.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../../utils.h"

#if defined(_WIN32)
#include <io.h>
#include <process.h>
#define PATH_SEP "\\"
#else
#include <unistd.h>
#define PATH_SEP "/"
#endif

static int file_exists(const char *path) {
    if (!path || !*path)
        return 0;
#if defined(_WIN32)
    return _access(path, 0) == 0;
#else
    return access(path, F_OK) == 0;
#endif
}

/* 查找 nasm，顺序：MATUM_NASM -> PATH 里的 nasm -> Windows 常见安装位置。
 * 最后一步是为了让"装了 NASM 但没加进 PATH"的机器也能直接跑，
 * 不要求用户为了一次探针去改系统环境变量。 */
static const char *find_nasm(char *scratch, size_t cap) {
    const char *env = getenv("MATUM_NASM");
    if (env && *env) {
        snprintf(scratch, cap, "%s", env);
        return scratch;
    }

#if defined(_WIN32)
    const char *local = getenv("LOCALAPPDATA");
    const char *prog = getenv("ProgramFiles");
    if (local && *local) {
        snprintf(scratch, cap, "%s\\Programs\\NASM\\nasm.exe", local);
        if (file_exists(scratch))
            return scratch;
    }
    if (prog && *prog) {
        snprintf(scratch, cap, "%s\\NASM\\nasm.exe", prog);
        if (file_exists(scratch))
            return scratch;
    }
#endif

    (void)cap;
    return "nasm";
}

/* 把路径包进双引号，避免空格（Windows 上 `Program Files` 很常见） */
static void quote_path(const char *in, char *out, size_t cap) { snprintf(out, cap, "\"%s\"", in); }

/* tatum 的默认语法是 `--syntax=tatum`（`;` 不是行注释），而 8086-rom 发射的是
 * NASM 语法文本，所以走 tatum 时必须显式补 `--syntax=nasm`（跨仓交接单
 * `TATUM-20261215-rom8086`）。仅当识别到 tatum 时才添加，保证既有 nasm 命令行
 * 逐字节不变。 */
static const char *tool_base_name(const char *path) {
    const char *base = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\')
            base = p + 1;
    }
    return base;
}

static int str_eq_ci(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int str_contains_ci(const char *hay, const char *needle) {
    if (!needle || !*needle)
        return 0;
    for (const char *h = hay; *h; h++) {
        const char *p = h;
        const char *q = needle;
        while (*p && *q && tolower((unsigned char)*p) == tolower((unsigned char)*q)) {
            p++;
            q++;
        }
        if (!*q)
            return 1;
    }
    return 0;
}

/* 是否走 tatum：显式 `MATUM_TOOLCHAIN=tatum`，或解析出的汇编器名里带 tatum。 */
static int uses_tatum(const char *tool) {
    const char *tc = getenv("MATUM_TOOLCHAIN");
    if (tc && str_eq_ci(tc, "tatum"))
        return 1;
    return str_contains_ci(tool_base_name(tool), "tatum");
}

/* 8086 复位规范要求 ROM 的最后两个字节是「校验和字段」：整块 64KB 的字节和
 * mod 256 == 0。汇编器读不到自己刚产出的字节，所以这一步只能由平台层补。
 * 这不是链接步骤（I-04）：目标码仍然 100% 来自 NASM，这里只定稿一个字节。 */
#define ROM_IMAGE_SIZE 65536
#define ROM_CHECKSUM_OFFSET (ROM_IMAGE_SIZE - 1)

static int finalize_image(const char *bin_file) {
    FILE *f = fopen(bin_file, "rb");
    if (!f) {
        diag_error(NULL, 0, 0, "rom8086: cannot read back ROM image '%s'", bin_file);
        return -1;
    }

    /* 64KB 不放在栈上：这个函数可能在深调用链里被调，static 缓冲更稳 */
    static unsigned char image[ROM_IMAGE_SIZE];
    size_t got = fread(image, 1, sizeof(image), f);

    /* 多读一个字节：能读到说明镜像超长，说明复位向量与数据段布局都不可信 */
    unsigned char probe = 0;
    size_t extra = fread(&probe, 1, 1, f);
    fclose(f);

    if (got != ROM_IMAGE_SIZE || extra != 0) {
        diag_error(
            NULL, 0, 0,
            "rom8086: assembled image is %s 64KB (%zu bytes%s); the reset vector must sit at "
            "image offset 0xFFF0, so the payload has to fit below it",
            got < ROM_IMAGE_SIZE ? "smaller than" : "larger than", got, extra ? " and more" : "");
        return -1;
    }

    unsigned sum = 0;
    for (size_t i = 0; i < ROM_CHECKSUM_OFFSET; i++)
        sum += image[i];
    unsigned char want = (unsigned char)((0x100u - (sum & 0xFFu)) & 0xFFu);

    if (image[ROM_CHECKSUM_OFFSET] == want)
        return 0; /* 已经是定稿状态（重复汇编同一份源码） */

    f = fopen(bin_file, "r+b");
    if (!f) {
        diag_error(NULL, 0, 0, "rom8086: cannot reopen ROM image '%s' to write the checksum",
                   bin_file);
        return -1;
    }
    if (fseek(f, ROM_CHECKSUM_OFFSET, SEEK_SET) != 0 || fputc(want, f) == EOF) {
        fclose(f);
        diag_error(NULL, 0, 0, "rom8086: failed to write the ROM checksum byte at offset 0x%X",
                   ROM_CHECKSUM_OFFSET);
        return -1;
    }
    fclose(f);

    if (g_verbose)
        printf("ROM checksum: 0x%02X at offset 0x%X (whole-image sum %% 256 = 0)\n", want,
               ROM_CHECKSUM_OFFSET);
    return 0;
}

int rom8086_assemble(const char *asm_file, const char *bin_file) {
    if (!asm_file || !bin_file) {
        diag_error(NULL, 0, 0, "rom8086: missing input or output file");
        return -1;
    }

    char nasm[1024];
    const char *tool = find_nasm(nasm, sizeof(nasm));

    char q_asm[1024];
    char q_bin[1024];
    char q_tool[1100];
    quote_path(asm_file, q_asm, sizeof(q_asm));
    quote_path(bin_file, q_bin, sizeof(q_bin));
    quote_path(tool, q_tool, sizeof(q_tool));

    /* -f bin：直出 flat 镜像，无链接步骤；
     * 目标地址由镜像内的 ORG 与复位向量决定，不需要再传 -o 之外的参数。
     * 走 tatum 时额外补 --syntax=nasm（见 uses_tatum）。
     *
     * Windows 上有个已知坑：`system()` 走 `cmd /c <cmd>`，
     * 当整条命令以引号开头又恰好以引号结尾时，cmd 会吃掉首尾两个引号，
     * 结果把 `"C:\...\nasm.exe" -f bin ...` 变成一个不存在的整体。
     * 因此 Windows 侧把整条命令再包一层引号（`""exe" args""`）。 */
    char inner[3072];
    const char *syntax = uses_tatum(tool) ? "--syntax=nasm " : "";
    snprintf(inner, sizeof(inner), "%s %s-f bin -o %s %s", q_tool, syntax, q_bin, q_asm);
    char cmd[3200];
#if defined(_WIN32)
    snprintf(cmd, sizeof(cmd), "\"%s\"", inner);
#else
    snprintf(cmd, sizeof(cmd), "%s", inner);
#endif

    if (g_verbose)
        printf("Running assembler: %s\n", cmd);

    int rc = system(cmd);
    if (rc != 0) {
        diag_error(NULL, 0, 0, "nasm failed for target 8086-rom (exit %d); command was: %s", rc,
                   cmd);
        return -1;
    }
    if (!file_exists(bin_file)) {
        diag_error(NULL, 0, 0, "nasm reported success but produced no ROM image at '%s'", bin_file);
        return -1;
    }
    return finalize_image(bin_file);
}

static int current_pid(void) {
#if defined(_WIN32)
    return (int)_getpid();
#else
    return (int)getpid();
#endif
}

int rom8086_build_from_asm(const char *asm_code, size_t asm_len, const char *bin_file) {
    if (!asm_code || !bin_file || !*bin_file) {
        diag_error(NULL, 0, 0, "rom8086: missing assembly text or output file");
        return -1;
    }

    /* ADR-0052：驱动不再把过渡汇编写在源文件旁。这里落一个带 pid 与时间戳的
     * 临时文件（输出镜像同目录），nasm 成败都在返回前删除。 */
    char tmp_asm[1024];
    int n = snprintf(tmp_asm, sizeof(tmp_asm), "%s.matum-%d-%lu.asm", bin_file, current_pid(),
                     (unsigned long)time(NULL));
    if (n < 0 || (size_t)n >= sizeof(tmp_asm)) {
        diag_error(NULL, 0, 0, "rom8086: temporary assembly file path is too long");
        return -1;
    }

    FILE *f = fopen(tmp_asm, "w");
    if (!f) {
        diag_error(NULL, 0, 0, "rom8086: cannot write temporary assembly file '%s'", tmp_asm);
        return -1;
    }
    size_t wrote = asm_len ? fwrite(asm_code, 1, asm_len, f) : 0;
    int close_ok = (fclose(f) == 0);
    if (wrote != asm_len || !close_ok) {
        remove(tmp_asm);
        diag_error(NULL, 0, 0, "rom8086: failed to write temporary assembly file '%s'", tmp_asm);
        return -1;
    }

    int rc = rom8086_assemble(tmp_asm, bin_file);
    remove(tmp_asm);
    return rc;
}
