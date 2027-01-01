---
card_id: TC-0154
title: T1b：core.memory 落地零堆 str_slice_checked
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-34, FR-33]
related_adr: [ADR-0030, ADR-0032, ADR-0048]
related_task: [T-16]
---

# TC-0154 T1b：core.memory 落地零堆 str_slice_checked

## 目标

按 `docs/plan/type-system-and-utf8-plan.md` §4.3 / §5 / §8 T1b，在
`src/lib/memory.mtm`（`module core.memory`）落地零堆切片原语：

```matum
export unsafe function str_slice_checked(s: Str, start: usize, end: usize):
    Result(Str, StringError)
```

语义：检查 `start <= end <= s.length`，且 `start`/`end` 均为 `is_char_boundary`
（禁止在多字节字符中间切分）；否则返回对应 `StringError`。
`start > end` 或 `end > s.length` → `OUT_OF_BOUNDS`；任一界不是字符边界 →
`INVALID_UTF8`；视图 `length != 0 && ptr == null` → `INVALID_ARGUMENT`。
成功时 `Ok(Str{ptr: s.ptr + start, length: end - start})`，零堆分配。

承接用户 2026-12-25「继续」（计划 T0 ① 已由 TC-0153 完成，T1b 为下一个待办切片）。

## 依据（原文引用）

- **计划 §4.3**（`docs/plan/type-system-and-utf8-plan.md`）：
  「`str_slice_checked(s: Str, start: usize, end: usize): Result(Str, StringError)`
  | 检查 `start <= end <= s.length` 且两端均为 `is_char_boundary`，禁止在多字节字符
  中间切分」。
- **计划 §5 T1**：「`core` 零堆 UTF-8 原语集……验收：在 `--target=x64-freestanding`
  下无 `malloc`/`realloc`/`free` 引用」。
- **计划 §8**：T1b 行「待 T0 ① 完成（TC-0153 实施中）……依赖 TC-0153 聚合负载支持」。
- **ADR-0048**（Accepted）：聚合负载 `Result(Str, StringError)` 的构造复制、`match`
  绑定与 `?` 传播已放开（TC-0153 落地）。
- **ADR-0030 / ADR-0032 / I-05 / I-06**：core 层无堆；读 `Str.ptr` 的一律 `unsafe`；
  双前端一致；正负用例与诊断覆盖。

## 变更级别与理由

**L2**（口径同 TC-0152）：新增 `core.memory` 公共导出函数（公开库契约）、扩展既有
memory 用例与 freestanding 无堆守卫，不改语言语法 / IR / 编译器源码 / 不变量实现
方式，无需新 ADR；受控文档同步升版。

## 允许改动的文件（白名单）

- `src/lib/memory.mtm`
- `tests/memory/test_str_slice_checked.mtm`、`tests/memory/test.ps1`、
  `tests/memory/meta.json`（如需）
- `tests/freestanding/test.py`（`core_utf8_no_heap` 守卫扩展）
- `docs/design/memory.md`、`docs/implementation/memory-implementation.md`、
  `docs/plan/type-system-and-utf8-plan.md`、`docs/07-traceability.md`、
  `docs/plan/status.md`
- `.ai/task-cards/TC-0154-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、
  `.ai/bug-log.md`

## 明确禁止

- 不得引入 `alloc` / `malloc` / `realloc` / `free` / OS 调用（零堆红线）。
- 不得改编译器 C11/L2 源码、`src/lib/core.mtm`、`src/lib/alloc.mtm`。
- 不得削弱既有 10 条 memory 用例断言；`tests/memory/test_str_slice_checked.mtm`
  改为调用库函数并扩充覆盖，不得删覆盖。
- 不得改既有 `OUT_OF_BOUNDS` / `INVALID_UTF8` / `INVALID_ARGUMENT` 变体语义。
- 未获许可不得 `git commit` / `git push`。

## 实现要点

1. `src/lib/memory.mtm` 末尾新增 `export unsafe function str_slice_checked`：
   - `s.length != 0 && s.ptr == null` → `INVALID_ARGUMENT`；
   - `start > end` 或 `end > s.length` → `OUT_OF_BOUNDS`；
   - `is_char_boundary(s, start) == 0` 或 `is_char_boundary(s, end) == 0` →
     `INVALID_UTF8`；
   - 成功：`Ok(Str{ ptr: s.ptr + start, length: end - start })`。
2. `tests/memory/test_str_slice_checked.mtm`：删除测试内本地定义，改调库函数；
   覆盖 ASCII 切片、3 字节中文与 4 字节 Emoji 边界、空切片、整串、中点切分两向
   拒绝、`start > end`、`end > length`、`start > length`、null 视图非零长、空视图
   null 指针、以及 `?` 传播的 Ok/Err 两路；`tests/memory/test.ps1` 更新
   `ExpectOutput`。
3. `tests/freestanding/test.py`：`core_utf8_no_heap` 根单元增加 `str_slice_checked`
   调用，断言产出汇编含 `core_memory__str_slice_checked` 且无堆符号。
4. 受控文档：`design/memory.md` §11、`implementation/memory-implementation.md` §5/§8、
   `plan/type-system-and-utf8-plan.md` §8（T1b Done）、`07-traceability.md` FR-34 行、
   `plan/status.md` 最近实测；`docs/site/` 重新生成。

## 测试计划

- 红阶段：先改测试调用库函数（库中尚无 `str_slice_checked`）→ memory 套件 FAIL。
- 绿阶段：`memory`（C11 + L2）全绿；`freestanding` 全绿；`verify.ps1` 全绿；
  `bootstrap.ps1 -NoClean -Mode all` 固定点一致（改的是库非自举链源码，预期不变）。

## 验收

- [x] 红阶段记录命令与失败数
- [x] 绿阶段：C11 与 L2 `memory` 全绿；`freestanding` 全绿
- [x] `.\verify.ps1` 通过（文档门禁 0 error）
- [x] `bootstrap.ps1 -NoClean -Mode all` 固定点一致
- [x] 受控文档已 `--bump` 且 `docs/site/` 已重新生成
- [x] `docs/07-traceability.md` FR-34 行同步
- [x] 任务卡回填实际改动/偏离项 + 会话交接

## 实际改动 / 偏离项（完成后填写）

**实际改动**

- `src/lib/memory.mtm`：新增 `export unsafe function str_slice_checked(s: Str, start: usize, end: usize): Result(Str, StringError)`——先查 `s.length != 0 && s.ptr == null`（`INVALID_ARGUMENT`），再查 `start > end` / `end > s.length`（`OUT_OF_BOUNDS`），再查 `is_char_boundary(s, start)` / `is_char_boundary(s, end)`（`INVALID_UTF8`），成功返回 `Result::Ok(Str{ptr: s.ptr + start, length: end - start})`；零堆。
- `tests/memory/test_str_slice_checked.mtm`：删除测试内本地 `str_slice_checked`，改为调用库函数（`import "core"; import "memory";`）；新增 `same_ptr` / `byte_at` / `slice_tail`（`?` 传播）辅助，覆盖 15 组共 23 项输出：ASCII 切片、3 字节中文与 4 字节 Emoji 边界、指针偏移、边界空切片、整串、中点切分（起点/终点、3/4 字节）拒绝为 `INVALID_UTF8`、`start > end` / `end > length` / `start > length` 拒绝为 `OUT_OF_BOUNDS`、null 视图非零长 `INVALID_ARGUMENT`、null 指针空视图 Ok、`?` 的 Ok/Err 两路。
- `tests/memory/test.ps1`：`memory/test_str_slice_checked` 的 `ExpectOutput` 更新为 23 项新输出。
- `tests/freestanding/test.py`：`core_utf8_no_heap` 根单元增加 `str_slice_checked(s, 0, 3)` 调用与 `match` 取长度，断言新增 `core_memory__str_slice_checked` 且仍无 `malloc`/`realloc`/`free`/`HeapAlloc`/`GetProcessHeap`。
- 受控文档：`docs/design/memory.md` 0.4→0.5、`docs/implementation/memory-implementation.md` 0.4→0.5、`docs/plan/type-system-and-utf8-plan.md` 0.3→0.4（§8 T1b Done、T0 ① 行同步为 Done）、`docs/07-traceability.md` 0.73→0.74（FR-34 行）、`docs/plan/status.md` 0.142→0.143（新增 TC-0154 实测、版本锁 89 份/站点 92 页）；`docs/site/` 重新生成。
- 流程记录：`.ai/task-cards/README.md` 新增 TC-0154 行（Done）；`.ai/bug-log.md` 新增 BUG-055（Open）；`.ai/sessions/SESSION-20261225-20.md`。

**验证记录（实跑）**

- 红阶段（C11，库尚无函数）：`.\test.ps1 -Category memory -NoReport` → **9/10（1 failed：`memory/test_str_slice_checked` exit=1）**。
- 绿阶段（C11）：`.\test.ps1 -Category memory -NoReport` → **10/10**；`.\test.ps1 -Category freestanding -NoReport` → **28/28**。
- 绿阶段（L2）：`.\test.ps1 -Category memory -Compiler bootstrap\l2_stage3.exe -NoReport` → **10/10**（与 C11 逐字节同输出）。
- 全量：`.\verify.ps1` → **VERIFY OK**，C11 **656/656**（0 失败），三项文档门禁 0 error（check_docs / doc_version 89 份 / docs_site 92 页）。
- 自举：`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0；L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047` 未变）；L2 12 模块 `l2_stage2.asm == l2_stage3.asm` 固定点一致（未改 `compiler/src/**`，预期不变）。

**偏离项 / 遗留**

1. **BUG-055（Open，L2 既有缺陷）**：在 `match` 聚合绑定臂内直接写 `dereference(sub.ptr)`（如 `Ok(sub) => dereference(sub.ptr)`）时 L2 将臂类型推断为 `pointer`，报 `match arm type mismatch: expected 'pointer', got 'i32'`；C11 同源正常（输出 `65`）。测试改为通过 `byte_at(sub, 0)`（把 `Str` 传给普通函数）绕开，已在 `.ai/bug-log.md` 记录并建议另开卡。
2. 计划 §8 的 T0 行此前仍写「① 实施中（TC-0153 实施中）」，本卡顺带同步为「① Done（TC-0153）」，与 TC-0153 卡状态一致。
3. 版本锁份数从 88 变为 89（本卡未新增受控文档，为当前 `doc_version.py --check` 实测值，已按实测更新 status.md）。
4. 未 `git commit`（未获提交许可），改动留在工作区。
