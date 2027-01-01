---
title: 补登历史提交中漏登的真实缺陷至 .ai/bug-log.md
task_id: TC-0302
status: Done
level: L0
created: 2026-12-31T10:45:00+08:00
whitelist:
  - .ai/bug-log.md
  - .ai/task-cards/TC-0302-backfill-unlogged-bugs.md
---

# TC-0302 — 补登历史提交中漏登的真实缺陷至 `.ai/bug-log.md`

## 1. 背景与目标

2026-12-31 审计全部 510 条历史提交时，发现：
- **19 条 `fix(...)` 提交未关联任何 `BUG-xxx`**（其中 `6b77536` 已于 `53624a2` 补登 `BUG-124`，其余 18 条待逐条甄别补登）：
  - SSA 降级/对齐连续批次：`5d904cb`（`TC-0259`）、`32272fe`（`TC-0258`）、`23712e7`（`TC-0257`）、`23f0118`（`TC-0256`）、`ad5a7a6`（`TC-0253`）
  - 其余：`e4793e4`（`TC-0255`）、`a82cd32`（`TC-0238`）、`09e0582`（`TC-0237`）、`0d6dadf`（`TC-0235`）、`c9c6bdb`、`7a0e8a7`、`0c8ef7e`、`2b6f913`、`90b6bbd`、`49e8daa`、`371e750`、`3893fbf`、`50cf8e2`
- **非 `fix` 提交但含修复语义且无 `BUG-xxx` 的代表项**：
  - `c7ee2f7`（`TC-0295`, `fix param clobber`）、`278d2cb`（`TC-0131`, 全局变量段修复）、`b54d586`（`TC-0061`）、`d86f628`、`91d9ab2`

本卡逐条核对 `git show --stat` / 简要 diff，将属于「已入库代码的真实缺陷」的项补登进 `.ai/bug-log.md`（标 `Fixed` 并附原提交号），跳过纯治理/文档/任务卡整理项（如 `c9c6bdb`）。

## 2. 补登与跳过明细

### 已补登（`BUG-128`～`BUG-148`，共 21 项，均标 `Fixed`）

| 提交 | 任务卡 | 补登编号 | 简要说明 |
| --- | --- | --- | --- |
| `5d904cb` | `TC-0259` | `BUG-128` | `AST_ASM` 未标 `incomplete` 且 SSA 优化/内联未跳过 `incomplete` 函数 |
| `32272fe` | `TC-0258` | `BUG-129` | SSA 未拦截 `panic`/非默认 ABI/`plain extern` 且降级未拷贝符号名指针 |
| `23712e7` | `TC-0257` | `BUG-130` | x64 负 64 位立即数零扩展、SSA 窄整数折叠未截断及 `i128`/结构体/枚举守卫缺失 |
| `23f0118` | `TC-0256` | `BUG-131` | SSA 降级 `IR_STORE_IND`/`IR_ELEM_ADDR` 映射错误与别名/全局优化未规避 |
| `ad5a7a6` | `TC-0253` | `BUG-132` | `--ssa-codegen` 缺 `incomplete` 守卫、字符串实参双发射与数组操作数降级缺陷 |
| `e4793e4` | `TC-0255` | `BUG-133` | 模块可见性仅凭布尔 `in_same_package` 判定，未按 `[package].id` 隔离 |
| `a82cd32` | `TC-0238` | `BUG-134` | L2 Darwin 后端未初始化运行时全局变量未发射进 `.bss` |
| `09e0582` | `TC-0237` | `BUG-135` | C11 Darwin 后端未恢复 zerofill `.bss` 段 |
| `0d6dadf` | `TC-0235` | `BUG-136` | `semver_range_matches` 预发布版本匹配范围过宽 |
| `7a0e8a7` | — | `BUG-137` | `tools/check_docs.py` 链接扫描未忽略行内反引号代码片段 |
| `0c8ef7e` | — | `BUG-138` | `CMakeLists.txt` 非 MSVC 严格 C11 分支未定义 `_XOPEN_SOURCE=700` |
| `2b6f913` | — | `BUG-139` | L2 `codegen_x64.mtm` 全局指针解引用误用 `glob_sizes` 按 8 字节发射宽度 |
| `90b6bbd` | — | `BUG-140` | `backend_masm.c` 为本地运行时符号 `read_file_arg` 误发射 `EXTERN` |
| `49e8daa` | `TC-0017` | `BUG-141` | 模块阶段诊断缺行号且循环导入报告文件归属错误 |
| `371e750` | — | `BUG-142` | C11 浮点 `==`/`!=` 违反 IEEE 754 NaN 比较语义 |
| `3893fbf` | — | `BUG-143` | C11 浮点隐式转换与整数操作数宽度感知缺失 |
| `50cf8e2` | — | `BUG-144` | C11 64 位整数运算、条件测试及溢出助手按 32 位寄存器执行 |
| `c7ee2f7` | `TC-0295` | `BUG-145` | `x64_ssa.c` 寄存器分配入口参数传递未分两阶段暂存导致覆盖 |
| `278d2cb` | `TC-0131` | `BUG-146` | `x64_ir.c` 带初值全局变量误发射进只读段，缺 `emit_data_section` |
| `b54d586` | `TC-0061` | `BUG-147` | L2 `String` 返回值跟踪、`print`/`println` 换行语义及无符号零扩展缺陷 |
| `d86f628` | — | `BUG-148` | C11 浮点表达式赋给整数目标未按目标宽度向零截断 |

### 跳过项（共 2 项）

| 提交 | 跳过理由 |
| --- | --- |
| `c9c6bdb` | 仅清理 `.ai/task-cards/TC-0110-c1-irgen-ssa-string-newdelete-atomic.md` 中的两个 NUL 字节，属纯 AI 文档整理，非已入库代码缺陷。 |
| `91d9ab2` | 早期仓库大杂烩基线提交（127 个文件，含测试重组、架构文档重写与源码迁移），无单一可独立归因的代码缺陷。 |

## 3. 验收标准

1. `.ai/bug-log.md` 新增编号连续递增、格式符合 `### BUG-xxx 标题`，均标 `Fixed` 并附原提交号；
2. 跳过项在任务卡中逐一注明跳过理由；
3. `python tools/verify.py --gates-only` 退出码 `0`。
