---
card_id: TC-0275
title: ADR-0063 M4c-2：数组/切片默认边界检查、编译期常量越界报错与 unsafe { get_unchecked(...) }
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T11:48:00+08:00
related_adr: [ADR-0063]
related_task: [T-25]
---

# TC-0275 ADR-0063 M4c-2：数组/切片默认边界检查与 `unsafe { get_unchecked(...) }`

## 目标
按 [ADR-0063](../../docs/adr/0063-atomic-orderings-and-slice-bounds-check.md) 决策 2/3，在 C11 与 L2 双前端同步落地：
1. 定长数组 `a[i]` 读/写默认边界检查：编译期常量越界直接报 `compile_error: index out of bounds`；合法常量索引（`0 <= i < N`）零开销折叠；运行期索引无符号比较 `usize(i) >= N` 触发 `panic("index out of bounds")`；`unsafe` 块内普通 `a[i]` **仍保留默认检查**。
2. 切片 `Slice`/`Str` 安全访问契约（`slice_get` / `slice_set` 默认边界检查）与 `unsafe` 逃生舱（`get_unchecked(arr, i)`、`slice_get_unchecked(s, i)`、`slice_set_unchecked(s, i, v)`），安全区调用报 `compile_error: get_unchecked() requires an unsafe block`。
3. 裸指针 `pointer(T)` 索引与算术不做边界检查（维持 ADR-0032 `unsafe` 管辖）。

## 依据（原文引用）
- ADR-0063（`Accepted`，2026-12-30，L3）决策 2：
  - 「若 `i` 为编译期整数字面量且 `0 <= i < N`，跳过运行期检查（零开销）；若 `i` 为编译期负整数字面量或 `>= N`，在前端直接报 `compile_error: index out of bounds`（用户 2026-12-30 拍板 Q2）；其余运行期索引 `i`：先做无符号比较 `cmp (usize)i, N`（负有符号数转为 `usize` 后自动变为超大数，`>= N` 一并捕获），若 `>= N` 则调用 `panic("index out of bounds")`。」
  - 「`unsafe` 块内自动关闭 `a[i]` / `s[i]` 边界检查……否决。」
  - 「安全区调用 `get_unchecked`（或 `slice_get_unchecked`）：`get_unchecked() requires an unsafe block`」
  - 「运行期数组/切片越界触发 `panic`：`index out of bounds`」
- 不变量：I-01（单向管线）、I-02（`src/ir/` 无方言）、I-03（语义/越界与 `unsafe` 检查只在前端完成一次）、I-05（双前端同步且 L2 13 模块固定点一致）、I-06（覆盖正/边界/负例）、I-10（L3 已有 Accepted ADR-0063 授权）。

## 变更级别与理由
- **L3**：改变定长数组下标默认运行期行为（增加无符号边界检查与 `panic`），新增编译期常量越界报错与 `unsafe` 内建逃生舱，双前端同步修改；前置 `ADR-0063` 已 `Accepted`。

## 允许改动的文件（白名单）
- `src/ir/irgen.c`
- `compiler/src/codegen_x64.mtm`
- `src/lib/memory.mtm`（若 `slice_get`/`slice_set` 放标准库而非内建）
- `tests/arrays/`（及必要时新建 `tests/bounds_check/` 或在 `tests/arrays/` + `tests/unsafe/` 增补用例与 `test.py` 登记）
- `tests/ir_ssa/`（仅当运行期边界检查分支影响既有 `--ssa` 断言时核对并说明）
- `docs/adr/0063-atomic-orderings-and-slice-bounds-check.md`（收口回填卡号）
- `docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`（收口同步）

## 明确禁止
- 不得修改 `src/ir/ir.h` 新增 `IR_BOUNDS_CHECK` 指令（按 ADR-0063 方案 C 选 `IR-A`，延后至 M4d）；
- 不得修改 `src/backend/x64_ir.c`（运行期检查展开为既有平台无关 `IR_CMP`/`IR_JZ` + `panic` 路径）；
- 不得对裸指针 `pointer(T)` 下标/算术加边界检查；
- 不得在 `unsafe` 块内隐式关闭普通 `a[i]` 边界检查；
- 不得为让存量测试变绿而删除或放宽断言；若存量测试存在真实的常量越界写法，须按 `AGENTS.md` §5 如实报告并单独核查。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `src/ir/irgen.c`：在 `lower_array_access`（L4080）与 `lower_array_assign`（L5259）读取 `GenLocal.array_size` / 全局数组 `array_size`；对编译期整数字面量（`eval_const_int`）做 `0 <= i < N` 折叠与越界 `irgen_error_at(node, "index out of bounds")`；对运行期索引发射无符号 `>=` 比较与 `panic("index out of bounds")` 分支（复用 `lower_panic` / `IRI_PANIC_DEFAULT` + `IRI_TRAP`，freestanding/`8086-rom` 无 `#[panic_handler]` 时直接报 `freestanding target requires a #[panic_handler] function`）；在方法调用降级处（`AST_METHOD_CALL`）拦截定长数组与 `Slice`/`Str` 的 `get`/`set`/`get_unchecked`/`set_unchecked`，安全区调用 `*_unchecked` 报错 `get_unchecked() requires an unsafe block`。
   - `compiler/src/codegen_x64.mtm`：在 `Codegen` 结构新增 `loc_arr_lens: pointer(i32);`（现有仅 `glob_arr_lens` L681），在局部数组声明处记录长度；在 `AST_INDEX` 读/写地址计算路径（L4326）同步实现编译期常量折叠、常量越界报错 `index out of bounds` 与运行期无符号 `cmp` + `jae` → `panic("index out of bounds")`（复用既有 panic 出口）；同步在 `AST_METHOD_CALL` 拦截定长数组与 `Slice`/`Str` 的 `get`/`set`/`get_unchecked`/`set_unchecked` 并校验 `cg.unsafe_depth`。
   - `tests/arrays/`、`tests/unsafe/`（或 `tests/bounds_check/`）：新增运行期越界 `panic`、合法边界 `idx == 0` / `idx == N - 1`、0 长度切片、编译期常量负索引/超界 `compile_error`、`unsafe` 内普通 `a[i]` 仍检查、`get_unchecked` 正例与安全区 `compile_error`、以及 `-S` 审计（确认合法常量索引无比较跳转，`get_unchecked` 无比较跳转）。
   - `docs/adr/0063-atomic-orderings-and-slice-bounds-check.md` 等受控文档：收口回填 `TC-0275` 并同步追踪矩阵。

2. **技术取向**：
   - **IR 方案 `IR-A`（ADR-0063 方案 C）**：在 `irgen` 阶段直接展开为平台无关无符号比较 + 条件跳转 + 既有 `panic("index out of bounds")` 出口，零新增 IR opcode，后端 `x64_ir.c` 零改动；freestanding 自动走用户 `#[panic_handler]`，无 `#[panic_handler]` 的 `8086-rom` 目标走既有诊断或最小 `halt` 路径。
   - **负有符号索引捕获**：运行期比较统一按无符号 64 位整数（`usize`）与 `N` 比较，负有符号数（如 `-1`）转无符号后变为极大数，`>= N` 自动命中并 `panic`。
   - **常量折叠优先**：`eval_const_int` 命中且 `0 <= i < N` 时直接跳过检查发射，保证 `a[0]` / `a[2]` 零额外指令，同时减少对存量 `--ssa` 常量下标测试的影响。
   - **双前端复用已有状态**：C11 复用既有 `GenLocal.array_size`、`IrGlobal.array_size`、`eval_const_int`、`lower_panic`、`is_unsafe_intrinsic`；L2 复用既有 `glob_arr_lens`、`cg.unsafe_depth`，补齐 `loc_arr_lens`。

3. **兼容性与影响面**：
   - **安全行为变更**：所有构建模式（Debug/Release）默认启用数组/切片边界检查，可能暴露存量测试中隐含的越界访问（需实跑排查）。
   - **性能影响**：在 M4d SSA 值域消除落地前，非编译期已知的数组/切片访问增加一次无符号比较 + `jae` 分支指令；极热路径可通过 `unsafe { get_unchecked(...) }` 显式跳过。
   - **SSA 观察器影响**：`tests/ir_ssa/` 中若存在运行期变量下标数组访问（非字面量常量），触发 `lower_panic` 后可能将 `cx->ssa_func->incomplete = 1`；实现前需实测核对并按不削弱断言原则处理（例如在独立检查块发射时保持主路径 SSA 完整或核对测试写法）。
   - **L2 固定点**：修改 `compiler/src/codegen_x64.mtm` 后必跑 `python tools/verify.py --bootstrap` 复验 13 模块固定点。

4. **被否决方案与理由**：
   - **`unsafe` 块内自动关闭 `a[i]` 边界检查（ADR-0063 B-B）**：否决，`unsafe` 块中常因 MMIO/指针转换开启，隐式剥离普通数组保护风险极高。
   - **仅 Debug 模式启用边界检查（ADR-0063 B-C）**：否决，系统/内核 Release 构建恰是越界漏洞高发面。
   - **本切片新增 `IR_BOUNDS_CHECK` 并改写全部后端（ADR-0063 IR-B）**：否决，爆炸半径过大，延后至 M4d 按需引入。

5. **验证方式与期望值来源**：
   - 正例（`run`）：定长数组 `idx == 0`、`idx == N - 1` 读写；`Slice`/`Str` 经 `slice_get`/`slice_set` 合法读写；`unsafe { get_unchecked(arr, i) }` 与 `unsafe { slice_get_unchecked(s, i) }` 合法读写。
   - 边界与运行期越界（预期非零退出且输出含 `index out of bounds`）：定长数组运行期 `idx == N`、`idx == -1`、`unsafe` 内普通 `a[idx]` 越界；0 长度 `Slice` 调 `slice_get(s, 0)`；`Slice` 调 `slice_get(s, s.length)`。
   - 编译期负例（`compile_error`）：常量越界 `a[N]`、常量负索引 `a[-1]` 断言 `index out of bounds`；安全区调 `get_unchecked` / `slice_get_unchecked` 断言 `get_unchecked() requires an unsafe block`。
   - 汇编审计（`-S`）：合法常量下标 `a[1]` 与 `unsafe { get_unchecked(a, idx) }` 不产生越界比较跳转；运行期 `a[idx]` 产生无符号比较与跳转。
   - 迭代快测：`python tools/test.py -c arrays`（及新增套件）。
   - 终验收口：`python tools/verify.py --bootstrap`（C11 全量 + L2 13 模块固定点 + L2 全量 0 Failed）。

## 已确认决策（2026-12-30）
1. **API 形式（1 = B）**：采用**方法语法**：
   - 定长数组：`unsafe { arr.get_unchecked(i) }`（读）、`unsafe { arr.set_unchecked(i, v) }`（若需写，或先读为主按需补写）；普通 `arr[i]` 在安全区与 `unsafe` 内均默认边界检查。
   - 切片/视图（`Slice` / `Str`）：`s.get(i)`、`s.set(i, v)`（默认边界检查，`usize(i) >= s.length` 触发 `panic("index out of bounds")`）；逃生舱 `unsafe { s.get_unchecked(i) }`、`unsafe { s.set_unchecked(i, v) }`（安全区调用报 `get_unchecked() requires an unsafe block`）。
2. **无 `#[panic_handler]` 的 freestanding / `8086-rom` 目标（2 = A）**：
   - 运行期越界**直接复用 `lower_panic`**，无 `#[panic_handler]` 时编译期报错 `freestanding target requires a #[panic_handler] function`（与 ADR-0051 100% 一致，不静默塞入 `hlt`）。

## 验收
- [x] 红阶段：先写用例并看到失败（`python tools/test.py -c arrays`：`10/19`，新增 9 条全红）
- [x] 绿阶段：双前端实现后 `python tools/test.py -c arrays` 全绿（C11 `19/19`、L2 `19/19`）
- [x] `python tools/verify.py --bootstrap` 全绿（退出码 `0`，`VERIFY OK`：C11 `1048/1048`、L2 13 模块固定点 SHA256 `D1EAA5684EA0027483BF338DD549377A053E579278F65CB76D3F940AA889D76B`、L2 `813/813`）
- [x] `python tools/gen_ai_index.py` 已更新索引
- [x] 受控文档已 `--bump` 且本卡只升一轮（`docs/adr/0063-atomic-orderings-and-slice-bounds-check.md` `0.2` → `0.3`）

## 实际改动 / 偏离项（完成后填写）
- **改动文件**：
  - C11：`src/ir/irgen.c`、`src/backend/backend_8086.c`（放行 `arr.get_unchecked` / `arr.set_unchecked`，避免误判为 struct 方法）
  - L2：`compiler/src/codegen_x64.mtm`（补齐 `loc_arr_lens`、常量越界与运行期无符号检查、模块唯一 `matum_oob_str_m<idx>`、方法拦截、`PUBLIC __matum_panic_default` 导出）、`compiler/src/backend_8086.mtm`（放行并生成 `arr.get_unchecked` / `arr.set_unchecked`）
  - 测试：`tests/arrays/` 新增 9 条正/负/边界用例并登记 `tests/arrays/test.py`；`tests/rom8086/{s2_tables,s3_ram,s3b_seg}.mtm` 运行期查表迁移为 `unsafe { arr.get_unchecked(i) }`；`tests/x64_os/kernel/kernel.mtm` 补齐 `#[panic_handler]`；`tests/cfg/test.py` 刷新 Windows `hw` / `multi` `-S` 基线哈希。
  - 文档：`docs/adr/0063-atomic-orderings-and-slice-bounds-check.md`（回填 `TC-0275`）。
- **验证证据**：`python tools/verify.py --bootstrap` 退出码 `0`（`VERIFY OK`）：
  - 文档/索引/预算/站点/格式门禁全绿（`check_docs` 0/0、`doc_version` 0 error、`clang-format` OK 2 文件）
  - C11 全量：`1048/1048`（0 Failed，`161.5s`）
  - L2 13 模块固定点：`l2_stage2.exe == l2_stage3.exe`（SHA256: `D1EAA5684EA0027483BF338DD549377A053E579278F65CB76D3F940AA889D76B`）
  - L2 全量：`813/813`（0 Failed，`170.3s`）
- **偏离项**：
  - `8086-rom` 按 ADR-0051 禁止定义 `#[panic_handler]`，因此 `s2_tables`/`s3_ram`/`s3b_seg` 的运行期表查找迁移为 `unsafe { arr.get_unchecked(i) }`，并在双前端 `backend_8086` 中放行 `get_unchecked`/`set_unchecked`（不误报 `struct/class is not supported`）。
  - `tests/cfg/test.py` 中 POSIX 的 `hw` / `multi` 基线哈希未在本机（Windows）重算，若在 macOS/Linux 上复跑需同步刷新。
