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

/* 校验器导出（TC-0030 起由 lock 解析器复用，规则与 ADR-0018 D1 / ADR-0019 D2 同源）：
 * 标识符、`owner.name` 两段 ID、精确 SemVer（可带 -prerelease）。返回 1 合法 / 0 非法。 */
int manifest_valid_ident(const char *s);
int manifest_valid_package_id(const char *s);
int manifest_valid_semver(const char *s);

#endif /* MANIFEST_H */
