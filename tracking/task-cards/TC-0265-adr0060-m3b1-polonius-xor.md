---
card_id: TC-0265
title: ADR-0060 M3b-1：函数内精简版 Polonius CFG/loan 数据流与基础 XOR 独占检查（双前端）
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T07:05:00+08:00
---

# TC-0265 ADR-0060 M3b-1：函数内精简版 Polonius CFG/loan 数据流与基础 XOR 独占检查

## 1. 任务目标

按已批准的 [ADR-0060](../../docs/adr/0060-borrow-exclusivity-and-global-isolation.md)（`Accepted`，复审触发条件允许将 M3b 拆分为 `M3b-1` 与 `M3b-2`）实施 **M3b-1**，在 C11 前端（`src/ir/irgen.c`）与 L2 自举前端（`compiler/src/sema_mem.mtm`）同步落地函数内精简版 Polonius CFG/loan 数据流借用检查底座与基础 XOR 独占冲突检测：

1. **函数内最小 CFG 构建**：将 AST 函数体（语句序列、`if/else`、`while`、`match`、`return`、`break`、`continue`、`defer`/`errdefer`）降级为确定性程序点与基本块边表（无新 IR 指令，纯前端局部静态结构）。
2. **精简版 Polonius 三张关系表（迭代至不动点）**：
   - 每个 `borrow(x)` / `borrow_mut(x)` 分配唯一局部 `loan_id`（记录 `is_mut` 与根变量 `place`）；
   - **`loan_issued_at(point, loan)`**：程序点发出 loan；
   - **`subset(origin1, origin2, point)`**：引用赋值、重借用（如 `r2 = r1;`）传播来源借用集合；
   - **`loan_live_at(point, loan)`**：沿每条控制流路径独立后向传播——若某 `origin` 在 `point` 之后仍可能被读取或返回，则其关联 `loan` 在 `point` 存活，否则死亡。
3. **基础 XOR 冲突矩阵**（作用于同根变量 `place`）：
   - 已存在活跃 `mut ref` 时，禁止再创建 `borrow(x)` / `borrow_mut(x)`，禁止直接读/写 `x`；
   - 已存在活跃 `ref` 时，禁止创建 `borrow_mut(x)` 或直接写 `x`（允许再创建只读 `borrow(x)` 和直接读 `x`）；
   - 诊断文案与 `ADR-0060` 决策 6 逐字一致。
4. **验证三类典型场景全通过**：
   - 例 1：顺序代码末次使用后自动释放；
   - 例 2：先只读查找再修改（`if` 分支内未再用借用）；
   - 例 3：条件返回借用、否则修改原对象（经典 Polonius 路径敏感场景）。

> **范围红线**：本卡为 **M3b-1**，**不做**同结构体非重叠字段拆分借用（`s.a` vs `s.b`）、**不做** R1 返回借用隐式绑定与调用点借用传递、**不做**函数调用实参别名检查、**不做** M2 `linear` 消费冻结联动（以上归下一卡 **M3b-2**）；**不做** M3c（`Slice`/`Str` 内置视图迁移与 `RawSlice`/`RawStr`）。

## 2. 五要素设计方案

1. **改动点与文件**：
   - **C11 前端（`src/ir/irgen.c`）**：
     - 在 `check_g2_globals` 邻接位置新增 `check_borrow_xor(const ASTNode *decl)`，于 `lower_function` 中调用（在 `check_definite_init` 与 `check_g2_globals` 之后）；
     - 函数内局部构建最小 CFG（节点表 + 边表，定长上限 + 溢出保守告警/跳过），每个程序点记录事件（`EV_ISSUE_LOAN`、`EV_SUBSET`、`EV_USE_ORIGIN`、`EV_READ_PLACE`、`EV_WRITE_PLACE`、`EV_RETURN_ORIGIN`）；
     - 使用 bitset 表示 `origin -> loans` 与 `point -> live_loans` / `point -> live_origins`，按逆序不动点迭代直至集合不再变化；
     - 在每个程序点按冲突矩阵检查并发出四条规范诊断之一；
     - `unsafe` 原始指针 `pointer(T)` / `pointer(immut T)` 解引用与算术不纳入安全借用冲突表。
   - **L2 自举前端（`compiler/src/sema_mem.mtm` & `compiler/src/codegen_x64.mtm`）**：
     - 在 `compiler/src/sema_mem.mtm` 新增同构 `check_borrow_xor(sc, fn_idx)`，与 C11 共享完全一致的 CFG 事件模型、bitset 不动点算法与四条诊断文案；
     - 在 `codegen_x64.mtm` 的 `emit_func` 调用点接入（保持 `codegen_x64 -> sema_mem` 单向依赖）。
   - **测试新增**：
     - 新增 `tests/borrow_xor/` 套件（含 `meta.json` 与 `test.py`）：
       - 正例：例 1（顺序释放）、例 2（先查再改）、例 3（条件返回借用/否则修改原对象）、多重只读 `borrow(x)` 共存与只读读原变量、`unsafe` 原始指针不误报；
       - 负例（逐字断言诊断）：
         - `cannot mutably borrow '<place>' while it is already borrowed`（已 `borrow` 再 `borrow_mut`、已 `borrow_mut` 再 `borrow_mut`）
         - `cannot immutably borrow '<place>' while it is mutably borrowed`
         - `cannot access '<place>' while it is mutably borrowed`
         - `cannot assign to '<place>' while it is borrowed`（已 `borrow` 写原变量、已 `borrow_mut` 写原变量）
         - 通过重绑定 `let r2 = r1;` 传播 `subset` 后触发上述冲突。
2. **技术取向**：
   - 全部检查在前端 AST/irgen（C11）与 `sema_mem.mtm`（L2）中一次性完成（I-01 / I-03），零新 IR 指令、零后端改动、零运行时开销（I-02 / I-12）；
   - **使用 bitset 数组（如 `u64` words）而非动态链表/哈希表**：严格确定性（P-01）、零堆分配或单次定长栈分配、C11 与 L2 `sema_mem.mtm` 逐行同构易对齐；
   - M3b-1 中 `place` 暂按根标识符规范化（`x`、`x.a`、`x[i]` 在 M3b-1 先归为根 `x`，同结构体非重叠字段拆分在 M3b-2 扩展为路径树/前缀比较）；
   - 诊断文案严格逐字对齐 `ADR-0060` 决策 6。
3. **兼容性与影响面**：
   - 对存量无 `borrow`/`borrow_mut` 冲突的代码零影响；
   - `tests/refs/` 与 `compiler/` 中若存在“持有 `borrow`/`borrow_mut` 期间直接读写原变量”的既有合法用例，须先盘点并按最小面确认（是调整夹具顺序还是暴露真实冲突）；
   - M3b-1 不涉及 R1 返回借用签名限制，因此不会影响 `tests/refs/test_escape_param_and_global.mtm` 等现存函数签名（R1 留给 M3b-2）。
4. **被否决方案及理由**：
   - **将 M3b-1 与 M3b-2 合为单卡一次做完**：Polonius 数据流本身已含 CFG 构建、bitset 不动点、双前端同步与固定点对齐；若同时叠加上非重叠字段拆分、R1 调用点传播、实参别名与 `linear` 冻结，调试面与固定点排障成本会成倍放大（`ADR-0060` 复审触发条件已明确建议拆卡）；
   - **退化为词法作用域或 NLL-lite**：用户与 `ADR-0060` 已明确采纳函数内精简版 Polonius 以支持例 3（条件返回借用/否则修改原对象）；
   - **在 SSA IR 阶段实现借用检查**：违背 I-03（语义只解析一次）且 L2 自举前端无 C11 SSA 管线，无法保持 I-05 双前端一致。
5. **验证方式与期望值来源**：
   - 新增 `tests/borrow_xor/` 套件（双前端均跑通，负例断言逐字诊断文案片段）；
   - `python tools/format.py src/ir/irgen.c`；
   - `python tools/verify.py --bootstrap` 退出码 `0`（文档/协作门禁、C11 全量并发、L2 13 模块二进制固定点 `l2_stage2.exe == l2_stage3.exe`、L2 全量 0 Failed）。

## 3. 验收标准

- [x] 双前端均实现函数内最小 CFG、`loan_issued_at` / `subset` / `loan_live_at` 关系表与确定性不动点迭代；
- [x] 正例 1（顺序释放）、例 2（先查再改）、例 3（条件返回借用/否则修改原对象）、多重只读借用与 `unsafe` 指针用例双前端均通过；
- [x] 四条基础 XOR 诊断（含 `subset` 传播 `r2 = r1;` 场景）双前端均逐字匹配 `ADR-0060` 决策 6；
- [x] 存量测试零删除、零弱化断言（`tests/refs/test_escape_local_no_return.mtm` 暴露真实 XOR 冲突，仅调整借用顺序以保持输出 `99` 与逃逸检查语义）；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（C11 990/990、L2 13 模块固定点 `FC882A9716EAAC5A3C53EC53825C192DB5A559A6C0FADED12462404325BB6426`、L2 763/763）。
