---
task_id: TC-0232
title: 清理 Open 缺陷 BUG-097 / BUG-087 / BUG-088（文档站点死循环、C11 INT_MIN 打印、L2 cast 目标诊断）
level: L2
status: Done
created: 2026-12-29T18:58:00+08:00
owner: funnyddq
related: BUG-087, BUG-088, BUG-097, TC-0205, TC-0211, FR-37
---

# TC-0232 — 清理三项低风险 Open 缺陷

## 1. 背景与目标

`.ai/STATUS.md` 尚有 7 项 Open 缺陷。本卡收口其中相互独立、影响面可控的三项：

| 缺陷 | 位置 | 现象 | 根因 |
| --- | --- | --- | --- |
| BUG-097 | `tools/gen_docs_site.py` `render()` 段落分支（L208–L218） | 孤立 `|` 开头行导致 `gen_docs_site.py --check` 98% CPU 死循环 | 表格分支不成立（`TABLE_SEP_RE` 不匹配下一行），段落分支 `while` 首条件即遇 `lines[i].lstrip().startswith("|")` 退出，产生空 `<p></p>` 且 `i` 不前进 |
| BUG-087 | `src/lib/stdio.mtm` `print_int`（L37–L46） | `print(cast(i32, 2147483648u32))` C11 输出 `-8`，L2 输出 `-2147483648` | `n = -n` 对 `INT_MIN` 有符号溢出仍为负，`n >= 10` 假，末位 `48 + n - n/10*10` 得 `48 - 8 - (-214748364) * 10` 的回绕值 `'8'` |
| BUG-088 | `compiler/src/codegen_x64.mtm` AST_CAST 发射入口（L6882） / `src/parser.c` L1572 | `cast(f64, int)` L2 无诊断并产出，C11 报 `cast target must be a pointer, function, or integer type` | L2 未校验 cast 目标类型；浮点转换在设计上走 `to_f32`/`to_f64` 内建，cast 契约只允许 pointer/function/integer |

目标：三项各自补齐回归用例，双前端诊断逐字对齐，不削弱既有断言，不动不变量，收口 `verify.py --bootstrap` 全绿。

## 2. 五要素设计方案

### 2.1 改动点与文件白名单

- `tools/gen_docs_site.py`：在 `render()` 段落分支加进度保证——当 `buf` 为空且当前行未前进时，将该孤立 `|` 行作为普通段落文本消费（至少 `i += 1`），消除死循环。
- `src/lib/stdio.mtm`：`export function print_int(n: int)` 委托 `print_i64(cast(i64, n))`；`print_i64` 保持不变（本卡不扩大到 `i64::MIN`）。
- `compiler/src/codegen_x64.mtm`：在 `AST_CAST` 发射入口对目标类型 tag 做一次校验，非 pointer/function/integer 时调用 `diag::diag_error(np.line, 0, "cast target must be a pointer, function, or integer type")` 并返回，与 C11 `src/parser.c:1572` 文案一致；不改 `parse_type_into` 与 `to_f32`/`to_f64` 内建。
- 测试：`tests/datatypes/test.py` 及新增夹具（至少 1 条 `run` 覆盖 `print(cast(i32, 2147483648u32))` 与边界值、1 条 `compile_error` 覆盖 `cast(f64, x)` 双前端诊断）；`tools/gen_docs_site.py` 新增 `--selftest`（纯内存调用 `render()` 验证孤立 `|` 行即时返回且正常表格渲染字节不变），并由 `tools/verify.py` 文档门禁步骤调用，形成自动回归（不新增外部依赖）。
- 台账：`.ai/bug-log.md`（三项置 Fixed）、`.ai/sessions/` 新会话、`.ai/task-cards/INDEX.md` 与 `.ai/STATUS.md`（`tools/gen_ai_index.py` 生成）、`docs/plan/status.md` / `docs/plan/development-log.md`（按版本锁升版）。
- **不改**：`docs/01-charter.md` 不变量、`src/parser.c`、`docs/03-requirements.md`、`tests/datatypes/` 既有断言、任何 C11 后端 IR 契约。

### 2.2 技术取向

- BUG-097 采用「段落分支保证 `i` 必前进」的最小防御，保持既有表格渲染输出逐字节不变（仅修复畸形输入下的非终止行为）。
- BUG-087 复用既有 `print_i64` 的十进制输出路径，把 `i32` 提升到 `i64` 后再取绝对值，避免新增独立打印算法；`print(n: int)` / `println(n: int)` 均经 `print_int`，一并受益。
- BUG-088 对齐到**更严格的 C11 契约**（L2 拒绝非 pointer/function/integer 目标），而非放宽 C11 支持 `f64` cast：后者会扩大语言与 IR 契约，且 L2 已提供 `to_f32`/`to_f64` 内建处理浮点转换。

### 2.3 兼容性与影响面

- `gen_docs_site.py`：正常文档渲染字节不变（本仓 108 份文档 `docs_site` 0 error 复验）。
- `src/lib/stdio.mtm`：仅 C11 预置库加载，L2 自举编译器源码在 `compiler/src/`，L2 固定点不受影响；只有 `INT_MIN` 的输入输出发生变化，其余整数逐字节不变。
- `codegen_x64.mtm`：L2 自举编译器源码内已核查无 `cast(f64, ...)` 用法（L2 全量 682/682 复验）；新增诊断只影响非法 cast 程序，合法转换不变。由于改动 `compiler/src/`，L2 固定点预计重算并保证 `l2_stage2 == l2_stage3` 收敛。

### 2.4 被否决方案及理由

- **否决 A（BUG-088）**：放宽 C11 `src/parser.c` 允许 `cast(f64, ...)` 并扩展 IR 转换。理由：扩大公开语言契约与 `docs/06-low-level-design.md` 的 cast 语义，触及 L2/L3 范围，且 L2 已有 `to_f32`/`to_f64` 专用内建。
- **否决 B（BUG-087）**：在 `print_int` 内特判 `n == -2147483648` 直接输出字面量。理由：特例补丁不消除 `-n` 的溢出根因，且难扩展到其它最小负值场景。
- **否决 C（BUG-097）**：仅在 `docs/plan/risks.md` 文档侧删空行、不改工具。理由：BUG-097 已按此方式临时规避，但工具仍会在任意畸形文档上挂死，未修根因。

### 2.5 验证方式与期望值来源

- 基线（改前现跑）：`python3 tools/test.py -c datatypes` → **47/47 PASS**；`python3 tools/gen_docs_site.py --check` → **0 error**；整体基线 C11 858/858、L2 682/682（`f316376`）。
- 绿判据：`python3 tools/verify.py --bootstrap` → `VERIFY OK`（文档门禁 + C11 全量 0 Failed + L2 12 模块固定点 + L2 全量 0 Failed）；三缺陷专项红→绿对照实测记录。
- 期望值来源：BUG-087 期望 `-2147483648` 来自 L2 既有行为与 `i32` 数学定义；BUG-088 期望诊断文案来自 C11 `src/parser.c:1572` 与 BUG-088 登记；BUG-097 期望「即时返回、不挂死、正常文档渲染不变」来自 `render()` 契约与 108 份文档站点门禁。

## 3. 验收结果

红→绿对照（新增用例，未放宽既有断言）：
- BUG-097：`render("| orphan")` 在 5s 子进程超时下挂死 → `gen_docs_site.py --selftest` → `OK`（即时返回 `<p>| orphan</p>`）。
- BUG-087：C11 `datatypes/test_print_int_min` 期望 `-2147483648\n-2147483647`，红实测 `-8\n-2147483647` → 修复后 C11 `datatypes` 49/49。
- BUG-088：L2 `datatypes/err_cast_to_f64` 期望诊断 `cast target must be a pointer, function, or integer type`，红实测无诊断 → 修复后 L2 `datatypes` 49/49。

`python3 tools/verify.py --bootstrap` → 退出码 `0`（`VERIFY OK`）：
- `check_docs`: 0 error / 0 warning；`doc_version`: 0 error（108 份）；`gen_docs_site --selftest`: OK；`docs_site`: 0 error
- C11 全量：**860/860 PASS**（49 套件，Wall 116.8s）
- L2 自举固定点：`l2_stage2 == l2_stage3`（12 modules），Mach-O SHA-256 `39139E83B324AEA26A95E9255425EFF397BE4239F00C065BC76356112E87702E`
- L2 全量复验：**684/684 PASS**（49 套件，Wall 122.0s）

## 4. 未验证面

- `print_i64` 自身的 `i64::MIN` 取负溢出未处理（超出 BUG-087 的 `i32` 范围）；Windows / Linux 宿主本轮未实机复跑，三处改动均为平台无关逻辑但需对应宿主 `verify.py --bootstrap` 复核。
