---
card_id: TC-0189
title: MAC-09 内联汇编 Tatum 渲染与包接口/路径上限诊断修复
level: L2
status: Done
owner: funnyddq
created: 2026-12-28
related_fr: [FR-15, FR-20, FR-21, NFR-05]
related_adr: [ADR-0013, ADR-0054]
related_task: [TC-0188]
---

# TC-0189 MAC-09 内联汇编 Tatum 渲染与包接口/路径上限诊断修复

## 目标

按 `docs/plan/macos-hosted-target-plan.md` 的 `MAC-09` 切片修复两处跨平台真实缺陷：
1. `src/backend/inline_asm.c` 在 Tatum 语法目标（`CODEGEN_GAS`/`CODEGEN_DARWIN`）下把符号内存操作数渲染成 GAS 的 `[rip + sym]`、把 `lea reg, sym` 渲染成不带内存限定符的裸符号，并把用户写的 `matum_g_<名字>` 直接透传（POSIX 后端全局符号实际为 `<名字>`），导致 `asm/test_inline_asm` 与 `asm/test_inline_asm_features` 在 macOS 汇编失败。
2. `src/main.c` 的路径上限诊断把 `MAIN_PATH_MAX - 1`（`int`）传给 `%zu` 变参，在 64 位 SysV 调用约定下读出垃圾上限值（实测 `140728898422783 bytes`），且 `tests/outpath/test.py` 的默认汇编路径长度用例按 Windows 后缀 `.asm` 写死，macOS 后缀 `.s` 下长度计算错误。

## 依据（原文引用）

- `docs/plan/macos-hosted-target-plan.md` §4 表 `MAC-09`：「`src/backend/inline_asm.c`（Tatum 语法下 `rip`/`lea` 渲染）；`src/main.c` 包接口/输出路径上限诊断传递；`tests/asm/`、`tests/outpath/`」；验收判据：「`asm` 套件 macOS 全绿且 Windows 全绿；`outpath` 3 条按宿主角落后缀计算长度后全绿，超长诊断中上限值真实正确；新增负向/边界断言保留原判定强度」。
- `docs/plan/macos-hosted-target-plan.md` §2.2 失败归因表：「真实实现缺陷（跨平台）| `asm` 的 2 条内联汇编用例 | Tatum 语法输出下内联汇编报 `error[AS012]: undefined symbol 'rip'` 与 `error[AS103]: operand 2 of 'lea' must be a memory operand` | MAC-09」「真实实现缺陷（诊断）| `outpath` 的 3 条 | 包接口 `-c/-o` 超长路径诊断打印错误上限值；默认 `.asm` 路径长度用例按 Windows 后缀长度构造输入，POSIX 后缀更短 | MAC-09」。
- `docs/03-requirements.md` FR-15：「内联汇编 `asm { ... }`：词法阶段按花括号深度捕获原文，发射阶段按 tatum 汇编语法子集解析并按目标方言渲染（ADR-0013）……`asm/test_inline_asm` 与 `asm/test_inline_asm_features`（标签/跳转/`lock`/索引寻址/符号+位移/语句分隔）通过」；FR-21：「平台抽象：汇编+链接、默认产物名、源文件后缀、路径列表分隔符、`stdio` 实现文件选择」；NFR-05：「容量不足显式终止而非静默截断」。
- `docs/06-low-level-design.md` §1.1：「按目标渲染：Windows MASM 使用 `<size> ptr [...]`；Linux 后端输出 Tatum 原生语法，宽度限定不写 `ptr`，符号内存操作数由 Tatum 按 x64 RIP-relative 规则处理。`backend_gas.c` 是历史文件名，不表示输出 GNU GAS 方言。」
- 本机实测（2026-12-28，macOS 11.7.11 x86_64，`build/debug/matumc`）：
  - 内联汇编：`tatum --syntax=tatum -f macho64 tests/asm/inline_asm.s` 报 20×`AS012 undefined symbol 'rip'`；`inline_asm_features.s` 报 `AS103 operand 2 of 'lea' must be a memory operand`；手工把 `[rip + matum_g_value]` 改 `[rel value]` 后报 `AS012 undefined symbol 'matum_g_value'`（生成文件里全局标签是 `value:` 而非 `matum_g_value:`）。
  - 路径诊断：`matumc --manifest tests/multimod/pkg_ok/matum.toml -c <2039 个 d>/out.asm -o build/_outpath_dummy.exe` 实际输出 `-c: error: interface file path is too long (2048 bytes, limit 140728898422783 bytes)`；`-o <2039 个 e>/out.exe` 同理。
  - 基线：`--compiler build/debug/matumc -c asm` = 10/12（失败 2），`-c outpath` = 11/14（失败 3）。

## 变更级别与理由

**L2**：跨 `src/backend/inline_asm.c` 与 `src/main.c` 两个模块及测试夹具，改动内联汇编方言渲染与诊断输出；不改 IR（`src/ir/` 零改动）、不改公开 CLI/语法/不变量；`ADR-0013`（Accepted）与 `ADR-0054`（Accepted）为授权记录。

## 加载的上下文

- [x] `AGENTS.md`、`docs/01-charter.md` §5/§8
- [x] `docs/plan/macos-hosted-target-plan.md` §2.2、§4、§5（P2 段）
- [x] `docs/03-requirements.md` FR-15/FR-20/FR-21/NFR-05
- [x] `docs/06-low-level-design.md` §1.1
- [x] `docs/adr/0013-inline-asm-tatum-subset.md`
- [x] `src/backend/inline_asm.c`、`src/backend/inline_asm.h`、`src/backend/backend_gas.c`（符号命名与 `[rel ...]` 发射）
- [x] `src/main.c`（路径派生与上限诊断）、`src/platform/*/platform_*.c`（`platform_asm_ext`）
- [x] `tests/asm/test.py`、`tests/asm/inline_asm*.mtm`、`tests/outpath/test.py`、`tests/scripts/test_runner.py`
- [x] `.ai/task-cards/TC-0188-mac08-win32-shims-darwin.md`、`.ai/sessions/SESSION-20261227-15.md`

## 允许改动的文件（白名单）

- `src/backend/inline_asm.c`（仅 `format_operand`/语句渲染与符号名映射）
- `src/backend/inline_asm.h`（仅文件头方言说明注释）
- `src/main.c`（仅把路径上限诊断里的 `MAIN_PATH_MAX - 1` 以 `size_t` 传递，四处的 int→%zu 变参修正）
- `tests/outpath/test.py`（默认汇编路径按宿主 `platform_asm_ext` 等价的 `.asm`/`.s` 后缀计算长度；保留原 3 条断言强度，新增 2 条边界断言）
- `.ai/task-cards/TC-0189-mac09-inline-asm-tatum-outpath.md`、`.ai/task-cards/INDEX.md`（生成器重建）
- `.ai/sessions/SESSION-20261228-01.md`、`.ai/sessions/INDEX.md`（生成器重建）
- `.ai/bug-log.md`（记录本次修复与发现的缺陷）
- `docs/plan/status.md`、`docs/plan/risks.md`、`docs/plan/development-log.md`（如需归档最旧快照）
- `docs/site/`（仅 `tools/gen_docs_site.py` 生成物）

## 明确禁止

- 不改 `src/ir/**`；不改 `src/backend/backend_gas.c`/`backend_masm.c`/`x64_ir.c`；不改 `src/platform/**`；不改 `compiler/**`、`tools/**`、`src/lib/**`。
- 不删除或放宽 `asm`/`outpath` 既有 24 条断言；不新增 `skip`；不改 `tests/asm/**` 夹具的期望输出或符号写法。
- 不修改 `ADR-0013`/`06-low-level-design.md` 正文（文档同步归 `MAC-13`）；不触碰兄弟仓；未获授权不执行 `git add`/`commit`/`push`。

## 设计方案（五要素）

1. **改动点与文件**
   - `src/backend/inline_asm.c`：
     - 新增 `map_gas_symbol_text()`（仅 `CODEGEN_GAS`/`CODEGEN_DARWIN` 生效）：把标识符 token 的 `matum_g_` 前缀去掉，使其指向 POSIX 后端实际全局标签（`gas_mangle_global` 为恒等映射，如 `matum_g_value` → `value`、`matum_g_table + 4` → `table + 4`）；其他目标原样输出。
     - `format_operand()`：对 `CODEGEN_GAS`/`CODEGEN_DARWIN`，内存操作数按 Tatum 原生语法渲染为 `[rel <映射后文本>]`（带宽度时 `<size> [rel ...]`，不写 `ptr`；符号+位移如 `[rel table + 4]`），不再输出 `rip + `；MASM 路径保持 `<size> ptr [...]` 不变，NASM16 路径保持原样。
     - `parse_statement()` 渲染循环：对 `lea` 的第 2 个操作数且 `kind == OP_SYM` 且目标为 GAS/DARWIN 时，映射符号后渲染为 `[rel <sym>]`（Tatum 的 `lea` 需要内存操作数）；其余指令/操作数走 `format_operand()`。
     - `OP_SYM` 非 lea 场景（如 `call sym`）仅做 `matum_g_` 映射后原样输出。
   - `src/backend/inline_asm.h`：把文件头方言说明同步为 `MASM：dword ptr [sym]` / `Tatum（Linux/Darwin）：dword [rel sym]（全局符号 matum_g_ 前缀映射）`。
   - `src/main.c`：`check_unit_artifact_path` 与库路径/runtime 路径三处 `diag_error(..., MAIN_PATH_MAX - 1)` 改为 `(size_t)(MAIN_PATH_MAX - 1)`（或等价 `sizeof` 表达式），消除 `%zu` 与 `int` 变参类型不匹配；不改诊断文案与限值语义。
   - `tests/outpath/test.py`：
     - 宿主后缀：`asm_ext = ".asm" if os.name == "nt" else ".s"`；`default_asm_path_too_long` 的输入长度改为 `2048 - len(asm_ext)`，期望不变 `assembly file path is too long (2048 bytes, limit 2047 bytes)`。
     - 新增边界断言 `outpath/default_asm_path_at_limit_not_too_long`：输入长度 `2047 - len(asm_ext)`（派生产物恰好 2047 字节）不应报太长，进入读源阶段报 `error: cannot open file` 且拒绝 `is too long`。
     - 新增边界断言 `outpath/package_interface_path_at_limit_not_too_long`：`-c <2038 个 d>/out.asm` 使首个接口产物路径恰好 2047 字节，不应报 `is too long`，进入写文件阶段报 `error: failed to write interface file` 且拒绝 `is too long`。
2. **技术取向**：渲染修正全部留在 backend 层（`inline_asm.c`，符合 I-02 零泄漏）；符号映射仅做 `matum_g_` 源写法到现有 POSIX 符号名的文本级重写，不改后端命名、不改 IR、不改 MASM 输出；诊断修正是纯类型安全修正（`size_t` 实参），不改控制流。
3. **兼容性与影响面**：MASM/Windows 文本逐字节不变（仅走原分支）；NASM16 8086 不变；Linux/Darwin 的普通 codegen 不变（仅内联汇编块输出由 `[rip + ...]`/裸 lea 符号改为 `[rel ...]`）；`tests/outpath` 既有断言在 Windows 仍用 `.asm` 计算同一长度且期望不变；新增边界用例不放松原判定。
4. **被否决方案与理由**：
   - 方案 A「让 `gas_mangle_global` 统一给 POSIX 全局变量加 `matum_g_` 前缀」：会改动所有 Linux/Darwin 全局变量的汇编符号名，影响 `extern let` 互操作、`#[export_name]` 周边断言与既有测试基线，影响面远超本切片，否决。
   - 方案 B「修改 `tests/asm/*.mtm` 改用各平台符号名」：违反 ADR-0013「同一份 asm 块双后端可共用」的契约，且会削弱既有用例，否决。
   - 方案 C「把 `tests/outpath` 的 3 条套件按平台改成 `skip`」：违反『不弱化测试』红线，改为按宿主角落后缀计算并补边界断言，否决 skip。
5. **验证方式与期望值来源**：
   - 红阶段：`PATH=<tatum>/bin:$PATH python3 tools/test.py --compiler build/debug/matumc -c asm` = 10/12（`test_inline_asm`、`test_inline_asm_features` 失败，汇编器报 `AS012 'rip'`/`AS103 lea`）；`-c outpath` = 11/14（`default_asm_path_too_long`、`package_interface_path_too_long`、`package_output_path_too_long` 失败，实际 `limit 140728898422783`）。
   - 绿阶段：`asm` 12/12；`outpath` 16/16（14 既有 + 2 新增边界）；全量 46 套件对照 MAC-08 基线 748 例 683 PASS / 65 FAIL 无退化（预计 748 例、685 PASS / 63 FAIL，若实测有差异按实际记录）。
   - 确定性：连续两次编译 `tests/asm/inline_asm.mtm` 产物 sha256 一致；`tests/basics/HelloWorld.mtm` 编译产物 sha256 与改前一致（非内联汇编路径不受影响）。
   - 文档门禁：`check_docs`/`doc_version --check`/`gen_ai_index --check`/`check_context_budget`/`gen_docs_site --check` 五项全绿。

## 测试计划（先于实现填写）

- 修改：`tests/outpath/test.py`（宿主要后缀 + 2 条边界断言）；既有 `tests/asm/test.py` 全量保留。
- 红阶段命令与预期失败：见上「红阶段」；记录实测原文。

## 验收

- [x] 红阶段：既有失败记录（命令 + 失败数）
- [x] 绿阶段：`asm` 12/12、`outpath` 16/16、全量无退化（记录命令 + 通过数）
- [x] `python3 tools/verify.py`（本机跑 C11 全量；L2 自举属后续 MAC-10/11，不在本卡）
- [x] `python3 tools/gen_ai_index.py` 已更新索引
- [x] 受控文档 `docs/plan/status.md`、`docs/plan/risks.md`、`docs/plan/development-log.md` 各 +0.1 且本卡只升一轮
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `docs/plan/status.md`（§1 增加 MAC-09 收口条、§2 未验证面更新、§2.1 基线刷新，按上限归档最旧快照到 `development-log.md`）
- [x] `docs/plan/risks.md`（RISK-28 补回执状态；新增 RISK-30 Tatum Mach-O addend 缺陷）
- [x] `docs/plan/development-log.md`（接收归档快照，+0.1）
- [x] `.ai/bug-log.md`（记录 BUG-078/079 及修复状态；新增未解缺口）
- [x] `.ai/task-cards/TC-0189-mac09-inline-asm-tatum-outpath.md`（本卡回填）
- [x] `.ai/sessions/SESSION-20261228-01.md` + 索引

## 实际改动 / 偏离项（完成后填写）

- **改动文件**：`src/backend/inline_asm.c`（`is_tatum_target`/`map_tatum_symbols`/`format_operand`/渲染循环 `lea` 与 `mem_sym+imm` 规避）、`src/backend/inline_asm.h`（方言注释）、`src/main.c`（4 处 `(size_t)(MAIN_PATH_MAX - 1)`）、`tests/outpath/test.py`（宿主要后缀 + 2 条边界断言）；记录：`.ai/bug-log.md`、`docs/plan/{status,risks,development-log}.md`、`docs/site/`（重建）、本卡、`SESSION-20261228-01.md`、两份 `INDEX.md`（重建）；跨仓：`tatum/.ai/inbox/MATUM-TC0189-tatum-macho-pc32-addend-tail.md`（新建交接单，红线 11 允许）。
- **红/绿证据**：红 `asm` 10/12（`AS012 'rip'`×20、`AS103 lea`）、`outpath` 14/16（2 条 `package_*_too_long` 输出 `limit 140728898422783 bytes`）；绿 `asm` 12/12、`outpath` 16/16、全量 750 例 690 PASS / 60 FAIL（Wall 110.8s；较 MAC-08 基线 +7 通过：`asm`+2、`outpath`+5 含新增 2 例，其余逐项一致）；`inline_asm.mtm` 两次产物 sha256 均 `45cc2df034edf083bc818eac419c7862129f9fb26694b7107543f3e248ddd11a`、`HelloWorld.mtm` 均 `db32dd1fc144ad722714b7fb1f9834b86fece373e05b8b7877919aa53383ad4d`。
- **版本升级清单**：`docs/plan/status.md` 0.175→0.176、`docs/plan/risks.md` 0.19→0.20、`docs/plan/development-log.md` 0.4→0.5（各 +0.1 且仅一轮）。
- **提示音**：done。
- **偏离项 / 新发现**：
  - 为规避 Tatum Mach-O 目标文件 PC32 重定位 addend 未回写（`[rel sym], imm` 写偏 `tail` 字节），在 `inline_asm.c` 对 Tatum 目标 `mem_sym+imm` 两操作数指令改写为 `push r11; lea r11, [rel sym]; <op> <size> [r11], imm; pop r11`（不属原五要素方案，属规避性偏离；已发 `tatum/.ai/inbox/` 交接单、登记 BUG-080/RISK-30，对方修复后应移除）。
  - `tests/outpath/test.py` 的 `package_interface_path_at_limit_not_too_long` 取 `out_dir` 长 2033（`core_mod` 单元名 8 字节 → 2033+1+8+5=2047 恰在上限）。
  - 重新归因：`freestanding/naked_and_port_io` 修完 `rip/lea` 后仍失败，根因是夹具 `asm { ... 20h }` 用 MASM 十六进制后缀、不在 ADR-0013 立即数子集（Tatum `LX003`），登记 BUG-081，归 MAC-03/04 夹具平台化（不改 inline_asm 语法）。
- **未解决问题**：BUG-080（后端自身 5 处 `[rel ..., imm]`，等 tatum 修复）、BUG-081（夹具平台化）、BUG-076/077 照旧；Windows/Linux 未实跑。
- **门禁与 verify**：五项文档门禁全绿（`check_docs` 0 error / 0 warning、`doc_version --check` 0 error 比对 105 份、`gen_ai_index --check` OK、`check_context_budget` ok、`gen_docs_site --check` 0 error）；`python3 tools/verify.py` 文档门禁+构建通过，C11 全量 750 例 **690 PASS / 60 FAIL**（Wall 116.5s，退出码 1 仅因 60 条已知宿主缺口，归因见 `status.md` §2.1）。
