---
card_id: TC-0108
title: 引用类型第二切片——borrow/borrow_mut 创建语法、引用解引用安全边界与重绑定语义（双前端同步）
level: L3
status: Done
owner: funnyddq
created: 2026-12-21
related_fr: [FR-32]
related_adr: [ADR-0033]
related_task: [C5]
---

# TC-0108 引用类型第二切片——`borrow`/`borrow_mut`、引用解引用安全边界与重绑定

## 1. 目标

按 **ADR-0033（Accepted，2026-12-21）** 的决策 8/9/10，在 C11 前端与 L2 自举前端**同步**收口第一切片遗留的三个开放项：**引用创建语法**（`borrow(x)` / `borrow_mut(x)`）、**引用解引用安全边界**（`dereference` 作用于 `ref(T)`/`mut ref(T)` 为安全操作，作用于 `pointer(...)` 仍须 `unsafe`）、**引用重绑定语义**（默认可重赋值，`const` 禁止）。锁步同步（I-05），两端不可拆分，自举固定点 SHA256 一致。

第一切片（TC-0107）已落地 `ref(T)`/`mut ref(T)`/`pointer(immut T)`/`const` 的类型构造器、写透禁止与 cast 纪律；但当时引用**只能**经 `let r: ref(T) = <pointer 表达式>` 隐式降级创建，且 `dereference` 对引用与裸指针**一律**要求 `unsafe`，重绑定语义也未正式裁定。本切片据此补齐。

## 2. 依据（原文引用）

- ADR-0033 决策（原文）：
  8. **引用创建**：新增具名内建 `borrow(x)` / `borrow_mut(x)`，与 `address`/`dereference` 同族（函数调用风格），作为引用创建语法。`borrow(x)` → `ref(T)`（只读引用）；`borrow_mut(x)` → `mut ref(T)`（可变引用）。不复用 `address(x)`（`address` 语义为「取地址」，产出可空、可算术的 `pointer(T)`；`borrow`/`borrow_mut` 语义为「借用」，产出非空、纯借用的引用）。不采用 `ref x` / `ref(x)` 前缀（`ref(` 已被 ADR-0028 冻结为类型构造器符号）。`borrow(x)`/`borrow_mut(x)` 是**安全**操作，不在 ADR-0032 的 `unsafe` 边界内；均要求 `x` 为左值；`borrow_mut(x)` 要求 `x` 为非 `const` 绑定（`const x` 下 `borrow_mut(x)` 报 `compile_error`）。
  9. **解引用**：引用解引用**保持显式 `dereference(r)`，不引入自动解引用**。读 `dereference(r)`；写透 `dereference(r) = x`（仅 `mut ref(T)` 合法）。**`dereference` 作用于 `ref(T)`/`mut ref(T)` 是安全操作**（引用非空、纯借用），不受 ADR-0032 `unsafe` 约束；作用于 `pointer(...)` 仍须 `unsafe`（既有规则不变）。
  10. **重绑定**：引用绑定**默认可重赋值**（`r = other` 允许，改变指向）；`const` 限定符禁止重赋值（`const ref(T)` / `const mut ref(T)` 不可重绑定）。对齐 Rust：引用本身是值，能否改指向由绑定 mutability（matum 的 `const`）决定，与 pointee mutability（`ref`/`mut ref`）正交。

## 3. 变更级别与理由

L3：新增语言内建 + 语义检查边界调整，属语言层变更；ADR-0033 不变量 I-10 明示「L3 变更，ADR 先行」。双前端同步（I-05）强制不可拆分。

## 4. 加载的上下文

- `docs/adr/0033-reference-types.md`（Accepted，决策 8/9/10 为本次唯一事实源）
- `docs/adr/0032-unsafe-boundary.md`（`unsafe` 边界与 `dereference` 检查现状）
- `.ai/task-cards/TC-0107-reference-types.md`（第一切片已落地部分 + 白名单模板 + 偏离项记录）
- `.ai/task-cards/TC-0106-c4-unsafe-boundary.md`（`dereference` unsafe 检查先例）
- `src/parser.c` `parse_primary` 中 `TOK_ADDRESS`/`TOK_DEREFERENCE` 分支（`borrow`/`borrow_mut` 的解析参考）
- `src/ir/irgen.c` `lower_unary`（`address`/`dereference` 发射路径）与 `lower_deref_assign`（写透检查）
- `src/ast.c` 类型谓词 `type_is_ref`/`type_is_mref`/`type_is_pimmut`/`type_is_pointer`/`type_strip_const`
- `compiler/src/codegen_x64.mtm` 的 `loc_tflags`/`glob_tflags`（L2 端 ref/const/pimmut 标志位，第一切片已落地）
- I-03（irgen 一次性语义检查）、I-05（双前端同步）、I-12（后端平台无关）

## 5. 允许改动的文件（白名单）

**C11 前端**：
- `src/lexer.c` / `src/lexer.h` / `src/tokens.c` / `src/tokens.h`（新增 `borrow`/`borrow_mut` 关键字 → `TOK_BORROW`/`TOK_BORROW_MUT`）
- `src/parser.c` / `src/parser.h`（`parse_primary` 新增 `borrow(x)`/`borrow_mut(x)` 一元内建分支，仿 `address`/`dereference`）
- `src/ast.c` / `src/ast.h`（`borrow`/`borrow_mut` 复用 `AST_UNARY`，`expr_type_cx` 返回 `ref(T)`/`mut ref(T)`；如须新增左值判定辅助函数）
- `src/ir/irgen.c` / `src/ir/irgen.h`（`lower_unary` 新增 `borrow`/`borrow_mut` 发射；`dereference` 读/写透的 unsafe 边界按引用/裸指针分家；`borrow_mut` 对 `const` 绑定报错；重绑定语义核对）

**L2 自举前端**：
- `compiler/src/lexer.mtm` / `compiler/src/tokens.mtm`
- `compiler/src/parser.mtm`
- `compiler/src/ast.mtm`
- `compiler/src/codegen_x64.mtm`（L2 无独立 IR 层，语义/检查/降级在此）

**测试**：
- `tests/refs/`（正例 + `compile_error` 负例 + 双前端一致；迁移第一切片 `test_ref_basics.mtm` 的隐式降级写法）

**受控文档**（实现完成后按 `change-control.md` §5 同步）：见 §10。

## 6. 明确禁止

- 不引入 borrow checker / 生命周期 / 借用检查；不做「独占性」检查（ADR-0033 决策 3 暂不强制，next-gen 远期项）。
- 不做「局部逃逸分析」——需另立 ADR，本卡越界即回滚。
- 不引入自动解引用（ADR-0033 决策 9 明示「不自动解引用」）。
- 不改变 `pointer(...)`/`address`/`dereference` 对裸指针的既有 `unsafe` 要求与 ABI。
- 不重命名 `pointer`、不引入切片 `[]T`、不引入后缀解引用 `.*`。
- 不改 IR 指令集、调用约定、后端发射逻辑；`borrow`/`borrow_mut` 复用 `address` 的 `IR_LEA` 降级链路，不新增 IR 指令（I-12）。

## 7. 实现要点

1. `borrow`/`borrow_mut` 关键字：双前端 lexer 各加 token（`borrow_mut` 为单标识符，含下划线，须在关键字表内）。
2. 解析：`parse_primary` 仿 `TOK_ADDRESS`/`TOK_DEREFERENCE` 分支，产出 `ast_new_unary("borrow"/"borrow_mut", expr)`；`expr_type_cx` 对 `borrow(x)` 返回 `type_make_ref(expr_type(x))`、`borrow_mut(x)` 返回 `type_make_mref(expr_type(x))`。
3. 发射（irgen / codegen_x64）：`borrow`/`borrow_mut` 复用 `address` 的 `IR_LEA`/取址路径（`borrow(x)` 输出 `ref(T)`、`borrow_mut(x)` 输出 `mut ref(T)` 类型的地址值），**不新增 IR 指令**。
4. 左值约束：`borrow`/`borrow_mut` 要求 `x` 为左值，至少支持 `address` 同等的左值集合（局部变量 / 全局变量 / 数组元素）；非左值（字面量、算术表达式等）报 `compile_error`，固定文案，双前端一致。struct 字段/`dereference(...)` 结果作为左值的扩展**非本卡必需**，如实现范围冲突则评审时登记为偏离项。
5. `borrow_mut` 的 `const` 绑定检查：操作数绑定为 `const`（`const i32` / `const pointer(T)` 等）时 `borrow_mut(x)` 报 `compile_error`（`borrow(x)` 不受限）。双前端一致。
6. 解引用安全边界（决策 9）：`lower_unary` 的 `dereference` 读分支与 `lower_deref_assign` 写分支，**先把操作数类型算出来再判定**——仅当操作数是裸指针（`pointer(T)` / `pointer(immut T)`，即 `!type_is_ref(t) && !type_is_mref(t)`）时才要求 `unsafe_depth >= 1`；`ref(T)`/`mut ref(T)` 的 `dereference` 不要求 `unsafe`。写透仍受第一切片的只读检查约束（`ref(T)`/`pointer(immut T)` 写透照旧报错）。
7. 重绑定（决策 10）：核对 `lower_assign` 的 `const` 重赋值检查已覆盖 `const ref(T)`/`const mut ref(T)`（`type_is_const(target_vt)` 命中即报 `cannot assign to const variable`）；默认 `ref(T)`/`mut ref(T)` 的 `r = other` 经既有 `IR_STORE` 路径自然可重赋值。**补齐测试**证明两端语义一致，不改既有的 const 检查实现（除非发现缺口）。
8. 诊断文案固定：`borrow`/`borrow_mut` 的非左值、`borrow_mut` 的 const 绑定错误，文案双前端一致（沿用 `文件:行[:列]: error:` 格式）。

## 8. 测试计划（先于实现填写）

**红阶段**：先写 `tests/refs/` 负例（`borrow` 非左值、`borrow_mut` 于 const 绑定、`dereference` 裸指针无 `unsafe`），确认当前编译器**不识别 `borrow`/`borrow_mut`**（词法/语法报错）或对既有 `dereference` 裸指针行为不变，记录失败表现。

**绿阶段**（覆盖决策 8/9/10）：

| 用例 | 断言 |
| --- | --- |
| `let r: ref(i32) = borrow(x);` / `let m: mut ref(i32) = borrow_mut(x);` | 双前端编译通过 |
| `dereference(r)`（`ref(i32)`）无 `unsafe` 块 | 双前端编译通过（安全） |
| `dereference(m)` / `dereference(m) = 99`（`mut ref(i32)`）无 `unsafe` 块 | 双前端编译通过（安全 + 可写透） |
| 重绑定 `let r: ref(i32) = borrow(x); r = borrow(y);` | 双前端编译通过 |
| `dereference(p)`（`pointer(i32)`）无 `unsafe` 块 | `compile_error`，双前端文案一致（既有规则不变） |
| `dereference(q)`（`pointer(immut i32)`）无 `unsafe` 块 | `compile_error`，双前端一致 |
| `borrow(5)` / `borrow(a + b)`（非左值） | `compile_error`，双前端一致 |
| `borrow_mut(c)` 其中 `c: const i32` | `compile_error`，双前端一致 |
| `let r: const ref(i32) = borrow(x); r = borrow(y);` | `compile_error`，双前端一致 |
| `let m: const mut ref(i32) = borrow_mut(x); m = borrow_mut(y);` | `compile_error`，双前端一致 |
| 迁移后 `test_ref_basics.mtm`（`borrow`/`borrow_mut` 替换 `address` + 隐式降级） | 双前端编译通过，行为等价 |

**固定点**：根 `.\bootstrap.ps1 -Mode l2` 模块 SHA256 一致。

## 9. 验收

- [x] `borrow(x)`/`borrow_mut(x)` 双前端落地，正例编译通过
- [x] `dereference` 作用于 `ref(T)`/`mut ref(T)` 无 `unsafe` 即可用，作用于裸指针仍须 `unsafe`，双前端一致
- [x] 重绑定：默认 `ref(T)`/`mut ref(T)` 可重赋值，`const ref(T)`/`const mut ref(T)` 报 `compile_error`，双前端一致
- [x] `borrow` 非左值、`borrow_mut` 于 const 绑定报 `compile_error`，双前端一致
- [x] 第一切片 `tests/refs/` 迁移到 `borrow`/`borrow_mut` 后全量不回归；`pointer`/`address`/`dereference` 既有用例全量不回归
- [x] 根 `bootstrap.ps1` 固定点一致
- [x] 受控文档已 `--bump` 且本卡只升一轮
- [x] 提示音：done

## 10. 需要同步的文档

- [x] `03-requirements.md` FR-32（补充引用创建语法 `borrow`/`borrow_mut`、解引用安全边界、重绑定语义）
- [x] `02-glossary.md`（如术语表需，增补 `borrow`/`borrow_mut` 内建说明）
- [x] `07-traceability.md` FR-32 行（决策 8/9/10 落地状态）
- [x] `design/keywords.md` / `design/design.md` / `design/architecture.md` 增补 `borrow`/`borrow_mut` 内建语法语义与解引用安全边界（移除「开放项待裁定」标注）
- [x] `plan/os-language-plan.md` C5 行（「三个开放项待裁定」→「已裁定，第二切片实现中/已交付」）
- [x] `plan/status.md` 记录进度

## 11. 实际改动 / 偏离项（完成后填写）

### 实际改动

- C11 前端：`src/tokens.h`/`src/tokens.c`/`src/lexer.c` 新增 `borrow`/`borrow_mut` 关键字（`TOK_BORROW`/`TOK_BORROW_MUT`）；`src/parser.c` `parse_primary` 新增 `borrow(x)`/`borrow_mut(x)` 一元内建分支（仿 `address`/`dereference`）；`src/ast.c`/`src/ast.h` `expr_type_cx` 对 `borrow`/`borrow_mut` 返回 `ref(T)`/`mut ref(T)`；`src/ir/irgen.c` `lower_unary` 复用 `address` 的 `IR_LEA` 发射路径（不新增 IR 指令），`dereference` 读/写分支按引用 vs 裸指针分家 `unsafe` 边界，`borrow_mut` 对 `const` 绑定报错，重绑定经既有 `const` 重赋值检查覆盖。
- L2 自举前端：`compiler/src/tokens.mtm`/`lexer.mtm` 新增 `borrow`/`borrow_mut` 关键字；`compiler/src/parser.mtm` 新增一元解析分支；`compiler/src/codegen_x64.mtm` 同步落地语义/发射/unsafe 边界（无独立 IR 层）。
- 测试：`tests/refs/` 迁移第一切片 `test_ref_basics` 到 `borrow`/`borrow_mut` 并新增引用创建/解引用安全边界/重绑定正反例共 7 条，套件 8→15 条；`.\test.ps1 -NoReport` 全量 447/447；根 `bootstrap.ps1 -NoClean` 固定点 `14553AE1…8DD047`（与 TC-0107 一致），`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致。
- 受控文档升版（`--bump`，各 +0.1）：`02-glossary.md` 0.7→0.8、`03-requirements.md` 0.21→0.22、`07-traceability.md` 0.45→0.46、`design/keywords.md` 0.4→0.5、`design/design.md` 0.2→0.3、`design/architecture.md` 0.4→0.5、`plan/os-language-plan.md` 0.6→0.7、`plan/status.md` 0.121→0.122。

### 偏离项

无。
