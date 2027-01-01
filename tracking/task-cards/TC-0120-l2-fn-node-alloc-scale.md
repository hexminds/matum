---
card_id: TC-0120
title: 修复 L2 前端 fn_node 表按指针大小分配导致大符号表堆越界（BUG-027）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-22T00:08:00+08:00
related_fr: [FR-27, FR-33]
related_adr: []
related_task: [T-08]
---

# TC-0120 修复 L2 `loc_fn_node`/`glob_fn_node` 分配大小（BUG-027）

## 目标

修复 BUG-027：L2 自举前端 `codegen_x64.mtm` 的 `CodegenCtx.loc_fn_node` / `glob_fn_node` 声明为
`pointer(ast::AstNode)`，指针算术 `+ idx` 按 `size_of(ast::AstNode)`（88 字节）缩放；但初始化按
`malloc(8192 * 8)`（65 536 字节）分配，只够 744 个节点。第 746 个全局变量（`gi=745`）写
`dereference(cg.glob_fn_node + gi)` 越界 24 字节，踩坏相邻堆块（实测为 `glob_lens[2..3]` 被清零），
导致全局变量名截断为空或 `let` 前缀、引用解析失败；`limits/test_many_symbols`（5000 全局变量）在 L2 下
段错误（`exit 139` / Windows `0xC0000005`）。

**本卡不做**：不改 `CodegenCtx` 字段类型或其它表容量；不处理 L2 全量剩余 18 条既有差异（`ir_ssa` 14、`functions` 3、`basics/scope_token_lex` 1，另议）。

## 授权

用户 `2026-12-21T23:57:00+08:00` 指令「继续修复」，承接 BUG-021 收口后的 L2 剩余缺口，定位并修复 L2 堆越界缺陷。

## 依据

- `.ai/bug-log.md` BUG-021 记录：`verify.ps1 -Bootstrap` 的 L2 复验中 `limits/test_many_symbols` 因堆崩溃失败。
- 复现：`.\bootstrap\l2_stage3.exe tests\limits\test_many_symbols.mtm -o out.exe` → 段错误。
- 最小化：`let gN: i32;` 生成 0..N，L2 在 N≥746 时 `glob_lens` 出现 0 值并周期性扩散（`sizes` 逐步为 746→751 时坏对数 1→6）；C11 构建的 `l2_stage1.exe` 同输入正常，L2 构建的 `l2_stage2/l2_stage3` 复现。
- 定位：临时插桩 `emit_unit_mod` 逐条打印，首次坏写发生在 `gi=745` 的 `glob_fn_node + gi` 写入处；`size_of(ast::AstNode)=88`，`8192*8/88≈744.7`，与阈值吻合。

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`（仅 `loc_fn_node`/`glob_fn_node` 两行分配 + 注释）
- `.ai/bug-log.md`（BUG-027 登记与汇总同步）
- `.ai/task-cards/TC-0120-*.md`（本卡）
- `.ai/sessions/SESSION-20261221-07.md`（本轮交接）

**禁止**：改 C11 前端/运行时；改 `tests/` 断言；改 `verify.ps1` 门禁口径；`git commit`/`push`（本轮未授权版本控制写）。

## 验收标准

- [x] 红阶段：`limits/test_many_symbols` 在 L2 下段错误（`exit 139`）；`g746` 最小输入生成的 `.data` 标签出现空名；L2 `limits` 4/5。
- [x] 绿阶段：`limits/test_many_symbols` L2 通过并输出 `7 4999 4999 4999`；`g746`/`g750`/`g1000` 异常标签数 0；L2 `limits` 5/5。
- [x] L2 自举固定点：`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` → `native L2 bootstrap OK (12 modules)`，12 模块 SHA256 一致。
- [x] C11 门禁：`verify.ps1` → `VERIFY OK`，469/469，三项文档检查 0 error。
- [x] L2 全量回归：409/427（较修复前 408/427 增加 1 条通过，剩 18 条既有差异：`ir_ssa` 14、`functions` 3、`basics/scope_token_lex` 1）。

## 完成记录

- **完成时间**：`2026-12-22T00:12:36+08:00`
- **改动**：`compiler/src/codegen_x64.mtm` `emit_unit_mod` 初始化两处改为 `malloc(cast(usize, 8192) * size_of(ast::AstNode))`，并附 BUG-027 注释。
- **验证**：见上；另 L2 全量 409/427，剩余 18 条与本次无关。
- **状态**：Completed（待提交；本轮未授权 `git commit`/`push`）。
