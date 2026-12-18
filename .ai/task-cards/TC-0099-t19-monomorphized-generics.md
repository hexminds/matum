# TC-0099 T-19 单态化泛型（`type` 参数化类型别名 + 泛型函数 + `__T<hash>` 符号名编码，双前端同步）

| 字段 | 值 |
| --- | --- |
| card_id | TC-0099 |
| title | T-19 单态化泛型（`type` 参数化类型别名 + 泛型函数 + `__T<hash>` 符号名编码，双前端同步） |
| level | L2 |
| status | Confirmed |
| owner | funnyddq |
| created | 2026-12-18 |
| related_fr | FR-31 |
| related_adr | ADR-0028 |
| related_task | T-19 |

## 1. 目标

按 **ADR-0028（Accepted，2026-12-18）** 的七项决策，在 C11 前端与 L2 自举前端**同步**落地单态化泛型：`type` 参数化类型别名、泛型函数、方括号类型实参、`irgen` 阶段单态化展开、`__T<hash>` 实例符号名编码。**锁步同步（I-05）**，两端不可拆分，自举固定点必须保持 12 模块 SHA256 一致。

## 2. 依据

- FR-31（原文）：`type` 参数化类型别名（`type Vec[T] = struct { ... }`）与泛型函数（`fn id[T](x: T) -> T`）；类型实参用方括号（`Vec[i32]`）仅限类型位置，值位置无 turbofish（实参推断或局部标注）；`irgen` 阶段单态化展开，实例符号 `__T<hash>`（类型实参规范串 FNV-1a 32 位、8 位小写十六进制），确定性、无 RTTI、零运行期分配。
- ADR-0028 决策（1–7）：
  1. `type` 关键字引入：`type Vec[T] = struct { ... }`（参数化）与 `type Name = <type-expr>`（无参退化）。
  2. 泛型函数：`fn name[T](...) -> R`。
  3. 方括号类型实参仅限类型位置；值位置无 turbofish，实参从实参推断或局部标注 `let v: Vec[i32]`。
  4. `irgen` 阶段单态化展开，发射阶段只见完全实例化的具体类型。
  5. 跨模块实例去重与 `.mtmi` 跨模块内联为**后续项**（本卡不做）。
  6. 实例符号 `__T<hash>`：类型实参规范串（各实参规范名以 `,` 连接）的 FNV-1a 32 位、8 位小写十六进制，确定、无路径、无时间戳。
  7. 不引入 RTTI、虚表、动态分发、trait、const 泛型、生命周期、可变参数泛型；无参 `type` 别名不新增名字改编。

## 3. 变更级别与理由

L2（语言行为 + 命名规则，属 LLD §2「需 ADR」）；ADR-0028 已 `Accepted`，授权充分。双前端同步（I-05）强制不可拆分。

## 4. 加载的上下文

- `documents/adr/0028-monomorphized-generics.md`（v0.2，Accepted）
- `documents/03-requirements.md` §3 FR-31
- `documents/05-high-level-design.md` §3 双前端对照、§4 irgen 数据流
- `documents/06-low-level-design.md` §5 命名与符号契约
- `documents/07-traceability.md` FR-31 行
- `documents/plan/roadmap.md` T-19
- `.ai/task-cards/TC-0097-t19c-restricted-function-pointers.md`、`TC-0098-t19d-heap-hook-contract.md`（双前端同步与固定点复验先例）

## 5. 允许改动的文件（白名单）

**C11 前端**：
- `src/lexer.c` / `src/lexer.h` / `src/tokens.c` / `src/tokens.h`（`type` 关键字 token）
- `src/parser.c` / `src/parser.h`（`type` 声明、类型参数 `[T]`、类型实参 `Vec[i32]`）
- `src/ast.c` / `src/ast.h`（参数化类型/泛型函数 AST 节点）
- `src/codegen.c` / `src/codegen.h`、`src/ir/irgen.c` / `src/ir/irgen.h`、`src/ir/ir.c` / `src/ir/ir.h`（单态化展开 + 实例符号）
- `src/module.c` / `src/module.h`（符号名 `__T<hash>` 编码）
- `src/backend/*`（如需实例符号发射）

**L2 自举前端**：
- `compiler/src/lexer.mtm` / `compiler/src/tokens.mtm`
- `compiler/src/parser.mtm` / `compiler/src/ast.mtm`
- `compiler/src/codegen_x64.mtm`

**测试**：
- `tests/generics/`（新建，正例 + `compile_error` 负例 + 跨模块实例符号确定性 + 双前端）

**受控文档**（实现完成后按 `change-control.md` §5 同步）：`03-requirements.md`、`05-high-level-design.md`、`06-low-level-design.md`、`07-traceability.md`、`plan/roadmap.md`、`plan/status.md`。

## 6. 明确禁止

- 不引入 RTTI、虚表、动态分发、trait/接口、const 泛型、生命周期、可变参数泛型、泛型 enum/class。
- 不引入 turbofish（值位置 `::<>` 语法）。
- 不改既有非泛型符号的名字改编；无参 `type` 别名不新增 `__T` 后缀。
- 不实现跨模块实例去重与 `.mtmi` 跨模块内联（ADR-0028 决策 5 明确为后续项）。
- 不触碰 `tests/freestanding/`、`tests/os_primitives/`、`tests/x64_os/` 等无关套件；不新增 16 位分配器。

## 7. 实现要点

1. `type` 关键字：lexer 新增 token，parser 新增顶层声明；`type Vec[T] = struct { ... }` 与无参 `type Name = <type-expr>` 两条语法。
2. 泛型函数 `fn id[T](x: T) -> T`：类型参数作用域限于声明体与签名。
3. 类型实参 `Vec[i32]` 仅限类型位置；值位置实参从实参推断，推断失败或需显式时用局部标注 `let v: Vec[i32]`。
4. 单态化在 `irgen` 阶段完成：每次不同规范类型实参生成独立实例；发射阶段只见具体类型。
5. 实例符号 `core__id__T<8hex>`：`<8hex>` = FNV-1a 32 位（类型实参规范串，各实参规范名以 `,` 连接）的 8 位小写十六进制；确定、无路径、无时间戳。
6. 诊断：类型实参个数不匹配、类型实参不满足约束、实参无法推断、turbofish 位置非法——固定文案，双前端一致。
7. L2 自举前端同步：语法/语义/符号名/诊断逐项对齐，根 `bootstrap.ps1` 固定点复验。

## 8. 测试计划（TDD）

**红阶段**：先写 `tests/generics/` 用例（C11 侧），确认当前编译器报「未知声明/语法错误」或等价失败。

**绿阶段**：C11 与 L2 双前端同步落地后：

| 用例 | 断言 |
| --- | --- |
| `type Vec[T] = struct { ptr: pointer(T); len: i32; }` + `Vec[i32]` 与 `Vec[u8]` 各自实例 | 双前端编译通过，各自实例字段类型正确 |
| 泛型函数实参推断（`id(42)`）与显式标注（`let v: Vec[i32]`） | 双前端编译通过 |
| 跨模块实例符号确定性 | 同规范类型实参在两次编译产出的实例符号 `__T<8hex>` 一致 |
| `compile_error`：类型实参个数不匹配 | 双前端一致报错 |
| `compile_error`：实参无法推断 | 双前端一致报错 |
| `compile_error`：turbofish 位置非法 | 双前端一致报错 |

**固定点**：根 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块 SHA256 一致。

## 9. 验收

- [ ] `type` 关键字与参数化类型别名双前端落地，`Vec[i32]`/`Vec[u8]` 各自实例通过
- [ ] 泛型函数 `fn id[T](x: T) -> T` 实参推断与显式标注双前端通过
- [ ] 实例符号 `__T<8hex>` 确定性（无路径、无时间戳）经跨模块用例验证
- [ ] `compile_error` 负例（类型实参不匹配 / 实参无法推断 / turbofish 非法）双前端一致
- [ ] 根 `bootstrap.ps1` 固定点 12 模块一致
- [ ] 全量 `.\test.ps1 -NoReport` 全绿（含既有 398 条 + `tests/generics/` 新增）

## 10. 需要同步的文档

实现完成后：`07-traceability.md` FR-31 行（「缺口」→ 已交付）、`06-low-level-design.md` §5（若细化）、`plan/roadmap.md` T-19、`plan/status.md` §7（新增变更记录条目）。

## 11. 实际改动/偏离项

待实现（本卡为 ADR-0028 接受后的授权边界，实现未启动）。
