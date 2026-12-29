---
title: interned TypeId 与 TypeTable 类型池重构（T3a / NP-09）
adr_id: ADR-0057
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-29
source_of_truth: false
---

# ADR-0057 interned `TypeId` 与 `TypeTable` 类型池重构（T3a / NP-09）

> 本文已于 **2026-12-29** 由用户明确回复「批准」转为 `Accepted`。实施任务卡：`TC-0236`（S1+S2）。

## 状态

`Accepted`（2026-12-29 用户批准；L3：重构 C11 编译器核心类型表示 `VarType` → `TypeId` + `TypeTable`，S1+S2 实施见 `TC-0236`）。

## 背景

当前 C11 编译器（`src/ast.h` / `src/ast.c`）使用 32 位位掩码枚举 `VarType` 表达全部类型，并由 AST / IR / 后端旁路携带 `char *struct_name` 字符串。基于 `silverfox`（`HEAD` `0d6dadf`）实测盘点，存在以下硬性天花板与结构性缺陷：

1. **函数指针签名上限 256**：`TYPE_FN_FLAG | (sig_id << 8)` 仅保留 8 位 `sig_id`（`TYPE_FN_SIG_MASK = 0xFF`）；`fn_sig_register` 返回 ≥ 256 时，`type_make_fn` 静默退回 `TYPE_VOID`。
2. **指针深度与嵌套类型受限**：`TYPE_POINTER_FLAG | (depth << 8) | base` 仅支持单一 8 位 base 与 ≤ 255 层同构指针，无法表达 `pointer(function(...))`、`pointer(array)` 或深层异构嵌套（`type_make_pointer(type_make_fn(...))` 会截断 `base` 为 `0` / `TYPE_INT`）。
3. **引用与只读指针标志位碰撞**：`TYPE_REF_FLAG` / `TYPE_MREF_FLAG` / `TYPE_PIMMUT_FLAG` 直接按位 OR 到 `pointee` 上，`type_pointee` 一次性清除全部三位，导致 `ref(mut ref(T))`、`ref(pointer(immut T))` 等嵌套组合丢失内层类别。
4. **类型参数编码狭窄**：`TYPE_PARAM_FLAG` / `TYPE_PARAM_PTR_FLAG` 仅保留 8 位下标，且只能表达单层 `pointer(T_k)`，无法表达 `pointer(pointer(T_k))` 或 `ref(T_k)`。
5. **旁路 `struct_name` 分散**：`ASTNode`、`IrOperand`、`StructDef`、`EnumDef`、`FnSig`、`TypeArg` 均需成对维护 `VarType` 与 `char *struct_name`（及对应数组），易产生漏传与名义类型失配。
6. **耦合面盘点**：全仓 `src/` 仅 **16 个文件约 419 处**引用 `VarType`；除 `src/ast.c` 外，仅 `src/backend/backend_8086.c` 存在 3 处直接按位检测 `t & TYPE_POINTER_FLAG`。L2 自举前端（`compiler/src/codegen_x64.mtm`）使用独立的 `TY_*` 整数 tag 体系，不共享 `src/ast.h`。

## 约束

- `I-01`（管线单向）：`src/types.h` / `src/types.c` 仅依赖基础类型与标准库，不反向依赖 `parser` / `module` / `ir` / `backend`。
- `I-02`（IR 平台无关）：`TypeId` 与 `TypeTable` 不含任何寄存器名、汇编助记符或目标格式字段。
- `I-03`（语义只解析一次）：类型驻留（interning）与名义身份解析在前端/AST 阶段完成，后端仅查询尺寸/对齐/分类，不再做名称反查。
- `I-05` / `NFR-01`（确定性与固定点）：同一输入下 `TypeTable` 分配序列逐字节确定（禁用指针哈希、随机种子或未初始化内存）；`NP-09` 不改对外语言语义与 ABI，L2 12 模块固定点保持不变。
- `I-06`：新增 `tests/limits/` 用例覆盖 >256 种唯一函数指针签名与深层嵌套复合类型；不得删改或弱化既有用例断言。
- `I-10` / `I-11`：本 ADR 获批转为 `Accepted` 后方可开实施卡（`TC-0236` 起）并动源码；落地后同步更新 `docs/06-low-level-design.md` 与 `docs/07-traceability.md`。

## 决策

1. **引入集中式类型池 `src/types.h` + `src/types.c`**：
   - 定义 `typedef uint32_t TypeId;`（固定预留基础类型 ID `0..N`）。
   - 定义 `TypeKind`：`TYK_PRIM`（覆盖现有 `int/char/string/void/bool/i8..i128/u8..u128/f32/f64/byte/usize/isize`）、`TYK_STRUCT`、`TYK_ENUM`、`TYK_POINTER`、`TYK_POINTER_IMMUT`、`TYK_REF`、`TYK_MREF`、`TYK_ARRAY`（预留元素 `TypeId` + 长度）、`TYK_FN`（指向规范化函数签名）、`TYK_PARAM`（泛型类型参数下标，无 8 位限制）、`TYK_CONST`（非结构性只读绑定包装）。
   - `TypeDesc` 为不可变值描述；`TypeTable` 采用确定性开放寻址哈希表（FNV-1a 内容哈希）实现结构去重（interning），相同描述保证返回唯一 `TypeId`。
   - 预留固定槽位映射所有内置基础类型，保证基础类型比较仍为 O(1) 整数相等。
2. **保留对外语言语义与 ABI 零变化**：
   - 本次重构**不新增** `str` / `rune` / `()` / 元组 / `never` / `union`（留给 `NP-10` 与 `NP-14`）。
   - 所有既有类型布局、Win64/SysV/Darwin/8086-rom ABI、诊断文案与符号修饰（mangle）规则保持逐字节不变。
3. **分 3 个可编译、可独立验证的切片推进**：
   - **S1（类型池内核与单元测试）**：新增 `src/types.h` / `src/types.c`，并在 `CMakeLists.txt` 登记；通过独立构造/查询/去重逻辑验证 >256 函数指针签名与深层嵌套 `pointer(ref(mut ref(...)))`。此阶段不改变既有编译器行为。
   - **S2（替换位掩码编码，解除 256 上限与位冲突）**：将 `src/ast.h` / `src/ast.c` 的全部 `TYPE_*_FLAG` 位掩码操作改为委托 `TypeTable`；`src/backend/backend_8086.c` 3 处 `t & TYPE_POINTER_FLAG` 改为 `type_is_pointer(t)`；`fn_sig_register` / `type_make_fn` 不再受 8 位上限截断。`VarType` 过渡期内作为 `TypeId` 的兼容别名。
   - **S3（收敛旁路 `struct_name`）**：在 `ASTNode`、`IrOperand`、`StructDef`、`EnumDef`、`FnSig`、`TypeArg` 中逐步由 `TYK_STRUCT`/`TYK_ENUM` 的 `TypeId` 携带名义身份（名称/注册表索引），按 AST → IR → Backend 顺序清理冗余 `struct_name` 旁路字段，并在 `tests/limits/` 落地回归用例。
4. **明确双前端边界（C11 vs L2）**：
   - `NP-09` 的 S1–S3 聚焦 C11 编译器 `src/` 内部表示重构；L2 自举前端（`compiler/src/codegen_x64.mtm`）保持现状且 12 模块固定点不变。
   - 新增的 `tests/limits/` 超过 256 签名 / 深层嵌套用例若 L2 暂未对齐，须在测试元数据中显式标注原因，或另开后续卡对齐 L2 类型表，不得静默弱化断言。
5. **生命周期与确定性**：
   - `TypeTable` 随单次编译重置（提供 `type_table_reset()` 供多文件/多测试复用，避免状态泄漏）。
   - 哈希碰撞与遍历仅作去重查询，不输出依赖于表容量的遍历顺序；最终 `TypeId` 编号仅由解析与注册顺序决定。

## 备选方案

| 方案 | 结论与理由 |
| --- | --- |
| A. 继续在 32 位 `VarType` 位掩码上扩容（例如把 `sig_id` 扩到 16 位） | **否决**：只能推迟上限，无法解决 `ref`/`mut ref`/`pointer(immut)` 嵌套位碰撞、`pointer(fn(...))` 表达与旁路 `struct_name` 失配，也无法支撑 `NP-10`/`NP-14`。 |
| B. 一步到位把 C11 与 L2 同时重写为 `TypeId` 并一次性删除所有 `struct_name` | **否决**：爆炸半径过大，难以定位回归，且与 L2 自举固定点调试耦合；分 S1→S2→S3 可保证每步全量可编译可回归。 |
| C. 选定方案：C11 新增 `TypeTable` + `TypeId` 并按 S1→S2→S3 切片替换位掩码与旁路 `struct_name`，L2 保持固定点不变 | **采纳**：耦合面明确（16 个文件），S2 即刻消除 256 签名上限与嵌套位冲突，风险可控、回滚清晰。 |

## 后果

- **正面**：彻底消除 256 函数指针签名硬上限、嵌套引用/只读指针标志位碰撞与 8 位指针/类型参数上限；为 `NP-10`（`str`/`rune`）与 `NP-14`（`()`、元组、`never`、`union`）提供干净的扩展点。
- **负面 / 风险**：`TypeTable` 引入一次堆分配池，需在 `reset` 路径确保无泄漏；S3 期间存在新旧字段短暂并存，需严格按切片收口；L2 类型系统暂未同步升级，跨前端限制需在文档与测试中显式标注。
- **测试要求**：S2/S3 收口须运行 `python3 tools/verify.py --force` 全绿；涉及 L2 复验时确认 12 模块固定点一致。

## 复审触发条件

出现以下任一可观测信号时，必须重新评审本 ADR：

1. `TypeTable` 引入导致单文件编译耗时增加 > 20% 或峰值内存增加 > 50%（以同机 Release 构建基准实测为准）。
2. `NP-10`（`str`/`rune`）或 `NP-14`（元组/`union`）需要无法用现有 `TypeKind` 表达的新组合语义。
3. 用户决策将 L2 自举前端也同步迁移至 `TypeId` + `TypeTable`（须另开卡或修订本 ADR 决策 4）。

## 不变量合规检查

- `I-01`（管线单向）：合规，`src/types.{h,c}` 位于底层无反向依赖。
- `I-02`（IR 平台无关）：合规，`TypeId` 不含目标方言。
- `I-03`（语义只解析一次）：合规，类型驻留与解析仅在前端完成。
- `I-04`（无隐式 UB / 安全诊断）：合规，无效 `TypeId` 或越界分配走显式错误路径，不静默截断为 `TYPE_VOID`。
- `I-05`（确定性 / 固定点）：合规，ID 分配仅依赖注册顺序，L2 固定点不变。
- `I-06`（测试契约）：合规，新增极限用例且既有断言零删改。
- `I-07`（文档如实）：合规，本 ADR 已获批准，现状态文档随实施同步。
- `I-08`～`I-09`：合规，不引入第三方依赖，仅用 C11 标准库。
- `I-10`（ADR 先行）：合规，先起草并等待用户批准再动代码。
- `I-11`（追踪一致）：合规，批准与落地时同步更新 `07-traceability.md`。
- `I-12`（平台隔离）：合规，`src/types.{h,c}` 纯平台无关，无 `#ifdef _WIN32`。

## 变更记录

| 版本 | 日期 | 作者 | 说明 |
| --- | --- | --- | --- |
| 0.1 | 2026-12-29 | funnyddq | 首次入库（`Accepted`，2026-12-29 用户批准）：提出 `TypeTable` + `TypeId` S1–S3 切片方案并启动 `TC-0236`（S1+S2） |
