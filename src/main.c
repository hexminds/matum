/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include "checksum.h"
#include "codegen.h"
#include "depclosure.h"
#include "depverify.h"
#include "fetch.h"
#include "ir/irgen.h"
#include "lexer.h"
#include "lockfile.h"
#include "manifest.h"
#include "matum_version.h"
#include "module.h"
#include "parser.h"
#include "platform/platform.h"
#include "platform/rom8086/rom8086.h"
#include "utils.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <wchar.h>
/* Declared directly to avoid <windows.h> colliding with project typedefs
 * (TokenType, LockFile). x64 ignores __stdcall. */
__declspec(dllimport) wchar_t *__stdcall GetCommandLineW(void);
__declspec(dllimport) int __stdcall WideCharToMultiByte(unsigned int code_page, unsigned long flags,
                                                        const wchar_t *src, int src_len, char *dst,
                                                        int dst_len, const char *def_char,
                                                        int *used_default);
#define MAIN_CP_UTF8 65001u
#define MAIN_WC_ERR_INVALID_CHARS 0x00000080u
#endif

/* BUG-047 / TC-0147：registry 根上限与下游 CL_PATH_MAX / FETCH_PATH_MAX（2048）对齐，
 * 超限一律诊断，禁止 snprintf 静默截断到 1023 字节。 */
#define MAIN_REGISTRY_MAX 2048

static int main_check_len(const char *src, size_t cap, const char *what, const char *anchor) {
    size_t len = strlen(src);
    if (len >= cap) {
        diag_error(anchor, 0, 0, "%s is too long (%zu bytes, limit %zu bytes)", what, len, cap - 1);
        return 0;
    }
    return 1;
}

/* BUG-048 / TC-0148：库搜索路径、配置路径与锁/运行时路径上限与下游
 * MATUM_LOCK_PATH_MAX / CL_PATH_MAX / FETCH_PATH_MAX / VERIFY_PATH_MAX（2048）对齐；
 * 超限走诊断或跳过候选，禁止 snprintf 静默截断。 */
#define MAIN_PATH_MAX 2048

/* BUG-051 / TC-0151：Win32 ANSI 文件/进程 API 受 MAX_PATH（260 字符）约束，main 的
 * 2048 字节只是防截断上限而非可用路径承诺。仅在 OS 调用失败后按长度追加提示，不在
 * 调用前按 260 预拒绝（Linux PATH_MAX 4096，开启长路径的 Windows 260+ 合法）。 */
#define MAIN_WIN_MAX_PATH 260

static void path_failure_hint(const char *path) {
    if (!path)
        return;
    size_t len = strlen(path);
    if (len < MAIN_WIN_MAX_PATH)
        return;
    fprintf(stderr,
            "hint: path is %zu bytes; Windows cannot open paths over 260 characters "
            "unless long-path support is enabled (LongPathsEnabled); enable it or "
            "use a shorter path\n",
            len);
}

/* 路径列表（-L / MATUM_LIB_PATH）整表上限保持既有 4096 容量，单项仍受 MAIN_PATH_MAX 约束。 */
#define MAIN_PATH_LIST_MAX 4096

/* 把 "<a>/<b>" 写入 out；超限返回 0（不写入；禁止静默截断）。 */
static int join_path(char *out, size_t out_size, const char *a, const char *b) {
    size_t a_len = strlen(a);
    size_t b_len = strlen(b);
    if (a_len + 1 + b_len >= out_size)
        return 0;
    memcpy(out, a, a_len);
    out[a_len] = '/';
    memcpy(out + a_len + 1, b, b_len + 1);
    return 1;
}

/* BUG-049 / TC-0149：由输入路径派生默认产物名。replace_src_ext != 0 时仅当输入
 * 以 MATUM_SRC_EXT 结尾才替换该扩展，否则追加 new_ext。结果必须小于 cap，超限按
 * "<what> is too long (N bytes, limit M bytes)" 诊断（锚 anchor），禁止截断/写穿。 */
static int derive_output_path(char *out, size_t cap, const char *input, const char *new_ext,
                              int replace_src_ext, const char *what, const char *anchor) {
    size_t base_len = strlen(input);
    if (replace_src_ext) {
        const char *slash = strrchr(input, '/');
        const char *slash2 = strrchr(input, '\\');
        const char *base = input;
        if (slash)
            base = slash + 1;
        if (slash2 && slash2 + 1 > base)
            base = slash2 + 1;
        const char *dot = strrchr(base, '.');
        if (dot && strcmp(dot + 1, MATUM_SRC_EXT) == 0)
            base_len = (size_t)(dot - input);
    }
    size_t ext_len = strlen(new_ext);
    size_t need = base_len + ext_len;
    if (need >= cap) {
        diag_error(anchor, 0, 0, "%s is too long (%zu bytes, limit %zu bytes)", what, need,
                   cap - 1);
        return 0;
    }
    memcpy(out, input, base_len);
    memcpy(out + base_len, new_ext, ext_len + 1);
    return 1;
}

/* 包构建单元产物路径 "<out_dir>/<unit><suffix>" 的检长（BUG-049 / TC-0149）。 */
static int check_unit_artifact_path(const char *out_dir, const char *name, const char *suffix,
                                    const char *what, const char *anchor) {
    size_t need = strlen(out_dir) + 1 + strlen(name) + strlen(suffix);
    if (need >= MAIN_PATH_MAX) {
        diag_error(anchor, 0, 0, "%s is too long (%zu bytes, limit %zu bytes)", what, need,
                   (size_t)(MAIN_PATH_MAX - 1));
        return 0;
    }
    return 1;
}

/* 跨模块入口预注册（BUG-039 / BUG-056）：在根文件解析前，递归扫描 import 并
 * 解析被导入模块，把其中的 enum 与 struct 声明登记进全局注册表，使根文件
 * 解析阶段的泛型实例化/类型实参校验能看到导入类型（含结构体布局）。
 * 先递归依赖、后注册本文件，保证字段/基类引用的依赖类型已就绪。 */
static void pre_register_imported_types(const char *source, const char *source_path, int depth) {
    if (!source || depth > 32)
        return;

    const char *cursor = source;
    while ((cursor = strstr(cursor, "import")) != NULL) {
        if ((cursor > source && (isalnum((unsigned char)cursor[-1]) || cursor[-1] == '_')) ||
            isalnum((unsigned char)cursor[6]) || cursor[6] == '_') {
            cursor += 6;
            continue;
        }
        const char *quote = cursor + 6;
        while (*quote == ' ' || *quote == '\t')
            quote++;
        if (*quote != '"') {
            cursor += 6;
            continue;
        }
        quote++;
        const char *end = strchr(quote, '"');
        if (!end)
            break;
        size_t length = (size_t)(end - quote);
        char name[1024];
        if (length >= sizeof(name))
            break;
        memcpy(name, quote, length);
        name[length] = '\0';

        char imported_path[4096];
        int found = 0;
        for (int i = 0; i < module_search_path_count(); i++) {
            const char *dir = module_search_path_at(i);
            if (!dir)
                continue;
            snprintf(imported_path, sizeof(imported_path), "%s/%s.mtm", dir, name);
            char *imported = read_file(imported_path);
            if (!imported)
                continue;
            pre_register_imported_types(imported, imported_path, depth + 1);
            free(imported);
            found = 1;
            break;
        }
        if (!found) {
            char sibling[4096];
            const char *slash = strrchr(source_path, '/');
            if (!slash)
                slash = strrchr(source_path, '\\');
            if (slash) {
                size_t prefix = (size_t)(slash - source_path + 1);
                if (prefix + length + 4 < sizeof(sibling)) {
                    memcpy(sibling, source_path, prefix);
                    memcpy(sibling + prefix, name, length);
                    memcpy(sibling + prefix + length, ".mtm", 5);
                    char *imported = read_file(sibling);
                    if (imported) {
                        pre_register_imported_types(imported, sibling, depth + 1);
                        free(imported);
                    }
                }
            }
        }
        cursor = end + 1;
    }

    Lexer *import_lexer = lexer_new(source, source_path);
    int import_token_count = 0;
    Token **import_tokens = lexer_tokenize(import_lexer, &import_token_count);
    Parser *import_parser = parser_new(import_tokens, import_token_count, source_path);
    ASTNode *import_ast = parser_parse_program(import_parser);
    if (!import_parser->had_error && import_ast) {
        for (int i = 0; i < import_ast->stmt_count; i++) {
            ASTNode *stmt = import_ast->stmts[i];
            if (stmt->type == AST_ENUM_DECL)
                enum_registry_register_pre(stmt);
            else if (stmt->type == AST_STRUCT_DECL)
                struct_registry_register(stmt, source_path);
        }
    }
    ast_free(import_ast);
    parser_free(import_parser);
    for (int i = 0; i < import_token_count; i++)
        token_free(import_tokens[i]);
    free(import_tokens);
    lexer_free(import_lexer);
}

/* ADR-0082 / FR-38 / TC-0366: compile-time build-input constants. */
#define MAIN_BUILD_DEFINE_MAX 64
#define MAIN_BUILD_DEFINE_NAME_MAX 64
#define MAIN_BUILD_DEFINE_VALUE_MAX 256

static char g_build_define_names[MAIN_BUILD_DEFINE_MAX][MAIN_BUILD_DEFINE_NAME_MAX + 1];
static char g_build_define_values[MAIN_BUILD_DEFINE_MAX][MAIN_BUILD_DEFINE_VALUE_MAX + 1];
static const char *g_build_define_name_ptrs[MAIN_BUILD_DEFINE_MAX];
static const char *g_build_define_value_ptrs[MAIN_BUILD_DEFINE_MAX];
static int g_build_define_count = 0;

/* Identity format shared with the L2 driver (ADR-0082 Decision 1A):
 * matumc <X.Y.Z>[+g<rev12>][.dirty], one stdout line. */
static void print_version_identity(void) {
    printf("matumc %s", MATUM_VERSION);
    if (MATUM_REVISION[0] != '\0') {
        printf("+g%s", MATUM_REVISION);
        if (strcmp(MATUM_DIRTY, "1") == 0)
            printf(".dirty");
    }
    printf("\n");
}

/* Strict UTF-8 (no overlongs, no surrogates, <= U+10FFFF) without control bytes
 * (< 0x20 or 0x7F), matching ADR-0082's VALUE contract. */
static int build_define_value_valid(const unsigned char *s, size_t n) {
    size_t i = 0;
    while (i < n) {
        unsigned char c = s[i];
        if (c < 0x80) {
            if (c < 0x20 || c == 0x7F)
                return 0;
            i++;
        } else if (c >= 0xC2 && c <= 0xDF) {
            if (i + 1 >= n || (s[i + 1] & 0xC0) != 0x80)
                return 0;
            i += 2;
        } else if (c == 0xE0) {
            if (i + 2 >= n || s[i + 1] < 0xA0 || s[i + 1] > 0xBF || (s[i + 2] & 0xC0) != 0x80)
                return 0;
            i += 3;
        } else if ((c >= 0xE1 && c <= 0xEC) || c == 0xEE || c == 0xEF) {
            if (i + 2 >= n || (s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80)
                return 0;
            i += 3;
        } else if (c == 0xED) {
            if (i + 2 >= n || s[i + 1] < 0x80 || s[i + 1] > 0x9F || (s[i + 2] & 0xC0) != 0x80)
                return 0;
            i += 3;
        } else if (c == 0xF0) {
            if (i + 3 >= n || s[i + 1] < 0x90 || s[i + 1] > 0xBF || (s[i + 2] & 0xC0) != 0x80 ||
                (s[i + 3] & 0xC0) != 0x80)
                return 0;
            i += 4;
        } else if (c >= 0xF1 && c <= 0xF3) {
            if (i + 3 >= n || (s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80 ||
                (s[i + 3] & 0xC0) != 0x80)
                return 0;
            i += 4;
        } else if (c == 0xF4) {
            if (i + 3 >= n || s[i + 1] < 0x80 || s[i + 1] > 0x8F || (s[i + 2] & 0xC0) != 0x80 ||
                (s[i + 3] & 0xC0) != 0x80)
                return 0;
            i += 4;
        } else {
            return 0;
        }
    }
    return 1;
}

static int build_define_parse(const char *arg) {
    const char *eq = strchr(arg, '=');
    if (!eq) {
        fprintf(stderr, "error: malformed --build-define '%s' (expected NAME=VALUE)\n", arg);
        return 0;
    }
    size_t nlen = (size_t)(eq - arg);
    int name_ok = nlen >= 1 && nlen <= MAIN_BUILD_DEFINE_NAME_MAX;
    for (size_t i = 0; name_ok && i < nlen; i++) {
        unsigned char c = (unsigned char)arg[i];
        int alpha = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
        int digit = c >= '0' && c <= '9';
        if (i == 0 && !alpha)
            name_ok = 0;
        else if (i > 0 && !alpha && !digit)
            name_ok = 0;
    }
    if (!name_ok) {
        fprintf(stderr, "error: invalid --build-define name '%.*s'\n", (int)nlen, arg);
        return 0;
    }
    if (g_build_define_count >= MAIN_BUILD_DEFINE_MAX) {
        fprintf(stderr, "error: too many --build-define entries (max %d)\n", MAIN_BUILD_DEFINE_MAX);
        return 0;
    }
    for (int i = 0; i < g_build_define_count; i++) {
        if (strlen(g_build_define_names[i]) == nlen &&
            memcmp(g_build_define_names[i], arg, nlen) == 0) {
            fprintf(stderr, "error: duplicate --build-define '%.*s'\n", (int)nlen, arg);
            return 0;
        }
    }
    const char *val = eq + 1;
    size_t vlen = strlen(val);
    if (vlen > MAIN_BUILD_DEFINE_VALUE_MAX) {
        fprintf(stderr, "error: --build-define value for '%.*s' exceeds %d bytes\n", (int)nlen, arg,
                MAIN_BUILD_DEFINE_VALUE_MAX);
        return 0;
    }
    if (!build_define_value_valid((const unsigned char *)val, vlen)) {
        fprintf(stderr,
                "error: invalid --build-define value for '%.*s' (must be valid UTF-8 without "
                "control bytes)\n",
                (int)nlen, arg);
        return 0;
    }
    int idx = g_build_define_count;
    memcpy(g_build_define_names[idx], arg, nlen);
    g_build_define_names[idx][nlen] = '\0';
    memcpy(g_build_define_values[idx], val, vlen + 1);
    g_build_define_name_ptrs[idx] = g_build_define_names[idx];
    g_build_define_value_ptrs[idx] = g_build_define_values[idx];
    g_build_define_count = idx + 1;
    return 1;
}

static void print_usage(const char *prog) {
    print_version_identity();
    printf("Usage: %s [options] <input." MATUM_SRC_EXT ">\n", prog);
    printf("Options:\n");
    char exe_demo[64];
    if (!platform_default_exe_name("program.mtm", exe_demo, sizeof(exe_demo), NULL))
        snprintf(exe_demo, sizeof(exe_demo), "program");
    printf("  -o <file>   Output executable name (default: program.mtm -> %s)\n", exe_demo);
    printf("  -S          Output assembly only, do not compile\n");
    printf("  -c <file>   Output assembly file name (default: derived from input)\n");
    printf("  --tokens    Print tokens (debug)\n");
    printf("  --ast       Print AST (debug)\n");
    printf("  --ir        Print three-address code (TAC) of the input file (debug)\n");
    printf("  --ssa       Print block-argument SSA IR (debug)\n");
    printf("  --ssa-opt   Print optimized block-argument SSA IR (debug)\n");
    printf("  --ssa-regalloc Print abstract linear-scan regalloc plan (debug)\n");
    printf("  --ssa-x64-regalloc Print x86-64 ABI-mapped SSA regalloc plan (debug)\n");
    printf("  --ssa-stats Print before/after SSA optimization and regalloc stats (debug)\n");
    printf("  --ssa-lower Print metadata-complete SSA->IR lowering summary (debug)\n");
    printf("  -O0         Disable SSA optimizations\n");
    printf("  -O1         Enable SSA optimizations and linear-scan regalloc codegen (default)\n");
    printf("  -g, --debug-info Emit debug line markers (%%line) and forward -g to tatum\n");
    printf("  --ssa-codegen Emit code via optimized+lowered SSA IR (experimental)\n");
    printf("  --ssa-regalloc-codegen Emit eligible functions with SSA linear-scan regalloc "
           "(experimental)\n");
    printf("  -L, --lib-path <dir>  Add a library search directory (repeatable;\n");
    printf("              multiple dirs in one value are separated by '%c')\n",
           platform_path_list_separator());
    printf("  --config <file>       Read library search directories from a JSON file\n");
    printf("              (keys: \"lib_paths\" array or \"lib_path\" string)\n");
    printf("  --manifest <file>     Validate a restricted matum.toml manifest;\n");
    printf("              with no input file, print the resolved fields and exit\n");
    printf("  --check-specs         Validate every 'dependencies' spec (ADR-0019);\n");
    printf("              requires --manifest <file>, prints one line per dependency\n");
    printf("  --checksum <dir>      Print the source-tree checksum of a package root\n");
    printf("              (ADR-0019 D3); with no input file, print and exit\n");
    printf("  --verify-lock <file>  Check the dependency closure against matum.lock\n");
    printf("              (ADR-0043 D7); requires --manifest, never fetches\n");
    printf("  --fetch               Fetch the dependency closure, using paths in place\n");
    printf("              'registry:' and 'git:' sources under .matum/deps\n");
    printf("              (ADR-0020 / ADR-0043 D7); requires --manifest\n");
    printf("  --resolve             Resolve dependency versions (lock-first then\n");
    printf("              constraint intersection) and print results read-only\n");
    printf("              (ADR-0042 D3-D7); requires --manifest, never writes matum.lock\n");
    printf("  --update-lock [<file>] Write the full dependency closure to matum.lock\n");
    printf("              (default: <manifest dir>/matum.lock; ADR-0045 D1-D4),\n");
    printf("              requires --manifest, never fetches\n");
    printf("  --locked              Read-only guard: lock must exist and match the closure\n");
    printf("              (ADR-0045 D5); requires --manifest\n");
    printf("  --frozen              Read-only guard: lock is the sole truth, no solving or\n");
    printf("              fetching (ADR-0045 D6); requires --manifest\n");
    printf("  --registry <dir>      Local registry mirror root for 'registry:' deps;\n");
    printf("              overrides MATUM_REGISTRY and config registry_root\n");
    printf("  --lock <file>         Validate a matum.lock v1 file (format only);\n");
    printf("              with no input file, print the parsed packages and exit\n");
    printf("  --target=8086-rom     Emit a 16-bit real-mode ROM via external NASM\n");
    printf("              (`nasm -f bin`); needs MATUM_NASM or nasm on PATH\n");
    printf("  --target=x64-freestanding\n");
    printf("              Emit freestanding x64 assembly/object without host runtime\n");
    printf("  --target=uefi         Emit a PE32+ .efi image via Tatum (Microsoft x64 ABI)\n");
    printf("  --no-runtime          Do not merge prelude stdio.mtm runtime\n");
    printf("  --format=kex          Link a static Atalanta KEX with Tatum\n");
    printf("  --user-program        Emit Atalanta startup and syscall wrappers (Win64 COFF)\n");
    printf(
        "  --object-format=win64  Use Tatum Win64 COFF and Win64 ABI for freestanding objects\n");
    printf("  --entry <symbol>      Entry symbol for freestanding target (default: kernel_main)\n");
    printf("  --build-define NAME=VALUE\n");
    printf(
        "              Compile-time build_const value (repeatable; VALUE <=256 bytes, max 64)\n");
    printf("  --target-feature=<list>\n");
    printf("              Comma-separated +<feat>/-<feat> x86-64 feature flags (repeatable)\n");
    printf("  --verbose   Verbose output\n");
    printf("  -V, --version   Show compiler version identity\n");
    printf("  --help      Show this help\n");
    printf("\nEnvironment:\n");
    printf("  MATUM_LIB_PATH        Library search directories ('%c'-separated)\n",
           platform_path_list_separator());
    printf("  MATUM_REGISTRY        Local registry mirror root for 'registry:' deps\n");
    printf("  MATUM_RUNTIME         Explicit path to the prelude stdio.mtm\n");
}

static int readable_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

/* Build the path of a prelude file living next to `base` (a path inside
 * src/lib). Returns 0 when the path does not fit. */
static int sibling_lib_path(char *out, size_t out_size, const char *base, const char *name) {
    size_t base_len = strlen(base);
    if (base_len >= out_size)
        return 0;
    memcpy(out, base, base_len + 1);
    char *slash = strrchr(out, '\\');
    char *slash2 = strrchr(out, '/');
    if (slash2 && (!slash || slash2 > slash))
        slash = slash2;
    if (slash) {
        slash[1] = '\0';
        size_t dir_len = strlen(out);
        if (dir_len + strlen(name) + 1 > out_size)
            return 0;
        memcpy(out + dir_len, name, strlen(name) + 1);
    } else {
        if (strlen(name) + 1 > out_size)
            return 0;
        snprintf(out, out_size, "%s", name);
    }
    return 1;
}

#define PRELUDE_MAX_FILES 8

typedef struct {
    char paths[PRELUDE_MAX_FILES][MAIN_PATH_MAX];
    int count;
} PreludePaths;

/* Resolve the prelude file list (stdio.mtm + byte_buffer.mtm + memory.mtm +
 * alloc_heap.mtm + buffer.mtm + fileio_intrinsics.mtm + platform stdio +
 * platform sys primitive impl, ADR-0055 S1).
 * Each file is parsed separately by main() and loaded as its own module via
 * module_load_program_with_prelude(), so every file can declare its own
 * `module` without hitting the one-declaration-per-buffer parser limit.
 * alloc_heap.mtm owns the L1 heap primitives (alloc layer); core.memory stays
 * heap-free. fileio_intrinsics declares the __file_* intrinsics so that
 * programs which do raw file I/O without importing src/lib/fileio.mtm
 * (notably the self-hosted compiler matumc.mtm) can call them directly. */
static int read_stdio_pair(const char *common_path, const char *platform_path, PreludePaths *out,
                           int include_sys) {
    char buffer_path[MAIN_PATH_MAX];
    char memory_path[MAIN_PATH_MAX];
    char alloc_heap_path[MAIN_PATH_MAX];
    char owned_buffer_path[MAIN_PATH_MAX];
    char fileio_path[MAIN_PATH_MAX];
    char sys_path[MAIN_PATH_MAX];
    if (!sibling_lib_path(buffer_path, sizeof(buffer_path), common_path, "byte_buffer.mtm") ||
        !sibling_lib_path(memory_path, sizeof(memory_path), common_path, "memory.mtm") ||
        !sibling_lib_path(alloc_heap_path, sizeof(alloc_heap_path), common_path,
                          "alloc_heap.mtm") ||
        !sibling_lib_path(owned_buffer_path, sizeof(owned_buffer_path), common_path,
                          "buffer.mtm") ||
        !sibling_lib_path(fileio_path, sizeof(fileio_path), common_path, "fileio_intrinsics.mtm") ||
        (include_sys &&
         !sibling_lib_path(sys_path, sizeof(sys_path), common_path, platform_sys_file())))
        return 0;

    const char *names[PRELUDE_MAX_FILES] = {common_path,     buffer_path,       memory_path,
                                            alloc_heap_path, owned_buffer_path, fileio_path,
                                            platform_path,   sys_path};
    int nfiles = include_sys ? PRELUDE_MAX_FILES : PRELUDE_MAX_FILES - 1;
    out->count = 0;
    for (int i = 0; i < nfiles; i++) {
        if (!readable_file(names[i]))
            return 0;
        size_t name_len = strlen(names[i]);
        if (name_len >= sizeof(out->paths[0]))
            return 0;
        memcpy(out->paths[out->count], names[i], name_len + 1);
        out->count++;
    }
    return 1;
}

/* ============================================================
 * Library search paths
 * ============================================================ */

static int is_absolute_path(const char *path) { return platform_is_abs_path(path); }

/* 目录部分写入 out；path 超出 out 容量时返回 0（不写入、不截断，BUG-048 / TC-0148）。 */
static int directory_of(const char *path, char *out, size_t out_size) {
    size_t len = strlen(path);
    if (len >= out_size)
        return 0;
    memcpy(out, path, len + 1);
    char *slash = strrchr(out, '\\');
    char *slash2 = strrchr(out, '/');
    if (slash2 && (!slash || slash2 > slash))
        slash = slash2;
    if (slash) {
        *slash = '\0';
        if (out[0] == '\0') {
            if (out_size < 2)
                return 0;
            out[0] = '.';
            out[1] = '\0';
        }
    } else {
        if (out_size < 2)
            return 0;
        out[0] = '.';
        out[1] = '\0';
    }
    return 1;
}

/* Split a ';' (Windows) or ':' (POSIX) separated list into search dirs.
 * BUG-048 / TC-0148：整表超 MAIN_PATH_LIST_MAX 或单项超 MAIN_PATH_MAX 时在 anchor 上报诊断
 * 并返回 0，禁止截断后把截短的目录当搜索路径。 */
static int add_lib_path_list(const char *value, const char *anchor) {
    if (!value || !*value)
        return 1;
    char copy[MAIN_PATH_LIST_MAX];
    if (!main_check_len(value, sizeof(copy), "library path list", anchor))
        return 0;
    memcpy(copy, value, strlen(value) + 1);
    char sep = platform_path_list_separator();
    char *item = copy;
    while (item && *item) {
        char *next = strchr(item, sep);
        if (next)
            *next = '\0';
        while (*item == ' ' || *item == '\t')
            item++;
        char *end = item + strlen(item);
        while (end > item &&
               (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n'))
            *--end = '\0';
        if (*item) {
            if (!main_check_len(item, MAIN_PATH_MAX, "library path", anchor))
                return 0;
            module_add_search_path(item);
        }
        if (!next)
            break;
        item = next + 1;
    }
    return 1;
}

/* Config-file paths are relative to the config file, not the cwd.
 * BUG-048 / TC-0148：绝对路径值或拼接总长超 MAIN_PATH_MAX 时在 config 路径上报诊断并返回 0。 */
static int add_config_lib_path(const char *value, const char *base_dir, const char *config_path) {
    if (!value || !*value)
        return 1;
    if (is_absolute_path(value)) {
        if (!main_check_len(value, MAIN_PATH_MAX, "library path", config_path))
            return 0;
        module_add_search_path(value);
        return 1;
    }
    size_t base_len = strlen(base_dir);
    size_t value_len = strlen(value);
    size_t total = base_len + 1 + value_len;
    if (total >= MAIN_PATH_MAX) {
        diag_error(config_path, 0, 0, "library path is too long (%zu bytes, limit %zu bytes)",
                   total, (size_t)(MAIN_PATH_MAX - 1));
        return 0;
    }
    char resolved[MAIN_PATH_MAX];
    memcpy(resolved, base_dir, base_len);
    resolved[base_len] = '/';
    memcpy(resolved + base_len + 1, value, value_len + 1);
    module_add_search_path(resolved);
    return 1;
}

/* Defaults mirror the locations the compiler historically searched for the
 * prelude, so running from the repository or a build directory still works
 * without MATUM_LIB_PATH. They are appended last, after user paths.
 * BUG-048 / TC-0148：argv0 派生的默认候选放不下时直接跳过（默认值，不静默截断）。 */
static void add_default_lib_paths(const char *argv0) {
    const char *candidates[] = {"src/lib", "../src/lib", "../../src/lib"};
    for (int i = 0; i < 3; i++)
        module_add_search_path(candidates[i]);

    if (argv0 && *argv0) {
        char exe_dir[MAIN_PATH_MAX];
        char path[MAIN_PATH_MAX];
        if (!directory_of(argv0, exe_dir, sizeof(exe_dir)))
            return;
        if (join_path(path, sizeof(path), exe_dir, "src/lib"))
            module_add_search_path(path);
        if (join_path(path, sizeof(path), exe_dir, "../src/lib"))
            module_add_search_path(path);
        if (join_path(path, sizeof(path), exe_dir, "lib"))
            module_add_search_path(path);
    }
}

/* ============================================================
 * Minimal JSON config reader: { "lib_paths": ["..."], "lib_path": "..." }
 * ============================================================ */

static void json_skip_ws(const char **p) {
    while (**p == ' ' || **p == '\t' || **p == '\r' || **p == '\n')
        (*p)++;
}

/* 与 json_parse_string 相同，但通过 decoded_len/overflow 报告原始字符串解码后的总字节数，
 * 供调用方在固定缓冲不足时走检长诊断而不是静默截断（BUG-047 / TC-0147）。
 * overflow 为 1 时 out 只保留容量内的前缀，内容不可直接使用。 */
static int json_parse_string_ex(const char **p, char *out, size_t out_size, size_t *decoded_len,
                                int *overflow) {
    if (decoded_len)
        *decoded_len = 0;
    if (overflow)
        *overflow = 0;
    if (**p != '"')
        return 0;
    (*p)++;
    size_t n = 0;
    size_t full_len = 0;
    while (**p && **p != '"') {
        char c = **p;
        if (c == '\\') {
            (*p)++;
            if (!**p)
                return 0;
            char e = **p;
            if (e == 'u') {
                unsigned value = 0;
                for (int k = 0; k < 4; k++) {
                    (*p)++;
                    char h = **p;
                    int d;
                    if (h >= '0' && h <= '9')
                        d = h - '0';
                    else if (h >= 'a' && h <= 'f')
                        d = h - 'a' + 10;
                    else if (h >= 'A' && h <= 'F')
                        d = h - 'A' + 10;
                    else
                        return 0;
                    value = value * 16u + (unsigned)d;
                }
                c = value < 0x80u ? (char)value : '?';
            } else if (e == 'n') {
                c = '\n';
            } else if (e == 'r') {
                c = '\r';
            } else if (e == 't') {
                c = '\t';
            } else if (e == 'b') {
                c = '\b';
            } else if (e == 'f') {
                c = '\f';
            } else {
                c = e;
            }
        }
        full_len++;
        if (n + 1 < out_size)
            out[n++] = c;
        (*p)++;
    }
    if (**p != '"')
        return 0;
    (*p)++;
    out[n] = '\0';
    if (decoded_len)
        *decoded_len = full_len;
    if (overflow)
        *overflow = full_len >= out_size;
    return 1;
}

static int json_parse_string(const char **p, char *out, size_t out_size) {
    return json_parse_string_ex(p, out, out_size, NULL, NULL);
}

static int json_skip_value(const char **p) {
    json_skip_ws(p);
    if (**p == '"') {
        char scratch[16];
        return json_parse_string(p, scratch, sizeof(scratch));
    }
    if (**p == '[' || **p == '{') {
        int depth = 0;
        for (;;) {
            char c = **p;
            if (!c)
                return 0;
            if (c == '"') {
                char scratch[16];
                if (!json_parse_string(p, scratch, sizeof(scratch)))
                    return 0;
                continue;
            }
            if (c == '[' || c == '{')
                depth++;
            else if (c == ']' || c == '}')
                depth--;
            (*p)++;
            if (depth == 0)
                return 1;
        }
    }
    while (**p && **p != ',' && **p != '}')
        (*p)++;
    return 1;
}

/* 解析一个 lib_path / lib_paths 字符串值并登记为搜索路径（BUG-048 / TC-0148）。
 * 返回 1 成功；0 = JSON 非法或已报诊断（diag_reported 置 1，避免再叠打印 invalid config）。 */
static int parse_lib_config_value(const char **pp, const char *base_dir, const char *config_path,
                                  int *diag_reported) {
    char value[MAIN_PATH_MAX];
    size_t value_len = 0;
    int overflow = 0;
    if (!json_parse_string_ex(pp, value, sizeof(value), &value_len, &overflow))
        return 0;
    if (overflow) {
        diag_error(config_path, 0, 0, "library path is too long (%zu bytes, limit %zu bytes)",
                   value_len, sizeof(value) - 1);
        *diag_reported = 1;
        return 0;
    }
    if (!add_config_lib_path(value, base_dir, config_path)) {
        *diag_reported = 1;
        return 0;
    }
    return 1;
}

static int parse_lib_config(const char *config_path) {
    if (!main_check_len(config_path, MAIN_PATH_MAX, "config path", config_path))
        return 0;
    char *text = read_file(config_path);
    if (!text) {
        fprintf(stderr, "error: cannot read config file '%s'\n", config_path);
        path_failure_hint(config_path);
        return 0;
    }
    char base_dir[MAIN_PATH_MAX];
    directory_of(config_path, base_dir, sizeof(base_dir));

    const char *p = text;
    int ok = 1;
    int diag_reported = 0;
    json_skip_ws(&p);
    if (*p != '{') {
        ok = 0;
    } else {
        p++;
        for (;;) {
            json_skip_ws(&p);
            if (*p == '}') {
                p++;
                break;
            }
            char key[128];
            if (!json_parse_string(&p, key, sizeof(key))) {
                ok = 0;
                break;
            }
            json_skip_ws(&p);
            if (*p != ':') {
                ok = 0;
                break;
            }
            p++;
            json_skip_ws(&p);

            if (strcmp(key, "lib_path") == 0) {
                if (!parse_lib_config_value(&p, base_dir, config_path, &diag_reported)) {
                    ok = 0;
                    break;
                }
            } else if (strcmp(key, "lib_paths") == 0) {
                if (*p != '[') {
                    ok = 0;
                    break;
                }
                p++;
                for (;;) {
                    json_skip_ws(&p);
                    if (*p == ']') {
                        p++;
                        break;
                    }
                    if (!parse_lib_config_value(&p, base_dir, config_path, &diag_reported)) {
                        ok = 0;
                        break;
                    }
                    json_skip_ws(&p);
                    if (*p == ',') {
                        p++;
                        continue;
                    }
                    if (*p == ']') {
                        p++;
                        break;
                    }
                    ok = 0;
                    break;
                }
                if (!ok)
                    break;
            } else if (!json_skip_value(&p)) {
                ok = 0;
                break;
            }

            json_skip_ws(&p);
            if (*p == ',') {
                p++;
                continue;
            }
            if (*p == '}') {
                p++;
                break;
            }
            ok = 0;
            break;
        }
    }

    free(text);
    if (!ok && !diag_reported)
        fprintf(stderr, "error: invalid config file '%s'\n", config_path);
    return ok;
}

/* 从配置 JSON 里读 registry_root（相对配置目录解析），供 --fetch 的 registry 根
 * 优先级使用（ADR-0020 D2：--registry > MATUM_REGISTRY > 配置 > 默认根）。
 * 与 parse_lib_config 共用同一套 JSON 解析原语，避免第二份 JSON 遍历逻辑漂移。
 * 返回 1 = 找到并写入 out；0 = 未找到/不可读；-1 = 超限或非法（已报诊断，BUG-047 / TC-0147）。 */
static int read_config_registry_root(const char *config_path, char *out, size_t out_size) {
    char base_dir[MAIN_REGISTRY_MAX];
    size_t config_len = strlen(config_path);
    if (config_len >= sizeof(base_dir)) {
        diag_error(config_path, 0, 0, "config path is too long (%zu bytes, limit %zu bytes)",
                   config_len, sizeof(base_dir) - 1);
        return -1;
    }
    char *text = read_file(config_path);
    if (!text) {
        path_failure_hint(config_path);
        return 0;
    }

    directory_of(config_path, base_dir, sizeof(base_dir));

    const char *p = text;
    int found = 0;
    json_skip_ws(&p);
    if (*p == '{') {
        p++;
        for (;;) {
            json_skip_ws(&p);
            if (*p == '}') {
                p++;
                break;
            }
            char key[128];
            if (!json_parse_string(&p, key, sizeof(key)))
                break;
            json_skip_ws(&p);
            if (*p != ':')
                break;
            p++;
            json_skip_ws(&p);

            if (strcmp(key, "registry_root") == 0) {
                char value[MAIN_REGISTRY_MAX];
                size_t value_len = 0;
                int overflow = 0;
                if (!json_parse_string_ex(&p, value, sizeof(value), &value_len, &overflow))
                    break;
                if (overflow) {
                    diag_error(config_path, 0, 0,
                               "registry root is too long (%zu bytes, limit %zu bytes)", value_len,
                               sizeof(value) - 1);
                    found = -1;
                    break;
                }
                if (is_absolute_path(value)) {
                    if (!main_check_len(value, out_size, "registry root", config_path)) {
                        found = -1;
                        break;
                    }
                    memcpy(out, value, value_len + 1);
                } else {
                    size_t base_len = strlen(base_dir);
                    size_t total = base_len + 1 + value_len;
                    if (total >= out_size) {
                        diag_error(config_path, 0, 0,
                                   "registry root is too long (%zu bytes, limit %zu bytes)", total,
                                   out_size - 1);
                        found = -1;
                        break;
                    }
                    memcpy(out, base_dir, base_len);
                    out[base_len] = '/';
                    memcpy(out + base_len + 1, value, value_len + 1);
                }
                found = 1;
                break;
            }
            if (!json_skip_value(&p))
                break;

            json_skip_ws(&p);
            if (*p == ',') {
                p++;
                continue;
            }
            if (*p == '}') {
                p++;
                break;
            }
            break;
        }
    }

    free(text);
    return found;
}

/* registry 根优先级：--registry > MATUM_REGISTRY > 配置 registry_root > 默认（下游决定）。
 * 超限显式诊断；返回 0 表示失败（已报诊断），成功时 out 为根路径或空串（无来源）。
 * BUG-047 / TC-0147：缓冲上限与下游 CL_PATH_MAX / FETCH_PATH_MAX 对齐，禁止静默截断。 */
static int resolve_registry_root(const char *registry_arg, const char *config_file, char *out,
                                 size_t out_size) {
    out[0] = '\0';
    if (registry_arg && *registry_arg) {
        if (!main_check_len(registry_arg, out_size, "registry root", "--registry"))
            return 0;
        memcpy(out, registry_arg, strlen(registry_arg) + 1);
        return 1;
    }
    const char *env = getenv("MATUM_REGISTRY");
    if (env && *env) {
        if (!main_check_len(env, out_size, "registry root", "MATUM_REGISTRY"))
            return 0;
        memcpy(out, env, strlen(env) + 1);
        return 1;
    }
    if (config_file) {
        int r = read_config_registry_root(config_file, out, out_size);
        if (r < 0)
            return 0;
    }
    return 1;
}

/* 解析标准库预置文件位置。返回 1 成功、0 未找到（走通用错误）、-1 路径超限或异常
 * （已报诊断，BUG-048 / TC-0148）。 */
static int read_runtime_source(const char *argv0, PreludePaths *out, char *runtime_path,
                               size_t runtime_path_size, int include_sys) {
    char path[MAIN_PATH_MAX];
    char platform[MAIN_PATH_MAX];
    const char *stdio_plat = platform_stdio_file();
    const char *env = getenv("MATUM_RUNTIME");
    char current_dir[MAIN_PATH_MAX];

    if (platform_getcwd(current_dir, sizeof(current_dir))) {
        if (g_verbose)
            fprintf(stderr, "Current working directory: %s\n", current_dir);
    } else {
        if (g_verbose)
            fprintf(stderr, "Current working directory: unavailable\n");
    }

    if (env && *env) {
        size_t env_len = strlen(env);
        if (env_len >= MAIN_PATH_MAX || env_len >= runtime_path_size) {
            diag_error("MATUM_RUNTIME", 0, 0,
                       "runtime path is too long (%zu bytes, limit %zu bytes)", env_len,
                       (size_t)(MAIN_PATH_MAX - 1));
            return -1;
        }
        char dir[MAIN_PATH_MAX];
        if (!directory_of(env, dir, sizeof(dir)) ||
            !join_path(platform, sizeof(platform), dir, stdio_plat)) {
            diag_error("MATUM_RUNTIME", 0, 0,
                       "runtime path is too long (%zu bytes, limit %zu bytes)", env_len,
                       (size_t)(MAIN_PATH_MAX - 1));
            return -1;
        }
        if (read_stdio_pair(env, platform, out, include_sys)) {
            memcpy(runtime_path, env, env_len + 1);
            return 1;
        }
    }

    for (int i = 0; i < module_search_path_count(); i++) {
        const char *dir = module_search_path_at(i);
        if (!dir || !*dir)
            continue;
        /* 候选拼接放不下时跳过（模块目录本身受 MAIN_PATH_MAX 约束，不截断使用）。 */
        if (!join_path(path, sizeof(path), dir, "stdio.mtm"))
            continue;
        if (!join_path(platform, sizeof(platform), dir, stdio_plat))
            continue;
        if (!readable_file(path) || !readable_file(platform))
            continue;
        if (read_stdio_pair(path, platform, out, include_sys)) {
            size_t path_len = strlen(path);
            if (path_len >= runtime_path_size) {
                diag_error(dir, 0, 0, "runtime path is too long (%zu bytes, limit %zu bytes)",
                           path_len, runtime_path_size - 1);
                return -1;
            }
            memcpy(runtime_path, path, path_len + 1);
            return 1;
        }
    }

    (void)argv0;
    return 0;
}

/* 调试输出 token 字面量时转义控制字符，避免换行/制表符破坏单行格式。 */
static void print_escaped_literal(const char *s) {
    if (!s)
        return;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        switch (*p) {
        case '\n':
            fputs("\\n", stdout);
            break;
        case '\r':
            fputs("\\r", stdout);
            break;
        case '\t':
            fputs("\\t", stdout);
            break;
        case '\\':
            fputs("\\\\", stdout);
            break;
        case '\'':
            fputs("\\'", stdout);
            break;
        default:
            if (*p < 0x20 || *p == 0x7f)
                printf("\\x%02x", *p);
            else
                putchar(*p);
        }
    }
}

static ASTNode *parse_source_to_ast(const char *source, const char *path, int *had_error) {
    Lexer *lex = lexer_new(source, path);
    int token_count = 0;
    Token **tokens = lexer_tokenize(lex, &token_count);
    Parser *parser = parser_new(tokens, token_count, path);
    ASTNode *ast = parser_parse_program(parser);

    *had_error = parser->had_error;

    parser_free(parser);
    for (int i = 0; i < token_count; i++)
        token_free(tokens[i]);
    free(tokens);
    lexer_free(lex);

    return ast;
}

/* 默认锁路径 = <manifest 目录>/matum.lock（ADR-0045 D4）。
 * 成功返回 1 并写入 out；派生结果超出 cap 时在 manifest 路径上报诊断并返回 0，
 * 禁止截断到另一条锁路径（BUG-048 / TC-0148）。 */
static int default_lock_path(const char *manifest_path, char *out, size_t cap) {
    const char *slash = strrchr(manifest_path, '\\');
    const char *slash2 = strrchr(manifest_path, '/');
    if (slash2 && (!slash || slash2 > slash))
        slash = slash2;
    static const char lock_name[] = "matum.lock";
    size_t name_len = sizeof(lock_name) - 1;
    size_t prefix = slash ? (size_t)(slash + 1 - manifest_path) : 0;
    size_t total = prefix + name_len;
    if (total >= cap) {
        diag_error(manifest_path, 0, 0, "lock file path is too long (%zu bytes, limit %zu bytes)",
                   total, cap - 1);
        return 0;
    }
    if (prefix)
        memcpy(out, manifest_path, prefix);
    memcpy(out + prefix, lock_name, name_len + 1);
    return 1;
}

#if defined(_WIN32)
static int win_utf8_ws(unsigned int c) { return c == ' ' || c == '\t'; }

/* MSVCRT command-line splitting over the UTF-16 command line, then strict
 * CP_UTF8 conversion (TC-0366 / ADR-0082 / FR-38). */
static char **win_utf8_argv(int *out_argc) {
    const wchar_t *p = GetCommandLineW();
    if (!p)
        return NULL;
    size_t wlen = wcslen(p);
    wchar_t *tok = (wchar_t *)malloc((wlen + 1) * sizeof(wchar_t));
    if (!tok)
        return NULL;
    int cap = 16;
    int argc = 0;
    char **args = (char **)malloc((size_t)cap * sizeof(char *));
    if (!args) {
        free(tok);
        return NULL;
    }
    int i = 0;
    for (;;) {
        while (win_utf8_ws((unsigned int)p[i]))
            i++;
        if (p[i] == 0)
            break;
        if (argc + 1 >= cap) {
            int ncap = cap * 2;
            char **na = (char **)realloc(args, (size_t)ncap * sizeof(char *));
            if (!na) {
                free(tok);
                free(args);
                return NULL;
            }
            args = na;
            cap = ncap;
        }
        size_t tl = 0;
        int inq = 0;
        for (;;) {
            wchar_t ch = p[i];
            if (ch == 0)
                break;
            if (ch == L'\\') {
                int bs = 0;
                while (p[i] == L'\\') {
                    bs++;
                    i++;
                }
                if (p[i] == L'"') {
                    int half = bs / 2;
                    for (int k = 0; k < half; k++)
                        tok[tl++] = L'\\';
                    if (bs % 2 == 1)
                        tok[tl++] = L'"';
                    else
                        inq = !inq;
                    i++;
                } else {
                    for (int k = 0; k < bs; k++)
                        tok[tl++] = L'\\';
                }
                continue;
            }
            if (ch == L'"') {
                inq = !inq;
                i++;
                continue;
            }
            if (!inq && win_utf8_ws((unsigned int)ch))
                break;
            tok[tl++] = ch;
            i++;
        }
        int need = WideCharToMultiByte(MAIN_CP_UTF8, MAIN_WC_ERR_INVALID_CHARS, tok, (int)tl, NULL,
                                       0, NULL, NULL);
        if (need <= 0) {
            for (int k = 0; k < argc; k++)
                free(args[k]);
            free(args);
            free(tok);
            return NULL;
        }
        char *u = (char *)malloc((size_t)need + 1);
        if (!u) {
            for (int k = 0; k < argc; k++)
                free(args[k]);
            free(args);
            free(tok);
            return NULL;
        }
        WideCharToMultiByte(MAIN_CP_UTF8, MAIN_WC_ERR_INVALID_CHARS, tok, (int)tl, u, need, NULL,
                            NULL);
        u[need] = '\0';
        args[argc++] = u;
    }
    free(tok);
    args[argc] = NULL;
    *out_argc = argc;
    return args;
}
#endif

static int target_feature_bit(const char *name) {
    if (strcmp(name, "sse2") == 0)
        return TARGET_FEAT_SSE2;
    if (strcmp(name, "sse4.2") == 0)
        return TARGET_FEAT_SSE4_2;
    if (strcmp(name, "popcnt") == 0)
        return TARGET_FEAT_POPCNT;
    if (strcmp(name, "bmi1") == 0)
        return TARGET_FEAT_BMI1;
    if (strcmp(name, "bmi2") == 0)
        return TARGET_FEAT_BMI2;
    if (strcmp(name, "lzcnt") == 0)
        return TARGET_FEAT_LZCNT;
    if (strcmp(name, "avx") == 0)
        return TARGET_FEAT_AVX;
    if (strcmp(name, "avx2") == 0)
        return TARGET_FEAT_AVX2;
    if (strcmp(name, "fma") == 0)
        return TARGET_FEAT_FMA;
    return 0;
}

static int parse_target_feature_list(const char *spec, int *explicit_on, int *explicit_off) {
    if (spec == NULL || spec[0] == '\0') {
        fprintf(stderr,
                "error: invalid target feature specifier '' (expected +<feature> or -<feature>)\n");
        return 0;
    }
    const char *p = spec;
    for (;;) {
        const char *comma = strchr(p, ',');
        size_t len = comma ? (size_t)(comma - p) : strlen(p);
        char tok[64];
        if (len >= sizeof(tok))
            len = sizeof(tok) - 1;
        memcpy(tok, p, len);
        tok[len] = '\0';
        if (len < 2 || (tok[0] != '+' && tok[0] != '-')) {
            fprintf(stderr,
                    "error: invalid target feature specifier '%s' "
                    "(expected +<feature> or -<feature>)\n",
                    tok);
            return 0;
        }
        int enable = (tok[0] == '+');
        const char *fname = tok + 1;
        int bit = target_feature_bit(fname);
        if (bit == 0) {
            fprintf(stderr, "error: unknown target feature '%s'\n", fname);
            return 0;
        }
        if (enable) {
            *explicit_on |= bit;
            *explicit_off &= ~bit;
        } else {
            *explicit_off |= bit;
            *explicit_on &= ~bit;
        }
        if (!comma)
            break;
        p = comma + 1;
    }
    return 1;
}

static int finalize_target_features(int explicit_on, int explicit_off, int target_8086,
                                    int *out_mask) {
    static const struct {
        int dep;
        const char *dep_name;
        int req;
        const char *req_name;
    } deps[] = {
        {TARGET_FEAT_AVX2, "avx2", TARGET_FEAT_AVX, "avx"},
        {TARGET_FEAT_FMA, "fma", TARGET_FEAT_AVX, "avx"},
        {TARGET_FEAT_AVX, "avx", TARGET_FEAT_SSE4_2, "sse4.2"},
        {TARGET_FEAT_BMI2, "bmi2", TARGET_FEAT_BMI1, "bmi1"},
        {TARGET_FEAT_SSE4_2, "sse4.2", TARGET_FEAT_SSE2, "sse2"},
    };
    if (!target_8086 && (explicit_off & TARGET_FEAT_SSE2)) {
        fprintf(stderr, "error: cannot disable baseline target feature 'sse2' on x86-64\n");
        return 0;
    }
    for (size_t i = 0; i < sizeof(deps) / sizeof(deps[0]); i++) {
        if ((explicit_on & deps[i].dep) && (explicit_off & deps[i].req)) {
            fprintf(stderr, "error: conflicting target feature flags: '%s' is required by '%s'\n",
                    deps[i].req_name, deps[i].dep_name);
            return 0;
        }
    }
    int mask = (target_8086 ? 0 : TARGET_FEAT_SSE2) | explicit_on;
    for (int pass = 0; pass < 4; pass++) {
        for (size_t i = 0; i < sizeof(deps) / sizeof(deps[0]); i++) {
            if (mask & deps[i].dep)
                mask |= deps[i].req;
        }
    }
    *out_mask = mask;
    return 1;
}

int main(int argc, char **argv) {
#if defined(_WIN32)
    /* TC-0366 / ADR-0082: decode the Unicode Windows command line to UTF-8 argv
     * (strict CP_UTF8), mirroring the self-hosted sys::argv scanner so that
     * --build-define values with UTF-8 bytes and non-ASCII paths behave the same
     * on both frontends regardless of the process ANSI code page. */
    {
        int wargc = 0;
        char **wargv = win_utf8_argv(&wargc);
        if (wargv) {
            argc = wargc;
            argv = wargv;
        }
    }
#endif
    char *input_file = NULL;
    char *output_exe = NULL;
    char *output_asm = NULL;
    int asm_only = 0;
    int dump_tokens = 0;
    int dump_ast = 0;
    int dump_ir = 0;
    int dump_ssa = 0;
    int dump_ssa_opt = 0;
    int dump_ssa_regalloc = 0;
    int dump_ssa_x64_regalloc = 0;
    int dump_ssa_stats = 0;
    int dump_ssa_lower = 0;
    int ssa_codegen = 0;
    int ssa_regalloc_codegen = 0;
    int opt_level = 1;
    int debug_info = 0;
    int tf_explicit_on = 0;
    int tf_explicit_off = 0;
    int target_8086 = 0;
    int target_freestanding = 0;
    int target_uefi = 0;
    int win64_tatum = 0;
    int user_program = 0;
    int format_kex = 0;
    int static_options = 0;
    int no_runtime = 0;
    const char *entry_symbol = NULL;
    char runtime_path[MAIN_PATH_MAX];
    const char *cli_lib_paths[16];
    int cli_lib_path_count = 0;
    const char *config_file = NULL;
    const char *manifest_file = NULL;
    int check_specs = 0;
    const char *lock_file = NULL;
    const char *checksum_dir = NULL;
    const char *verify_lock = NULL;
    int fetch_deps_flag = 0;
    int resolve_flag = 0;
    int update_lock_flag = 0;
    const char *update_lock_file = NULL;
    int locked_flag = 0;
    int frozen_flag = 0;
    const char *registry_arg = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--version") == 0 || strcmp(argv[i], "-V") == 0) {
            print_version_identity();
            return 0;
        } else if (strcmp(argv[i], "--build-define") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: --build-define requires NAME=VALUE\n");
                return 1;
            }
            if (!build_define_parse(argv[++i]))
                return 1;
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            output_exe = argv[++i];
            if (!main_check_len(output_exe, MAIN_PATH_MAX, "output file path", "-o"))
                return 1;
        } else if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
            output_asm = argv[++i];
            if (!main_check_len(output_asm, MAIN_PATH_MAX, "assembly file path", "-c"))
                return 1;
        } else if (strcmp(argv[i], "-S") == 0) {
            asm_only = 1;
        } else if (strcmp(argv[i], "--tokens") == 0) {
            dump_tokens = 1;
        } else if (strcmp(argv[i], "--ast") == 0) {
            dump_ast = 1;
        } else if (strcmp(argv[i], "--ir") == 0) {
            dump_ir = 1;
        } else if (strcmp(argv[i], "--ssa") == 0) {
            dump_ssa = 1;
        } else if (strcmp(argv[i], "--ssa-opt") == 0) {
            dump_ssa_opt = 1;
        } else if (strcmp(argv[i], "--ssa-regalloc") == 0) {
            dump_ssa_regalloc = 1;
        } else if (strcmp(argv[i], "--ssa-x64-regalloc") == 0) {
            dump_ssa_x64_regalloc = 1;
        } else if (strcmp(argv[i], "--ssa-stats") == 0) {
            dump_ssa_stats = 1;
        } else if (strcmp(argv[i], "--ssa-lower") == 0) {
            dump_ssa_lower = 1;
        } else if (strcmp(argv[i], "--ssa-codegen") == 0) {
            ssa_codegen = 1;
        } else if (strcmp(argv[i], "--ssa-regalloc-codegen") == 0) {
            ssa_regalloc_codegen = 1;
        } else if (strcmp(argv[i], "-O0") == 0) {
            opt_level = 0;
        } else if (strcmp(argv[i], "-O1") == 0) {
            opt_level = 1;
        } else if (strcmp(argv[i], "-g") == 0 || strcmp(argv[i], "--debug-info") == 0) {
            debug_info = 1;
        } else if (strncmp(argv[i], "--target-feature=", 17) == 0) {
            if (!parse_target_feature_list(argv[i] + 17, &tf_explicit_on, &tf_explicit_off))
                return 1;
        } else if (strncmp(argv[i], "-O", 2) == 0) {
            fprintf(stderr, "error: unknown optimization level '%s' (supported: -O0, -O1)\n",
                    argv[i]);
            return 1;
        } else if ((strcmp(argv[i], "-L") == 0 || strcmp(argv[i], "--lib-path") == 0) &&
                   i + 1 < argc) {
            if (cli_lib_path_count < 16)
                cli_lib_paths[cli_lib_path_count++] = argv[++i];
        } else if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            config_file = argv[++i];
        } else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) {
            manifest_file = argv[++i];
        } else if (strcmp(argv[i], "--check-specs") == 0) {
            check_specs = 1;
        } else if (strcmp(argv[i], "--lock") == 0 && i + 1 < argc) {
            lock_file = argv[++i];
        } else if (strcmp(argv[i], "--checksum") == 0 && i + 1 < argc) {
            checksum_dir = argv[++i];
        } else if (strcmp(argv[i], "--verify-lock") == 0 && i + 1 < argc) {
            verify_lock = argv[++i];
        } else if (strcmp(argv[i], "--fetch") == 0) {
            fetch_deps_flag = 1;
        } else if (strcmp(argv[i], "--resolve") == 0) {
            resolve_flag = 1;
        } else if (strcmp(argv[i], "--update-lock") == 0) {
            update_lock_flag = 1;
            if (i + 1 < argc && argv[i + 1][0] != '-')
                update_lock_file = argv[++i];
        } else if (strcmp(argv[i], "--locked") == 0) {
            locked_flag = 1;
        } else if (strcmp(argv[i], "--frozen") == 0) {
            frozen_flag = 1;
        } else if (strcmp(argv[i], "--registry") == 0) {
            if (i + 1 < argc) {
                registry_arg = argv[++i];
            } else {
                fprintf(stderr, "error: --registry requires <dir>\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--verbose") == 0) {
            g_verbose = 1;
        } else if (strcmp(argv[i], "--format=kex") == 0) {
            format_kex = 1;
            user_program = 1;
            win64_tatum = 1;
        } else if (strcmp(argv[i], "--static") == 0 || strcmp(argv[i], "--pie=no") == 0 ||
                   strcmp(argv[i], "--no-relocations") == 0) {
            static_options = 1;
        } else if (strcmp(argv[i], "--entry=_start") == 0) {
            entry_symbol = "_start";
        } else if (strcmp(argv[i], "--user-program") == 0) {
            user_program = 1;
            win64_tatum = 1;
        } else if (strcmp(argv[i], "--object-format=win64") == 0) {
            win64_tatum = 1;
        } else if (strcmp(argv[i], "--no-runtime") == 0) {
            no_runtime = 1;
        } else if (strcmp(argv[i], "--entry") == 0) {
            if (i + 1 < argc) {
                entry_symbol = argv[++i];
            } else {
                fprintf(stderr, "error: --entry requires <symbol>\n");
                return 1;
            }
        } else if (strncmp(argv[i], "--target=", 9) == 0) {
            /* ADR-0014 / ADR-0022 */
            if (strcmp(argv[i] + 9, "8086-rom") == 0) {
                target_8086 = 1;
            } else if (strcmp(argv[i] + 9, "x64-freestanding") == 0) {
                target_freestanding = 1;
                no_runtime = 1;
                module_set_reject_std_layer(1); /* ADR-0030 decision 5 */
            } else if (strcmp(argv[i] + 9, "uefi") == 0) {
                target_uefi = 1;
                target_freestanding = 1;
                win64_tatum = 1;
                no_runtime = 1;
                module_set_reject_std_layer(1); /* ADR-0030 decision 5 */
            } else {
                fprintf(
                    stderr,
                    "error: unknown target '%s' (supported: 8086-rom, x64-freestanding, uefi)\n",
                    argv[i] + 9);
                return 1;
            }
        } else if (argv[i][0] != '-') {
            input_file = argv[i];
        } else {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            return 1;
        }
    }

    if (static_options && !format_kex) {
        fprintf(stderr, "error: --static, --pie=no and --no-relocations require --format=kex\n");
        return 1;
    }
    if (user_program && entry_symbol && strcmp(entry_symbol, "_start") != 0) {
        fprintf(stderr, "error: --user-program requires entry _start\n");
        return 1;
    }
    if (user_program)
        entry_symbol = "_start";
    /* ADR-0056 / FR-37: cfg target snapshot for parser (shared by all modules/imports) */
    {
        CfgTargetInfo cfg_info;
        const char *host_os_name = platform_target_os_name();
        cfg_info.os_id = CFG_OS_WINDOWS;
        if (host_os_name != NULL) {
            if (strcmp(host_os_name, "linux") == 0)
                cfg_info.os_id = CFG_OS_LINUX;
            else if (strcmp(host_os_name, "darwin") == 0)
                cfg_info.os_id = CFG_OS_DARWIN;
        }
        cfg_info.arch_id = CFG_ARCH_X86_64;
        cfg_info.freestanding = 0;
        cfg_info.target_features = TARGET_FEAT_SSE2;
        if (target_8086) {
            cfg_info.os_id = CFG_OS_NONE;
            cfg_info.arch_id = CFG_ARCH_X86;
            cfg_info.freestanding = 1;
        } else if (target_uefi) {
            cfg_info.os_id = CFG_OS_UEFI;
            cfg_info.freestanding = 1;
        } else if (target_freestanding) {
            cfg_info.os_id = CFG_OS_NONE;
            cfg_info.freestanding = 1;
        }
        if (!finalize_target_features(tf_explicit_on, tf_explicit_off, target_8086,
                                      &cfg_info.target_features))
            return 1;
        parser_set_cfg_target(cfg_info);
        codegen_set_target_features(cfg_info.target_features);
    }
    /* ADR-0082 / FR-38: install the build-define table before any lowering. */
    irgen_set_build_consts((const char *const *)g_build_define_name_ptrs,
                           (const char *const *)g_build_define_value_ptrs, g_build_define_count);
    if (win64_tatum && (!target_freestanding || manifest_file || target_8086)) {
        fprintf(stderr,
                "error: --object-format=win64 requires a single-file x64-freestanding target\n");
        return 1;
    }
    if (check_specs && !manifest_file) {
        fprintf(stderr, "error: --check-specs requires --manifest <file>\n");
        return 1;
    }
    if (verify_lock && !manifest_file) {
        fprintf(stderr, "error: --verify-lock requires --manifest <file>\n");
        return 1;
    }
    if (fetch_deps_flag && !manifest_file) {
        fprintf(stderr, "error: --fetch requires --manifest <file>\n");
        return 1;
    }
    if (resolve_flag && !manifest_file) {
        fprintf(stderr, "error: --resolve requires --manifest <file>\n");
        return 1;
    }
    if (update_lock_flag && !manifest_file) {
        fprintf(stderr, "error: --update-lock requires --manifest <file>\n");
        return 1;
    }
    if ((locked_flag || frozen_flag) && !manifest_file) {
        fprintf(stderr, "error: --%s requires --manifest <file>\n",
                frozen_flag ? "frozen" : "locked");
        return 1;
    }
    if (frozen_flag && update_lock_flag) {
        fprintf(stderr, "error: --frozen cannot be combined with --update-lock\n");
        return 1;
    }
    if (frozen_flag && (fetch_deps_flag || resolve_flag)) {
        fprintf(stderr, "error: --frozen cannot be combined with --fetch or --resolve\n");
        return 1;
    }

    Manifest pkg_manifest;
    int have_pkg_manifest = 0;
    manifest_init(&pkg_manifest);

    if (manifest_file) {
        Manifest manifest;
        if (!manifest_parse(manifest_file, &manifest))
            return 1;
        if (check_specs && !manifest_check_dep_specs(&manifest, manifest_file)) {
            manifest_free(&manifest);
            return 1;
        }
        /* ADR-0045 D5/D6：--locked / --frozen 只读守卫，排在 verify-lock 与 fetch 之前。 */
        if (locked_flag || frozen_flag) {
            const char *guard_lock = verify_lock ? verify_lock : lock_file;
            char guard_default[MAIN_PATH_MAX];
            if (!guard_lock) {
                if (!default_lock_path(manifest_file, guard_default, sizeof(guard_default))) {
                    manifest_free(&manifest);
                    return 1;
                }
                guard_lock = guard_default;
            }
            if (platform_path_kind(guard_lock) != 2) {
                diag_error(guard_lock, 0, 0, "no lock file present, run --update-lock first");
                manifest_free(&manifest);
                return 1;
            }
            LockFile guard_lf;
            if (!lockfile_parse(guard_lock, &guard_lf)) {
                manifest_free(&manifest);
                return 1;
            }
            char guard_registry[MAIN_REGISTRY_MAX];
            if (!resolve_registry_root(registry_arg, config_file, guard_registry,
                                       sizeof(guard_registry))) {
                lockfile_free(&guard_lf);
                manifest_free(&manifest);
                return 1;
            }
            int guard_ok =
                frozen_flag ? depverify_frozen(&manifest, &guard_lf, manifest_file, guard_lock,
                                               guard_registry[0] ? guard_registry : NULL)
                            : depverify_check_quiet(&manifest, &guard_lf, manifest_file, guard_lock,
                                                    guard_registry[0] ? guard_registry : NULL);
            lockfile_free(&guard_lf);
            if (!guard_ok) {
                if (locked_flag)
                    diag_error(guard_lock, 0, 0, "lock file is out of date, run --update-lock");
                manifest_free(&manifest);
                return 1;
            }
        }
        if (verify_lock) {
            LockFile lock;
            if (!lockfile_parse(verify_lock, &lock)) {
                manifest_free(&manifest);
                return 1;
            }
            char verify_registry[MAIN_REGISTRY_MAX];
            if (!resolve_registry_root(registry_arg, config_file, verify_registry,
                                       sizeof(verify_registry))) {
                lockfile_free(&lock);
                manifest_free(&manifest);
                return 1;
            }
            int verify_ok = depverify_check(&manifest, &lock, manifest_file, verify_lock,
                                            verify_registry[0] ? verify_registry : NULL);
            lockfile_free(&lock);
            if (!verify_ok) {
                manifest_free(&manifest);
                return 1;
            }
        }
        if (fetch_deps_flag) {
            /* 顺序按 ADR-0020 D6：manifest → check-specs → verify-lock → fetch */
            LockFile lock;
            int have_lock = 0;
            if (lock_file) {
                if (!lockfile_parse(lock_file, &lock)) {
                    manifest_free(&manifest);
                    return 1;
                }
                have_lock = 1;
            }
            /* registry 根优先级：--registry > MATUM_REGISTRY > 配置 registry_root >
             * 默认 <manifest 目录>/registry（ADR-0020 D2）。 */
            char registry_root[MAIN_REGISTRY_MAX];
            if (!resolve_registry_root(registry_arg, config_file, registry_root,
                                       sizeof(registry_root))) {
                if (have_lock)
                    lockfile_free(&lock);
                manifest_free(&manifest);
                return 1;
            }

            int fetch_ok = depclosure_fetch(&manifest, have_lock ? &lock : NULL, manifest_file,
                                            registry_root[0] ? registry_root : NULL);
            if (have_lock)
                lockfile_free(&lock);
            if (!fetch_ok) {
                manifest_free(&manifest);
                return 1;
            }
        }
        if (resolve_flag) {
            /* 只读输出（ADR-0042 D7）：不写 matum.lock，只打印选定结果。
             * 锁优先路径读锁：显式 --lock > 默认 <manifest 目录>/matum.lock（存在才读）。 */
            LockFile lock;
            int have_lock = 0;
            const char *effective_lock = lock_file;
            char default_lock[MAIN_PATH_MAX];
            if (!effective_lock) {
                if (!default_lock_path(manifest_file, default_lock, sizeof(default_lock))) {
                    manifest_free(&manifest);
                    return 1;
                }
                if (platform_path_kind(default_lock) == 2)
                    effective_lock = default_lock;
            }
            if (effective_lock) {
                if (!lockfile_parse(effective_lock, &lock)) {
                    manifest_free(&manifest);
                    return 1;
                }
                have_lock = 1;
            }
            /* registry 根优先级与 --fetch 相同（ADR-0020 D2）。 */
            char registry_root[MAIN_REGISTRY_MAX];
            if (!resolve_registry_root(registry_arg, config_file, registry_root,
                                       sizeof(registry_root))) {
                if (have_lock)
                    lockfile_free(&lock);
                manifest_free(&manifest);
                return 1;
            }

            /* 闭包化（ADR-0043 D7）：求解对象是依赖闭包全集，不只是根清单的直接依赖。 */
            int resolve_ok = depclosure_resolve(&manifest, have_lock ? &lock : NULL, manifest_file,
                                                registry_root[0] ? registry_root : NULL);
            if (have_lock)
                lockfile_free(&lock);
            manifest_free(&manifest);
            return resolve_ok ? 0 : 1;
        }
        if (update_lock_flag) {
            /* ADR-0045 D4：显式触发、锁优先求解、逐包复算 checksum、全量原子重写；
             * 不获取依赖、不隐式联网（D3/D4）。 */
            const char *input_lock = lock_file;
            char input_default[MAIN_PATH_MAX];
            if (!input_lock) {
                if (!default_lock_path(manifest_file, input_default, sizeof(input_default))) {
                    manifest_free(&manifest);
                    return 1;
                }
                if (platform_path_kind(input_default) == 2)
                    input_lock = input_default;
            }
            LockFile lock;
            int have_lock = 0;
            if (input_lock) {
                if (!lockfile_parse(input_lock, &lock)) {
                    manifest_free(&manifest);
                    return 1;
                }
                have_lock = 1;
            }
            char target_lock[MAIN_PATH_MAX];
            if (update_lock_file) {
                if (!main_check_len(update_lock_file, sizeof(target_lock), "lock file path",
                                    "--update-lock")) {
                    if (have_lock)
                        lockfile_free(&lock);
                    manifest_free(&manifest);
                    return 1;
                }
                memcpy(target_lock, update_lock_file, strlen(update_lock_file) + 1);
            } else if (!default_lock_path(manifest_file, target_lock, sizeof(target_lock))) {
                if (have_lock)
                    lockfile_free(&lock);
                manifest_free(&manifest);
                return 1;
            }
            char registry_root[MAIN_REGISTRY_MAX];
            if (!resolve_registry_root(registry_arg, config_file, registry_root,
                                       sizeof(registry_root))) {
                if (have_lock)
                    lockfile_free(&lock);
                manifest_free(&manifest);
                return 1;
            }
            int write_ok =
                depclosure_write_lock(&manifest, have_lock ? &lock : NULL, manifest_file,
                                      registry_root[0] ? registry_root : NULL, target_lock);
            if (have_lock)
                lockfile_free(&lock);
            manifest_free(&manifest);
            return write_ok ? 0 : 1;
        }
        if (!input_file) {
            if (!check_specs && !verify_lock && !fetch_deps_flag && manifest.module_count > 0 &&
                output_exe) {
                pkg_manifest = manifest;
                have_pkg_manifest = 1;
                input_file = (char *)manifest_file;
            } else {
                /* --check-specs / --verify-lock / --fetch 已各自输出结果，不再叠打印清单四字段 */
                if (!check_specs && !verify_lock && !fetch_deps_flag)
                    manifest_print(&manifest);
                manifest_free(&manifest);
                return 0;
            }
        } else {
            manifest_free(&manifest);
        }
    }

    if (lock_file) {
        LockFile lock;
        if (!lockfile_parse(lock_file, &lock))
            return 1;
        if (!input_file) {
            lockfile_print(&lock);
            lockfile_free(&lock);
            return 0;
        }
        lockfile_free(&lock);
    }

    if (checksum_dir) {
        char hex[65];
        if (!checksum_tree(checksum_dir, hex))
            return 1;
        if (!input_file) {
            printf("sha256:%s\n", hex);
            return 0;
        }
    }

    if (!input_file) {
        fprintf(stderr, "error: no input file\n");
        print_usage(argv[0]);
        return 1;
    }

    /* Precedence: --lib-path/-L, then MATUM_LIB_PATH, then --config, then
     * built-in defaults (repository / executable-relative locations). */
    for (int i = 0; i < cli_lib_path_count; i++) {
        if (!add_lib_path_list(cli_lib_paths[i], "--lib-path"))
            return 1;
    }
    if (!add_lib_path_list(getenv("MATUM_LIB_PATH"), "MATUM_LIB_PATH"))
        return 1;
    if (config_file && !parse_lib_config(config_file)) {
        return 1;
    }
    add_default_lib_paths(argv[0]);

    /* BUG-049 / TC-0149：单文件分支的默认产物名由输入路径派生；在读源与代码生成
     * 之前按实际分支预检并派生到 MAIN_PATH_MAX 缓冲，禁止 snprintf 静默截断与
     * strcat 写穿。超限锚输入文件诊断。 */
    char default_asm_file[MAIN_PATH_MAX] = "";
    char default_bin_file[MAIN_PATH_MAX] = "";
    char default_kex[MAIN_PATH_MAX] = "";
    char default_efi[MAIN_PATH_MAX] = "";
    char default_obj_file[MAIN_PATH_MAX] = "";
    char default_exe_file[MAIN_PATH_MAX] = "";
    if (!have_pkg_manifest) {
        /* ADR-0052：非 -S 模式的汇编是平台层管理的中间文件，驱动不再为它派生路径；
         * 只有 -S 且未给 -c 时才需要默认汇编产物路径（`.asm` / 平台后缀）。 */
        const char *default_asm_ext = target_8086 ? ".asm" : platform_asm_ext();
        if (!output_asm && asm_only &&
            !derive_output_path(default_asm_file, sizeof(default_asm_file), input_file,
                                default_asm_ext, 1, "assembly file path", input_file))
            return 1;
        if (!output_exe && !asm_only) {
            if (target_8086) {
                if (!derive_output_path(default_bin_file, sizeof(default_bin_file), input_file,
                                        ".bin", 1, "ROM image path", input_file))
                    return 1;
            } else if (format_kex) {
                if (!derive_output_path(default_kex, sizeof(default_kex), input_file, ".kex", 0,
                                        "KEX image path", input_file))
                    return 1;
            } else if (target_uefi) {
                if (!derive_output_path(default_efi, sizeof(default_efi), input_file, ".efi", 1,
                                        "UEFI image path", input_file))
                    return 1;
            } else if (target_freestanding) {
                if (!derive_output_path(default_obj_file, sizeof(default_obj_file), input_file,
                                        ".obj", 1, "object file path", input_file))
                    return 1;
            } else {
                /* BUG-050 / TC-0150：普通链接的默认可执行文件名由平台层派生
                 * （Windows 追加 .exe）；超 2047 字节在读源前诊断，不再截到 512。 */
                size_t need = 0;
                if (!platform_default_exe_name(input_file, default_exe_file,
                                               sizeof(default_exe_file), &need)) {
                    diag_error(input_file, 0, 0,
                               "output file path is too long (%zu bytes, limit %zu bytes)", need,
                               sizeof(default_exe_file) - 1);
                    return 1;
                }
            }
        }
    }

    char *source = NULL;
    if (!have_pkg_manifest) {
        source = read_file(input_file);
        if (!source) {
            path_failure_hint(input_file);
            return 1;
        }
    }

    ASTNode *runtime_ast = NULL;
    PreludePaths prelude_paths;
    PreludeUnit prelude[PRELUDE_MAX_FILES];
    int prelude_count = 0;
    if (!no_runtime) {
        int runtime_res = read_runtime_source(argv[0], &prelude_paths, runtime_path,
                                              sizeof(runtime_path), !target_8086);
        if (runtime_res < 0) {
            /* 路径超限等已由 read_runtime_source 报诊断（BUG-048 / TC-0148）。 */
            free(source);
            return 1;
        }
        if (runtime_res == 0) {
            fprintf(stderr, "error: cannot find standard library stdio.mtm in the library "
                            "search path; set MATUM_LIB_PATH, pass -L/--lib-path, or run "
                            "from the matum source tree\n");
            free(source);
            return 1;
        }

        for (int i = 0; i < prelude_paths.count; i++) {
            const char *p = prelude_paths.paths[i];
            char *p_src = read_file(p);
            if (!p_src) {
                fprintf(stderr, "error: cannot read prelude file '%s'\n", p);
                path_failure_hint(p);
                for (int j = 0; j < prelude_count; j++)
                    ast_free(prelude[j].ast);
                free(source);
                return 1;
            }
            pre_register_imported_types(p_src, p, 0);
            int p_err = 0;
            ASTNode *p_ast = parse_source_to_ast(p_src, p, &p_err);
            free(p_src);
            if (p_err || !p_ast) {
                fprintf(stderr, "compilation aborted due to errors in prelude '%s'\n", p);
                ast_free(p_ast);
                for (int j = 0; j < prelude_count; j++)
                    ast_free(prelude[j].ast);
                free(source);
                return 1;
            }
            prelude[prelude_count].path = p;
            prelude[prelude_count].ast = p_ast;
            prelude_count++;
        }

        int runtime_had_error = 0;
        runtime_ast = module_load_program_with_prelude(NULL, NULL, prelude, prelude_count,
                                                       &runtime_had_error, NULL);
        if (runtime_had_error || !runtime_ast) {
            fprintf(stderr, "compilation aborted due to runtime module errors.\n");
            ast_free(runtime_ast);
            free(source);
            return 1;
        }
    }

    ASTNode *ast = NULL;
    int module_had_error = 0;
    if (have_pkg_manifest) {
        PackageBuild pkg_build;
        int ok = module_build_package(manifest_file, &pkg_manifest, &pkg_build);
        manifest_free(&pkg_manifest);
        if (!ok || pkg_build.count <= 0) {
            fprintf(stderr, "compilation aborted due to module errors.\n");
            module_package_build_free(&pkg_build);
            ast_free(runtime_ast);
            return 1;
        }

        const char *ref_out = output_asm ? output_asm : output_exe;
        const char *out_anchor = output_asm ? "-c" : "-o";
        char out_dir[MAIN_PATH_MAX] = ".";
        if (ref_out && !directory_of(ref_out, out_dir, sizeof(out_dir))) {
            diag_error(out_anchor, 0, 0, "output directory path is too long (limit %zu bytes)",
                       sizeof(out_dir) - 1);
            module_package_build_free(&pkg_build);
            ast_free(runtime_ast);
            return 1;
        }

        /* BUG-050 / TC-0150：包构建默认可执行文件名由 manifest 路径派生
         * （平台后缀），超限在写任何产物前诊断。 */
        char pkg_default_exe[MAIN_PATH_MAX] = "";
        if (!output_exe && !asm_only) {
            size_t need = 0;
            if (!platform_default_exe_name(manifest_file, pkg_default_exe, sizeof(pkg_default_exe),
                                           &need)) {
                diag_error(manifest_file, 0, 0,
                           "output file path is too long (%zu bytes, limit %zu bytes)", need,
                           sizeof(pkg_default_exe) - 1);
                module_package_build_free(&pkg_build);
                ast_free(runtime_ast);
                return 1;
            }
        }

        const char *asm_ext = platform_asm_ext();
        for (int u = 0; u < pkg_build.count; u++) {
            ModuleUnit *unit = &pkg_build.units[u];
            if (!check_unit_artifact_path(out_dir, unit->name, ".mtmi", "interface file path",
                                          out_anchor) ||
                !check_unit_artifact_path(out_dir, unit->name, asm_ext, "assembly file path",
                                          out_anchor)) {
                module_package_build_free(&pkg_build);
                ast_free(runtime_ast);
                return 1;
            }
        }

        char **asm_paths = (char **)calloc((size_t)pkg_build.count, sizeof(char *));
        int build_ok = (asm_paths != NULL);
        for (int u = 0; u < pkg_build.count && build_ok; u++) {
            ModuleUnit *unit = &pkg_build.units[u];
            char mtmi_path[MAIN_PATH_MAX];
            snprintf(mtmi_path, sizeof(mtmi_path), "%s/%s.mtmi", out_dir, unit->name);
            if (!write_file(mtmi_path, unit->mtmi_text ? unit->mtmi_text : "")) {
                fprintf(stderr, "error: failed to write interface file '%s'\n", mtmi_path);
                path_failure_hint(mtmi_path);
                build_ok = 0;
                break;
            }

            ASTNode *compile_ast = unit->ast;
            ASTNode *entry_merged = NULL;
            int unit_user_stmt_start = 0;
            if (unit->is_entry && runtime_ast) {
                unit_user_stmt_start = runtime_ast->stmt_count;
                entry_merged = ast_new_program();
                entry_merged->namespace_name =
                    unit->ast->namespace_name ? strdup(unit->ast->namespace_name) : NULL;
                for (int i = 0; i < runtime_ast->stmt_count; i++)
                    ast_add_stmt(entry_merged, runtime_ast->stmts[i]);
                for (int i = 0; i < unit->ast->stmt_count; i++)
                    ast_add_stmt(entry_merged, unit->ast->stmts[i]);
                free(runtime_ast->stmts);
                free(runtime_ast->namespace_name);
                free(runtime_ast);
                runtime_ast = NULL;
                free(unit->ast->stmts);
                free(unit->ast->namespace_name);
                free(unit->ast);
                unit->ast = entry_merged;
                compile_ast = entry_merged;
            }

            int eff_ssa_codegen = ssa_codegen || (opt_level >= 1);
            int eff_ssa_regalloc = ssa_regalloc_codegen || (opt_level >= 1);
            codegen_set_ir_dump(dump_ir, (eff_ssa_codegen || eff_ssa_regalloc || dump_ir)
                                             ? unit_user_stmt_start
                                             : -1);
            codegen_set_ssa_codegen(eff_ssa_codegen);
            codegen_set_ssa_regalloc_codegen(eff_ssa_regalloc);
            codegen_set_debug_info(debug_info);
            platform_set_debug_info(debug_info);
            codegen_set_unit_mode(unit->is_entry ? 0 : 1, 1);
            codegen_set_freestanding(target_freestanding,
                                     entry_symbol ? entry_symbol : "kernel_main");
            codegen_set_source_path(manifest_file);
            char *u_asm = codegen_generate(compile_ast, platform_codegen_target());
            codegen_set_freestanding(0, NULL);
            codegen_set_unit_mode(0, 0);
            codegen_set_ssa_codegen(0);
            codegen_set_ssa_regalloc_codegen(0);
            codegen_set_debug_info(0);
            codegen_set_ir_dump(0, -1);
            if (codegen_had_error() || !u_asm) {
                free(u_asm);
                build_ok = 0;
                break;
            }

            size_t asm_need = strlen(out_dir) + 1 + strlen(unit->name) + strlen(asm_ext);
            asm_paths[u] = (char *)malloc(asm_need + 1);
            if (!asm_paths[u]) {
                free(u_asm);
                build_ok = 0;
                break;
            }
            snprintf(asm_paths[u], asm_need + 1, "%s/%s%s", out_dir, unit->name, asm_ext);
            if (!write_file(asm_paths[u], u_asm)) {
                fprintf(stderr, "error: failed to write assembly file '%s'\n", asm_paths[u]);
                path_failure_hint(asm_paths[u]);
                free(u_asm);
                build_ok = 0;
                break;
            }
            free(u_asm);
        }

        if (build_ok && !asm_only) {
            const char *exe_name = output_exe ? output_exe : pkg_default_exe;
            if (platform_assemble_link_many((const char **)asm_paths, pkg_build.count, exe_name) !=
                0) {
                fprintf(stderr, "error: compilation failed\n");
                path_failure_hint(exe_name);
                build_ok = 0;
            }
        }

        for (int u = 0; u < pkg_build.count; u++)
            free(asm_paths ? asm_paths[u] : NULL);
        free(asm_paths);
        module_package_build_free(&pkg_build);
        ast_free(runtime_ast);
        return build_ok ? 0 : 1;
    } else {
        pre_register_imported_types(source, input_file, 0);
        Lexer *lex = lexer_new(source, input_file);
        int token_count;
        Token **tokens = lexer_tokenize(lex, &token_count);

        if (dump_tokens) {
            printf("=== Tokens (%d) ===\n", token_count);
            for (int i = 0; i < token_count; i++) {
                printf("  line %d:%d  %-12s  '", tokens[i]->line, tokens[i]->col,
                       tok_type_name(tokens[i]->type));
                print_escaped_literal(tokens[i]->literal);
                printf("'\n");
            }
        }

        Parser *parser = parser_new(tokens, token_count, input_file);
        ast = parser_parse_program(parser);

        if (parser->had_error || diag_error_count() > 0) {
            fprintf(stderr, "compilation aborted due to parse errors.\n");
            ast_free(ast);
            ast_free(runtime_ast);
            parser_free(parser);
            for (int i = 0; i < token_count; i++)
                token_free(tokens[i]);
            free(tokens);
            lexer_free(lex);
            free(source);
            return 1;
        }

        ast = module_load_program(input_file, ast, &module_had_error);
        parser_free(parser);
        for (int i = 0; i < token_count; i++)
            token_free(tokens[i]);
        free(tokens);
        lexer_free(lex);
        if (module_had_error || !ast) {
            fprintf(stderr, "compilation aborted due to module errors.\n");
            ast_free(runtime_ast);
            free(source);
            return 1;
        }
    }

    if (user_program) {
        int runtime_error = 0;
        runtime_ast = parse_source_to_ast("function sys_putstr(s: string): void { return; }\n"
                                          "function sys_exit(status: i32): void { return; }\n",
                                          "<atalanta-user-runtime>", &runtime_error);
        if (runtime_error || !runtime_ast) {
            ast_free(ast);
            ast_free(runtime_ast);
            free(source);
            return 1;
        }
    }
    if (dump_ast) {
        printf("=== AST ===\n");
        ast_print(ast, 0);
    }

    int user_stmt_start = 0;
    if (runtime_ast) {
        ASTNode *merged = ast_new_program();
        merged->namespace_name = ast->namespace_name;
        merged->namespace_line = ast->namespace_line;
        ast->namespace_name = NULL;
        /* 合并顺序：预置库语句在前，输入文件语句在后；记录输入起始下标，
         * 供 --ir 只输出输入文件产生的函数/全局变量。 */
        user_stmt_start = runtime_ast->stmt_count;
        for (int i = 0; i < runtime_ast->stmt_count; i++)
            ast_add_stmt(merged, runtime_ast->stmts[i]);
        for (int i = 0; i < ast->stmt_count; i++)
            ast_add_stmt(merged, ast->stmts[i]);

        free(runtime_ast->stmts);
        free(runtime_ast);
        free(ast->stmts);
        free(ast);
        ast = merged;
    }

    char *asm_code;
    if (dump_ir) {
        printf("=== IR (TAC) ===\n");
    }
    codegen_set_ir_dump(dump_ir, user_stmt_start);
    codegen_set_ssa_dump(dump_ssa);
    codegen_set_ssa_opt_dump(dump_ssa_opt);
    codegen_set_ssa_regalloc_dump(dump_ssa_regalloc);
    codegen_set_ssa_x64_regalloc_dump(dump_ssa_x64_regalloc);
    codegen_set_ssa_stats_dump(dump_ssa_stats);
    codegen_set_ssa_lower_dump(dump_ssa_lower);
    if (opt_level >= 1) {
        ssa_codegen = 1;
        ssa_regalloc_codegen = 1;
    }
    codegen_set_ssa_codegen(ssa_codegen);
    codegen_set_ssa_regalloc_codegen(ssa_regalloc_codegen);
    codegen_set_debug_info(debug_info);
    codegen_set_opt_level(opt_level);
    platform_set_debug_info(debug_info);
    codegen_set_source_path(input_file);
    codegen_set_freestanding(target_freestanding, entry_symbol
                                                      ? entry_symbol
                                                      : (target_uefi ? "EfiMain" : "kernel_main"));
    if (target_8086) {
        asm_code = codegen_generate_8086(ast);
    } else {
        codegen_set_user_program(user_program);
        codegen_set_win64_tatum(win64_tatum);
        asm_code = codegen_generate(ast, win64_tatum ? CODEGEN_GAS : platform_codegen_target());
        codegen_set_win64_tatum(0);
        codegen_set_user_program(0);
    }
    codegen_set_freestanding(0, NULL);
    if (codegen_had_error() || diag_error_count() > 0) {
        free(asm_code);
        ast_free(ast);
        free(source);
        return 1;
    }
    /* ADR-0052：-S（含默认派生）与显式 -c 的汇编是调用方要的产物，按既有路径写出并保留；
     * 其余模式下驱动自己生成的汇编是中间文件，只把文本交给平台层写进本次构建的工作目录，
     * 由平台层在任何退出路径清理，驱动不再为它派生或写出任何路径。 */
    if (asm_only && !output_asm)
        output_asm = default_asm_file;

    if (output_asm) {
        if (!write_file(output_asm, asm_code)) {
            fprintf(stderr, "error: failed to write assembly file '%s'\n", output_asm);
            path_failure_hint(output_asm);
            return 1;
        }

        if (g_verbose)
            printf("Generated assembly: %s\n", output_asm);
    }

    size_t asm_len = strlen(asm_code);

    if (asm_only) {
        if (g_verbose)
            printf("Assembly generation complete. -S was specified, skipping assemble.\n");
    } else if (target_8086) {
        /* 16 位 ROM：外部 NASM `-f bin` 直出 flat 镜像，不需要链接器 */
        const char *bin_name = output_exe ? output_exe : default_bin_file;
        int rom_rc = output_asm
                         ? rom8086_assemble(output_asm, bin_name)
                         : platform_build_from_asm(asm_code, asm_len, PLAT_BUILD_ROM_BIN, bin_name);
        if (rom_rc != 0) {
            fprintf(stderr, "error: ROM assembly failed\n");
            path_failure_hint(bin_name);
            return 1;
        }
        if (g_verbose)
            printf("ROM image: %s\n", bin_name);
    } else if (format_kex) {
        const char *out = output_exe ? output_exe : default_kex;
        int link_result;
        if (output_asm) {
            char obj_file[MAIN_PATH_MAX];
            int n = snprintf(obj_file, sizeof(obj_file), "%s.matum-%d.obj", out, platform_pid());
            if (n < 0 || (size_t)n >= sizeof(obj_file)) {
                diag_error(output_exe ? "-o" : input_file, 0, 0,
                           "KEX object file path is too long (%zu bytes, limit %zu bytes)",
                           (size_t)(n < 0 ? 0 : n), sizeof(obj_file) - 1);
                return 1;
            }
            if (platform_assemble_win64_tatum(output_asm, obj_file) != 0) {
                fprintf(stderr, "error: freestanding assembly failed\n");
                path_failure_hint(obj_file);
                return 1;
            }
            link_result = platform_link_static_kex(obj_file, out);
            remove(obj_file);
        } else {
            link_result = platform_build_from_asm(asm_code, asm_len, PLAT_BUILD_KEX, out);
        }
        if (link_result != 0) {
            fprintf(stderr, "error: Tatum static KEX link failed (exit code %d)\n", link_result);
            path_failure_hint(out);
            return 1;
        }
    } else if (target_uefi) {
        const char *out = output_exe ? output_exe : default_efi;
        const char *uefi_entry = entry_symbol ? entry_symbol : "EfiMain";
        int link_result;
        if (output_asm || strcmp(uefi_entry, "EfiMain") != 0) {
            char tmp_asm[MAIN_PATH_MAX] = "";
            const char *asm_src = output_asm;
            if (!asm_src) {
                int na = snprintf(tmp_asm, sizeof(tmp_asm), "%s.matum-%d.asm", out, platform_pid());
                if (na < 0 || (size_t)na >= sizeof(tmp_asm)) {
                    diag_error(output_exe ? "-o" : input_file, 0, 0,
                               "UEFI assembly file path is too long (%zu bytes, limit %zu bytes)",
                               (size_t)(na < 0 ? 0 : na), sizeof(tmp_asm) - 1);
                    return 1;
                }
                if (!write_file(tmp_asm, asm_code)) {
                    fprintf(stderr, "error: failed to write assembly file '%s'\n", tmp_asm);
                    path_failure_hint(tmp_asm);
                    return 1;
                }
                asm_src = tmp_asm;
            }
            char obj_file[MAIN_PATH_MAX];
            int n = snprintf(obj_file, sizeof(obj_file), "%s.matum-%d.obj", out, platform_pid());
            if (n < 0 || (size_t)n >= sizeof(obj_file)) {
                if (tmp_asm[0])
                    remove(tmp_asm);
                diag_error(output_exe ? "-o" : input_file, 0, 0,
                           "UEFI object file path is too long (%zu bytes, limit %zu bytes)",
                           (size_t)(n < 0 ? 0 : n), sizeof(obj_file) - 1);
                return 1;
            }
            if (platform_assemble_win64_tatum(asm_src, obj_file) != 0) {
                if (tmp_asm[0])
                    remove(tmp_asm);
                fprintf(stderr, "error: UEFI assembly failed\n");
                path_failure_hint(obj_file);
                return 1;
            }
            link_result = platform_link_uefi(obj_file, uefi_entry, out);
            remove(obj_file);
            if (tmp_asm[0])
                remove(tmp_asm);
        } else {
            link_result = platform_build_from_asm(asm_code, asm_len, PLAT_BUILD_UEFI, out);
        }
        if (link_result != 0) {
            fprintf(stderr, "error: Tatum UEFI link failed (exit code %d)\n", link_result);
            path_failure_hint(out);
            return 1;
        }
        if (g_verbose)
            printf("UEFI image: %s\n", out);
    } else if (target_freestanding) {
        const char *obj_name = output_exe ? output_exe : default_obj_file;
        int obj_rc;
        if (output_asm)
            obj_rc = win64_tatum ? platform_assemble_win64_tatum(output_asm, obj_name)
                                 : platform_assemble_freestanding(output_asm, obj_name);
        else
            obj_rc = platform_build_from_asm(
                asm_code, asm_len, win64_tatum ? PLAT_BUILD_OBJ_WIN64 : PLAT_BUILD_OBJ, obj_name);
        if (obj_rc != 0) {
            fprintf(stderr, "error: freestanding assembly failed\n");
            path_failure_hint(obj_name);
            return 1;
        }
        if (g_verbose)
            printf("Freestanding object: %s\n", obj_name);
    } else {
        const char *exe_name = output_exe ? output_exe : default_exe_file;
        int ret = output_asm ? platform_assemble_link(output_asm, exe_name)
                             : platform_build_from_asm(asm_code, asm_len, PLAT_BUILD_EXE, exe_name);

        if (ret != 0) {
            fprintf(stderr, "error: compilation failed (exit code %d)\n", ret);
            path_failure_hint(exe_name);
            return 1;
        }

        if (g_verbose)
            printf("Compilation successful! Output: %s\n", exe_name);
    }

    ast_free(ast);
    free(source);
    free(asm_code);

    return 0;
}
