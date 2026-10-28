#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define getcwd _getcwd
#else
#include <unistd.h>
#endif
#include "lexer.h"
#include "parser.h"
#include "module.h"
#include "codegen.h"
#include "utils.h"
#include "platform/platform.h"

static void print_usage(const char *prog) {
    printf("matum compiler v0.0.1\n");
    printf("Usage: %s [options] <input." MATUM_SRC_EXT ">\n", prog);
    printf("Options:\n");
    printf("  -o <file>   Output executable name (default: program.mtm -> %s)\n", platform_default_exe_name("program.mtm"));
    printf("  -S          Output assembly only, do not compile\n");
    printf("  -c <file>   Output assembly file name (default: derived from input)\n");
    printf("  --tokens    Print tokens (debug)\n");
    printf("  --ast       Print AST (debug)\n");
    printf("  --verbose   Verbose output\n");
    printf("  --help      Show this help\n");
}

static int readable_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

/* Build the path of a prelude file living next to `base` (a path inside
 * src/lib). Returns 0 when the path does not fit. */
static int sibling_lib_path(char *out, size_t out_size, const char *base,
                            const char *name) {
    snprintf(out, out_size, "%s", base);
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

/* Read and concatenate the prelude: stdio.mtm (common) + bytebuffer.mtm +
 * memory.mtm + buffer.mtm + fileio_intrinsics.mtm + platform stdio.
 * fileio_intrinsics declares the __file_* intrinsics so that programs which
 * do raw file I/O without importing src/lib/fileio.mtm (notably the
 * self-hosted compiler matumc.mtm) can call them directly. */
static char *read_stdio_pair(const char *common_path, const char *platform_path) {
    char buffer_path[1024];
    char memory_path[1024];
    char owned_buffer_path[1024];
    char fileio_path[1024];
    if (!sibling_lib_path(buffer_path, sizeof(buffer_path), common_path,
                          "bytebuffer.mtm") ||
        !sibling_lib_path(memory_path, sizeof(memory_path), common_path,
                          "memory.mtm") ||
        !sibling_lib_path(owned_buffer_path, sizeof(owned_buffer_path),
                          common_path, "buffer.mtm") ||
        !sibling_lib_path(fileio_path, sizeof(fileio_path), common_path,
                          "fileio_intrinsics.mtm"))
        return NULL;

    if (!readable_file(common_path) || !readable_file(platform_path) ||
        !readable_file(buffer_path) || !readable_file(memory_path) ||
        !readable_file(owned_buffer_path) || !readable_file(fileio_path))
        return NULL;

    char *common = read_file(common_path);
    char *buffer = read_file(buffer_path);
    char *memory = read_file(memory_path);
    char *owned_buffer = read_file(owned_buffer_path);
    char *fileio = read_file(fileio_path);
    char *platform = read_file(platform_path);
    if (!common || !buffer || !memory || !owned_buffer || !fileio ||
        !platform) {
        free(common);
        free(buffer);
        free(memory);
        free(owned_buffer);
        free(fileio);
        free(platform);
        return NULL;
    }

    size_t len = strlen(common) + strlen(buffer) + strlen(memory) +
                 strlen(owned_buffer) + strlen(fileio) + strlen(platform) + 6;
    char *out = (char *)malloc(len);
    if (!out) {
        free(common);
        free(buffer);
        free(memory);
        free(owned_buffer);
        free(fileio);
        free(platform);
        return NULL;
    }
    snprintf(out, len, "%s\n%s\n%s\n%s\n%s\n%s", common, buffer, memory,
             owned_buffer, fileio, platform);
    free(common);
    free(buffer);
    free(memory);
    free(owned_buffer);
    free(fileio);
    free(platform);
    return out;
}

static char *read_runtime_source(const char *argv0, char *runtime_path,
                                 size_t runtime_path_size) {
    char path[1024];
    char platform[1024];
    char exe_dir[1024];
    const char *stdio_plat = platform_stdio_file();
    const char *env = getenv("MATUM_RUNTIME");
    char current_dir[1024];

    if (getcwd(current_dir, sizeof(current_dir))) {
        if (g_verbose)
            fprintf(stderr, "Current working directory: %s\n", current_dir);
    } else {
        if (g_verbose)
            fprintf(stderr, "Current working directory: unavailable\n");
    }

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
        snprintf(platform, sizeof(platform), "%s/%s", dir, stdio_plat);
        char *source = read_stdio_pair(env, platform);
        if (source) {
            snprintf(runtime_path, runtime_path_size, "%s", env);
            return source;
        }
    }

    const char *candidates[] = {
        "src/lib/stdio.mtm",
        "../src/lib/stdio.mtm",
        "../../src/lib/stdio.mtm"
    };
    for (int i = 0; i < 3; i++) {
        if (!readable_file(candidates[i]))
            continue;
        snprintf(path, sizeof(path), "%s", candidates[i]);
        char *slash = strrchr(path, '/');
        if (slash) {
            *slash = '\0';
            snprintf(platform, sizeof(platform), "%s/%s", path, stdio_plat);
        } else {
            snprintf(platform, sizeof(platform), "%s", stdio_plat);
        }
        char *source = read_stdio_pair(candidates[i], platform);
        if (source) {
            snprintf(runtime_path, runtime_path_size, "%s", candidates[i]);
            return source;
        }
    }

    if (argv0 && *argv0) {
        snprintf(exe_dir, sizeof(exe_dir), "%s", argv0);
        char *slash = strrchr(exe_dir, '\\');
        char *slash2 = strrchr(exe_dir, '/');
        if (slash2 && (!slash || slash2 > slash))
            slash = slash2;
        if (slash) {
            *slash = '\0';

            snprintf(path, sizeof(path), "%s/src/lib/stdio.mtm", exe_dir);
            snprintf(platform, sizeof(platform), "%s/src/lib/%s", exe_dir, stdio_plat);
            char *source = read_stdio_pair(path, platform);
            if (source) {
                snprintf(runtime_path, runtime_path_size, "%s", path);
                return source;
            }

            snprintf(path, sizeof(path), "%s/../src/lib/stdio.mtm", exe_dir);
            snprintf(platform, sizeof(platform), "%s/../src/lib/%s", exe_dir, stdio_plat);
            source = read_stdio_pair(path, platform);
            if (source) {
                snprintf(runtime_path, runtime_path_size, "%s", path);
                return source;
            }
        }
    }

    return NULL;
}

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
    int asm_only = 0;
    int dump_tokens = 0;
    int dump_ast = 0;
    char runtime_path[1024];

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
        } else if (strcmp(argv[i], "--verbose") == 0) {
            g_verbose = 1;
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

    char *source = read_file(input_file);
    if (!source) {
        return 1;
    }

    char *runtime_source = read_runtime_source(argv[0], runtime_path,
                                               sizeof(runtime_path));
    if (!runtime_source) {
        fprintf(stderr,
                "error: cannot find standard library src/lib/stdio.mtm; "
                "set MATUM_RUNTIME or run from the matum source tree\n");
        free(source);
        return 1;
    }

    int runtime_had_error = 0;
    ASTNode *runtime_ast = parse_source_to_ast(runtime_source, &runtime_had_error);
    free(runtime_source);
    if (runtime_had_error) {
        fprintf(stderr, "compilation aborted due to errors in src/lib/stdio.mtm\n");
        ast_free(runtime_ast);
        free(source);
        return 1;
    }
    int runtime_module_error = 0;
    runtime_ast = module_load_program(runtime_path, runtime_ast,
                                      &runtime_module_error);
    if (runtime_module_error || !runtime_ast) {
        fprintf(stderr, "compilation aborted due to runtime module errors.\n");
        ast_free(runtime_ast);
        free(source);
        return 1;
    }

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

    Parser *parser = parser_new(tokens, token_count);
    ASTNode *ast = parser_parse_program(parser);

    if (parser->had_error) {
        fprintf(stderr, "compilation aborted due to parse errors.\n");
        ast_free(ast);
        ast_free(runtime_ast);
        parser_free(parser);
        for (int i = 0; i < token_count; i++) token_free(tokens[i]);
        free(tokens);
        lexer_free(lex);
        free(source);
        return 1;
    }

    int module_had_error = 0;
    ast = module_load_program(input_file, ast, &module_had_error);
    if (module_had_error || !ast) {
        fprintf(stderr, "compilation aborted due to module errors.\n");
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

    ASTNode *merged = ast_new_program();
    merged->module_name = ast->module_name;
    ast->module_name = NULL;
    for (int i = 0; i < runtime_ast->stmt_count; i++)
        ast_add_stmt(merged, runtime_ast->stmts[i]);
    for (int i = 0; i < ast->stmt_count; i++)
        ast_add_stmt(merged, ast->stmts[i]);

    free(runtime_ast->stmts);
    free(runtime_ast);
    free(ast->stmts);
    free(ast);
    ast = merged;

    char *asm_code = codegen_generate(ast, platform_codegen_target());
    if (codegen_had_error()) {
        free(asm_code);
        ast_free(ast);
        parser_free(parser);
        for (int i = 0; i < token_count; i++) token_free(tokens[i]);
        free(tokens);
        lexer_free(lex);
        free(source);
        return 1;
    }
    const char *asm_ext = platform_asm_ext();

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

    if (g_verbose)
        printf("Generated assembly: %s\n", output_asm);

    if (asm_only) {
        if (g_verbose)
            printf("Assembly generation complete. -S was specified, skipping assemble.\n");
    } else {
        const char *exe_name = output_exe ? output_exe : platform_default_exe_name(input_file);
        int ret = platform_assemble_link(output_asm, exe_name);

        if (ret != 0) {
            fprintf(stderr, "error: compilation failed (exit code %d)\n", ret);
            return 1;
        }

        if (g_verbose)
            printf("Compilation successful! Output: %s\n", exe_name);
    }

    ast_free(ast);
    parser_free(parser);
    for (int i = 0; i < token_count; i++) token_free(tokens[i]);
    free(tokens);
    lexer_free(lex);
    free(source);
    free(asm_code);

    return 0;
}
