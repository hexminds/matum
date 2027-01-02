# Sessions Index

> 生成物：`python tools/gen_ai_index.py`。**不要手工编辑**——新交接记录写完后重跑生成器。
> 定位：`grep -n '^### ' .ai/sessions/INDEX.md` 直接跳到月份。
> **不要整读**本文件：用 grep 找条，只打开命中的那一份。
> 收录 322 份：当前 66 份，归档 256 份。

### 2027-01（46 份）

| Date | Session | Topic | Location |
| --- | --- | --- | --- |
| 2027-01-02 | `SESSION-20270102-22` | TC-0384 — array_param SSA entry block params (0/28 incomplete functions) | [SESSION-20270102-22.md](SESSION-20270102-22.md) |
| 2027-01-02 | `SESSION-20270102-21` | TC-0383 — local-array SSA IR_LOAD and array_param forwarding (remaining 4 functions -> 0) | [SESSION-20270102-21.md](SESSION-20270102-21.md) |
| 2027-01-02 | `SESSION-20270102-20` | TC-0382 — IRF_SRET call forwarding and match-arm ssa_env leak fix | [SESSION-20270102-20.md](SESSION-20270102-20.md) |
| 2027-01-02 | `SESSION-20270102-19` | TC-0381 — emit SSA immediates for size_of/align_of/offset_of/comptime | [SESSION-20270102-19.md](SESSION-20270102-19.md) |
| 2027-01-02 | `SESSION-20270102-18` | TC-0380 — decay_agg_ptr call-arg forwarding in C11 SSA IR | [SESSION-20270102-18.md](SESSION-20270102-18.md) |
| 2027-01-02 | `SESSION-20270102-17` | TC-0379 — full 28-module SSA audit and str_to_ptr call-arg forwarding | [SESSION-20270102-17.md](SESSION-20270102-17.md) |
| 2027-01-02 | `SESSION-20270102-16` | TC-0378 — SSA fallback audit and call metadata forwarding (sym_plain_extern / sym_export_name / cal… | [SESSION-20270102-16.md](SESSION-20270102-16.md) |
| 2027-01-02 | `SESSION-20270102-15` | CM-16 S3 (ADR-0084 / TC-0376) — C11 SSA AVX2/FMA auto-vectorization | [SESSION-20270102-15.md](SESSION-20270102-15.md) |
| 2027-01-02 | `SESSION-20270102-14` | CM-16 S2 (ADR-0084 / TC-0375) — popcnt/tzcnt/lzcnt compile-time intrinsics and -O1 cmovne | [SESSION-20270102-14.md](SESSION-20270102-14.md) |
| 2027-01-02 | `SESSION-20270102-13` | CM-16 S1 (ADR-0084 / TC-0374) — --target-feature flags and #[cfg(target_feature = "...")] | [SESSION-20270102-13.md](SESSION-20270102-13.md) |
| 2027-01-02 | `SESSION-20270102-12` | CM-22 (ADR-0083 / TC-0373) — #[naked]/#[interrupt] contract, cld prologue, and SMP guarantees | [SESSION-20270102-12.md](SESSION-20270102-12.md) |
| 2027-01-02 | `SESSION-20270102-11` | CM-12 S3c (TC-0372) — remove convert_masm_to_darwin, emit_line_strip_ptr, and is_linux_shim_sym | [SESSION-20270102-11.md](SESSION-20270102-11.md) |
| 2027-01-02 | `SESSION-20270102-10` | CM-12 S2b (TC-0371) — matumc native SysV default ABI on darwin-x64 verified on silverfox and Windows | [SESSION-20270102-10.md](SESSION-20270102-10.md) |
| 2027-01-02 | `SESSION-20270102-09` | CM-10 Windows PE -g forwarding enabled after tatum TC-538 (dd0763fc) | [SESSION-20270102-09.md](SESSION-20270102-09.md) |
| 2027-01-02 | `SESSION-20270102-08` | Tatum ADR 0315/IO003 receipt consumption and CM-12 S3b (TC-0370) | [SESSION-20270102-08.md](SESSION-20270102-08.md) |
| 2027-01-02 | `SESSION-20270102-07` | Project status audit, inbox/card cleanup (7e28fa5), tatum LK009/IO003 handoff, CI check, and CM-12… | [SESSION-20270102-07.md](SESSION-20270102-07.md) |
| 2027-01-02 | `SESSION-20270102-06` | BUG-178 root cause and fix — C11 implicit struct-to-pointer argument decay (TC-0368) | [SESSION-20270102-06.md](SESSION-20270102-06.md) |
| 2027-01-02 | `SESSION-20270102-05` | CM-10 closeout — upstream TC-533 receipt, leading %line marker, GDB .mtm source-line smoke green | [SESSION-20270102-05.md](SESSION-20270102-05.md) |
| 2027-01-02 | `SESSION-20270102-04` | CM-10 S3 — Linux -g link forwarding (TC-0363), BUG-173/174 closed, upstream BUG-180 handoff | [SESSION-20270102-04.md](SESSION-20270102-04.md) |
| 2027-01-02 | `SESSION-20270102-03` | CM-03 / NP-13 closeout — Linux full language suite green on both frontends (TC-0367) | [SESSION-20270102-03.md](SESSION-20270102-03.md) |
| 2027-01-02 | `SESSION-20270102-02` | Build-input constants and product version identity (TC-0366 / ADR-0082 / FR-38) | [SESSION-20270102-02.md](SESSION-20270102-02.md) |
| 2027-01-02 | `SESSION-20270102-01` | matumc Linux host self-hosted suite bring-up (TC-0364 / CM-03) | [SESSION-20270102-01.md](SESSION-20270102-01.md) |
| 2027-01-01 | `SESSION-20270101-24` | Fix suite-output column alignment and BUG-168 interrupt GP register save/restore (TC-0359) | [SESSION-20270101-24.md](SESSION-20270101-24.md) |
| 2027-01-01 | `SESSION-20270101-23` | Verify HEAD baseline, refresh status/plan docs, and log BUG-168 interrupt register-save gap | [SESSION-20270101-23.md](SESSION-20270101-23.md) |
| 2027-01-01 | `SESSION-20270101-22` | Drop tracking/ handoff notes to 13 sibling repos and fix BUG-163 (TC-0358) | [SESSION-20270101-22.md](SESSION-20270101-22.md) |
| 2027-01-01 | `SESSION-20270101-21` | Relocate task-cards, bug-log, perf-baseline, and development-log into tracking/ | [SESSION-20270101-21.md](SESSION-20270101-21.md) |
| 2027-01-01 | `SESSION-20270101-20` | Fix BUG-167: Dynamic `realloc` Growth for L2 `ext_*` Symbol Tables (TC-0356) | [SESSION-20270101-20.md](SESSION-20270101-20.md) |
| 2027-01-01 | `SESSION-20270101-19` | Built-in `cstr` and `c"..."` Literals (CM-21 S2 / TC-0355) | [SESSION-20270101-19.md](SESSION-20270101-19.md) |
| 2027-01-01 | `SESSION-20270101-18` | Unified Compiler Stage Naming (TC-0354 / ADR-0081) | [SESSION-20270101-18.md](SESSION-20270101-18.md) |
| 2027-01-01 | `SESSION-20270101-17` | Retire L1 Single-File Bootstrap & Rename Bootstrap Artifacts (TC-0353 / ADR-0080) | [SESSION-20270101-17.md](SESSION-20270101-17.md) |
| 2027-01-01 | `SESSION-20270101-16` | Convert tracked non-test `.mtm` SPDX copyright headers to `/* ... */` (`ADR-0078`, committed as `e7… | [SESSION-20270101-16.md](SESSION-20270101-16.md) |
| 2027-01-01 | `SESSION-20270101-15` | Complete the remaining batches of `TC-0350`: translate `docs/traceability.md`, `docs/technology-sel… | [SESSION-20270101-15.md](SESSION-20270101-15.md) |
| 2027-01-01 | `SESSION-20270101-14` | Align `matum` public-repo documentation with international English-as-source-of-truth standards, re… | [SESSION-20270101-14.md](SESSION-20270101-14.md) |
| 2027-01-01 | `SESSION-20270101-13` | GitHub Actions macOS 迁移、ADR-0054 arm64 修订与 BUG-165/BUG-166 修复收口 | [SESSION-20270101-13.md](SESSION-20270101-13.md) |
| 2027-01-01 | `SESSION-20270101-12` | CM-15 S2（TC-0349）双前端零堆 `dynamic(Trait)` vtable 发射与方法派发收口 | [SESSION-20270101-12.md](SESSION-20270101-12.md) |
| 2027-01-01 | `SESSION-20270101-11` | CM-15 S1（TC-0347）双前端零堆 `dynamic(Trait)` 解析与校验收口 | [SESSION-20270101-11.md](SESSION-20270101-11.md) |
| 2027-01-01 | `SESSION-20270101-10` | 处理两份 inbox 交接单（Apache-2.0 / SPDX + tatum TinyCC Ubuntu 复验） | [SESSION-20270101-10.md](SESSION-20270101-10.md) |
| 2027-01-01 | `SESSION-20270101-09` | CM-15 起草 ADR-0077（零堆 `dyn(Trait)` 动态 trait 对象）并同步 CM-14 状态 | [SESSION-20270101-09.md](SESSION-20270101-09.md) |
| 2027-01-01 | `SESSION-20270101-08` | 修复 BUG-162（C11 `diag_error` 未累计错误计数导致退出码误为 `0`） | [SESSION-20270101-08.md](SESSION-20270101-08.md) |
| 2027-01-01 | `SESSION-20270101-07` | 修复 BUG-161（C11 `parse_struct_decl` 提前注册导致 `#[packed]` 位域误报） | [SESSION-20270101-07.md](SESSION-20270101-07.md) |
| 2027-01-01 | `SESSION-20270101-06` | CM-14 S2（TC-0346）双前端硬件打包位域读/写降级 | [SESSION-20270101-06.md](SESSION-20270101-06.md) |
| 2027-01-01 | `SESSION-20270101-05` | CM-14 批准 ADR-0076 并完成 S1（TC-0345）双前端打包位域解析与布局校验 | [SESSION-20270101-05.md](SESSION-20270101-05.md) |
| 2027-01-01 | `SESSION-20270101-04` | CM-13 S3 / TC-0344 双前端定长数组 `comptime` 常量表 | [SESSION-20270101-04.md](SESSION-20270101-04.md) |
| 2027-01-01 | `SESSION-20270101-03` | CM-13 S2 / TC-0343 双前端标量 `comptime function` 与 `comptime { ... }` | [SESSION-20270101-03.md](SESSION-20270101-03.md) |
| 2027-01-01 | `SESSION-20270101-02` | TC-0342 修复 BUG-159（L2 指针返回与推导写宽） | [SESSION-20270101-02.md](SESSION-20270101-02.md) |
| 2027-01-01 | `SESSION-20270101-01` | CM-13 / 批准 ADR-0075 并完成 S1（TC-0341）双前端增强 static_assert 与 eval_const_int 对齐 | [SESSION-20270101-01.md](SESSION-20270101-01.md) |

### 2026-12（256 份）

| Date | Session | Topic | Location |
| --- | --- | --- | --- |
| 2026-12-31 | `SESSION-20261231-54` | CM-13 起草 ADR-0075（受限 comptime 求值与增强 static_assert） | [archive/2026-12/SESSION-20261231-54.md](archive/2026-12/SESSION-20261231-54.md) |
| 2026-12-31 | `SESSION-20261231-53` | CM-04 收官 / 批准 ADR-0074 并同步宪章与过期计划文档 | [archive/2026-12/SESSION-20261231-53.md](archive/2026-12/SESSION-20261231-53.md) |
| 2026-12-31 | `SESSION-20261231-52` | CM-20 收官 / 批准 ADR-0073（L2 编译器 IR / SSA 策略） | [archive/2026-12/SESSION-20261231-52.md](archive/2026-12/SESSION-20261231-52.md) |
| 2026-12-31 | `SESSION-20261231-51` | CM-12 S1c / TC-0340 L2 符号地址 lea 方言发射助手（直出 Tatum/NASM [rel sym]） | [archive/2026-12/SESSION-20261231-51.md](archive/2026-12/SESSION-20261231-51.md) |
| 2026-12-31 | `SESSION-20261231-50` | CM-12 S1b / TC-0339 L2 数据段方言发射助手（直出 Tatum/NASM db/dq/times/resb） | [archive/2026-12/SESSION-20261231-50.md](archive/2026-12/SESSION-20261231-50.md) |
| 2026-12-31 | `SESSION-20261231-49` | CM-12 S1 / TC-0338 L2 codegen_target 方言发射助手与直出 Tatum/NASM 指令 | [archive/2026-12/SESSION-20261231-49.md](archive/2026-12/SESSION-20261231-49.md) |
| 2026-12-31 | `SESSION-20261231-48` | CM-10 S2 / TC-0337 `-O1 -g` 的 `SsaInstr.line` 传播与 `x64_ssa` `%line` 输出 | [archive/2026-12/SESSION-20261231-48.md](archive/2026-12/SESSION-20261231-48.md) |
| 2026-12-31 | `SESSION-20261231-47` | CM-10 S1 / TC-0336 批准 ADR-0071 并落地 C11 `-g` 与 `%line` 调试行号标记 | [archive/2026-12/SESSION-20261231-47.md](archive/2026-12/SESSION-20261231-47.md) |
| 2026-12-31 | `SESSION-20261231-46` | CM-09b 收官 / TC-0335 C11 后端窥孔、强度削减与偏移寻址拷贝 | [archive/2026-12/SESSION-20261231-46.md](archive/2026-12/SESSION-20261231-46.md) |
| 2026-12-31 | `SESSION-20261231-45` | 修复 BUG-158（C11 编出的 `l2_stage1` 7 套件 `0xC0000005` AV） | [archive/2026-12/SESSION-20261231-45.md](archive/2026-12/SESSION-20261231-45.md) |
| 2026-12-31 | `SESSION-20261231-44` | CM-09 收官 / TC-0334 切换 C11 默认优化档位为 `-O1` | [archive/2026-12/SESSION-20261231-44.md](archive/2026-12/SESSION-20261231-44.md) |
| 2026-12-31 | `SESSION-20261231-43` | CM-09 / TC-0333 `-O1` 全量差分验证与两处 SSA 双发射缺陷修复 | [archive/2026-12/SESSION-20261231-43.md](archive/2026-12/SESSION-20261231-43.md) |
| 2026-12-31 | `SESSION-20261231-42` | CM-07 收官 / TC-0332 补齐枚举 `match` SSA 双发射 | [archive/2026-12/SESSION-20261231-42.md](archive/2026-12/SESSION-20261231-42.md) |
| 2026-12-31 | `SESSION-20261231-41` | CM-07 / TC-0331 补齐 `?` 错误传播 SSA 双发射 | [archive/2026-12/SESSION-20261231-41.md](archive/2026-12/SESSION-20261231-41.md) |
| 2026-12-31 | `SESSION-20261231-40` | CM-07 / TC-0330 补齐 `sret` 入口参数与 `return` SSA 双发射 | [archive/2026-12/SESSION-20261231-40.md](archive/2026-12/SESSION-20261231-40.md) |
| 2026-12-31 | `SESSION-20261231-39` | CM-07 / TC-0329 补齐枚举构造与负载写入 SSA 双发射 | [archive/2026-12/SESSION-20261231-39.md](archive/2026-12/SESSION-20261231-39.md) |
| 2026-12-31 | `SESSION-20261231-38` | CM-11 S12 收官 / TC-0328 无环抽离 `codegen_atomic.mtm` | [archive/2026-12/SESSION-20261231-38.md](archive/2026-12/SESSION-20261231-38.md) |
| 2026-12-31 | `SESSION-20261231-37` | CM-11 S11 / TC-0327 无环抽离 `codegen_check.mtm` | [archive/2026-12/SESSION-20261231-37.md](archive/2026-12/SESSION-20261231-37.md) |
| 2026-12-31 | `SESSION-20261231-36` | CM-11 S10 / TC-0326 无环抽离 `codegen_lit.mtm` | [archive/2026-12/SESSION-20261231-36.md](archive/2026-12/SESSION-20261231-36.md) |
| 2026-12-31 | `SESSION-20261231-35` | CM-11 S9 / TC-0325 无环抽离 `codegen_sr.mtm` | [archive/2026-12/SESSION-20261231-35.md](archive/2026-12/SESSION-20261231-35.md) |
| 2026-12-31 | `SESSION-20261231-34` | CM-11 S8 / TC-0324 无环抽离 `codegen_data.mtm` | [archive/2026-12/SESSION-20261231-34.md](archive/2026-12/SESSION-20261231-34.md) |
| 2026-12-31 | `SESSION-20261231-33` | CM-11 S7 / TC-0323 无环抽离 `codegen_i128.mtm` 并修复 `BUG-155` | [archive/2026-12/SESSION-20261231-33.md](archive/2026-12/SESSION-20261231-33.md) |
| 2026-12-31 | `SESSION-20261231-32` | CM-11 S6 / TC-0322 无环抽离 `codegen_inline_asm.mtm`（内联汇编校验与发射） | [archive/2026-12/SESSION-20261231-32.md](archive/2026-12/SESSION-20261231-32.md) |
| 2026-12-31 | `SESSION-20261231-31` | CM-11 S5 / TC-0321 无环抽离 `codegen_runtime.mtm`（运行时 helper 发射） | [archive/2026-12/SESSION-20261231-31.md](archive/2026-12/SESSION-20261231-31.md) |
| 2026-12-31 | `SESSION-20261231-30` | CM-11 S4 / TC-0320 无环抽离 `codegen_mono.mtm`（泛型单态化 pass） | [archive/2026-12/SESSION-20261231-30.md](archive/2026-12/SESSION-20261231-30.md) |
| 2026-12-31 | `SESSION-20261231-29` | CM-11 S3 / TC-0319 抽离 `codegen_ctx.mtm`（`StructReg` 与 `CodegenCtx` 底座） | [archive/2026-12/SESSION-20261231-29.md](archive/2026-12/SESSION-20261231-29.md) |
| 2026-12-31 | `SESSION-20261231-28` | CM-11 S2 / TC-0318 抽离 `codegen_abi.mtm` 与 `codegen_types.mtm` 并修复 `BUG-154` | [archive/2026-12/SESSION-20261231-28.md](archive/2026-12/SESSION-20261231-28.md) |
| 2026-12-31 | `SESSION-20261231-27` | CM-19 S2 / TC-0317 L2 `-O1` 纯叶子函数 `xmm6..xmm13` 按需保存恢复与 `Rule 14` 冗余 `movsd` 折叠 | [archive/2026-12/SESSION-20261231-27.md](archive/2026-12/SESSION-20261231-27.md) |
| 2026-12-31 | `SESSION-20261231-26` | CM-19 S1 / TC-0316 L2 `-O1` FP 栈暂存消除与纯叶子函数标量寄存器缓存 | [archive/2026-12/SESSION-20261231-26.md](archive/2026-12/SESSION-20261231-26.md) |
| 2026-12-31 | `SESSION-20261231-25` | CM-18 S2 / TC-0315 L2 `-O1` 2 的幂强度削减、宽拷贝与 `BUG-153` 修复 | [archive/2026-12/SESSION-20261231-25.md](archive/2026-12/SESSION-20261231-25.md) |
| 2026-12-31 | `SESSION-20261231-24` | CM-18 S1 / TC-0314 L2 `-O1` 局部窥孔优化与基准对比 | [archive/2026-12/SESSION-20261231-24.md](archive/2026-12/SESSION-20261231-24.md) |
| 2026-12-31 | `SESSION-20261231-23` | 修复 BUG-152（L2 清单模式 `use ns::mod as alias;` 模块别名解析） | [archive/2026-12/SESSION-20261231-23.md](archive/2026-12/SESSION-20261231-23.md) |
| 2026-12-31 | `SESSION-20261231-22` | BUG-151 / TC-0312 修复 L2 清单模式同名限定调用栈溢出 | [archive/2026-12/SESSION-20261231-22.md](archive/2026-12/SESSION-20261231-22.md) |
| 2026-12-31 | `SESSION-20261231-21` | CM-11 / TC-0311 抽离 `asm_buf.mtm` 与 `codegen_target.mtm` | [archive/2026-12/SESSION-20261231-21.md](archive/2026-12/SESSION-20261231-21.md) |
| 2026-12-31 | `SESSION-20261231-20` | TC-0309 统一 L2 驱动文件名为 `compiler/src/driver.mtm` | [archive/2026-12/SESSION-20261231-20.md](archive/2026-12/SESSION-20261231-20.md) |
| 2026-12-31 | `SESSION-20261231-19` | CM-17 / TC-0308 L2 接入 `-O0` / `-O1` 开关与基准护栏 | [archive/2026-12/SESSION-20261231-19.md](archive/2026-12/SESSION-20261231-19.md) |
| 2026-12-31 | `SESSION-20261231-18` | BUG-150 / TC-0306 修复 `x64_ssa.c` 窄整数宽度归一化 | [archive/2026-12/SESSION-20261231-18.md](archive/2026-12/SESSION-20261231-18.md) |
| 2026-12-31 | `SESSION-20261231-17` | BUG-127 / TC-0301 修复 `lower_logical` 嵌套 `&&`/`\|\|` 缺陷 | [archive/2026-12/SESSION-20261231-17.md](archive/2026-12/SESSION-20261231-17.md) |
| 2026-12-31 | `SESSION-20261231-16` | CM-09 S3 / TC-0300 `--manifest -O1` 接线与跨模块 `LK005` 修复 | [archive/2026-12/SESSION-20261231-16.md](archive/2026-12/SESSION-20261231-16.md) |
| 2026-12-31 | `SESSION-20261231-15` | CM-09 S2 / TC-0299 26 套件 `-O0`/`-O1` 差分验证与枚举 SSA 绑定修复 | [archive/2026-12/SESSION-20261231-15.md](archive/2026-12/SESSION-20261231-15.md) |
| 2026-12-31 | `SESSION-20261231-14` | CM-09 S1 / TC-0298 新增 `-O0` / `-O1` 优化档位开关 | [archive/2026-12/SESSION-20261231-14.md](archive/2026-12/SESSION-20261231-14.md) |
| 2026-12-31 | `SESSION-20261231-13` | 更新性能优化计划并完成 TinyCC vs GCC C11 编译速度实测 | [archive/2026-12/SESSION-20261231-13.md](archive/2026-12/SESSION-20261231-13.md) |
| 2026-12-31 | `SESSION-20261231-12` | CM-08b / TC-0296 `x64_ssa.c` 并行拷贝调度消除与 Win64 混合参数 ABI 对齐 | [archive/2026-12/SESSION-20261231-12.md](archive/2026-12/SESSION-20261231-12.md) |
| 2026-12-31 | `SESSION-20261231-11` | CM-08 / TC-0295 为 `x64_ssa.c` 补齐浮点 XMM 寄存器分配发射 | [archive/2026-12/SESSION-20261231-11.md](archive/2026-12/SESSION-20261231-11.md) |
| 2026-12-31 | `SESSION-20261231-10` | CM-08 / TC-0294 将 `ssa_regalloc` 接入 x64 后端 | [archive/2026-12/SESSION-20261231-10.md](archive/2026-12/SESSION-20261231-10.md) |
| 2026-12-31 | `SESSION-20261231-09` | CM-07 / TC-0293 补齐 `lower_panic` SSA 双发射 | [archive/2026-12/SESSION-20261231-09.md](archive/2026-12/SESSION-20261231-09.md) |
| 2026-12-31 | `SESSION-20261231-08` | CM-07 / TC-0292 审计 19 处 `incomplete = 1` 并补齐 `get_unchecked`/`set_unchecked` SSA 双发射 | [archive/2026-12/SESSION-20261231-08.md](archive/2026-12/SESSION-20261231-08.md) |
| 2026-12-31 | `SESSION-20261231-07` | CM-06 / TC-0291 审计 17 处 `incomplete = 1` 并补齐 `AST_TUPLE` / `AST_RANGE` SSA 双发射 | [archive/2026-12/SESSION-20261231-07.md](archive/2026-12/SESSION-20261231-07.md) |
| 2026-12-31 | `SESSION-20261231-06` | CM-05 / TC-0290 SSA 双发射补齐 `IRV_FUNC` `lea`、`IR_PTR_SUB` 与 `IR_PTR_DIFF` | [archive/2026-12/SESSION-20261231-06.md](archive/2026-12/SESSION-20261231-06.md) |
| 2026-12-31 | `SESSION-20261231-05` | ADR-0070 全源码可信自举定案与 TinyCC S1 双宿主固定点验证 | [archive/2026-12/SESSION-20261231-05.md](archive/2026-12/SESSION-20261231-05.md) |
| 2026-12-31 | `SESSION-20261231-04` | ADR-0069 `Range(T)` / `RangeInclusive(T)` 双前端落地与 `NP-14` 收官 | [archive/2026-12/SESSION-20261231-04.md](archive/2026-12/SESSION-20261231-04.md) |
| 2026-12-31 | `SESSION-20261231-03` | ADR-0068 原生非标签 `union` 双前端落地与全量收口 | [archive/2026-12/SESSION-20261231-03.md](archive/2026-12/SESSION-20261231-03.md) |
| 2026-12-31 | `SESSION-20261231-02` | ADR-0067 `never` 类型双前端落地与全量收口 | [archive/2026-12/SESSION-20261231-02.md](archive/2026-12/SESSION-20261231-02.md) |
| 2026-12-31 | `SESSION-20261231-01` | TC-0284 NP-07 `--target=uefi` 双前端落地与收件箱回执消费 | [archive/2026-12/SESSION-20261231-01.md](archive/2026-12/SESSION-20261231-01.md) |
| 2026-12-30 | `SESSION-20261230-42` | TC-0283 ADR-0066 S2 多元组双前端落地收口 | [archive/2026-12/SESSION-20261230-42.md](archive/2026-12/SESSION-20261230-42.md) |
| 2026-12-30 | `SESSION-20261230-41` | TC-0282 预置标准库按可达性裁剪（C11 首版） | [archive/2026-12/SESSION-20261230-41.md](archive/2026-12/SESSION-20261230-41.md) |
| 2026-12-30 | `SESSION-20261230-40` | ADR-0066 起草批准（Q1=A, Q2=A, Q3=B）与 TC-0280（S1）：零大小单元类型 () 双前端落地 | [archive/2026-12/SESSION-20261230-40.md](archive/2026-12/SESSION-20261230-40.md) |
| 2026-12-30 | `SESSION-20261230-39` | ADR-0065 0.2 文档对齐提交（6b0f55f）与 TC-0279（S2）：单引号 rune 字面量与 String::as_str() 双前端落地 | [archive/2026-12/SESSION-20261230-39.md](archive/2026-12/SESSION-20261230-39.md) |
| 2026-12-30 | `SESSION-20261230-38` | NP-10 / ADR-0065 批准与 TC-0278（S1）：原生 str/rune 类型内核与双前端落地 | [archive/2026-12/SESSION-20261230-38.md](archive/2026-12/SESSION-20261230-38.md) |
| 2026-12-30 | `SESSION-20261230-37` | TC-0277（ADR-0064 M4d-2）：IR_BOUNDS_CHECK、三规则保守消除与 --ssa-stats 4 项统计 | [archive/2026-12/SESSION-20261230-37.md](archive/2026-12/SESSION-20261230-37.md) |
| 2026-12-30 | `SESSION-20261230-36` | ADR-0064 批准入库（73915b0）与 TC-0276（M4d-1）：SSA noalias 元数据与屏障保护验证 | [archive/2026-12/SESSION-20261230-36.md](archive/2026-12/SESSION-20261230-36.md) |
| 2026-12-30 | `SESSION-20261230-35` | TC-0275（ADR-0063 M4c-2）：数组/切片默认边界检查、编译期常量越界报错与方法形式 get_unchecked 双前端落地 | [archive/2026-12/SESSION-20261230-35.md](archive/2026-12/SESSION-20261230-35.md) |
| 2026-12-30 | `SESSION-20261230-34` | ADR-0063 批准与 TC-0274（M4c-1）：必填显式 Ordering::* 五档原子内存序双前端落地 | [archive/2026-12/SESSION-20261230-34.md](archive/2026-12/SESSION-20261230-34.md) |
| 2026-12-30 | `SESSION-20261230-33` | TC-0273：清理历史 AST_NEW / AST_DELETE / IR_NEW / IR_DELETE 与 L2 AST_OBJ_NEW / AST_OBJ_DEL 死代码 | [archive/2026-12/SESSION-20261230-33.md](archive/2026-12/SESSION-20261230-33.md) |
| 2026-12-30 | `SESSION-20261230-32` | TC-0272（ADR-0062 M4b-3）：D-A 淘汰 new/delete（双前端报错）并迁移标准库与存量测试 | [archive/2026-12/SESSION-20261230-32.md](archive/2026-12/SESSION-20261230-32.md) |
| 2026-12-30 | `SESSION-20261230-31` | TC-0271：修复全部 Open 缺陷 BUG-122 与 BUG-123（双前端清零） | [archive/2026-12/SESSION-20261230-31.md](archive/2026-12/SESSION-20261230-31.md) |
| 2026-12-30 | `SESSION-20261230-30` | TC-0270（ADR-0062 M4b-2）：NonBlockingAllocator、Arena-1/2 标准库落地与跨模块修复 | [archive/2026-12/SESSION-20261230-30.md](archive/2026-12/SESSION-20261230-30.md) |
| 2026-12-30 | `SESSION-20261230-29` | ADR-0062（N-B + D-A）批准、设计取舍记录与 TC-0269（M4b-1）双前端落地 | [archive/2026-12/SESSION-20261230-29.md](archive/2026-12/SESSION-20261230-29.md) |
| 2026-12-30 | `SESSION-20261230-28` | TC-0268（ADR-0061 M4a）：MaybeUninit(T) 与确定性初始化规则收紧（策略 A，双前端） | [archive/2026-12/SESSION-20261230-28.md](archive/2026-12/SESSION-20261230-28.md) |
| 2026-12-30 | `SESSION-20261230-27` | TC-0267（ADR-0060 M3c）：Slice/Str 内置非逃逸借用视图（B1/R1）与 RawSlice/RawStr（双前端） | [archive/2026-12/SESSION-20261230-27.md](archive/2026-12/SESSION-20261230-27.md) |
| 2026-12-30 | `SESSION-20261230-26` | TC-0266（ADR-0060 M3b-2）：双前端落地非重叠字段拆分借用、R1 返回借用绑定、调用实参别名与 linear 消费冻结 | [archive/2026-12/SESSION-20261230-26.md](archive/2026-12/SESSION-20261230-26.md) |
| 2026-12-30 | `SESSION-20261230-25` | TC-0265（ADR-0060 M3b-1）：双前端落地函数内精简版 Polonius CFG/loan 数据流与基础 XOR 独占检查 | [archive/2026-12/SESSION-20261230-25.md](archive/2026-12/SESSION-20261230-25.md) |
| 2026-12-30 | `SESSION-20261230-24` | BUG-119 双前端拒绝枚举变体旧点号写法 Color.RED（ADR-0017），并起草 TC-0265（M3b-1） | [archive/2026-12/SESSION-20261230-24.md](archive/2026-12/SESSION-20261230-24.md) |
| 2026-12-30 | `SESSION-20261230-23` | TC-0264：ADR-0060 M3a（B1 非逃逸引用禁令与 G2 裸可变全局 unsafe 隔离，双前端） | [archive/2026-12/SESSION-20261230-23.md](archive/2026-12/SESSION-20261230-23.md) |
| 2026-12-30 | `SESSION-20261230-22` | TC-0263：将 L2 codegen_x64.mtm 内存安全静态分析 pass 抽离为 compiler/src/sema_mem.mtm | [archive/2026-12/SESSION-20261230-22.md](archive/2026-12/SESSION-20261230-22.md) |
| 2026-12-30 | `SESSION-20261230-21` | ADR-0059 / TC-0262：单卡补齐后续 6 份受控文档同步 | [archive/2026-12/SESSION-20261230-21.md](archive/2026-12/SESSION-20261230-21.md) |
| 2026-12-30 | `SESSION-20261230-20` | ADR-0059 / TC-0261：双前端落地 linear 线性资源标记、三态消费检查与跨边界原语 | [archive/2026-12/SESSION-20261230-20.md](archive/2026-12/SESSION-20261230-20.md) |
| 2026-12-30 | `SESSION-20261230-19` | ADR-0058 / TC-0260：双前端落地局部变量确定性初始化检查与 errdefer 错误早退清理 | [archive/2026-12/SESSION-20261230-19.md](archive/2026-12/SESSION-20261230-19.md) |
| 2026-12-30 | `SESSION-20261230-18` | NP-11 / ADR-0029 S4h：剩余 17 套件 `--ssa-codegen` 差分与 2 处根因修复 | [archive/2026-12/SESSION-20261230-18.md](archive/2026-12/SESSION-20261230-18.md) |
| 2026-12-30 | `SESSION-20261230-17` | NP-11 / ADR-0029 S4g：其余 7 套件 `--ssa-codegen` 差分全对齐 | [archive/2026-12/SESSION-20261230-17.md](archive/2026-12/SESSION-20261230-17.md) |
| 2026-12-30 | `SESSION-20261230-16` | NP-11 / ADR-0029 S4f：高阶 5 套件 `--ssa-codegen` 差分 94/94 全对齐 | [archive/2026-12/SESSION-20261230-16.md](archive/2026-12/SESSION-20261230-16.md) |
| 2026-12-30 | `SESSION-20261230-15` | NP-11 / ADR-0029 S4e：基础 6 套件 `--ssa-codegen` 差分 39/39 全对齐 | [archive/2026-12/SESSION-20261230-15.md](archive/2026-12/SESSION-20261230-15.md) |
| 2026-12-30 | `SESSION-20261230-14` | NP-11 / ADR-0029 S4d：`SsaFunc.incomplete` 守卫与 `--ssa-codegen` 差分修复 | [archive/2026-12/SESSION-20261230-14.md](archive/2026-12/SESSION-20261230-14.md) |
| 2026-12-30 | `SESSION-20261230-13` | 修复 BUG-118（L2 Windows `pf_cmd_first_exe_missing` 引号路径空格截断） | [archive/2026-12/SESSION-20261230-13.md](archive/2026-12/SESSION-20261230-13.md) |
| 2026-12-30 | `SESSION-20261230-12` | 修复 BUG-117（TC-0252） | [archive/2026-12/SESSION-20261230-12.md](archive/2026-12/SESSION-20261230-12.md) |
| 2026-12-30 | `SESSION-20261230-11` | 修复 BUG-115 / BUG-116（TC-0251） | [archive/2026-12/SESSION-20261230-11.md](archive/2026-12/SESSION-20261230-11.md) |
| 2026-12-30 | `SESSION-20261230-10` | NP-11 / ADR-0029 S4c：补齐 IRV_GLOBAL 全局变量 SSA 双发射与重载序号传递 | [archive/2026-12/SESSION-20261230-10.md](archive/2026-12/SESSION-20261230-10.md) |
| 2026-12-30 | `SESSION-20261230-09` | NP-11 / ADR-0029 S4b：--ssa-codegen 端到端编译运行打通（EXIT=42）与两处 lowering 缺口定位 | [archive/2026-12/SESSION-20261230-09.md](archive/2026-12/SESSION-20261230-09.md) |
| 2026-12-30 | `SESSION-20261230-08` | NP-11 / ADR-0029 S4a：ssa_lower_to_ir_with_meta() 元数据补全与 --ssa-lower 观察器 | [archive/2026-12/SESSION-20261230-08.md](archive/2026-12/SESSION-20261230-08.md) |
| 2026-12-30 | `SESSION-20261230-07` | NP-11 / ADR-0029 S3c：--ssa-stats 优化/寄存器分配实测对比与序言/尾声保存恢复助手 | [archive/2026-12/SESSION-20261230-07.md](archive/2026-12/SESSION-20261230-07.md) |
| 2026-12-30 | `SESSION-20261230-06` | NP-11 / ADR-0029 S3b：x86-64 ABI 感知的 SSA 物理寄存器映射层与溢出槽布局 | [archive/2026-12/SESSION-20261230-06.md](archive/2026-12/SESSION-20261230-06.md) |
| 2026-12-30 | `SESSION-20261230-05` | NP-11 / ADR-0029 S3a：平台无关 SSA 活跃区间计算与线性扫描寄存器分配底座 | [archive/2026-12/SESSION-20261230-05.md](archive/2026-12/SESSION-20261230-05.md) |
| 2026-12-30 | `SESSION-20261230-04` | NP-11 / ADR-0029 S2b：SSA 单块叶子小函数内联 + 整数 IR_CAST 常量折叠 | [archive/2026-12/SESSION-20261230-04.md](archive/2026-12/SESSION-20261230-04.md) |
| 2026-12-30 | `SESSION-20261230-03` | NP-11 / ADR-0029 S2：SSA 常量传播/折叠、分支折叠、不可达块清理、死块参数消除与级联 DCE | [archive/2026-12/SESSION-20261230-03.md](archive/2026-12/SESSION-20261230-03.md) |
| 2026-12-30 | `SESSION-20261230-02` | NP-11 / ADR-0029 S1：落地 Block-Argument SSA 结构校验器与基础 Lowering，修复分支局部量泄漏缺陷 | [archive/2026-12/SESSION-20261230-02.md](archive/2026-12/SESSION-20261230-02.md) |
| 2026-12-30 | `SESSION-20261230-01` | 规划与评估存档：Matum 内存管理/访问/分配模型选型、ADR-0058（M1）起草与代码实践可行性评估 | [archive/2026-12/SESSION-20261230-01.md](archive/2026-12/SESSION-20261230-01.md) |
| 2026-12-29 | `SESSION-20261229-30` | 会话交接：接手并完成 silverfox 上的 TC-0240（NP-09 / ADR-0057 S3 收敛旁路 struct_name） | [archive/2026-12/SESSION-20261229-30.md](archive/2026-12/SESSION-20261229-30.md) |
| 2026-12-29 | `SESSION-20261229-29` | 会话交接：TC-0239 完成 T-24 std.sys 子进程捕获真超时控制（silverfox macOS 11 全绿） | [archive/2026-12/SESSION-20261229-29.md](archive/2026-12/SESSION-20261229-29.md) |
| 2026-12-29 | `SESSION-20261229-28` | 会话交接：清理 silverfox 收件箱并完成 TC-0238（L2 Darwin 运行时恢复 .bss 节） | [archive/2026-12/SESSION-20261229-28.md](archive/2026-12/SESSION-20261229-28.md) |
| 2026-12-29 | `SESSION-20261229-27` | 会话交接：TC-0237 消费 TATUM-TC456 回执并恢复 Darwin 真 zerofill .bss（silverfox macOS 11） | [archive/2026-12/SESSION-20261229-27.md](archive/2026-12/SESSION-20261229-27.md) |
| 2026-12-29 | `SESSION-20261229-26` | 会话交接：TC-0236（NP-09 / ADR-0057 S1+S2）TypeTable/TypeId 内核与替换 VarType 位掩码全绿 | [archive/2026-12/SESSION-20261229-26.md](archive/2026-12/SESSION-20261229-26.md) |
| 2026-12-29 | `SESSION-20261229-25` | 会话交接：TC-0235（SL-08 / NP-08）实现与收口（silverfox macOS 11） | [archive/2026-12/SESSION-20261229-25.md](archive/2026-12/SESSION-20261229-25.md) |
| 2026-12-29 | `SESSION-20261229-24` | 会话交接：TC-0235（NP-08 / SL-08）ADR-0042 0.4 修订获批并提交，实现待做 | [archive/2026-12/SESSION-20261229-24.md](archive/2026-12/SESSION-20261229-24.md) |
| 2026-12-29 | `SESSION-20261229-23` | 会话交接：TC-0234（第三批 Open 缺陷 BUG-093 / BUG-099 清理，Open 清零） | [archive/2026-12/SESSION-20261229-23.md](archive/2026-12/SESSION-20261229-23.md) |
| 2026-12-29 | `SESSION-20261229-22` | 会话交接：TC-0233（第二批 Open 缺陷 BUG-106 / BUG-102 清理） | [archive/2026-12/SESSION-20261229-22.md](archive/2026-12/SESSION-20261229-22.md) |
| 2026-12-29 | `SESSION-20261229-21` | 会话交接：TC-0232（清理 Open 缺陷 BUG-097 / BUG-087 / BUG-088 第一批） | [archive/2026-12/SESSION-20261229-21.md](archive/2026-12/SESSION-20261229-21.md) |
| 2026-12-29 | `SESSION-20261229-20` | 会话交接：TC-0231（macOS 宿主 std.sys / 旧面 / L2 git 缺失与 cfg 基线全绿） | [archive/2026-12/SESSION-20261229-20.md](archive/2026-12/SESSION-20261229-20.md) |
| 2026-12-29 | `SESSION-20261229-19` | 会话交接：TC-0230（清理 Open 缺陷 BUG-107 / BUG-108） | [archive/2026-12/SESSION-20261229-19.md](archive/2026-12/SESSION-20261229-19.md) |
| 2026-12-29 | `SESSION-20261229-18` | 会话交接：TC-0229（解耦 BUG-113：cfg C11 基线不再耦合 sys_win.mtm） | [archive/2026-12/SESSION-20261229-18.md](archive/2026-12/SESSION-20261229-18.md) |
| 2026-12-29 | `SESSION-20261229-17` | 会话交接：TC-0228（登记 T-24 低优先级待办并修复 BUG-112） | [archive/2026-12/SESSION-20261229-17.md](archive/2026-12/SESSION-20261229-17.md) |
| 2026-12-29 | `SESSION-20261229-16` | 会话交接：TC-0227（ADR-0055 S2 收官：compiler/src Win32 extern 清零） | [archive/2026-12/SESSION-20261229-16.md](archive/2026-12/SESSION-20261229-16.md) |
| 2026-12-29 | `SESSION-20261229-15` | 会话交接：TC-0226（std.sys 目录枚举原语与 Find* extern 清零） | [archive/2026-12/SESSION-20261229-15.md](archive/2026-12/SESSION-20261229-15.md) |
| 2026-12-29 | `SESSION-20261229-14` | TC-0225 迁移 main 与 pkg_fetch 的目录/环境变量/重命名/时钟原语至 std.sys | [archive/2026-12/SESSION-20261229-14.md](archive/2026-12/SESSION-20261229-14.md) |
| 2026-12-29 | `SESSION-20261229-13` | TC-0224 清空 GetFileAttributesA 与 DeleteFileA | [archive/2026-12/SESSION-20261229-13.md](archive/2026-12/SESSION-20261229-13.md) |
| 2026-12-29 | `SESSION-20261229-12` | TC-0223 std.sys process_id/path_kind 与清空 backend_8086.mtm | [archive/2026-12/SESSION-20261229-12.md](archive/2026-12/SESSION-20261229-12.md) |
| 2026-12-29 | `SESSION-20261229-11` | TC-0222 pkg_fetch/pkg_verify 迁至 std.sys | [archive/2026-12/SESSION-20261229-11.md](archive/2026-12/SESSION-20261229-11.md) |
| 2026-12-29 | `SESSION-20261229-10` | TC-0221 backend_8086.mtm 迁至 std.sys | [archive/2026-12/SESSION-20261229-10.md](archive/2026-12/SESSION-20261229-10.md) |
| 2026-12-29 | `SESSION-20261229-09` | TC-0220 pkg_meta.mtm 标准流迁移至 std.sys | [archive/2026-12/SESSION-20261229-09.md](archive/2026-12/SESSION-20261229-09.md) |
| 2026-12-29 | `SESSION-20261229-08` |  | [archive/2026-12/SESSION-20261229-08.md](archive/2026-12/SESSION-20261229-08.md) |
| 2026-12-29 | `SESSION-20261229-07` |  | [archive/2026-12/SESSION-20261229-07.md](archive/2026-12/SESSION-20261229-07.md) |
| 2026-12-29 | `SESSION-20261229-06` |  | [archive/2026-12/SESSION-20261229-06.md](archive/2026-12/SESSION-20261229-06.md) |
| 2026-12-29 | `SESSION-20261229-05` |  | [archive/2026-12/SESSION-20261229-05.md](archive/2026-12/SESSION-20261229-05.md) |
| 2026-12-29 | `SESSION-20261229-04` |  | [archive/2026-12/SESSION-20261229-04.md](archive/2026-12/SESSION-20261229-04.md) |
| 2026-12-29 | `SESSION-20261229-03` |  | [archive/2026-12/SESSION-20261229-03.md](archive/2026-12/SESSION-20261229-03.md) |
| 2026-12-29 | `SESSION-20261229-02` |  | [archive/2026-12/SESSION-20261229-02.md](archive/2026-12/SESSION-20261229-02.md) |
| 2026-12-29 | `SESSION-20261229-01` |  | [archive/2026-12/SESSION-20261229-01.md](archive/2026-12/SESSION-20261229-01.md) |
| 2026-12-28 | `SESSION-20261228-18` |  | [archive/2026-12/SESSION-20261228-18.md](archive/2026-12/SESSION-20261228-18.md) |
| 2026-12-28 | `SESSION-20261228-17` |  | [archive/2026-12/SESSION-20261228-17.md](archive/2026-12/SESSION-20261228-17.md) |
| 2026-12-28 | `SESSION-20261228-16` |  | [archive/2026-12/SESSION-20261228-16.md](archive/2026-12/SESSION-20261228-16.md) |
| 2026-12-28 | `SESSION-20261228-15` |  | [archive/2026-12/SESSION-20261228-15.md](archive/2026-12/SESSION-20261228-15.md) |
| 2026-12-28 | `SESSION-20261228-14` |  | [archive/2026-12/SESSION-20261228-14.md](archive/2026-12/SESSION-20261228-14.md) |
| 2026-12-28 | `SESSION-20261228-13` | 会话 2026-12-28-13：TC-0201 BUG-083 余 15 条 L2 宿主缺口清零 | [archive/2026-12/SESSION-20261228-13.md](archive/2026-12/SESSION-20261228-13.md) |
| 2026-12-28 | `SESSION-20261228-12` | 会话 2026-12-28-12：BUG-083 第一类 L2 宿主缺口清零（TC-0200） | [archive/2026-12/SESSION-20261228-12.md](archive/2026-12/SESSION-20261228-12.md) |
| 2026-12-28 | `SESSION-20261228-11` | 会话 2026-12-28-11：MAC-14 收口复验记录（TC-0199，路线 A） | [archive/2026-12/SESSION-20261228-11.md](archive/2026-12/SESSION-20261228-11.md) |
| 2026-12-28 | `SESSION-20261228-10` | 会话 2026-12-28-10：MAC-13 CI 增加 macOS x86_64 job 与文档同步（TC-0198） | [archive/2026-12/SESSION-20261228-10.md](archive/2026-12/SESSION-20261228-10.md) |
| 2026-12-28 | `SESSION-20261228-09` | 会话 2026-12-28-09：MAC-12 新增宿主冒烟套件（TC-0197） | [archive/2026-12/SESSION-20261228-09.md](archive/2026-12/SESSION-20261228-09.md) |
| 2026-12-28 | `SESSION-20261228-08` | 会话 2026-12-28-08：MAC-11 L2 驱动与夹具按宿主平台化 | [archive/2026-12/SESSION-20261228-08.md](archive/2026-12/SESSION-20261228-08.md) |
| 2026-12-28 | `SESSION-20261228-07` | 会话 2026-12-28-07：TC-0195 Python 最低版本门槛统一 | [archive/2026-12/SESSION-20261228-07.md](archive/2026-12/SESSION-20261228-07.md) |
| 2026-12-28 | `SESSION-20261228-06` | MAC-10 L2 自举前端 Darwin 宿主目标（TC-0194） | [archive/2026-12/SESSION-20261228-06.md](archive/2026-12/SESSION-20261228-06.md) |
| 2026-12-28 | `SESSION-20261228-05` | MAC-04b abi/os_primitives/defer/stack_phase/sys_exec/multimod 夹具平台化（TC-0193） | [archive/2026-12/SESSION-20261228-05.md](archive/2026-12/SESSION-20261228-05.md) |
| 2026-12-28 | `SESSION-20261228-04` | MAC-04 freestanding/extern_let/x64_os 夹具按宿主目标平台化（TC-0192） | [archive/2026-12/SESSION-20261228-04.md](archive/2026-12/SESSION-20261228-04.md) |
| 2026-12-28 | `SESSION-20261228-03` | MAC-05 Bochs 配置方言探测与 git 工具缺失错误映射（TC-0191） | [archive/2026-12/SESSION-20261228-03.md](archive/2026-12/SESSION-20261228-03.md) |
| 2026-12-28 | `SESSION-20261228-02` | MAC-03 测试宿主能力查询层与 meta.json 覆写约定（TC-0190） | [archive/2026-12/SESSION-20261228-02.md](archive/2026-12/SESSION-20261228-02.md) |
| 2026-12-28 | `SESSION-20261228-01` | MAC-09 内联汇编 Tatum 渲染与包接口/路径上限诊断修复（TC-0189） | [archive/2026-12/SESSION-20261228-01.md](archive/2026-12/SESSION-20261228-01.md) |
| 2026-12-27 | `SESSION-20261227-15` | MAC-08 Win32 兼容垫片 Darwin 实现与 POSIX SetEnvironmentVariableA 补齐（TC-0188） | [archive/2026-12/SESSION-20261227-15.md](archive/2026-12/SESSION-20261227-15.md) |
| 2026-12-27 | `SESSION-20261227-14` | MAC-07 Darwin 代码生成目标与运行时（TC-0187） | [archive/2026-12/SESSION-20261227-14.md](archive/2026-12/SESSION-20261227-14.md) |
| 2026-12-27 | `SESSION-20261227-13` | MAC-06 macOS 平台层骨架与 CMake APPLE 分支（TC-0186） | [archive/2026-12/SESSION-20261227-13.md](archive/2026-12/SESSION-20261227-13.md) |
| 2026-12-27 | `SESSION-20261227-12` | MAC-01 批准 ADR-0054 并统一 macOS 目标口径 + MAC-02 固化 macOS 测试基线 | [archive/2026-12/SESSION-20261227-12.md](archive/2026-12/SESSION-20261227-12.md) |
| 2026-12-27 | `SESSION-20261227-11` | TC-0183 统一 CMake 最低版本 3.21 与 CMakePresets v3（并补记 BUG-074） | [archive/2026-12/SESSION-20261227-11.md](archive/2026-12/SESSION-20261227-11.md) |
| 2026-12-27 | `SESSION-20261227-10` | TC-0182 测试框架与全量 46 套件纯 Python 3 迁移 | [archive/2026-12/SESSION-20261227-10.md](archive/2026-12/SESSION-20261227-10.md) |
| 2026-12-27 | `SESSION-20261227-09` | TC-0181 / NP-12 C4 局部逃逸分析（双前端同步） | [archive/2026-12/SESSION-20261227-09.md](archive/2026-12/SESSION-20261227-09.md) |
| 2026-12-27 | `SESSION-20261227-08` | TC-0180 消费 Tatum ADR-0274 回执：放宽 #[section] 内部点号节名限制（双前端同步） | [archive/2026-12/SESSION-20261227-08.md](archive/2026-12/SESSION-20261227-08.md) |
| 2026-12-27 | `SESSION-20261227-07` | TC-0179 落地 ADR-0053 S3：L2 自举前端同步 extern "<abi> | [archive/2026-12/SESSION-20261227-07.md](archive/2026-12/SESSION-20261227-07.md) |
| 2026-12-27 | `SESSION-20261227-06` | TC-0178 落地 ADR-0053 S2：extern "<abi>"（C11 方言与 ABI 拆分） | [archive/2026-12/SESSION-20261227-06.md](archive/2026-12/SESSION-20261227-06.md) |
| 2026-12-27 | `SESSION-20261227-05` | TC-0177 落地 ADR-0053 S1：#[export_name] 与 #[section]（双前端同步） | [archive/2026-12/SESSION-20261227-05.md](archive/2026-12/SESSION-20261227-05.md) |
| 2026-12-27 | `SESSION-20261227-04` | TC-0176 落地 BUG-073 修复：L2 驱动过渡汇编进进程私有工作目录 | [archive/2026-12/SESSION-20261227-04.md](archive/2026-12/SESSION-20261227-04.md) |
| 2026-12-27 | `SESSION-20261227-03` | TC-0175 落地 BUG-072 修复：compiler_pkg 固定点比对改为可执行文件 SHA-256 | [archive/2026-12/SESSION-20261227-03.md](archive/2026-12/SESSION-20261227-03.md) |
| 2026-12-27 | `SESSION-20261227-02` | TC-0174 落地 ADR-0052：汇编中间文件由平台层统一管理（BUG-071 修复） | [archive/2026-12/SESSION-20261227-02.md](archive/2026-12/SESSION-20261227-02.md) |
| 2026-12-27 | `SESSION-20261227-01` | TC-0172 落地 ADR-0051：panic 内建与 #[panic_handler]（双前端锁步） | [archive/2026-12/SESSION-20261227-01.md](archive/2026-12/SESSION-20261227-01.md) |
| 2026-12-26 | `SESSION-20261226-44` | TC-0171 / BUG-069 L2 跨调用暂存的 Win64 栈相位修复 | [archive/2026-12/SESSION-20261226-44.md](archive/2026-12/SESSION-20261226-44.md) |
| 2026-12-26 | `SESSION-20261226-43` | TC-0170 / BUG-068 L2 return+defer stack alignment (ret_save_slot) | [archive/2026-12/SESSION-20261226-43.md](archive/2026-12/SESSION-20261226-43.md) |
| 2026-12-26 | `SESSION-20261226-42` | TC-0169 / BUG-067 L2 driver per-process temporary directory isolation | [archive/2026-12/SESSION-20261226-42.md](archive/2026-12/SESSION-20261226-42.md) |
| 2026-12-26 | `SESSION-20261226-41` | TC-0168 extern let S2 read-only and linker-symbol address-only across C11 and L2 | [archive/2026-12/SESSION-20261226-41.md](archive/2026-12/SESSION-20261226-41.md) |
| 2026-12-26 | `SESSION-20261226-40` | TC-0164 i128/u128 S3 full slices across C11 and L2 | [archive/2026-12/SESSION-20261226-40.md](archive/2026-12/SESSION-20261226-40.md) |
| 2026-12-26 | `SESSION-20261226-39` | TC-0164 i128/u128 S2 minimal slice across both frontends | [archive/2026-12/SESSION-20261226-39.md](archive/2026-12/SESSION-20261226-39.md) |
| 2026-12-26 | `SESSION-20261226-38` | TC-0167 Add Matum getting-started, tri-repo overview, and 8-step dev-test playbook | [archive/2026-12/SESSION-20261226-38.md](archive/2026-12/SESSION-20261226-38.md) |
| 2026-12-26 | `SESSION-20261226-37` | TC-0166 Tri-repo governance Wave E alignment in matum | [archive/2026-12/SESSION-20261226-37.md](archive/2026-12/SESSION-20261226-37.md) |
| 2026-12-26 | `SESSION-20261226-36` | 三仓统一工程治理基线定案、跨仓 inbox 投递与 matum Wave A 落地 | [archive/2026-12/SESSION-20261226-36.md](archive/2026-12/SESSION-20261226-36.md) |
| 2026-12-26 | `SESSION-20261226-35` | ：跨开发者环境可复现体系落地与文档固化 | [archive/2026-12/SESSION-20261226-35.md](archive/2026-12/SESSION-20261226-35.md) |
| 2026-12-26 | `SESSION-20261226-34` | ：L2 C11-only 驱动层用例规范标记与 `verify.ps1 -Bootstrap` 首次全绿 | [archive/2026-12/SESSION-20261226-34.md](archive/2026-12/SESSION-20261226-34.md) |
| 2026-12-26 | `SESSION-20261226-33` | ：P1 跨平台并发测试编排器（tools/test.py） | [archive/2026-12/SESSION-20261226-33.md](archive/2026-12/SESSION-20261226-33.md) |
| 2026-12-26 | `SESSION-20261226-32` | ：P0 测试环境、PS 5.1 兼容、提速与流程优化 | [archive/2026-12/SESSION-20261226-32.md](archive/2026-12/SESSION-20261226-32.md) |
| 2026-12-26 | `SESSION-20261226-31` | ：收口工作区 NP-01 + TC-0165（BUG-066）全量验证 | [archive/2026-12/SESSION-20261226-31.md](archive/2026-12/SESSION-20261226-31.md) |
| 2026-12-26 | `SESSION-20261226-30` | ：NP-01 消费 BUG-064 回执与文档状态同步 | [archive/2026-12/SESSION-20261226-30.md](archive/2026-12/SESSION-20261226-30.md) |
| 2026-12-25 | `SESSION-20261225-29` | ：修复 BUG-065（L2 结构体字段与共享字段/名字池动态扩容，TC-0163） | [archive/2026-12/SESSION-20261225-29.md](archive/2026-12/SESSION-20261225-29.md) |
| 2026-12-25 | `SESSION-20261225-28` | ：TC-0162 `extern let` S1+S4 双前端实现与收口 | [archive/2026-12/SESSION-20261225-28.md](archive/2026-12/SESSION-20261225-28.md) |
| 2026-12-25 | `SESSION-20261225-27` | TC-0161（T0③ 布局属性与默认布局统一 + ADR-0047 批准） | [archive/2026-12/SESSION-20261225-27.md](archive/2026-12/SESSION-20261225-27.md) |
| 2026-12-25 | `SESSION-20261225-26` | 交接记录 | [archive/2026-12/SESSION-20261225-26.md](archive/2026-12/SESSION-20261225-26.md) |
| 2026-12-25 | `SESSION-20261225-25` |  | [archive/2026-12/SESSION-20261225-25.md](archive/2026-12/SESSION-20261225-25.md) |
| 2026-12-25 | `SESSION-20261225-24` |  | [archive/2026-12/SESSION-20261225-24.md](archive/2026-12/SESSION-20261225-24.md) |
| 2026-12-25 | `SESSION-20261225-23` |  | [archive/2026-12/SESSION-20261225-23.md](archive/2026-12/SESSION-20261225-23.md) |
| 2026-12-25 | `SESSION-20261225-22` |  | [archive/2026-12/SESSION-20261225-22.md](archive/2026-12/SESSION-20261225-22.md) |
| 2026-12-25 | `SESSION-20261225-21` |  | [archive/2026-12/SESSION-20261225-21.md](archive/2026-12/SESSION-20261225-21.md) |
| 2026-12-25 | `SESSION-20261225-20` |  | [archive/2026-12/SESSION-20261225-20.md](archive/2026-12/SESSION-20261225-20.md) |
| 2026-12-25 | `SESSION-20261225-19` |  | [archive/2026-12/SESSION-20261225-19.md](archive/2026-12/SESSION-20261225-19.md) |
| 2026-12-25 | `SESSION-20261225-18` |  | [archive/2026-12/SESSION-20261225-18.md](archive/2026-12/SESSION-20261225-18.md) |
| 2026-12-25 | `SESSION-20261225-17` |  | [archive/2026-12/SESSION-20261225-17.md](archive/2026-12/SESSION-20261225-17.md) |
| 2026-12-25 | `SESSION-20261225-16` |  | [archive/2026-12/SESSION-20261225-16.md](archive/2026-12/SESSION-20261225-16.md) |
| 2026-12-25 | `SESSION-20261225-15` |  | [archive/2026-12/SESSION-20261225-15.md](archive/2026-12/SESSION-20261225-15.md) |
| 2026-12-25 | `SESSION-20261225-14` |  | [archive/2026-12/SESSION-20261225-14.md](archive/2026-12/SESSION-20261225-14.md) |
| 2026-12-25 | `SESSION-20261225-13` |  | [archive/2026-12/SESSION-20261225-13.md](archive/2026-12/SESSION-20261225-13.md) |
| 2026-12-25 | `SESSION-20261225-12` |  | [archive/2026-12/SESSION-20261225-12.md](archive/2026-12/SESSION-20261225-12.md) |
| 2026-12-25 | `SESSION-20261225-11` |  | [archive/2026-12/SESSION-20261225-11.md](archive/2026-12/SESSION-20261225-11.md) |
| 2026-12-25 | `SESSION-20261225-10` |  | [archive/2026-12/SESSION-20261225-10.md](archive/2026-12/SESSION-20261225-10.md) |
| 2026-12-25 | `SESSION-20261225-09` |  | [archive/2026-12/SESSION-20261225-09.md](archive/2026-12/SESSION-20261225-09.md) |
| 2026-12-25 | `SESSION-20261225-08` |  | [archive/2026-12/SESSION-20261225-08.md](archive/2026-12/SESSION-20261225-08.md) |
| 2026-12-25 | `SESSION-20261225-07` |  | [archive/2026-12/SESSION-20261225-07.md](archive/2026-12/SESSION-20261225-07.md) |
| 2026-12-25 | `SESSION-20261225-06` |  | [archive/2026-12/SESSION-20261225-06.md](archive/2026-12/SESSION-20261225-06.md) |
| 2026-12-25 | `SESSION-20261225-05` |  | [archive/2026-12/SESSION-20261225-05.md](archive/2026-12/SESSION-20261225-05.md) |
| 2026-12-25 | `SESSION-20261225-04` |  | [archive/2026-12/SESSION-20261225-04.md](archive/2026-12/SESSION-20261225-04.md) |
| 2026-12-25 | `SESSION-20261225-03` |  | [archive/2026-12/SESSION-20261225-03.md](archive/2026-12/SESSION-20261225-03.md) |
| 2026-12-25 | `SESSION-20261225-02` |  | [archive/2026-12/SESSION-20261225-02.md](archive/2026-12/SESSION-20261225-02.md) |
| 2026-12-25 | `SESSION-20261225-01` |  | [archive/2026-12/SESSION-20261225-01.md](archive/2026-12/SESSION-20261225-01.md) |
| 2026-12-24 | `SESSION-20261224-02` | 继续 M4/T-16 ①：在版本求解（TC-0136/0137）落地后，为剩余两项中的「传递依赖递归」起草 ADR（Proposed），交用户批准；不动代码、不提交。 | [archive/2026-12/SESSION-20261224-02.md](archive/2026-12/SESSION-20261224-02.md) |
| 2026-12-24 | `SESSION-20261224-01` | SESSION 2026-12-24-01 — ADR-0042 版本求解语义：起草、批准与登记 | [archive/2026-12/SESSION-20261224-01.md](archive/2026-12/SESSION-20261224-01.md) |
| 2026-12-23 | `SESSION-20261223-03` | SESSION 2026-12-23-03 — TC-0131 Result S4 初始切片与缺口收口 | [archive/2026-12/SESSION-20261223-03.md](archive/2026-12/SESSION-20261223-03.md) |
| 2026-12-23 | `SESSION-20261223-02` | SESSION 2026-12-23-02 — TC-0127 Result 推广 S2：match 模式匹配双前端落地 | [archive/2026-12/SESSION-20261223-02.md](archive/2026-12/SESSION-20261223-02.md) |
| 2026-12-23 | `SESSION-20261223-01` | SESSION 2026-12-23-01 — TC-0126 Result 推广 S1：带负载枚举双前端落地 | [archive/2026-12/SESSION-20261223-01.md](archive/2026-12/SESSION-20261223-01.md) |
| 2026-12-22 | `SESSION-20261222-05` | SESSION 2026-12-22-05 — TC-0125 第三刀收尾 + BUG-038 libpath 崩溃修复 | [archive/2026-12/SESSION-20261222-05.md](archive/2026-12/SESSION-20261222-05.md) |
| 2026-12-22 | `SESSION-20261222-04` | SESSION 2026-12-22-04 — TC-0124 跨单元导出泛型实例化（BUG-032 第一例） | [archive/2026-12/SESSION-20261222-04.md](archive/2026-12/SESSION-20261222-04.md) |
| 2026-12-22 | `SESSION-20261222-03` | Session Handoff: SESSION-20261222-03（L2 跨单元结构体按值返回 sret 契约解析，BUG-032 前半） | [archive/2026-12/SESSION-20261222-03.md](archive/2026-12/SESSION-20261222-03.md) |
| 2026-12-22 | `SESSION-20261222-02` | Session Handoff: SESSION-20261222-02（allocator trait v1 第二刀：完整签名族校验、重复 trait 诊断、Arena 参考实现） | [archive/2026-12/SESSION-20261222-02.md](archive/2026-12/SESSION-20261222-02.md) |
| 2026-12-22 | `SESSION-20261222-01` | Session Handoff: SESSION-20261222-01（L2 剩余 18 条差异收口：BUG-028/029/030） | [archive/2026-12/SESSION-20261222-01.md](archive/2026-12/SESSION-20261222-01.md) |
| 2026-12-21 | `SESSION-20261221-07` | Session Handoff: SESSION-20261221-07（BUG-027 L2 fn_node 堆越界修复） | [archive/2026-12/SESSION-20261221-07.md](archive/2026-12/SESSION-20261221-07.md) |
| 2026-12-21 | `SESSION-20261221-06` | Session Handoff: SESSION-20261221-06（BUG-021 git 套件夹具幂等修复） | [archive/2026-12/SESSION-20261221-06.md](archive/2026-12/SESSION-20261221-06.md) |
| 2026-12-21 | `SESSION-20261221-05` | Session Handoff: SESSION-20261221-05（BUG-026 L2 `int + pointer/array` 缩放修复） | [archive/2026-12/SESSION-20261221-05.md](archive/2026-12/SESSION-20261221-05.md) |
| 2026-12-21 | `SESSION-20261221-04` | Session Handoff: SESSION-20261221-04（BUG-025 L2 指针算术缩放的修复） | [archive/2026-12/SESSION-20261221-04.md](archive/2026-12/SESSION-20261221-04.md) |
| 2026-12-21 | `SESSION-20261221-03` | Session Handoff: SESSION-20261221-03（函数指针前置能力清零 + ADR-0034 草案） | [archive/2026-12/SESSION-20261221-03.md](archive/2026-12/SESSION-20261221-03.md) |
| 2026-12-21 | `SESSION-20261221-02` | Session Handoff: SESSION-20261221-02（TC-0110 收口：受控文档同步 + 升版 + 任务卡流转 + 门禁验证） | [archive/2026-12/SESSION-20261221-02.md](archive/2026-12/SESSION-20261221-02.md) |
| 2026-12-21 | `SESSION-20261221-01` | Session Handoff: SESSION-20261221-01（TC-0107 收口：受控文档同步 + 升版 + 任务卡流转 + 门禁验证） | [archive/2026-12/SESSION-20261221-01.md](archive/2026-12/SESSION-20261221-01.md) |
| 2026-12-18 | `SESSION-20261218-02` | Session Handoff: SESSION-20261218-02（跨仓交接单收口 ×3） | [archive/2026-12/SESSION-20261218-02.md](archive/2026-12/SESSION-20261218-02.md) |
| 2026-12-18 | `SESSION-20261218-01` | Session Handoff: SESSION-20261218-01 (TC-0097 — T-19c 受限函数指针) | [archive/2026-12/SESSION-20261218-01.md](archive/2026-12/SESSION-20261218-01.md) |
| 2026-12-17 | `SESSION-20261217-06` | Session Handoff: SESSION-20261217-06 (TC-0095 — T-20b ② 物理页帧分配器（PMM）) | [archive/2026-12/SESSION-20261217-06.md](archive/2026-12/SESSION-20261217-06.md) |
| 2026-12-17 | `SESSION-20261217-05` | Session Handoff: SESSION-20261217-05 (TC-0094 — T-20a ① 统一异常跳板与诊断转储) | [archive/2026-12/SESSION-20261217-05.md](archive/2026-12/SESSION-20261217-05.md) |
| 2026-12-17 | `SESSION-20261217-04` | Session Handoff: SESSION-20261217-04 (TC-0093 — T-19 ② 原子操作与内存屏障内建) | [archive/2026-12/SESSION-20261217-04.md](archive/2026-12/SESSION-20261217-04.md) |
| 2026-12-17 | `SESSION-20261217-03` | Session Handoff: SESSION-20261217-03 (TC-0092 — T-19 ① volatile 读写内建) | [archive/2026-12/SESSION-20261217-03.md](archive/2026-12/SESSION-20261217-03.md) |
| 2026-12-17 | `SESSION-20261217-02` | Session Handoff: SESSION-20261217-02 (TC-0091 — 原生 iretq 收口) | [archive/2026-12/SESSION-20261217-02.md](archive/2026-12/SESSION-20261217-02.md) |
| 2026-12-17 | `SESSION-20261217-01` | T-18 收口：双前端内核 String ABI 对齐 | [archive/2026-12/SESSION-20261217-01.md](archive/2026-12/SESSION-20261217-01.md) |
| 2026-12-16 | `SESSION-20261216-04` | 会话交接：SESSION-20261216-04 | [archive/2026-12/SESSION-20261216-04.md](archive/2026-12/SESSION-20261216-04.md) |
| 2026-12-16 | `SESSION-20261216-03` | 会话交接：SESSION-20261216-03 | [archive/2026-12/SESSION-20261216-03.md](archive/2026-12/SESSION-20261216-03.md) |
| 2026-12-16 | `SESSION-20261216-02` | 会话交接：SESSION-20261216-02 | [archive/2026-12/SESSION-20261216-02.md](archive/2026-12/SESSION-20261216-02.md) |
| 2026-12-16 | `SESSION-20261216-01` | TC-0086：L2 补齐 8086-rom 目标，实现 317/317 全量自举 | [archive/2026-12/SESSION-20261216-01.md](archive/2026-12/SESSION-20261216-01.md) |
| 2026-12-15 | `SESSION-20261215-09` | x64 平台 L2 全面自举达成（29 套件 299/299 全绿） | [archive/2026-12/SESSION-20261215-09.md](archive/2026-12/SESSION-20261215-09.md) |
| 2026-12-15 | `SESSION-20261215-08` | TC-0079 export 符号确定性修饰（LK004 消除，套件计数未涨） | [archive/2026-12/SESSION-20261215-08.md](archive/2026-12/SESSION-20261215-08.md) |
| 2026-12-15 | `SESSION-20261215-07` | L2 编译器编译期模块诊断落地（modules 4→8）+ 库符号误报回归修复 | [archive/2026-12/SESSION-20261215-07.md](archive/2026-12/SESSION-20261215-07.md) |
| 2026-12-15 | `SESSION-20261215-06` | 完整自举可行性分析 + L2 modules 对齐第一步 | [archive/2026-12/SESSION-20261215-06.md](archive/2026-12/SESSION-20261215-06.md) |
| 2026-12-15 | `SESSION-20261215-05` | 阶段 3 完成：堆与内存原语全量脱离 CRT（ADR-0021） | [archive/2026-12/SESSION-20261215-05.md](archive/2026-12/SESSION-20261215-05.md) |
| 2026-12-15 | `SESSION-20261215-04` | 阶段 2 完成：Tatum + tatum-link 自举闭环（ADR-0021） | [archive/2026-12/SESSION-20261215-04.md](archive/2026-12/SESSION-20261215-04.md) |
| 2026-12-15 | `SESSION-20261215-03` | 阶段 1 完成：剥离自举链 MSVC CRT 依赖（ADR-0021） | [archive/2026-12/SESSION-20261215-03.md](archive/2026-12/SESSION-20261215-03.md) |
| 2026-12-15 | `SESSION-20261215-02` | TC-0037 I-12 平台抽象收口 | [archive/2026-12/SESSION-20261215-02.md](archive/2026-12/SESSION-20261215-02.md) |
| 2026-12-15 | `SESSION-20261215-01` | `git` 测试夹具修复、超时保护、缓存自检与 TC-0036 文档同步 | [archive/2026-12/SESSION-20261215-01.md](archive/2026-12/SESSION-20261215-01.md) |
| 2026-12-12 | `SESSION-20261212-01` | BUG-017 消除 rom8086 的宿主控制台弹窗 | [archive/2026-12/SESSION-20261212-01.md](archive/2026-12/SESSION-20261212-01.md) |
| 2026-12-11 | `SESSION-20261211-12` | TC-0034 `path:` 获取编排与 `--fetch` | [archive/2026-12/SESSION-20261211-12.md](archive/2026-12/SESSION-20261211-12.md) |
| 2026-12-11 | `SESSION-20261211-11` | ADR-0020 依赖获取面冻结（L3，Accepted） | [archive/2026-12/SESSION-20261211-11.md](archive/2026-12/SESSION-20261211-11.md) |
| 2026-12-11 | `SESSION-20261211-10` | TC-0033 清单/锁一致性校验与 --verify-lock | [archive/2026-12/SESSION-20261211-10.md](archive/2026-12/SESSION-20261211-10.md) |
| 2026-12-11 | `SESSION-20261211-09` | TC-0032 源树摘要与 --checksum | [archive/2026-12/SESSION-20261211-09.md](archive/2026-12/SESSION-20261211-09.md) |
| 2026-12-11 | `SESSION-20261211-08` | TC-0031 依赖 spec 语法校验与 --check-specs | [archive/2026-12/SESSION-20261211-08.md](archive/2026-12/SESSION-20261211-08.md) |
| 2026-12-11 | `SESSION-20261211-07` | TC-0030 matum.lock 解析与 --lock | [archive/2026-12/SESSION-20261211-07.md](archive/2026-12/SESSION-20261211-07.md) |
| 2026-12-11 | `SESSION-20261211-06` | TC-0029 matum.toml 受限清单解析与 --manifest | [archive/2026-12/SESSION-20261211-06.md](archive/2026-12/SESSION-20261211-06.md) |
| 2026-12-11 | `SESSION-20261211-05` | T-16 ① 前置：ADR-0018 清单格式与解析边界 | [archive/2026-12/SESSION-20261211-05.md](archive/2026-12/SESSION-20261211-05.md) |
| 2026-12-11 | `SESSION-20261211-04` | TC-0027 提交 + TC-0028 兼容退出（T-16 ③ 收口） | [archive/2026-12/SESSION-20261211-04.md](archive/2026-12/SESSION-20261211-04.md) |
| 2026-12-11 | `SESSION-20261211-03` | TC-0026 提交 + TC-0027 存量 :: 迁移 | [archive/2026-12/SESSION-20261211-03.md](archive/2026-12/SESSION-20261211-03.md) |
| 2026-12-11 | `SESSION-20261211-02` | TC-0025 提交收口 + TC-0026 自举前端 :: 支持 | [archive/2026-12/SESSION-20261211-02.md](archive/2026-12/SESSION-20261211-02.md) |
| 2026-12-11 | `SESSION-20261211-01` |  | [archive/2026-12/SESSION-20261211-01.md](archive/2026-12/SESSION-20261211-01.md) |
| 2026-12-10 | `SESSION-20261210-02` |  | [archive/2026-12/SESSION-20261210-02.md](archive/2026-12/SESSION-20261210-02.md) |
| 2026-12-10 | `SESSION-20261210-01` |  | [archive/2026-12/SESSION-20261210-01.md](archive/2026-12/SESSION-20261210-01.md) |

### 2026-11（20 份）

| Date | Session | Topic | Location |
| --- | --- | --- | --- |
| 2026-11-18 | `SESSION-20261118-04` |  | [SESSION-20261118-04.md](SESSION-20261118-04.md) |
| 2026-11-18 | `SESSION-20261118-03` |  | [SESSION-20261118-03.md](SESSION-20261118-03.md) |
| 2026-11-18 | `SESSION-20261118-02` |  | [SESSION-20261118-02.md](SESSION-20261118-02.md) |
| 2026-11-18 | `SESSION-20261118-01` |  | [SESSION-20261118-01.md](SESSION-20261118-01.md) |
| 2026-11-17 | `SESSION-20261117-05` |  | [SESSION-20261117-05.md](SESSION-20261117-05.md) |
| 2026-11-17 | `SESSION-20261117-04` |  | [SESSION-20261117-04.md](SESSION-20261117-04.md) |
| 2026-11-17 | `SESSION-20261117-03` | 接路线图上的下一个未完成项 T-14：内联汇编 `asm { ... }` 从「目标汇编器原文透传」改成 tatum 汇编语法子集，由 backend 按 MASM / GAS 两张规则表渲染。前置… | [SESSION-20261117-03.md](SESSION-20261117-03.md) |
| 2026-11-17 | `SESSION-20261117-02` | 接 TC-0014 的 `Confirmed` 卡：给 `ASTNode` 加行号，让语义层诊断也能输出 `文件:行: error: 原因`，关闭 GAP-04。 | [SESSION-20261117-02.md](SESSION-20261117-02.md) |
| 2026-11-17 | `SESSION-20261117-01` | 接上一轮（SESSION-20261116-03 改完 TC-0012 但没提交）的「继续」：先把已完成的槽位复用改动复核入库，再按用户选择做 T-07 诊断格式统一。 | [SESSION-20261117-01.md](SESSION-20261117-01.md) |
| 2026-11-16 | `SESSION-20261116-03` | 用户先批准提交 G1 收尾，再选择「评估帧膨胀/槽位复用」；评估给出 10–20 倍收益后，用户选定「开 L1 卡并实施 + 以行为不变为准」。中途用户补一条方向性约束：内联汇编语法以后改用 tat… | [SESSION-20261116-03.md](SESSION-20261116-03.md) |
| 2026-11-16 | `SESSION-20261116-02` | 用户指令「5000规模」——即上一轮（SESSION-20261116-01）遗留的第 1 项：把 5000 符号 / 5000 字面量落成 `tests/limits` 常驻用例，关闭 `plan… | [SESSION-20261116-02.md](SESSION-20261116-02.md) |
| 2026-11-16 | `SESSION-20261116-01` | 用户指令「继续开发」。按 `plan/roadmap.md` 的任务组，M3 里可动的是 T-08（规模上限与内存审计），其 G2 判据写着「`limits` 套件覆盖到 5000 符号 / 500… | [SESSION-20261116-01.md](SESSION-20261116-01.md) |
| 2026-11-15 | `SESSION-20261115-08` | 用户指出「之前 MSYS2 是可用的」。上一轮（TC-0007）只把 MSYS2 当 `as` 提供者，且把「GAS/Linux 取证」写成「本机不可能」。本轮要核实：MSYS2 还能给出什么**此… | [SESSION-20261115-08.md](SESSION-20261115-08.md) |
| 2026-11-15 | `SESSION-20261115-07` | 提交落地后按 §7 的下一步跑一次完整 `.\verify.ps1`，给这批提交一个完整的绿。目标只有一个：确认验证入口在真实提交后仍可信。 | [SESSION-20261115-07.md](SESSION-20261115-07.md) |
| 2026-11-15 | `SESSION-20261115-06` | 补上一轮唯一的软判据：TC-0004 的 A4（运行超时）当时只做到**代码级确认**，没有一条用例会在超时机制失效时失败。目标是把「有超时代码」变成「有护栏」。 | [SESSION-20261115-06.md](SESSION-20261115-06.md) |
| 2026-11-15 | `SESSION-20261115-05` | 用户选「修 BUG-009」。这是上一轮暴露的缺陷：编译与测试链路全无超时，一旦外部工具挂住，整套测试会僵死而不是失败。 | [SESSION-20261115-05.md](SESSION-20261115-05.md) |
| 2026-11-15 | `SESSION-20261115-04` | 上一轮把治理框架与构建修复做到「一条命令即可提交」的状态后被宿主拦下（`git commit` 被判为 LOLBin）。用户在本轮开头告知「中断命令已完成」，即已在外部终端执行完两组提交。 | [SESSION-20261115-04.md](SESSION-20261115-04.md) |
| 2026-11-15 | `SESSION-20261115-03` | 补上固定点（`I-05`）的现场证据，关闭 `GAP-05`。上一轮结束时 `plan/status.md` §5 写着「自举固定点本环境未能复跑」，这是整个治理框架里唯一一条「文档声称通过、但从未… | [SESSION-20261115-03.md](SESSION-20261115-03.md) |
| 2026-11-15 | `SESSION-20261115-02` | 修掉两个会让门禁失效的构建入口缺陷（BUG-001 `-Clean` 通配删除、BUG-002 SDK 未导出），让 `.\build.ps1` 与 `.\verify.ps1` 真正可用。用户在本… | [SESSION-20261115-02.md](SESSION-20261115-02.md) |
| 2026-11-15 | `SESSION-20261115-01` | 按 lucia 的项目架构与文档体系"全面改造" matum 的代码开发治理层：建受控文档、建运行时记录、建门禁与统一验证入口，且**不改任何编译器语义**。 | [SESSION-20261115-01.md](SESSION-20261115-01.md) |
