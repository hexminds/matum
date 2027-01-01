---
id: TC-0345
title: CM-14 S1：硬件打包位域语法解析、布局校验与双前端诊断（ADR-0076）
status: Done
level: L2
created: 2027-01-01T01:18:00+08:00
adr: ADR-0076
---

# TC-0345 — CM-14 S1：硬件打包位域语法解析与布局校验

## 1. 背景与目标

按 `ADR-0076`（`Accepted`）与 `docs/plan/compiler-maturity-plan.md` §2.5 B（T0 优先级），启动 `CM-14` **S1**：

1. 在 `#[packed]` / `#[layout(packed)]` 结构体中解析位域字段语法：
   - 具名位域：`field_name: BaseType : Width;`
   - 匿名保留/填充位域：`_: BaseType : Width;`
2. 在双前端（C11 `src/` 与 L2 `compiler/src/`）完成 LSB-first 位偏移计算、`size_of` 字节尺寸结算与全部 7 条布局校验诊断：
   - `"bitfield requires a #[packed] struct"`
   - `"bitfield width must be a compile-time integer constant"`
   - `"bitfield width out of range for field type"`
   - `"bool bitfield must have width 1"`
   - `"unsupported bitfield base type"`
   - `"packed bitfield struct total width must be 8, 16, 32, or 64 bits"`
   - `"cannot mix bitfield and non-bitfield fields in the same struct"`
3. 禁止对位域取址/借用（`address` / `borrow` / `borrow_mut`）：
   - `"cannot take address of a bitfield"`

## 2. 五要素设计方案

1. **改动点与文件（白名单）**：
   - C11：`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/irgen.c`
   - L2：`compiler/src/parser.mtm`、`compiler/src/codegen_ctx.mtm`、`compiler/src/codegen_x64.mtm`
   - 测试：`tests/layout/test.py` 及新增 `tests/layout/bitfield_layout_ok.mtm`、`tests/layout/err_bitfield_*.mtm`
   - 文档：`docs/adr/0076-packed-struct-bitfields.md`、`docs/adr/README.md`、`docs/00-index.md`、`docs/plan/compiler-maturity-plan.md`、`.ai/sessions/SESSION-20270101-05.md`
2. **技术取向**：
   - **C11**：`AST_STRUCT_DECL` 新增 `int *field_bit_widths`（0 = 非位域，>0 = 已解析位宽）与 `ASTNode **field_bit_exprs`（可选原始宽度表达式，供 `eval_const_int` 求值）；`StructDef` 新增 `int *field_bit_widths`、`int *field_bit_offsets`、`int is_bitfield`。`struct_registry_register` 负责校验位域规则并按 LSB-first 计算 `field_bit_offsets` 与 `total_size`（`total_bits / 8`）。`irgen.c` 在注册前调用 `eval_const_int` 解析 `field_bit_exprs`，并在 `borrow` / `borrow_mut` / `address` 中拦截位域字段。
   - **L2**：`parser.mtm` 在 `AST_FIELD_DECL` 解析 `:` 后的可选宽度表达式，挂在 `fp.a`；`StructReg` 新增并行池 `fld_bit_offs` / `fld_bit_widths` 与 `st_is_bitfield`（在 `ctx_sr_init`/`ctx_sr_free`/`ctx_sr_ensure_fld_cap` 同步管理）；`codegen_x64.mtm` 的 `register_struct` 完成同构校验与 LSB-first 偏移计算，并在 `address` / `borrow` / `borrow_mut` 中拦截位域字段。
3. **兼容性与影响面**：
   - 普通结构体与非位域 `#[packed]` 结构体行为完全不变（`is_bitfield = 0`，`field_bit_widths = 0`）。
   - 不改动 IR 指令集、后端发射或 `I-01`～`I-12` 不变量。
4. **被否决方案及理由**：
   - 在 `parser.c` 中硬编码只能写整数 token 作为位宽：无法支持 `const W: u64 = 4;` 或表达式位宽，且与 `ADR-0075` `eval_const_int` 脱节。
   - 在 S1 中同时实现读/写/字面量降级：超出 S1 最小切片边界，降低评审与回滚粒度；读/写/字面量降级留至 **S2**。
5. **验证方式与期望值来源**：
   - 新增 `tests/layout/` 正例（`bitfield_layout_ok.mtm`：64 位 PTE、16 位有符号位域 + `_` 填充、`static_assert(size_of(...) == 8/2)`）与全部 8 条负例（7 条声明校验 + 1 条 `borrow(p.present)` 取址禁止）。
   - 先跑 TDD 红阶段，再实现双前端并跑 `python tools/verify.py --bootstrap`。

## 3. 验收标准

- [x] 双前端通过 `bitfield_layout_ok.mtm`（`size_of(PageEntry) == 8`、`size_of(SignedField16) == 2`、`size_of(Flags8) == 1`、`size_of(PciReg32) == 4`）。
- [x] 双前端对全部 7 条布局校验诊断与取址禁止诊断精确报错。
- [x] `python tools/verify.py --bootstrap` 已执行：全部文档与格式门禁通过、C11 release 构建通过、L2 28 模块固定点一致（`SHA256: 43E71EBD8543403C4095D56A126A4E2EA613D0ABA659145BCD9BFDC029C37D85`）、C11 `layout 39/39 PASS`、L2 `layout 39/39 PASS`、`compiler_pkg 43/43 PASS`；全量 `59/60` 套件通过（`1156/1163 passed | 7 failed`，唯一失败为既有 MSYS2 环境限制 `git 1/8`）。
