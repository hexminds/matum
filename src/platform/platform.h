/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef PLATFORM_H
#define PLATFORM_H

#include "../../codegen.h"
#include <stddef.h>
#include <stdio.h>

/*
 * Platform abstraction: assemble + link, filesystem, path, and process primitives.
 * Each platform provides its own implementation; non-platform code calls only this interface
 * (I-12).
 */

int platform_assemble_link(const char *asm_file, const char *exe_name);
int platform_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name);
int platform_assemble_freestanding(const char *asm_file, const char *out_file);
int platform_link_static_kex(const char *obj_file, const char *out_file);
int platform_link_uefi(const char *obj_file, const char *entry_symbol, const char *out_file);
int platform_assemble_win64_tatum(const char *asm_file, const char *out_file);
void platform_set_debug_info(int enabled);

/* ADR-0052：驱动自己生成的汇编是**中间文件**，由平台层统一管理——写进本次构建的
 * 临时工作目录，并在任何退出路径（含失败）清理，不写源目录。调用方显式要的汇编
 * （-S、-c）与 --manifest 的模块 .asm/.mtmi 仍走上面的文件接口。 */
typedef enum {
    PLAT_BUILD_EXE, /* hosted 可执行文件 */
    PLAT_BUILD_OBJ, /* 裸机目标文件（Windows: MASM 语法 tatum，-f 由扩展名定；Linux: elf64） */
    PLAT_BUILD_OBJ_WIN64, /* 裸机 Win64 COFF：Tatum 语法 + Win64 ABI（--object-format=win64 /
                             --user-program） */
    PLAT_BUILD_KEX,       /* Atalanta 静态 KEX 映像（先汇编 Win64 COFF 再经 tatum-link 链接） */
    PLAT_BUILD_UEFI,      /* UEFI PE32+ .efi 映像（ADR-0031 / NP-07，tatum-link --subsystem
                             efi_application --reloc） */
    PLAT_BUILD_ROM_BIN    /* 8086-rom flat 64KB 镜像（外部 NASM -f bin） */
} PlatformBuildKind;

/* 用内存中的汇编文本构建目标产物。成功返回 0，失败返回非 0。
 * 汇编文本是中间文件：由平台层写入本次构建的临时工作目录并在任何退出路径清理。 */
int platform_build_from_asm(const char *asm_code, size_t asm_len, PlatformBuildKind kind,
                            const char *out_path);
/* Derive default executable basename from input_file: strip directories and the
 * final extension, then append the platform suffix (".exe" on Windows).
 * Writes a NUL-terminated name into out and returns 1 when it fits out_cap.
 * On overflow returns 0 without writing, storing the required length (suffix
 * included, NUL excluded) in *needed when needed != NULL. (BUG-050 / TC-0150) */
int platform_default_exe_name(const char *input_file, char *out, size_t out_cap, size_t *needed);
CodegenTarget platform_codegen_target(void);
const char *platform_asm_ext(void);
const char *platform_stdio_file(void);
const char *platform_sys_file(void);
/* ADR-0056 / FR-37: hosted target OS name for #[cfg] snapshot ("windows"/"linux"/"darwin").
 * Returned by the selected platform implementation file as a constant string (no #ifdef
 * in callers/parser). */
const char *platform_target_os_name(void);

typedef enum {
    CFG_OS_WINDOWS = 0,
    CFG_OS_LINUX,
    CFG_OS_DARWIN,
    CFG_OS_UEFI,
    CFG_OS_NONE
} CfgOsKind;

typedef enum { CFG_ARCH_X86_64 = 0, CFG_ARCH_X86 } CfgArchKind;

/* ADR-0084 (CM-16 S1): canonical x86-64 target feature bitmask. */
typedef enum {
    TARGET_FEAT_SSE2 = 1 << 0,
    TARGET_FEAT_SSE4_2 = 1 << 1,
    TARGET_FEAT_POPCNT = 1 << 2,
    TARGET_FEAT_BMI1 = 1 << 3,
    TARGET_FEAT_BMI2 = 1 << 4,
    TARGET_FEAT_LZCNT = 1 << 5,
    TARGET_FEAT_AVX = 1 << 6,
    TARGET_FEAT_AVX2 = 1 << 7,
    TARGET_FEAT_FMA = 1 << 8
} TargetFeatureBits;

typedef struct {
    int os_id;
    int arch_id;
    int freestanding;
    int target_features;
} CfgTargetInfo;
/* Separator used in MATUM_LIB_PATH and --lib-path values: ';' on Windows,
 * ':' elsewhere. */
char platform_path_list_separator(void);

/* Path & working directory */
int platform_is_abs_path(const char *path);
int platform_canonicalize_path(const char *path, char *out, size_t out_size);
char *platform_getcwd(char *buf, size_t size);

/* Filesystem queries & operations */
/* 0 = not found, 1 = directory, 2 = non-directory file */
int platform_path_kind(const char *path);
int platform_mkdir_p(const char *path);
/* 原子替换文件：成功返回 0，失败返回非 0（Windows 用 MoveFileExW + REPLACE_EXISTING，
 * POSIX 用 rename）。供锁文件 tmp-<pid> → 目标落盘使用（ADR-0045 D4 / I-12）。 */
int platform_rename_replace(const char *from, const char *to);
/* 刷写已 fflush 的 FILE* 到持久存储（调用方先 fflush）：成功 0，失败非 0（SL-11 / I-12）。 */
int platform_file_sync(FILE *f);
int platform_copy_tree(const char *src_dir, const char *dst_dir);
void platform_remove_tree(const char *path);

typedef int (*PlatformDirFn)(const char *name, int is_dir, int is_symlink, void *ctx);
/* Iterate entries of abs_dir (excluding "." and "..").
 * Returns 1 on success (or stopped early by cb returning 0), 0 if abs_dir could not be opened. */
int platform_list_dir(const char *abs_dir, PlatformDirFn cb, void *ctx);

/* Process & tool discovery */
int platform_pid(void);
void platform_sleep_ms(int ms);
const char *platform_find_git(char *scratch, size_t cap);
/* Run argv[0] with merged stdout+stderr captured into out (max outcap-1 bytes).
 * timeout_ms <= 0 uses default timeout. Returns child exit code, or -1 on spawn failure/timeout. */
int platform_run_capture(const char *cwd, const char *const argv[], char *out, size_t outcap,
                         int timeout_ms);

#endif /* PLATFORM_H */
