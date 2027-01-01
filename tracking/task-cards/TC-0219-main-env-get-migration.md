---
card_id: TC-0219
title: 迁移 main.mtm 环境变量读取至 sys::env_get 并关闭 BUG-109
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

继 `TC-0216`（补齐 manifest `"sys"` 别名）与 `TC-0217`/`TC-0218`（`StructReg.m_*` 动态扩容）之后，`BUG-109` 涉及的跨模块 `match Result(i64, sys::SysError)` 在 `compiler/src/main.mtm` 中已实测通过 L2 12 模块固定点。本卡补齐 `TC-0215` 偏离项 1：

- 新增 `env_read_lit(name, out, cap): i32` 包装 `sys::env_get`（按 `cap - 1` 调用并保证结果与失败路径均 NUL 结尾）；
- 迁移 `compiler/src/main.mtm` 全部 4 处 `GetEnvironmentVariableA` 调用（`tmp_getenv_lit`、`LIB`、`MATUM_LIB_PATH`、`MATUM_REGISTRY`）；
- 删除死 `extern function GetEnvironmentVariableA`；
- 将 `.ai/bug-log.md` 中 `BUG-109` 置 `Fixed`。

## 依据（原文引用）

- `TC-0215` 偏离项 1：`main.mtm` 环境变量迁移因 `BUG-109` 暂留 `GetEnvironmentVariableA`。
- `src/lib/sys.mtm:175`：`env_get` 最多写 `cap` 字节且不写 NUL，调用方须预留 1 字节并补 NUL。
- 实测探针（`bootstrap.py --mode l2 --no-build`）：`env_read_lit` 在 `compiler/src/main.mtm` 中一次通过 L2 12 模块固定点（`90DE0A762D51A27909D109FD371AE3D60CFB7AD42AFA1FC1136A6EAB05F9A683`）。

## 变更级别与理由

L2：修改自举驱动 `compiler/src/main.mtm`（影响 L2 固定点产物），无公开 API/IR/CLI 变更。

## 允许改动的文件（白名单）

- `compiler/src/main.mtm`
- `.ai/bug-log.md`（`BUG-109` → `Fixed`）
- `.ai/task-cards/TC-0219-main-env-get-migration.md`
- `.ai/sessions/SESSION-20261229-08.md`

## 明确禁止

- 不修改 `src/lib/sys.mtm`、`compiler/src/codegen_x64.mtm`、测试断言。
- 不在本卡迁移 `SetEnvironmentVariableA` 或目录/属性 API（留给后续 S2 卡）。

## 设计方案（五要素）

1. **改动点与文件**：仅改 `compiler/src/main.mtm`：`env_read_lit` 保证 NUL 终止并返回长度/`-1`；替换 `tmp_getenv_lit`、`LIB`、`MATUM_LIB_PATH`、`MATUM_REGISTRY` 4 处直调；删除 `extern GetEnvironmentVariableA`。
2. **技术取向**：直接复用 `std.sys::env_get` 公共面与 `match r { Ok(v) => ..., Err(e) => -1 }`。
3. **兼容性与影响面**：`env_get` 不写 NUL，故统一传 `cap - 1` 并在返回前写 `out[n] = 0`；失败或超长时写 `out[0] = 0` 并返回 `-1`，与原 `GetEnvironmentVariableA` 调用点判断语义等价。
4. **被否决方案及理由**：否决直接传 `cap` 给 `sys::env_get`：调用点如 `tmp_getenv_lit` 与 `LIB`/`MATUM_REGISTRY` 依赖 NUL 结尾。
5. **验证方式与期望值来源**：`python tools/verify.py --bootstrap` 全绿（覆盖 `libpath`、`registry`、`l2_tmp_isolation`、`compiler_pkg` 等依赖上述环境变量的全部双端套件）。

## 验收

- [x] `compiler/src/main.mtm` 中 `GetEnvironmentVariableA` 代码零命中。
- [x] `python tools/verify.py --bootstrap` 全绿（C11 **887/887**、Wall 119.3s；L2 12 模块固定点 `DC6D41F9301747BEF1E7BC0DBC90ED552030F5E494050968E40D4B68CA78F6A9`；L2 **693/693**、Wall 171.6s → `VERIFY OK`）。
- [x] `.ai/bug-log.md` 中 `BUG-109` 置 `Fixed`。
- [x] `.ai/sessions/SESSION-20261229-08.md` 记录完成情况。
