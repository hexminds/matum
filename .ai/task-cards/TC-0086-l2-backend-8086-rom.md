---
card_id: TC-0086
title: L2 自举编译器移植 --target=8086-rom 后端与 NASM ROM 封装
level: L2
status: Done
owner: funnyddq
created: 2026-12-16
related_fr: [T-15, T-17]
related_adr: [ADR-0014, ADR-0015]
related_task: [T-15, T-17]
---

# TC-0086 L2 自举编译器移植 --target=8086-rom 后端与 NASM ROM 封装

## 目标
在 `compiler/` 中新增 `backend_8086` 模块并接入 `driver`，实现 `--target=8086-rom` 的 AST 能力门禁、16 位实模式 NASM 汇编发射（含 `#[naked]`/`#[interrupt]`、`asm {}` 段超越/远立即数、全局数组与 RAM 镜像拷贝、`0xE000` 数据段预算守卫）以及外部 `nasm -f bin` + 64KB 校验和定稿，使 `l2_stage3.exe` 通过 `tests/rom8086` 全部 15/15 用例，达成全量 30 个套件 100% 自举对齐。

## 依据（原文引用）
- `ADR-0014`：16 位 8086 实模式 ROM 目标，外部 NASM `-f bin` 产 64KB flat 镜像，整数 `i8`–`u32` 按 16 位处理，拒绝浮点/`i64`/`String`/`struct`/堆/局部数组/局部取址。
- `ADR-0015`：`CS = 0xF000`（ROM）、`DS = SS = 0x1000`（RAM），启动桩将 `mtm_data_start..mtm_data_end` 复制到 RAM 同偏移，数据预算上限 `0xE000`。
- `T-15` / `T-17`：补齐 L2 最后一个未移植的目标后端。

## 变更级别与理由
L2：新增 `compiler/src/backend_8086.mtm` 模块并修改 `compiler/matum.toml`、`compiler/src/main.mtm`、`tests/compiler_pkg/test.ps1`。

## 加载的上下文
- [x] `AGENTS.md`
- [x] `src/backend/backend_8086.h` / `src/backend/backend_8086.c`
- [x] `src/platform/rom8086/rom8086.h` / `src/platform/rom8086/rom8086.c`
- [x] `src/main.c`
- [x] `tests/rom8086/test.py`

## 允许改动的文件（白名单）
- `compiler/src/backend_8086.mtm`（新建）
- `compiler/src/main.mtm`
- `compiler/matum.toml`
- `tests/compiler_pkg/test.ps1`
- `documents/05-high-level-design.md`
- `documents/plan/roadmap.md`
- `documents/plan/status.md`

## 明确禁止
- 不得修改 `src/` 下 C 版编译器代码或 `tests/rom8086/` 测试期望。
- 不得破坏 `compiler/` 自举固定点。

## 实现要点
1. **AST 门禁**：拒绝 `f32`/`f64`/`i64`/`u64`/`String`/`struct`/`class`/`new`/`delete`/局部数组/局部 `address(ident)`/超 16 位整数字面量（`[-32768, 65535]`），带 `<file>:<line>: error: ...` 定位。
2. **16 位 NASM 发射**：实现 `_start:` RAM 拷贝桩、`mtm_f_<name>` 函数栈帧（实参 2B 压栈、caller 清栈、`#[naked]`/`#[interrupt]`）、`asm {}` NASM 透传（支持 `[es:di]` 段超越、`call seg:off`、全局符号 `mtm_g_<name>` 渲染）、全局数据镜像（`mtm_data_start`..`mtm_data_end`）及复位向量 `0xFFF0` `jmp 0F000h:_start`。
3. **数据预算守卫与平台层**：用 `nasm -f bin` 测量镜像到 `mtm_data_end` 的真实字节偏移（超 `0xE000` 报错并删除中间产物），随后生成完整 64KB 镜像并回写偏移 `0xFFFF` 的校验和字节使全镜像字节和 `mod 256 == 0`。

## 测试计划（先于实现填写）
- 红阶段基线（已实测 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category rom8086 -NoReport`）：`1/15`（14 failed）。
- 绿阶段目标：
  - `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致
  - `rom8086` **15/15**、`compiler_pkg` **20/20**、`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 全量 **317/317**

## 验收
- [ ] 红阶段：基线已记录
- [ ] 绿阶段：`rom8086` 15/15、全量 30 套件 317/317
- [ ] L2 自举固定点一致、受控文档已 `--bump`

## 实际改动 / 偏离项（完成后填写）
- 新增 `compiler/src/backend_8086.mtm`，并在 `compiler/matum.toml`、`compiler/src/main.mtm`、`tests/compiler_pkg/test.ps1` 接入 `--target=8086-rom`（12 模块）。
- 更新 `documents/05-high-level-design.md`、`documents/plan/roadmap.md`、`documents/plan/status.md` 并 `--bump` 升版。
- 实测：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致；`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 全部 30 个套件 **317 / 317 通过（0 失败）**（含 `rom8086` 15/15、`compiler_pkg` 20/20）。
