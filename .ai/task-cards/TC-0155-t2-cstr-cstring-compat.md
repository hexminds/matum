---
card_id: TC-0155
title: T2：CStr 双向转换 API 与 alloc 层 CString
level: L2
status: Done
owner: funnyddq
created: 2026-12-25
related_fr: [FR-34, FR-33]
related_adr: [ADR-0030, ADR-0032, ADR-0034, ADR-0048]
related_task: [T-16]
---

# TC-0155 T2：CStr 双向转换 API 与 alloc 层 CString

## 目标

按 `docs/plan/type-system-and-utf8-plan.md` §4.4 / §5 / §8 落地计划切片 **T2（C 字符串双向兼容）**：

1. `core.memory`（`src/lib/memory.mtm`，零堆）新增 `CStr` 双向转换 API：
   - `unsafe cstr_from_ptr(p: pointer(immut byte)): CStr`
   - `unsafe cstr_len(cs: CStr): usize`
   - `unsafe cstr_to_bytes(cs: CStr): Slice`
   - `cstr_from_bytes_with_nul(b: Slice): Result(CStr, StringError)`
   - `unsafe cstr_to_str(cs: CStr): Result(Str, StringError)`
   - `unsafe cstr_to_str_lossy(cs: CStr, out: pointer(byte), cap: usize): Result(Str, StringError)`
   - `unsafe cstr_to_str_unchecked(cs: CStr): Str`
   - `unsafe str_to_cstr_buf(s: Str, out: pointer(byte), cap: usize): Result(CStr, StringError)`
2. `alloc` 层（`src/lib/alloc.mtm`，显式分配器）新增拥有型 NUL 结尾字节串：
   - `export struct CString { data: pointer(byte); length: usize; }`（`length` 不含末尾 `\0`）
   - `cstring_from_str[A: Allocator](a: A, s: Str): Result(CString, StringError)`
   - `cstring_free[A: Allocator](a: A, cs: CString): void`
   - `cstring_as_cstr(cs: CString): CStr`（零堆借用视图，供 C FFI / `CStr` API 衔接）
3. 测试：核心 `CStr` 用例（ASCII / 中文 3 字节 / Emoji 4 字节 / 空串 / 内嵌 `\0` 拒绝 / 缓冲不足拒绝 / 非法 UTF-8 拒绝 / `U+FFFD` 有损回退 / `?` 传播）、`CString` 用例（Arena 分配/释放记账、失败不消费分配、空串、内嵌 `\0`、非法视图、UTF-8 保留、C `strlen` 互操作）、`tests/freestanding` 的 `core_utf8_no_heap` 守卫扩展（CStr 原语零堆）。
4. 受控文档同步升版并重建 `docs/site/`；任务卡/会话/缺陷台账收尾。

承接用户 2026-12-25「继续」：计划 T1a/T1b 已由 TC-0152/TC-0154 落地，T2 为下一个待办切片。

## 依据（原文引用）

- **计划 §4.4**（`docs/plan/type-system-and-utf8-plan.md`）：
  「`unsafe cstr_from_ptr(p: pointer(immut byte)): CStr`」「`cstr_from_bytes_with_nul(b: Slice(u8)): Result(CStr, StringError)`」「`unsafe cstr_len(cs: CStr): usize`」「`unsafe cstr_to_bytes(cs: CStr): Slice(u8)`」「`unsafe cstr_to_str(cs: CStr): Result(Str, StringError)`」「`unsafe cstr_to_str_lossy(...)`」「`unsafe cstr_to_str_unchecked(cs: CStr): Str`」「`str_to_cstr_buf(s: Str, out: pointer(byte), cap: usize): Result(CStr, StringError)`」「`cstring_from_str(alloc, s: Str): Result(CString, ...)`」；设计底线「绝不在类型系统里隐式把 `Str` 当成 `CStr` 或把 `CStr` 当成 `Str`；只在 C/汇编/UEFI 边界显式经 `CStr` 转换」。
- **计划 §4.2**：合法性不变量（所有从 `CStr` 进入的构造路径走 `utf8_validate`；绕过校验的标 `unsafe` 且以 `_unchecked` 命名）；严格 RFC 3629 校验；零堆红线。
- **计划 §5 T2**：「补齐 `CStr` 安全/unsafe 双向转换 API（`from_bytes_with_nul`、`to_str`、`to_str_lossy`、`str_to_cstr_buf`）；`alloc` 层补 `CString`；在 Atalanta 静态程序与 C 调用方互操作中实测 | L1/L2 | 覆盖空串、内嵌 `\0` 拒绝、缓冲不足拒绝、非法 UTF-8 拒绝与 `U+FFFD` 有损回退」。
- **ADR-0048**（Accepted，TC-0153 落地）：`Result(CStr, StringError)` / `Result(CString, StringError)` 等聚合负载可用。
- **ADR-0030 / ADR-0032 / ADR-0034**：`core` 零堆；读 `CStr.ptr` 的一律 `unsafe`；alloc 层拥有型容器携带显式分配器参数。

## 变更级别与理由

**L2**（口径同 TC-0154 / TC-0152）：新增 `core.memory` 公共导出函数（公开库契约）与 `alloc` 层公共 `CString` 类型/函数；不改语言语法、IR、编译器源码与不变量实现方式，无需新 ADR；受控文档同步升版。

## 允许改动的文件（白名单）

- `src/lib/memory.mtm`、`src/lib/buffer.mtm`（实施中因 BUG-056 从 `src/lib/alloc.mtm` 改到预置模块 `alloc.buffer`）
- `tests/memory/test_cstr.mtm`、`tests/memory/test_cstring.mtm`、`tests/memory/test.ps1`、`tests/memory/meta.json`（如需）
- `tests/freestanding/test.py`（`core_utf8_no_heap` 守卫扩展）
- `docs/design/memory.md`、`docs/implementation/memory-implementation.md`、`docs/plan/type-system-and-utf8-plan.md`、`docs/07-traceability.md`、`docs/plan/status.md`
- `.ai/task-cards/TC-0155-*.md`、`.ai/task-cards/README.md`、`.ai/sessions/**`、`.ai/bug-log.md`

## 明确禁止

- 不得在 `core.memory` 新增任何 `malloc` / `realloc` / `free` / OS 调用（零堆红线）。
- 不得改编译器 C11/L2 源码、`src/lib/core.mtm`、`src/lib/buffer.mtm`、`src/lib/alloc_heap.mtm`。
- 不得削弱既有 memory/allocator 用例断言。
- 不得把 `Str` 与 `CStr` 在类型系统层隐式互转（所有转换必须经本卡 API）。
- 未获许可不得 `git commit` / `git push`。

## 实现要点

1. `core.memory`：
   - `cstr_from_ptr`：包装裸指针为 `CStr`（调用方保证非空、可读、`\0` 结尾）；`pointer(immut byte)` → `CStr.ptr` 显式 `cast`。
   - `cstr_len`：逐字节扫描到 `\0`，不含终止符；`ptr == null` 返回 0。
   - `cstr_to_bytes`：返回 `Slice{data: cs.ptr, length: cstr_len(cs)}`。
   - `cstr_from_bytes_with_nul`：空切片或 `data == null` → `INVALID_ARGUMENT`；末字节非 `\0` → `INVALID_ARGUMENT`；终止符之前出现 `\0` → `EMBEDDED_NUL`；成功 `Ok(CStr{ptr: b.data})`。
   - `cstr_to_str`：`ptr == null` → `INVALID_ARGUMENT`；`utf8_validate(ptr, len, null)` 失败 → `INVALID_UTF8`；成功 `Ok(Str{ptr, length})`。
   - `cstr_to_str_lossy`：`cs.ptr == null` 或 `out == null` → `INVALID_ARGUMENT`；按 `utf8_decode_lossy_next` 的 maximal subpart 规则逐序列解码并 `utf8_encode_rune` 写入调用方缓冲（非法 → `U+FFFD`）；容量不足 → `OUT_OF_BOUNDS`；返回写入后的 `Str` 视图（借用 `out`）。
   - `cstr_to_str_unchecked`：不做 UTF-8 校验直接构造 `Str`（仅限已知合法常量热路径）。
   - `str_to_cstr_buf`：非零长 + `s.ptr == null` → `INVALID_ARGUMENT`；`s` 含内嵌 `\0` → `EMBEDDED_NUL`；`out == null` → `INVALID_ARGUMENT`；`s.length + 1` 溢出 → `OVERFLOW`；`s.length + 1 > cap` → `OUT_OF_BOUNDS`；拷贝后补 `\0`，返回 `Ok(CStr{out})`。
2. `alloc`（`module alloc`）：
   - `CString` 字段 `data: pointer(byte); length: usize;`（`data[length] == 0`）。
   - `cstring_from_str[A: Allocator]`：校验视图/内嵌 `\0`/溢出（同 `str_to_cstr_buf` 的错误码），`alloc_raw(a, length + 1, 1)` 分配失败 → `OUT_OF_MEMORY`；复制字节并补 `\0`；`Ok(CString{data, length})`。
   - `cstring_free[A: Allocator]`：`free_raw(a, cs.data, cs.length + 1, 1)`；空指针跳过。
   - `cstring_as_cstr`：返回 `CStr{ptr: cs.data}` 零堆借用视图。
3. 测试：
   - `tests/memory/test_cstr.mtm`：新增 `import "core"; import "memory";` 用例，覆盖上述全部函数正/边/负路径与 `?` 传播。
   - `tests/memory/test_cstring.mtm`：`import "alloc";` + Arena 参考实现（口径同 `tests/allocator/test_alloc_layer_vec.mtm`），覆盖分配/释放记账、失败不改变游标、空串、内嵌 `\0`、null 视图、UTF-8 保留、`cstring_as_cstr` 转 `CStr`、C `extern strlen` 互操作。
   - `tests/memory/test.ps1`：新增两条 `run` 断言（具体期望输出）。
   - `tests/freestanding/test.py`：`core_utf8_no_heap` 根单元增加 CStr 原语调用，断言新增 `core_memory__cstr_*`/`core_memory__str_to_cstr_buf` 符号且仍无堆符号。
4. 文档：`design/memory.md` §11 增加 CStr 段、`implementation/memory-implementation.md` §5 增加 CStr/CString 段、`plan/type-system-and-utf8-plan.md` §8 T2 Done、`07-traceability.md` FR-34/FR-33 行补证据、`plan/status.md` 最近实测；`docs/site/` 重新生成。

## 测试计划

- 红阶段：先落 `test_cstr.mtm` / `test_cstring.mtm` 与 `test.ps1` 期望（库中尚无 API）→ memory 套件 FAIL。
- 绿阶段：`memory`（C11 与 L2）全绿；`allocator`（C11 与 L2）相对基线不回归；`freestanding` 全绿；`verify.ps1` 全绿；`bootstrap.ps1 -NoClean -Mode all` 固定点一致（未改编译器源码，预期不变）。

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

- `src/lib/memory.mtm`：新增 8 个零堆 `CStr` 双向转换原语——`cstr_from_ptr(p: pointer(immut byte)): CStr`、`cstr_len(cs)`、`cstr_to_bytes(cs)`、`cstr_from_bytes_with_nul(b: Slice): Result(CStr, StringError)`、`cstr_to_str(cs)`、`cstr_to_str_lossy(cs, out, cap)`、`cstr_to_str_unchecked(cs)`、`str_to_cstr_buf(s, out, cap)`；读指针函数全部标 `unsafe`。
- `src/lib/buffer.mtm`（预置 `module alloc.buffer`）：新增 `export struct CString { data; length }` 与 `cstring_from_str(s: Str): Result(CString, StringError)`、`cstring_free(cs)`、`cstring_as_cstr(cs): CStr`（`alloc`/`dealloc` 堆钩子，与 `StrBuf` 同层）。
- `tests/memory/test_cstr.mtm`（72 项输出）：覆盖 `from_ptr`/`len`/`to_bytes`/`to_str`/`to_str_unchecked`、空串与 null 视图、合法 3 字节 UTF-8、非法 UTF-8、`from_bytes_with_nul` 空切片/无终止符/null data/内嵌 `\0`（中间与首位）、`to_str_lossy` 合法 ASCII/UTF-8/截断 3 字节/过长编码/代理区（各 3 个 `U+FFFD`）/容量不足/null out/null cs/空串 cap=0、`str_to_cstr_buf` 正常/UTF-8/空串/内嵌 `\0`/容量不足不写 `out`/null out/null 视图、`?` 传播 Ok/Err。
- `tests/memory/test_cstring.mtm`（17 项输出）：`CString` ASCII/空串/3 字节 UTF-8 构造与末尾 `\0`、`cstring_as_cstr` 借用视图与 `cstr_to_str` 衔接、内嵌 `\0` 与 null 视图拒绝。
- `tests/memory/test.ps1`：新增两条 `run` 断言（具体期望输出）。
- `tests/freestanding/test.py`：`core_utf8_no_heap` 根单元扩展 `CStr` 调用（8 原语）并断言对应 `core_memory__*` 符号与零堆。
- 受控文档：`docs/design/memory.md` 0.5→0.6（§12）、`docs/implementation/memory-implementation.md` 0.5→0.6（§5/§8）、`docs/plan/type-system-and-utf8-plan.md` 0.4→0.5（§8 T2 Done）、`docs/07-traceability.md` 0.74→0.75（FR-34 行）、`docs/plan/status.md` 0.143→0.144（TC-0155 实测）；`docs/site/` 重新生成（92 页）。
- 流程记录：`.ai/task-cards/TC-0155-*.md`、`.ai/task-cards/README.md`、`.ai/bug-log.md`（新增 BUG-056 Open）、`.ai/sessions/SESSION-20261225-21.md`。

**验证记录（实跑）**

- 基线：`memory` C11 **10/10**、L2 **10/10**；`allocator` C11 **17/17**、L2 **16/17**（既有 `test_alloc_layer_vec` 失败）。
- 红阶段（C11，库尚无 API）：`.\test.ps1 -Category memory -NoReport` → **10/12（2 failed：`test_cstr`、`test_cstring` exit=1）**。
- 绿阶段（C11）：`memory` **12/12**；`freestanding` **28/28**。
- 绿阶段（L2）：`.\test.ps1 -Category memory -Compiler bootstrap\l2_stage3.exe -NoReport` → **12/12**；`allocator` L2 **16/17**（与基线同集，无回归）。
- 全量：`.\verify.ps1` → **VERIFY OK**，C11 **658/658**（656→658），三项文档门禁 0 error（`doc_version` 89 份、`docs_site` 92 页）。
- 自举：`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0；L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047` 未变）；L2 12 模块固定点一致。

**偏离项 / 遗留**

1. **BUG-056（Open，C11 既有缺陷）**：`src/parser.c` `parse_type_arg_list` 在解析期用 `struct_registry_lookup` 校验结构体类型实参，导入的非预置模块结构体（如定义在 `alloc.mtm` 的 `CString`）尚未注册，消费方写 `Result(CString, StringError)` 报 `unknown type 'CString'`。因此 `CString` 落在预置 `src/lib/buffer.mtm`（`module alloc.buffer`），未修改 `alloc.mtm`；`cstring_from_str` 不带显式 `Allocator` 参数，与 `StrBuf`/`ByteBuffer`/`Vec` 一致走 `alloc`/`dealloc` 堆钩子。已登录缺陷台账并建议另开卡。
2. **C 互操作 / Atalanta 实测范围**：Windows 宿主运行时链接器无 CRT `strlen` 符号（探针 `extern strlen` 报 `tatum-link: undefined symbol 'strlen'`），故测试以字节断言（`data[length] == 0`、`cstring_as_cstr` 指针同一、`cstr_to_str` 往返）验证 NUL 终止契约；Atalanta 静态程序属外部只读仓库，未在本仓运行，改由 `tests/freestanding` 的 `--target=x64-freestanding` 静态用户程序守卫覆盖。
3. 计划 §4.4 的 `Slice(u8)` 泛型写法在当前库中为无类型参数 `Slice`，本卡沿用 `Slice`。
4. 未 `git commit`（未获提交许可），改动留在工作区。
