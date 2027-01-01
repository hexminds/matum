/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MANIFEST_H
#define MANIFEST_H

/* ADR-0018 / TC-0029: 受限 TOML 清单 `matum.toml` 的只读模型。
 * 只解析 [package] 最小字段集，不做依赖获取/版本求解（ADR-0018 D4）。 */

typedef struct {
    char *alias;
    char *spec;
    int line; /* 该条依赖在 matum.toml 中的行号，供 spec 语法诊断定位（TC-0031） */
} ManifestDep;

typedef struct {
    char *name;
    char *layer; /* 可选：core | alloc | std（freestanding 分层门禁，ADR-0030） */
    char **sources;
    int source_count;
    int source_cap;
    char **deps;
    int dep_count;
    int dep_cap;
    int line;
    int name_line;
    int layer_line;
    int sources_line;
    int deps_line;
} ManifestModule;

typedef struct {
    char *name;
    char *id;
    char *version;
    ManifestDep *deps;
    int dep_count;
    int dep_cap; /* 内部容量，不对外承诺 */
    ManifestModule *modules;
    int module_count;
    int module_cap;
    int id_line;
    int version_line;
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

/* 依赖 spec 语法校验（TC-0031，ADR-0019 D1）：逐条解析 `dependencies` 的值，
 * 通过则按 depspec_print 契约打印，任一失败返回 0。属**独立第二阶段**——
 * manifest_parse 仍把 spec 当原样字符串（ADR-0018 D1 / ADR-0019 D4）。 */
int manifest_check_dep_specs(const Manifest *m, const char *path);

/* 校验 [[module]] 列表的必填字段、重复源文件、未知依赖与 DAG 无环性。 */
int manifest_validate_modules(const Manifest *m, const char *path);

#endif /* MANIFEST_H */
