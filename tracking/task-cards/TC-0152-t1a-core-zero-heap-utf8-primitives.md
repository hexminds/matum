---
card_id: TC-0152
title: T1a：core.memory 零堆 UTF-8 原语集（标量负载部分）
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-33, FR-34]
related_adr: [ADR-0030, ADR-0032, ADR-0033, ADR-0038]
related_task: [T-16]
---

# TC-0152 T1a：core.memory 零堆 UTF-8 原语集（标量负载部分）

## 目标

承接用户 2026-12-25「继续开发」与 `docs/plan/type-system-and-utf8-plan.md` T1：
把严格 UTF-8 校验从 `alloc.buffer` 下沉到 `core.memory`（无堆、无 OS），并在
`src/lib/memory.mtm` 补齐零堆 UTF-8 原语：标量合法性、字符边界、严格/有损解码、
编码与字节长度、按视图的字符计数与查找/比较。所有新 API 只返回标量（`bool` /
`usize` / `u32` / `isize` / `Result(标量, StringError)`），**不引入堆分配**；在
`--target=x64-freestanding` 下显式携带 `core.mtm` + `memory.mtm` 编译后产物汇编
不得出现 `malloc` / `realloc` / `free` 引用。

**本卡不做（T1b，留给 T0 聚合负载之后）**：`str_slice_checked(s, start, end):
Result(Str, StringError)` 与任何返回 `Str` 的 `Result`——当前语言拒绝 `struct` 作为
带负载枚举的负载类型（`err_payload_illegal_type` / 聚合负载绑定与 `?` 未开放，属
计划 T0 ①）。本卡不引入返回 `Str` 的替代签名，避免后续换 API。

## 依据（原文引用）

- **计划 T1**（`docs/plan/type-system-and-utf8-plan.md` §4.3 / §5）：
  - 「T1：将 `utf8_validate` 逻辑下沉至 `core`（消除对 `alloc.buffer` 的依赖）；
    补齐 `is_char_boundary`、`utf8_decode_next`、`utf8_decode_lossy_next`、
    `utf8_encode_rune`、`str_len_chars` 及检索/比较」；
  - 验收：「在 `--target=x64-freestanding` 下无 `malloc`/`realloc`/`free` 引用；
    覆盖过长编码、代理项、超 `U+10FFFF`、截断、中文/Emoji 4 字节序列测试」；
  - 不变量（§4.2）：严格 UTF-8（拒绝过长编码、代理区、`> U+10FFFF`、截断与孤立
    续字节）；`core` 层禁止 `malloc`/`realloc`/`free`。
- **ADR-0030**（Accepted）：`core` 层无堆、无 OS；`alloc` 层依赖堆钩子。
- **ADR-0032**（Accepted）：裸指针解引用须在 `unsafe` 函数/块内；`Str` 是借用
  裸指针视图，因此读字节的 API 一律标 `unsafe`（计划表中的简写签名按此补齐）。
- **ADR-0038 / ADR-0039**：`Result(T,E)` + `match` 当前只支持标量负载；本卡所有
  `Result` 的 `T` 均为标量（`usize` / `u32`）。
- **FR-33 / FR-34**：`core` 保持无堆；错误返回走 `Result(T, StringError)` 枚举。

## 变更级别与理由

**L2**：在 `src/lib/memory.mtm` 新增公共导出函数、`src/lib/buffer.mtm` 移除同源
实现并改由 `memory` 导入，新增两个 memory 套件用例与一条 freestanding 无堆守卫
用例；不改语言语法、IR 契约、不变量实现方式与编译器 C11/L2 源码，不需要新 ADR
（在 ADR-0030 / 0032 既有决策内）。受控文档同步升版（计划 / 设计 / 实现 / 追踪）。

## 加载的上下文

- [x] AGENTS.md、docs/01-charter.md、docs/03-requirements.md（FR-33 / FR-34）
- [x] docs/plan/type-system-and-utf8-plan.md §4～§5
- [x] docs/adr/0030-three-tier-stdlib.md、0032-unsafe-boundary.md、0033-reference-types.md
- [x] docs/design/memory.md、docs/implementation/memory-implementation.md
- [x] src/lib/core.mtm、src/lib/memory.mtm、src/lib/buffer.mtm
- [x] tests/memory/test.ps1、tests/memory/test_*.mtm、tests/freestanding/test.py

## 允许改动的文件（白名单）

- `src/lib/memory.mtm`、`src/lib/buffer.mtm`
- `tests/memory/**`、`tests/freestanding/test.py`
- `docs/plan/type-system-and-utf8-plan.md`、`docs/design/memory.md`、
  `docs/implementation/memory-implementation.md`、`docs/07-traceability.md`
- `.ai/task-cards/TC-0152-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、
  `.ai/bug-log.md`

## 明确禁止

- 不得改 `src/main.c` 的 prelude 列表、`compiler/src/**` 与任何编译器 C11/L2 源码
  （本卡只在既有预置模块 `core.memory` / `alloc.buffer` 内落地；若确需新模块须
  另开卡并复验 L2 固定点）。
- 不得在 `src/lib/memory.mtm` 引入 `alloc` / `malloc` / `realloc` / `free` / OS 调用。
- 不得改既有 7 条 memory 用例的断言；不得删除旧 `utf8_validate` 行为（仅迁移位置）。
- 不得实现 `Result(Str, ...)` 或 `str_slice_checked`（依赖 T0 聚合负载）。
- 未获许可不得 `git commit` / `git push`。

## 实现要点

1. `src/lib/memory.mtm`（`module core.memory`）新增导出：
   - `utf8_validate(p, n, error_offset): Result(usize, StringError)`：从
     `buffer.mtm` 原样下沉，保持严格口径与错误偏移。
   - `is_valid_scalar(cp: u32): bool`（安全函数）：排除代理区 `U+D800..U+DFFF`
     与 `> U+10FFFF`。
   - `utf8_char_len(cp: u32): usize`（安全函数）：合法标量 1～4，非法返回 0。
   - `utf8_encode_rune(cp: u32, out: pointer(byte), cap: usize):
     Result(usize, StringError)`（unsafe）：非法码点 `INVALID_ARGUMENT`、容量不足
     `OUT_OF_BOUNDS`、`out == null` `INVALID_ARGUMENT`；写 1～4 字节并返回长度。
   - `is_char_boundary(s: Str, idx: usize): bool`（unsafe）：`idx > length` 为 0；
     `idx == 0` 或 `idx == length` 为 1；否则判断非续字节 `(b & 0xC0) != 0x80`。
   - `utf8_decode_next(s: Str, pos: pointer(usize)): Result(u32, StringError)`
     （unsafe）：严格解码并推进 `pos`；`pos == null` / 非法视图
     `INVALID_ARGUMENT`，`*pos >= length` `OUT_OF_BOUNDS`，非法序列
     `INVALID_UTF8` 且**不推进** `pos`。
   - `utf8_decode_lossy_next(s: Str, pos: pointer(usize)): u32`（unsafe）：
     合法序列返回码点并推进；非法/截断按 Unicode maximal subpart 消费 1～3 字节
     并返回 `U+FFFD`；末尾返回 `U+FFFD` 且不推进。
   - `str_len_chars(s: Str): usize`（unsafe）：按 lossy 解码逐标量计数
     （合法 UTF-8 即 Unicode 标量个数；空/空指针安全）。
   - `str_starts_with(s: Str, prefix: Str): bool`、`str_ends_with(s: Str, suffix:
     Str): bool`、`str_eq(a: Str, b: Str): bool`、`str_find_byte(s: Str, b: byte,
     from: usize): isize`、`str_find_str(s: Str, needle: Str, from: usize): isize`
     （unsafe）：纯字节比较/检索，不依赖 locale；未找到返回 `-1`，空 needle 在
     `from <= length` 时返回 `from`。
2. `src/lib/buffer.mtm`：加 `import "memory";`，删除本地 `utf8_validate` 定义，
   `StrBuf.append_text` 继续调用（解析到 `core.memory` 导出）。
3. 测试（先红后绿）：
   - `tests/memory/test_utf8_primitives.mtm`：合法标量/非法标量、`char_len`、
     `encode_rune`（1/2/3/4 字节、非法码点、容量不足、null 缓冲）、
     `decode_next`（ASCII / 中文 3 字节 / Emoji 4 字节、过长编码、代理项、
     超 `U+10FFFF`、截断、孤立续字节、末尾 `OUT_OF_BOUNDS`、错误不推进 pos）、
     `decode_lossy_next`（替换 `U+FFFD` 与 maximal subpart 推进）。
   - `tests/memory/test_utf8_views.mtm`：`is_char_boundary`、`str_len_chars`、
     `starts_with` / `ends_with` / `str_eq` / `str_find_byte` / `str_find_str`、
     迁移后的 `utf8_validate` 仍可从预置库调用。
   - `tests/freestanding/test.py`：新增 `freestanding/core_utf8_no_heap`：用
     `--target=x64-freestanding` 编译调用 `utf8_decode_next` / `str_len_chars` 的
     根单元 + `src/lib/core.mtm` + `src/lib/memory.mtm`，断言退出码 0、`PUBLIC
     kernel_main` 存在、汇编不含 `malloc` / `realloc` / `free`。
4. 受控文档：计划 §5 增执行状态（T1a Done、T1b 待 T0）；`design/memory.md` §2 /
   清单补 `core.memory` UTF-8 原语；`implementation/memory-implementation.md` 同步
   位置与 API；`07-traceability.md` FR-34 行补本卡用例与落点。

## 验收

- [x] 红阶段：新增用例在旧实现下失败（`.\test.ps1 -Category memory -NoReport` → **7/9，2 failed**）
- [x] 绿阶段：`.\test.ps1 -Category memory -NoReport` **9/9** 全绿（含既有 7 条）
- [x] `.\test.ps1 -Category freestanding -NoReport` **28/28** 全绿（含新无堆守卫）
- [x] 受影响套件（`memory`、`freestanding`、`modules`、`jsonc`、`strings`、`allocator`）复跑退出码均 0
- [x] `.\verify.ps1` 通过（**VERIFY OK，646/646**，含文档门禁）
- [x] `.\bootstrap.ps1 -NoClean -Mode all` 退出码 0（L1 哈希未变，L2 12 模块固定点一致）
- [x] 未改受控文档以外文件；已写会话交接

## 实际改动 / 偏离项（完成后填写）

**实际改动**：

- `src/lib/memory.mtm`（`module core.memory;`）：新增 `import "core";`；既有
  `usize_add_overflow` / `usize_mul_overflow` / `memory_copy` / `memory_move` /
  `memory_set` / `memory_compare` 补 `export`（`buffer.mtm` 改为显式 import 后私有
  可见性检查需要）；下沉 `utf8_validate`（`export unsafe function`，逻辑原样）并
  新增标量负载零堆原语：`is_valid_scalar`、`utf8_char_len`、`utf8_encode_rune`
  （`INVALID_ARGUMENT` / `OUT_OF_BOUNDS`）、`is_char_boundary`、`utf8_decode_next`
  （`INVALID_ARGUMENT` / `OUT_OF_BOUNDS` / `INVALID_UTF8`，错误不推进 `*pos`）、
  `utf8_decode_lossy_next`（`U+FFFD`，maximal subpart 消费 1～3 字节）、
  `str_len_chars`、`str_eq`、`str_starts_with`、`str_ends_with`、`str_find_byte`、
  `str_find_str`。
- `src/lib/buffer.mtm`：加 `import "memory";`，删除本地 `utf8_validate` 实现；
  `StrBuf.append_text` 继续调用 `utf8_validate`（解析到 `core.memory` 导出）。
- `tests/memory/test_utf8_primitives.mtm`、`test_utf8_views.mtm`：新增 2 条运行用例
  （标量/编码/严格与有损解码；边界/计数/前缀后缀/相等/检索），仅 `import "core"` +
  `"memory"`，不依赖 `alloc.buffer`。
- `tests/memory/test.ps1`、`meta.json`：登记 2 条新用例并更新套件描述；既有 7 条
  断言未改。
- `tests/memory/test_utf8_result.mtm`：仅把 `import "buffer"` 改为 `import "memory"`
  （`utf8_validate` 已下沉；输出断言 `3` 未改）。
- `tests/freestanding/test.py`：新增 `freestanding/core_utf8_no_heap`。
- 受控文档：`docs/plan/type-system-and-utf8-plan.md` 0.1→0.2（§8 执行状态）、
  `docs/design/memory.md` 0.3→0.4、`docs/implementation/memory-implementation.md`
  0.3→0.4、`docs/07-traceability.md` 0.71→0.72、`docs/plan/status.md` 0.140→0.141；
  `docs/site/` 重新生成。

**验证记录（实跑）**：

- 红阶段（旧库实现）：`.\test.ps1 -Category memory -NoReport` → **7/9（2 failed）**，
  新用例因函数未声明编译失败（exit=1）。
- 绿阶段：同命令 → **9/9**。
- freestanding：`.\test.ps1 -Category freestanding -NoReport` → **28/28**（新增
  `core_utf8_no_heap` PASS）。
- 受影响套件：`memory`、`freestanding`、`modules`、`jsonc`、`strings`、`allocator`
  退出码均 0。
- 全量：`.\verify.ps1` → **VERIFY OK，646/646**，exit 0；`check_docs` 0 error /
  0 warning、`doc_version` 0 error（88 份）、`docs_site` 0 error。
- 自举：`.\bootstrap.ps1 -NoClean -Mode all` exit 0；L1 `stage1.asm == stage2.asm`
  SHA256 均为 `14553AE1…8DD047`；L2 12 模块 `l2_stage2.asm == l2_stage3.asm`。

**偏离项 / 遗留**：

- **T1b 未做**：`str_slice_checked(s, start, end): Result(Str, StringError)` 需要
  `Result` 的聚合负载（`struct` payload），当前语言报 `err_payload_illegal_type` 且
  `match` 聚合绑定 / `?` 聚合负载未支持，属计划 T0 ①；按计划 §8 标记 T1b「待 T0」。
- 因同一限制（`match` 无法绑定枚举负载 `Err(e)`），用例只能断言 `Ok`/`Err` 与
  `*pos`/`error_offset` 行为，无法逐条断言 `INVALID_ARGUMENT` / `OUT_OF_BOUNDS` /
  `INVALID_UTF8` 变体；已用注释与文档登记期望的变体选择。
- 计划表把 `is_char_boundary` 等写作简写签名，实际按 ADR-0032 对读 `Str.ptr` 的
  函数统一标 `unsafe`；全部 `Result` 的 `T` 为标量（`usize` / `u32`）。
- freestanding 守卫按单根文件 `import "core"; import "memory";` + `-L src/lib`
  编译；最初计划写「根 + 显式传 `core.mtm`/`memory.mtm` 作额外输入」，实测多输入时
  入口 `kernel_main` 未发射（只产出库函数），已改为 import 解析以确保真正覆盖。
- 未 `git commit`（未获提交许可），改动留在工作区。
