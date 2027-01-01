---
card: TC-0010
title: 大栈帧缺少栈探测导致 AV（Windows）
level: L1
status: Done
owner: AI 协作（WorkBuddy）
created: 2026-11-16T01:30:00+08:00
related_requirements: [FR-20, NFR-04]
related_adr: [ADR-0007]
related_risks: [RISK-16]
---

# TC-0010 大栈帧缺少栈探测导致 AV（Windows）

## 背景

为 G2 的「`limits` 覆盖到 5000 符号 / 5000 字面量」做规模探针时撞上一个**与语义无关**的崩溃：一个只有 5000 条 `use("L")` 调用的 `main`，在 Windows 上以 `0xC0000005`（访问违规）退出，且**不稳定**——同一二进制连跑 12 次，7 次崩、5 次正常。

定位过程（全部在 `tests/_test_tmp/scale/`，gitignored）：

1. 纯字符串 5000 正常、纯浮点 5000 正常，字符串+浮点组合崩——一开始被误判为「字面量池相互作用」，实际是干扰项：两者都改变了 `main` 的栈帧大小。
2. `cdb` 抓到现场：`Access violation - code c0000005`，`WARNING: Stack overflow detected. The unwound frames are extracted from outside normal stack bounds`，故障帧 `np_s5000_f500+0x85fd`、返回地址 `0`。
3. 生成的汇编里 `main PROC` 只有一条 `sub rsp, 44016`，中间**没有任何页探测**。
4. 手工在该行前插入逐页探测循环后重新 `ml64`+`link`：补丁产物 **12/12 正常**，原产物 **7/12 崩溃**（同一份汇编，只差这三条指令）。

根因：Windows 的栈按需提交，只在写入时通过 guard page 逐页扩展。序言一次性 `sub rsp, N`（N ≥ 一页）后再写入帧底部，等于跳过了中间所有页的 guard page，落到「已保留未提交」的内存 → `0xC0000005`。崩溃是否发生取决于进入 `main` 时已提交多少栈页，故表现为随机。这是 MSVC 用 `__chkstk` 解决的经典问题，本项目此前没有对应物。

## 目标

1. `frame >= 4096` 时发射逐页探测循环；小帧保持原样（不加指令、不改输出）。
2. 只在 MASM（Windows）路径生效：Linux 内核按需扩展栈，不需要探测，也不该为此改动 GAS 输出。
3. 不改 `Backend` 契约（不加字段、不改调用约定），属 L1 实现缺陷修复。
4. 用可确定复现的用例锁住回归。

## 范围（白名单）

- `src/backend/x64_ir.c`（序言发射点，唯一代码改动）
- `tests/limits/`（新增规模回归用例 + 注册 + `meta.json`）
- 文档：`plan/status.md`、`plan/risks.md`、`09-operations.md`、`07-traceability.md`
- `.ai/`：本卡、索引、`bug-log.md`、会话记录

不允许改动：`Backend` 结构（`backend.h`/`backend_masm.c`/`backend_gas.c` 一行不动）、`matumc.mtm` 自举前端、其他套件。

## 验收标准

| # | 判据 | 检查方式 | 结果 |
| --- | --- | --- | --- |
| R1 | 崩溃可确定复现 | 6000 条 `use()` 语句的 `main`（帧 48 KB）连跑 6 次 | **通过**：修复前 6/6 均为 `0xC0000005` |
| R2 | 修复后同程序不再崩 | 同一 `.mtm`，连跑 6 次 | **通过**：6/6 退出码 0 |
| R3 | 小帧程序汇编不变 | 对比 `control_flow` 用例修复前后的 `.asm` | **通过**：逐字节相同（帧 < 4096 时不发探测） |
| R4 | 全量套件无回归 | `.\test.ps1` | **通过**：131/131、15 套件、退出码 0 |
| R5 | 固定点不变 | `.\bootstrap.ps1 -NoClean` 的 stage1/stage2 SHA256 | **通过**：与 `7300B963…ADA944` 一致 |
| R6 | 文档门禁全绿 | 四条命令 | **通过**：0/0/0 + selftest 9/9 |

## 实际做法

`src/backend/x64_ir.c` 的 `emit_function()` 里，把原本无条件的

```c
buf_appendf(out, "    sub rsp, %d\n", frame);
```

改为按条件分派：`frame >= 4096 && g_target == CODEGEN_MASM` 时先发探测循环

```asm
    mov eax, <frame>
matum_sp<N>:
    sub rsp, 4096
    or dword ptr [rsp], 0     ; 触碰本页，触发提交
    sub eax, 4096
    cmp eax, 4096
    jae matum_sp<N>
    sub rsp, rax              ; 剩余不足一页的部分
```

`g_target` 在 `x64_emit_program()` 里由 `target` 形参赋值；标签计数器随每次发射重置，避免跨编译重名。`eax` 在序言阶段不是活跃值，且每轮减去 4096 后仍在 `[0, frame]` 内，不会出现无符号回绕。

## 偏离项与边界

- **边界 1**：只覆盖 Windows。GAS/Linux 不做探测——内核在缺页时自动扩展栈，加探测是多余指令，且 Linux 运行时本轮仍无证据（`plan/status.md` §5）。
- **边界 2**：栈帧仍随语句数线性增长（6000 条语句 ≈ 48 KB）。本卡只修「大帧会崩」，**不修**「槽位不复用导致帧膨胀」——后者是分配策略问题，改它需要动 `layout_function`，风险与收益另评估。
- **未定性**：`cdb` 下崩溃率下降（12 次里只有 1 次触发），与「进入 `main` 时已提交的栈页数」一致，但没有逐次测量，故未把它写成结论。

## 收口

- 状态：`Done`（2026-11-16T02:05:00+08:00）
- 验证：R1–R6 全过；新增回归用例 `limits/test_many_statements`（6000 条语句）
