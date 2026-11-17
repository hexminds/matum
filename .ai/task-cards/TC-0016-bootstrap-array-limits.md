---
card_id: TC-0016
title: 自举前端固定数组上限登记与超限显式终止（T-08）
level: L1
status: Done
owner: funnyddq
created: 2026-11-17
related_fr: [NFR-05, FR-27]
related_adr: []
related_task: [T-08]
---

# TC-0016 自举前端固定数组上限登记与超限显式终止

## 目标

自举前端（根目录 `matumc.mtm`，编出来的 `bootstrap/stage1.exe`）有 52 个定长数组当符号表用，全部没有边界检查。溢出后不是报错，而是**写进相邻的全局数组**，于是「轻微超限看起来正常、越界越多才开始破坏别的表」，退出码始终是 0。这违反 NFR-05「容量不足显式终止而非静默截断」。

本卡做两件事：把这些上限**登记成可查的一行一行的表**（谁有护栏、谁没有、溢出会怎样），并在写入点加上检查，把静默截断改成显式报错。

## 依据（原文引用）

- NFR-05：「内存与资源：显式分配/释放，无泄漏与重复释放；容量不足显式终止而非静默截断」，验收方式「代码审查 + `memory/` 套件；`grow_array` 失败即终止」。
- GAP-02（`07-traceability.md`）：「自举前端固定数组上限（`tok_*` 65536、`loc_*` 512、`glob_*`/`fn_*` 256）无超限行为约定」；TC-0011 已部分收窄为「门槛是输入文件 131071 字节」，但 `tok_*`/`loc_*` 的超限行为仍无约定。
- 设计章节：`06-low-level-design.md` §6 诊断契约（诊断形状）、§1.1 内联汇编契约（相邻小节的写法规格）。
- ADR：无（L1；见下节理由）。

## 变更级别与理由

**L1**。不改语言语法与语义，不改 IR 指令集，不改后端契约与调用约定；只给自举前端已有的固定数组加边界检查，并把违反 NFR-05 的静默截断改成显式报错。诊断形状沿用 `06` §6 已有的 `error: <原因>` 口径，不引入新格式。

I-10 约束的是「语言行为、跨模块契约、后端接口」的变更，本卡三者都不涉及，因此不需要 ADR；但**自举固定点 SHA256 会变**（`matumc.mtm` 源码改动），这是 I-05 允许的，要求 stage1 = stage2 仍然成立。

## 加载的上下文

- [x] `AGENTS.md`
- [x] `documents/03-requirements.md`（NFR-05、FR-15/FR-27）
- [x] `documents/06-low-level-design.md` §6 诊断契约
- [x] `documents/07-traceability.md`（GAP-02 行）
- [x] `documents/plan/roadmap.md`（T-08）、`documents/plan/status.md` §5
- [x] `matumc.mtm`（全局缓冲区、`lex`、`loc_add`/`glob_add`/`fn_add`、`out_append*`、`main`）
- [x] `tests/bootstrap/test.ps1`（stage1 段的断言方式）

## 审计结果（本卡的事实基础，2026-11-17T23:0x 实测）

`bootstrap/stage1.exe`（266 752 B，`2026-11-17T22:12`）逐条喂超限输入：

| 表组 | 容量 | 写入点 | 实测行为 |
| --- | --- | --- | --- |
| `src_buf` | 131 072 B | `main` 读输入 | **唯一有护栏**：文件 > 131 071 B 打印 `error: input file exceeds 131071 bytes` 并 exit 1。**stdin 路径（`getchar` 循环）完全无检查** |
| `tok_types`/`tok_str_start`/`tok_line` | 各 65 536 | `lex()` | **可达且已被证伪**：合法程序 + 66 000 个 `;` → 退出码 0、无诊断，`answer PROC` **从产物中消失**（对照：不补 `;` 的同源文件里有） |
| `loc_*`（6 个） | 各 512 | `loc_add` | 600 个局部变量：exit 0、无诊断、产物 145 KB「看起来正常」 |
| `struct_*`（4 个） | 各 64 | 结构体注册 | 70 个结构体：exit 0、无诊断 |
| `field_*`（4 个） | 各 512 | 字段注册 | 无护栏 |
| `glob_*`（6 个） | 各 256 | `glob_add` | 300 个全局：exit 0，`matum_g_g299` 正常出现在产物里；1 600 个全局也仍 exit 0 |
| `fn_*`（5 个） | 256 / 2 048 | `fn_add` | 无护栏 |
| `str_pool` / `rodata_buf` | 524 288 B | `str_alloc` / 常量池 | 无护栏 |
| `out_buf` | 2 097 152 B | `out_append*` | 无护栏（>2 MB 汇编就写穿） |
| `data_buf` / `bss_buf` | 各 131 072 B | `data_append` | 无护栏 |
| `lex_buf` | 4 096 B | `lex` 单 token 缓冲 | 无护栏（超长 token 直接写穿） |

**为什么「轻微超限不报错」**：同一表组的并行数组在 `.bss` 里连续排列且**写入顺序与读取索引用同一套映射**，索引 `i > cap` 的写入落到下一个数组的 `i - cap`，读回来还是它自己，于是自洽。表现为「超了也没事」。危险的是**跨出整组**（`glob_*` 之后是 `fn_name`）以及**写入时机不同步的组**——`tok_*` 三个数组逐 token 顺序写，`tok_types[70000]` 落在 `tok_str_start[4464]` 上、且晚于该位置的真实写入，于是早期 token 的字符串偏移被类型值覆盖，函数名与符号表跟着错位，产物少一个函数但退出码仍是 0。

## 允许改动的文件（白名单）

- `matumc.mtm`
- `tests/bootstrap/test.ps1`
- `tests/bootstrap/gen_limit_input.ps1`（新增，生成超限输入；产物放 `tests/_test_tmp`，不入库）
- `documents/06-low-level-design.md`（新增自举前端资源上限表）
- `documents/03-requirements.md`（NFR-05 验收列补一条）
- `documents/07-traceability.md`（GAP-02 收窄）
- `documents/plan/roadmap.md`（T-08 状态）
- `documents/plan/status.md`
- `.ai/task-cards/TC-0016-bootstrap-array-limits.md`、`.ai/task-cards/README.md`
- `.ai/sessions/SESSION-20261117-04.md`

## 明确禁止

- 不得**扩大**任何数组容量（改 `.bss` 体积与固定点尺寸是另一件事，需另议）。
- 不得改 C 版编译器的上限语义（它用动态扩容，本来就没有固定上限；本轮不动）。
- 不得改语法、IR 指令集、后端契约、调用约定。
- 不得改任何现有用例的期望输出；不得动 `tests/limits` 的 5000 规模用例。
- 通用禁止项见 `AGENTS.md` 红区。

## 实现要点

1. 在 `matumc.mtm` 顶部集中定义容量常量（与数组声明同处，避免「数组改了常量没改」），并提供统一检查入口，例如 `function limit_guard(cur: int, cap: int, what: String): void`：`cur >= cap` 时 `print_str("error: too many " + what + ...)` 并 `exit(1)`（自举前端已有 exit 路径，`main` 返回非 0 即可）。
2. 在**写入点**检查（不是读取点）：`lex()` 推 token 前、`loc_add`、`glob_add`、`fn_add`、`fn_add_param`、结构体/字段注册、`str_alloc`、`data_append`（`data`/`bss`/`rodata` 三处）、`out_append`/`out_append_chars`/`out_append_int` 的写指针推进前、`lex` 的单 token 缓冲。
3. stdin 路径（`main` 的 `getchar` 循环）补 `src_buf` 上限检查，文案与文件路径一致。
4. 文案统一 `error: too many <东西> (limit N)`，风格对齐已有的 `error: input file exceeds 131071 bytes`；不带 `文件:行:`（资源上限没有单一行号）。
5. 生成脚本 `gen_limit_input.ps1` 产出三类输入：token 超限（合法程序 + N 个 `;`）、局部变量超限、全局变量超限；N 由参数给，默认取「刚过限」的最小值。

## 测试计划（先于实现填写）

- 新增：`tests/bootstrap/test.ps1` 的 stage1 段加 3 条断言（`stage1 has no -o`，沿用现有「抓 stdout 文本」的方式）
  - `bootstrap/stage1_limit_tokens`：输入 token 数 > 65 536 → stdout 含 `error: too many tokens`，且**不含** `answer PROC`
  - `bootstrap/stage1_limit_locals`：单个函数局部变量 > 512 → stdout 含 `error: too many local variables`
  - `bootstrap/stage1_limit_globals`：全局变量 > 256 → stdout 含 `error: too many global variables`
- 回归护栏：`bootstrap/bootstrap_test`、`stage1_*` 的 10 条现有用例期望输出不变（正路不碰）。
- 红阶段命令与预期失败：`.\test.ps1 -Category bootstrap`，当前实现无这些文案 → 3 条新断言 FAIL（现有 20 条全 PASS）。

## 验收

- [x] 红阶段：`\test.ps1 -Category bootstrap` → 20/23，3 条 `stage1_limit_*` FAIL（`silent truncation: exit=0, asm written`）
- [ ] 绿阶段：`.\test.ps1` 全绿（记录命令 + 通过数，预期 139 + 3）
- [ ] `.\verify.ps1` 通过
- [ ] `.\bootstrap.ps1 -NoClean`：stage1 = stage2（**值会变**，相等必须成立）
- [x] 受控文档已 `--bump`：03→0.4、06→0.6、07→0.11、roadmap→0.10、status→0.23
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `06-low-level-design.md` §1.2：上限表 + 诊断文案 + 「为什么必须逐个写入点查」
- [x] `03-requirements.md`：NFR-05 验收列补自举前端超限报错与用例名
- [x] `07-traceability.md`：GAP-02 收窄（上限登记 + 3 条用例；剩余项写明不扩容量）
- [x] `plan/roadmap.md`：T-08 完成
- [x] `plan/status.md`：142/142、固定点新值、§3/§5/§7

## 实际改动 / 偏离项（完成后填写）

改动文件：

- `matumc.mtm`：新增 13 个 `cap_*` 常量、`g_fatal` / `g_limit_shown` / `limit_hit(what, cap)`；16 处写入点加检查（`add_token`、`str_alloc`、`out_put`、`data_put`/`bss_put`/`rodata_put`、`loc_add`、`glob_add`、`fn_add`、`fn_add_param`、`parse_struct_decl`（类型 + 字段）、`lex_string`、`lex_ident`、`lex_number`、循环嵌套、`main` 的 stdin 循环、`main` 出口）。`out_append*` 三处写点收敛到新的 `out_put`；`data/bss/rodata` 的 7 个 append 助手与 `emit_global_data` 的两处直写收敛到三个 `*_put`。
- `tests/bootstrap/gen_limit_input.ps1`（新增）：按 `tokens`/`locals`/`globals` 生成刚过限的输入，UTF-8 无 BOM。
- `tests/bootstrap/test.ps1`：stage1 段新增第 3 组断言（3 条），断「有诊断 + 非零退出 + 不留 `.asm`」。
- 受控文档：`06`（新增 §1.2）、`03`（NFR-05 验收列）、`07`（GAP-02）、`plan/roadmap`（T-08）、`plan/status`。

红/绿证据：

| 阶段 | 命令 | 结果 |
| --- | --- | --- |
| 红 | `.	est.ps1 -Category bootstrap`（旧 `stage1.exe`） | 20/23，3 条 FAIL，实际行为均为 `silent truncation: exit=0, asm written` |
| 绿 | `.ootstrap.ps1 -NoClean` + `.	est.ps1` | 固定点 `0580094…F002CD`（stage1 = stage2）；**142/142**、15 套件 |
| 收口 | `.erify.ps1` | `VERIFY OK`；check_docs 0 / doc_version 0（47 份）/ docs_site 0（48 页） |

偏离与说明：

- **没有扩容量**（原计划也未扩）：`cap_*` 与数组声明一一对应，改大小要同步；扩容量会改 `.bss` 体积与固定点尺寸，留待另议。
- **超限后不保证内存里的表仍然正确**：`loc_add`/`glob_add`/`fn_add` 在溢出时返回 `cap - 1`（合法下标，避免二次越界写入），表内容不可信，但因为 `g_fatal` 会让 `main` 在写产物前退出，不会产出半成品汇编；`tests/bootstrap/test.ps1` 的断言把「不留 `.asm`」也锁住了。
- **文案改了两轮**：第一版 `error: too many string literal length` 不通顺，改成 `bytes in a string literal` / `bytes in an identifier` / `bytes in a number literal` / `nested loops`，随后重跑自举（固定点因此变成 `0580094…`）。
- **`fn_add_param` 新增「参数 ≤ 8」的显式上限**：`fn_ptype`/`fn_parr` 是 `[fn*8 + i]`，第 9 个参数本来就会踩到下一个函数的槽位。加了检查后全量无回归。
- **stdin 路径**补了输入上限：此前只有文件路径报 `input file exceeds 131071 bytes`，stdin 直接把 `src_buf` 写穿。

未解决：

- 上限仍是硬编码常量，不随输入规模增长（GAP-02 剩余项）。
- `bootstrap/stage1.exe` 不在版本库里（`bootstrap/` 被 gitignore），用例依赖先跑 `.ootstrap.ps1 -NoClean`；缺失时 suite 会 `[warn]` 并少 13 条。
- 提示音：done。

