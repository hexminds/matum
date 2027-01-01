---
card_id: TC-0163
title: 修复 BUG-065：L2 结构体字段注册与共享字段/名字池固定上限改按需扩容
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-27]
related_adr: []
related_task: []
---

# TC-0163 修复 BUG-065：L2 结构体字段注册与共享池按需扩容

## 目标

消除 L2 编译器（`compiler/src/codegen_x64.mtm`）在结构体字段数量与字段名总量上的三处静默截断硬上限，使单结构体字段注册、`#[layout(auto)]` 字段排序、基类字段拷贝与共享字段/名字池全部按需 `realloc` 扩容；扩容分配失败时走统一诊断出口（`diag::diag_error`）并中止该结构体注册（不产生越界写入或错误偏移字段），满足 FR-27 与 NFR-05。

## 依据（原文引用）

- FR-27 需求描述（`docs/03-requirements.md`）：「规模上限：符号表、字面量池、结构体/枚举注册表按需扩容，无固定条目上限；扩容失败显式终止」；验收标准原文：「`limits/test_many_symbols`、`limits/test_many_literals` 通过；自举前端的固定数组限制在 `05-high-level-design.md` §3 登记」
- NFR-05 需求与验收标准（`docs/03-requirements.md`）：「内存与资源：显式分配/释放，无泄漏与重复释放；容量不足显式终止而非静默截断」。
- 缺陷台账：`.ai/bug-log.md` `BUG-065`（`register_struct` 的 `fidxs: i32[128]`、`nfields < 128` 截断与 `sr.fld_*` 固定 16384、`sr.names` 固定 262144 溢出时 `sr_intern` 返回 0 别名首串）。
- 设计章节：`docs/05-high-level-design.md` §3（L2 符号表容量行）、`docs/06-low-level-design.md` §12（L2 护栏表 `BUG-065` 行）。注意 `06` §1.2 表格记录的是 L1（根目录 `matumc.mtm`）的上限，不在本卡改动范围。

## 变更级别与理由

L2：修改 L2 编译器内部共享结构 `StructReg` 的字段布局（增加 `names_cap`、`fld_cap` 容量字段）及结构体注册内部行为（字段数不再封顶 128、共享字段池不再封顶 16384）；不改公开语言语法/类型布局规则、不改 IR、不触及 I-01～I-12 不变量，无新增架构决策（`related_adr` 为空；依据为用户 2026-12-25 在「修复 bug」交互中明确选择「修 BUG-065（matum 内 L2 字段上限）」）。

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`（`StructReg`、`struct_reg_init`、`sr_intern`、新增内部 `sr_ensure_*` 扩容辅助函数、`register_struct`）
- `tests/limits/gen_scale.py`
- `tests/limits/test.ps1`
- `tests/limits/meta.json`
- `tests/limits/test_struct_many_fields.mtm`（新增，`gen_scale.py` 生成）
- `tests/limits/test_field_pool_growth.mtm`（新增，`gen_scale.py` 生成）
- `.ai/bug-log.md`（BUG-065 收口为 Fixed、Open 汇总行恢复）
- `.ai/task-cards/TC-0163-struct-field-pool-growth.md`（本卡状态与红绿证据）
- `.ai/task-cards/README.md`（登记 TC-0163）
- `.ai/sessions/SESSION-20261225-29.md`（会话交接）
- 受控文档收口（本批各升一轮 `+0.1`，用 `python tools/doc_version.py --bump`）：`docs/05-high-level-design.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/plan/status.md`

## 测试计划（TDD）与验收标准

- 正常路径：`limits/test_struct_many_fields`（300 `i32` 字段、300 `i64` 字段、`#[layout(auto)]` 140 交错字段的字段值、`size_of` 具体值断言）。
- 边界路径：`limits/test_field_pool_growth` 跨越旧 16384 字段池边界（全局字段索引 16383 与 16384 处字段分别赋值读回）并越过 262144 名字池；自举固定点阶段 `CodegenCtx` 后续即便再增字段也不溢出。
- 错误路径：扩容 `malloc`/`realloc` 返回 `null` 时报 `diag::diag_error` 且不越界写、不残留半初始化结构体；测试上**不对真实物理内存耗尽跑 OOM 实测**（避免拖垮宿主机），以代码审查确认所有 `realloc` 临时变量判空、失败回滚 `sr.fld_count` 与释放临时缓冲（本卡显式说明此未真机触发项）。
- 红阶段命令：新增用例后在改 `compiler/src/` 前跑 `.\test.ps1 -Category limits -Compiler bootstrap\l2_stage3.exe -NoReport`，预期 2 条新用例 FAIL（`5/7`），而 C11 同套件预期 `7/7`（证明缺陷特定于 L2）。
- 绿阶段命令：
  1. `.\bootstrap.ps1 -NoClean -Mode l2` 退出码 0、固定点一致；
  2. `.\test.ps1 -Category limits -Compiler bootstrap\l2_stage3.exe -NoReport` 与 C11 均 `7/7`；
  3. L2 全量 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 失败集合与既有 42 基线比对**新增 0**；
  4. `.\verify.ps1` 退出码 0（C11 全量通过、文档门禁 0 error）。

## 提交授权说明

用户本轮指令为「修复 bug」，**未授权 `git commit` / `git push`**。本卡只在工作区完成全部修改与验证，交付说明汇报后由用户决定是否提交。

## 实际完成记录（2026-12-25）

- 红阶段（未改 `compiler/src/`）：`limits` C11 **7/7**、L2 **5/7**（退出码 1，2 条新用例 FAIL）。手动用 `l2_stage3.exe` 编译运行两新用例退出码均为 0，但输出与期望不符：
  - `test_struct_many_fields` 期望 `1200\n555\n2400\n4280\n632\n2141`，实测 `512\n1024\n1024\n8970\n576\n3210\n`（`BigA` 尺寸被截成 128×4=512，尾部字段别名到错误槽位）；
  - `test_field_pool_growth` 期望 `6000\n6000\n4276\n1819`，实测 `512\n512\n5996\n3598\n`。
- 绿阶段：
  - `limits` C11 **7/7**、L2 **7/7**（退出码均 0）；
  - `.\bootstrap.ps1 -NoClean -Mode l2` 退出码 0，`native L2 bootstrap OK (12 modules)`，`l2_stage2.asm == l2_stage3.asm`；
  - L2 全量实测 **`Total: 554 | Passed: 512 | Failed: 42`**，经 `.build_tmp/run_l2_full_compare.py` 同样逻辑提取失败名（42 个）与基线 `.build_tmp/l2_baseline42_clean.txt` 比对：**NEW = 0，fixed = 0**；
  - C11 `.\verify.ps1` 实测 **`Total: 693 | Passed: 693 | Failed: 0`**（`limits` 7/7），`check_docs: 0 error / 0 warning`、`doc_version: 0 error`（收口升版前）、`VERIFY OK`，退出码 0；文档收口升版后复跑最终 `verify.ps1` 结果记录在 `SESSION-20261225-29.md`。
- 偏离与未测说明：
  - `gen_scale.py` 运行时会重写前 3 个旧生成文件并引入换行/历史规模 diff；已当场用 `git checkout` 还原这 3 个文件，最终改动白名单不含它们；2 个新生成 `.mtm` 统一写成 LF 以匹配仓库内 `.mtm` 行尾。
  - OOM（`realloc` 返回 `null`）分支未做真实物理内存耗尽测试，按计划用代码审查确认 9 个 `realloc` 临时变量均先判空再赋给 `sr.*`，失败时 `sr.fld_cap` 不变、`fld_count` 回滚且临时缓冲释放。
  - 用户未授权 commit，全部改动保留在工作区。

## 提示音

收口汇报用 `done`；若验证失败用 `fail`。
