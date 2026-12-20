---
title: 外部依据与参考
doc_id: SOURCES
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-11-15
source_of_truth: false
---

# 外部依据与参考

记录本项目引用的外部资料与其可信度。**不是**参考资料清单——只登记真正影响过决策的条目。

| # | 资料 | 用途 | 可信度说明 |
| --- | --- | --- | --- |
| S-01 | Microsoft x64 calling convention（RCX/RDX/R8/R9、32 字节影子空间、sret） | 调用约定与栈帧布局（`06-low-level-design.md` §3） | 官方文档；本项目按实测汇编核对过参数落位 |
| S-02 | System V AMD64 ABI（RDI/RSI/RDX/RCX/R8/R9） | GAS 后端序言参数读取 | 官方规范；**仅用于序言读取**，`call` 落位仍按 Microsoft 约定（已知限制） |
| S-03 | Intel / AMD 指令集手册（SSE2、`cvttsd2si`、移位数掩码） | 浮点与整数转换、移位语义 | 官方手册；实现按本机 `ml64` 实测验证 |
| S-04 | IEEE 754-2019（NaN 比较语义） | 浮点比较与打印 | 标准文本；由 `datatypes/test_float_nan_compare` 用例固化 |
| S-05 | MASM 语法（`PROC/ENDP`、`DWORD PTR`、`.data?`） | Windows 方言发射 | 工具文档；以 `ml64` 实际行为为准 |
| S-06 | GAS Intel 语法（`.intel_syntax noprefix`） | Linux/MinGW 方言发射 | 工具文档；**尚未运行时验证**（RISK-02） |
| S-07 | lucia 项目文档框架（受控文档 + ADR + 流程 + 门禁） | 治理结构移植（ADR-0001） | 同组织内实践，已在其仓库验证；本项目按 C/CMake 语境改写 |
| S-08 | tatum 项目的 C 仓库门禁实践（Python 脚本 + pre-commit） | 门禁实现形态（ADR-0010） | 同组织内实践，已在该仓库验证 |

## 使用规则

1. 引用外部资料时必须写明"用于哪条决策"，而不是"参考了某文档"。
2. 官方文档与实测冲突时，**以实测为准**并记录差异（例如 MASM 的 `[rip+sym]` 非法需走 `emit_symbol_lea`）。
3. 新增 S-NN 条目时同步到相关 ADR 的"关联"段。
