---
card_id: TC-0260
title: 落地 ADR-0058：局部变量确定性初始化检查与 errdefer 错误早退清理（双前端）
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T05:10:00+08:00
adr: ADR-0058
---

# TC-0260 落地 ADR-0058：局部变量确定性初始化检查与 `errdefer` 错误早退清理（双前端）

## 1. 任务目标

按已批准的 `ADR-0058` 在 C11（`src/`）与 L2 自举（`compiler/src/`）双前端同步落地内存模型前置基建 M1：
1. **局部变量确定性初始化检查（`check_definite_init`）**：两态前向控制流数据流格（`Uninit` / `Init`），标量严格拦截未初始化读取/借用，聚合/出参保持 M1 过渡兼容边界；
2. **`errdefer` 错误早退清理语句**：新增关键字 `errdefer`、AST 节点 `AST_ERRDEFER`、`Result` 形状校验、与 `defer` 共享 LIFO 注册栈（`DEFER_ALWAYS` / `DEFER_ON_ERR`），按路径 A/B/C 零开销降级，L2 `backend_8086.mtm` 显式拒绝。

## 2. 五要素设计方案

1. **改动点与文件**：
   - 文档：`docs/adr/0058-definite-init-and-errdefer.md`（`Proposed` → `Accepted`，v0.2）、`docs/adr/README.md`（v0.55）、`docs/03-requirements.md`、`docs/07-traceability.md`（收口同步）。
   - C11 前端：
     - `src/lexer.h` / `src/lexer.c`：新增 `TOK_ERRDEFER`；
     - `src/ast.h` / `src/ast.c`：新增 `AST_ERRDEFER`；
     - `src/parser.c`：解析 `errdefer <stmt>` / `errdefer { ... }`；
     - `src/ir/irgen.c`：新增 `check_definite_init(decl)`（`lower_function` 入口紧邻 `check_local_escape`）；扩展 `defer_stmts[]` 为带 `defer_is_err[]` 标记的共享 LIFO 栈；在 `return`（含 `Ok`/`Err` 与动态变量路径 A/B/C）、后缀 `?` Err 早退与块退出处按规则展开；校验 `errdefer` 所在函数返回类型为 `Result` 形状及禁止块内 `return`/`?`/`break`/`continue`。
   - L2 自举前端：
     - `compiler/src/tokens.mtm` / `lexer.mtm` / `ast.mtm` / `parser.mtm`：同步 `TK_ERRDEFER` / `AST_ERRDEFER`；
     - `compiler/src/codegen_x64.mtm`：同步 `check_definite_init` 与共享 `defer_is_err` LIFO 栈（路径 A/B/C）；
     - `compiler/src/backend_8086.mtm`：遇到 `AST_ERRDEFER` 报 `'errdefer' is not supported on target 8086-rom`。
   - 测试：新增 `tests/memory_init/`（或 `tests/definite_init/`、`tests/errdefer/`）正/负用例，覆盖 C11 与 L2 双前端。
2. **技术取向**：
   - 与 `check_local_escape` 同构的纯 AST 层前向数据流检查，零运行时开销、零隐式 Drop Flag；
   - `errdefer` 与 `defer` 共享同一条 LIFO 注册栈，避免锁/资源逆序错乱；
   - 不新增 `src/ir/` 指令或平台方言（I-02）。
3. **兼容性与影响面**：
   - 存量 `let b: ByteBuffer; b.init();` / `address(s)` 出参写法在 M1 过渡规则下保持兼容；
   - 新增保留关键字 `errdefer`（已扫描 `src/`、`compiler/src/`、`tests/` 零冲突）；
   - `backend_8086.mtm` 仅增加拒绝诊断。
4. **被否决方案及理由**：
   - 禁止未初始化 `let x: T;` 声明：无法表达分支初始化与大缓冲延迟初始化，且无法为 M2 三态线性状态机铺路。
   - `defer` 与 `errdefer` 分两条独立栈：错误早退时破坏获取/释放严格 LIFO 对称性。
5. **验证方式与期望值来源**：
   - 逐字匹配 ADR-0058 决策 8 定义的双前端诊断文案；
   - 新增 `run` 与 `compile_error` 用例断言具体输出与诊断片段；
   - 收口运行 `python tools/verify.py --bootstrap` 全绿（含 12 模块固定点与 L2 全量复验）。

## 3. 验收标准

- [x] `ADR-0058` 状态为 `Accepted` 且 `docs/adr/README.md` 同步；
- [x] C11 与 L2 均拦截未初始化标量读取/借用及未写聚合整体读取，报错 `use of uninitialized local variable '<name>'`；
- [x] C11 与 L2 均支持 `if/else` 分支初始化、`match` 全臂初始化、循环保守规则及聚合过渡规则；
- [x] C11 与 L2 均支持 `errdefer` 在 `Ok` 跳过、在 `?`/`Err` 及动态 `return res;` 的 `Err` 分支按共享 LIFO 顺序执行；
- [x] 双前端 `errdefer` 上下文/块内禁用校验文案逐字一致；L2 8086 后端报 `'errdefer' is not supported on target 8086-rom`；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`。
