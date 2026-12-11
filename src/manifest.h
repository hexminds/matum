#ifndef MANIFEST_H
#define MANIFEST_H

/* ADR-0018 / TC-0029: 受限 TOML 清单 `matum.toml` 的只读模型。
 * 只解析 [package] 最小字段集，不做依赖获取/版本求解（ADR-0018 D4）。 */

typedef struct {
    char *alias;
    char *spec;
} ManifestDep;

typedef struct {
    char *name;
    char *id;
    char *version;
    ManifestDep *deps;
    int dep_count;
    int dep_cap; /* 内部容量，不对外承诺 */
} Manifest;

void manifest_init(Manifest *m);
void manifest_free(Manifest *m);

/* 解析失败时经 diag_error 输出 `file:line: error: ...`，返回 0；成功返回 1。 */
int manifest_parse(const char *path, Manifest *m);

/* 规范化确认输出（TC-0029 测试契约）：
 *   name=<v>\nid=<v>\nversion=<v>\ndeps=<n>\n */
void manifest_print(const Manifest *m);

#endif /* MANIFEST_H */
