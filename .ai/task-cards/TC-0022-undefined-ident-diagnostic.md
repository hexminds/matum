---
card_id: TC-0022
title: 未定义标识符在语义阶段报错，不再发 `mtm_g_xxx` 交给汇编器
level: L2
status: Done
owner: funnyddq
created: 2026-12-10
related_fr: [FR-24]
related_adr: []
related_task: []
---

# TC-0022 未定义标识符在语义阶段报错

## 目标

`let x: int = nosuchname;`（`nosuchname` 从未声明）现在编译**成功**，产物里是
`lea rdx, matum_g_nosuchname`（x64）或 `mov ax, [mtm_g_nosuchname]`（8086），错误要到
`ml64`/`link`/`nasm` 阶段才以 undefined symbol 暴露，位置与原因都指向下游工具。
本卡把判定提前到语义阶段：**解析不到任何符号时报 `文件:行: error: undefined symbol 'nosuchname'` 并以非零码退出，不产出汇编。**

## 依据（原文引用）

- FR-24：「诊断：编译失败写 stderr，含文件、行号与原因；退出码非 0；成功时退出码 0」，
  验收「所有 `compile_error` 用例断言 stderr 片段；`--help` 退出码 0」。
- NFR-05：「容量不足显式终止而非静默截断」；NFR-06：「错误信息含行号与原因」。
- 设计：`06-low-level-design.md` §6（诊断口径：有源位置的诊断一律带 `文件:行[:列]`）。
- 缺陷：`.ai/bug-log.md` BUG-013（`Open`，2026-11-18 在 TC-0019 场景中发现）。
- 无需 ADR：不改 IR 指令集、不改调用约定、不改公开语法，只补一处语义判定（L2 需卡，不需新 ADR）。

## 变更级别与理由

**L2**：跨 `src/ir/irgen.c`（判定）与 `bootstrap/matumc.mtm`（自举前端同口径），触及诊断契约与双前端一致性（RISK-01），改固定点。

## 加载的上下文

- [x] AGENTS.md
- [x] `documents/06-low-level-design.md` §6、§11
- [x] `documents/03-requirements.md` FR-24、NFR-05/06
- [x] `.ai/bug-log.md` BUG-013
- [x] `src/ir/irgen.c`（`lower_expr` 的全局回退路径，约 1027 行）、`src/module.c`（`resolve_value_symbol`）
- [x] `matumc.mtm`（`glob_find` 的 6 处回退调用：1390/1401/1409/1444/1503/1580/1607/1706/2479/2602）

## 允许改动的文件（白名单）

- `src/ir/irgen.c`、`src/ir/irgen.h`（新增一个"符号必须存在"的查找辅助与 `irgen_error_at` 调用）
- `src/module.c`（仅在需要暴露"符号是否存在"的查询时）
- `matumc.mtm`（把 6 处 `l<0 → glob_find` 的回退收敛成一个 `sym_resolve()`，返回 局部/全局/函数/类型/未知）
- `tests/datatypes/` 或新建 `tests/modules/` 下的 2 条 `compile_error` 用例（C 前端）
- `tests/bootstrap/meta.json`、`tests/bootstrap/bootstrap_test`（stage1 侧 1～2 条同口径断言）
- 受控文档：`documents/06-low-level-design.md`（§6 补一条"未声明标识符属语义错误"）、
  `documents/07-traceability.md`（FR-24 行的用例列）
- `.ai/bug-log.md`（BUG-013 转 `Fixed`）、`.ai/task-cards/README.md`、`.ai/sessions/` 新一篇

## 明确禁止

- 不得改 IR 指令集、`Backend` 契约、调用约定、公开语法。
- 不得把判定推到"只报第一个错误就停"以外的行为变化；不得改变既有错误文案。
- 不得放宽既有 156 条用例的期望输出；不得用"就让它链接失败"结案。
- 不得在未确认的情况下把 `matumc.mtm` 的**容量上限**或数据结构改成动态（T-08 的剩余项，另议）。

## 实现要点

1. **判定点只有一处**：`lower_expr` 在"非局部 → 非全局数组 → 全局标量"这条回退链的末端，
   发 `ir_global_op` 之前先查 `is_known_symbol(name)`；四种解析结果（局部 / 全局 / 函数 / 类型）
   任一命中即放行，全落空才报错。函数名当值使用（取地址）与类型名的既有路径都要保留。
2. **必须在模块合并之后判定**：`module.c` 已把导入符号改名成 `<模块>__<原名>`，
   检查要在改名后的名字上做，否则会把合法的模块限定名误判成未定义（`modules/` 13 条用例是回归网）。
3. **诊断形态**：`irgen_error_at(node, "undefined symbol '%s'")`，走既有 `diag_error` 出口，
   行号取 `AST_IDENT` 的 `node->line`（TC-0014 已铺好）。
4. **自举前端同口径**：把重复的 `let l = loc_find(); if (l < 0) { let g = glob_find(); … }`
   收敛为 `sym_resolve(name_off, line)`，返回 1=局部 2=全局 3=函数 4=类型 0=未知；
   `diag_begin(line)` + `error: undefined symbol '…'`。**这是本卡最大的一块重复劳动，先收敛再改判定**。
5. **固定点会变**（`matumc.mtm` 改动），卡里要求记录新 SHA 并在 `plan/status.md` §2 更新历史值。

## 测试计划（先于实现填写）

- 新增用例：
  - `modules/undefined_ident`（`compile_error`，断言 `undefined_ident.mtm:7: error: undefined symbol 'nosuchname'`）
  - `modules/undefined_ident_in_expr`（`compile_error`，`1 + nosuch`，锁住"表达式内部也要报"）
  - `bootstrap/stage1_undefined_ident`（stage1 侧同口径，断言 `文件名:行:` + 文案）
- 红阶段命令与预期失败：`.\test.ps1 -Category modules` → 两条用例 FAIL（现行为 `exit=0`，产物照写）；
  `.\test.ps1 -Category bootstrap` → stage1 那条 FAIL（`silent pass: exit=0, asm written`）。
- 回归重点：`modules/`（13 条，模块限定名与别名）、`functions/test_overload*`（5 条，重载与歧义）、
  `datatypes/test_type_aliases`（类型名当值）、`class/`（16 条，`self`/`new` 的类型解析）。

## 验收

- [ ] 红阶段：三条用例先红（记录命令 + 失败数）
- [ ] 绿阶段：`.\test.ps1` 全绿（记录通过数，预期 159/159）
- [ ] `.\verify.ps1` 通过；文档门禁 0/0/0
- [ ] `.\bootstrap.ps1 -NoClean` 固定点自洽（stage1 = stage2，**新 SHA 记入卡末与 status §2**）
- [ ] BUG-013 转 `Fixed` 并写明修复提交
- [ ] 受控文档已 `--bump`（06、07），本卡只升一轮
- [ ] 提示音：done

---

## 实际改动 / 偏离项（2026-12-10，提交 `258d51b`）

**改动**

| 文件 | 内容 |
| --- | --- |
| `src/ir/irgen.c` | 新增 `is_global_var()`、`ident_is_known()`、`undefined_ident_error()`；`lower_ident` 在全局回退链末端判定 |
| `matumc.mtm` | `load_ident` 增 `line` 形参（调用点传 `tok_line[tok_pos - 1]`）、尾部改报 `undefined symbol` 并置 `g_fatal`；新增 `print_pool_name()` |
| `tests/modules/undefined_ident.mtm`、`undefined_ident_expr.mtm`、`tests/modules/test.ps1` | 2 条 `compile_error`，断言带 `文件名:行:` |
| `tests/bootstrap/stage1_undefined_ident.mtm`、`tests/bootstrap/test.ps1` | stage1 侧 1 条同口径断言 |
| `documents/06-low-level-design.md`（0.11→0.12）、`documents/07-traceability.md`（0.13→0.14）、`documents/plan/status.md`（0.35→0.36） | 诊断契约、FR-24 用例列、运行数字与固定点 |
| `.ai/bug-log.md` | BUG-013 → `Fixed` |

**证据**

- 红阶段：`.\test.ps1 -Category modules` → **13/15（2 FAIL）**，旧行为 exit 0、产物照写。
- 绿阶段：`.\test.ps1` → **159/159（16 套件）**；`.\bootstrap.ps1 -NoClean` → `4E495AFA…7BBA6C`，stage1 = stage2。

**偏离项（3 条，均为收敛范围）**

1. **没做 `sym_resolve()` 收敛**。原计划把自举前端 6 处 `loc_find → glob_find` 回退统一成一个解析器；实测只需在 `load_ident` 出口判定即可覆盖「标识符当值」的全部路径，其余入口（函数调用、字段访问、赋值）本来就已有各自的诊断（`call to undeclared function`、`unknown field in field access`）。**未改**这些路径，避免为一致性而重构无缺陷代码。
2. **`print_char` 换成 `print_chars`**。stage1 的前导库只提供 `str_len / print_str / print_chars / print_int / println / print`（外加 `read_file_arg`），调 `print_char` 会在自举链里变成未定义符号 `matum_fn_print_char`——这是 RISK-01 双前端差异的又一处实证，已写进 `matumc.mtm` 注释与 `06` §6。
3. **Debug 产物本轮未单独取**。`bootstrap.ps1` 最后重建 Release 并覆盖同一输出路径，全量跑的是 Release 218 624 B；Debug 留在复基线时的 437 760 B 记录里，status §1 已注明口径。

**遗留（不属本卡）**：`lower_struct_base` 对「未声明对象的字段访问」不判定，但该路径已被 `unknown field in field access` 覆盖（实测 `nosuch.x` 报错），没有实际漏洞。

**固定点新值**：`4E495AFA0C283DAF8BD925234B8F9CFBF475FE9196BAFBB57F109ABC637BBA6C`（旧 `0580094…F02CD`）。
