---
card_id: TC-0121
title: 对齐 L2 函数指针诊断文案、兼容 --ssa 组合转储并跳过 C11 专属 ir_ssa 套件（BUG-028/029/030）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-22T00:49:00+08:00
related_fr: [FR-13, FR-22]
related_adr: [ADR-0024, ADR-0026]
related_task: [T-19c]
---

# TC-0121 收口 L2 全量剩余 18 条差异（BUG-028/029/030）

## 目标

清理 `verify.ps1 -Bootstrap` 中 L2 全量复验剩余 18 条失败，使门禁整体变绿：

1. **BUG-028**：L2 前端函数指针诊断文案与 C11 不一致（`functions` 3 条 compile_error）：
   - 重载函数取址（带目标函数类型）无匹配：L2 报 `no overload matches function pointer type`，C11 为
     `cannot take address of overloaded function 'pick': cast to a specific function type first`；
   - 函数指针间接调用实参类型不匹配：L2 报 `function pointer call argument type mismatch`，C11 为
     `function pointer argument 1 type mismatch: expected 'pointer(u8)', got 'pointer(void)'`。
2. **BUG-029**：L2 前端 CLI 不识别 `--ssa`（`--ir` 已是静默兼容），测试运行器四合一转储参数
   `--tokens --ast --ir --ssa` 整条被 `unknown option: --ssa` 拒绝，导致 `basics/scope_token_lex` 的
   Tokens 快照为空（期望 2 个 `SCOPE '::'`，实际 0）。
3. **BUG-030**：`tests/ir_ssa/test.ps1` 断言 C11 前端 `--ssa` 转储，但未按双前端能力差异在 L2 自举前端
   复验时跳过，14 条在 `verify.ps1 -Bootstrap` 全红（`05-high-level-design.md` §3 已登记 L2 为
   AST 直接降级、无独立 `--ir` 阶段；同 `os_primitives` 已有 C11-only IR 转储跳过先例）。

**本卡不做**：不在 L2 实现 `--ssa`/`--ir` 转储或 SSA 发射；不改 C11 前端；不改 `verify.ps1` 判定口径；
不改其它 398 条 L2 已通过用例的断言。

## 授权

用户 `2026-12-22T00:23:25+08:00` 指令「继续修复」，承接 BUG-027 收口后的 L2 全量剩余 18 条差异。

## 依据

- `.ai/bug-log.md` BUG-027 记录：L2 全量 409/427，剩 18 条既有差异（`ir_ssa` 14、`functions` 3、
  `basics/scope_token_lex` 1）。
- 红阶段复现：
  - `bootstrap/l2_stage3.exe tests/functions/err_fp_*.mtm` 输出与 C11 不一致的 3 条诊断；
  - `bootstrap/l2_stage3.exe --tokens --ast --ir --ssa -S -c tmp.asm tests/basics/test_scope_token.mtm`
    → stderr `unknown option: --ssa`、stdout 为空（`rc=1`）；
  - `test.ps1 -NoReport -Compiler bootstrap\l2_stage3.exe` → `functions` 18/21、`basics` 10/11、`ir_ssa` 0/14。
- 双前端差异权威表：`documents/05-high-level-design.md` §3（L2 中间表示：AST 直接降级、尚无独立 `--ir` 阶段）。
- 先例：`tests/os_primitives/test.py` 对直跑 `bootstrap/l2_stage3.exe` 时跳过 C11 专属 `--ir` 转储断言。

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`（函数指针诊断文案与类型名辅助；不涉代码生成逻辑）
- `compiler/src/main.mtm`（接受 `--ssa` 为兼容忽略选项，与 `--ir` 同处理）
- `tests/ir_ssa/test.ps1`（仅在编译器为 `bootstrap/l2_stage3.exe` 时跳过 C11-only `--ssa` 套件）
- `.ai/bug-log.md`（新增 BUG-028/029/030 与汇总同步）
- `.ai/task-cards/TC-0121-*.md`（本卡）
- `.ai/sessions/SESSION-20261222-01.md`（本轮交接）

**禁止**：改 C11 前端/运行时；改 `verify.ps1` 门禁口径；改其它依赖 L2 的断言；`git commit`/`push`（本轮未授权版本控制写）。

## 验收标准

- [x] 红阶段：`functions` 18/21（3 条诊断文案 FAIL）、`basics` 10/11（`scope_token_lex` SCOPE=0）、`ir_ssa` L2 0/14。
- [x] 绿阶段（L2）：
  - 3 条 `functions` compile_error 输出与 C11 文案一致（`cannot take address of overloaded function 'pick': cast to a specific function type first`；`function pointer argument 1 type mismatch: expected 'pointer(u8)', got 'pointer(void)'`）；
  - `--tokens --ast --ir --ssa` 组合参数下 `test_scope_token.mtm` 输出含 2 个 `SCOPE '::'`、line 4 `: ':'`、line 6 `SCOPE '::'`，`basics` 11/11；
  - `tests/ir_ssa/test.ps1` 在 L2 下打印跳过说明并返回 0/0，C11 仍 14/14。
- [x] L2 自举固定点：`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` → `native L2 bootstrap OK (12 modules)`，12 模块 SHA256 一致。
- [x] C11 门禁：`verify.ps1` → `VERIFY OK`，469/469，三项文档检查 0 error。
- [x] L2 全量回归：`verify.ps1 -Bootstrap` → `VERIFY OK`；`-SkipRom8086` 全量 398/398，Failed 0（`ir_ssa` 14 条按差异跳过）。

## 完成记录

- **完成时间**：`2026-12-22T00:49:30+08:00`
- **改动**：
  - `compiler/src/codegen_x64.mtm`：新增 `fn_type_param_start` / `type_tokens_name` / `ty_tag_name` / `expr_type_name` / `diag_overloaded_fn_addr`；`emit_fn_addr_typed` 无匹配路径与未带签名路径统一复用 C11 文案；间接调用实参不匹配改为完整 C11 文案（含参数序号、expected/actual 类型名，`null` 识别为 `pointer(void)`，`byte` 归一化 `u8`）。
  - `compiler/src/main.mtm`：CLI 静默接受 `--ssa`（与既有 `--ir` 一致，为四合一组合转储兼容）。
  - `tests/ir_ssa/test.ps1`：编译器路径等于 `bootstrap/l2_stage3.exe` 时打印 `[skip]` 并返回空结果（0/0）；C11 不受影响。
- **验证**：红阶段如上；绿阶段 L2 `basics` 11/11、`functions` 21/21；L2 `ir_ssa` 跳过、C11 `ir_ssa` 14/14；L2 自举固定点 12 模块一致；`verify.ps1` VERIFY OK 469/469；`verify.ps1 -Bootstrap` VERIFY OK（L2 全量 398/398，`-SkipRom8086`）。
- **状态**：Completed（待提交/推送；本轮未授权版本控制写）。
