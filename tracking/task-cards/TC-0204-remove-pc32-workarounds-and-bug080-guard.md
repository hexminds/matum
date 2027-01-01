---
card_id: TC-0204
title: 移除 tatum PC32 addend 修复后的 r11 规避并补 BUG-080 回归守卫（RISK-30 关闭）
level: L2
status: Done
owner: funnyddq
created: 2026-12-28
completed: 2026-12-28
related_fr: [FR-13, FR-15, FR-20]
related_adr: [ADR-0054, ADR-0013, ADR-0053]
related_task: [TC-0189, TC-0201]
---

# TC-0204 移除 r11 规避并补 BUG-080 回归守卫

## 目标

tatum 已提交 `e96740f0`（`TC-472` / `BUG-075`）修复 Mach-O PC32 重定位不回写节字节 addend 的缺陷（回执 `.ai/inbox/TATUM-TC472-receipt-macho-pc32-addend-tail.md`；本机实测 tatum 二进制运行 `macho64_pc32_tail4_add` 夹具退出码 `114`，与回执一致）。按回执 §3 请求与红线 11：

1. 移除 `src/backend/inline_asm.c` 中 `mem_sym + imm` 的 `push r11; lea r11, [rel sym]; op [r11], imm; pop r11` 临时规避（TC-0189），恢复直接渲染 `op [rel sym], imm`；
2. 同步移除 `compiler/src/codegen_x64.mtm` 中 Darwin 内联汇编 `[sym], imm` 的同类 r11 规避（TC-0201）；
3. 复核 `BUG-080` 的 5 处后端生成指令（`[rel __matum_cmdline_init], 1`、`[rel __matum_last_error], 0`）不再写偏，并补 C11/L2 共用回归用例；
4. 补内联汇编渲染形态断言（直接 `[rel sym], imm`，无 r11 包裹），使移除规避与 tatum 修复形成可判定守卫；
5. `BUG-080` 置 `Fixed`、`RISK-30` 标关闭；不新增 `skip`、不删除/放宽任何既有用例。

基线（HEAD `25cba0d`）：C11 内联汇编 `-S` 输出 `push r11 / lea r11, [rel value] / add dword [r11], 1 / pop r11`；`tests/asm` 12/12（带规避）。

## 依据（原文引用）

- 回执 `.ai/inbox/TATUM-TC472-receipt-macho-pc32-addend-tail.md` §3：复验 `tests/asm/inline_asm`（期望 `1234 / 1235`）与 `asm` 12/12；通过后移除 `src/backend/inline_asm.c` 的 `push r11/lea r11/[r11]/pop r11` 临时规避，并复核 `BUG-080` 中 5 处 RIP+imm 形态不再写偏，随后关闭 `RISK-30`。
- `tatum` `e96740f0`：`macho_write()` 写出节数据前把 PC32 `SIGNED`/`BRANCH` 字段回写为 `rel->addend + 4 = field - tail`（`tail == 0` 对象字节不变）。
- `.ai/bug-log.md` `BUG-080`：5 处后端生成指令（`__matum_last_error` 清零写偏到 `+4` 即 `__matum_env_n` 低 32 位；`__matum_cmdline_init` 写偏到 `__matum_cmdline[0]`）。
- `docs/plan/risks.md` `RISK-30`：tatum 修复并回执后移除规避、复核 BUG-080 并关闭风险。
- `AGENTS.md` §5：每次代码改动必须配套测试改动；断言必须校验具体值；Windows/Linux 分支字面不变。

## 变更级别与理由

**L2**：跨 `src/backend/inline_asm.c` 与 `compiler/src/codegen_x64.mtm` 两个前端的内联汇编渲染路径及 `tests/` 新增检查，不改语言语义、IR、CLI、公开契约；属回执驱动的规避清理与回归守卫补齐，关联已 Accepted 的 `ADR-0013`/`ADR-0053`/`ADR-0054`，无需新 ADR。

## 允许改动的文件（白名单）

- `src/backend/inline_asm.c`（移除 Tatum 目标 `mem_sym + imm` 的 r11 规避分支）
- `compiler/src/codegen_x64.mtm`（移除 Darwin 内联汇编 `[sym], imm` 的 r11 规避分支）
- `tests/asm/test.py`（新增内联汇编直接 `[rel sym], imm` 形态断言）
- `tests/compiler_pkg/test.py`（新增/扩展 POSIX 垫片 `__matum_last_error` 清零与 `__matum_env_n` 不串写回归探针）
- `.ai/bug-log.md`（`BUG-080` 转 `Fixed`，补验证记录）
- `.ai/task-cards/TC-0204-remove-pc32-workarounds-and-bug080-guard.md`、`.ai/task-cards/INDEX.md`
- `.ai/sessions/SESSION-20261228-16.md`、`.ai/sessions/INDEX.md`
- `.ai/STATUS.md`（`gen_ai_index.py` 生成物）
- `docs/plan/risks.md`（`RISK-30` 关闭，+0.1）
- `docs/07-traceability.md`（FR-20/FR-15 引用补 TC-0204，+0.1）
- `docs/site/`（生成物）
- `.ai/inbox/TATUM-TC472-receipt-macho-pc32-addend-tail.md`（按回执 §5 追加 matum 侧处理口径）

## 明确禁止

- 不改兄弟仓 `tatum`（只读；本卡只消费其已提交修复）。
- 不改 `tools/**`、`src/main.c`、`src/ir/**`、`compiler/src/main.mtm`、`compiler/matum.toml`。
- 不改 Windows MASM 分支与 Linux ELF 分支字面渲染（`is_tatum_target` 判定内仍是 `[rel sym]` 文本，仅去掉 r11 包裹；MASM 渲染路径不动）。
- 不新增 `skip`、不删用例、不放宽断言、不改 `verify.py` 门禁、不按进程名杀进程。
- 未获用户明确授权不执行 `git add`/`git commit`/`git push`。

## 设计方案（五要素）

1. **改动点与文件**
   - `src/backend/inline_asm.c`：删除渲染段中 `is_tatum_target(c->target) && op_count == 2 && ops[0].kind == OP_MEM && ops[0].mem_symbol && ops[1].kind == OP_IMM` 的整段特判（及仅为其存在的注释）；恢复走通用渲染循环，`format_operand` 对 Tatum 目标输出 `<size> [rel <mapped>]`（`map_tatum_symbols` 剥离 `matum_g_` 前缀），`lea` 仍走既有 `[rel sym]` 分支。
   - `compiler/src/codegen_x64.mtm`：删除 `emit_inline_asm` 中 `if (g_darwin_x64 != 0 && mem_sym_len > 0 && mem_has_reg == 0 && has_imm_op != 0 && (add/sub/and/or/xor))` 整段特判，只保留其 `else` 分支的直接发射；`mem_sym_off`/`mem_sym_len` 若不再被使用则一并清理（避免未使用变量）。Darwin `convert_masm_to_darwin` 的 `[sym]`→`[rel sym]` 转换保持不动。
   - `tests/asm/test.py`：在 `invoke_test_cases` 结果上追加自定义检查 `asm/inline_asm_direct_rel_imm`（经 `tr.add_custom_result`）：用被测编译器对 `tests/asm/inline_asm.mtm` 执行 `-S -c`，取 `main` 函数体（`tr.asm_func_body`），按宿主 `asm_syntax` 断言含 `add dword [rel value], 1`（Tatum）或 `add dword ptr [value], 1`（MASM），且不含 `push r11`、`lea r11`；编译/产物缺失判失败。
   - `tests/compiler_pkg/test.py`：新增检查 `compiler_pkg/shim_last_error_clear_keeps_env`（沿用 `shim_env_roundtrip` 的临时 `.mtm` 编译运行模式）：设置环境变量 `MATUM_PC32=ok` → `DeleteFileA(<不存在路径>)` 令 `GetLastError()` 非零 → `CreateDirectoryA(<唯一临时目录>)` 成功（触发垫片成功路径 `mov dword [rel __matum_last_error], 0`）→ `RemoveDirectoryA` 成功 → 再 `GetEnvironmentVariableA` 断言仍返回 7 且首字节 `o`；非 Windows 额外断言 `GetLastError()==0`（Win32 真实 API 成功不清 last error，Windows 分支不作该断言；Windows 仍验证环境变量经目录操作后有效）。目录用 `root/build/_cp_shim_pc32_<pid>` 生成绝对路径字节数组，`finally` 清理。
   - `.ai/bug-log.md`、`docs/plan/risks.md`、`docs/07-traceability.md`、`.ai/inbox/` 回执、任务卡/会话/索引/`docs/site/`。

2. **技术取向**
   - 依赖 tatum `TC-472` 已提交修复（`e96740f0`）直接回写 PC32 addend，前端不再做 `r11` 包裹；保持 `src/ir/` 零平台符号与 `inline_asm.c` 方言渲染分层。
   - 两个新检查都是「先红后绿」可判定：形态断言在改动前因含 `push r11` 失败；垫片回归探针在旧 tatum 二进制下因 `last_error` 写偏导致 `GetLastError` 不清零且 `__matum_env_n` 被清零而失败。
   - 测试代码按宿主能力分支（`asm_syntax`、`is_darwin`/Windows 判定），Windows/Linux 分支既有断言不变且保持可运行。

3. **兼容性与影响面**
   - MASM（Windows）与 NASM16（8086）渲染路径不动；Linux ELF 虽有同类 Tatum 目标，但原 r11 分支只在 Tatum 目标生效，移除后直接 `[rel sym], imm` 在 ELF RELA 路径同样正确（既有 `asm` Linux 无实跑，按代码审查与 Darwin 同构）。
   - L2 固定点二进制 SHA-256 会因移除 r11 指令而更新（预期），需两次 `tools/bootstrap.py --mode l2` 确认确定性一致。
   - 不影响 `src/ir/**`、CLI、公开契约；`verify.py --bootstrap` 预期仍 `VERIFY OK`（C11 760 + L2 607，新增 2 条检查后为 762 + 609）。

4. **被否决方案及理由**
   - **保留 r11 规避不动**：违背回执 §3 与 `RISK-30` 关闭条件，且多 3 条指令/处、遮蔽 tatum 回归信号。
   - **为规避写 `#[cfg]` 开关按 tatum 版本切换**：无版本探测契约、增加状态分支且 `I-05` 双前端一致难守；直接依赖已提交修复更简单。
   - **仅靠 `tests/asm` 运行用例守卫 BUG-080**：`inline_asm` 用例无法覆盖后端垫片 `__matum_last_error` 的写偏（只在内联汇编路径），必须补垫片运行时探针。

5. **验证方式与期望值来源**
   - 红（改动前，HEAD `25cba0d` 构建）：形态检查对 `-S` 输出 `push r11` 判失败；探针在未修复 tatum 行为下失败（回执 §4 给出旧二进制实测，当前本机 tatum 已含修复，红证据以形态断言与旧 tatum 行为对照记录）。
   - 绿：`tests/asm` 12/12 + 1 新检查；`tests/compiler_pkg` 21/21 + 1 新检查；`python3 tools/bootstrap.py --mode l2` 两次固定点一致；`python3 tools/verify.py --bootstrap` → `VERIFY OK`（C11 762/0、L2 固定点 OK、L2 全量 609/0）。
   - 期望值来源：`tests/asm/test.py` 既有 `1234\n1235`；回执 §4 的 `(1235, 101234, 7, 1234)` 与 `macho64_pc32_tail4_add` 退出码 `114`；`shim_env_roundtrip` 的 `shim-ok\n0` 语义。

## 验收

- [x] `src/backend/inline_asm.c` 与 `compiler/src/codegen_x64.mtm` 的 r11 规避分支已移除，Tatum 内联汇编直接渲染 `[rel sym], imm`（C11 `-S` 输出 `add dword [rel value], 1`，全文 0 处 `push r11`；L2 `-S` 输出 `add dword [value], 1`）
- [x] `tests/asm/test.py` 新增形态断言红→绿通过（改前 `main` 体含 `push r11`/`lea r11` 判失败，改后 C11/L2 各 13/13）；`tests/compiler_pkg/test.py` 新增垫片回归探针 `shim_last_error_clear_keeps_env` 通过（C11 22/22）
- [x] `python3 tools/build.py`（Debug）与 `tools/bootstrap.py --mode l2` 内的 Release 构建通过
- [x] `python3 tools/bootstrap.py --mode l2` 两次固定点一致：Stage2==Stage3 Mach-O SHA-256 `B4B563E015306303ACC1FA33A66A5B50EA421BAFBC979A1A5CFC312293E78546`
- [x] `python3 tools/verify.py --bootstrap` → `VERIFY OK`：C11 全量 **785 PASS / 0 FAIL**，L2 固定点 OK，L2 全量复验 **609 PASS / 0 FAIL**
- [x] `BUG-080` 置 `Fixed`、`RISK-30` 标关闭；`docs/plan/risks.md` 0.20→0.21、`docs/07-traceability.md` 0.102→0.103；`python3 tools/verify.py --gates-only` 通过；索引/站点/STATUS 已重建

## 实际改动 / 偏离项（完成后填写）

- **实际改动量**（见 `git diff --stat`）：`src/backend/inline_asm.c`（删除 Tatum 目标 `mem_sym + imm` r11 特判段，恢复通用渲染）、`compiler/src/codegen_x64.mtm`（删除 Darwin 内联汇编 r11 特判段与 `mem_sym_off`/`mem_sym_len` 变量，恢复直接发射）、`tests/asm/test.py`（新增 `_check_direct_rel_imm` 自定义检查 `asm/inline_asm_direct_rel_imm`，Tatum 期望接受 `[rel value]` 与 L2 的默认 RIP 相对 `[value]`，MASM 期望 `add dword ptr [matum_g_value], 1`；同时要求 `main` 体内无 `push r11`/`lea r11`）、`tests/compiler_pkg/test.py`（新增 `shim_last_error_clear_keeps_env` 探针与字节数组生成辅助；POSIX 断言 `CreateDirectoryA` 成功清 last error 后 `GetLastError()==0`，全平台断言环境变量经目录操作后仍可读）。文档：`docs/plan/risks.md`（RISK-30 关闭）、`docs/07-traceability.md`（FR-15/FR-20 补 TC-0204）、`.ai/bug-log.md`（BUG-080 `Fixed` + 复核记录 + 汇总表）、`.ai/inbox/TATUM-TC472-receipt-macho-pc32-addend-tail.md` 追加 §6 matum 处理回执、本卡、`SESSION-20261228-16`、索引/`docs/site`。
- **红→绿实测**：
  - 形态检查红：改动前 C11 `-S` 的 `main` 体含 `push r11 / lea r11, [rel value] / add dword [r11], 1 / pop r11`（旧输出第 18508 行），新检查按预期失败；绿：改后 C11 `-S` 输出 `add dword [rel value], 1`（全文 0 处 `push r11`），L2 `-S` 输出 `add dword [value], 1`；`python3 tools/test.py --compiler build/debug/matumc -c asm` → **13/13**，`--compiler bootstrap/l2_s3/l2_stage3 -c asm` → **13/13**（均含 `1234\n1235`）。
  - `BUG-080` 探针红证据来自 tatum 回执 §4（tatum 侧复现：字段 `0` vs `-1`/`-4`；链接后退出码 `(1235,101234,7,1234)` 对照）与本机 tatum 二进制 `macho64_pc32_tail4_add` 实测退出码 `114`（= `(1234+100000)&0xFF`）；matum 侧探针在旧行为下会因 `CreateDirectoryA` 成功路径写偏 `last_error+4`（清零 `__matum_env_n` 低 32 位）导致 `GetEnvironmentVariableA` 返回 0 而失败，现已通过。
- **偏离项 / 说明**：
  - L2 转换器对普通内存操作数保留 Tatum 默认 RIP 相对写法 `[sym]`（未统一加 `rel`，与 C11 显式 `[rel sym]` 文本不同但语义等价，且 tatum 修复后两者都正确）；形态检查因此接受两种写法，未改 L2 转换器输出以免超范围。
  - 探针 `CreateDirectoryA` 成功后的 `GetLastError()==0` 断言仅在非 Windows 执行（真实 Win32 API 成功不清 last error），Windows 分支仍执行环境变量存活性断言，确保 Windows 基线不因该探针倒退。
  - 日常收口按 `TC-0203`/`AGENTS.md` 0.14 约定不再手改 `docs/plan/status.md` 与 `development-log.md`（里程碑快照仅在阶段切换时更新；`docs/plan/status.md` 中 C11 计数的历史快照未回填）。
