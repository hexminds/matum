---
card_id: TC-0090
title: T-18 收口：L2 自举前端编译 x64 内核 String ABI 对齐 + tatum iretq 跨仓交接
level: L2
status: In Progress
owner: funnyddq
created: 2026-12-16
related_fr: [M6, T-18]
related_adr: [ADR-0022, ADR-0023]
related_task: [T-18]
---

# TC-0090 T-18 收口：双前端内核 String ABI 对齐

## 目标
1. 让 `l2_stage3.exe`（自举前端）编译 `tests/x64_os/kernel/kernel.mtm` 并经 Bochs 3.1 验收，与 C11 前端 `build/matumc.exe` 行为一致：`build_image` + `bochs_boot_long_mode` + `bochs_shell_cli` 全绿。
2. 就 `isr.asm` 中硬编码 `db 0x48, 0xCF`（`iretq`）向 `tatum` 仓发交接单，说明待替换为原生 `iretq` 助记符；按跨仓规则只写 `tatum/.ai/inbox/` 来单，不改对方任何既有文件、不 `git add/commit` 对方仓。
3. 保持 `bootstrap.ps1 -Mode l2` 12 模块固定点与 `verify.ps1` 全量不回退。

## 依据（原文引用）
- `SESSION-20261216-04`「已知限制」：`l2_stage3.exe` 的 `String` ABI 为 8 字节 NUL 指针（非 C11 的 16 字节 `{ptr, len}`），且 `s[i]` 按 8 字节步长寻址；如需用其编译 `kernel.mtm`，需对齐 `compiler/` 的 `String` 布局**或改写 `kputs` 为 `pointer(u8)` 遍历**。
- `roadmap.md` T-18：「原型达成，待收口……剩余：L2 自举前端 `String` ABI 对齐以编译 `kernel.mtm`，以及将 `isr.asm` 硬编码 `db 0x48, 0xCF` 替换为 `tatum` `TC-378` 原生 `iretq`」。
- `ADR-0022` I-05：双前端同步且不得破坏 `-Mode l2` 12 模块固定点。

## 变更级别与理由
L2：只改测试内核源码与测试脚本、发跨仓交接单、同步受控文档，**不改编译器前端代码、不改固定点**。
- 备选（否决）：把 `compiler/src/codegen_x64.mtm` 的 `String` 从 8 字节 NUL 指针改成 16 字节 `{ptr,len}` —— 属 ABI 变更，会改变自举固定点并牵动全部 30 套件，风险与范围远超收口需要，且宪章 I-10 要求契约变更先过 ADR。本卡不碰此路。

## 加载的上下文
- [x] `AGENTS.md`
- [x] `documents/plan/roadmap.md` T-18 / `documents/plan/status.md`
- [x] `.ai/sessions/SESSION-20261216-04.md`
- [x] `tests/x64_os/kernel/kernel.mtm` / `test.py` / `isr.asm`
- [x] `compiler/src/codegen_x64.mtm`（emit_data_section / __matum_str_len）
- [x] `src/backend/x64_ir.c`（C11 字符串发射）

## 允许改动的文件（白名单）
- `tests/x64_os/kernel/kernel.mtm`
- `tests/x64_os/test.py`
- `.ai/task-cards/TC-0090-*.md`（新建）
- `.ai/sessions/SESSION-2026*.md`（新建）
- `documents/plan/roadmap.md`（version +0.1）
- `documents/plan/status.md`（version +0.1）
- `tatum/.ai/inbox/2026-12-16-matum-iretq-native.md`（新建来单，唯一跨仓写入）

## 明确禁止
- 不得修改 `src/` 与 `compiler/src/` 任意前端源码；不得改变自举固定点。
- 不得修改 `tatum` 仓 `.ai/inbox/` 之外任何路径。
- 不得删改测试断言；`x64_os` 既有 3 条用例必须保持。

## 验收标准（可判定）
1. 红阶段实测：`MATUM_COMPILER=bootstrap\l2_stage3.exe python tests/x64_os/test.py` → `build_image` PASS，`bochs_boot_long_mode` FAIL（输出 `M4t4n\x00...`）。已取证。
2. 探针：`tests/_test_tmp/abi_probe*.mtm` 双端输出一致（`2/65/66` 与 `65/10/66/92/67`）。已取证。
3. 扩展 `tests/x64_os/test.py`：新增以 `l2_stage3.exe` 为编译器的第二组构建+启动断言（对应双前端一致性），缺 `l2_stage3.exe` 时按既有 skip 口径处理，不得静默当作通过。
4. 绿阶段：`tests/x64_os/test.py`（C11 默认）与其 L2 变体均全绿，COM1 输出含 boot banner 与 `help`/`info`/`mem`/`echo`/`halt` 全部匹配。
5. `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点一致；`verify.ps1` 全绿。
6. `tatum/.ai/inbox/2026-12-16-matum-iretq-native.md` 来单存在且内容含五段式（事实/依据/请求/验收/回执）。

## 实现要点
1. `kernel.mtm`：新增 `pstrcmp(p: pointer(u8), lit: pointer(u8)): i32`；`str_len_raw` 改用 NUL 扫描（`while dereference(p+i) != 0`）；`kputs`、`cmd_eq`、`cmd_starts_with`、`scancode_to_ascii` 的 `String` 字面量改传 `pointer(u8)` 并逐字节 `dereference(p+i)`；保留 `String` 类型名在函数签名兼容处（若两端均接受）或统一换 `pointer(u8)`，以探针为准。
2. `test.py`：抽出 `build_and_boot(compiler, tag)` 复用既有 5 步构建 + Bochs socket 断言；主编译器与 `bootstrap/l2_stage3.exe` 各跑一组，用例名加 `l2_` 前缀区分；缺文件时打印 skip 并保持既有 3 条不动。
3. 文档：roadmap T-18 状态改「收口完成」并指向 TC-0090；status §1/§3/§7 补实测数字与时间；`07-traceability.md` 若需登记则同步升版。

## 风险与剩余项
- 8086 ROM 目标的 String 门禁（ADR-0014）不受影响；本卡只动 x64 测试内核。
- `iretq` 替换依赖 `tatum` 侧 TC-378 进度；本卡只发交接单，不在本仓声称已替换。
