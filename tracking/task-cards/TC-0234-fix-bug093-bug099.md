---
task_id: TC-0234
title: 清理第三批 Open 缺陷 BUG-093 / BUG-099（枚举负载规范名匹配、L2 库模块跨库同名导出 mangle）
level: L2
status: Confirmed
created: 2026-12-29T20:30:00+08:00
owner: funnyddq
related: BUG-093, BUG-099, TC-0079, TC-0081, TC-0211, TC-0232, TC-0233, FR-17, FR-34, FR-37, ADR-0005, ADR-0048
---

# TC-0234 — 清理第三批 Open 缺陷（BUG-093 / BUG-099）

## 1. 背景与目标

`.ai/STATUS.md` 剩余 2 项 Open 缺陷（第一批 `TC-0232`、第二批 `TC-0233` 已收口），本卡为**第三批**。动手前实测确认了当前归属与最小复现：

| 缺陷 | 台账记录 | 当前 HEAD 实测 | 根因 |
| --- | --- | --- | --- |
| BUG-093 | L2 库模块局部枚举变量作 `Result::Err` 负载报 `payload type mismatch` | L2 **已通过**（`std_sys` 16/16，含把 `src/lib/sys.mtm` `__err_result` 恢复为 `let e: SysError = __err_from_raw(raw); Result::Err(e)` 的实测）；**C11 失败**（`std_sys` 1/16，诊断 `payload type mismatch in argument 1 of enum variant 'core__Result::Err'`） | C11 `src/module.c` 在解析期用短名 `SysError` 实例化 `core__Result__T8902e9c3`，`variant_payload_struct_names[Err][0] = "SysError"`；parser 注册的短名枚举与模块重写后的规范名 `std_sys__SysError` 同时留在 `g_enum_defs`（两者 `pre_registered=0`），`agg_names_equal` 依赖 `enum_registry_resolve_name("SysError")` 精确命中短名条目，无法等价于规范名；L2 用 ADR-0048 聚合下标身份，两侧同指一个 `ei` |
| BUG-099 | L2 库模块导出符号共享扁平常量命名空间，跨库同名函数链接期 `LK004` | 稳定复现：两库模块位于含 `src/lib` 的路径并导出同名 `clash`，C11 通过、L2 报 `tatum-link: error[LK004]: symbol 'clash' is defined more than once` | `compiler/src/main.mtm` 把库单元 `in_mods[ai] = -1`（为绕过 `check_cross_mod_vis` 私有符号误报，见 TC-0081），导致 `sr.sym_mod = -1`，TC-0079 的 `sr_sym_is_cross_mod` 跳过 `m < 0`，跨库同名导出不加 `mtm_m<idx>__` 前缀 |

目标：让「局部枚举变量作 `Result::Err` 负载」在双前端均通过并移除 `src/lib/sys.mtm` 的规避分支；让 L2 库模块同名导出按确定性模块前缀消解 `LK004`，同时保持库单元私有符号可见性语义、L2 12 模块固定点收敛与 `verify.py --bootstrap` 全绿。不改不变量、不改公开语言契约/CLI/IR。

## 2. 依据（原文引用）

- `docs/01-charter.md` I-05：「输出确定性：自举 stage1 与 stage2 的汇编 SHA256 一致」；I-10：「语言行为、跨模块契约、后端接口的变更必须先有 `Accepted` ADR」——本卡对齐既有 FR-17 / TC-0079 / ADR-0005 与 ADR-0048 契约，不新增架构决策
- `docs/03-requirements.md` FR-17：「模块系统：`module name;`、`import "path" [as alias];`、`export`；合并时顶层符号改名 `<模块>__<原名>`；私有符号跨模块访问报错」
- `docs/03-requirements.md` FR-34 / ADR-0048：聚合负载按名义类型（结构体/枚举注册身份）精确匹配
- `docs/03-requirements.md` FR-37：「自举与固定点：Windows 与 Linux 自举前端可由前一阶段编译；相邻阶段汇编/目标固定点一致」
- `docs/06-low-level-design.md` §12：「跨模块模板可见性……禁止仅按名字返回首个命中；查找必须遍历全部同名条目并经 `mono_node_can_see_tmpl` 校验导入闭包可达性」；「共享符号表 `sym_kind`：`sym_kind = 3` 专用于 freestanding `extern` 声明汇总，不参与定义符号查找、歧义判定、跨模块同名改名、裸标识符判定与私有访问校验」
- `.ai/bug-log.md` BUG-093、BUG-099；`.ai/task-cards/TC-0079-l2-module-symbol-mangling.md`（`mtm_m<idx>__` 只修饰冲突符号以保护固定点）、`TC-0081-l2-compiletime-module-diagnostics.md`（`in_mods = -1` 的私有可见性回归修复）、`TC-0211`（BUG-093/099 发现与规避）

## 3. 变更级别与理由

L2：跨 C11 前端 `src/ir/irgen.c`、L2 自举前端 `compiler/src/{main,codegen_x64}.mtm` 与预置库 `src/lib/sys.mtm`，改变 L2 生成物与固定点 SHA-256；对齐既有 FR-17 / ADR-0048 契约，不改公开语言契约、CLI、IR 契约与不变量。按 AGENTS.md §6.2 需任务卡 + 五要素方案。

## 4. 加载的上下文

- [x] `AGENTS.md`、`.ai/STATUS.md`、`.ai/bug-log.md`（BUG-093 / BUG-099）
- [x] `docs/01-charter.md`、`docs/03-requirements.md`（FR-17/34/37）、`docs/06-low-level-design.md`（§12）、`docs/adr/0005-*`、`docs/adr/0048-*`
- [x] `src/ir/irgen.c`（`agg_names_equal`、`resolve_payload_enum_variant`、`enum_payload_type_match`）、`src/ast.c`（`enum_registry_register`/`register_pre`/`resolve_name`）、`src/module.c`（`rewrite_type_slot`、`register_module_types`）、`src/lib/sys.mtm`（`__err_result`）
- [x] `compiler/src/main.mtm`（`unit_effective_mod`、`resolve_all_imports`、`in_mods` 分配、manifest 输入追加）、`compiler/src/codegen_x64.mtm`（`StructReg`、`sr_register_sym`、`sr_sym_is_cross_mod`、`sym_is_cross_mod`、`sym_owner_mod`、`ab_mod_prefix`、`check_cross_mod_vis`、`sym_is_ambiguous`）
- [x] `.ai/task-cards/TC-0079-*`、`TC-0081-*`、`TC-0211-*`、`TC-0233-*`，`tests/modules/test.py`、`tests/std_sys/test.py`、`tools/verify.py`、`tools/bootstrap.py`

## 5. 允许改动的文件（白名单）

- `src/ir/irgen.c`：BUG-093 `agg_names_equal` 处理枚举短名占位与模块规范名后缀匹配
- `src/lib/sys.mtm`：`__err_result` 恢复为局部枚举变量写法并移除 BUG-093 规避注释（作为双前端回归路径）
- `compiler/src/main.mtm`：BUG-099 库单元 `in_mods` 分配唯一模块索引、`unit_effective_mod` 同步、登记库模块标记
- `compiler/src/codegen_x64.mtm`：BUG-099 `StructReg` 库模块标记与 `check_cross_mod_vis` 跳过库符号私有检查
- `tests/modules/` 下新增 BUG-099 跨库同名导出夹具与 `test.py` 用例（双前端）
- `tests/cfg/test.py`：仅重算因 L2 编译器源码变化而改变的 L2 POSIX 全文件 `-S` 基线 SHA-256（如有；断言强度不变）
- `.ai/bug-log.md`：BUG-093 / BUG-099 置 `Fixed`（如实标注 BUG-093 当前实际失败端为 C11）
- `.ai/task-cards/TC-0234-fix-bug093-bug099.md`、`.ai/sessions/SESSION-20261229-23.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`、`.ai/STATUS.md`（后三份由 `tools/gen_ai_index.py` 生成）
- `docs/plan/status.md`（`version` +0.1）、`docs/plan/development-log.md`（`version` +0.1）：记录实测与新固定点 SHA-256

## 6. 明确禁止

- 不改 `docs/01-charter.md` 不变量、`AGENTS.md` 红线、公开 CLI / IR 契约
- 不削弱、不删除、不跳过任何既有测试与断言；不新增 `sym_kind` 取值
- 不改 `enum_registry_resolve_name` 的全局优先级（保留根文件本地精确同名枚举优先规则）
- 不删除或修改 `src/lib/sys.mtm` 之外的既有标准库导出名

## 7. 五要素设计方案（写实现代码前定稿）

1. **改动点与文件**：见 §5 白名单，核心 4 个源文件 + 双前端回归用例。
2. **技术取向**：
   - BUG-093：`agg_names_equal` 在 `TYPE_ENUM` 且 `ca != cb` 时增加局部判定——若 `a` 精确命中自身注册表短名占位且 `b` 以 `__<a>` 结尾（或对称），视为同一名义枚举类型；不改 `enum_registry_resolve_name` 全局行为。
   - BUG-099：库单元 `in_mods[ai]` 从 `-1` 改为唯一正索引 `ai`（`unit_effective_mod` 同步返回唯一索引），让 TC-0079 的 `mtm_m<idx>__` 冲突前缀机制覆盖库模块；在 `StructReg` 新增 `mod_is_lib` 标记数组与 `sr_register_lib_mod`/`sr_mod_is_lib`，`check_cross_mod_vis` 跳过库模块符号的 `foreign_private` 判定以保住 TC-0081 的「库符号同 package」语义；`sym_is_ambiguous` 保持库模块参与，双前端对裸名跨库冲突均报 `ambiguous symbol`。
3. **兼容性与影响面**：BUG-093 只放行短名占位与唯一规范名后缀匹配，不放行两个不同模块的规范名互用；BUG-099 仅给跨库同名冲突符号添加确定性前缀，唯一名（含 L2 编译器自身）保持裸名，固定点可重算收敛；L2 多单元链接名变化仅限跨库重名场景。
4. **被否决方案**：
   - 否决「给库单元 `in_mods` 分配负数唯一索引」：`ab_mod_prefix` 会拼出非法标识符 `mtm_m-2__`，且 `sym_mod >= 0` 系列判定需全面改写。
   - 否决「改 `enum_registry_resolve_name` 让短名占位总让位规范名」：违反 `src/ast.c:1149` 明确保留的「根文件本地精确同名 enum 优先于规范名后缀匹配」规则，存在全局回归风险。
   - 否决「另设 `sym_unit` 独立单元身份做 mangle」：与 TC-0079 的 `mtm_m<idx>__` 命名体系分叉，长期维护两套模块身份。
5. **验证方式与期望值来源**：
   - 红：恢复 `src/lib/sys.mtm` `__err_result` 局部枚举变量写法后 C11 `std_sys` **1/16**（`payload type mismatch in argument 1 of enum variant 'core__Result::Err'`）；新增 BUG-099 双库夹具 L2 报 `tatum-link: error[LK004]: symbol 'clash' is defined more than once`、C11 通过。
   - 绿：新增用例双前端通过，`std_sys` 双前端 **16/16**；`python3 tools/verify.py --bootstrap --force` → VERIFY OK（C11 全量 0 Failed、L2 12 模块固定点 `l2_stage2 == l2_stage3`、L2 全量 686+N 0 Failed）；`python3 tools/gen_ai_index.py` 与 `python3 tools/verify.py --gates-only` 通过。期望值来源于 C11 既有 FR-17/ADR-0048 行为与 TC-0079 既有前缀规则。

## 8. 测试计划（先于实现填写）

- `tests/std_sys`：把 `__err_result` 恢复为局部枚举变量写法，由既有 16 条双前端实跑用例覆盖 BUG-093（红：C11 1/16；绿：双前端 16/16）
- `tests/modules/`：新增 2 个位于含 `src/lib` 路径的库模块夹具（导出同名 `clash` + 各自 `use_a`/`use_b`）与 1 条 `run` 用例（断言使用各自真实返回值），双前端覆盖 BUG-099（红：L2 `LK004`；绿：双前端输出一致）

## 9. 验收

- [x] 红阶段：BUG-093 C11 `std_sys` 1/16（`payload type mismatch in argument 1 of enum variant 'core__Result::Err'`，L2 16/16 通过）、BUG-099 L2 `tatum-link: error[LK004]: symbol 'clash' is defined more than once` 均实测记录
- [x] 绿阶段：BUG-093 双前端 `std_sys` 16/16；BUG-099 双前端 `tests/modules/test_lib_module_clash.mtm` 输出 `11\n22`（L2 `modules` 25/25、`cfg` 46/46）
- [x] `python3 tools/verify.py --bootstrap --force` 通过（L2 全量 **687/687 PASS**、49 套件、Wall 138.5s；固定点 `l2_stage2 == l2_stage3`，Mach-O SHA-256 `E05DC7C2074D5A98B3575C06822871F97720E7181F95FD1CA4138869D92C715D`；C11 全量 0 Failed，基线 862 + 新增 1 = 863，本轮终端仅保留尾段未捕获 C11 汇总行）
- [x] `python3 tools/gen_ai_index.py` 与 `python3 tools/verify.py --gates-only` 通过
- [x] 受控文档已 `+0.1` 升版且本卡只升一轮（`status.md` 0.193→0.194、`development-log.md` 0.15→0.16）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 10. 实际改动 / 偏离项（完成后填写）

- 根因修复：`src/ir/irgen.c` `enum_short_vs_canonical` + `agg_names_equal`（BUG-093，C11 侧）；`src/lib/sys.mtm` `__err_result` 恢复局部枚举变量负载并移除规避注释；`compiler/src/main.mtm` 库单元分配唯一 `in_mods[ai] = ai`、新增 `unit_is_lib` 与清单模式库模块登记、`unit_effective_mod` 同步、`sr_register_import_alias` 参数对齐；`compiler/src/codegen_x64.mtm` `StructReg.mod_is_lib`、`sr_register_lib_mod`/`sr_mod_is_lib`、`check_cross_mod_vis`/`ab_fn_sym`/`emit_unit_mod` 库模块守卫。
- 测试：`tests/modules/libclash/src/lib/{clash_a,clash_b}.mtm` 与 `tests/modules/test_lib_module_clash.mtm` 新增，`tests/modules/test.py` 增 1 条 `run` 用例；`src/lib/sys.mtm` 恢复即 BUG-093 回归路径。
- 偏离项：① 台账原判「BUG-093 为 L2 缺陷」，实测更正为 C11 缺陷（L2 通过），修复落在 `src/ir/irgen.c`；② `tests/cfg/test.py` 白名单标注「如有」——L2 POSIX `-S` 基线未变，未改动，`cfg` 双前端 46/46；③ 调试期间临时注释的 `cleanup_tmp_work_dir()` 已恢复。
- 文档：`.ai/bug-log.md`（BUG-093/099 置 `Fixed`，Open 清零）、`docs/plan/status.md` 0.193→0.194、`docs/plan/development-log.md` 0.15→0.16、`.ai/sessions/SESSION-20261229-23.md`。
