#include "rom8086.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../utils.h"

#if defined(_WIN32)
#include <io.h>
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
static void quote_path(const char *in, char *out, size_t cap) {
    snprintf(out, cap, "\"%s\"", in);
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
     *
     * Windows 上有个已知坑：`system()` 走 `cmd /c <cmd>`，
     * 当整条命令以引号开头又恰好以引号结尾时，cmd 会吃掉首尾两个引号，
     * 结果把 `"C:\...\nasm.exe" -f bin ...` 变成一个不存在的整体。
     * 因此 Windows 侧把整条命令再包一层引号（`""exe" args""`）。 */
    char inner[3072];
    snprintf(inner, sizeof(inner), "%s -f bin -o %s %s", q_tool, q_bin, q_asm);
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
        diag_error(NULL, 0, 0,
                   "nasm failed for target 8086-rom (exit %d); command was: %s",
                   rc, cmd);
        return -1;
    }
    if (!file_exists(bin_file)) {
        diag_error(NULL, 0, 0,
                   "nasm reported success but produced no ROM image at '%s'",
                   bin_file);
        return -1;
    }
    return 0;
}
