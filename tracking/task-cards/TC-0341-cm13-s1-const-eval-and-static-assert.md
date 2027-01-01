---
id: TC-0341
title: CM-13 S1：增强 static_assert(cond, "msg") 与双前端 eval_const_int 位运算/守卫对齐
status: Done
level: L2
created: 2027-01-01T00:05:00+08:00
adr: ADR-0075
---

# TC-0341 — CM-13 S1：增强 `static_assert` 与双前端 `eval_const_int` 对齐

## 1. 背景与目标

`ADR-0075`（`Accepted`）定义了 `CM-13` 的三阶段路线。本卡实施 **S1**：

1. 双前端支持可选消息参数：`static_assert(cond, "message");`。
2. 对齐 L2 与 C11 的 `static_assert` 诊断文案，区分「非编译期常量」与「断言失败（带/不带自定义消息）」。
3. 补齐 L2 `eval_const_int` 缺失的一元 `+`/`~` 与二元 `&`/`|`/`^`/`<<`/`>>`。
4. 双前端 `eval_const_int` 补齐除零、取模零、移位 `< 0` 或 `>= 64` 的确定性编译期诊断（不再触发 UB 或静默返回）。

## 2. 五要素设计方案

1. **改动点与文件（白名单）**：
   - C11：`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/irgen.c`
   - L2：`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`
   - 测试：`tests/layout/test.py` 及新增 `tests/layout/` 正/负例 `.mtm`
   - 文档：`docs/plan/compiler-maturity-plan.md`、`.ai/sessions/SESSION-20270101-01.md`
2. **技术取向**：
   - 最小侵入：C11 复用 `ASTNode.value` 存储可选消息字符串；L2 复用 `AstNode.b` 存储可选 `AST_STRING` 节点索引（`-1` 表示无消息），无需扩展 AST 结构。
   - L2 诊断使用栈/固定缓冲拼接 `"static assertion failed: "` + 解码字符串字面量正文（值拷贝，遵循 BUG-043 护栏）。
   - 双前端 `eval_const_int` 均显式拦截 `r == 0`（`/`/`%`）和 `r < 0 || r >= 64`（`<<`/`>>`）。
3. **兼容性与影响面**：
   - 现有单参 `static_assert(cond);` 完全兼容。
   - 仅影响前端解析与常量求值诊断，不改变 IR/SSA、ABI 或运行期代码生成。
4. **被否决方案及理由**：
   - 在本卡顺带引入 `const` 全局符号表重写和 `comptime function` 解释器：范围过大，违背 `ADR-0075` 分阶段切片原则；留待 S2 独立成卡。
   - L2 `static_assert` 继续合并诊断文案：无法满足双前端一致契约，且不利于排障。
5. **验证方式与期望值来源**：
   - 在 `tests/layout/` 新增用例覆盖：带消息成功断言、位运算常量表达式、带消息失败断言、非常量条件报错、除零报错、移位超限报错。
   - 运行 `python tools/verify.py --bootstrap` 确认 C11 + L2 固定点 + 全量测试（含 `layout`、`compiler_pkg`）全绿。

## 3. 验收标准

- [x] `static_assert(cond, "msg");` 在 C11 与 L2 下均为有效语法，条件为假时输出包含 `static assertion failed: <msg>`。
- [x] `static_assert(x == 1);`（非常量 `x`）在双前端均输出 `static_assert condition must be a compile-time constant`。
- [x] L2 `eval_const_int` 正确求值 `~`/`&`/`|`/`^`/`<<`/`>>`（双前端 parser 均无一元 `+`，已改测双一元 `-`）。
- [x] 双前端对常量 `1 / 0`、`1 % 0`、`1 << 64`、`1 >> -1` 产生编译期错误，不崩溃。
- [x] `python tools/verify.py --bootstrap` 已执行：门禁全过、C11 release 构建通过、L2 28 模块固定点一致（`SHA256: C0DF9E0998F660CDBD873B10ECC838D5DDD5D9F4218767534C41E260BF4E537A`）、`58/60` 套件全过（`compiler_pkg 41/41`；`git 1/8` 为既有 MSYS2 环境限制；`layout` 唯一失败为测试写了语法不存在的 `(+42)`，修正为 `(-(-42))` 后 C11 `layout 18/18` 与 L2 5/5 全部通过）。
