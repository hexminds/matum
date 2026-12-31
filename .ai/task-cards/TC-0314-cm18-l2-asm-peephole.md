---
id: TC-0314
title: CM-18 第一切片：L2 -O1 局部窥孔优化模块（asm_peephole.mtm）
level: L2
status: Done
created: 2026-12-31T18:10:00+08:00
owner: funnyddq
related:
  - COMPILER_MATURITY_PLAN
  - CM-18
  - TC-0308
  - TC-0311
whitelist:
  - compiler/matum.toml
  - compiler/src/asm_peephole.mtm
  - compiler/src/codegen_x64.mtm
  - tests/compiler_pkg/test.py
  - docs/plan/compiler-maturity-plan.md
  - .ai/task-cards/TC-0314-cm18-l2-asm-peephole.md
  - .ai/sessions/SESSION-20261231-24.md
---

# TC-0314 — CM-18 第一切片：L2 `-O1` 局部窥孔优化模块（`asm_peephole.mtm`）

## 1. 背景与目标

`TC-0308`（`CM-17`）已在 L2 驱动 `driver.mtm` 接入 `-O0`/`-O1` 开关，`TC-0311`（`CM-11`）已抽离 `asm_buf.mtm` 与 `codegen_target.mtm`，但 `codegen_x64.mtm` 中 `g_opt_level` 尚未生效。

实测 `l2_stage3 -S` 输出的 `benchmarks/pi/pi.mtm` 发现热循环存在大量冗余指令与 `[rsp]` 往返：
- `cmp a, b; setcc al; movzx rax, al; test rax, rax; jz L`（5 条指令 → 2 条 `cmp a, b; j!cc L`）；
- `movsd xmm0, op; movsd xmm1, xmm0`（串行拷贝 → `movsd xmm1, op`）；
- `sub rsp, 16; movsd qword ptr [rsp], xmm0; movsd xmm1, op; movsd xmm0, qword ptr [rsp]; add rsp, 16`（5 条 → 1 条）；
- `sub rsp, 8; push rax; mov rax, op; mov rcx, rax; pop rax; add rsp, 8`（6 条 → 1 条）；
- `mov [rbp-X], r; mov r, [rbp-X]` 及 `movsd` 对应回读（冗余回读删除）；
- `mov r, r` 自拷贝、`cmp r, 0` → `test r, r`、`mov r, 0` → `xor r32, r32`（仅限标志位已死位置）。

本卡在 `CM-18` 第一切片中新增纯函数模块 `compiler/src/asm_peephole.mtm`，仅在 `g_opt_level >= 1` 时对 `.code` 段的规范 MASM 文本执行确定性、基本块内窥孔优化。

## 2. 五要素设计方案

1. **改动点与文件**：
   - 新增 `compiler/src/asm_peephole.mtm`（`deps = ["asm_buf"]`），导出 `optimize_masm(src, dst)`；
   - `compiler/matum.toml` 注册 `[[module]] name = "asm_peephole"`，并在 `codegen_x64.deps` 加入 `"asm_peephole"`；
   - `compiler/src/codegen_x64.mtm` 在 `emit_unit_mod` 拼接 `body_ab` 之前（Linux/Darwin 转换之前），增加 `if (g_opt_level >= 1)` 调用 `asm_peephole::optimize_masm`；
   - `tests/compiler_pkg/test.py` 的 `self_modules` 加入 `asm_peephole.mtm`，并新增 `-O1` 窥孔效果、确定性与语义等价用例。
2. **技术取向**：
   - 基于 `AsmBuf` 行切片数组执行多趟（最多 3 趟）基本块内窥孔重写；
   - 仅匹配 `codegen_x64` 发出的规范 MASM 行，**绝不**跨标签、`PROC`/`ENDP`、`call`、`jmp`、`j*`、`ret`、`lock`/`*fence` 等屏障；
   - `sub rsp, 8; push rax; ...; pop rax; add rsp, 8` 与 `sub rsp, 16; movsd [rsp], xmm0; ...; movsd xmm0, [rsp]; add rsp, 16` 严格校验中间操作数不含 `rsp`/`rax`/`rcx`（或 `rsp`/`xmm0`/`xmm1`）。
3. **兼容性与影响面**：
   - 默认 `-O0` 路径**完全不变**，不影响 L2 自举固定点基线；
   - 优化发生在目标方言转换（`convert_masm_to_darwin` / `convert_masm_to_linux`）之前，天然同时覆盖 Windows Win64、Linux SysV 与 Darwin Mach-O。
4. **被否决方案及理由**：
   - *直接在 `codegen_x64.mtm` 16,000 行代码中散落 `if (g_opt_level >= 1)` 改写发射逻辑*：否决，改动面极大、易引入 Win64 栈相位回归（`BUG-069`）且难以与 `CM-11` 解耦。
   - *在目标方言转换之后对 MASM/Tatum/Darwin 三套语法分别做窥孔*：否决，重复维护三份规则且容易漏修跨平台差异。
5. **验证方式与期望值来源**：
   - 基准对比：`python benchmarks/pi/run.py --runs 3 --warmup 1` 实测 `l2_stage3 -O1` 相对 `l2_stage3 -O0` 的耗时与输出一致（`3.141592653590`）；
   - 单测：`tests/compiler_pkg/test.py` 断言 `-O1` 消除目标冗余序列、与 `-O0` 输出一致且两次编译逐字节确定；
   - 终验：`python tools/verify.py --bootstrap` 全绿（含 L2 16 模块固定点与 C11/L2 全量测试）。

## 3. 验收标准

- [x] `compiler/src/asm_peephole.mtm` 独立模块编译通过，无反向/循环依赖；
- [x] `-O0` 输出不受影响，`-O1` 消除上述真实冗余序列且输出确定；
- [x] `benchmarks/pi/run.py` 中 `l2_stage3 -O1` 实测快于 `l2_stage3 -O0` 且结果精确等于 `3.141592653590`（`1378.54ms` → `926.12ms`，提速 `1.49x` / 下降 `32.8%`，并快于 C11 `release matumc -O1` 的 `1127.91ms`）；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（174.78s，16 模块固定点 `D3E6FB8F9F0AC5782DFBF0843417A16010B5F0CBA8F3C8909FD9382D75D27B02`，C11 `1124/1124`，L2 `864/864`）。
