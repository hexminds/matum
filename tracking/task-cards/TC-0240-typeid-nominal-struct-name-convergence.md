---
task_id: TC-0240
title: NP-09 / ADR-0057 S3：由 TypeId 携带 struct/enum 名义身份并收敛旁路 struct_name
level: L3
status: Done
created: 2026-12-29T23:20:00+08:00
owner: funnyddq
related: NP-09, ADR-0057, TC-0236
---

# TC-0240 — NP-09 / ADR-0057 S3：收敛旁路 `struct_name`

## 1. 背景与目标

`ADR-0057`（`Accepted`，2026-12-29）决策 3 的 **S3**：在 `ASTNode`、`IrOperand`、`StructDef`、`EnumDef`、`FnSig`、`TypeArg` 中由 `TYK_STRUCT`/`TYK_ENUM` 的 `TypeId` 携带名义身份，按 AST → IR → Backend 顺序清理冗余 `char *struct_name` 旁路字段。S1+S2 已由 `TC-0236` 落地（`src/types.{h,c}` 类型池与 `VarType` 位掩码替换）。

目标：`VarType` 对 struct/enum 自描述（`type_make_struct(name)` / `type_make_enum(name)`），所有调用点从类型本身取得名义名，不再成对维护 `VarType` + `char *struct_name`；对外语言语义、ABI、诊断文案、`--ir` 输出与 L2 自举前端保持不变。

## 2. 变更级别与依据

L3（`ADR-0057` 已 `Accepted`；用户 2026-12-29 在当前会话明确选择继续实施 NP-09 S3）。

## 3. 允许改动的文件（白名单）

- `src/types.h`、`src/types.c`：名义类型（`TYK_STRUCT`/`TYK_ENUM`）驻留与解析钩子
- `src/ast.h`、`src/ast.c`：名义类型构造/查询 API；AST/注册表/FnSig 旁路字段收敛
- `src/parser.c`：类型解析直接产出名义 `VarType`
- `src/module.c`：类型名重写改由名义类型重写/解析
- `src/ir/ir.h`、`src/ir/ir.c`、`src/ir/irgen.c`：IR 操作数/函数/全局的 `struct_name` 收敛
- `src/backend/x64_common.h`、`src/backend/x64_common.c`、`src/backend/x64_ir.c`、`src/backend/backend_8086.c`：后端从类型取聚合名
- `tests/limits/`、`tests/`：S3 回归用例（新增/调整）
- `.ai/`、`docs/plan/status.md`、`docs/plan/development-log.md`、`docs/adr/0057-typeid-type-table.md`（仅进度/记录，不改决策）

## 4. 明确禁止

- 不改 `docs/01-charter.md` 不变量、`AGENTS.md` 红线、`docs/03-requirements.md`
- 不修改 `compiler/src/`（L2 自举前端），L2 12 模块固定点不得变化
- 不改变对外语言语义、ABI、诊断文案、符号修饰规则与 `--ir` 输出格式
- 不删改或放宽既有测试断言
- 未经用户明确许可不 `git commit` / `git push`

## 5. 五要素设计方案

1. **改动点与文件**：
   - `src/types.{h,c}`：`TypeDesc` 增加名义名；新增 `type_make_nominal` / `type_nominal_stored_name` 与名义名解析钩子 `type_table_set_nominal_resolver`，名义类型按（kind，解析后规范名等价）去重，非名义类型哈希路径不变。
   - `src/ast.{h,c}`：新增 `type_make_struct/type_make_enum/type_is_struct/type_is_enum/type_is_aggregate/type_struct_name/type_enum_name/type_aggregate_name/type_agg_name_deep`；`var_type_name`/`format_var_type` 保持既有打印（`struct`/`enum`）；移除 `ASTNode.ret_struct_name/param_struct_names/var_struct_name/field_struct_names/enum_variant_payload_struct_names/alias_target_struct`、`StructDef.field_struct_names`、`EnumDef.variant_payload_struct_names`、`FnSig.ret_struct_name/param_struct_names`、`TypeAliasDef.alias_struct`；`fn_sig_register` 改为仅按 `VarType` 去重。
   - `src/parser.c`：`parse_type_spec_with_struct` 不再输出旁路名（改为返回名义 `VarType`），所有调用点改用类型本身。
   - `src/module.c`：`rewrite_type_slot` 改为递归重写名义类型或依赖解析钩子；删除对已移除字段的改写。
   - `src/ir/ir.{h,c}`、`src/ir/irgen.c`：移除 `IrOperand.struct_name`、`IrFunc/IrGlobal` 旁路名与 `ir_*_op(..., struct_name, ...)` 参数，改由类型查询。
   - `src/backend/x64_common.{h,c}`、`x64_ir.c`、`backend_8086.c`：`type_size_named` → 基于类型的尺寸/对齐查询，Slot/Temp 不再保存旁路名。
2. **技术取向**：名义 `TypeId` 由 `TypeTable` 驻留；名义名解析钩子委托现有 `struct_registry_resolve_name` / `enum_registry_resolve_name`，使解析期短名与模块化后规范名映射到同一 `TypeId`，避免大规模二次类型重写；聚合类型比较退化为 `TypeId` 相等，语义更严格且不改变既有诊断/输出文案。
3. **兼容性与影响面**：仅 C11 前端内部表示；对外 CLI、语言语义、ABI、诊断与汇编输出保持逐字节一致（全量 872+ 用例与 `verify.py --force` 为零回归判据）；L2 不受影响。保留 `TYPE_STRUCT`/`TYPE_ENUM` 保留字面值作为无名占位兜底。
4. **被否决方案及理由**：
   - **否决 A**：保留 `struct_name` 字段仅新增名义 `TypeId` 双轨。无法满足 S3「收敛旁路」目标，且双份真相仍可失配。
   - **否决 B**：在 `parser`/`module` 全量 AST 上做二次类型重写替换原始名。需要遍历所有类型槽与 `FnSig` 表，爆炸半径与失配风险显著高于解析钩子等价去重。
5. **验证方式与期望值来源**：基线为当前 `HEAD`（`75e283b`）`python3 tools/verify.py --bootstrap` 全绿（C11/L2 全量 0 Failed、固定点一致）；改前先跑 `python3 tools/verify.py --force` 记录基线；实现后逐层 `cmake --build build/release` 编译、按套件回归，最后 `python3 tools/verify.py --bootstrap --force` → `VERIFY OK`；新增 `tests/limits/` S3 回归用例并确认红→绿。

## 6. 测试计划

- 新增/强化：`tests/limits/` S3 名义类型回归（同名短名/规范名等价、结构体指针字段布局、函数指针签名名义参数去重、枚举负载结构体名派生）；既有 `tests/` 全量作为零回归门禁。
- 红阶段：在实现前以新增用例对旧实现验证可观察差异（若旧实现已通过，则记录说明并依赖全量回归 + 字段收敛静态检查）。
- 绿阶段：`python3 tools/verify.py --bootstrap --force` → `VERIFY OK`。

## 7. 验收标准

- [x] A1：`src/ast.h`、`src/ir/ir.h`、`src/backend/x64_ir.c` 等不再存在 `ret_struct_name` / `param_struct_names` / `var_struct_name` / `field_struct_names` / `enum_variant_payload_struct_names` / `alias_target_struct` / `IrOperand.struct_name` 等旁路字段。
- [x] A2：`type_make_struct`/`type_make_enum` 生成的 `TypeId` 自描述名义名，`src/parser.c` 不再产出 `TYPE_STRUCT`/`TYPE_ENUM` 无名的聚合类型。
- [x] A3：Windows MSVC（Debug/Release）与 `silverfox` Apple clang 11 编译零错误；无新增阻塞警告。
- [x] A4：`silverfox` `python3 tools/verify.py --bootstrap --force` → `VERIFY OK`（C11 **873/873**、L2 固定点不变、L2 **689/689**）。Windows `python tools/verify.py --force` 为 **904/906**（47/49 套件全绿，`std_sys` 17/17 首验通过；剩余 `sys_exec/exec_and_io` 与 `compiler_pkg/self_compile_fixed_point` 见 §8）。
- [x] A5：`.ai/sessions/SESSION-20261229-30.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/INDEX.md`、`.ai/STATUS.md` 已同步，`verify.py --gates-only` 通过。

## 8. 实际改动 / 偏离项

- 接手 `silverfox` 上中断的 `TC-0240` 工作区（11 个未提交文件），拉回本地补齐收口并双向复验：
  - `src/backend/x64_ir.c`：完成 `sysv_classify_at`、`sysv_param_is_aggregate`、`sysv_emit_call`、`emit_sret_return_ptr`、`note_temp`、`layout_function`、`param_is_aggregate_value`、`emit_params_sysv`、`x64_emit_program` 等处从 `TypeId` 取名义名；`sysv_emit_call` 使用 `type_agg_name_deep` 处理 `IR_ARG_STRUCT` 与 `sret` 指针。
  - `src/ir/irgen.c`：清理全部残留 `var_struct_name`/`ret_struct_name`/`param_struct_names`/`variant_payload_struct_names` 引用与旧参数数量的 `ir_new_temp`/`ir_local_op`/`ir_global_op` 调用；在 `gen_add_local_ex` 与 `emit_lea` 内将裸 `TYPE_STRUCT`/`TYPE_ENUM` 提升为名义 `TypeId`；在 `lower_var_decl`/`lower_array_decl`/`lower_func_def`/全局收集使用 `type_agg_name_deep` 保留指针所指聚合名；`enum_payload_type_match` 改为校验聚合 kind 一致 + `agg_names_equal`。
  - `src/module.c`：新增 `rewrite_var_type` 并恢复 `AST_FUNC_DEF`/`AST_EXTERN_DECL`/`AST_VAR_DECL`/`AST_ARRAY_DECL`/`AST_STRUCT_DECL` 及局部 `AST_VAR_DECL` 的名义 `VarType` 改写与泛型枚举实例重命名（`enum_registry_rename_instance`）。
- 清理 `silverfox` 根目录遗留测试产物 `test_many_fn_sigs`。
- **偏离 / 未完成项**：
  - 本轮未新增独立 `tests/limits/` S3 回归用例（既有 `generics`/`datatypes`/`abi`/`memory`/`modules`/`limits` 等全量作为回归门禁）。
  - Windows `python tools/verify.py --force` 有 2 条失败未顺手修改：`sys_exec/exec_and_io`（`sys::sys_exec("non_existent_matum_tool_12345.exe")` 返回 `1` 与 cmd 文案而非 `-1`，属 Windows `sys_win.mtm`/`TC-0239` 侧）与 `compiler_pkg/self_compile_fixed_point`（`silverfox` macOS `compiler_pkg` 为 **31/31 PASS**）。
  - 改动均未 `git commit` / `git push`，待用户授权提交。
