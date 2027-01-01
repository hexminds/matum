---
card_id: TC-0261
title: 落地 ADR-0059：linear 线性资源标记、三态消费检查与跨边界原语（双前端）
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T05:42:00+08:00
adr: ADR-0059
---

# TC-0261 落地 ADR-0059：`linear` 线性资源标记、三态消费检查与跨边界原语（双前端）

## 1. 任务目标

按已批准的 `ADR-0059`（提交 `8d3ea1b`）在 C11（`src/`）与 L2 自举（`compiler/src/`）双前端同步落地内存模型 **M2（销毁机制 C1）**：
1. **`linear` 类型标记与传染性规则**：支持 `linear struct`、`linear enum`、`linear type Name[T] = struct`，双前端类型元数据挂 `is_linear`；校验聚合/枚举包含线性成员必须显式标 `linear`、固定数组自动继承线性性、禁隐式 Copy、禁直接声明线性全局变量；
2. **三态前向数据流检查（`Uninit` / `Init` / `Consumed`）**：在 M1 `check_definite_init`（`TC-0260`）骨架上扩展三态，拦截 use-after-move、覆盖未消费线性变量、退出作用域未消费、分支汇合消费状态不一致、循环内消费外层线性变量；
3. **与 `defer` / `errdefer` 共享 LIFO 栈联动**：`defer` 覆盖正常/错误双路径消费终点，`errdefer` 仅覆盖错误早退路径（`Ok` 路径仍须显式消费/移交），禁止注册后重复消费；
4. **跨 `unsafe` / FFI / 硬件边界原语**：在 `unsafe` 块内提供零指令内建 `linear_into_raw(res)` 与 `linear_from_raw(raw)`，`unsafe` 外调用报错。

> **范围红线**：不含 M3（XOR 独占 / B1 / V1 / R1 / G1～G3）、不含 M4（`NonBlockingAllocator` / `Arena-1/2` / `MaybeUninit`）、不引入隐式 Drop 或运行期 Drop Flag。

## 2. 五要素设计方案

1. **改动点与文件**：
   - C11 前端：
     - `src/tokens.h` / `src/tokens.c` / `src/lexer.c`：新增关键字 `TOK_LINEAR`（`"linear"`）；
     - `src/ast.h` / `src/ast.c`：结构体/枚举/类型别名节点增加 `is_linear` 标志位；
     - `src/parser.c`：解析 `linear struct`、`linear enum`、`linear type Name[T] = struct`；
     - `src/types.h` / `src/types.c`：`TypeDesc` 增加 `is_linear` 字段（保持 `TypeId` intern 键包含该属性或按名义类型元数据查询）；
     - `src/ir/irgen.c`：
       - 结构体/枚举/全局声明校验传染性与禁存线性全局变量；
       - 将 `check_definite_init` 两态 `init[256]` 扩展为三态 `state[256]`（`0=Uninit`, `1=Init`, `2=Consumed`）并增加 `defer_consumed[256]` / `errdefer_consumed[256]` 标记；
       - 处理消费事件、非消费借用（`borrow`/`borrow_mut`）、覆盖赋值、作用域退出检查、`if/else` 与 `match` 汇合严格一致校验、循环内消费外层线性变量校验；
       - 识别 `linear_into_raw` / `linear_from_raw`（校验 `unsafe` 上下文，代码生成 0 条额外指令透传底层值）。
   - L2 自举前端：
     - `compiler/src/tokens.mtm` / `compiler/src/ast.mtm` / `compiler/src/parser.mtm` / `compiler/src/main.mtm`：同步 `TK_LINEAR` 与 `is_linear`；
     - `compiler/src/codegen_x64.mtm`：同步传染性检查、三态消费数据流、`defer`/`errdefer` 联动、`linear_into_raw` / `linear_from_raw` 零指令降级（及 `unsafe` 校验）；
     - `compiler/src/backend_8086.mtm`：纯前端静态检查直接生效（确认无运行时开销）；`errdefer` 仍保持既有 `8086-rom` 拒绝行为。
   - 测试与文档：
     - 新增 `tests/linear/` 测试套件（覆盖传染性、泄漏、use-after-move、覆盖赋值、分支汇合一致/不一致、循环消费、参数移交、`defer`/`errdefer` 联动、`linear_into_raw`/`linear_from_raw` 零指令与 `unsafe` 越界拒绝）；
     - 收口后视需要同步 `docs/03-requirements.md`、`docs/07-traceability.md`、`docs/design/keywords.md`、`docs/design/design.md`、`docs/design/special-syntax.md`（或单卡补齐）。
2. **技术取向**：
   - 纯 AST/前端静态三态前向数据流检查，复用 M1 `check_definite_init` 与 `defer_is_err` 共享 LIFO 栈；
   - 零运行时开销、零 Drop Flag、无隐式析构调用，不新增 `src/ir/` 平台方言或新 IR 指令（I-02）；
   - `linear_into_raw` / `linear_from_raw` 纯编译期类型/状态转换，透传底层值，0 条机器指令。
3. **兼容性与影响面**：
   - 未标注 `linear` 且不含线性成员的存量 POD `struct`/`enum`/全局变量行为 100% 不变；
   - 新增保留关键字 `linear`（已确认 `src/tokens.h`、`compiler/src/tokens.mtm` 未占用；实施前将全仓扫描 `tests/` 与 `src/lib/` 确认无同名标识符冲突）；
   - `compiler/src/codegen_x64.mtm` 增量修改可控；M2 收口后按 `memory-model-plan.md` §3.2 暗礁 1 另开重构卡将静态分析 pass 抽离至 `compiler/src/sema_mem.mtm`。
4. **被否决方案及理由**：
   - **仿射类型 + 隐式 `drop(self)`**：无法向 `deinit(alloc)` 传显式分配器参数（违背 `ADR-0034`）、无法返回清理 `Result`、条件消费需运行期 Drop Flag；
   - **引入运行期 Drop Flag 放宽分支消费一致性**：增加栈帧与隐藏分支指令，掩盖控制流所有权缺陷；
   - **纯靠 `defer` 约定不加 `linear` 类型标记**：编译器无法静态拦截漏写 `defer`、Double-Free 与 Use-After-Move。
5. **验证方式与期望值来源**：
   - 逐字匹配 `ADR-0059` 决策 6 定义的 8 条双前端诊断文案；
   - 新增 `tests/linear/` 正例（`run`）与负例（`compile_error` 断言具体诊断片段），C11 与 L2 双前端同步跑通；
   - 收口运行 `python tools/verify.py --bootstrap` 全绿（含 C11 全量、L2 12 模块二进制固定点一致、L2 全量 0 Failed）。

## 3. 验收标准

- [x] 全仓确认 `linear` 关键字无冲突，C11 与 L2 均支持 `linear struct` / `linear enum` / `linear type Name[T] = struct`；
- [x] 双前端传染性检查准确报出 `struct '<name>' contains linear field '<field>' and must be declared linear` 与 `enum '<name>' contains linear payload in variant '<variant>' and must be declared linear`；
- [x] 双前端三态数据流准确拦截全部 6 类违例，诊断文案与 `ADR-0059` 决策 6 逐字一致：
  - `use of consumed linear variable '<name>'`
  - `cannot overwrite unconsumed linear variable '<name>'`
  - `linear variable '<name>' is not consumed before scope exit`
  - `linear variable '<name>' has inconsistent consumption state across branches`
  - `cannot consume outer linear variable '<name>' inside loop`
  - `linear variable '<name>' is already consumed by defer` / `linear variable '<name>' is already consumed by errdefer`
- [x] 双前端支持 `defer` 与 `errdefer` 作为线性资源合法消费终点（`errdefer` 不阻止 `return Ok(res);`）；
- [x] 双前端支持 `unsafe { linear_into_raw(res) }` 与 `unsafe { linear_from_raw(raw) }`（生成 0 条额外指令；`unsafe` 外调用报错）；
- [x] 新增 `tests/linear/` 套件在 C11 与 L2 双前端全绿（11/11）；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（12 模块固定点 `9FC95DDCE2B8B29BAEC5149C029100B70F55B237C267D09696453B15D71257FE` 一致、C11 957/957 与 L2 730/730 0 Failed）。
