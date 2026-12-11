#ifndef LOCKFILE_H
#define LOCKFILE_H

/* ADR-0019 / TC-0030: `matum.lock` v1 只读模型。
 * 只解析与校验格式：不获取依赖、不做版本求解、不计算/比对校验和、不写锁文件。 */

typedef struct {
    char *name;     /* Package 正式 ID：owner.name */
    char *version;  /* 精确 SemVer */
    char *source;   /* local:<rel-path> | registry:<package-id> | git:<https-url>#<40 hex> */
    char *checksum; /* sha256:<64 位小写 hex> */
    int line;       /* 该 [[package]] 块起始行，供一致性校验定位（TC-0033） */
} LockPackage;

typedef struct {
    int format_version;
    LockPackage *packages;
    int count;
    int cap; /* 内部容量，不对外承诺 */
} LockFile;

void lockfile_init(LockFile *lf);
void lockfile_free(LockFile *lf);

/* 解析失败经 diag_error 输出 `file:line: error: ...`，返回 0；成功返回 1。 */
int lockfile_parse(const char *path, LockFile *lf);

/* 规范化确认输出（TC-0030 测试契约）：
 *   version=1
 *   package=<name> <version> <source> <checksum>   （每个包一行，保持锁文件顺序）
 */
void lockfile_print(const LockFile *lf);

#endif /* LOCKFILE_H */
