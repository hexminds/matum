---
id: TC-0344
title: CM-13 S3：定长数组 comptime 常量表（let TABLE: T[N] = comptime { ... };，双前端同步）
status: Done
level: L2
created: 2027-01-01T01:05:00+08:00
adr: ADR-0075
---

# TC-0344 — CM-13 S3：定长数组 `comptime` 常量表

## 1. 背景与目标

按 `ADR-0075`（`Accepted`）与 `docs/plan/compiler-maturity-plan.md` §2.5 B（T0 优先级），`CM-13` S1（`TC-0341`）与 S2（`TC-0343`）已完成 `static_assert(cond, "msg")` 与标量 `comptime function` / `comptime { ... }`。本卡实施 **S3**：

1. 复用 Matum 既有 `T[N]` 数组语法（无新增类型语法），支持数组声明的可选 `= expr` 初值：
   `let TABLE: T[N] = comptime { ... };` 与只读 `let TABLE: const T[N] = comptime { ... };`。
2. 在双前端 `CtEnv` 解释器中支持局部定长整数数组（上限 `CT_MAX_ARR_ELEMS = 8192` 个 `i64` 槽位，即 `64 KiB`，与 `ADR-0075` 一致）：
   - 局部数组声明（零初始化）、下标读、下标写（含越界诊断 `"comptime array index out of bounds"`）、以及 `return arr;` 返回数组值。
   - 存储超限诊断 `"comptime storage limit exceeded"`。
3. 顶层全局数组若带 `= comptime { ... }`：
   - 校验初值表达式为 `comptime` 块（否则报 `"global array initializer must be a comptime block"`）。
   - 校验返回数组长度等于声明长度 `N`（否则报 `"comptime array length mismatch"`）。
   - 按元素宽度（1/2/4/8 字节）直接发射静态初始化数据（零运行期初始化开销）。
   - 只读 `const` 全局数组发射至只读节（C11 `emit_rodata_section` / L2 `emit_section_rodata`），可变全局数组发射至 `.data`。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**：
   - C11：`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/ir.h`、`src/ir/ir.c`、`src/ir/irgen.c`、`src/backend/x64_ir.c`
   - L2：`compiler/src/parser.mtm`、`compiler/src/codegen_ctx.mtm`、`compiler/src/codegen_target.mtm`、`compiler/src/codegen_data.mtm`、`compiler/src/codegen_x64.mtm`
   - 测试：`tests/layout/test.py` 及新增 `tests/layout/comptime_array_ok.mtm`、`tests/layout/err_comptime_array_*.mtm`
   - 文档：`docs/plan/compiler-maturity-plan.md`、`.ai/sessions/SESSION-20270101-04.md`
2. **技术取向**：
   - C11 `ASTNode` 新增 `ASTNode *array_init`，`IrGlobal` 新增 `long long *init_arr`、`int init_arr_len`、`int is_rodata` 与枚举 `IR_INIT_ARRAY`。
   - L2 `AST_VAR_DECL` 带 `arr_len > 0` 时复用 `np.a` 存放可选初值 `AST_COMPTIME_BLOCK`；`CodegenCtx` 新增扁平 `ct_arr_pool: pointer(i64)` 及每全局元数据 `glob_init_arr_off` / `glob_init_arr_len` / `glob_is_rodata`。
   - 双前端 `CtEnv` 扩展 `arr_off` / `arr_len` 并行数组及扁平 `arr_buf`（`8192` 个 `i64` = `64 KiB`），保持 `CT_MAX_STEPS = 65536`、`CT_MAX_DEPTH = 64`。
   - `x64_ir.c` 与 `codegen_data.mtm` 对 `is_rodata` 全局切至 `emit_rodata_section` / `emit_section_rodata`，按元素字节宽 `1/2/4/8` 发射 `db/dw/dd/dq`（或 MASM `BYTE/WORD/DWORD/QWORD`），并在之后切回默认数据节。
3. **兼容性与影响面**：
   - 既有无初值全局/局部数组 `let A: T[N];` 行为完全不变（仍进 BSS）。
   - 不改动既有 `I-01`～`I-05` 不变量；无新外部依赖。
   - 不引入 `[T; N]` 新类型语法，避免与泛型 `[T]` 语法冲突。
4. **被否决方案及理由**：
   - 新增顶层 `const NAME: [T; N] = ...` 语法：涉及新顶层声明文法与泛型方括号歧义，且偏离 Matum 现有 `let NAME: const T[N]` 体系，超出 `CM-13` S3 最小切片。
   - 通过运行期 `init` 函数填充全局数组：违背 `ADR-0075`「零运行期初始化成本、直出 `.rodata`」的目标，在 freestanding/UEFI 下不可用。
5. **验证方式与期望值来源**：
   - 新增 `tests/layout/` 正例（`u64[4]` 位掩码表、`const u8[4]` 只读 LUT、`i32[4]` 联动标量 `comptime function` 与循环计算）与负例（数组越界、长度不匹配、存储超限、非 `comptime` 初值）。
   - 先跑 TDD 红阶段，再实现双前端并验证 `python tools/test.py -c layout`、`python tools/test.py -c layout --compiler bootstrap/l2_stage3.exe` 与 `python tools/verify.py --bootstrap` 全绿。

## 3. 验收标准

- [x] 双前端支持 `let TABLE: T[N] = comptime { ... };` 与 `let TABLE: const T[N] = comptime { ... };`，并在运行期直接读取静态表值（零运行期初始化）。
- [x] `comptime` 数组越界报 `comptime array index out of bounds`，长度不匹配报 `comptime array length mismatch`，存储超限报 `comptime storage limit exceeded`，非 `comptime` 初值报 `global array initializer must be a comptime block`。
- [x] C11 生成汇编中 `const` 编译期数组（`SMALL_LUT`、`PREFIX_SUM`）位于 `.const` 只读节，可变数组（`BIT_MASKS`）位于 `.data` 节，元素宽度与计算结果精确匹配（`QWORD`/`BYTE`/`DWORD`）。
- [x] `python tools/verify.py --bootstrap` 已执行：全部文档与格式门禁通过、C11 release 构建通过、L2 28 模块固定点一致（`SHA256: 72F231AB3F37631753F87482C8BD63FFA5186902A63EB7E3EFFC535DC8498335`）、L2 `layout 30/30 PASS`、全量 `59/60` 套件通过（`1147/1154 passed | 7 failed`，`layout 30/30`，`compiler_pkg 43/43`；唯一失败为既有 MSYS2 环境限制 `git 1/8`）。
