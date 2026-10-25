#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lexer.h"
#include "parser.h"
#include "codegen.h"
#include "utils.h"
#include "win_masm.h"

#ifndef _WIN32
#define DEFAULT_CC "cc"
#endif

static void print_usage(const char *prog) {
    printf("matum compiler v0.2\n");
    printf("Usage: %s [options] <input." MATUM_SRC_EXT ">\n", prog);
    printf("Options:\n");
    printf("  -o <file>   Output executable name (default: matum_out.exe or a.out)\n");
    printf("  -S          Output assembly only, do not compile\n");
    printf("  -c <file>   Output assembly file name (default: derived from input)\n");
    printf("  --tokens    Print tokens (debug)\n");
    printf("  --ast       Print AST (debug)\n");
    printf("  --help      Show this help\n");
}

static int readable_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

#ifdef _WIN32
#define STDIO_PLATFORM_FILE "stdio_win.mtm"
#else
#define STDIO_PLATFORM_FILE "stdio_linux.mtm"
#endif

/* 读取公共 stdio 库 + 当前平台的后端，拼成一段源码 */
static char *read_stdio_pair(const char *common_path, const char *platform_path) {
    if (!readable_file(common_path) || !readable_file(platform_path))
        return NULL;

    char *common = read_file(common_path);
    char *platform = read_file(platform_path);
    if (!common || !platform) {
        free(common);
        free(platform);
        return NULL;
    }

    size_t len = strlen(common) + strlen(platform) + 2;
    char *out = (char *)malloc(len);
    if (!out) {
        free(common);
        free(platform);
        return NULL;
    }
    snprintf(out, len, "%s\n%s", common, platform);
    free(common);
    free(platform);
    return out;
}

/* 查找标准库：
 *   lib/stdio.mtm         统一 API
 *   lib/stdio_win.mtm     Windows 后端
 *   lib/stdio_linux.mtm   Linux 后端
 * 搜索顺序：MATUM_RUNTIME -> 当前目录 -> 上级目录 -> 可执行文件目录。
 */
static char *read_runtime_source(const char *argv0) {
    char path[1024];
    char platform[1024];
    char exe_dir[1024];
    const char *env = getenv("MATUM_RUNTIME");

    if (env && *env) {
        char dir[1024];
        snprintf(dir, sizeof(dir), "%s", env);
        char *slash = strrchr(dir, '\\');
        char *slash2 = strrchr(dir, '/');
        if (slash2 && (!slash || slash2 > slash))
            slash = slash2;
        if (slash) {
            *slash = '\0';
        } else {
            snprintf(dir, sizeof(dir), ".");
        }
        snprintf(platform, sizeof(platform), "%s/%s", dir, STDIO_PLATFORM_FILE);
        char *source = read_stdio_pair(env, platform);
        if (source)
            return source;
    }

    const char *candidates[] = {
        "lib/stdio.mtm",
        "../lib/stdio.mtm",
        "../../lib/stdio.mtm"
    };
    for (int i = 0; i < 3; i++) {
        if (!readable_file(candidates[i]))
            continue;
        /* 平台文件与公共库在同一目录 */
        snprintf(path, sizeof(path), "%s", candidates[i]);
        char *slash = strrchr(path, '/');
        if (slash) {
            *slash = '\0';
            snprintf(platform, sizeof(platform), "%s/%s", path, STDIO_PLATFORM_FILE);
        } else {
            snprintf(platform, sizeof(platform), "%s", STDIO_PLATFORM_FILE);
        }
        char *source = read_stdio_pair(candidates[i], platform);
        if (source)
            return source;
    }

    /* 基于 argv[0] 定位可执行文件目录 */
    if (argv0 && *argv0) {
        snprintf(exe_dir, sizeof(exe_dir), "%s", argv0);
        char *slash = strrchr(exe_dir, '\\');
        char *slash2 = strrchr(exe_dir, '/');
        if (slash2 && (!slash || slash2 > slash))
            slash = slash2;
        if (slash) {
            *slash = '\0';

            snprintf(path, sizeof(path), "%s/lib/stdio.mtm", exe_dir);
            snprintf(platform, sizeof(platform), "%s/lib/%s", exe_dir, STDIO_PLATFORM_FILE);
            char *source = read_stdio_pair(path, platform);
            if (source)
                return source;

            snprintf(path, sizeof(path), "%s/../lib/stdio.mtm", exe_dir);
            snprintf(platform, sizeof(platform), "%s/../lib/%s", exe_dir, STDIO_PLATFORM_FILE);
            source = read_stdio_pair(path, platform);
            if (source)
                return source;
        }
    }

    return NULL;
}

/* 解析一段源码；tokens/lexer 在返回前释放，AST 由调用者接管 */
static ASTNode *parse_source_to_ast(const char *source, int *had_error) {
    Lexer *lex = lexer_new(source);
    int token_count = 0;
    Token **tokens = lexer_tokenize(lex, &token_count);
    Parser *parser = parser_new(tokens, token_count);
    ASTNode *ast = parser_parse_program(parser);

    *had_error = parser->had_error;

    parser_free(parser);
    for (int i = 0; i < token_count; i++) token_free(tokens[i]);
    free(tokens);
    lexer_free(lex);

    return ast;
}

int main(int argc, char **argv) {
    char *input_file = NULL;
    char *output_exe = NULL;
    char *output_asm = NULL;
    int asm_only = 0;   /* -S: only generate assembly, don't assemble */
    int dump_tokens = 0;
    int dump_ast = 0;

    /* 解析命令行参数 */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            output_exe = argv[++i];
        } else if (strcmp(argv[i], "-c") == 0 && i + 1 < argc) {
            output_asm = argv[++i];
        } else if (strcmp(argv[i], "-S") == 0) {
            asm_only = 1;
        } else if (strcmp(argv[i], "--tokens") == 0) {
            dump_tokens = 1;
        } else if (strcmp(argv[i], "--ast") == 0) {
            dump_ast = 1;
        } else if (argv[i][0] != '-') {
            input_file = argv[i];
        } else {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            return 1;
        }
    }

    if (!input_file) {
        fprintf(stderr, "error: no input file\n");
        print_usage(argv[0]);
        return 1;
    }

    /* 1. 读取源文件和标准库 */
    char *source = read_file(input_file);
    if (!source) {
        return 1;
    }

    char *runtime_source = read_runtime_source(argv[0]);
    if (!runtime_source) {
        fprintf(stderr,
                "error: cannot find standard library lib/stdio.mtm; "
                "set MATUM_RUNTIME or run from the matum source tree\n");
        free(source);
        return 1;
    }

    int runtime_had_error = 0;
    ASTNode *runtime_ast = parse_source_to_ast(runtime_source, &runtime_had_error);
    free(runtime_source);
    if (runtime_had_error) {
        fprintf(stderr, "compilation aborted due to errors in lib/stdio.mtm\n");
        ast_free(runtime_ast);
        free(source);
        return 1;
    }

    /* 2. 词法分析 */
    Lexer *lex = lexer_new(source);
    int token_count;
    Token **tokens = lexer_tokenize(lex, &token_count);

    if (dump_tokens) {
        printf("=== Tokens (%d) ===\n", token_count);
        for (int i = 0; i < token_count; i++) {
            printf("  line %d:%d  %-12s  '%s'\n",
                   tokens[i]->line, tokens[i]->col,
                   tok_type_name(tokens[i]->type), tokens[i]->literal);
        }
    }

    /* 3. 语法分析 */
    Parser *parser = parser_new(tokens, token_count);
    ASTNode *ast = parser_parse_program(parser);

    if (parser->had_error) {
        fprintf(stderr, "compilation aborted due to parse errors.\n");
        /* 清理并退出 */
        ast_free(ast);
        ast_free(runtime_ast);
        parser_free(parser);
        for (int i = 0; i < token_count; i++) token_free(tokens[i]);
        free(tokens);
        lexer_free(lex);
        free(source);
        return 1;
    }

    if (dump_ast) {
        printf("=== AST ===\n");
        ast_print(ast, 0);
    }

    /* 把标准库函数和用户程序合并成一个 program */
    ASTNode *merged = ast_new_program();
    for (int i = 0; i < runtime_ast->stmt_count; i++)
        ast_add_stmt(merged, runtime_ast->stmts[i]);
    for (int i = 0; i < ast->stmt_count; i++)
        ast_add_stmt(merged, ast->stmts[i]);

    free(runtime_ast->stmts);
    free(runtime_ast);
    free(ast->stmts);
    free(ast);
    ast = merged;

    /* 4. 代码生成 (x86-64 assembly) */
#ifdef _WIN32
    char *asm_code = codegen_generate(ast, CODEGEN_MASM);
    const char *asm_ext = ".asm";
#else
    char *asm_code = codegen_generate(ast, CODEGEN_GAS);
    const char *asm_ext = ".s";
#endif

    /* 确定输出汇编文件名 */
    char default_asm_file[512];
    if (!output_asm) {
        snprintf(default_asm_file, sizeof(default_asm_file), "%s", input_file);
        char *dot = strrchr(default_asm_file, '.');
        if (dot && strcmp(dot + 1, MATUM_SRC_EXT) == 0) {
            snprintf(dot, sizeof(default_asm_file) - (dot - default_asm_file), "%s", asm_ext);
        } else {
            strcat(default_asm_file, asm_ext);
        }
        output_asm = default_asm_file;
    }

    if (!write_file(output_asm, asm_code)) {
        fprintf(stderr, "error: failed to write assembly file '%s'\n", output_asm);
        return 1;
    }

    printf("Generated assembly: %s\n", output_asm);

    if (asm_only) {
        printf("Assembly generation complete. Use -S was specified, skipping assemble.\n");
    } else {
        /* 5. 汇编 + 链接 */
        const char *exe_name = output_exe ? output_exe :
#ifdef _WIN32
            "matum_out.exe";
#else
            "a.out";
#endif
        int ret;

#ifdef _WIN32
        printf("Assembling+Linking: ml64 + link -> %s\n", exe_name);
        fflush(stdout);
        ret = masm_assemble_link(output_asm, exe_name);
#else
        char cmd[1024];
        snprintf(cmd, sizeof(cmd), "%s -o %s %s", DEFAULT_CC, exe_name, output_asm);
        printf("Assembling+Linking: %s\n", cmd);
        fflush(stdout);
        ret = system(cmd);
#endif

        if (ret != 0) {
            fprintf(stderr, "error: compilation failed (exit code %d)\n", ret);
            return 1;
        }

        printf("Compilation successful! Output: %s\n", exe_name);
    }

    /* 清理 */
    ast_free(ast);
    parser_free(parser);
    for (int i = 0; i < token_count; i++) token_free(tokens[i]);
    free(tokens);
    lexer_free(lex);
    free(source);
    free(asm_code);

    return 0;
}
