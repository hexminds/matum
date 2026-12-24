#ifndef LINUX_ASM_H
#define LINUX_ASM_H
int linux_assemble_link(const char *asm_file, const char *exe_name);
int linux_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name);
int linux_assemble_freestanding(const char *asm_file, const char *out_file);
int linux_assemble_tatum(char *const argv[]);

#endif
