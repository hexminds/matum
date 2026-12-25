---
title: ADR-0044 Atalanta 静态用户程序代码生成
adr_id: ADR-0044
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-25
source_of_truth: false
---

# ADR-0044 Atalanta 静态用户程序代码生成

## 状态

Accepted，2026-12-25 用户批准。

**实现进度**：TC-0140 已交付并验收（Done）。Matum 侧 Win64 COFF 对象、启动与 syscall 包装、
静态 KEX 链接已落地；Linux 由双方从源码独立复验，Tatum `57fb359a` 链接产物 SHA-256
`950a7f7d0f0c99215fdf5283f80a840b184d4448e73919695bc6cc200f3f9c50`；Atalanta 提交
`8c8a30f`/`822e19b`/`03342e1` 完成加载、`syscall`/`sysret` 快速路径执行与退出回收验证。

## 背景

Atalanta 需要独立的静态 ring-3 程序。现有 Linux freestanding 路径使用 ELF64，Windows 使用 COFF64。混合 Tatum 内核对象时会出现格式不兼容。用户要求 Win64 函数调用约定、RIP 相对引用及无加载时重定位的 KEX。

## 约束

- I-01、I-02、I-03、I-12 要求平台细节留在后端与平台层。
- I-04 要求外部汇编器和链接器生成目标文件与镜像。
- P-01、I-05 要求输出确定性与自举固定点验证。
- Tatum 与 Atalanta 属独立仓库，变更通过交接单协调。
- KEX 磁盘格式以 Atalanta 的 kex-executable-format.md 为准。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 独立显式静态 PIC 模式 | 保留现有 Linux SysV 与内核路径，隔离用户 ABI | 需要后端模式与工具链能力检查 | 采纳 |
| B 改变 Linux 默认 ABI | 单一默认值 | 破坏已有 Linux 构建契约 | 否决 |
| C 编译器自行写 KEX | 减少链接器接口依赖 | 违反 I-04 | 否决 |

## 决策

采用 A。按任务卡分片实施。

1. 为用户程序显式选择 Win64 调用约定与静态 PIC 模式。保留现有内核入口及 Linux SysV 默认行为。
2. 用户模式使用 RIP 相对地址和直接相对调用，分离只读代码、只读常量、可写数据及 BSS。禁止产生需加载器修补的地址。
3. 由外部 Tatum 汇编与链接。Linux 内核与用户程序共用经 Tatum 确认支持的对象格式。对象阶段的链接重定位须由链接器静态消解，最终 KEX 不含加载重定位。
4. 启动代码读取 Atalanta 初始栈，按 Win64 ABI 调用 main(argc, argv, envp)，随后调用 exit。auxv 保留在栈布局中。明确栈对齐与 Win64 shadow space。
5. syscall 包装使用 RAX 编号，RDI、RSI、RDX、R10、R8、R9 传参。putstr 和 exit 的编号及字符串表示须与 Atalanta 契约一致。
6. 显式拒绝 TLS、动态链接、导入表、导出表、GOT/PLT、PIE 和绝对地址模型。检查最终镜像无加载重定位。
7. 静态格式、入口和禁止动态链接的选项必须明确传给链接器。工具不支持时报告失败。
8. 验收覆盖 Linux 对象互链、段权限、重复构建字节一致性、拒绝路径及 Atalanta 加载运行。跨仓端到端验收由双方协同完成。

## 理由

保留现有目标契约，复用外部工具链，并在生成阶段约束地址模型。

## 后果

- 正面：独立用户程序具备明确的构建与 ABI 边界。
- 负面：依赖 Tatum 的 KEX 输出及对象格式能力，需跨仓验证。
- 后续：确认初始栈精确布局、syscall 编号及链接器选项，开实现卡并更新需求和追踪矩阵。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01～I-03 | 否 | IR 保持平台无关，后端负责发射 |
| I-04 | 否 | 继续使用外部工具链 |
| I-05～I-06 | 是 | 固定点及新增用例验证 |
| I-07～I-09 | 是 | 同步受控文档与版本 |
| I-10 | 是 | 本 ADR 批准后授权实现 |
| I-11～I-12 | 是 | 更新追踪，平台逻辑限于后端与平台层 |

## 复审触发条件

Tatum 无法静态消解所需相对引用、Atalanta 修改初始栈或 syscall ABI、用户要求支持 PIE 时复审。

## 关联

- ADR-0022、ADR-0040
- I-04、I-10、I-12
- Atalanta KEX 格式规范与 ADR-0036
