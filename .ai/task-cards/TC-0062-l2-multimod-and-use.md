---
card_id: TC-0062
title: Implement L2 multimod DAG checks, visibility, .mtmi emit, and use namespace resolution (B1)
level: L2
status: Done
owner: funnyddq
created: 2026-12-15
related_fr: [FR-25, FR-26]
related_adr: [ADR-0016, ADR-0017]
related_task: [T-17]
---

# TC-0062 L2 多模块 DAG 校验、可见性、`.mtmi` 生成与 `use` 命名空间（B1）

## Goal
在 `compiler/src/` 补齐多模块构建与命名空间能力，使 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category multimod -NoReport` 全绿（8/8）：
1. `--manifest <matum.toml>` 模块级校验：
   - 检测模块依赖环（`cycle`）
   - 检测重复源文件（`dup_source`）
   - 检测缺失依赖模块（`missing_dep`）
2. 三层可见性（`private` / `package` / `public`）跨模块访问校验（`private_cross_module`）。
3. 支持 `--emit-mtmi`（或 `--manifest` 产出 `.mtmi` 接口文件，对齐 `mtmi_emit`）。
4. 支持 `use pkg::mod as alias;` / `use pkg::sym;` 符号解析（对齐 `namespace_use`）。

## Change Level & Justification
- **Level**: `L2` — 修改 `compiler/src/` 多模块源码与 `documents/plan/status.md`。

## Allowed Files (Whitelist)
- `.ai/task-cards/TC-0062-l2-multimod-and-use.md`
- `compiler/src/`
- `documents/plan/status.md`

## Acceptance Checklist
- [x] `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致。
- [x] `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category multimod -NoReport` 8/8 通过。
- [x] `.\verify.ps1` 全绿（`VERIFY OK`）。
