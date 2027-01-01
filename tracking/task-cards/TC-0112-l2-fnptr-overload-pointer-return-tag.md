---
card_id: TC-0112
title: 修复 L2 函数指针返回 pointer(T) 参与重载取址消歧时返回 tag 漏匹配（BUG-022）
level: L2
status: Confirmed
owner: funnyddq
created: 2026-12-21
related_fr: [FR-13]
related_adr: [ADR-0026]
related_task: [T-19]
---

# TC-0112 修复 L2 重载取址消歧的函数指针返回 tag 比对（BUG-022）

## 目标

修复 TC-0111 暴露的遗留缺陷 BUG-022：L2 自举前端在**同名重载函数取址消歧**时，函数类型 `function(T1, ...): pointer(T)` 的返回 tag 取自 `elem_tok`（最内层元素，如 `byte` → TY_U8），而函数定义侧 `fn_ret_type` 为 TY_PTR，导致候选被误判不匹配并报 `no overload matches function pointer type`。C11 前端同场景通过，违反 I-05 双前端同口径。

具体：

1. 同名重载 + `cast(function(int): pointer(byte), address(pick))` 在 L2 下须选中 int 参数版本，行为与 C11 一致。
2. 返回 tag 推导须依据函数类型节点的 `ptr_depth > 0 → TY_PTR`，不得只看 `elem_tok` 的最内层元素。
3. 同步核对函数指针变量的 `loc_fn_ret` / `glob_fn_ret` 记录路径，避免同一编码口径不一致。
4. 双前端固定点（`bootstrap.ps1` 12 模块 SHA256）保持一致。

**本卡不做**：不改函数指针重载的**参数**复合类型比对（C11/L2 均有既存问题，另记账）；不引入 trait/Allocator/Result；不改 C11 前端；不改 IR 编码与调用约定。

## 授权

用户 `2026-12-21T21:21:41+08:00` 指令「BUG-022 先修了再 push」，直接授权本卡开工与后续 push。

## 依据

- `.ai/bug-log.md` BUG-022（`2026-12-21T21:20:00+08:00`，Open）：根因、影响面与建议修法。
- `docs/adr/0026-restricted-function-pointers.md`（Accepted）决策第 9 条：C11 与 L2 同步实现、固定点复验通过。
- I-05：C11 前端与 L2 自举前端必须同口径。
- I-06：新能力须有正例 + `compile_error` 负例，负例断言诊断片段。

## 加载的上下文

- [x] `.ai/bug-log.md` BUG-022
- [x] `.ai/task-cards/TC-0111-l2-fnptr-pointer-return-parse.md`（前置切片）
- [x] `compiler/src/parser.mtm`（`parse_type_into` 函数类型分支，131–177 行；pointer 分支 266 行起）
- [x] `compiler/src/codegen_x64.mtm`（`node_type_tag` 756、`type_tok_tag` 785、`fn_var_ret_tag` 2340、`fn_type_matches_func` 3133、`emit_fn_addr_typed` 3153）
- [x] `tests/functions/`（`test_fp_overload_cast.mtm`、`err_fp_overload_uncast.mtm`、`test.ps1`）

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`（主修：返回 tag 推导与消费点）
- `tests/functions/`（新增正例与负例、`test.ps1` 登记）
- `.ai/bug-log.md`（BUG-022 状态更新 + 相邻问题记账）
- `.ai/task-cards/TC-0112-*.md`（本卡）
- `docs/plan/status.md`（若需登记实测数字）

## 明确禁止

- 不得改 `src/parser.c` / `src/codegen*.c` 等 C11 前端（C11 本场景已正确）。
- 不得改 IR 指令集、后端发射、调用约定。
- 不得放宽重载规则或削弱既有测试（尤其 `err_fp_overload_uncast.mtm` 负例）。
- 不得顺手修函数指针**参数**复合类型比对（双端既存问题，另开卡）。
- 不得跳过门禁、`--no-verify` 或手改 `results.json`。

## 复现证据（红阶段前，2026-12-21T21:22+08:00）

```
# C11：exit=0
./build/matumc.exe -S -c .spike_tmp/ovl2_c.asm .spike_tmp/ovl2.mtm
# L2：ovl2.mtm:9: error: no overload matches function pointer type 'pick'
./bootstrap/l2_stage3.exe -S -c .spike_tmp/ovl2_l2.asm .spike_tmp/ovl2.mtm
```

用例形状：`pick(int): pointer(byte)` 与 `pick(String): pointer(byte)` 重载，
`cast(function(int): pointer(byte), address(pick))` 须选中 int 版本。

## 实现要点

1. 在 `codegen_x64.mtm` 增加统一的函数类型返回 tag 推导（如 `fn_type_ret_tag`）：`ptr_depth > 0` 返回 `TY_PTR()`，否则 `type_tok_tag(cg, elem_tok)`。函数类型节点判空返回 `TY_I32()`。
2. `fn_type_matches_func` 第 3147 行改用该推导（核心修复）。
3. 同步把 `loc_fn_ret` / `glob_fn_ret` 的三处写入（约 4688 / 5026 / 6995 行）改用该推导，保持同一口径；须在绿阶段确认无回归。
4. 不改 `fn_type_arg_tag` 与 `fn_type_matches_func` 的参数比对分支。
5. 改动 L2 codegen 后必须 `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 复验 12 模块固定点（I-05）。

## 测试计划（先于实现填写）

- `tests/functions/test_fp_overload_pointer_return.mtm`（正例，run）：两个 `pick` 重载均返回 `pointer(byte)`，int 版本返回非 null、String 版本返回 null；经 `cast(function(int): pointer(byte), address(pick))` 取址并调用，输出 `1`（证明选中 int 版本）。
- `tests/functions/err_fp_overload_pointer_return.mtm`（负例，compile_error）：同形重载但目标类型为 `function(i64): pointer(byte)`，两前端均须报错；断言诊断片段（L2 为 `no overload matches function pointer type`，C11 为 `cannot take address of overloaded function`），测试框架按 C11 口径断言。
- 红阶段：L2 对正例报 `no overload matches function pointer type`，C11 对正例 exit=0；负例双前端均报错。
- 绿阶段：双前端对正例均 exit=0、`test.ps1 -Category functions` 全绿；L2 固定点一致；`verify.ps1` 全绿。

## 验收

- [x] 红阶段失败已记录（命令 + 报错）
  - `./build/matumc.exe -S -c ... test_fp_overload_pointer_return.mtm` → exit=0
  - `./bootstrap/l2_stage3.exe -S -c ... test_fp_overload_pointer_return.mtm`（修复前）→ `error: no overload matches function pointer type 'pick'`
  - 负例双前端均报错：C11 `cannot take address of overloaded function 'pick'`，L2 `no overload matches function pointer type 'pick'`
- [x] 绿阶段 `.\test.ps1 -Category functions -NoReport` → 18/18 全绿（新正例输出 `1`，新负例命中）
- [x] `.\verify.ps1` → `VERIFY OK`，458/458 全绿，check_docs 0 error、doc_version 0 error
- [x] `bootstrap` 固定点 12 模块 SHA256 一致（stage2.asm[0..11] == stage3.asm[0..11]，tatum 工具链；codegen_x64 为 module 5，SHA256 `B7489618…`）
- [x] 双前端对新正例均编译 exit=0；负例双前端均拒绝（诊断文案不同，见偏离项 1）
- [x] 受控文档无需改动：修复不改变已登记契约，仅实现口径对齐（`docs/06-low-level-design.md` 已在 TC-0111 升到 0.34）
- [x] BUG-022 状态 `Open → Fixed`，汇总表同步；相邻问题记为 BUG-023（Open）
- [x] 提示音：done
- [x] DoD 任务级清单全部勾选

## 完成记录

- **完成时间**：`2026-12-21T21:28:00+08:00`
- **状态**：`Completed`
- **验证**：`verify.ps1` VERIFY OK 458/458；L2 bootstrap 固定点 12 模块一致；functions 18/18。
- **实际改动**：`compiler/src/codegen_x64.mtm` 新增 `fn_type_ret_tag` 并替换 4 个返回 tag 消费点；`tests/functions/` 新增正/负例并登记 `test.ps1`；`.ai/bug-log.md` BUG-022 Fixed + BUG-023 Open；本卡。

## 偏离项

1. 卡片原写「负例诊断片段一致」——实测双前端文案不同：C11 报 `cannot take address of overloaded function 'pick': cast to a specific function type first`，L2 报 `no overload matches function pointer type 'pick'`。两者都正确拒绝，`test.ps1` 按 C11 运行口径断言；这是既有诊断风格差异，非本卡引入。
2. 修复同时替换了 `loc_fn_ret`/`glob_fn_ret` 三处写入（超出 `fn_type_matches_func` 单点），理由：BUG-022 建议项要求同步复核该路径，且同一编码必须同一口径，否则后续再分叉。全量 458 用例无回归。
3. 函数指针**参数**含 `pointer(T)` 的重载消歧双端均失败（C11/L2 各自原因不同），按白名单未修，记入 BUG-023（Open），另开卡处理。
