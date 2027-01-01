---
card_id: TC-0170
title: 修复 BUG-068：L2 代码生成 return 的 defer 保存改用帧槽
level: L2
status: Done
owner: funnyddq
created: 2026-12-26
related_fr: [FR-34]
related_adr: [ADR-0024]
related_bug: [BUG-068]
---

# TC-0170 修复 BUG-068：L2 `return` + `defer` 栈对齐错位

## 目标

修复 L2 代码生成在 `return` 语句带 `defer` 时用 `push rax` / `pop rax` 暂存返回值、
导致清理函数调用点 `rsp` 相对 Win64 ABI 偏移 8 字节（未 16 字节对齐）的缺陷；
改为写入函数帧内专用保存槽，使 `defer` 展开过程 `rsp` 相位不变、清理函数内部调用 Win32 API 不再崩溃，
并保持 `-S` 产物与 C11 语义等价。

## 依据（原文引用）

- `compiler/src/codegen_x64.mtm:7916-7922`（`AST_RETURN` 分支）：

  ```matum
  if (cg.defer_count > 0) {
      ab_str(ab, "    push rax\n");
      if (is_128_ty(cg.cur_ret_type) != 0) { ab_str(ab, "    push rdx\n"); }
      unwind_defers(cg, 0);
      if (is_128_ty(cg.cur_ret_type) != 0) { ab_str(ab, "    pop rdx\n"); }
      ab_str(ab, "    pop rax\n");
  }
  ```

- `compiler/src/codegen_x64.mtm:8226-8242` 函数序言：`push rbp; mov rbp, rsp; sub rsp, frame_sz`，
  `frame_sz = next_slot + 64` 向上取整到 16 的倍数；函数体内 `rsp ≡ 0 (mod 16)`，
  故 `call` 前 `rsp ≡ 0`、被调函数入口 `rsp ≡ 8 (mod 16)`（Win64 ABI）。
- `compiler/src/codegen_x64.mtm:5942-5980` 等处所有普通调用点都以 `sub rsp, 32`（16 的倍数）保持对齐；
  只有 `push rax`（8 字节）会破坏相位。
- C11 对照：`src/ir/irgen.c:5104-5113` 在 `emit_defer_slice` 之前把返回值求值为 SSA 临时值，
  x64 后端把跨调用仍活跃的临时值落在栈槽，`-S` 产物为 `mov [rbp - N], eax; ... call ...; mov eax, [rbp - N]`，
  全路径 `rsp` 相位不变。
- BUG-067 / TC-0169 复盘时观察到：`cleanup_tmp_work_dir` 在 `defer` 调用点执行时 `rsp` 偏移 8，
  其内部 `GetEnvironmentVariableA` / `SetEnvironmentVariableA` / `FindFirstFileA` / `DeleteFileA`
  等 Win32 API 访问对齐栈槽时崩溃；当时以「`main` 拆 `driver_main` + 薄包装」规避，根因未修。

## 变更级别与理由

**L2**：改动 L2 自举代码生成模块 `compiler/src/codegen_x64.mtm`，影响所有带 `defer` 的 `return`
产物（含函数帧布局）；不改语言语法、AST/IR 契约、公开 CLI、不变量，无新 ADR 需求；沿用 ADR-0024 / FR-34
双前端一致要求。生成物变化后需重新走 `bootstrap.py --mode l2` 固定点确认。

## 加载的上下文

- [x] AGENTS.md、`.ai/bug-log.md`（BUG-067 复盘记录）、`docs/plan/status.md`
- [x] `compiler/src/codegen_x64.mtm`（`AST_RETURN`、`unwind_defers`、`emit_func` 序言/尾声）
- [x] `src/ir/irgen.c`（`lower_return` / `emit_defer_slice` 对照）
- [x] `tests/defer/*`（现有 defer 套件与 `test.ps1` 契约）
- [x] `tests/datatypes/integer/test_i128_s3_abi.mtm`（既有 `defer_ret` i128 用例）

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `compiler/src/codegen_x64.mtm`：
     - `CodegenCtx` 新增 `ret_save_slot: i32`（函数级返回保存槽偏移，0 = 尚未分配）；
     - `emit_func` 函数级初始化处重置 `cg.ret_save_slot = 0`；
     - `AST_RETURN` 的 `cg.defer_count > 0` 分支：首次需要时按 8 字节（`is_128_ty(cg.cur_ret_type)` 时 16 字节）
       从 `cg.next_slot` 惰性分配，`mov qword ptr [rbp - slot], rax`（128 位追加
       `mov qword ptr [rbp - (slot - 8)], rdx`），`unwind_defers(cg, 0)` 后同址恢复
       `rax`（与 `rdx`）；删除 `push rax` / `push rdx` / `pop rdx` / `pop rax` 四句。
   - `tests/defer/stack_align.mtm`（新增）+ `tests/defer/test.ps1`（登记用例）：
     `#[naked]` 探针 `probe_rsp(slot)` 用内联汇编把调用点看到的 `rsp & 15` 写入调用方，
     覆盖 i32 早退/末尾双 `return` 共槽、双 `defer` LIFO、i128 返回值保真、结构体 sret 返回值五条路径。
   - `.ai/bug-log.md`（新增 BUG-068 → Fixed）、`docs/plan/status.md`（+0.1）、
     `.ai/task-cards/INDEX.md` / `.ai/sessions/INDEX.md`（`gen_ai_index.py` 重建）、
     `.ai/sessions/SESSION-*.md`。
2. **技术取向**：沿用 `cg.next_slot` 单调增长的帧槽约定（与 `cur_sret_slot`、`sret_slot`、
   `ptr_slot` 等临时槽同机制），在 return 发射点惰性分配一次性保存槽；
   只改返回值暂存手段，保持 `unwind_defers` 展开顺序与值语义不变；不新增运行时 helper、不改栈帧对齐规则。
3. **兼容性与影响面**：
   - 仅带 `defer` 的 `return` 函数帧会多出 8/16 字节保存槽；其余函数产物逐字节不变
     （frame_sz 由 `next_slot` 推导仍为 16 的倍数）；
   - i128 返回值从「`push rax; push rdx`（恰 16 字节、本来对齐）」改为同语义栈槽存取，保真性由既有
     `tests/datatypes/integer/test_i128_s3_abi.mtm` 的 `defer_ret` 持续验收；
   - 不改 C11 前端（已正确）、不改 `../tatum/` 等外部仓、不改不变量。
4. **被否决方案与理由**：
   - **否决 A：在 `unwind_defers` 展开前补 `sub rsp, 8` 再在结束后 `add rsp, 8`**。理由：
     仍依赖「当前偏移恰好 8」这一脆假设；嵌套 `defer`/128 位双 `push`（16 字节）时偏移不同，
     且代码生成器里任何后续引入的跨调用 `push` 会再次破坏该假设。
   - **否决 B：把返回值暂存到易失寄存器（如 `r10`/`r11`）**。理由：`unwind_defers` 展开任意语句，
     Win64 下易失寄存器会被清理函数内调用覆盖，不成立。
   - **否决 C：把 `push rax; pop rax` 改为 `push rax; sub rsp, 8; ...; add rsp, 8; pop rax`**。
     理由：同 A，按 128 位与否要分支补不同字节数，易错且掩盖「跨调用不改变 rsp」这一根本约束。
   - **范围外记录（不在本卡修）**：L2 普通调用/原子操作/`volatile_write`/类构造等混用处
     也存在「实参求值期间 `push` 暂存跨调用」的同类相位风险（例如 `f(g())`、带嵌套调用的实参链）；
     本次仅修 BUG-068 的 `defer` 路径，其余另行登记缺陷（见 `.ai/bug-log.md` BUG-069）。
5. **验证方式与期望值来源**：
   - TDD 红：`tests/defer/stack_align.mtm` 改前 C11 全部探针为 `8`；L2 为 `0`（i128 路径因双 `push` 16 字节仍为 `8`），
     `tests/defer` 在 L2 上该用例失败。
   - 绿：改后双前端期望输出
     `11, 8, 22, 8, 5000000000, 8, 8, 1, 8, 21, 42, 8` 完全一致；
     `python tools/bootstrap.py --mode l2` 固定点一致；`python tools/verify.py --bootstrap` 全绿。
     期望值来源：Win64 ABI「`call` 前 `rsp` 16 字节对齐」的入口相位（入口恒为 `8 mod 16`），不写死运行数字。

## 允许改动的文件（白名单）

- `compiler/src/codegen_x64.mtm`
- `tests/defer/stack_align.mtm`、`tests/defer/test.ps1`
- `.ai/bug-log.md`、`.ai/task-cards/TC-0170-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`
- `docs/plan/status.md`（+0.1）
- `docs/site/`（`gen_docs_site.py` 派生产物，不入库但门禁比对）

## 明确禁止

- 不改 C11 前端（`src/**`）与 `../tatum/` 等外部仓库。
- 不顺手修 BUG-069（调用实参 `push` 跨调用）等范围外问题，只登记。
- 不弱化既有测试断言、不跳过门禁、不执行 `git add/commit/push`（除非用户另行授权）。

## 验收标准

1. [ ] `tests/defer` 在 C11 与 L2 双前端全绿（5/5），`stack_align` 输出逐字匹配。
2. [ ] `python tools/bootstrap.py --mode l2` 退出码 0，`l2_stage2.exe` 与 `l2_stage3.exe` SHA-256 一致。
3. [ ] `python tools/verify.py --bootstrap` 全绿（`VERIFY OK`，L2 复验默认并发）。
4. [ ] `.ai/bug-log.md` 新增 BUG-068（`Fixed` + 实测证据）与 BUG-069（范围外登记）；`docs/plan/status.md` 升版。
5. [ ] 无悬空引用：`gen_ai_index.py` / `gen_docs_site.py` 重建后门禁全绿。

## 提示音

`done`（收口时执行 `python tools/notify.py --type done`）
