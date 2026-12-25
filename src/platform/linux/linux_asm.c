#include "linux_asm.h"
#include "../../utils.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int run_cmd(const char *cmd) {
    if (g_verbose)
        printf("Exec: %s\n", cmd);
    fflush(stdout);
    return system(cmd);
}

int linux_assemble_tatum(char *const argv[]) {
    if (g_verbose) {
        printf("Exec:");
        for (int i = 0; argv[i]; i++)
            printf(" %s", argv[i]);
        printf("\n");
        fflush(stdout);
    }

    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "error: failed to start Tatum assembler: %s\n", strerror(errno));
        return 1;
    }
    if (pid == 0) {
        execvp(argv[0], argv);
        if (errno == ENOENT)
            fprintf(stderr, "error: Tatum assembler 'tatum' not found on PATH\n");
        else
            fprintf(stderr, "error: failed to execute Tatum assembler: %s\n", strerror(errno));
        _exit(127);
    }

    int status;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0) {
        fprintf(stderr, "error: failed waiting for Tatum assembler: %s\n", strerror(errno));
        return 1;
    }
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return 1;
}

int linux_assemble_link(const char *asm_file, const char *exe_name) {
    const char *files[1] = { asm_file };
    return linux_assemble_link_many(files, 1, exe_name);
}

int linux_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name) {
    if (!asm_files || asm_count <= 0) return 1;
    char link_cmd[4096];
    int n = snprintf(link_cmd, sizeof(link_cmd), "tatum-link -e _start -o %s", exe_name);
    if (n < 0 || (size_t)n >= sizeof(link_cmd)) {
        fprintf(stderr, "error: linker command line is too long\n");
        return 1;
    }
    size_t pos = (size_t)n;
    char tmp_obj[64][512];
    int count = asm_count < 64 ? asm_count : 64;
    int rc = 0;

    for (int i = 0; i < count; i++) {
        snprintf(tmp_obj[i], sizeof(tmp_obj[i]), "/tmp/matum_%d_%d.o", (int)getpid(), i);
        char *asm_argv[] = {
            "tatum", "--syntax=tatum", "-f", "elf64",
            "-o", tmp_obj[i], (char *)asm_files[i], NULL,
        };
        rc = linux_assemble_tatum(asm_argv);
        if (rc != 0) break;
        n = snprintf(link_cmd + pos, sizeof(link_cmd) - pos, " %s", tmp_obj[i]);
        if (n < 0 || (size_t)n >= sizeof(link_cmd) - pos) {
            fprintf(stderr, "error: linker command line is too long\n");
            rc = 1;
            break;
        }
        pos += (size_t)n;
    }

    if (rc == 0) {
        rc = run_cmd(link_cmd);
    }

    for (int i = 0; i < count; i++) {
        unlink(tmp_obj[i]);
    }
    return rc;
}

int linux_assemble_freestanding(const char *asm_file, const char *out_file) {
    char *argv[] = {
        "tatum", "--syntax=tatum", "-f", "elf64",
        "-o", (char *)out_file, (char *)asm_file, NULL,
    };
    return linux_assemble_tatum(argv);
}
