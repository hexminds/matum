#ifndef WIN_MASM_H
#define WIN_MASM_H

/*
 * Windows 平台：用 Visual Studio 的 ml64.exe + link.exe
 * 把 codegen 生成的 MASM 汇编汇编并链接成 exe。
 * 成功返回 0，失败返回非 0。
 */
int masm_assemble_link(const char *asm_file, const char *exe_name);

#endif /* WIN_MASM_H */
