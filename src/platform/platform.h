#ifndef PLATFORM_H
#define PLATFORM_H

#include <stddef.h>
#include <stdio.h>
#include "../../codegen.h"

/*
 * Platform abstraction: assemble + link, filesystem, path, and process primitives.
 * Each platform provides its own implementation; non-platform code calls only this interface (I-12).
 */

int platform_assemble_link(const char *asm_file, const char *exe_name);
int platform_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name);
int platform_assemble_freestanding(const char *asm_file, const char *out_file);
int platform_link_static_kex(const char *obj_file, const char *out_file);
int platform_assemble_win64_tatum(const char *asm_file, const char *out_file);
/* Derive default executable basename from input_file: strip directories and the
 * final extension, then append the platform suffix (".exe" on Windows).
 * Writes a NUL-terminated name into out and returns 1 when it fits out_cap.
 * On overflow returns 0 without writing, storing the required length (suffix
 * included, NUL excluded) in *needed when needed != NULL. (BUG-050 / TC-0150) */
int platform_default_exe_name(const char *input_file, char *out, size_t out_cap,
                              size_t *needed);
CodegenTarget platform_codegen_target(void);
const char *platform_asm_ext(void);
const char *platform_stdio_file(void);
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
int platform_run_capture(const char *cwd, const char *const argv[],
                         char *out, size_t outcap, int timeout_ms);

#endif /* PLATFORM_H */
