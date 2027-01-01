---
task_id: TC-0278
title: ADR-0065 S1：原生 str / rune 类型内核、零堆字面量与双前端语义护栏
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T13:37:00+08:00
related_adrs: [ADR-0065, ADR-0057, ADR-0060]
related_reqs: [NP-10]
---

# TC-0278：`ADR-0065` S1 — 原生 `str` / `rune` 类型内核、零堆字面量与双前端语义护栏

## 1. 目标与边界

按已批准的 [ADR-0065](../../docs/adr/0065-zero-heap-str-and-rune.md) 落地 **S1**（双前端锁步 `I-05`）：
- 新增原生类型 `str`（`TYPE_STR = 22`，16B `{ ptr: pointer(immut u8), len: usize }` 不可变零堆借用视图）与 `rune`（`TYPE_RUNE = 23`，4B 无符号 Unicode 标量值）。
- 双前端新增关键字 `str` 与 `rune`（已核实全仓 `src/lib/*.mtm`、`compiler/src/*.mtm`、`tests/**/*.mtm` 无小写标识符冲突）。
- 实现字符串字面量双轨兼容：`--target=x64-freestanding` 下默认可作为零堆 `.rdata` `str`；`hosted` 下显式期望 `str` 时产出零堆 `.rdata` `str`，无标注或期望 `String` 时保持 `ADR-0008` 行为。
- `str` 接入 M3c B1/XOR/R1 非逃逸保护，并落地 S1 全部隐式转换禁令、不可变与下标禁令诊断（双前端逐字一致）。
- **不在本卡范围**：单引号 `rune` 字面量 `'...'` 与 `String::as_str()` / `core.memory` 桥接（归 S2）；废弃存量 `String` 或 `char`。

## 2. 五要素设计方案

### 2.1 改动点与文件白名单

- **C11 前端与后端**：
  - `src/ast.h`：`enum` 追加 `TYPE_STR = 22`、`TYPE_RUNE = 23`。
  - `src/tokens.h`、`src/lexer.c`：新增 `TOK_STR`、`TOK_RUNE`。
  - `src/parser.c`：类型位置支持 `str` 与 `rune`；`str` 字面量解析复用 `AST_STRING`。
  - `src/ir/irgen.c`：
    - `str` 大小 16B/对齐 8B（复用胖指针 `{ptr, len}` 通道，但类型独立于 `TYPE_STRING`）；`rune` 大小 4B/对齐 4B（无符号 32 位表示）；
    - `str.len` 字段/属性返回 `usize` 字节长度；
    - 隐式转换检查：拦截 `str` ↔ `String`、`rune` ↔ 整数/`char`；
    - 禁止修改 `str` 与直接下标 `s[i]`；
    - `str` 接入现有 M3c `is_builtin_view_type` / B1（禁入 struct 字段与全局）/ XOR / R1（无引用/视图形参禁返 `str`）。
  - `src/backend/x64_common.c`、`src/backend/x64_ir.c`、`src/backend/backend_8086.c`：补齐 `TYPE_STR`（同 `TYPE_STRING` 16B ABI 传递）与 `TYPE_RUNE`（同 `TYPE_U32` 4B 传递）；`8086-rom` 对 `str`/`rune` 显式拒绝。
- **L2 自举前端**：
  - `compiler/src/tokens.mtm`、`compiler/src/lexer.mtm`、`compiler/src/parser.mtm`、`compiler/src/sema_mem.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/backend_8086.mtm`：对齐 `TOK_STR`/`TOK_RUNE`、`TY_STR()`/`TY_RUNE()`、零堆 `str` 字面量、`.len`、B1/XOR/R1 与全部诊断文案。
- **测试**：
  - 新增 `tests/utf8_types/` 套件（`meta.json`、`test.py` 及正/边/负例与 `x64-freestanding` 零堆符号断言）。

### 2.2 技术取向

- **复用既有胖指针与 32 位标量通道**：`str` 在 `x64_ir` 后端走与 `String` 同构的 `{ptr, len}` 16B 传递/返回（仅从只读 `.rdata` 初始化，**绝不发射** `malloc`/`realloc`/`free`）；`rune` 走无符号 4B 整数通道，但在前端 `TypeId` 层与 `i32`/`u32`/`char`/`i8`/`u8` 严格名义隔离。
- **复用 M3c 视图保护**：将 `TYPE_STR` / `TY_STR()` 直接纳入既有非逃逸视图判定谓词，复用既有 M3c B1 诊断 `reference type cannot be stored in struct field '<field>'` / `reference type cannot be used in global variable '<name>'` 与 R1 检查。

### 2.3 兼容性与影响面

- 存量 1052 条 C11 用例与 L2 套件在 `hosted` 模式下默认 `"..."` 仍为 `String`，**零破坏兼容 `ADR-0008`**。
- 全仓小写 `str` / `rune` 无标识符冲突（仅 `codegen_x64.mtm:4802` 字符串字面量 `"str"`）。
- `x64-freestanding` 下字面量直接作为 `str` 使用且零堆符号引用，兼容既有 `pointer(u8)` 写法。

### 2.4 被否决方案及理由

- **被否决方案**：在 S1 中直接把 `hosted` 下所有未标注 `"..."` 字面量切换为 `str`。
  - **理由**：会立即破坏大量依赖 `let s = "abc";` 为 `String` 的存量代码与测试，违背渐进演进与 `ADR-0065` 决策 2。
- **被否决方案**：给 `str` 提供 `s[i]` 直接下标返回字节或 `rune`。
  - **理由**：UTF-8 变长编码下按字符下标为 O(n)，易与字节下标混淆，违背 `ADR-0065` 决策 1。

### 2.5 验证方式与期望值来源

- **TDD**：先建 `tests/utf8_types/` 并确认红阶段失败，再双前端实现转绿。
- **正例期望**：
  - `hosted` 下 `let s: str = "hello"; return s.len;` → `5`；
  - `str` 参数/返回值（绑定输入 `str`）→ 正常返回；
  - `rune` 参数比较（`==`/`!=`）→ 返回预期值；
  - `x64-freestanding` 下编译含 `str` 字面量模块，断言产物汇编**不含** `malloc`/`realloc`/`free`。
- **负例期望（双前端逐字一致）**：
  - `cannot implicitly convert 'str' to 'String'`
  - `cannot implicitly convert 'String' to 'str'`
  - `cannot implicitly convert 'rune' to integer type`
  - `cannot implicitly convert integer type to 'rune'`
  - `str is immutable and cannot be mutated`
  - `str does not support direct indexing; use byte/utf8 helpers`
  - `reference type cannot be stored in struct field '<field>'`
  - `reference type cannot be used in global variable '<name>'`
- **终验收口**：`python tools/verify.py --bootstrap`（退出码 `0`，文档/格式化/C11 全量/L2 13 模块固定点/L2 全量 0 Failed）。

## 3. 验收标准

- [x] `tests/utf8_types/` 在 C11 与 L2 双前端全绿（C11 `11/11`，L2 `11/11`）。
- [x] `x64-freestanding` 产物不含 `malloc`/`realloc`/`free`。
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（C11 `1067/1067`，L2 13 模块二进制固定点 `C0338537FCAC89D552ADAD4C7CEDE3B0D2665A317555E1F0EC685E64FE85BA6D`，L2 `824/824`，0 Failed）。
- [ ] 对应 `docs/03-requirements.md` / `docs/06-low-level-design.md` / `docs/07-traceability.md` 留待 S2 完成或单独文档收口卡同步。

## 4. 备注（与 ADR-0065 草案文案对齐说明）

- `str` 逃逸诊断复用既有 M3c B1 文案：`reference type cannot be stored in struct field '<field>'` 与 `reference type cannot be used in global variable '<name>'`。
- `L2` 中 `AST_STRING()` 返回 NUL 结尾只读字面量地址，故 `str.len` 在 L2 内联发射零堆 NUL 扫描循环。
