# TC-0099 T-19 单态化泛型（`type` 参数化类型别名 + 泛型函数 + `__T<hash>` 符号名编码，双前端同步）

| 字段 | 值 |
| --- | --- |
| card_id | TC-0099 |
| title | T-19 单态化泛型（`type` 参数化类型别名 + 泛型函数 + `__T<hash>` 符号名编码，双前端同步） |
| level | L2 |
| status | Completed |
| owner | funnyddq |
| created | 2026-12-18 |
| completed | 2026-12-19T11:05:28+08:00 |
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

- [x] `type` 关键字与参数化类型别名双前端落地，`Vec[i32]`/`Vec[u8]` 各自实例通过（`test_generic_alias`：Pair[i32]=8 / Pair[i64]=16、无参别名 IntPair=8，双前端一致）
- [x] 泛型函数 `fn id[T](x: T) -> T` 实参推断与显式标注双前端通过（`test_generic_id`、`test_generic_box`）
- [x] 实例符号 `__T<8hex>` 确定性（无路径、无时间戳）：C11 `generic_mangled_name()` 与 L2 `mono_mangle_token()` 共用规范串 + FNV-1a 32 位；L2 固定点两次编译实例名逐字节一致（**TC-0101 已补直接覆盖**：`test_generic_symbol_a/b` 以 `asm_expect` 断言 `id__Tcaa7f4a5` 在两个独立编译单元、各两次不同临时产物路径编译中均出现且符号集合一致）
- [x] `compile_error` 负例双前端一致：`err_type_arg_count`（type argument count mismatch）、`err_unknown_type`（unknown type in type arguments）、`err_turbofish`（turbofish syntax）；**TC-0101 已补 `err_infer_type_arg`**（`cannot infer type arguments for generic function`，C11 与 L2 双前端一致）
- [x] 根 `bootstrap.ps1` 固定点 12 模块一致（`l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`）
- [x] 全量 `.\verify.ps1` 全绿（**404/404 `VERIFY OK`**，既有 398 + `tests/generics/` 6 条，C11 与 L2 各跑一遍）

## 10. 需要同步的文档

实现完成后：`07-traceability.md` FR-31 行（「缺口」→ 已交付）、`06-low-level-design.md` §5（若细化）、`plan/roadmap.md` T-19、`plan/status.md` §7（新增变更记录条目）。

## 11. 实际改动/偏离项

**C11 前端**（已入库 `11aa4db`）：`type` 关键字、参数化类型别名与泛型函数解析、类型实参方括号语法、`ast_clone_subst()`/`generic_mangled_name()` 克隆替换与 FNV-1a 名字改编、`irgen` 阶段单态化展开与实例排队。

**L2 自举前端**（本轮实现，未入库）：
- `compiler/src/ast.mtm`：`AstNode` 加泛型元数据 `gen_role`（0 无 / 1 类型模板 / 2 使用点带实参 / 3 泛型函数 / 4 无参别名 / 5 模板内类型参数引用）、`gen_tok_first`、`gen_tok_count`、`gen_body`；`ast_new()` 默认值初始化。
- `compiler/src/lexer.mtm`：新增 `tok_append()`，把合成 mangled 名 token 追加到 TokenList。
- `compiler/src/parser.mtm`：类型参数作用域栈 `tp_push/tp_pop/tp_find`；`parse_type_decl()` 解析 `type Name[T] = struct {...}` 与无参别名；`parse_struct_decl()` 支持匿名 struct body；`parse_type_into()` 识别模板内参数引用与方括号类型实参；`parse_func_or_extern()` 解析泛型函数 `[T]`；值位置 turbofish 固定文案诊断。**类型实参区间存 `gen_tok_first`/`gen_body` 而非 `a/b`**——VAR_DECL 解析完成后会把 `a` 覆盖为初值表达式，早期用 `a/b` 导致 `let b: Box[i32]` 误报实参个数不匹配。
- `compiler/src/codegen_x64.mtm`：新增发射前的单态化 pass。基础设施：扩展源码缓冲（原 token 偏移不变，合成名写尾区，避免 realloc 使 `cg.src` 失效）、FNV-1a、规范串归一、类型别名模板注册表。主 pass：收集模板 → 实例化 `gen_role=2` 使用点（校验实参个数、unknown type、生成 `base__T%08x`、克隆模板 struct 替换 `gen_role=5` 字段并 `register_struct`）→ 无参别名使用点改写。`emit_unit_mod` 中 `mono_expand()` 仅在存在泛型节点时激活，无泛型时返回原 src，固定点零影响。

**关键修复**：stage1（C11 编译 L2 源码）泛型 6/6 通过，但 stage2/stage3（L2 自举编译）`test_generic_alias` 失败（`size_of(Pair[i32])` 得 16 而非 8）——根因是 C11 与 L2 后端对局部数组经 `dereference(arr + k)` 的指针缩放语义不一致。把新增代码中 20 处局部数组指针运算改为 `arr[k]` 方括号索引后，两后端一致（现有 `register_struct()` 亦用方括号）。

**偏离项**（均在 ADR-0028 授权范围内，不扩范围）：
1. ~~`tests/generics/` 采用 3 正例 + 3 负例（共 6 条），未单列「跨模块实例符号确定性」与「实参无法推断」专例~~ —— **已由 TC-0101 消除**：新增 `test_generic_symbol_a/b`（`asm_expect` 断言 `id__Tcaa7f4a5`）与 `err_infer_type_arg`（`cannot infer type arguments for generic function`），并补齐 L2 泛型函数单态化；`tests/generics/` 9 条双前端各 9/9。
2. L2 单态化 pass 位于 `codegen_x64.mtm` 发射前（L2 无独立 IR 层），与 C11 的 `irgen` 阶段等价；双前端锁步判定以「语言行为 + 实例符号名 + 诊断文案一致」为准。
3. 跨模块实例去重与 `.mtmi` 内联仍为后续项（ADR-0028 决策 5），本卡未实现。

**验证**：C11 泛型 6/6、L2 stage3 泛型 6/6、双前端全量 404/404 `VERIFY OK`、L2 固定点 12 模块一致。**未执行 `git commit`**（待用户授权）。
