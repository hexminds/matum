---
card_id: TC-0114
title: 修复 C11 函数指针实参类型不匹配诊断的静态缓冲区复用（BUG-024）
level: L1
status: Confirmed
owner: funnyddq
created: 2026-12-21
related_fr: [FR-13]
related_adr: [ADR-0026]
related_task: [T-19]
---

# TC-0114 修复 C11 fp 实参诊断重复类型名（BUG-024）

## 目标

修复 BUG-024：`src/ir/irgen.c:1643-1645` 在同一条 `snprintf` 中先后调用 `var_type_name(expected)` 与 `var_type_name(actual)`，而 `src/ast.c:226-280` 的 `var_type_name` 对指针类型复用静态缓冲区 `pointer_name`，第二次调用在格式化前覆盖第一次的结果，导致诊断显示两个相同的类型名。

具体：

1. 用 `null` 作函数指针实参、目标形参为 `pointer(byte)` 时，诊断须显示**真实的两个类型名**：`expected 'pointer(u8)', got 'pointer(void)'`。expected 是形参 `pointer(byte)`（`TYPE_BYTE` 与 `TYPE_U8` 同值，`var_type_name` 显示 `u8`），actual 是 `null` 字面量推导出的 `pointer(void)`（`src/ir/irgen.c:894`）。红阶段实测发现原先推断的 two-name 顺序相反，已据实修正。
2. 不修改 `null` 的类型推导规则——`pointer(void)` vs `pointer(u8)` 严格不匹配是 ADR-0026 的设计，不是误判。
3. 修复后其它诊断文案不变，双前端固定点（12 模块 SHA256）保持一致。

**本卡不做**：不改 `var_type_name` 的公开签名与 30+ 既有调用点；不改 L2 自举前端（其诊断机制不同，无此缺陷）；不改 IR/后端语义或调用约定；不扩大到其它诊断的静态缓冲区审计（另记账）。

## 授权

用户 `2026-12-21T21:39:38+08:00` 明确指令「修复Bug-024」，授权本卡开工。

## 依据

- `.ai/bug-log.md` BUG-024（Open，低）。
- `docs/adr/0026-restricted-function-pointers.md`（Accepted）决策：函数指针实参结构式精确匹配、无隐式转换。
- I-03 语义只解析一次；NFR-05 诊断可读、定位准确。

## 加载的上下文

- [x] `.ai/bug-log.md` BUG-024
- [x] `src/ir/irgen.c:1617-1660`（`lower_fn_call` 实参检查）
- [x] `src/ast.c:226-304`（`var_type_name` 静态缓冲区各分支）
- [x] `tests/functions/test.ps1`（`compile_error` 用例格式）

## 影响面

| 类型 | 路径 | 动作 |
| --- | --- | --- |
| 源码 | `src/ir/irgen.c` | 主修：诊断处先分别拷贝两个类型名到独立缓冲区 |
| 测试 | `tests/functions/err_fp_arg_null_type.mtm`、`tests/functions/test.ps1` | 新增 compile_error 用例并注册 |
| 台账 | `.ai/bug-log.md` | BUG-024 Open → Fixed，汇总表同步 |
| 卡/日志 | 本卡、`.workbuddy/memory/2026-12-21.md` | 收口记录 |

**禁止**：改 `src/ast.c`、`src/ast.h`、`compiler/`、IR/后端、受控文档（本卡为诊断文案修复，不改契约）。

## 验收标准

1. [x] 红阶段：用例报 `expected 'pointer(u8)', got 'pointer(u8)'`（命令 `./build/matumc.exe -S -c ... tests/functions/err_fp_arg_null_type.mtm`；functions 20/21 FAIL）。
2. [x] 绿阶段：修复后报 `expected 'pointer(u8)', got 'pointer(void)'`。
3. [x] `.\test.ps1 -Category functions -NoReport` 全绿（21/21）。
4. [x] `.\verify.ps1` 返回 VERIFY OK（461/461）。
5. [x] `bootstrap` 固定点 12 模块 SHA256 一致（stage2 == stage3）。
6. [x] BUG-024 状态 `Open → Fixed`，汇总表同步。
7. [x] 文件末尾且仅一个 `\n`，无 CRLF。

## 完成记录

- **完成时间**：`2026-12-21T21:44:41+08:00`
- **改动**：`src/ir/irgen.c` 诊断处先把两个类型名拷入 `expected_name`/`actual_name` 独立缓冲区再格式化；不改 `var_type_name` 签名及 30+ 调用点，不改 L2 前端、IR/后端。
- **验证**：红阶段 functions 20/21 FAIL → 绿 21/21；`verify.ps1` VERIFY OK 461/461；L2 bootstrap 固定点 12 模块一致；文档门禁 0 error。
- **据实偏差**：卡片 predraft 对 expected/actual 顺序推断相反，红阶段实测纠正为 `expected 'pointer(u8)', got 'pointer(void)'`，断言与卡片已同步修正。`pointer(byte)` 显示 `pointer(u8)` 是 `TYPE_BYTE` 与 `TYPE_U8` 同值、`var_type_name` 命中 `u8` 分支的既有行为，不属本卡范围。
- **状态**：TC-0114 Confirmed → Completed；BUG-024 Fixed。未提交（本轮用户只授权修复，未授权版本控制写）。
