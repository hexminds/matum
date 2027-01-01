---
task_id: TC-0233
title: 清理第二批 Open 缺陷 BUG-106 / BUG-102（L2 未声明函数编译期诊断、L2 println POSIX 换行与固定点重算）
level: L2
status: Confirmed
created: 2026-12-29T19:45:00+08:00
owner: funnyddq
related: BUG-106, BUG-102, TC-0212, TC-0214, TC-0232, FR-13, FR-19, FR-23, FR-24, ADR-0055, ADR-0056
---

# TC-0233 — 清理第二批 Open 缺陷（BUG-106 / BUG-102）

## 1. 背景与目标

`.ai/STATUS.md` 剩余 4 项 Open 缺陷按风险分三批清理，本卡为**第二批**（第一批 `TC-0232` 已收口 `BUG-097` / `BUG-087` / `BUG-088`）：

| 缺陷 | 位置 | 现象 | 根因 |
| --- | --- | --- | --- |
| BUG-106 | `compiler/src/codegen_x64.mtm` `AST_CALL` 发射（`resolved_fi < 0` 分支，约 L7629–L7645） | `function main(): i32 { return nonexistent_fn_xyz(); }` C11 报 `error: call to undeclared function 'nonexistent_fn_xyz'`，L2 编译期无诊断、`-S` 成功、`-o` 到链接期报 `tatum-link failed` | L2 把未解析的具名调用一律当 `add_extern_unique_mod` 外部符号，未区分已声明 `extern`/前向声明与未声明函数；违背 `docs/06-low-level-design.md` §6 已公布的诊断契约 |
| BUG-102 | `compiler/src/codegen_x64.mtm` `__matum_print_nl`（约 L9732–L9738）与 `emit_data_section`（约 L10284） | L2 `println("A")` 在 POSIX 输出 `41 0d 0a`，C11 输出 `41 0a`；L2 硬编码 `matum_nl_str DB 13, 10, 0` 与 `mov edx, 2` | L2 运行时胶水固定 Windows CRLF，未按目标平台区分；C11 `src/lib/stdio.mtm` 发 `\n`，由 `stdio_win.mtm` `__io_putc` 在 Windows 转 CRLF、POSIX 直出 LF |

目标：补齐双前端编译期诊断逐字一致与字节级换行一致；不削弱既有断言，不改不变量，L2 12 模块固定点重新收敛并收口 `verify.py --bootstrap` 全绿；剩余 2 项架构级 Open 缺陷（`BUG-093` / `BUG-099`）留第三批单独评估。

## 2. 依据（原文引用）

- `docs/03-requirements.md` FR-13：「函数：定义、调用、重载解析与歧义诊断；调用约定按目标平台区分……」
- `docs/03-requirements.md` FR-24：「诊断：编译失败写 stderr，含文件、行号与原因；退出码非 0；成功时退出码 0」
- `docs/03-requirements.md` FR-19：「预置与系统库；不可恢复错误入口 `panic(msg: String)` 内建与 `#[panic_handler]` 内建」（`println` 对齐 C11 预置库输出契约）
- `docs/03-requirements.md` NFR-06：「诊断可读：错误信息含行号与原因，中文说明为主，不出现裸数字错误码」
- `docs/06-low-level-design.md` §6：「未声明**函数调用**报 `call to undeclared function '<名字>'`」
- `docs/06-low-level-design.md` §12：L2 自举前端内部契约（诊断缓冲值拷贝、`sym_kind` 共享表读取点审计）；本卡不新增 `sym_kind` 取值、不新增全局诊断缓冲指针
- `docs/03-requirements.md` FR-23：「自举与固定点：Windows 与 Linux 自举前端可由前一阶段编译；相邻阶段汇编/目标固定点一致」
- ADR-0055（Accepted）：`std.sys` 宿主原语与 UTF-8 契约，BUG-102 于 TC-0212/S1 记账；ADR-0056（Accepted）：`#[cfg]` 契约，BUG-106 于 TC-0214 记账。本卡为既有契约对齐，不引入新架构决策。

## 3. 变更级别与理由

L2：跨 `compiler/src/`（L2 自举前端）与 `tests/` 双前端回归，并改变 L2 生成物（POSIX `println` 换行）与固定点 SHA-256；不改公开语言契约、CLI、IR 契约与 `docs/01-charter.md` 不变量。按 AGENTS.md §6.2 需任务卡 + 五要素方案。

## 4. 加载的上下文

- [x] `AGENTS.md`
- [x] `.ai/STATUS.md`、`.ai/bug-log.md`（BUG-102 / BUG-106）、`.ai/sessions/SESSION-20261229-21.md`、`.ai/task-cards/TC-0232-fix-bug097-bug087-bug088.md`
- [x] `docs/03-requirements.md`（FR-13/19/23/24、NFR-06）、`docs/06-low-level-design.md`（§6、§12）、`docs/07-traceability.md`（FR-24 行）
- [x] `src/ir/irgen.c`（`resolve_function_call`）、`src/lib/stdio.mtm`、`src/lib/stdio_win.mtm`、`src/lib/stdio_darwin.mtm`
- [x] `compiler/src/codegen_x64.mtm`（`AST_CALL`、`__matum_print_nl`、`emit_data_section`、`set_darwin_x64`/`set_linux_x64`）、`compiler/src/diag.mtm`、`compiler/src/main.mtm`（`print_diag_with_file`）
- [x] `tests/functions/test.py`、`tests/hosted_smoke/test.py`、`tests/scripts/test_runner.py`、`tools/verify.py`、`tools/bootstrap.py`

## 5. 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`：BUG-106 未声明函数调用编译期诊断；BUG-102 按 POSIX/Windows 目标发射 `matum_nl_str` 与 `__matum_print_nl` 长度
- `tests/functions/err_undeclared_call.mtm`（新增）、`tests/functions/test.py`：BUG-106 双前端 `compile_error` 回归
- `tests/hosted_smoke/println_newline.mtm`（新增）、`tests/hosted_smoke/test.py`：BUG-102 双前端字节级换行回归
- `tests/cfg/test.py`：仅重算 L2 POSIX 两条全文件 `-S` 基线 SHA-256（BUG-102 换行胶水由 CRLF 改 LF 的预期影响；Windows 基线不变、断言强度不变）
- `.ai/bug-log.md`：BUG-106 / BUG-102 置 `Fixed`
- `.ai/task-cards/TC-0233-fix-bug106-bug102.md`、`.ai/sessions/SESSION-20261229-22.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`、`.ai/STATUS.md`（后三份由 `tools/gen_ai_index.py` 生成）
- `docs/plan/status.md`（`version` +0.1）、`docs/plan/development-log.md`（`version` +0.1）：记录实测与新固定点 SHA-256

## 6. 明确禁止

- 不改 `docs/01-charter.md` 不变量、`AGENTS.md` 红线、`src/`（C11 前端/后端/预置库）、`docs/03-requirements.md`
- 不放宽或删除任何既有测试断言，不加 skip；不改 `tests/cfg/test.py` 既有 `err_ref_excluded` 契约
- 不改调用约定、IR 契约、CLI 参数、固定点哈希比对逻辑（固定点为动态计算并登记新值）
- 不扩大到 `BUG-093` / `BUG-099`、不处理 `print_i64` 的 `i64::MIN` 溢出（已在 TC-0232 记为未验证风险）
- 未经用户明确许可不 `git commit` / `git push`

## 7. 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `compiler/src/codegen_x64.mtm` 的 `AST_CALL` 发射在 `resolved_fi < 0` 且无函数指针/方法/模块限定/内建/已声明 `extern` 或前向声明（`extern_decl_index`）/跨单元 `extern` 声明（`sr_extern_decl_index`）/已定义函数时，调用 `diag::diag_error_lit(np.line, 0, "call to undeclared function", cg.src, cname_off, cname_len)` 并 `return`，与 C11 `src/ir/irgen.c:1761` 逐字一致。
   - 同文件 `__matum_print_nl` 在 `g_darwin_x64 != 0 || g_linux_x64 != 0` 时发 `mov edx, 1`，否则 `mov edx, 2`；`emit_data_section` 同条件发 `matum_nl_str DB 10, 0` 或 `DB 13, 10, 0`，与 C11 `stdio.mtm` + `stdio_win.mtm` 的 LF/CRLF 分工一致。
   - `tests/functions/`：新增 `err_undeclared_call.mtm` 与 `compile_error` 断言（双前端）。
   - `tests/hosted_smoke/`：新增 `println_newline.mtm` 与二进制 stdout 逐字节断言（POSIX `b"A\n"`、Windows `b"A\r\n"`，双前端）。
   - `tests/cfg/test.py`：L2 POSIX 两条全文件 `-S` 基线 SHA-256 随 BUG-102 换行胶水变更重算（Windows 不变）。
   - `.ai/` 与 `docs/plan/`：台账、验收、会话交接、索引与版本升版。
2. **技术取向**：复用 L2 已有的 `g_darwin_x64` / `g_linux_x64` 目标标志（由 `compiler/src/main.mtm` 在 CLI 解析与宿主探测时设置）与 `diag::diag_error_lit`（自动值拷贝到 `g_lit_buf`，符合 LLD §12 缓冲所有权契约）；诊断判定复用 `extern_decl_index`、`is_defined_func_any`、`sym_is_ambiguous` 等现有语义谓词，不新增符号表字段或新诊断通道。
3. **兼容性与影响面**：BUG-106 只影响未声明函数调用（此前必然链接失败），合法 `extern`、前向声明、跨模块、内建与函数指针调用均放行；BUG-102 仅改变 POSIX 目标上 L2 `println` 的换行字节（C11 本就 LF），Windows 保持 CRLF 不变；`test_runner._norm_nl` 已归一化既有 stdout 断言，故既有套件不受影响；`compiler/src/` 改动使 L2 12 模块固定点 SHA-256 变化，按 `l2_stage2 == l2_stage3` 重新收敛并登记新值。
4. **被否决方案及理由**：
   - **否决 A（BUG-102）**：统一改为 LF（含 Windows）。理由：与 C11 `stdio_win.mtm` 的 Windows CRLF 行为产生新的双前端差异，且违反 Windows 宿主既有输出契约。
   - **否决 B（BUG-102）**：在 L2 运行时胶水按运行时宿主判断换行。理由：`compiler/src/codegen_x64.mtm` 已按目标标志生成平台胶水，运行时判断会引入交叉编译不确定性，且并非编译期目标快照契约。
   - **否决 C（BUG-106）**：继续在链接期报错或仅把诊断前移到 `add_extern_unique_mod` 而不区分声明。理由：会把合法 `extern`/前向声明误判为未声明函数，破坏 L2 全量与固定点；且未满足 `06-low-level-design.md` §6 的编译期诊断契约。
5. **验证方式与期望值来源**：
   - 基线（改前现跑）：`.verify_stamp.json` `t4_bootstrap` 缓存对应 `b73343f`（`TC-0232`），实测 C11 860/860、L2 684/684、Mach-O SHA-256 `39139E83B324AEA26A95E9255425EFF397BE4239F00C065BC76356112E87702E`；新增两条用例后先跑红阶段记录真实失败。
   - 绿判据：`python3 tools/verify.py --bootstrap --force` → `VERIFY OK`（文档门禁 + C11 全量 0 Failed + L2 12 模块固定点 `l2_stage2 == l2_stage3` + L2 全量 0 Failed）。
   - 期望值来源：BUG-106 诊断文案来自 `src/ir/irgen.c:1761` 与 `docs/06-low-level-design.md` §6；BUG-102 字节期望来自 C11 `src/lib/stdio.mtm` + `stdio_win.mtm` 与 BUG-102 台账 `/tmp/nl_probe.mtm` 取证（`41 0a` vs `41 0d 0a`）。

## 8. 测试计划（先于实现填写）

- 新增用例：`functions/err_undeclared_call`（`compile_error`，双前端断言 `err_undeclared_call.mtm:2: error: call to undeclared function 'nonexistent_fn_xyz'`）；`hosted_smoke/println_newline_bytes`（`run`，二进制断言 `println("A")` 的 stdout 逐字节等于 POSIX `b"A\n"` / Windows `b"A\r\n"`）。
- 红阶段命令与预期失败（macOS 宿主）：
  - `python3 tools/test.py --compiler build/release/matumc -c functions` → 新用例 C11 PASS；
  - `python3 tools/test.py --compiler bootstrap/l2_s3/l2_stage3 -c functions` → 新用例 FAIL（L2 编译期无 `call to undeclared function` 诊断）；
  - `python3 tools/test.py --compiler bootstrap/l2_s3/l2_stage3 -c hosted_smoke` → 新用例 FAIL（实际 `b"A\r\n"` ≠ 期望 `b"A\n"`）。
- 绿阶段命令：`python3 tools/verify.py --bootstrap --force` → C11 与 L2 全量 0 Failed、固定点收敛。

## 9. 验收

- [x] 红阶段：先写用例并看到失败（L2 `functions` 21/22、`hosted_smoke` 3/4）
- [x] 绿阶段：实现后 `python3 tools/verify.py --bootstrap --force` 通过（L2 686/686，C11 0 Failed，新固定点 SHA-256 `D5D05ED69129F0F2D115D66804705333D900DBA7F47489FAECE9BCB0FC4798E9`）
- [x] `python3 tools/gen_ai_index.py` 已更新索引
- [x] 受控文档已 `+0.1` 升版且本卡只升一轮（`status.md` 0.192→0.193、`development-log.md` 0.14→0.15）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 10. 需要同步的文档

- [ ] `.ai/bug-log.md`：BUG-106 / BUG-102 置 `Fixed` 并写修复与验证记录
- [ ] `docs/plan/status.md` 0.192→0.193、`docs/plan/development-log.md` 0.14→0.15
- [ ] `.ai/sessions/SESSION-20261229-22.md` 交接记录

## 11. 实际改动 / 偏离项（完成后填写）

- 实际改动：`compiler/src/codegen_x64.mtm`（BUG-106 编译期诊断 + BUG-102 POSIX/Windows 目标换行分发）；新增 `tests/functions/err_undeclared_call.mtm`、`tests/hosted_smoke/println_newline.mtm`，修改 `tests/functions/test.py`、`tests/hosted_smoke/test.py`、`tests/cfg/test.py`（仅 L2 POSIX 两条基线哈希重算）；`.ai/bug-log.md`、`.ai/sessions/SESSION-20261229-22.md`、本卡、`docs/plan/status.md` 0.193、`docs/plan/development-log.md` 0.15。
- 红/绿证据：见 §9 与 `SESSION-20261229-22` §2；中途因 `src/lib/buffer.mtm` 的跨单元 `extern realloc` 触发 L2 `cfg` 7 败，按设计复用 `sr_extern_decl_index` 放行后归零，未改 `src/` 白名单外文件。
- 偏离项：无（BUG-102 导致 L2 POSIX `-S` 基线哈希重算已在 §5/§7 白名单与兼容性中预先写明）。
- 提示音：`done`；未解决问题：剩余 Open `BUG-093` / `BUG-099`（第三批）；Windows / Linux 宿主未实机复跑（见交接 §3）。
