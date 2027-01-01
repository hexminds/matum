---
task_id: TC-0279
title: ADR-0065 S2：单引号 rune 字面量编译期码点校验与 String::as_str() / core.memory 桥接
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T14:12:00+08:00
related_adrs: [ADR-0065, ADR-0057, ADR-0060]
related_reqs: [NP-10]
---

# TC-0279：`ADR-0065` S2 — 单引号 `rune` 字面量与 `String::as_str()` / `core.memory` 桥接

## 1. 目标与边界

按已批准的 [ADR-0065](../../docs/adr/0065-zero-heap-str-and-rune.md) 落地 **S2**（双前端锁步 `I-05`）：
- 双前端新增单引号 `rune` 字符字面量（如 `'a'`、`'\n'`、`'\r'`、`'\t'`、`'\0'`、`'\''`、`'\\'`、`'\u{4E2D}'`、`'\u{1F600}'` 及单标量原始 UTF-8 字符），类型为 `rune`（`TYPE_RUNE` / `TY_RUNE()`）。
- 编译期严格校验 Unicode 标量值：拒绝空字面量 `''`、未闭合字面量、多标量 `'ab'`、非法转义/非法 `\u{...}`、非法 UTF-8 字节序列、代理区 `U+D800..=U+DFFF` 与越界 `> U+10FFFF`，统一输出逐字一致诊断：`invalid unicode scalar value in rune literal`。
- 支持 `String::as_str()`（零拷贝、零堆分配的方法调用 `s.as_str(): str`），衔接既有 `core.memory` 零堆 UTF-8 API（`is_valid_scalar`、`utf8_char_len`、`utf8_decode_next`、`utf8_encode_rune`、`str_len_chars`、`str_slice_checked`）。
- **不在本卡范围**：废弃 `String` / `char`；修改 `core.memory` 既有 `Str` 结构体 API 签名。

## 2. 五要素设计方案

### 2.1 改动点与文件白名单

- **C11 前端**：
  - `src/tokens.h`、`src/tokens.c`：新增 `TOK_RUNE_LIT`。
  - `src/lexer.c`：识别单引号 `'`，实现 `read_rune_literal()`（支持转义 `\n`/`\r`/`\t`/`\0`/`\\`/`\'`/`\"`/`\u{HEX}` 与严格 RFC 3629 UTF-8 单标量解码；非法均报 `invalid unicode scalar value in rune literal` 并返回 `TOK_ILLEGAL`）。
  - `src/ast.h`、`src/ast.c`：新增 `AST_RUNE`。
  - `src/parser.c`：`parse_primary()` 处理 `TOK_RUNE_LIT` → `AST_RUNE`（`int_val` 存 32 位码点，`var_type = TYPE_RUNE`）。
  - `src/ir/irgen.c`：
    - `expr_type_cx` 返回 `AST_RUNE` → `TYPE_RUNE`、`s.as_str()`（`s: String`）→ `TYPE_STR`；
    - `emit_expr` 发射 `AST_RUNE` 无符号 32 位立即数（`ir_imm(..., TYPE_RUNE)`）及 `s.as_str()` 零拷贝视图透传；
    - `as_str()` 无参调用校验。
- **L2 自举前端**：
  - `compiler/src/tokens.mtm`：新增 `TK_RUNE_LIT() = 46`。
  - `compiler/src/lexer.mtm`：识别单引号 `'`，实现严格单标量校验与 `invalid unicode scalar value in rune literal` 诊断。
  - `compiler/src/ast.mtm`：新增 `AST_RUNE() = 48`。
  - `compiler/src/parser.mtm`：处理 `TK_RUNE_LIT()` → `AST_RUNE()`。
  - `compiler/src/codegen_x64.mtm`：新增 `decode_rune_lit()`、`expr_type_tag` / `emit_expr` 对 `AST_RUNE()` 与 `String::as_str()` 的支持。
- **测试**：
  - 扩充 `tests/utf8_types/`：新增 `rune` 字面量正例（ASCII、转义、`\u{4E2D}`、`\u{1F600}`、`==`/`!=`、与 `core.memory` UTF-8 辅助函数协作）、`String::as_str()` 正例，以及 5 类 `compile_error` 负例（空字面量、多标量、代理区 `U+D800`、越界 `U+110000`、未闭合）。

### 2.2 技术取向

- **词法期严格解码与校验**：单引号字面量在 lexer 阶段完成转义与 UTF-8 解码并校验标量范围（`0..=0xD7FF` 或 `0xE000..=0x10FFFF`），确保非法字面量在双前端产出完全一致的 `invalid unicode scalar value in rune literal` 错误且不进入后续阶段。
- **零成本 `String::as_str()`**：复用既有 `{ptr, len}` 胖指针布局（C11）与 NUL 结尾指针约定（L2），不发生任何堆分配或字节拷贝。

### 2.3 兼容性与影响面

- 全仓既有源码/测试无单引号字面量用法，**零破坏兼容**。
- `core.memory` 现有 `Str` 结构体签名保持不变，存量 `tests/memory/` 与 `tests/freestanding/` 零回归。

### 2.4 被否决方案及理由

- **被否决方案**：将单引号 `'a'` 解析为 `char`（`i8`）而不是 `rune`。
  - **理由**：与 `ADR-0065` 决策 1 冲突（`char` 仅是 `i8` 别名，无法承载非 ASCII Unicode 标量值）。
- **被否决方案**：本卡直接把 `core.memory` 的所有 `Str` 参数替换为原生 `str`。
  - **理由**：`core.memory` 内部使用 `Str` 结构体存 `{ptr, length}` 且被 `tests/memory/` 与 `tests/freestanding/` 直接断言，直接替换属于破坏性迁移，超出 S2 最小范围。

### 2.5 验证方式与期望值来源

- **正例期望**：
  - `let a: rune = 'a';` → `cast(u32, a) == 97`；`'\n'` → `10`；`'\u{4E2D}'` → `20013`；`'\u{1F600}'` → `128512`；`'中'` → `20013`；
  - `let s: String = "hello"; let v: str = s.as_str(); v.len` → `5`；
  - `rune` 码点通过 `cast(u32, r)` 传给 `core.memory::is_valid_scalar` / `utf8_char_len` 返回 `1` / `3`。
- **负例期望（双前端逐字一致）**：
  - `''` / `'ab'` / `'\u{D800}'` / `'\u{110000}'` / `'a` → `invalid unicode scalar value in rune literal`。
- **终验收口**：`python tools/verify.py --bootstrap`（退出码 `0`，文档/格式化/C11 全量/L2 13 模块固定点/L2 全量 0 Failed）。

## 3. 验收标准

- [x] `tests/utf8_types/` 新增 S2 用例在 C11 与 L2 双前端全绿（C11 `18/18`，L2 `18/18`）。
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（`394.85s`）：
  - 7/7 静态门禁通过（`check_docs`、`doc_version`、`gen_ai_index`、`check_context_budget`、`docs_site_selftest`、`docs_site`、`clang_format`）。
  - C11（release）：55 suites | `1074/1074 passed` | `0 failed`。
  - L2 13 模块二进制固定点：`l2_stage2.exe == l2_stage3.exe`（SHA256 `1D704041CE0555FB5D8C6817EFBDD9998187D194F4593008484732122F58FA36`）。
  - L2（`l2_stage3.exe`）：55 suites | `831/831 passed` | `0 failed`。
