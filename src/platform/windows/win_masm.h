#ifndef WIN_MASM_H
#define WIN_MASM_H

int masm_assemble_link(const char *asm_file, const char *exe_name);
int masm_assemble_link_many(const char **asm_files, int asm_count, const char *exe_name);
int masm_assemble_freestanding(const char *asm_file, const char *out_file);

int masm_assemble_win64_tatum(const char *asm_file, const char *out_file);

int masm_link_static_kex(const char *obj_file, const char *out_file);

#endif /* WIN_MASM_H */
