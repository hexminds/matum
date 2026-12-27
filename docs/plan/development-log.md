---
title: Matum 历史实测与演进归档日志
doc_id: DEV-LOG
version: 0.7
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-28
source_of_truth: false
---

# 历史实测与演进归档日志（Append-Only）

> 本文件归档自 `docs/plan/status.md`（v0.153）的历史实测与变更记录。最新实测快照请看 [status.md](./status.md)（保持 ≤ 24 KB）。


# 当前状态

本文件是**运行数字的唯一出处**（`01-charter.md` §6、RISK-07）。其他任何文档都不写用例数、通过率、耗时；要数字就来这里，且必须是命令实测、注明时间。

数字会过期，所以每条都带测量时间。**看数字先看时间。**

## 1. 最近一次实测

（归档自 `status.md`，原定稿于 2026-12-28；版本快照）

- **MAC-07 / TC-0187 Darwin 代码生成目标与运行时（Mach-O 端到端）**（2026-12-27，新增 `CODEGEN_DARWIN`、`backend_darwin`（`src/backend/backend_gas.c` 内复用 Tatum 语法/SysV 发射器、仅覆盖 Darwin OS 边界）、`src/lib/stdio_darwin.mtm`，`platform_macos.c` 切换：`platform_codegen_target()`→`CODEGEN_DARWIN`、`platform_stdio_file()`→`stdio_darwin.mtm`）：Darwin 系统调用按 `0x2000000+n`、CF 置位且 `rax=errno`，边界转回既有约定（`open` 失败→`-1`、`close` 0/1、`read/write` 失败负 errno）；`x64_ir.c` 增 Darwin `IRI_FILE_OPEN/CLOSE/READ/WRITE`、`emit_trap`/`emit_panic_default` 退出与写号、`normalize_gas_to_tatum` 覆盖 Darwin、`save_rdx` 改按 `default_abi->is_sysv`；`codegen.c` Darwin 默认 SysV；`inline_asm.c` `rip +` 扩到 Darwin；`tests/modules/test.py` `expected_stdlib` 增 `stdio_darwin.mtm`。实测发现并存档：① Darwin 进程入口 `rsp&15==8`（Linux 为 0），`darwin_code_header` 在 `call main` 前加 `and rsp, -16`，修后 `layout` **13/13**；② `tatum-link` 在 Mach-O 含非空 `.bss` 时 `__LINKEDIT.vmaddr` 与 `__DATA` 重叠（源码 `tatum/src/link/link_macho_out.c:408` 用 `data_filesize` 而非 `data_vmsize`），产物被 SIGKILL（exit 137）；`backend_darwin` 以 `darwin_bss_section()` 暂把 BSS 并入 `.data` 规避并已发 `tatum/.ai/inbox/MATUM-TC0187-tatum-macho-bss-linkedit-overlap.md` 交接单（RISK-28）；③ `CreateProcessA` 因 Darwin raw `fork(2)` 返回 `ENOSYS(78)`、raw `posix_spawn(244)` 无法按 libc 签名工作而以失败桩占位（`sys_exec` 如实失败，归 MAC-08）。偏离项：经用户确认扩白名单在 `src/ir/irgen.c` 的 `lower_field_access` 补 1 处结构体字段地址 `struct_name` 传播（BUG-075，修 `sum_point(box.p)` 在 SysV 下按 4 字节传参得 12 而非 71），`datatypes` 由 45/46 转 **46/46**。验证：Debug/Release 构建成功；`HelloWorld.mtm` 产出 `Mach-O 64-bit executable x86_64`、运行输出 `Hello, World!`、exit 0；全量 46 套件 **668 PASS / 79 FAIL**（747 例，Wall 164.3s，较 MAC-06 基线 477/270；31 全绿 / 15 部分或零通过；79 条归因见 §2.1）；字节级对照：临时 `MATUM_FORCE_GAS` 开关（验证后回滚未入库）对 7 份样例 `-S` 与改前 `/tmp/mac07_before/` 逐字节一致（`cmp` 全等）；文档门禁五项全绿（`verify.py --docs-only` 因工作区含代码改动按设计拒绝，已记录原文）。**未验证面**：Windows/Linux 未在本机构建/运行（以 Linux GAS 7 样例字节对照与代码审查替代）；`CreateProcessA` 归 MAC-08；夹具平台化与内联汇编/路径上限/L2 归 MAC-03/04/05/09/10/11。

- **MAC-06 / TC-0186 macOS 平台层骨架与 CMake APPLE 分支**（2026-12-27，新增 `src/platform/macos/`；Windows/Linux 分支未改）：`platform_macos.c`/`macos_asm.c`/`macos_asm.h` 实现 `platform.h` 全部 25 个契约（`tatum --syntax=tatum -f macho64` + `tatum-link -e _start`，无扩展名产物，`mkdtemp` 私有临时目录全路径清理）；`CMakeLists.txt` 增加 `elseif(APPLE)` 与 APPLE `_DARWIN_C_SOURCE`。实测：Debug/Release 重建产出 Mach-O `matumc`、`--help` exit 0、25 个 `platform_*` 符号全定义且无未解析、8 个既有全绿套件回归 171/171；`HelloWorld` 已按 `macho64` 汇编链接成 Mach-O 且临时目录无残留，运行仍因 Darwin 运行时/代码生成未落地而失败（属 `MAC-07`）。§2.1 基线已刷新。

（归档自 `status.md`，原定稿于 2026-12-28；版本快照）

- **TC-0182 测试框架与全量 46 套件纯 Python 3 迁移收口**（2026-12-27，去除全仓全部 49 个遗留 `.ps1` 测试脚本与 PowerShell 调度依赖）：新建共享执行引擎 `tests/scripts/test_runner.py`（1:1 覆盖 `run`/`run_input`/`compile_error`/`asm_expect`/`ssa_expect`、`SkipCompiler`、`CompilerArgs`、`Env`、`ExpectExit`、超时强杀、独立工作目录隔离与 `--report` 四份快照），将 38 个尚未纯 Python 化的套件全部迁移为 `tests/<cat>/test.py`（含 `bootstrap` 的 stage1 容量上限生成器与 `compiler_pkg` 的 SHA-256 固定点校验），精简 `tools/test.py` 统一以 `sys.executable` 并发执行全部 46 套件并删除 `PYTHON_SUITES` / `find_powershell()`，删除 `tests/` 下全部 49 个 `.ps1` 文件（全仓剩余 `.ps1` 文件数：**0**）；不修改任何编译器源码（`src/**`、`compiler/**`）。验证：`python tools/verify.py --bootstrap` → **`VERIFY OK`**（46 套件，C11 全量 **810/810 PASS, 0 Failed** Wall 94.3s；L2 12 模块固定点一致 `88CE8633E99FD21BA5BC9AFB47A307FCE9B6CB27EFDC1E7AACB4076BB856CD35`；L2 全量 **618/618 PASS, 0 Failed** Wall 75.2s，与 `0e29b57` 基准逐套件用例数完全一致）；`python tools/test.py --report -c basics` 生成 `results.json` 与 `report.html` 正常（11/11 PASS）。**未验证面**：macOS / Linux 宿主上的实际运行尚待对应平台实测（已彻底移除 PowerShell 依赖，Windows 以外构建报错待用户提供 macOS 日志另行排查）。

（归档自 `status.md`，原定稿于 2026-12-28；版本快照）

- **MAC-02 / TC-0185 macOS 测试基线固化**（2026-12-27，不改任何用例）：见 §2.1。

（归档自 `status.md`，原定稿于 2026-12-28；版本快照）

- **MAC-01 / TC-0184 macOS x86_64 hosted 目标立项与口径统一**（2026-12-27，纯文档，不改代码/测试）：按用户「继续开发」指令批准并将 `ADR-0054`（macOS x86_64 一等 hosted 目标：Tatum `macho64` + Darwin 运行时）由 `Proposed` 转 `Accepted`（`version` 0.2）；同步 `01-charter.md`（§3.1 纳入范围、§3.2 移出 Non-goals、§8 平台段）、`03-requirements.md`（FR-20、NFR-03）、`07-traceability.md`（FR-20、FR-30、NFR-03、GAP-01 关联 ADR-0054）、`09-operations.md`（§1 环境表 macOS 行）、`plan/risks.md`（新增 RISK-27）、`00-index.md` 与 `adr/README.md`：全仓统一为「已立项、实施中、未落地前不得宣称可用」；两条最旧快照（TC-0171/0172）归档至 `development-log.md` 以满足 24 KB 预算。验证：`python3 tools/verify.py --docs-only` → **`VERIFY OK（docs-only）`**（`check_docs` 0 error、`doc_version` 0 error、`gen_ai_index` OK、`check_context_budget` ok、`gen_docs_site --check` 0 error）。**未验证面**：本卡不含实现，macOS 测试基线不变，见 §2.1。

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

- **TC-0181 / NP-12 C4 局部逃逸分析收口**（2026-12-27，双前端纯 AST 保守 may-escape，拒绝返回指向局部栈变量的 `ref(T)`/`mut ref(T)`）：C11 `src/ir/irgen.c`（`check_local_escape`，`lower_function` 入口调用）与 L2 `compiler/src/codegen_x64.mtm`（同构 `check_local_escape`，`emit_func` 入口调用）收集函数局部栈变量（含局部数组），把 `borrow`/`borrow_mut` 作用于局部变量/数组元素/结构体字段标记为局部来源，经 `let` 绑定、赋值与结构体字段赋值传播，在 `AST_RETURN` 命中时报 `cannot return a reference to a local variable`（挂 `return` 节点行号，双前端逐字一致）；参数与全局借用、局部借用函数内使用、裸指针 `address(local)` 逃逸均不受影响，不引入 borrow checker/生命周期标注/独占性检查。`tests/refs/` 扩展至 23 条（新增 2 正例 + 6 负例：直接返回局部 `borrow`/`borrow_mut`、条件分支、经局部绑定、经结构体字段、局部数组元素）：红阶段 C11 **17/23（6 failed）**、L2 **17/23（6 failed）**；绿阶段 `python tools/test.py -c refs` C11 **23/23 PASS**、L2 **23/23 PASS**；`python tools/bootstrap.py --mode l2 --no-build` **12 模块固定点一致**（`l2_stage2.exe == l2_stage3.exe` SHA-256 `88CE8633E99FD21BA5BC9AFB47A307FCE9B6CB27EFDC1E7AACB4076BB856CD35`）；抽样对照 `tests/basics/HelloWorld.mtm` `-S -c` 输出与 HEAD 逐字节一致（C11 `F7EB4BF22A93622F9A64B03504360C773B03FE816DC8CCBB3E865C2DE400B116`、L2 `2AB339DAD1C2B410967059D6053F37FDAB4A584E455898CE267E27FEC2A0555A`）；`python tools/verify.py --bootstrap` → **`VERIFY OK`**（C11 全量 **810/810 PASS, 0 Failed** Wall 92.2s；L2 全量 **618/618 PASS, 0 Failed** Wall 97.6s）。**已知边界**：不做跨函数与堆别名分析（函数调用返回值视为非本函数局部），裸指针 `address(local)` 返回仍归 ADR-0032/0033 `unsafe` 边界。

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

- **TC-0180 / ADR-0053 决策 2 放宽收口**（2026-12-27，消费 Tatum `TC-454` 回执，`#[section]` 内部点号节名双前端同步）：`src/parser.c`（`validate_section_name`）与 `compiler/src/parser.mtm`（`validate_section_name_span`）将合法节名形状放宽为 `^\.?[A-Za-z_][A-Za-z0-9_]*(\.[A-Za-z0-9_]+)*$`（保持 1–127 字节与 6 默认节名禁令，拒绝 `..` 与尾随 `.` 报 `invalid section name`）。`tests/abi/test.py` 扩展至 48 条（替换 `err/section_dotted` 为 `err/section_double_dot` / `err/section_trailing_dot`，新增 `section/dotted_code` `.text.boot`、`section/dotted_data_init` `.data.ro_after_init`、`section/dotted_bss` `.bss.stack`、`section/dotted_num_segment` `.rodata.str1.1` 四条双前端正例）：红阶段 C11 **42/48**、L2 **42/48**（6 失败）；绿阶段 C11 **48/48 PASS**、L2 **48/48 PASS**；`python tools/bootstrap.py --mode l2 --no-build` **12 模块固定点一致**（`l2_stage2.exe == l2_stage3.exe` SHA-256 `E92B248071CC834EA37D213E6FFA372AD7B1E5579A78845D16D7E0D9CBCB4060`）；`python tools/verify.py --bootstrap` → **`VERIFY OK`**（46 套件：C11 **802/802 PASS, 0 Failed** Wall 71.6s；L2 **610/610 PASS, 0 Failed** Wall 73.5s）。已删除消费完成的来单 `.ai/inbox/2026-12-27-tatum-dotted-section-names-reply.md`。

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

- **TC-0179 / ADR-0053 S3 收口**（2026-12-27，L2 自举前端同步 `extern "<abi>"`，`NP-06` 闭环）：L2（`compiler/src/ast.mtm`、`parser.mtm`、`codegen_x64.mtm`）落地标签语法/语义（未知 ABI、带标签声明/定义、带标签定义源名导出、`private`/`package` 拒绝、同签名 ABI 冲突、非默认 ABI 取址拒绝、8086-rom 拒绝）、模块级显式默认 ABI 配置 `g_default_abi`（本轮取 Win64，模型 C，ADR-0053 决策 11）与双 ABI 发射（被调侧 SysV 参数读取/返回、调用点 SysV 实参落位与无影子空间 16 字节对齐溢出、Win64 调用方调 SysV 被调方保存/恢复 `RDI`/`RSI`/`XMM6`–`XMM15`、`i128`/聚合/`sret`/`#[naked]` 组合），`tests/abi/` 去掉 S2 用例的 L2 跳过（19 条参与 L2 计数；`extern_abi/c_export_module` 断言按 S1 `export_name/module_prefix_bypass` 既有双前端写法接受 L2 单单元 `EXTERN` 形态，已登记）；红阶段 L2 **24/43（19 失败）**、C11 43/43；绿阶段 C11 **43/43 PASS**、L2 **43/43 PASS**；L2 全量 `python tools/test.py --compiler bootstrap/l2_stage3.exe` **605/605 PASS, 0 Failed**（Wall 72.9s）；C11 全量 `python tools/test.py` **797/797 PASS, 0 Failed**（Wall 94.3s）；`python tools/bootstrap.py --mode l2` **12 模块二进制固定点一致**（`l2_stage2.exe == l2_stage3.exe`，SHA-256 `4933631177E75A65680C9CB2DEB9C23548BBEEBC85E91798A2A1AF52A28DD08C`）；`python tools/verify.py --bootstrap` → **`VERIFY OK`**（退出码 0；L2 全量 605/605 Wall 104.8s）；无标签抽样对照：7 个既有无标签 `tests/` 程序 `-S` 输出与 HEAD 版 L2 编译器逐字节一致（含 `tests/basics/HelloWorld.mtm` `2AB339DAD1C2B410967059D6053F37FDAB4A584E455898CE267E27FEC2A0555A`）；**未验证面**：Linux/GCC 互操作夹具（Windows 宿主跳过，L2 不宣称）；L2 Linux 目标下 `"C"`/`DEFAULT` 仍为 Win64（ADR-0053 决策 11 已登记偏差，L2 Linux 原生 SysV 默认另立切片）。

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

- **TC-0178 / ADR-0053 S2 收口**（2026-12-27，C11 `extern "<abi>"` 显式调用约定）：C11（`src/ast.{h,c}`、`src/parser.c`、`src/module.c`、`src/codegen.c`、`src/ir/{ir.h,irgen.h,irgen.c}`、`src/backend/{backend.h,backend.c,backend_masm.c,backend_gas.c,backend_8086.c,x64_ir.c}`）落地`extern "C"|"win64"|"sysv64"|"efiapi"` 声明/定义、带标签定义源名导出、非默认 ABI 取址拒绝、冲突 ABI 诊断、8086-rom 拒绝与 `BackendAbi`（`backend_abi_win64`/`backend_abi_sysv`）方言/调用约定两维拆分；跨 ABI 直接调用点 Win64→SysV 保存/恢复 `RDI`/`RSI`/`XMM6`–`XMM15`，SysV→Win64 由 Win64 路径分配影子空间；`tests/abi/test.py` 扩展至 43 条（S2 11 正例 + 8 负例 + Linux 互操作夹具 1 条；L2 下 S2 用例显式 `[SKIP]` 不计数）。红阶段 C11 **24/43（19 失败）**、L2 **24/24**（S2 跳过）；绿阶段 C11 **43/43 PASS**、L2 **24/24 PASS**；`python tools/verify.py` → **`VERIFY OK`**（C11 全量 **797/797 PASS, 0 Failed**，Wall 83.1s）；`tests/basics/HelloWorld.mtm` `-S` 输出改动前后 SHA-256 一致 `F7EB4BF22A93622F9A64B03504360C773B03FE816DC8CCBB3E865C2DE400B116`；**未验证面**：`extern_abi/linux_interop_fixture`（`tests/abi/linux_fixtures/` 与 GCC 互操作）在 Windows 宿主跳过，待 Linux 宿主复验；L2 自举前端尚未同步 `extern "<abi>"`（属 S3 另卡），`tests/abi/` L2 仅原 24 条。

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

**TC-0177 / ADR-0053 S1 收口**（2026-12-27，`#[export_name]` 与 `#[section]` 双前端同步）：C11（`src/ast.{h,c}`、`src/parser.c`、`src/module.c`、`src/ir/{ir.h,ir.c,irgen.c}`、`src/backend/{backend.h,backend_masm.c,backend_gas.c,backend_8086.c,x64_ir.c}`）与 L2（`compiler/src/{ast,parser,codegen_x64,main}.mtm`）双前端锁步落地 `#[export_name("SYM")]`（绕过模块前缀与方言 mangle 并始终公开导出）与 `#[section("NAME")]`（按代码/已初始化数据/BSS 发射 Tatum `section NAME(...)` 并在默认节与自定义节间无副作用切换），语义阶段完成名称形状/默认节/内部点号/重复属性/错挂目标/`private`/`package` 冲突/节用途混用/重复导出符号（同模块与跨模块）及 8086-rom 拒绝诊断。新增 `tests/abi/`（24 条：7 正例 + 17 负例）：红阶段 C11 **0/24**、L2 **0/24**；绿阶段 C11 **24/24 PASS**、L2 **24/24 PASS**；抽样对照 `tests/basics/HelloWorld.mtm` `-S` 输出 SHA-256 改动前后逐字节一致（C11 `F7EB4BF22A93622F9A64B03504360C773B03FE816DC8CCBB3E865C2DE400B116`、L2 `2AB339DAD1C2B410967059D6053F37FDAB4A584E455898CE267E27FEC2A0555A`）；`python tools/bootstrap.py --mode l2 --no-build` **12 模块固定点一致**（`l2_stage2.exe == l2_stage3.exe` SHA-256 `07FFE74BD23A74E16FF080850612671763B1DA975869475788F5294FF6FBCB67`）；`python tools/verify.py --bootstrap` → **`VERIFY OK`**（46 套件，C11 **778/778 PASS, 0 Failed**，Wall 90.8s；L2 **586/586 PASS, 0 Failed**，Wall 96.2s）。

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

**TC-0176 / BUG-073 收口**（2026-12-27，`L2 驱动过渡汇编残留`）：`compiler/src/main.mtm` 的 `target_8086` 与 `g_target_freestanding` 在 `mode == 2 && clen == 0`（`-o` 且无显式 `-c`）时调用 `ensure_tmp_work_dir(out_dir_ptr, out_dir_len)`，把过渡汇编路径构造到 `<work_dir>\rom8086.asm` / `<work_dir>\freestanding.asm`，由 `main()` 收尾的 `cleanup_tmp_work_dir` 在任何退出路径清理；freestanding 的工作目录创建提前到 `compile_one_unit_mod` 之前；显式 `-c`、`-S`（含默认派生）与 mode 0 路径不变。`tests/l2_tmp_isolation/test.py` 把 `freestanding_no_asm_left`、`rom8086_no_asm_left` 放开为双前端共用（L2 **6/8 → 8/8**，跳过项仅剩 3 条 C11 专属）。红阶段 L2 **6/8**（两条失败：源目录出现 `prog.asm`）；绿阶段 C11 **11/11 PASS**、L2 **8/8 PASS**；`python tools/bootstrap.py --mode l2 --no-build` **12 模块固定点一致**（`l2_stage2.exe == l2_stage3.exe` SHA-256 `48CEEBA479D4CA0445658336B61850DD1BAD92F7EF1DE1910EE3695DDD5563E3`）；手工探测 L2 `--target=x64-freestanding -c keep.asm -o prog.obj` 与 `--target=8086-rom -c keep86.asm -o prog.bin` 源目录不变、显式汇编保留。`python tools/verify.py --bootstrap` → `VERIFY OK`（C11 **754/754**，L2 **562/562**）。

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

**TC-0175 / BUG-072 收口**（2026-12-27，`tests/compiler_pkg 两处固定点比对空断言`）：`tests/compiler_pkg/test.ps1` 新增 `Test-FixedPointExe`（先 `Test-Path` 两份可执行文件，缺失即失败；再取 SHA-256，任一为空即失败；不等即失败，失败消息带两份哈希），`self_compile_fixed_point` 与 `manifest_self_build` 两处改用该函数，移除对已不存在 `<exe>_<i>.asm` 的哈希循环与对应清理循环，保留 stage3 编译并运行 `HelloWorld` 的步骤。失败注入（抽取脚本内真实函数执行）：同文件 → `Ok=true`；`build/matumc.exe` vs `bootstrap/l2_stage3.exe` → `Ok=false`（`fixed-point exe mismatch`）；缺失路径 → `Ok=false`（`fixed-point exe missing`）。绿：`python tools/test.py -c compiler_pkg` **20/20 PASS**（Wall 77.0s）；`python tools/verify.py --bootstrap` → `VERIFY OK`。

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

- **TC-0174 / BUG-071 收口**（2026-12-27，`中间汇编由平台层统一管理，ADR-0052`）：`src/platform/platform.h` 新增 `PlatformBuildKind`（`PLAT_BUILD_EXE` / `PLAT_BUILD_OBJ` / `PLAT_BUILD_OBJ_WIN64` / `PLAT_BUILD_KEX` / `PLAT_BUILD_ROM_BIN`）与 `platform_build_from_asm`；Windows `win_masm.c` 抽出 `run_assemble_link`（工作目录内汇编+链接）并实现 `masm_build_from_asm`（汇编文本写进输出目录下 `.matum_masm_<pid>_<tick>\unit_0.asm`，所有退出路径 `remove_work_dir`），`platform_win.c` 分派 ROM；`rom8086.c` 新增 `rom8086_build_from_asm`（文本落输出镜像旁 `.matum-<pid>-<tick>.asm`，成败都删除）；Linux `linux_asm.c` / `platform_linux.c` 同步实现（临时文件 `/tmp/matum_<pid>_0.s`，未在本机实跑）；`src/main.c` 只在 `-S` 且未给 `-c` 时派生默认 `.asm`，显式 `-c` 仍走文件接口并保留产物，其余模式把汇编文本交平台层——默认编译（不带 `-o`）与 `-o` 到别处都不再在源文件旁留下 `<输入>.asm`。测试：`tests/l2_tmp_isolation/test.py` 新增 7 条（`single_no_asm_beside_source`、`failed_build_no_asm_left`、`default_build_no_asm_left`、`explicit_S_default_asm_preserved`、`freestanding_no_asm_left`、`rom8086_no_asm_left`、`kex_no_asm_left`），红阶段 C11 **6/11**（5 条失败：源目录多出 `<名>.asm`）、L2 **6/6**（后 5 条为 C11 专属并跳过）；绿阶段 C11 **11/11 PASS**、L2 **6/6 PASS**。`tests/rom8086/test.py` 的 `compile_rom` 改为显式 `-c <asm> -o <bin>`（用户确认扩白名单；原断言全部保留），`rom8086` **16/16 PASS**。一次 C11 全量前后对比 `tests/`（不含 `_test_tmp`）`.asm` 集合：**183 → 183，新增 0**；C11 全量 **754/754 PASS, 0 Failed**（Wall 128.3s）；L2 全量 **560/560 PASS, 0 Failed**（Wall 78.8s）。另实测（未入库）链接失败路径（输出路径被目录占用）工作目录被清干净、`--object-format=win64` / `--user-program` 默认产出 `.obj` 且源目录不变。新登记 `BUG-073`（`Open`）：L2 驱动在 `--target=x64-freestanding` 与 `--target=8086-rom` 的 `-o` 模式下仍把过渡 `.asm` 写在输入源文件旁（与 ADR-0052 决策 5「两前端一致」不符，待开卡）。

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

- **TC-0173 / BUG-070 收口**（2026-12-27，`C11 manifest 多单元包的跨单元 #[panic_handler]`）：`src/module.c` 的 `clone_extern_from_func` 在为其它单元可见函数生成 extern 签名声明时补拷 `is_panic_handler` 与 `is_unsafe`（后者不可省：导入单元会对该克隆做 `unsafe` 校验）。新增 `tests/panic/pkg_handler/`（manifest 双模块包，处理器在非入口单元）与自定义检查 `panic/pkg_handler`；改前 C11 **15/16**（`panic/pkg_handler` 失败：实际输出 `go` / `panic: pkg`，回落到 hosted 默认行为）、L2 **15/15**；改后 C11 **16/16**、L2 **15/15**。L2 前端未改动。收口门禁：`python tools/verify.py --bootstrap` 退出码 0，`VERIFY OK`；C11 全量 **747/747 PASS, 0 Failed**（Wall 87.0s）；L2 全量 **558/558 PASS, 0 Failed**（Wall 78.1s）。

**TC-0172 / ADR-0051 收口**（2026-12-27，`panic` 内建与 `#[panic_handler]`）：C11（`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/ir.h`、`src/ir/irgen.c`、`src/backend/x64_ir.c`、`src/backend/backend_8086.c`）与 L2（`compiler/src/ast.mtm`、`parser.mtm`、`codegen_x64.mtm`、`main.mtm`）双前端锁步落地 `#[panic_handler]` 属性（独立 AST 字段、按函数符号归并的唯一性与签名校验）与 `panic(msg: String)` 内建（新增平台无关内建 `IRI_PANIC_DEFAULT` / `IRI_TRAP`：hosted 默认向 stderr 打印 `panic: <msg>` 并以退出码 101 终止，用户处理器优先，freestanding 缺处理器诊断，8086-rom 拒绝，Atalanta 静态用户程序以 `sys_exit(101)` 终止）。新增 `tests/panic/`（运行器原生 12 条 + 自定义检查 3 条）：红阶段 C11 **0/11**、L2 **0/11**；绿阶段 C11 **15/15**、L2 **14/14**（`--user-program` 为 C11 驱动选项，L2 不参与该条）。`python tools/bootstrap.py --mode l2` **12 模块二进制固定点一致**（`l2_stage2.exe == l2_stage3.exe`）；C11 全量 **746/746 PASS, 0 Failed**（Wall 85.9s）；L2 全量 **557/557 PASS, 0 Failed**（Wall 93.3s）；`python tools/verify.py --bootstrap` 退出码 0，`VERIFY OK`。新登记 `BUG-070`（`Open`）：C11 manifest 多单元包路径下跨单元的 `#[panic_handler]` 对其它单元不可见（`src/module.c` 的 `clone_extern_from_func` 不携带属性），同形程序 L2 行为正确。收口时另登记 `BUG-071`（`Open`，非本卡引入）：C11 驱动 `-o` 模式把汇编产物写在输入源文件旁，测试套件目录持续累积被忽略的 `.asm`。

（归档自 `status.md`，原定稿于 2026-12-27；版本快照）

**TC-0171 / BUG-069 收口**（2026-12-26，`L2 跨调用暂存的栈相位`）：`compiler/src/codegen_x64.mtm` 把跨调用存活的 8 字节 `push` 统一改为 **16 字节相位槽**（8 字节值 + 8 字节填充，填充置于值下方，`[rsp]` 读法与 `pop` 序列不变），覆盖普通调用实参（sret 指针、方法接收者、128 位实参）、类构造实参、枚举构造 5 处、指针算术 2 处、`volatile_write`、`atomic_store`/`atomic_fetch_add`/`atomic_exchange`、赋值族 4 处共 19 处；实参区由 8 字节/槽改为 16 字节/槽（槽 j 的值在 `[rsp + 16*(ac-1-j)]`），`ac>4` 栈参路径改为 `sub rsp, 32 + stack_area` 后搬运栈参。新增 `tests/stack_phase/`（1 条，9 类路径探针）：改前 C11 **1/1** 而 L2 **0/1**（9 条路径相位读到 `0`），改后双前端 **1/1 PASS**；`python tools/bootstrap.py --mode l2` **12 模块二进制固定点一致**（`l2_stage2.exe == l2_stage3.exe`，SHA-256 `7BEC26A81344717917CC99B40DFE81352E49F98ED9B0B991022F933817CA441F`）；L2 全量默认并发 **543/543 PASS, 0 Failed**（Wall 82.3s）；C11 全量 **731/731 PASS, 0 Failed**（Wall 77.9s）；`python tools/verify.py --bootstrap` 退出码 0，`VERIFY OK`。

TC-0165（2026-12-26T12:21+08:00）修复 L2 BUG-066（NP-03）：`compiler/src/codegen_x64.mtm` 的 `expr_agg_ref` 补 `AST_FIELD` 链分支，支持 `module::Enum::VARIANT`（如 `core::AllocError::OUT_OF_MEMORY`）作为带负载枚举构造实参。实测：`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 退出码 0、L2 12 模块 `l2_stage2.asm == l2_stage3.asm` 固定点一致；L2 `allocator` **17/17**（退出码 0，`test_alloc_layer_vec` 转绿）；L2 全量 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` **513/554**（Failed **41**，较基线 42 条消除 `allocator/test_alloc_layer_vec` 且新增 0，剩余 41 条均为驱动层既有缺口）；C11 `.\verify.ps1` **693/693**（0 失败，`VERIFY OK`，退出码 0，耗时 4m26s）。

NP-01（2026-12-26T11:22:25+08:00）消费 `tatum@6522c142`（BUG-064）回执：`tests/extern_let/` 正例汇编从临时 `ml64` 切回 `tatum --syntax=masm -f win64`，并内置 COFF64 长符号名 `Zeros=0 + Offset` 自检以选中含修复的本地二进制（实测选中 `tatum/build/debug/bin/tatum.exe`；本机 `tatum/build/release/bin/tatum.exe` 仍为 2026-12-24 旧构建，未重建）；删除 `.ai/inbox/TATUM-BUG064-coff64-long-symbol-name-fixed.md`，同步 `ADR-0050` → Accepted、`BUG-046` → Fixed。`extern_let` 套件 C11 与 L2 双前端均 **14/14**（日志确认经 `tatum` 汇编）；`bootstrap.ps1 -NoClean -Toolchain tatum -Mode all` 退出码 0、L1 `stage1.asm == stage2.asm` 与 L2 12 模块 `l2_stage2.asm == l2_stage3.asm` 固定点一致；C11 `test.ps1 -NoReport` **693/693**（0 失败，退出码 0）；L2 全量 `test.ps1 -Compiler bootstrap/l2_stage3.exe -NoReport` **512/554**（Failed **42**，失败分布与基线一致：outpath 15、freestanding 8、libpath 7、registry 7、lockfile 2、manifest 2、allocator 1）。改动在工作区（未 commit）。

TC-0163（2026-12-25）修复 L2 BUG-065（FR-27 / NFR-05）：去掉 `register_struct` 的 128 字段硬上限，
`StructReg` 字段池（`sr.fld_*`）与名字池（`sr.names`）改为倍增 `realloc` 动态扩容，OOM 走统一诊断并回滚。
新建 2 条回归用例（由 `tests/limits/gen_scale.py` 生成）：`limits/test_struct_many_fields`（300 字段 + `layout(auto)` 140 交错字段）
与 `limits/test_field_pool_growth`（12×1500=18000 字段跨 16384 池边界且名字总量超 262144）。
TDD 红阶段（实现前）：`limits` C11 **7/7**、L2 **5/7**（L2 两条新用例 exit=0 但输出错误，如 `size_of` 算成 512）。
绿阶段：`limits` 双前端均 **7/7**；`bootstrap.ps1 -NoClean -Mode l2` 退出码 0、12 模块固定点一致；
L2 全量 **512/554**（Failed **42**），失败名集合与基线 42 条比对**新增 0、消失 0**；
C11 `verify.ps1` 实测 **693/693**（0 失败，`limits` 7/7，`VERIFY OK`，退出码 0）。改动收口时在工作区（未 commit）。

TC-0162（2026-12-25）落地 ADR-0047 `extern let` S1+S4 双前端同卡（FR-35）：C11 与 L2 支持顶层 `[export|public] extern let name: type;`
（仅顶层、显式类型、无初值、原始链接名不改名、同类型幂等去重、类型冲突/定义性 `let` 同名冲突诊断、`unsafe` 外读/写/`address()` 报错、
后端按需 `EXTERN`、8086-rom 显式拒绝）。新建 `tests/extern_let/` 套件（5 正例 + 9 负例，正例以 `ml64` 汇编 `-S` 输出并与外部数据定义
`.obj` 真实链接为最小 PE 运行断言退出码与 `EXTERN` 宽度）。红阶段（实现前）C11 与 L2 `extern_let` 均 **1/14**（各 13 条新用例失败）；
绿阶段 C11 `extern_let` 双前端均 **14/14**，C11 `verify.ps1`实测 **691/691**（0 失败，`VERIFY OK`，退出码 0）。
`bootstrap.ps1 -NoClean -Mode l2`退出码 0，12 模块固定点一致。L2 全量 `test.ps1 -Compiler bootstrap/l2_stage3.exe -NoReport`
实测 **510/552**（Failed **42**），提取失败名集合与基线 42 条（`l2_baseline42_clean.txt`）比对：**新增 0、消失 0**。
契约批提交 `9c93feb`，实现批见 `.ai/sessions/SESSION-20261225-28.md`。

TC-0161（2026-12-25）落地计划 T0③ 并批准 ADR-0047：C11 与 L2 双前端新增 `#[packed]`（`#[layout(packed)]` 等价简写）与
`#[align(N)]`（N ∈ {1,2,4,8,16}，字段偏移不变、`total_align = max(基础对齐, N)`、`size_of` 按 `total_align` 补齐），C11 裸 struct
`LAYOUT_DEFAULT` 字段对齐统一到与 `LAYOUT_C` 一致并保留 min `size_of=8`（修复 BUG-061，L2 mode 0 不变），x86-64 局部栈槽、
全局 `.data`/BSS 符号标签前对齐伪指令（ml64 `ALIGN n`、tatum `align n`/`ALIGN n`）保证变量真实地址 `% align_of(T) == 0`（修复 BUG-062）。
顺带修复 `address(struct_arr[i])`/`borrow*` 的 `ELEM_ADDR` 步长原用 `type_size(TYPE_STRUCT)`（登记为 BUG-063）。`extern let` 本卡只把
ADR-0047 转 Accepted 并冻结 S1+S4 同卡契约（FR-35），代码归后续 TC-0162 实现。布局套件新增 1 正例 `layout/packed_align` 与 7 负例
（`err_align_bad_n/zero/large/nonint/on_func/on_enum`、`err_packed_on_func`）：红阶段改源码前 C11 与 L2 `layout` 均 **5/13**（8 条新用例全红、
5 条既有全过）；绿阶段 C11 与 L2 `layout` 均 **13/13**。`.\verify.ps1` C11 全量实测 **677/677**（0 失败，`VERIFY OK`，退出码 0，无既有断言被修改）。
`.\bootstrap.ps1 -NoClean -Mode l2` 退出码 0，12 模块 `l2_stage2.asm == l2_stage3.asm` SHA256 固定点一致。L2 全量
`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 实测 **496/538**（Failed **42**），提取失败名集合与基线 42 条（`l2_baseline42_clean.txt`）
比对：**新增 0、消失 0**（净增 8 条全部为新用例通过）。契约冻结批提交 `e6c3d9c`，实现批提交见 `.ai/sessions/SESSION-20261225-27.md`。

TC-0160（2026-12-25 21:15 前后）落地计划 T0②：`src/lib/core.mtm` 新增零堆 `Option(T)`（`Some(T)`/`None`）与参数化别名
`type Slice(T) = struct { data: pointer(T); length: usize; };`，与 `core.memory` 非泛型字节 `Slice` 共存（无括号 `Slice`
为非泛型 struct，`Slice(T)` 为泛型实例，不同名义类型），并补齐 L2 嵌套泛型实例作类型实参（`Option(Slice(i32))`）与
`Result(Slice(u8), AllocError)` 的 `?` 传播。实施中根治三项既有编译器缺陷并记账：BUG-058（C11 `TypeAliasDef.template_struct`
借用指针随预注册临时 AST 释放悬空，改 identity 深拷贝并释放）、BUG-059（C11 预置枚举后缀名 `core__Option` 遮蔽根模块本地同名
`enum Option`，加 `pre_registered` 占位标记使真实本地精确条目优先）、BUG-060（L2 泛型 struct 指针字段单态化漏改 `elem_tok`
导致点穿按 8 字节读写/缩放，替换时同步更新 `elem_tok`）。测试：2 正例（`memory/test_core_option`、`memory/test_core_slice`）
与 2 负例（`generics/err_slice_arg_count`、`generics/err_slice_nominal_mismatch`），并扩展 `freestanding/core_utf8_no_heap`
断言 `Option` / `Slice(T)` / `Result(Slice(u8), AllocError)` 裸机零堆引用。红阶段 C11 与 L2 `memory` 均 **13/15**、
`generics` 均 **49/51**（4 条新用例全红、既有全绿）；绿阶段 C11 `memory` **15/15**、`generics` **51/51**、`datatypes`
**40/40**、`allocator` **17/17**、`freestanding` **28/28**；L2 `memory` **15/15**、`generics` **51/51**、`datatypes`
**40/40**、`compiler_pkg` **20/20**、`allocator` **16/17**（唯一失败 `test_alloc_layer_vec` 为基线既有）。`.\bootstrap.ps1 -NoClean -Mode l2`
退出码 0，12 模块 `l2_stage2.asm == l2_stage3.asm` SHA256 固定点一致。L2 全量 `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport`
在无并发编辑/无文件锁干扰下实测 **488/530**（Failed **42**，分布：`outpath` 15、`freestanding` 8、`libpath` 7、`registry` 7、
`lockfile` 2、`manifest` 2、`allocator` 1）；与改前基线失败集合比对新增 **0**、消失 **0**（`484/526` → `488/530`，净增 4 条
全部为新用例通过）。`.\verify.ps1` 判定标准：四门禁全绿且退出码 0（本卡最终实测退出码见会话交接）。

TC-0159（2026-12-25）修复 BUG-057：L2 自举前端 `compiler/src/codegen_x64.mtm` 带负载枚举按值传参对齐
struct 的 Win64「传源地址 + 入口整块复制」契约——新增 `emit_enum_value_addr` 把实参位置的枚举构造
（含 `Enum::Empty` 无负载变体）物化到零化后的栈槽并传源地址、非构造实参经 `emit_lvalue_addr` 取地址
（函数返回枚举走 sret 槽地址），配合 `fn_param_enum_idx` 识别形参期望枚举类型；`emit_func` 形参落槽对
`en_total_size > 4` 的枚举参数复用 `__matum_mem_copy` 从源地址整块复制（tagless 枚举保持标量路径）；并修正
`emit_enum_payload_arg` 对整数字面量/负号字面量负载的多余 `movsxd` 截断（`enum_arg_is_int_lit`），消除大整数
字面量（如 `10000000000`）被按默认 `TY_I32` 截成低 32 位的问题。测试：`datatypes/test_payload_enum_by_value_direct`
去掉 `SkipCompiler = "l2_stage3"` 转双前端，新增双前端 `tests/datatypes/test_payload_enum_by_value_agg.mtm`
（覆盖转发、负宽字面量 `-10000000000`、无负载变体、按值参数改写隔离、结构体负载嵌套调用与 9 参数寄存器/栈溢出混排，
期望 `10000000001/-10000000000/-4/243/240/7/33/101/44/8453`）。改前基线 `datatypes` C11 **39/39**、L2 **38/38**
（1 条跳过）；红阶段 C11 `datatypes` **40/40**、L2 `datatypes` **38/40**（两条目标用例 exit=1）；绿阶段 C11 与 L2
`datatypes` 均 **40/40**、`generics` 均 **49/49**（含既有枚举/match/`?` 负例保护）。`.\bootstrap.ps1 -NoClean -Mode l2`
退出码 0，`l2_stage2.asm[0..11] == l2_stage3.asm[0..11]` 12 模块 SHA256 固定点一致。L2 全量
`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 实测 **484/526**（Failed 42，为 `outpath` 15、
`freestanding` 8、`registry` 7、`libpath` 7、`lockfile` 2、`manifest` 2、`allocator` 1）；用脚本同时解析
`... FAIL` 与 Python 子脚本 `[FAIL] <name>` 两种格式提取失败测试名集合，与改前基线 **482/524**（Failed 42）
的失败集合比对：新增失败 **0**、消失失败 **0**，基线失败的 42 条逐条相同（多出的 2 条 Pass 即放开跳过与新增的
两条 `datatypes` 用例）。全量 `.\verify.ps1` 实测 **665/665**、`VERIFY OK`、退出码 0（`check_docs`
0 error / 0 warning、`doc_version` 0 error（89 份）、`docs_site` 0 error（92 页））。基线提交 `739671a`
（BUG-055 已提交），本轮工作区未提交。

TC-0158（2026-12-25）修复 BUG-055：L2 自举前端 `compiler/src/codegen_x64.mtm` `expr_type_tag` 的
`AST_UNARY` 分支补 `dereference` 点穿基础类型标签推断（`expr_ptr_depth` 大于 1 时仍为指针标签，否则返回
`expr_base_type_tag`），消除把操作数指针标签（`TY_PTR`）误作解引用结果类型导致的 `match` 臂误报
`match arm type mismatch: expected 'pointer', got 'i32'`。新增双前端用例
`tests/memory/test_deref_match_arm.mtm`（注册于 `tests/memory/test.ps1`，覆盖聚合绑定字段解引用、
指针算术解引用、高位字节值 228、边界空切片、越界 Err 路径与普通局部字段解引用，期望输出
`65/66/131/228/0/-42/67`）。红阶段 C11 `memory` **13/13**、L2 `memory` **12/13**（仅新用例失败）；
绿阶段 C11 与 L2 `memory` 均 **13/13**、`generics` 均 **49/49**（含 `err_match_arm_type` 负例）；
`.\bootstrap.ps1 -NoClean -Mode l2` 退出码 0，12 模块 `l2_stage2.asm == l2_stage3.asm` SHA256 固定点一致；
`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` 实测 **482/524**（42 failed 均为 L2 驱动层既有失败：
`allocator` 1、`freestanding` 8、`libpath` 7、`lockfile` 2、`manifest` 2、`outpath` 15、`registry` 7，
与改前同口径基线 42 条逐条相同，无新增失败）。全量 `.\verify.ps1` 实测 **664/664**、`VERIFY OK`、
退出码 0（`check_docs`/`doc_version`/`docs_site` 均 0 error，`doc_version` 比对 89 份、站点 92 页）。
基线提交 `8df5aa9`，工作区未提交。

TC-0157（2026-12-25）修复 BUG-054：C11 带负载枚举按值作函数参数只传判别位丢负载。`src/ir/irgen.c`
`build_call_args` 对带负载枚举形参改用 `IR_ARG_STRUCT` 传源地址（变体构造经
`emit_enum_variant_construct` 物化到隐藏命名槽，其余经 `lower_struct_base`；`pass_type` 保留
`TYPE_ENUM` 供 SysV 按枚举分类），tagless 枚举仍走标量路径；`src/backend/x64_ir.c` 原
`param_is_struct_value` 改为 `param_is_aggregate_value` 纳入带负载枚举，Win64 `emit_params`
复制尺寸改用 `type_size_named`。新增 `datatypes/test_payload_enum_by_value`、
`test_payload_enum_by_value_spill`（双前端）与 `test_payload_enum_by_value_direct`（C11 定向，
因 L2 实参位置缺口 BUG-057 带 `SkipCompiler = "l2_stage3"`）。红阶段 C11 `datatypes` 36/38
（新增前两条失败），L2 对照 38/38；绿阶段 C11 `datatypes` **39/39**、L2 `datatypes` **38/38**
（另 1 条 SKIP）；全量 `.\verify.ps1` **663/663**（`check_docs`/`doc_version`/`docs_site` 均 0 error，
`doc_version` 比对 89 份、站点 92 页）；`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0，L1
`stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047` 未变）、L2 12 模块固定点一致。BUG-054 置
`Fixed`；新发现 L2 实参位置枚举构造/函数结果传参及宽/聚合负载按值传参缺口记为 BUG-057（`Open`）。
Linux SysV 聚合传参分支代码路径与结构体复用一致，本机为 Windows 未实跑 Linux 二进制。
BUG-055 仍 `Open`。基线 `d3706bb`，未提交。

TC-0156（2026-12-25）修复 BUG-056：`src/main.c` 跨模块入口预注册扩展为
`pre_register_imported_types`——先递归依赖再解析当前文件，除 `enum` 外同时登记导入模块的
`struct` 声明（使根文件解析期泛型类型实参校验与实例布局能看到非预置模块结构体），并修正
import 文本扫描在注释/文件名含 `import` 子串时提前终止的问题。新增
`tests/generics/test_imported_struct_type_arg.mtm`（夹具 `imported_types_mod.mtm`：
`Result(ImportedBox, StringError)` 与 `Holder(ImportedBox)` 布局 `static_assert`、Ok/Err、
`?` 传播）与负例 `err_unknown_result_arg.mtm`。`generics` C11 与 L2 均 **49/49**
（基线 47/47）；红阶段 C11 48/49（新正例 `unknown type 'ImportedBox'`）。全量
`.\verify.ps1`：**660/660**、`VERIFY OK`、退出码 0（三项文档门禁 0 error，`doc_version`
89 份、站点 92 页）；`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0：L1
`stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047` 未变）、L2 12 模块固定点一致。
BUG-056 状态置 `Fixed`。工作区未提交（基线 `900893c`）。

TC-0155（2026-12-25）落地计划 T2「C 字符串双向兼容」：`src/lib/memory.mtm` 新增零堆
`CStr` 双向转换原语（`cstr_from_ptr` / `cstr_len` / `cstr_to_bytes` /
`cstr_from_bytes_with_nul` / `cstr_to_str` / `cstr_to_str_lossy` /
`cstr_to_str_unchecked` / `str_to_cstr_buf`），`src/lib/buffer.mtm`（预置
`alloc.buffer`）新增拥有型 `CString`（`cstring_from_str` / `cstring_free` /
`cstring_as_cstr`）。`tests/memory/test_cstr.mtm`（72 项输出）与 `test_cstring.mtm`
（17 项输出）覆盖空串、内嵌 `\0`、缓冲不足、非法 UTF-8、`U+FFFD` 有损回退、`?` 传播；
`tests/freestanding/test.py` 的 `core_utf8_no_heap` 守卫扩展 CStr 调用与零堆断言。
`.\test.ps1 -Category memory -NoReport` C11 与 L2 均 **12/12**；`freestanding` C11
**28/28**；`.\verify.ps1` 输出 **658/658**、`VERIFY OK`、退出码 0（三项文档门禁 0 error，
`doc_version` 比对 89 份、站点 92 页）；`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0：
L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047` 未变）、L2 12 模块
`l2_stage2.asm == l2_stage3.asm` 固定点一致。L2 `allocator` 16/17 与基线一致
（`test_alloc_layer_vec` 既有失败）。工作区未提交（基线 `8072e8d`）。发现既有缺陷
BUG-056（C11 `parse_type_arg_list` 不允许非预置模块结构体作泛型类型实参，Open）。

TC-0154（2026-12-25）落地 `core.memory` 零堆切片原语 `str_slice_checked`（计划 T1b）：
`src/lib/memory.mtm` 新增 `export unsafe function str_slice_checked(s: Str, start: usize,
end: usize): Result(Str, StringError)`（范围与字符边界检查、零堆），
`tests/memory/test_str_slice_checked.mtm` 改为调用库函数并扩充覆盖（ASCII/中文 3 字节/
Emoji 4 字节切片、空切片、整串、中点切分两向、`start > end` 与越界、null/空视图、
`?` 传播 Ok/Err），`tests/freestanding/test.py` 的 `core_utf8_no_heap` 守卫同步调用并
断言 `core_memory__str_slice_checked` 与零堆。`.\test.ps1 -NoReport` 输出 **656/656**、
退出码 0（`memory` 10/10；`freestanding` 28/28）；L2
`.\test.ps1 -Category memory -Compiler bootstrap\l2_stage3.exe -NoReport` **10/10**。
`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0：L1 `stage1.asm == stage2.asm`（SHA256
`14553AE1…8DD047` 未变）、L2 12 模块 `l2_stage2.asm == l2_stage3.asm` 固定点一致。
工作区未提交（基线 `20ead3f`）。

TC-0153（2026-12-25）落地聚合负载扩展（ADR-0048，计划 T0 ①）：C11 与 L2 双前端支持
带负载枚举的聚合负载构造复制、`match` 绑定/聚合臂结果与 `?` 传播。`.\verify.ps1`
输出 **656/656**、`VERIFY OK`、退出码 0（`generics` 47/47 含新增 9 条与迁移 2 条；`memory`
10/10 含 T1b 前置位 `test_str_slice_checked`；`freestanding` 28/28）。
`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0：L1 `stage1.asm == stage2.asm`（SHA256
`14553AE1…8DD047` 未变）、L2 12 模块 `l2_stage2.asm == l2_stage3.asm` 固定点一致（module 5
因 `str_eq` 内建特判变化，其余 11 个模块 SHA256 同基线）。L2 全量
`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -SkipRom8086 -NoReport` 为 **460/502**
（42 条失败与基线 `3d25acb` 的 435/477 中 42 条完全同集，均为 L2 驱动层不支持 C11 驱动
专属 CLI 选项的历史缺口，非本卡回归）。工作区未提交（基线 `3d25acb`）。发现既有缺陷
BUG-054（C11 前端带负载枚举按值传参丢负载，L2 正确，Open）。

TC-0152（2026-12-25）落地 `core.memory` 零堆 UTF-8 原语集（计划 T1a）。`.\verify.ps1`
输出 **646/646**、`VERIFY OK`、退出码 0（`memory` 9/9 含 2 条新增；`freestanding`
28/28 含新增 `core_utf8_no_heap` 无堆守卫）。`.\bootstrap.ps1 -NoClean -Mode all`
退出码 0：L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047` 未变）、L2 12 模块
`l2_stage2.asm == l2_stage3.asm` 固定点一致。工作区未提交（基线 `e6b337e`）。

TC-0141（2026-12-25）已落地 `--update-lock` 锁写入与 `--locked` / `--frozen` 只读开关
（ADR-0045 / ADR-0046）。设置 Tatum `build/release/bin` 到 PATH 后，`.\verify.ps1` 输出
**596/596**、`VERIFY OK`、退出码 0（含 `x64_os` 16/16、`lockwrite` 15/15，既有 124 条
依赖用例零改动回归）；未设该路径时 `.\test.ps1 -NoReport` 为 **580/580**（`x64_os` 条件跳过）。
`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0：L1 `stage1.asm == stage2.asm`（SHA256
`14553AE1…8DD047` 未变）、L2 12 模块 `l2_stage2.asm == l2_stage3.asm` 固定点一致。
工作区未提交（基线 `04d6c3b`）。

TC-0139（2026-12-25）已接入 `--fetch` 与 `--verify-lock` 闭包。Windows 上设置 Tatum
release/bin 到 PATH 后，`.\verify.ps1` 输出 **581/581**、`VERIFY OK`，退出码 0，
含 x64_os 16/16。此前未设置该路径的一次验证为 565/565，x64_os 跳过。
`.\bootstrap.ps1 -NoClean -Mode all` 退出码 0，L1 stage1/stage2 与 L2
stage2/stage3 汇编固定点一致。新增闭包用例仅覆盖 C11 驱动层，L2 自举前端按设计跳过。

| 项 | 值 |
| --- | --- |
| 测量时间 | `2026-12-23T23:07:15+08:00`（Linux L2 stage3 产物时间戳；默认 native `./bootstrap.sh --mode all` 运行期间生成） |
| 被测编译器 | GCC 15.2 构建的 Linux C11 stage0、L1 stage1/stage2 与 L2 stage2/stage3 |
| 工作区基线提交 | `920c799` |
| 工作区状态 | **未提交**；TC-0130 文档/自举改动与此前待处理工作均保留在工作区 |
| Linux 自举验证 | 默认 native `./bootstrap.sh --mode all` 退出码 0：L1 stage1/stage2 汇编 SHA256 均为 `562ab7a2226a055f06f83dbc2f38cac4eee1126f2d44ce5d6e20b1999d8c5e99`，L2 stage2/stage3 ELF SHA256 均为 `6b45cacea09a25ed7bd47c46ff3a0031fb7c437e4a4352f383993f253ea53cad`；`python3 tests/bootstrap_linux/test.py` 的 native 与 NASM 兼容路径均通过。未运行 Linux 全量测试或 macOS 验证 |
| TC-0129 Linux C11 目标验证（2026-12-23T23:45:03+08:00） | `cmake --build build` 成功，编译器保留 `gp32`/`gp64` 两条既有未定义静态函数声明警告；`PATH="<Tatum bin>:$PATH" MATUM_COMPILER=build/matumc python3 tests/freestanding/test_linux.py` 通过 7 项检查，含 GCC C/SysV struct、String、栈回退与类方法 self 互操作；`./bootstrap.sh --mode l1` 退出码 0，L1 stage1/stage2 SHA256 均为 `562ab7a2226a055f06f83dbc2f38cac4eee1126f2d44ce5d6e20b1999d8c5e99`。extern struct 按值返回仍不支持；未运行 Linux 全量语言套件或 macOS |
| Windows 全量测试（最近一次） | `.\test.ps1 -NoReport`：**500/500**（2026-12-24）；全部用例绿，含 allocator 17/17、memory 6/6 等定向套件 |
| TC-0131 S4 部分迁移（2026-12-24） | CMake build 与 Linux L1 固定点通过；`core.mtm` 新增 `AllocError`/`StringError`，`alloc.mtm` 使用 `Result(pointer(byte), core::AllocError)`，`utf8_validate_result` 新 API通过；定向 allocator 正例 9/9、负例 8/8，memory 新用例与现有 views 用例通过。全量测试与 L2 双前端全量未跑，旧 API 全库迁移未完成 |
| TC-0131 收尾复核（2026-12-24） | 文档门禁、版本锁与站点检查均通过；定向 allocator/memory 6 例通过；`./bootstrap.sh --mode l1` stage1/stage2 SHA256 均为 `562ab7a2226a055f06f83dbc2f38cac4eee1126f2d44ce5d6e20b1999d8c5e99`；未运行全量测试或 L2 固定点 |
| TC-0131 续接验证（2026-12-24） | `./bootstrap.sh --mode l2` 与 `python3 tests/bootstrap_linux/test.py` 串行通过；L2 stage2/stage3 ELF64 SHA256 均为 `6b45cacea09a25ed7bd47c46ff3a0031fb7c437e4a4352f383993f253ea53cad`；脚本未保留可复用 l2_stage3，因此本轮未用该二进制跑定向套件。并行运行过的集成失败为产物竞争已串行消除；未运行全量语言套件 |
| TC-0131 收口复核（2026-12-24，L2 双前端定向复验） | 用持久 `bootstrap/l2_s3/l2_stage3` 复验跨模块 `core::Result` 单文件正例：`./bootstrap/l2_s3/l2_stage3 -L src/lib -S /tmp/o.s tests/allocator/test_core_result.mtm` 报 `error: match requires an enum variable`，本文件内定义的泛型 enum 可正常构造/match——登记 BUG-041（L2 自举前端跨模块泛型 enum 实例化缺口，C11 侧 BUG-039/040 的 L2 对应缺口）。`test_strbuf`/`test_bytebuffer` 段错误经基线 `c31747b` 验证为上游既有缺陷，登记 BUG-042。两项均不属 TC-0131 stdlib 迁移范围，TC-0131 保持 Confirmed，建议 TC-0132 收口 BUG-041 |
| TC-0131 全量收口（2026-12-24） | 旧 `memory`/`buffer` API 全库迁移完成；修复初始化可写全局被误发到只读 `.const` 段导致的运行时访问违例（新增 `emit_data_section` 后端接口改发 `.data`）；BUG-039/040/041/042 均转 Fixed（0 Open）；提交 `278d2cb`；L2 双前端固定点 `39602da0…` 一致 |
| TC-0132 T-16 ④ 三层标准库命名空间分离（2026-12-24） | 切片 2 完成（sys→std.sys、stdio_intrinsics→std.stdio_intrinsics、fileio→std.fileio、jsonc→alloc.jsonc）；切片 3 完成（matumc.mtm/matumc_linux.mtm `module core;`→`module matumc;`，消除与 core.mtm 占位冲突）；**切片 1 完成（D4 阻塞解除）**：按候选 B 改造 C11 预置加载——`read_stdio_pair` 返回 6 个独立文件路径，`main.c` 逐文件解析，经 `module_load_program_with_prelude()` 按文件加载为独立预置模块（`is_prelude` 免符号修饰/可见性门禁，`emit_order` 保持原串联顺序），与 L2 `maybe_add_prelude` 对齐；7 个匿名文件补齐 `core.memory`/`core.bytebuffer`/`alloc.buffer`/`std.stdio`/`std.stdio_linux`/`std.stdio_win`/`std.fileio_intrinsics`，13 个 `src/lib/*.mtm` 均无匿名模块，新增 `modules/stdlib_module_declarations` 回归断言。`.\test.ps1 -NoReport` **501/501**；`.\bootstrap.ps1 -NoClean -Mode all` L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047`，与基线逐字节一致）、L2 12 模块固定点一致；文档门禁通过。切片 4（memory L1 堆原语拆分）列为可选遗留待评审，不纳入本卡（D2 收口结论）。本卡 Done（2026-12-24T13:55:22+08:00；切片 1 提交 `0d6653e`） |
| TC-0133 memory.mtm L1 堆原语拆分（2026-12-24T14:07:20+08:00） | 新增 `src/lib/alloc_heap.mtm`（`module alloc.heap;`）承接 `extern malloc/realloc/free` 与 `alloc`/`dealloc`；`core.memory` 只留 L2/L3 与 usize 溢出助手（FR-33 / ADR-0030「core 无堆」）；`buffer.mtm` 显式 `import "alloc_heap";`，C11 预置 6→7、L2 `maybe_add_prelude` 同步，`module.c` 对 ADR-0027 堆钩子 extern 放行可见性门禁。红阶段 `.\test.ps1 -Category modules -NoReport` 22/24（2 failed）；补强 `freestanding/core_memory_no_heap_refs`（仅用 `core.memory` 视图的 freestanding 产物含 `EXTERN memcpy:PROC` 且零 `malloc`/`realloc`/`free`）；绿阶段 `.\test.ps1 -NoReport` **503/503**；`.\bootstrap.ps1 -NoClean -Mode all` L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047`）、L2 12 模块固定点一致；文档门禁全 0 error。本卡 Done |
| TC-0134 T-16 ④ 分层编译门禁（2026-12-24T14:31:35+08:00） | 落地 ADR-0030 决策 5：`--target=x64-freestanding` 按被导入文件/主输入的 `module` 声明判定层归属，拒绝 `std` / `std.*`，诊断 `std layer module '<name>' is not allowed for --target=x64-freestanding (only core/alloc)` 带 `文件:行:`；C11 `src/module.c` 策略开关 + `src/main.c` 目标分支启用，L2 `compiler/src/main.mtm` 增 freestanding 轻量分层检查，双前端文案一致。`tests/freestanding/test.py` 新增 10 条（`core_alloc_layers_allowed` 正例、7 条 std 库越层 `compile_error`、按 `module` 声明拒绝 `std.custom`、普通目标 `stdio` 无误伤）；红阶段 freestanding 12/20（8 failed）；绿阶段 `.\test.ps1 -NoReport` **513/513**，L2 `l2_stage3.exe` 定向复验 TC-0134 新增 10/10（全套 19/20，余 1 条为 TC-0133 `core_memory_no_heap_refs` 在 L2 单单元模式下不合并库 EXTERN 的既有差异）；`.\bootstrap.ps1 -NoClean -Mode all` L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047`）、L2 12 模块固定点一致；文档门禁全 0 error。本卡 Done |
| T-16 ⑤ 双前端一致性与固定点复验（2026-12-24T14:54:47+08:00） | `.\bootstrap.ps1 -NoClean -Mode all`：L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047`，与基线逐字节一致）、L2 12 模块 `l2_stage2.asm == l2_stage3.asm` 固定点一致；`.\verify.ps1` **VERIFY OK**（C11 全量 **513/513**，三项文档门禁 0 error）。L2 全量 `.\test.ps1 -Compiler bootstrap/l2_stage3.exe -NoReport` **459/465**（6 failed：`allocator/test_alloc_layer_vec`、`memory/test_strbuf`、`memory/test_views`、`memory/test_alloc`、`basics/scope_token_lex`、`freestanding/core_memory_no_heap_refs`；另有 48 条 C11-only/自指套件按设计跳过）。经 `e316d66` 基线 L2 编译器逐条对比，6 条失败全部为既有漂移、非 T-16 ④ 切片引入，登记 BUG-043（Open）；`verify.ps1 -Bootstrap` 因此仍返回 `test-l2`。T-16 ④ 的三层命名、L1 拆层与分层门禁在双前端切片级一致，L2 全量仍待 BUG-043 修复 |
| TC-0137 依赖求解器与 `--resolve`（2026-12-24T21:26:30+08:00） | 落地 ADR-0042 D3–D7：新增 `src/resolve.c`（候选枚举 + 锁优先→约束求交→就高不就低三层求解 + D8 五条诊断）、`src/main.c` `--resolve` 只读输出、`src/depverify.c` 版本判定升级为「锁版本满足清单约束」；`tests/deps/` 新增 13 条全绿。`.\test.ps1 -NoReport` **538/538**（0 失败）；`.\test.ps1 -Compiler bootstrap/l2_stage3.exe -NoReport` **449/449**（0 失败；resolve 13 条与 depspec 11 条范围、depverify 2 条范围按 `SkipCompiler="l2_stage3"` 设计跳过，ADR-0042 C6 自举前端不参与）；`.\bootstrap.ps1 -NoClean -Mode all` L1 `stage1.asm == stage2.asm`（SHA256 `14553AE1…8DD047`，与基线逐字节一致）、L2 12 模块固定点一致；文档门禁 0 error；RISK-19 登记。本卡 Done |

> **TC-0110 C1 第六切片 SSA（String by-value + new/delete + 原子/易变内建）（ADR-0029，Accepted）。** 在 TC-0109「聚合类型」基础上，把 `--ssa` 双发射扩展到三类：**String by-value**（字符串字面量 `TYPE_STRING` 入 SSA 值白名单 + `__str_len`/`__str_slice` 内建 `IR_INTRINSIC`）、**`new`/`delete`**（`IR_NEW` → `new` 带结构体总大小 imm、`IR_DELETE` → `delete`）、**原子/易变内建**（`volatile_read`/`volatile_write`/`atomic_load`/`atomic_store` → `load_ind`/`store_ind` + `IRF_VOLATILE`/`IRF_ATOMIC` 标志、`atomic_fetch_add`/`atomic_exchange`/`atomic_cmpxchg` → `atomic_compare_exchange`、`memory_barrier`）。`ssa.c` 打印扩展 `IR_INTRINSIC`/`IR_DELETE`/`IR_ATOMIC_CMPXCHG` 渲染与 `IRF_VOLATILE`/`IRF_ATOMIC` 后缀，`irgen.c` 各类路径补 SSA 双发射；字符串/类实例本身仍内存驻留，普通函数 `String` 实参 by-value 传参与结构体 sret 仍不发射 SSA。`tests/ir_ssa/` 新增 `test_ssa_string`/`test_ssa_new_delete`/`test_ssa_atomic_volatile` 3 条，套件 **11/11 → 14/14**；`.\test.ps1 -NoReport` 全量 **451→454**（+3）；根 bootstrap 固定点 `stage1.asm` == `stage2.asm`（SHA256 `14553AE1…8DD047` 与 TC-0109 一致），L2 自举 12 模块固定点一致。未引入 phi、未改后端、未退役线性 IR、未做优化 pass、未改 L2 前端。参见路线图 C1 与 `.ai/task-cards/TC-0110-c1-irgen-ssa-string-newdelete-atomic.md`。

> **TC-0109 C1 第五切片聚合类型 SSA（数组下标访问 + 结构体字段访问 + 结构体值拷贝）（ADR-0029，Accepted）。** 在 TC-0105「控制流与指针标量流」基础上，把 `--ssa` 双发射扩展到**聚合类型（数组/结构体）的标量访问与值拷贝**：数组下标读/写（`IR_LOAD_ARR` → `load_arr`、`IR_STORE_ARR` → `store_arr` 三操作数）、数组元素地址（`IR_ELEM_ADDR` → `elem_addr`）、结构体标量字段读/写（`IR_ADD_IMM` → `add_imm` 基址指针值 + 标量 `IR_LOAD_IND`/`IR_STORE_IND` → `load_ind`/`store_ind`）、结构体值拷贝（`IR_STRUCT_COPY` → `struct_copy`，含目标地址 `lea`）。`SsaInstr` 增 `args`/`arg_count` 复用、`ssa_block_add_instr_args` 构造器支撑三操作数指令，`ssa_print_program` 扩展 `store_arr`/`load_arr`/`elem_addr`/`add_imm`/`store_ind`/`struct_copy` 渲染；数组/结构体本身仍内存驻留，仅其产生的标量/指针值入 SSA 值模型，结构体按值传参/返回（sret）、字符串值、`new`/`delete`、defer、asm、原子/易变仍不发射 SSA。`tests/ir_ssa/` 新增 `test_ssa_array`/`test_ssa_struct_field`/`test_ssa_struct_copy`/`test_ssa_agg_flow` 4 条，套件 **7/7 → 11/11**；`.\test.ps1 -NoReport` 全量 **447/447 → 451/451**；`--ssa` 未开启时 stage1/stage2 汇编 SHA256 不变（`14553AE1…8DD047`），L2 自举 12 模块固定点一致。未引入 phi、未改后端、未退役线性 IR、未做优化 pass、未改 L2 前端。参见路线图 C1 与 `.ai/task-cards/TC-0109-c1-irgen-ssa-aggregates.md`。

> **TC-0108 引用类型第二切片（`borrow`/`borrow_mut` 创建语法、解引用安全边界、重绑定语义）（ADR-0033 决策 8/9/10，Accepted）。** 落地引用类型**第二切片**：新增 `borrow(x)`/`borrow_mut(x)` 内建创建语法（与 `address`/`dereference` 同族，安全操作、要求左值、`borrow_mut` 要求非 `const` 绑定）；解引用显式 `dereference(r)` 作用于 `ref(T)`/`mut ref(T)` 为安全操作、作用于 `pointer(...)` 仍须 `unsafe`；重绑定默认可重赋值、`const` 禁止（与 pointee 可变性正交）。C11 前端复用 `address` 的 `IR_LEA` 降级链路（不新增 IR 指令、后端零改动）；L2 自举前端锁步同步同一语义与诊断（I-05），双前端固定点一致。`tests/refs/` 迁移第一切片 `test_ref_basics` 到 `borrow`/`borrow_mut` 并新增引用创建/解引用安全边界/重绑定正反例共 7 条，套件 **8/8 → 15/15**；`.\test.ps1 -NoReport` 全量 **440/440 → 447/447**；根 bootstrap 固定点 `stage1.asm` == `stage2.asm`（SHA256 `14553AE1…8DD047` 与 TC-0107 一致），`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致。事实源同步 glossary/requirements FR-32/traceability/keywords/design/architecture + os-language-plan C5。参见 `.ai/task-cards/TC-0108-reference-types-s2.md`。

> **TC-0107 引用类型第一切片（`ref(T)`/`mut ref(T)`/`pointer(immut T)`/`const`）（ADR-0033，Accepted）。** 落地引用类型的**第一切片**：新增 `ref(T)`（只读引用）与 `mut ref(T)`（可变引用）两种引用类型、`pointer(immut T)`（只读原始指针）与通用 `const` 限定符（`const T` 解糖为 `immut T`），构成「引用 vs 指针」×「只读 vs 可变」的正交双轴。C11 前端解析 `ref`/`mut ref`/`pointer(immut ...)` 语法并做类型检查；L2 自举前端锁步同步同一语义与诊断（I-05），双前端固定点一致。**未落地（远期目标，DESIGN-PTRREF）**：`ptr` 重命名、切片 `[]T`、后缀解引用 `.*`、`Option<ref T>`——均不属本切片范围。`tests/refs/` 新增 8 条（1 正例 `test_ref_basics` + 7 条 `compile_error` 负例），**8/8**；`.\test.ps1 -NoReport` 全量 **440/440**；`.\bootstrap.ps1 -NoClean` 根固定点 `stage1.asm` == `stage2.asm`（SHA256 `14553AE1…8DD047`），`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致。事实源同步 architecture/keywords/design/ptrref 规范 + requirements FR-32 + traceability + os-language-plan C5。参见 os-language-plan P5 与 `.ai/task-cards/TC-0107-reference-types.md`。

> **TC-0106 C4 第一切片 `unsafe` 边界（显式 `unsafe` 块/函数标记 + 六类操作上下文检查）（ADR-0032，Accepted）：C11 与 L2 自举前端同步落地。** 双前端引入 `unsafe` 关键字：C11 侧 `src/lexer.c`/`tokens.c` 增 `TOK_UNSAFE`，`src/parser.c` 解析 `unsafe { }` 块（深度 +1/−1）与 `unsafe function` 前缀（函数体恒为 unsafe 上下文），`src/ir/irgen.c` 做 unsafe 上下文调用点检查（I-03「一次性完成」，发射阶段零改动）；L2 侧 `compiler/src/lexer.mtm`/`parser.mtm`/`codegen_x64.mtm` 锁步同步同一语义与诊断（I-05）。六类操作（裸指针解引用 `dereference(...)`、内联汇编 `asm { ... }`、`extern` 函数调用、`#[naked]`/`#[interrupt]` 定义、`volatile_read`/`volatile_write`、`atomic_*`/`memory_barrier`）在 unsafe 上下文外出现即 `compile_error`，文案如 `error: 'dereference' requires an unsafe block or function`，双前端一致；存量 `src/lib/*.mtm` 与 `compiler/src/*.mtm` 调用点仅加标注不改语义。`tests/unsafe/` 新增 9 条（2 正例 `unsafe_block_deref`/`unsafe_block_nested` + 7 负例覆盖六类操作），C11 与 L2 双前端各跑一遍共 **18/18**；`.\test.ps1 -NoReport` 全量 **432/432**（原 414 + 18）；根 `.\bootstrap.ps1 -Mode l2` 12 模块 SHA256 固定点一致（`l2_stage2.asm == l2_stage3.asm`）。未引入 borrow checker/生命周期、未做局部逃逸分析、未改 FR-30 既有 OS 原语 ABI、未将 `address()`/`cast()` 列为 unsafe。参见路线图 C4 与 `.ai/task-cards/TC-0106-c4-unsafe-boundary.md`。

> **TC-0105 C1 第四切片 irgen 直出 SSA 控制流与指针标量流（指针/调用/循环/短路）（ADR-0029，Accepted）。** 在 TC-0104「标量完备化」基础上，把 `--ssa` 双发射扩展到四项：**指针标量流**（`pointer(T)`/`function(...)` 入 SSA 值白名单、`null` 字面量、`address`/`dereference`、指针算术 `IR_PTR_ADD`、指针比较、指针↔整型 cast）、**函数调用**（直接/间接 `IR_CALL` 承载 N 实参，标量返回值与 void 均发射）、**`while` 循环**（header/body/exit 三块结构，循环携带变量经 header 块参数合并，`break`/`continue` 发块参数 jump）、**逻辑短路**（`&&`/`||` 分支式降级，结果值经 join 块参数合并）。`SsaInstr` 增 `args`/`arg_count` 字段与 `ssa_block_add_call` 构造器，打印扩展 `call`/`load_ind`/`lea`/`store_ind`/`ptr_add` 渲染；`GenCtx` 增循环 SSA 上下文字段。结构体值/数组值/字符串值、字段访问、数组下标、`new`/`delete`、defer、asm、原子/易变仍不发射 SSA（各另开卡）。`tests/ir_ssa/` 新增 `test_ssa_ptr`/`test_ssa_call`/`test_ssa_loop`/`test_ssa_shortcircuit` 4 条，套件 **7/7**；`.\test.ps1 -NoReport` 全量 **414/414**（原 410 + 4）；`--ssa` 未开启时 stage1/stage2 汇编 SHA256 不变（`14553AE1…8DD047`）。未引入 phi、未改后端、未退役线性 IR、未做优化 pass、未改 L2 前端。参见路线图 C1 与 `.ai/task-cards/TC-0105-c1-irgen-ssa-control-flow.md`。

> **TC-0104 C1 第三切片 irgen 直出 SSA 标量完备化（浮点 f32/f64 + 一元 `- ~ !` + cast）（ADR-0029，Accepted）。** 在 TC-0103「受控子集（直行整型算术 + if/else + return）」基础上，把 `--ssa` 双发射的标量值模型从「整型/布尔/枚举」扩展到**浮点 + 一元运算 + 类型转换**：`src/ir/ssa.h` 的 `SsaInstr` 增 `flags` 字段（镜像线性 IR 的 `IRF_FLOAT|IRF_F64|IRF_WIDE|IRF_UNSIGNED` 与 `IRC_*` 转换模式），`ssa_block_add_instr` 追加 `imm`/`flags` 形参；`src/ir/irgen.c` 把 `ssa_type_ok` 改名 `ssa_scalar_ok`（判定含 `is_float_type`），补 `AST_FLOAT`/`AST_ENUM_VARIANT` 常量发射、`lower_binary` 浮点路径、`lower_unary`（`- ~ !`）、`lower_cast`（数值转换）与浮点零初始化的 SSA 发射，`--ssa` 打印对浮点指令渲染 `f<op>`、一元渲染运算符、cast 渲染 `cast`。`tests/ir_ssa/` 新增 `test_ssa_scalar_float`（`function main(): f64`，含浮点算术、cast、一元 `-`/`!`、if 分支）。实测：`.\test.ps1 -Category ir_ssa -NoReport` **3/3**；`.\test.ps1 -NoReport` 全量 **410/410**（原 409 + 1）；根 `.\bootstrap.ps1 -NoClean` 固定点 `stage1.asm` == `stage2.asm`（SHA256 `14553AE1…8DD047` 与 TC-0103 一致，`--ssa` 未开启零影响）。指针/调用/循环/短路/结构体/数组/字符串/原子仍不发射 SSA（各另开卡）。参见路线图 C1 与 `.ai/task-cards/TC-0104-c1-irgen-ssa-scalar.md`。

> **TC-0103 C1 第二切片 irgen 直出 SSA（受控子集：直行算术 + if/else + return）（ADR-0029，Accepted）。** 把 `--ssa` 观察器从第一切片「固定结构化探针」切换到「真实 `irgen` 直出」：`src/ir/ssa.c`/`ssa.h` 将第一切片内部构造逻辑提炼为对外构造器 API 并删除固定探针 `ssa_probe_structured()`；`src/ir/irgen.c`/`irgen.h` 新增 `g_build_ssa` 开关与 `irgen_set_ssa_dump`/`irgen_get_ssa`，在受控子集（直行算术 + if/else + return）内同步双发射线性 IR 与块参数 SSA；`src/codegen.c` 的 `codegen_dump_ssa` 改用 `irgen_get_ssa()` 输出真实函数名（`@main`）与控制流形态（`block`/`br`/`jump`/`ret`）。`tests/ir_ssa/` 新增 `test_ssa_real_if`，套件 **2/2**；`.\test.ps1 -NoReport` 全量 **409/409**（原 408 + 1）；`--ssa` 未开启时 stage1/stage2 汇编 SHA256 不变（`14553AE1…8DD047`）。未引入 phi、未改后端、未退役线性 IR、未做优化 pass、未改 L2 前端。参见路线图 C1 与 `.ai/task-cards/TC-0103-c1-irgen-direct-ssa.md`。

> **TC-0098 T-19d 堆钩子契约（ADR-0027，Accepted）：C11 与 L2 自举前端同步落地。** `malloc`/`realloc`/`free` 冻结为未 mangled 的运行时分配器保留符号（豁免 `<模块>__<原名>` 名字改编、可 PUBLIC，与 `memcpy`/`memmove` 同族），`new T` → `call malloc(size(T))`、`delete p` → `call free(p)`、`String` 扩容 → `call realloc(p, new_cap)`；`x64-freestanding` 下不发射宿主桩、不引用 `GetProcessHeap`/`HeapAlloc`/`HeapReAlloc`/`HeapFree`，改发射对未 mangled `malloc`/`realloc`/`free` 的引用，由用户二选一提供（Matum 源顶层同名函数或 `extern` 声明 + 外部对象）；当前编译单元既未定义也未 `extern` 声明对应分配器时报 `compile_error`，文案含 `freestanding target requires custom allocator (malloc/free) or avoid heap allocation`（检查在语义/irgen 阶段一次完成）。`win64` 宿主目标行为不变；`8086-rom` 维持 FR-28 显式拒绝，不新增 16 位分配器。`tests/freestanding/` 新增 3 条（`heap_hook_unmangled_symbols` 正例 + `heap_hook_missing_malloc`/`heap_hook_missing_free` 负例），freestanding 套件 **9/9**；`.\test.ps1 -NoReport` 全量 **398/398**。`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` **12 模块 SHA256 固定点一致**。参见路线图 T-19 与 `.ai/task-cards/TC-0098-t19d-heap-hook-contract.md`。

> **TC-0097 T-19c 受限函数指针（ADR-0026，Accepted）：C11 与 L2 自举前端同步落地。** C11 侧新增 `TYPE_FN_FLAG`/函数签名注册表（返回类型 + 逐参数类型），`function(T1,...): R` 类型解析，`address(fn)` 经 `IR_LEA` + 函数符号操作数取址，`fp(args)` 与 struct 字段回调经 `IRF_INDIRECT` 的 `IR_CALL` 间接调用，重载取址须 `cast` 到具体 `function` 类型，调用参数/返回类型结构式精确匹配，`pointer(byte)` 显式往返与 `null` 比较可用；x64 按既有 Win64 ABI 发射，8086-rom 对 `function` 与间接调用显式 `compile_error`。L2 侧 `compiler/src/parser.mtm` 解析同一语法，`compiler/src/codegen_x64.mtm` 同步实现函数地址、字段回调、间接调用（tatum/MASM 共同接受 `call qword ptr [rax]`）、签名个数/类型与重载诊断，`compiler/src/backend_8086.mtm` 加显式拒绝。`tests/functions/` 新增 3 正例（`test_function_pointers`、`test_fp_struct_field`、`test_fp_overload_cast`）与 3 负例（`err_fp_sig_mismatch`、`err_fp_overload_uncast`、`err_fp_8086`），C11 套件 **14/14**；双前端手跑 3 正例输出一致、3 负例均给出预期诊断；`--ir` 可见 `lea, func:add` 与 `call.indirect(...)`。`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` **12 模块 SHA256 固定点一致**。全量实测 388/395，7 条 git 用例受宿主 MSYS 命名对象权限错误阻塞（见上表），与本轮改动无关。参见路线图 T-19 与 `.ai/task-cards/TC-0097-t19c-restricted-function-pointers.md`。

> **TC-0094 T-20a 统一异常跳板与诊断转储（ADR-0023「OS 标准做法」分支落地，不改编译器源码）：仅在 `tests/x64_os/` 原型内核落地 0～31 号异常统一入口。** 红阶段（只改 `test.py`）新增 4 条用例（`x64_os/exception_ud`、`x64_os/exception_pf`、`x64_os_l2/exception_ud`、`x64_os_l2/exception_pf`），`ud`/`pf` 落入 `Unknown command`、无 `vec=`/`cr2` 输出，实测 6 PASS / 4 FAIL。实现：`isr.asm` 落地 32 个异常 stub（带 Error Code 向量 8/10/11/12/13/14/17/21/29/30 只 push 向量号，其余先 push 0 再 push 向量号）+ `isr_common_stub`（rax..r15 顺序保存 15 个 GPR，`mov rcx, rbp` 传帧指针，16 字节对齐 + 32 字节影子栈后调用 `isr_dispatch`，返回后恢复并 `add rsp, 16` 丢弃 vec+err 后 `iretq`）+ `read_cr2` + `trigger_ud`（L2 自举前端 inline-asm 白名单拒绝 `ud2`，故 `ud2` 移到汇编侧由 `tatum` 汇编，规避双前端 inline-asm 差异）+ 32 项地址表；`kernel.mtm` 落地 `InterruptFrame` 结构（`#[layout(C)]`）、`isr_dispatch`（打印 `EXC vec= err= rip= cs= rflags=`，`vec==14` 时追加 `PF cr2=`，随后 `cpu_halt_loop` 停机）、`idt_init` 覆盖 0～31 号门、`ud`/`pf` 命令与 help 文案。实测：`.\test.ps1 -Category x64_os -NoReport` **10/10**（C11 5/5 + L2 5/5）；`.\verify.ps1` **382/382**（原 378 + 4）；`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` **12 模块 SHA256 固定点一致**。参见路线图 T-20 与 `SESSION-20261217-05`。

> **TC-0095 T-20b 物理页帧分配器（PMM）（ADR-0023「OS 标准做法」分支落地，不改编译器源码）：仅在 `tests/x64_os/` 原型内核落地 4 KiB 页帧位图分配器。** 红阶段（只改 `test.py`）新增 4 条用例（`x64_os/pmm_mem_stats`、`x64_os/pmm_self_test`、`x64_os_l2/pmm_mem_stats`、`x64_os_l2/pmm_self_test`），`pmmtest` 落入 `Unknown command`、无 `PMM self-test: OK`/`PMM free frames:`，实测 10 PASS / 4 FAIL。实现：`kernel.mtm` 落地 `pmm_init`（解析 `0x5000` E820 表取 `type==1` 最大结束地址，位图先全置 1 再按可用区清 0、`[0, 0x400000 + 位图字节数)` 重标占用）、`pmm_bit_set`/`pmm_bit_clear`/`pmm_bit_get`（`>>3`/`&7` 定位，位掩码用 8 元素查表数组规避双前端变量移位差异）、`pmm_alloc_page`/`pmm_free_page`/`pmm_free_count`、`mem` 命令增强（追加 `PMM total/used/free frames`）与 `pmmtest` 命令（分配/释放/页对齐/边界耗尽/复位自检）。关键修正：位图从 `pointer(u8) + dereference` 改为全局 `u8[2048]` 数组下标访问——L2 前端对 `dereference(pointer(u8))` 赋值错误发射 8 字节 `mov qword`（相邻字节被清零，耗尽循环反复分配同一批帧），数组元素赋值在双前端均发射单字节 `mov byte`，从而逐字节一致。实测：`.\test.ps1 -Category x64_os -NoReport` **14/14**（C11 7/7 + L2 7/7）；`.\verify.ps1` **386/386**（原 382 + 4）；`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` **12 模块 SHA256 固定点一致**。参见路线图 T-20 与 `SESSION-20261217-06`。

> **TC-0096 T-20c VMM 动态映射/解映射（ADR-0023「OS 标准做法」分支落地，不改编译器源码）：仅在 `tests/x64_os/` 原型内核落地 4 级页表动态映射/解映射。** 红阶段（只改 `test.py`）新增 2 条用例（`x64_os/vmm_self_test`、`x64_os_l2/vmm_self_test`），`vmmtest` 落入 `Unknown command`、无 `VMM map/verify: OK`/`PF cr2=0x20000000`，实测 14 PASS / 2 FAIL。实现：`isr.asm` 新增 `invlpg_addr`（`invlpg [rcx]` + `ret`，特权指令汇编封装规避双前端 inline-asm 白名单差异，沿用 `trigger_ud` 先例）；`kernel.mtm` 落地 `vmm_map_page`（提取 `pml4/pdpt/pd/pt` 四级索引，沿 `loader.asm` 固定基址 PML4@0x90000/PDPT@0x91000/PD@0x92000 逐级 `dereference` 读条目并校验 Present，PDE 空缺时经 `pmm_alloc_page` 分配 4KiB PT 并清零后写 `present|writable`，2MiB 大页 PDE 返回 0，PTE 写 `phys|flags`）、`vmm_unmap_page`（PTE 清零，不释放 PT 帧）、`vmm_self_test`（映射 `0x20000000`→新页帧→魔数 `0x12345678` 虚拟/物理双向读回校验→解映射→`dereference(0x20000000)` 触发 #PF 且 CR2=0x20000000）与 `vmmtest` 命令/help 文案；`test.py` 新增第 5 个独立镜像 `os_vmm.img` + Boot 5。页表条目访问统一用 64 位指针解引用，规避 L2 前端 `dereference(pointer(u8))` 字节存储缺陷（该缺陷已由独立提交 `2b6f913` 修复并新增 `arrays/test_global_ptr` 回归）。实测：`.\test.ps1 -Category x64_os -NoReport` **16/16**（C11 8/8 + L2 8/8）；`.\test.ps1 -NoReport` **389/389**（原 386 + 2 x64_os + 1 arrays）；`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` **12 模块 SHA256 固定点一致**。参见路线图 T-20 与 `.ai/task-cards/TC-0096-t20c-vmm-dynamic-mapping.md`。

> **TC-0093 T-19 ② 原子操作与内存屏障内建落地（ADR-0025，Accepted）：C11 与自举双前端同步。** 红阶段（实现前）`tests/os_primitives/` 20/49（原 volatile 20 条通过、29 条 atomic 用例因 `call to undeclared function 'atomic_load'` / `undefined symbol 'atomic_load'` 失败）。实现：C11 在 `src/ir/ir.h` 新增 `IRF_ATOMIC = 128` 与 `IR_ATOMIC_FETCH_ADD`/`IR_ATOMIC_EXCHANGE`/`IR_ATOMIC_CMPXCHG`/`IR_FENCE`，`src/ir/irgen.c` 的 `is_intrinsic`/`expr_type_cx`/`lower_call_expr` 识别六个内建（`atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier`），校验 `pointer(T)` 且 `T` 为 1/2/4/8 字节整数标量；读写降级为带 `IRF_ATOMIC` 的 `IR_LOAD_IND`/`IR_STORE_IND`，RMW 走四条新指令，`--ir` dump 显示 `load_ind.atomic`/`store_ind.atomic`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`fence`。x64 在 `src/backend/x64_ir.c` 内联发射 `mov`/`lock xchg`/`lock xadd`/`lock cmpxchg` + `sete al; movzx eax, al`/`mfence`，无 helper；`src/backend/backend_8086.c` 对 `IRF_ATOMIC` 显式报错拒绝（`IR operation 5 is not supported on target 8086-rom (atomic access; ...)`）。诊断固定 16 条（6 条 volatile + 10 条 atomic 指针/整数指针/参数个数）。`compiler/src/codegen_x64.mtm` 新增 `atomic_call_kind`/`atomic_ptr_diag`/`atomic_arity_diag`/`atomic_check_ptr`/`emit_atomic_extend`/`emit_atomic_call` 并在 `expr_type_tag`/`emit_expr` 的 `AST_CALL` 同步拦截。实测：`.\test.ps1 -Category os_primitives -NoReport` **49/49**（C11 26 + L2 23：`atomic_basic`、`atomic_width`、`ir_atomic_markers`、`asm_atomic_seq`（函数体内含 `lock xchg`/`lock xadd`/`lock cmpxchg`/`mfence`/`sete` 且无 `call `）、`freestanding_atomic`、10 条 atomic `compile_error`，L2 组新增 `asm_atomic_seq`、`freestanding_atomic`）；`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` **12 模块 SHA256 固定点一致**；`.\test.ps1 -NoReport` 全量 **378/378**（原 349 + 29）。参见路线图 T-19 与 `SESSION-20261217-04`。

> **TC-0092 T-19 ① `volatile_read` / `volatile_write` 内建落地（ADR-0024，Accepted）：C11 与自举双前端同步。** 红阶段（实现前）`tests/os_primitives/` 11 条 0/11（`error: call to undeclared function 'volatile_write'`）。实现：C11 在 `src/ir/ir.h` 新增 `IRF_VOLATILE = 64`，`src/ir/irgen.c` 的 `is_intrinsic`/`expr_type_cx`/`lower_call_expr` 识别两个内建，校验 `pointer(T)` 且 `T` 为 1/2/4/8 字节整数标量后降级为带标志的 `IR_LOAD_IND`/`IR_STORE_IND`（x64 发射单条 `mov`、无 helper），`src/ir/ir.c` 的 dump 显示 `load_ind.volatile` / `store_ind.volatile`；自举 `compiler/src/codegen_x64.mtm` 新增 `type_tok_tag`/`volatile_call_kind`/`expr_base_type_tag`/`volatile_check_ptr`/`emit_volatile_call` 并在 `expr_type_tag` 与 `emit_expr` 的 `AST_CALL` 分支最先拦截。诊断固定 6 条（指针、参数个数、整数指针两两一组）。实测：`.\test.ps1 -Category os_primitives -NoReport` **20/20**（C11 11 + L2 9：`volatile_basic` 6 宽度值、`volatile_width` 相邻字节、`ir_volatile_flag`、`asm_single_mov_no_call`（限定 `matum_fn_probe` 函数体内有 `word ptr` 直接 `mov` 且无 `call `）、6 条 `compile_error`、`freestanding_compile`）；`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` **12 模块 SHA256 固定点一致**；`.\test.ps1 -NoReport` 全量 **349/349**（原 329 + 20）。参见路线图 T-19 与 `SESSION-20261217-03`。

> **TC-0090 收口 T-18 双前端：内核字符串改用 `pointer(u8)` + NUL 扫描，`l2_stage3.exe` 编译的 x64 内核经 Bochs 3.1 验收与 C11 完全一致。** 根因：`String` 在 C11 是 16 字节 `{ptr,len}`、在 L2 是 8 字节 NUL 指针，`str_len_raw` 的 `address(s)+1` 与 `s[i]`（L2 按 8 字节步长）只对前者成立——红阶段实测 L2 启动输出为 `M4t4n\x00...` 乱码。改 `tests/x64_os/kernel/kernel.mtm`：`str_len_raw`/`kputs`/`cmd_eq`/`cmd_starts_with`/`scancode_to_ascii` 统一走 `pointer(u8)` 逐字节 `dereference`，不动任何前端源码与固定点。`tests/x64_os/test.py` 扩展为同一次运行分别以 C11 与 `bootstrap/l2_stage3.exe` 各跑一组（缺后者打印 `[skip]`，不静默当作通过），实测 **6/6 全绿**（`x64_os/` 3/3 + `x64_os_l2/` 3/3，COM1 boot banner 与 `help`/`info`/`mem`/`echo`/`halt` 全部匹配）。`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块 SHA256 逐字节相等、固定点未变。`TC-0091` 收口最后一项：依 tatum 对话回执（`TC-378` 提交 `73d92c4`），`isr.asm` 两处 `db 0x48,0xCF` 改为原生 `iretq`，`tatum --syntax=nasm -f win64` 汇编产物 598 字节逐字节相同，双前端 Bochs 6/6 仍全绿。参见路线图 T-18 与 `SESSION-20261217-02`。

> **TC-0086 落地 L2 `--target=8086-rom` 后端与 NASM ROM 封装，`l2_stage3.exe` 全量 30 套件 317/317（100%）全绿！** 新增 `compiler/src/backend_8086.mtm`（AST 能力门禁、16 位实模式 NASM 发射、RAM 启动桩、`#[naked]`/`#[interrupt]`、段超越/远立即数内联汇编、NASM 真实 `0xE000` 预算守卫与 64KB 校验和定稿），接入 `compiler/matum.toml`（12 模块）、`compiler/src/main.mtm` 与 `tests/compiler_pkg/test.ps1`。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -NoReport` **317 / 317 通过（0 失败）**（含 `rom8086` **15/15**、`compiler_pkg` **20/20**）。

> **TC-0085 落地 L2 `--ast` 转储并同步 HLD §3 双前端能力对照表与路线图 `T-17` 状态。** 在 `compiler/src/main.mtm` 新增 `g_dump_ast` 与 `dump_ast_tree`（`=== AST ===` 递归打印 `AstPool`），在 `tests/compiler_pkg/test.ps1` 新增 `compiler_pkg/dump_ast`（先红后绿）；同步更新 `docs/05-high-level-design.md` §3 为 C / L1 / L2 三列对照表及 `docs/plan/roadmap.md` `T-17` 状态。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 11 模块固定点一致，`compiler_pkg` **18/18 全绿**。

> **TC-0082～TC-0084 落地 x64 全面自举（`compiler/` 11 模块固定点 + 全量 x64 29 套件 299/299 全绿）。** 在 `compiler/src/codegen_x64.mtm` 补齐兼容内置函数 `print_str`（修复 `bootstrap/bootstrap_test`）；新增 `compiler/src/pkg_meta.mtm`（移植 `Manifest`/`DepSpec`/`LockFile`）、`compiler/src/pkg_verify.mtm`（移植 `sha256`、`checksum_tree`、`depverify_check`）与 `compiler/src/pkg_fetch.mtm`（移植 Win32 目录/进程捕获与 `fetch_deps` `path:`/`registry:`/`git:` 三分支），并在 `compiler/matum.toml`、`compiler/src/main.mtm`、`bootstrap.ps1`、`tests/compiler_pkg/test.ps1` 接入 `--manifest`/`--check-specs`/`--lock`/`--checksum`/`--verify-lock`/`--fetch`/`--registry`/`--help`/`--verbose`。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 11 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -SkipRom8086 -NoReport` 全部 29 个 x64 套件 **299/299 通过（0 失败）**。

> **TC-0078～TC-0081 / BUG-019 落地 L2 多模块系统（`import ... as`、`::` 静态限定、确定性符号修饰、编译期可见性与二义性诊断）对齐。** 在 `compiler/src/lexer.mtm` 为 `module <name>;` 增加声明态以支持数字开头段名（如 `123.alpha_x-1beta`）；在 `parser.mtm` 完善 `a::Type`、`new a::Type(...)`、`a::sym` 与 ADR-0017 `.` 兼容退出报错；在 `main.mtm` 将 `StructReg` 提前并在 `resolve_all_imports` 注册导入别名与检测 `ambiguous import alias`；在 `codegen_x64.mtm` 修复 `BUG-019`（跨模块全局 `emit_lvalue_addr`）、实现 `mtm_m<idx>__` 碰撞符号修饰、导入顶层函数签名（`fn_ext_mod`）与 `EXTERN` 发射、跨模块结构体按值返回/枚举常量/私有访问/二义性符号检测（并修复 `is_known_bare_ident`/`resolve_func_call`/`is_defined_func` 越界遍历 `fn_local_count`）。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe` 下 `modules` **20/20**、`compiler_pkg` **17/17**、`multimod` **8/8**、`class` **16/16**、`datatypes` **35/35** 全部通过。

> **TC-0077 落地 L2 规模上限扩容（5000+ 符号/字面量）与 Windows 大栈帧逐页探测。** 在 `compiler/src/main.mtm` 将 `read_source_file` 改为 `realloc` 动态扩容（解除 256KB 截断）；在 `compiler/src/codegen_x64.mtm` 将 `StructReg`/`CodegenCtx` 符号、字段、枚举、局部变量、字符串与浮点字面量表扩至 `8192`/`16384`（`sr.names` 扩至 262144 字节），并在 `emit_func` 对 `frame_sz > 4096` 生成 4096 字节逐页探测循环（BUG-011）。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category limits -NoReport` **5/5 全绿**。

> **TC-0076 落地 L2 `memory` 内存管理内核与容器库（`memory.mtm`/`buffer.mtm`）对齐及 `jsonc` 验证。** 在 `compiler/src/codegen_x64.mtm` 将 `memcpy`/`memmove`/`memset`/`memcmp` 纳入 `is_builtin_extern` 与 `AST_CALL`（分发到 `__matum_mem_*` 无 CRT 原语），并在 `StructReg` 新增跨单元类方法表（`m_sidx`/`m_offs`/`m_lens`/`m_must_use`/`m_ret_*`）与 `ext_m_idxs` 外部方法 `EXTERN` 发射（修复 `-S` 模式 `sr == null` 解引用 `use_sr`）；在 `compiler/src/main.mtm` 的 `resolve_all_imports` 中为单文件入口（`orig_in_count == 1`）自动附加 `memory.mtm` 与 `buffer.mtm`。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe` 下 `memory` **5/5**、`jsonc` **6/6**、`compiler_pkg` **17/17**、`arrays` **4/4** 全部通过。

> **TC-0075 落地 L2 `class` 面向对象（单继承、`new`/`delete`、方法分发与 `#[must_use]`）对齐。** 在 `compiler/src/ast.mtm` 与 `parser.mtm` 新增 `AST_OBJ_NEW`/`AST_OBJ_DEL`、`class Derived : Base { ... }` 单继承解析（拒绝 `struct` 继承与 `struct` 内方法）及 `#[must_use]` 目标/void 返回校验；在 `compiler/src/codegen_x64.mtm` 扩展 `StructReg` 记录 `st_is_class`/`st_base_idx` 与基类字段继承、实现 `<Class>__<method>` 注册与 `self` 隐式首参注入、`recv.method(args)` 沿继承链解析、`new`/`delete` 堆分配与 `init` 构造调用。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category class -NoReport` **16/16 全绿**、`must_use` **5/5 全绿**。

> **TC-0074 落地 L2 文件 I/O 原语（`__file_open`/`__file_close`/`__file_read`/`__file_write`）与无定长数组参数 `T[]` 指针语义对齐。** 在 `compiler/src/codegen_x64.mtm` 新增 `__matum_file_open`（`CreateFileA`）、`__matum_file_close`（`CloseHandle`）、`__matum_file_read`（`ReadFile`）与 `__matum_file_write`（`WriteFile`）运行时原语及主/库单元 `EXTERN`/`PUBLIC` 分流，并将 `__file_*` 纳入 `is_builtin_extern` 与 `AST_CALL`（`String` 参数按首字段指针传参）；在 `compiler/src/parser.mtm` 为 `T[]` 无定长数组参数补齐 `elem_tok` 与 `ptr_depth` 推导，修复 `buf: char[]` 指针步长与 8 字节加载。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category sys_exec -NoReport` **1/1 全绿**、`control_flow` **1/1 全绿**。

> **TC-0073 落地 L2 `f32`/`f64` 浮点字面量、SSE2 运算、隐式/显式转换与格式化输出。** 在 `tokens.mtm` / `ast.mtm` / `lexer.mtm` / `parser.mtm` 新增 `TK_FLOAT` / `AST_FLOAT`（支持 `_` 分隔符与 `e`/`E[+-]exp` 科学计数法）；在 `codegen_x64.mtm` 补齐 `parse_f64_bits`、`.data` 浮点常量池 `matum_flt_*`、`emit_expr_as_type` 宽窄/浮点整数互转、SSE2 算术/一元负号/IEEE-754 NaN 比较（`ucomisd`/`ucomiss`）与 `__matum_print_f64`（`nan`/`inf`/`-inf`/科学计数法/6 位小数四舍五入去尾零）。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category basics -NoReport` **11/11 全绿**、`datatypes` **35/35 全绿**。

> **TC-0072 落地 L2 结构体按值传参/返回 ABI 与形实参类型校验。** 在 `diag.mtm` / `main.mtm` 新增 `diag_error_raw` 原始错误缓冲输出；在 `codegen_x64.mtm` 实现隐式 `sret` 指针返回（`cur_ret_sidx` / `cur_sret_slot`、`AST_CALL` 栈上临时槽位分配与 `emit_lvalue_addr` 支持 `AST_CALL`）、结构体值参数两阶段拷贝隔离及 `>4` 参栈溢传参，并在 `resolve_func_call` 对单函数匹配补充 `struct type mismatch in argument <n>: expected '<T1>', got '<T2>'` 报错。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category datatypes -NoReport` 升至 **27/35**（`test_struct_by_value`、`test_struct_by_value_spill`、`test_struct_by_value_err` 全绿，非浮点整数/结构体/枚举用例全部通过）。

> **TC-0071 落地 L2 库搜索路径（`-L`/`MATUM_LIB_PATH`/`--config`）与 `import` 解析。** 在 `parser.mtm` 保存 `AST_IMPORT` 的 `tok_idx`；在 `main.mtm` 补齐 `-L`/`--lib-path`、`MATUM_LIB_PATH`（`GetEnvironmentVariableA`）与 `--config` JSON（`lib_path`/`lib_paths`）解析，在 `-o` 构建模式递归解析 `import "..."`（含规范化路径去重 `path_norm_eq_or_suffix` 与 `cannot resolve import '<name>'` 报错，诊断数字打印改用 `print_int`）；在 `codegen_x64.mtm` 新增 MASM/tatum 关键字函数名防冲突前缀 `mtm_fn_`（如 `label`）并对齐 `print(int)` 换行。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category libpath -NoReport` **5/5 全绿**、`compiler_pkg` **17/17 全绿**。

> **TC-0070 落地 L2 无符号整数运算语义与结构体值拷贝。** 在 `compiler/src/codegen_x64.mtm` 新增 `promote_int_type` 统一整数类型提升规则，对齐 `u32` 32 位回绕截断（`mov eax, eax`）及 `u32`/`u64`/`usize` 无符号除法/取模（`div`）、逻辑右移（`shr`）与无符号比较（`setb`/`setbe`/`seta`/`setae`）；在 `AST_VAR_DECL` / `AST_ASSIGN` 补齐结构体本地与全局值拷贝（`__matum_mem_copy` / `__matum_mem_set`），修复全局结构体 `.data` 字节分配与 `expr_is_string` 的 `AST_FIELD` token 偏移查找。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category datatypes -NoReport` 升至 **24/35**（`test_unsigned_ops`、`test_i64_wide`、`test_struct` 转绿）。

> **TC-0069 落地 L2 `io` 内置函数与整数/枚举转换内置函数。** 在 `compiler/src/codegen_x64.mtm` 补齐 `println()` 无参换行、`print_int` 分发以及 `__matum_putchar`（`putchar`/`print_char`）、`__matum_print_chars`（`print_chars`）和 `__matum_read_line`（`read_line`，基于 `GetStdHandle(-10)` + `ReadFile`）运行时原语；补齐 `to_i8`/`to_u8`/`to_i16`/`to_u16`/`to_i32`/`to_u32`/`to_i64`/`to_u64`/`to_isize`/`to_usize`/`to_number` 指令生成与 `expr_type_tag` 推导。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category io -NoReport` **3/3 全绿**，`datatypes` 升至 **21/35**（`test_integer_cast` 与 `test_enum_to_number` 转绿）。

> **TC-0068 落地 x64 自举 B2f（L2 字面量诊断文案对齐与 `--tokens` 转储）。** 在 `diag.mtm` 新增 `diag_error_lit` 携带错误字面量原文切片，在 `lexer.mtm` 与 `parser.mtm` 对齐 `invalid integer literal` / `invalid octal literal` / `invalid binary literal` / `'-' cannot prefix a hexadecimal, octal or binary literal` 的 `'...'` 原文后缀与行号格式；在 `main.mtm` 新增 `--tokens`（`=== Tokens (N) ===` 格式）并兼容 `-S -c <out>` 参数顺序。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category basics -NoReport` 升至 **10/11**（仅余依赖 `f64` 浮点的 `test_octal_separators`）。

> **TC-0067 落地 x64 自举 B2e（L2 `arrays` 内存/缓冲区原语与指针算术）。** 在 `parser.mtm` 修复 `pointer(T)[N]` 指针数组声明解析；在 `codegen_x64.mtm` 新增 `node_base_elem_size`、`expr_pointee_base_size`、`fn_ret_ptr_depth`/`fn_ret_elem_size`、`(ptr - ptr)` 元素差值、`address(arr)` 指针深度推导以及 `__matum_mem_copy` / `__matum_mem_move` / `__matum_mem_set` / `__matum_mem_cmp` / `__matum_bb_append` / `__matum_bb_read` / `__matum_bb_write` 运行时原语。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category arrays -NoReport` **4/4 全绿**。

> **TC-0066 落地 x64 自举 B2d（L2 字符串内置函数与 `\u`/`\U` UTF-8 转义）。** 在 `compiler/src/codegen_x64.mtm` 兼容 `string` 类型别名，新增 `\uXXXX` / `\UXXXXXXXX` UTF-8 长度计算与字节序列发射，在运行时补齐 `__matum_str_eq` / `__matum_str_slice` 并于 `AST_CALL` / `emit_unit_mod` 分发 `str_eq` / `str_slice` / `puts`（同步将 `str_slice` 纳入 `expr_is_string` 与 `expr_type_tag`）。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category strings -NoReport` **2/2 全绿**。

> **TC-0065 落地 x64 自举 B2c（L2 `defer` 逃逸校验、`#[layout]` 目标校验与 `offset_of`）。** 在 `ast.mtm` / `parser.mtm` 新增 `AST_OFFSETOF` 解析与 `#[layout]` 非 `struct`/`class` 目标拒绝（`#[layout] must precede a struct or class`）；在 `codegen_x64.mtm` 落地 `in_defer`/`defer_loop_depth` 控制流逃逸检查（禁止 `defer` 内 `return` 及外层循环 `break`/`continue`）与 `offset_of(Struct, field)` 常量求值/代码生成。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category defer -NoReport` **4/4**、`-Category layout -NoReport` **5/5** 全绿。

> **TC-0064 落地 x64 自举 B2b（L2 函数重载解析与符号修饰）。** 在 `compiler/src/codegen_x64.mtm` 新增 `TY_*` 类型标签、`node_type_tag` / `expr_type_tag`、`resolve_func_call`（按参数数量、数组标志、精确类型/结构体/整数宽度/`u32` 有符号防误匹配/浮点混合评分匹配，歧义报 `ambiguous overloaded function call`、无匹配报 `no matching overload for function call`）与 `ab_fn_sym`（重载函数生成 `<name>__ov_<t0>_...` 修饰名，非重载函数与 `main` 保持原名），修复 `prim_size_span` 对 `int` 宽度按 4 字节对齐及 `add_string` 容量扩至 2048。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category functions -NoReport` **8/8 全绿**、`compiler_pkg` **17/17**、`asm` **12/12**、`multimod` **8/8** 全绿。

> **TC-0063 落地 x64 自举 B2a（L2 `asm {}` 内联汇编、`#[naked]` / `#[interrupt]` 与全局数组）。** 在 `tokens.mtm` / `lexer.mtm` / `ast.mtm` / `parser.mtm` 补齐 `asm { ... }` 词法/语法解析（含未闭合块、未闭合块注释与 `;` 语句分隔）、`#[naked]`（强制 `void` 与纯 `asm` 体）与 `#[interrupt]`（强制 `void`）；在 `codegen_x64.mtm` 落地 `emit_inline_asm`（`tatum` 语法子集校验：拒绝 `ptr`/伪指令/宽度歧义/符号+寄存器/8086 段超越与远指针，渲染 `matum_g_` 与 MASM `ptr`）、`#[naked]` 零序言/尾声、`#[interrupt]` `iretq` 返回及全局数组 `.data` 与寻址；在 `main.mtm` 对齐非 stats 模式的 `<basename>:<line>[:<col>]: error:` 诊断格式。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category asm -NoReport` **12/12 全绿**、`functions/naked_x64` 等 3 条硬件原语用例通过、`compiler_pkg` **17/17 全绿**。

> **TC-0062 落地 x64 自举 B1（L2 多模块 DAG 校验、三层可见性、`.mtmi` 生成与 `use` 命名空间）。** 在 `compiler/src/main.mtm` 补齐 `[[module]]` 元数据解析、`duplicate source` / `unknown module dependency` / `cyclic module dependency` 校验与按模块 `.mtmi`/`.asm` 产物输出；在 `parser.mtm` 与 `codegen_x64.mtm` 落地 `public`/`package`/`private` 可见性标志、`use ... [as ...];` 别名解析、跨模块私有符号拦截以及跨模块全局变量 `PUBLIC`/`EXTERN :QWORD` 链接。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category multimod -NoReport` **8/8 全绿**。

> **TC-0061 落地 x64 自举 B0（L2 跨模块 `String` 打印、无符号加载、位运算与字面量校验）。** 在 `test.ps1` 新增 `-Compiler` 与 `-SkipRom8086`；在 `compiler/src/` 修复 `expr_is_string`（`StructReg` 跨模块 `String` 返回值与局部/全局/字段追踪）、`print`/`println` 换行语义及 `loc_is_unsigned` 零扩展，并补齐 `&`/`|`/`^`/`~`/`<<`/`>>` 位运算、`to_i64`、常量全局变量初始化及无效整数字面量/负号前缀校验。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块固定点一致，`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category compiler_pkg -NoReport` **17/17 通过**、`basics` 升至 **5/11**（`test_literals`/`test_literal_contexts`/`test_bitwise` 转绿）。

> **TC-0060 落地 `#[naked]` 与 `#[interrupt]` 硬件原语（T-15 S3c / `x64` 与 `8086-rom`）。** 在 `parser.c`、`ir/ir.h`、`ir/irgen.c`、`backend/x64_ir.c` 与 `backend/backend_8086.c` 落地 `#[naked]`（强制 `void` 与纯 `asm` 函数体，跳过栈帧序言/尾声）及 `#[interrupt]`（强制 `void`，发射 `iretq` / `iret`，禁止与 `#[naked]` 组合）；实测 `.\test.ps1 -Category functions -NoReport`（8/8 通过）与 `.\test.ps1 -Category rom8086 -NoReport`（15/15 通过，含 Bochs `s3c_interrupt` IVT `0x60` 中断实测）。

> **TC-0059 将 L2 多模块自举接入 `bootstrap.ps1 -Mode l2` 并同步 `roadmap.md`（T-17 核心自举闭环达成）。** 保留默认 `-Mode l1` 单文件固定点（`14553AE1…8DD047`），新增 `-Mode l2` 执行 `stage0 -> l2_stage1 -> l2_stage2 -> l2_stage3` 经 `--manifest compiler/matum.toml` 与 `tatum`/`tatum-link` 产出 8 模块逐字节一致的固定点；实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 与 `-Mode l1` 双双通过。

> **TC-0058 在自举 `compiler/` 落地原生 `--manifest matum.toml` 包构建驱动（T-17 Phase 4 起步）。** `compiler/src/main.mtm` 支持解析 `--manifest <matum.toml>` 中的 `[[module]]` `sources` 列表、按清单目录解析相对路径并自动引入 `src/lib/sys.mtm`，实测 `Stage1 --manifest compiler/matum.toml` → `Stage2 --manifest compiler/matum.toml` → `Stage3` 8 个模块 `.asm` SHA256 全量相等且可正常编译运行 `HelloWorld.mtm`（`tests/compiler_pkg/` 17/17 通过）。

> **TC-0057 在自举 `compiler/` 落地现代 Matum 核心特性（`enum`、`#[layout]`、`#[must_use]`、`static_assert` 与多进制字面量）。** 支持 `enum` 常量求值、`#[layout(C/auto/packed)]` 字段重排与紧凑对齐、`#[must_use]` 函数/结构体返回值校验（含 `let _ = expr;`）、顶层与函数内 `static_assert` 常量求值以及 `0x`/`0b`/`0o` 带 `_` 分隔符字面量（`tests/compiler_pkg/` 16/16 通过，含 `self_compile_fixed_point`）。

> **TC-0056 达成 L2 多模块自编译与固定点（T-17 Phase 3：`Stage1 -> Stage2 -> Stage3` 8 个模块 `.asm` 逐字节一致）。** 在 `codegen_x64.mtm` 实现跨文件 `StructReg` 共享注册表、`fld_elem_sizes` 字段指针步长、2-pass 前向声明/外部符号收集及精确动态栈帧大小，修复 `parser.mtm` 在 `AstPool` `realloc` 后的悬空指针写回，并在 `src/lib/sys.mtm` 补齐 `sys_file_close`；`Stage2` 与 `Stage3` 产出的 8 份 `.asm` SHA256 全量相等且 `Stage3` 可正常编译运行 `HelloWorld.mtm`（`tests/compiler_pkg/` 13/13 通过）。

> **TC-0055 落地 `compiler/` 单步 `-o` 联动修复后 `tatum` 工具链与多文件独立 `.obj` 链接。** 在 `codegen_x64.mtm` 新增 `emit_unit`（库/入口单元 `PUBLIC`/`EXTERN` 自动分流与跨模块调用 `EXTERN` 收集），在 `main.mtm` 支持多 `.mtm` 输入分别编译为 `.obj` 并调用 `tatum-link` 链接；同步验证 `MATUM_TOOLCHAIN=tatum` 构建 `compiler/matum.toml` 及 `compiler_mtm -o` 单步直出可执行文件（`tests/compiler_pkg/` 12/12 通过）。

> **TC-0054 扩展 `compiler/` 支持 >4 参 Win64 ABI、`size_of`/`align_of` 与字符串原语。** 新增 `AST_SIZEOF`/`AST_ALIGNOF` 节点与对齐计算，完善 5~16 参函数调用栈帧与 16 字节对齐，并实现 `AST_STRING` 表达式与内置 `__matum_str_len`/`__matum_str_byte_at` 运行时（`tests/compiler_pkg/` 9/9 通过）。

> **TC-0053 扩展 `compiler/` 支持结构体、指针、数组、全局变量、`extern` 与 `defer` 代码生成。** 在 `ast.mtm` / `parser.mtm` 记录指针深度与数组长度元数据，并在 `codegen_x64.mtm` 实现统一左值寻址（`s.field`、`p.field`、`arr[i]`、`address`/`dereference`）、指针步长缩放、全局标量 `.data`、`extern`/堆分配器及 LIFO `defer` 展开（`tests/compiler_pkg/` 8/8 通过）。

> **TC-0052 落地 T-17 Phase 2 `compiler/` x64 代码生成器（`codegen_x64`）与端到端编译运行闭环。** 在 `src/lib/sys.mtm` 新增 `sys_file_open_write`/`sys_file_write`/`sys_exec_ptr`，实现动态 `AsmBuf` 发射无 CRT Windows x64 汇编（支持函数调用、局部栈帧、`if`/`elseif`/`else`、`while`/`break`/`continue`、`return`、算术逻辑与 `print`/`println`），并支持 `-S <out.asm>` 与 `-o <out.exe>` 经 `tatum` + `tatum-link` 生成原生可执行文件（`tests/compiler_pkg/` 7/7 通过）。

> **TC-0051 落地 T-17 Phase 2 `compiler/` AST 内存池与递归下降解析器（`ast` + `parser`）。** 升级 `tokens`/`lexer` 全量运算符，新增 `AstPool`（按 `size_of(AstNode)` 步长动态扩容）与 `Parser`（顶层声明/语句/优先级表达式），并修复 `irgen.c` 对跨模块函数返回 `pointer(Struct)` 误判为结构体按值返回的问题（`tests/compiler_pkg/` 5/5 通过）。

> **TC-0050 落地 T-17 Phase 2 `compiler/` 多模块自举工程骨架（`diag` / `tokens` / `lexer` / `driver`）。** 使用 `[[module]]` + `namespace`/`use` + `defer` + 堆动态扩容 `TokenList`（`malloc`/`realloc`/`free`）实现词法分析器与 CLI 驱动，并顺带修复 `module.c` 对 `AST_DEFER` 与 `elseif` 的命名空间重写漏改及库单元 `malloc`/`realloc`/`free` 导出/外部声明问题（`tests/compiler_pkg/` 4/4 通过）。

> **TC-0049 落地 T-17 Phase 1 自举 OS 原语（`src/lib/sys.mtm`）。** 新增无 CRT 的 `sys_argc()`、`sys_argv(index, out_buf, max_len)`（解析 `GetCommandLineA`）与 `sys_exec(cmd)`（`CreateProcessA` + `WaitForSingleObject` + `GetExitCodeProcess` + `CloseHandle`），并在 `msvc` 与 `tatum` 双工具链下通过 `tests/sys_exec/`（`exec_and_io` 验证 `0` / `7` / `-1` 退出码、`argv` 与 `fileio` 往返）。

> **TC-0048 落地 `#[must_use]` 返回值约束与显式丢弃 `let _ = expr;`。** 支持 `#[must_use]` / `#[must_use("...")]` 标注于函数、`extern`、`class` 方法与 `struct`/`class` 定义，禁止对 `void` 函数或非函数/类型目标标注，并在 `AST_EXPR_STMT` 检查未使用返回值（跨模块 `AST_EXTERN_DECL` 同步继承 `is_must_use`）；同步支持 `let _ = expr;` 无类型显式丢弃（`tests/must_use/` 5/5 通过）。

> **TC-0035 落地 `registry:` 本地镜像获取 + 缓存骨架。** `--fetch` 的 `registry:` 分支从「显式报未实现」变为可落地：按 ADR-0020 D1 在 `<registry 根>/<id>/<ver>/` 找到源码树（根优先级 `--registry` > `MATUM_REGISTRY` > 配置 `registry_root` > 默认 `<manifest 目录>/registry`），按 D2 复制进 `<项目根>/.matum/deps/<key>/`（键 = `registry-` + `sha256` 前 16 位 hex，`.gitignore` 已排除 `.matum/`），按 D4 `tmp-<pid>` → `rename` 原子落盘、命中已有缓存幂等输出 `cached=`，按 D3 复算摘要与锁比对。全离线、零外部工具；`git:` 仍显式报未实现（归 TC-0036）。自举前端零改动，固定点仍 `C441531D…0494F`。

> **换编译器版本后固定点未变**（`0580094…F02CD`），这是 NFR-01 在"工具链升级"方向上的第一条证据。Debug 产物 433 664 → 437 760 字节的差额属编译器版本差异，与源码无关。

> **TC-0023 只改 8086 后端与用例**，没有碰 `matumc.mtm`；`.\bootstrap.ps1 -NoClean` 的固定点仍是 `4E495AFA…7BBA6C`。本轮 `build.ps1` 再次遇到 CMake 缓存钉死旧编译器路径，仍按 BUG-015 的 `-Clean` 路径处理，修的是缓存不是代码。

环境：

| 组件 | 实测值 |
| --- | --- |
| OS | Windows（x64） |
| MSVC | **14.52.37025**（Visual Studio 18 Enterprise；2026-12-10 由 14.51.36231 升版） |
| Windows SDK | 10.0.26100.0 |
| CMake | 4.3.1-msvc1 |
| PowerShell | 7.x |
| Python | 3.13（仅门禁用） |
| Node.js | 22（仅报告用） |
| NASM | 3.02（`rom8086` 套件需要；`C:\Users\<user>\AppData\Local\Programs\NASM\nasm.exe`） |
| Bochs | 3.1（`rom8086` 套件需要；`C:\Program Files\Bochs-3.1\bochs.exe`） |

## 2. 构建

| 项 | 结果 | 命令 |
| --- | --- | --- |
| 完整构建 + 测试 | **成功**，`build/matumc.exe` Debug **516 608** / Release **261 632** 字节 | `.\build.ps1` |
| 只构建 | **成功** | `.\build.ps1 -SkipTest` |
| 生成器 | Ninja（`…\VS\18\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe`） | 脚本自动探测 |
| 白名单清理 | **成功**，只删 4 个生成路径，`.ai/`、`.githooks/`、`tests/*.asm` 存活 | `.\build.ps1 -Clean` |
| `--help` | 正常输出用法，退出码 0 | `.\build\matumc.exe --help` |
| 自举固定点（MSVC & Tatum） | **双工具链均通过**：`stage1.asm` 与 `stage2.asm` SHA256 相等，均为 **`14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047`**（`ml64`+`link`、`link /nodefaultlib`、`tatum`+`tatum-link` 三路径同值） | `.\bootstrap.ps1 -NoClean` 与 `.\bootstrap.ps1 -NoClean -Toolchain tatum` |

> **固定点自 TC-0038/TC-0039 起为 `14553AE1…8DD047`。** 本轮改写 `matumc.mtm` 运行时与 I/O 原语为纯 `kernel32.dll`（`GetStdHandle`/`WriteFile`/`ReadFile`/`GetCommandLineA`/`ExitProcess`），移除全部 CRT 符号，stage1 = stage2 仍成立（I-05）。此前 TC-0026～TC-0037 为 `C441531D…0494F`。

> 历史记录（同日早些时候）：CMake 路径曾同时坏在两处——SDK 未进 `INCLUDE`/`LIB`/`PATH`（BUG-002），以及 MSBuild 因环境变量大小写重复键崩溃（BUG-006）。两处已在 TC-0002 修复，因此现在的构建入口可以正常使用。

## 3. 测试

命令：`.\verify.ps1`（文档门禁 + 构建 + 全量测试，Debug 产物）
结果（TC-0161 最新实测）：**677 通过 / 0 失败**，退出码 0（`layout` 13/13；历史 TC-0160 为 **669 通过 / 0 失败**，TC-0047 为 **287 通过 / 0 失败 / 27 个套件**）。
历史记录：TC-0046 为 **285 通过 / 0 失败 / 27 个套件**；TC-0045 为 **282 通过 / 0 失败 / 26 个套件**；`2026-12-15T04:51:48` 为 **270 通过 / 0 失败 / 24 个套件**。

> 262 → 270 的差额来自 TC-0036 新增的 `git` 套件（8 条：`git/clone`、`git/cached`、`git/lock_ok`、`git/lock_missing`、`git/checksum_mismatch`、`git/short_rev`、`git/core_config_override`、`git/matum_git_missing`；同时 `20c1c9b` 修复了临时仓库未禁用 `commit.gpgsign` 导致在开启 GPG 签名或沙箱环境下夹具初始化失败的问题）。

> 250 → 262 的差额全部来自 TC-0035 新增的 `registry` 套件（12 条）：单条 `registry:acme.json@1.0.0` 无锁 `fetched=… cache=<path> lock=none`、`*` 无锁报 `cannot resolve version '*'…`、`*` 由锁钉 1.0.0、精确版本锁 checksum 相符 `lock=ok`、锁 checksum 错配报 `checksum mismatch…`、镜像缺 `<id>/<ver>/` 报目录不存在、同参数二次 `--fetch` 幂等 `cached=`、`--registry` / `MATUM_REGISTRY` / 配置 `registry_root` 三种根优先级、`--registry` 缺参数与 `--fetch` 缺 `--manifest` 两条 CLI 契约。`registry:` 依赖按 ADR-0020 D2 复制进 `<项目根>/.matum/deps/<key>/`（键 = `registry-` + `sha256` 前 16 位 hex），D4 `tmp-<pid>` → `rename` 原子落盘。红阶段先落盘用例：12 条全 FAIL（registry 报 `not implemented yet`、`--registry` 报 `unknown option`）。

> 240 → 250 的差额全部来自 TC-0034 新增的 `fetch` 套件（10 条）：4 条正例（`path:` 单条、两条按声明顺序、锁里 checksum 相符 `lock=ok`、锁里无该条目 `lock=missing`）+ 5 条 `compile_error`（目标不存在、目标是文件而非目录、checksum 不符、`registry:` 未实现、`git:` 未实现）+ 1 条 CLI 契约（`--fetch` 缺 `--manifest`）。`path:` 依赖按 ADR-0020 D1 **原地引用不复制**，所以输出里 `version=-` 与 `cache=-` 是显式声明而非缺省值。红阶段先落盘用例：10 条全 FAIL（`unknown option: --fetch`）。

> 231 → 240 的差额全部来自 TC-0033 新增的 `depverify` 套件（9 条）：3 条正例（path+registry 精确匹配、registry 省略版本接受任意、git 短 rev 对 40 位 rev）+ 5 条错误路径（缺条目、多余条目、版本不符、同 source 两条、非法 spec 先于比对）+ 1 条 CLI 契约（`--verify-lock` 缺 `--manifest`）。匹配键是**归一化 source 串**而非别名或包 ID（D2：别名只在清单内有效，`path:` 依赖在清单里没有 ID）。红阶段先落盘用例：9 条全 FAIL（`unknown option: --verify-lock`）。

> 225 → 231 的差额全部来自 TC-0032 新增的 `checksum` 套件（6 条）：4 条固定摘要断言（`tree` 三文件含子目录、`single` 单文件 `abc`、`hidden_only` 只有 `.keep` → `sha256("")` 已知值、符号链接必须报错）+ 2 条错误路径（目录不存在、路径是普通文件）。期望摘要不是拿本实现自证：`tests/checksum/_gen.py`（已删除，算法留在卡里）用 Python `hashlib` 按 ADR-0019 D3 口径独立算出，且 `single` 的内层摘要 `ba7816bf…` 正是标准向量 `sha256("abc")`。红阶段先落盘用例：6 条全 FAIL（`unknown option: --checksum`）。

> 201 → 225 的差额全部来自 TC-0031 新增的 `depspec` 套件（24 条）：17 条 `compile_error`（未知/缺/大写 scheme、绝对路径、反斜杠盘符、`#`、空 path、registry 单段 id、范围运算符、两段版本、两个 `@`、`ssh://`、userinfo、3 位 rev、非 hex rev、含空格、空 spec）+ 两阶段边界 1 条（`with_deps.toml` 的 `registry:v1` 在 `--manifest` 单独使用时仍成功，加 `--check-specs` 才报错）+ 编译器 stdout 断言 5 条（path / registry 精确版本 / registry 省略版本归一化为 `*` / git 短 rev 原样保留 / 三条混合的输出顺序）+ CLI 契约 1 条（`--check-specs` 缺 `--manifest` 退出非 0）。红阶段先落盘用例，**24 条全 FAIL**（编译器把 `--check-specs` 当未知选项，`unknown option: --check-specs`）；实现后 24/24。

> 184 → 201 的差额全部来自 TC-0030 新增的 `lockfile` 套件（17 条）：13 条 `compile_error`（缺 `version`、`version = 2`、字段乱序、未知字段、缺字段、重复包、名称逆序、`checksum` 大写、`registry` 带版本约束、`git` 短 rev、注释行、缺空行、文件不存在）+ 编译器 stdout 断言 3 条（单包、双包含 `local`/`git`、空锁）+ 与源文件共存 1 条。所有断言都只验证「格式可解析且规范输出」，不验证获取、求解或校验和计算（ADR-0019 D5）。

> 169 → 184 的差额全部来自 TC-0029 新增的 `manifest` 套件（15 条）：`compile_error` 10 条（未知字段、非法值类型/数组、重复字段、重复 `dependencies`、缺必填、非法标识符、非法 `id`、非法 SemVer、文件不存在）+ 编译器 stdout 断言 4 条（最小清单、含依赖、注释/空白、空依赖表）+ 与源文件共存 1 条（`--manifest` + `.mtm` 仍正常编译运行）。`manifest` 的 stdout 断言在套件内实现（与 `basics/scope_token_lex` 同法）：共享 runner 的 `run` 型断言的是**产物程序**输出，而 `--manifest` 单独使用时输出者是编译器本身。红阶段该套件不存在（`Category not found` 直接 exit 1），绿阶段 15/15。

> 167 → 169 的差额全部来自 TC-0028：`modules` 18 → 20（`test_compat_exit_base`、`test_compat_exit_new_type` 两条旧写法 `compile_error`）。`legacy_dot_hint` 由自定义 warning 断言段改写为 error 断言，用例数不变。红阶段 modules 17/20（3 FAIL）；补修 TC-0027 扫描遗漏的 4 处旧写法后转绿。

> 166 → 167 的差额来自 TC-0026：`bootstrap` 24 → 25（stage1 侧 `stage1_scope_fields`，验自举前端过渡解析 `::` 字段链）。红阶段 bootstrap 24/25（新用例 FAIL，`::` 被读成两个冒号）；绿阶段 25/25。固定点由 `4E495AFA…7BBA6C` 变为 `C441531D…0494F`（stage1 = stage2 仍相等）。
>
> 162 → 166 的差额全部来自 TC-0025：`modules` 15 → 18（`test_scope_alias`、`test_scope_types` 两条 run + 自定义断言段 `legacy_dot_hint` 一条）、`datatypes` 34 → 35（`test_scope_enum`）。161 → 162 来自 TC-0024 的词法快照用例 `basics/scope_token_lex`（10 → 11，自定义断言段，只走 `--tokens` dump）；159 → 161 来自 TC-0023（见下）。红阶段 modules 15/18、datatypes 34/35；`legacy_dot_hint` 断言旧 `.` 写法编译成功、输出不变且 stderr 含冻结的 `::` 迁移提示。

> 156 → 159 的差额全部来自 TC-0022：`modules` 13 → 15（`undefined_ident`、`undefined_ident_in_expr`）、`bootstrap` 23 → 24（`stage1_undefined_ident`）。三条都是先红后绿：红阶段 `modules` 13/15（旧行为 exit 0、产物照写）。

> 153 → 156 的差额全部来自 TC-0021（S3b）：`asm` 套件 10 → 12（新增 `inline_asm_seg_x64`、`inline_asm_far_x64` 两条目标拒绝用例）、`rom8086` 套件 11 → 12（新增 `s3b_seg`：跨段访问 + ROM 例程调用，4 项逐字符）。

> 145 → 152 的差额来自 `rom8086` 套件（TC-0019，3 → 10 条）：新增 `s2_tables`（符号扩展 + 全局常量读回 + 按宽度寻址 + 指针遍历）、`s2_arith`（23 项算术/位运算逐项检查）、`reject_i64`（原 `reject_i32` 改名，`i32` 在本目标改为允许）、`reject_literal_range`（字面量超 16 位）、`reject_local_array`、`reject_write_global`、`reject_deref_write`。**这个套件依赖外部 `nasm` 与 `bochs`**：缺任一个时 `tests/rom8086/test.py` 打印 `[skip]` 并返回 0 个用例，总数回落成 142。这与 `bootstrap/stage1.exe` 缺失时少 13 个同一性质（条件跳过，不是回归）。

> **本轮实测踩到一个套件壳的问题并修掉（TC-0019）**：一次全量跑到 `rom8086` 时 10 条用例逐条 PASS，套件却被判成 `0/1 FAIL`（`[fail] test.py 没有输出结果（exit=1）`）。原因是 `test.py` 把 `shutil.rmtree(workdir)` 放在打印结果之前，宿主删除配额钩子拦下清理时抛的不是 `OSError`，`ignore_errors=True` 兜不住，进程在打印结果行之前就退出了——stdout 在解释器退出时刷出，所以用例行都在、结果行永远不出现。修法：先打印 `MATUM_TEST_JSON` 再清理，并给 `main()` 与顶层入口加兜底（用例抛异常时也交出一条 `rom8086/harness` 失败记录）；`test.ps1` 侧把 `2>&1` 合并出来的 `ErrorRecord` 转成文本，python 的 traceback 不再被静默丢掉。**套件壳出错时宁可红，也不能变成没有信息的一条 FAIL。**

> **本轮不新增用例（TC-0017）**，只把 25 条 `compile_error` 断言由纯文案收紧为 `文件名:行[:列]: error: 文案`：`modules` 8 条、`bootstrap` `$TestCases` 8 条、`bootstrap` stage1 段 8 条、`libpath` 1 条。红阶段（旧源码 + 新断言）实测 **modules 7/13（6 FAIL）、libpath 4/5（1 FAIL）、bootstrap 23/23 未红** —— `bootstrap` 那 16 条断言输出的诊断本来就带位置，收紧只是把「碰巧对」变成「改坏了会红」。所以用例数仍为 142，只有断言的可验证强度变了。

> 本轮新增 3 条 `bootstrap` 用例（TC-0016，套件 20 → 23）：`stage1_limit_tokens`（合法程序 + 66 500 个 `;`，断言 `error: too many tokens (limit 65536)` + 非零退出 + 不留半成品 `.asm`）、`stage1_limit_locals`（513 个局部变量）、`stage1_limit_globals`（257 个全局变量）。**红阶段实测**：给旧 `stage1.exe` 跑这三条，三条全 FAIL 且描述均为 `silent truncation: exit=0, asm written`——产物照写、退出码 0、没有任何诊断，正是 NFR-05 禁止的静默截断。

> 本轮新增两条 `asm` 用例：`asm/inline_asm_features`（`run`，块内标签 + 条件跳转 + `lock` 前缀 + `lea` 后索引寻址 + 符号位移 + `;` 分隔 + 块注释，期望输出 `100/25/30`）与 `asm/inline_asm_symbol_index`（`compile_error`，锁住「符号不得与寄存器混用」）。后者来自实测：`[sym + rcx*4]` 与 `[rax + sym]` 在 Windows x64 下生成 ADDR32 重定位，链接期 `LNK2017` 失败，所以渲染器改成显式拒绝并给写法。

> 之前的 5 条 `compile_error` 断言带 `文件名:行:`（`:6` / `:7` / `:8`），锁住「块内相对行 + `asm` 关键字行」的换算——把 asm 块整体下移一行，断言即转红。

> 全程仍逐条打印 `[safe-delete][SAFE_DELETE_BULK_CONFIRM_REQUIRED]`（删除配额钩子拦下 `tests/_test_tmp` 清理）与 `vcvars64.bat` 内 `reg.exe` 被安全策略拦下，均不影响编译与判定（RISK-13/RISK-14 同源）。

> **本轮复现了一次单例假失败**（`2026-11-17T22:36`）：首次 `.\verify.ps1` 报 `bootstrap/bootstrap_test` 为 `[TIMEOUT after 60s]`（138/139），套件单跑 20/20、随后带环境重跑全量 139/139。该用例内部要链式启动多次编译，本次入口先打了 `VS tools not found; running setup_env.ps1`，`matumc` 退回每次编译 `call vcvars64.bat`，被拉黑的 `reg.exe` 又让 `LIB`/`PATH` 导出不全——与 §5「单次全量稳定性」那条同源。**看到单例失败先复跑该套件**，本次不是回归。

> 更早几轮的耗时差异（01:47 的 131/131、01:39 的 237 秒等）同样来自宿主删除配额，不是编译器性能指标，本表不重复。

> TC-0011 把两个规模用例提到 5000，`limits` 套件单跑从约 8 秒升到约 15 秒：5000 规模文件各需约 2.5 s 编译，另外测试运行器为报告采集中间表示会再编译一次（`--tokens --ast --ir`，输出 6.2 MB / 2.6 MB）。
>
> TC-0012 之后这两条用例的编译与运行都明显变快（大 `main` 的帧从 48 KB / 80 KB 降到 16 B / 32 B，写入不再穿过几十个栈页），但套件耗时仍受中间表示采集支配，没有单独复测。

> **这条基线有一个前置条件：`bootstrap/stage1.exe` 必须存在。** `bootstrap` 套件的 stage1 段（13 个用例）由 `if (Test-Path $RootDir\bootstrap\stage1.exe)` 守卫，而 `bootstrap/` 整个目录被 `.gitignore` 忽略。**没有 `stage1.exe` 时总数会少 13 个**（`bootstrap` 变成 10/10，总数 145 → 132），这不是回归，是条件跳过。跑全量前先确认 `.\bootstrap.ps1 -NoClean` 跑过；`test.ps1` 现在会自己 `[warn]` 提示（TC-0006），不必靠人比对数字。

> **历史**：同日的 14:29 与 14:36 两次用 Release 产物复跑全量都失败——第一次被宿主删除配额拦下（BUG-004），第二次在 `datatypes/test_integer_cast` 处僵死 16 分钟（BUG-009）。两条根因均已修复（TC-0004），上表是修复后的结果。

| 套件 | 通过/总数 | 套件 | 通过/总数 |
| --- | --- | --- | --- |
| arrays | 5/5 | jsonc | 6/6 |
| asm | 12/12 | layout | 13/13 |
| basics | 11/11 | libpath | 5/5 |
| bootstrap | 25/25 | limits | 5/5 |
| checksum | 6/6 | lockfile | 17/17 |
| class | 16/16 | manifest | 15/15 |
| compiler_pkg | 20/20 | memory | 5/5 |
| control_flow | 1/1 | modules | 20/20 |
| datatypes | 35/35 | multimod | 8/8 |
| defer | 4/4 | must_use | 5/5 |
| depspec | 24/24 | os_primitives | 49/49 |
| depverify | 9/9 | refs | 15/15 |
| fetch | 10/10 | registry | 12/12 |
| freestanding | 9/9 | rom8086 | 15/15 |
| functions | 14/14 | strings | 2/2 |
| generics | 9/9 | sys_exec | 1/1 |
| git | 8/8 | unsafe | 18/18 |
| io | 3/3 | x64_os | 16/16 |
| ir_ssa | 14/14 | | |
| **合计** | **454/454**（2026-12-21T20:03:17+08:00 实测，TC-0110；451 → 454 来自 TC-0110 `ir_ssa` +3） | | |

> 389 → 395 的差额来自 TC-0097 在 `functions` 新增的 3 个正例与 3 个负例（套件实测 8→14；表内旧值 5/5 是历史口径，已按本轮实测改为 14/14）。

> 382 → 386 的差额全部来自 TC-0095 在 `x64_os` 新增的 4 条 PMM 用例（C11 2 + L2 2）。

> 378 → 382 的差额全部来自 TC-0094 在 `x64_os` 新增的 4 条异常用例（C11 2 + L2 2）。

> 349 → 378 的差额全部来自 TC-0093 在 `os_primitives` 新增的 29 条原子/屏障用例（C11 15 + L2 14）。

> 270 → 329 的差额涵盖 TC-0047 之后各批新增用例（317 → 329 的 +12 来自 TC-0086～0089 的 `rom8086`/`compiler_pkg`/`freestanding`/`x64_os` 等，以及 TC-0090 的 `x64_os_l2` 3 条）。本表按实测更新；历史各批的具体分配见 §7 变更记录与各任务卡。

> 152 → 153 是 `rom8086` 套件（TC-0020）：新增 `s3_ram`（可写数据段 5 项逐字符）、`image`（64KB + 校验和 + 复位向量 + 数据镜像契约）、`reject_local_address`（取局部地址），删掉 `reject_write_global` 与 `reject_deref_write`（写门禁已撤销，负向用例失去意义）。145 → 152 是 `rom8086` 套件（TC-0019）。139 → 142 的差额全部来自 `bootstrap` 套件（TC-0016）：容量超限的 3 条 stage1 用例。更早 132 → 139 的差额全部来自 `asm` 套件（TC-0015）：5 条 `compile_error` + 1 条正向 `inline_asm_features` + 1 条 `inline_asm_symbol_index`。再往前 131 → 132 是 `limits/test_big_frame_locals`（TC-0012）：600 个局部变量撑出 4 832 B 帧，因为槽位复用之后 6000 条语句的 `main` 帧只有 16 B，`test_many_statements` 不再走 `emit_stack_alloc` 的探测分支，BUG-011 的回归证明会失效——局部变量不参与复用，所以由它接住这段覆盖。
>
> TC-0011 把两个规模用例的规模从 300 符号 / 1100+300 字面量提到 **5000 结构体 / 5000 枚举常量 / 5000 全局变量 / 5000 函数**与 **5000 字符串 + 5000 浮点字面量**，期望输出相应改为 `7/4999/4999/4999` 与 `lit4999/4999.5`。
>
> `limits/test_runaway`（TC-0005）仍在：它编译一个 `while (1 == 1)` 恒真循环，`TimeoutSec = 2`，`ExpectExit = -1`，期望输出 `[TIMEOUT after 2s]`。这条用例把「超时保护失效」变成了可见的失败——机制被改回死等时，它会挂住而不是假装通过。
>
> 该用例的循环确实挂在被测程序里，不是被编译器优化掉：直接启动编译产物，3 秒后仍未退出（手动 `Kill()` 结束）。

报告产物：`tests/test_reports/results.json`、`tests/test_reports/report.html`（均 gitignore）。

> 本次运行全程删除配额耗尽，测试运行器在**每个套件进程**里首次清理失败时打印一次 `[warn]` 后短路上报，**继续跑完全部 145 个用例**。修复前同样的条件会把测试中断在 `asm` 套件。

## 4. 文档门禁

| 检查 | 结果 | 命令 |
| --- | --- | --- |
| 入口汇总（干净工作区） | `VERIFY OK（docs-only）`，退出码 0 | `.\verify.ps1 -DocsOnly` |
| 文档一致性 | 0 error / 0 warning | `python tools/check_docs.py` |
| 门禁自检 | `SELFTEST OK：9/9` | `python tools/check_docs.py --selftest` |
| 版本锁 | 0 error（比对 **89** 份已纳入版本锁的文档） | `python tools/doc_version.py --check` |
| 文档站点 | 与 `docs/site/` 产物一致（**92** 页；注意 `--check` 在 `docs/site/` 不存在时直接报错，`-Clean` 之后要先跑一次 `gen_docs_site.py`） | `python tools/gen_docs_site.py --check` |

**版本锁已进入真实周期。** 2026-11-15 的两条提交（`a2063d9`、`bce50f7`）把 46 份受控文档纳入 HEAD，此后改动正文必须同步升版。已做负向验证：给 `01-charter.md` 追加一行注释而不升版，`doc_version.py` 报

```
ERROR docs/01-charter.md: 文档内容已变更但未升级版本（HEAD 0.1），
      请运行 python tools/doc_version.py --bump docs/01-charter.md
```

回滚后恢复 0 error。结论：这条规则**会拦人**，不是只打印绿字。

## 5. 未验证面（必须与上面的绿并列来看）

| 项 | 状态 | 依据 |
| --- | --- | --- |
| 自举的**默认路径**（自动 `-Clean`） | **受限环境下不完整** | `.\bootstrap.ps1` 在清理 `tests/_test_tmp` 时被宿主删除配额拦下（BUG-004），`-Clean` 报 `Clean INCOMPLETE` 后按设计继续；固定点本身已由 `-NoClean` 路径验证通过（§2 末行） |
| 自举产物长期留存 | **不留存** | `bootstrap/` 被 `.gitignore` 忽略，是再生物；固定点的证据是每次运行的 SHA256，不是产物文件 |
| 回退路径（`PATH` 无 `ml64`/`link` 时仍 `call vcvars64.bat`） | **已验证可完成**（2026-11-15T16:05） | 把 `PATH` 剥成只剩 `C:\Windows\System32;C:\Windows`、`LIB` 清空后编译：`--verbose` 无 `skipping vcvars64.bat`，说明走的是回退分支；`vswhere` 用全路径（`ProgramFiles(x86)`）定位 `vcvars64.bat`，不依赖 `PATH`；产物链接成功且运行输出正确（`control_flow` 用例 `1/1/1/10/1/1`）。耗时 1.8–2.7 s（5 次）。**同一分支也再现了 BUG-009**：一次 4 s 预算的运行被 `ml64/link exceeded 4000 ms` 中止（exit 1），即 vcvars 偶发拖过预算 |
| GAS 生成物语法（历史路径） | **仅作历史证据，不代表当前 Linux 后端** | 早期用 MSYS2 GNU as 汇编旧 GAS 输出；当前 Linux 汇编路径采用 Tatum native（TC-0129/TC-0130），相关支持边界分别按任务卡追踪 |
| 内联汇编的 GAS 渲染 | **语法层已验证，同样只作历史证据**（GAS 不再是交付目标） | 用 `src/platform/linux/` 替掉平台层编出临时 `matumc_gas.exe`，`-S` 产物里内联块渲染为 `mov dword ptr [rip + matum_g_value], eax`；该 `.s` 交 MSYS2 的 GNU as（binutils 2.47）汇编**零报错**。运行时行为仍未取证（同下一行的 RISK-02） |
| 内联汇编助记符 | **不做白名单校验**（设计决定） | `src/backend/inline_asm.c` 只校验块内**结构**（操作数形状、宽度可推断、拒绝伪指令/`ptr`/`%reg`），助记符原样透传；安全边界见 `08-security-privacy.md` §3 |
| asm 块的 golden 汇编 | **无法入库** | `tests/asm/*.asm` 被 `.gitignore` 的 `*.asm` 规则忽略，金标准只能现生成后人工比对（本轮已比对 MASM 段：`mov dword ptr [matum_g_value], eax`） |
| Linux x86_64 自举 | **L1/L2 固定点已验证；全量运行套件和 macOS 未验证** | `python3 tests/bootstrap_linux/test.py` 覆盖 GCC stage0、Tatum native 默认与 NASM 兼容回退；该结果不代表 Linux 全量测试，也不代表 macOS/Mach-O 支持 |
| 全新机器首次构建 | **未验证** | 本轮修复依赖本机 `ninja` 存在；缺 Ninja 的回退路径会触发 MSBuild 重复键问题（RISK-13） |
| 自举前端规模上限 | **门槛是输入文件 131071 字节，不是符号条目数**（2026-11-16T01:47 实测） | 5000 符号文件（474 853 字节）直接 `error: input file exceeds 131071 bytes`（显式拒绝，非静默截断）；900 符号（81 743 字节）与 300 符号（27 143 字节）都能完整编译，产物里 `g899`/`fn899` 均在。**推论**：GAP-02 记的 `glob_*`/`fn_*` 256 上限已不是最先撞到的天花板，5000 规模的常驻用例只能经 C 版编译器取证（RISK-09）。**TC-0016 之后补一条反向证据**：定长表轻微超限时旧实现不报错而是写进相邻数组，且写入/读取用同一套映射所以"自洽"——600 局部变量、70 结构体、1 600 全局变量全部 exit 0；可见的破坏来自写入时机不同步的组（66 000 个 `;` 让 `answer PROC` 从产物里消失，退出码仍是 0）。现在写入点会报 `error: too many … (limit N)` 并 exit 1，上限表登记在 `06-low-level-design.md` §1.2 |
| 诊断位置的覆盖边界 | **模块/语义/词法/语法四类已带位置，程序级错误故意不带**（TC-0017 收口） | 有源位置的诊断一律 `<文件>:<行>[:<列>]: error: <原因>`，`compile_error` 断言同形（三个套件共 25 条全部带 `文件名:行:`）。仍然只有 `error: <原因>` 的三类都是「没有源文件可指」：配置/命令行/库搜索路径失败、`canonicalize` 失败、内存不足；`parse failed` 汇总行也不带行号，因为它下面已有一条带位置的详细诊断。口径写在 `06-low-level-design.md` §6 | `\test.ps1` 全量；`src/module.c` 内 `grep 'diag_error' | grep ', 0, 0'` 只剩上述 4 处 |
| 16 位 8086 ROM 目标 | **到 S3b 子集 + 数据段预算守卫**（TC-0021，2026-11-18；TC-0023，2026-12-10） | 能证明的是：`--target=8086-rom` 产出的 64KB 镜像在 Bochs 里执行我们自己的代码（控制流、函数调用、可写 RAM 数据段、8086 指令覆盖、跨段访问与 `INT 10h` 调用），且镜像满足 64KB / 校验和 / 复位向量契约；数据镜像终点 `0xE000` 放行 / `0xE001` 拒绝已用 Bochs 正反用例锁住。**不能**证明的是：结构体、堆、浮点、`String`、`print`（外部函数一律编译期拒绝）、寄存器分配（每条 IR 都经栈槽中转）、真实硬件时序；**中断服务程序还没有**——本目标目前靠调用 VGA ROM 的 POST 入口装 IVT 来借用它的 `INT 10h`，我们自己的 handler（`iret` 结尾、不走函数序言）与 `INT 13h/16h/19h`、`0F000h` 布局细化都属 S3c，契约见 `06-low-level-design.md` §11 |
| 提交门禁（`pre-commit`） | **已在真实提交中被调用**（2026-11-15T16:52） | 2026-11-15T15:41 先用 `git hook run pre-commit`（走 git 自己的 hook 解析）做双向验证：干净时 `[pre-commit] OK`、退出码 0；给 `01-charter.md` 追加一行而不升版后退出码 1 并报 `文档内容已变更但未升级版本`；`git checkout --` 还原后回 0。随后真实提交 `dac17c6`（T-05）时钩子**确实执行**：`[pre-commit] check_docs` → `doc_version` → `[pre-commit] OK`，退出码 0。注意钩子只拦文档门禁，代码验证仍要求人工跑 `verify.ps1`（钩子自己会提示这一点） |
| 验证入口的退出码 | **可信**（2026-11-15T17:19 修复后） | `build.ps1` 曾吞掉 `test.ps1` 的 `exit 1`，导致 `verify.ps1` 在测试红时打 `VERIFY OK`（BUG-010）。已补 `$LASTEXITCODE` 冒泡并双向验证：3 个用例编译超时 → `build.ps1` 返回 1 → 正向全量 130/130 返回 0 |
| 单次全量的稳定性 | **存在偶发单例假失败** | 2026-11-15T17:00 那次 `limits/test_runaway` 在编译阶段撞满 60 s 上限而 FAIL，同二进制单独重编 2.2 s、套件复跑 3/3。诱因在环境（`setup_env.ps1` 的 `vcvars64.bat` 调被拉黑的 `reg.exe`，被拦时导出的 `LIB`/`PATH` 可能不全，matumc 退回每次编译都走 vcvars）。**看到单例失败先复跑该套件，再判断是否回归**；超时保护只会中止，不会静默放过。`2026-11-17T22:36` 复现同类一次：`bootstrap/bootstrap_test` 报 60 s 超时，单跑 20/20、重跑全量 139/139 |
| 次要工具链（GCC 16.2） | **已验证：构建 + 全套件**（2026-11-15T17:45） | 用 MSYS2 的 `mingw-w64-x86_64-gcc 16.2.0` 配 CMake/Ninja 重建 `matumc.exe`（288 478 字节）：**0 error / 22 warning**（16 条 `-Wformat-truncation`、6 条 `-Wunused-function`），产物运行 `control_flow` 输出与 `ExpectOutput` 一致；逐套件跑完 15 个套件得 **130 PASS / 0 FAIL / 全部 exit 0**。这条只证明「同一平台换编译器仍成立」，**不是跨平台证据**（目标仍是 Windows/PE、仍走 MASM）；GCC 也不进 `04-tech-selection.md` §3 的必需工具链（TC-0009） |
| 大栈帧程序（单函数栈帧 ≥ 4 KB） | **已验证修复**（2026-11-16T01:40） | Windows 的栈按需提交，序言一次性 `sub rsp, N` 会跳过 guard page，深处写入落进未提交页 → `0xC0000005`，且随进入函数时已提交页数随机发作（BUG-011）。修复前 6000 条语句的程序 **6/6 崩**；`x64_ir.c` 改为帧 ≥ 4096 时逐页探测后 **6/6 通过**，并加入常驻用例 `limits/test_many_statements`。小帧程序汇编**逐字节未变**（`control_flow` 的 `.asm` SHA256 前后同为 `19DAB1AC…1CB3`） |
| 栈帧大小（帧膨胀） | **已治理**（TC-0012，2026-11-16T02:20） | 临时值槽位改为按活跃区间复用后，`main` 的帧从 48 032 B（6000 语句）降到 **16 B**、80 048 B（10 006 语句）降到 **32 B**，`jsonc` 的 `parse_object` 1 368 B → 72 B。帧现在随「同时在用的变量数」而非语句数增长（RISK-16 关闭）。大帧路径仍由 `limits/test_big_frame_locals`（600 local → 4 832 B）覆盖 |
| 栈槽复用的**语义等价性** | **以行为为准，未做指令级比对** | 验收口径是「全量 132 用例的输出与期望不变 + 固定点自洽」，没有逐用例比对「复用前后的指令序列只差偏移」。理由是区间分配会改变偏移、可能连带改变某些指令的编码选择，指令级比对会引入大量噪声；语义风险由既有 132 个用例（含结构体按值、String、类、递归、重载）承担 |
| 换编译器版本后的一致性 | **已验证（2026-12-10）** | MSVC 14.51 → 14.52 重建后：全量仍 156/156，固定点仍 `0580094…F02CD`。**没验证的**是"换主机/换 SDK 版本"——Windows SDK 仍为 10.0.26100.0，未做跨 SDK 比对 |

## 6. 复现命令

```powershell
# 1) 环境（必须；否则 cl/ml64/rc 不在 PATH，SDK 头文件与库也不在搜索路径）
. .\setup_env.ps1

# 2) 构建（脚本自动选 Ninja 生成器；无 Ninja 时回退 VS 生成器）
.\build.ps1 -SkipTest

# 3) 自举固定点（stage1/stage2 汇编 SHA256 必须相等）
#    必须在跑全量之前：bootstrap/stage1.exe 存在与否决定 bootstrap 套件是 23 个还是 10 个用例
#    -NoClean 跳过清理：默认路径会在 tests/_test_tmp 的批量删除处被宿主配额拦下（BUG-004）
.\bootstrap.ps1 -NoClean

# 4) 测试（当前实测数字见 §1「最近一次实测」；rom8086 需要外部 nasm + bochs、
#    bootstrap 套件需要 bootstrap/stage1.exe，缺任一即为条件跳过而非回归）
.\test.ps1

# 5) 白名单清理（只删 build/、tests/test_reports/、tests/_test_tmp/、docs/site/）
.\build.ps1 -Clean

# 6) 文档门禁
python tools/check_docs.py
python tools/check_docs.py --selftest
python tools/doc_version.py --check
python tools/gen_docs_site.py --check
```

超时与清理的行为（TC-0004 之后）：

- 编译单步超过 `MATUM_MASM_TIMEOUT_MS`（默认 60000）会被中止并报 `ml64/link exceeded ... ms`，不再无限等待。
- 单个用例运行超过 `MATUM_RUN_TIMEOUT_SEC`（默认 60）会被杀掉，结果标为 `[TIMEOUT after Ns]` 并判 `FAIL`。用例可用 `TimeoutSec` 单独覆盖（TC-0005：`limits/test_runaway` 用 2 秒）。
- 临时文件清理失败（如宿主删除配额耗尽）只打印一次 `[warn]`，**测试继续跑完**；此时 `tests/_test_tmp` 会留下残留，属预期。

## 7. 变更记录

| 时间 | 变化 | 证据 |
| --- | --- | --- |
| 2026-12-25（未提交） | **TC-0152 `core.memory` 零堆 UTF-8 原语集（计划 T1a）**：`src/lib/memory.mtm` 下沉 `utf8_validate` 并新增 `is_valid_scalar` / `utf8_char_len` / `utf8_encode_rune` / `is_char_boundary` / `utf8_decode_next` / `utf8_decode_lossy_next` / `str_len_chars` / `str_eq` / `str_starts_with` / `str_ends_with` / `str_find_byte` / `str_find_str`（零堆，读 `Str.ptr` 标 `unsafe`）；`src/lib/buffer.mtm` 改 `import "memory"` 并删除本地校验实现；`tests/memory/` 新增 `test_utf8_primitives`、`test_utf8_views`（红 7/9 → 绿 9/9），`tests/freestanding/test.py` 新增 `core_utf8_no_heap`。受控文档同步：`plan/type-system-and-utf8-plan.md` 0.1→0.2（§8 执行状态）、`design/memory.md` 0.3→0.4、`implementation/memory-implementation.md` 0.3→0.4、`07-traceability.md` 0.71→0.72、`status.md` 0.140→0.141 | `.\test.ps1 -Category memory -NoReport`（红 7/9 → 绿 9/9）、`.\test.ps1 -Category freestanding -NoReport`（28/28）、受影响套件 `modules`/`jsonc`/`strings`/`allocator` 退出码 0、`.\verify.ps1`（646/646 `VERIFY OK`，exit 0）、`.\bootstrap.ps1 -NoClean -Mode all`（L1 `14553AE1…8DD047`、L2 12 模块固定点一致）、`.ai/task-cards/TC-0152-t1a-core-zero-heap-utf8-primitives.md` |
| 2026-12-25（未提交） | **TC-0141 锁写入与 `--locked` / `--frozen`（ADR-0045 / ADR-0046）**：新增 `tests/lockwrite/` 15 条（先红 0/15 → 后绿 15/15）；`src/lockfile.c/h` 增 `lockfile_write` 并按 ADR-0046 扩展叶子 `name`/`version` 取值域与跨字段一致性校验，`src/depclosure.c/h` 增 `depclosure_write_lock`（闭包快照 + 逐包复算 checksum），`src/depverify.c/h` 增 `depverify_check_quiet` / `depverify_frozen`，`src/platform/platform.h` + Windows/Linux 平台实现增 `platform_rename_replace`（I-12），`src/main.c` 增三个 CLI 开关。受控文档同步：`00-index.md` 0.39→0.40、`adr/README.md` 0.36→0.37、新增 ADR-0046 0.1、`0045` 0.1→0.2、`06-low-level-design.md` 0.49→0.50、`07-traceability.md` 0.70→0.71、`roadmap.md` 0.64→0.65、`status.md` 0.139→0.140、`risks.md` 0.13→0.14（RISK-22/23 复审 + RISK-24） | `.\test.ps1 -Category lockwrite -NoReport`（红 0/15 → 绿 15/15）、`.\test.ps1 -NoReport`（580/580，exit 0）、`.\verify.ps1`（596/596 `VERIFY OK`，exit 0；Tatum `build/release/bin` 在 PATH）、`.\bootstrap.ps1 -NoClean -Mode all`（L1 `14553AE1…8DD047`、L2 12 模块固定点一致）、`.ai/task-cards/TC-0141-lock-writing-and-locked-frozen.md` |
| 2026-12-21T20:03:17+08:00 | **TC-0110 C1 第六切片 SSA（String by-value + new/delete + 原子/易变内建）（ADR-0029，Accepted）收口（已入库 `9462564`）**：把 `--ssa` 双发射扩展到三类——String by-value（字符串字面量 `TYPE_STRING` 入 SSA 值白名单 + `__str_len`/`__str_slice` 内建 `IR_INTRINSIC`）、`new`/`delete`（`IR_NEW` → `new` 带结构体总大小 imm、`IR_DELETE` → `delete`）、原子/易变内建（`volatile_read`/`volatile_write`/`atomic_load`/`atomic_store` → `load_ind`/`store_ind` + `IRF_VOLATILE`/`IRF_ATOMIC` 标志、`atomic_fetch_add`/`atomic_exchange`/`atomic_cmpxchg` → `atomic_compare_exchange`、`memory_barrier`）。`ssa.c` 打印扩展 `IR_INTRINSIC`/`IR_DELETE`/`IR_ATOMIC_CMPXCHG` 渲染与 `IRF_VOLATILE`/`IRF_ATOMIC` 后缀，`irgen.c` 各类路径补 SSA 双发射；字符串/类实例本身仍内存驻留，普通函数 `String` 实参 by-value 传参与结构体 sret 仍不发射 SSA。`tests/ir_ssa/` 新增 `test_ssa_string`/`test_ssa_new_delete`/`test_ssa_atomic_volatile` 3 条，套件 **11/11 → 14/14**；`.\test.ps1 -NoReport` 全量 **451→454**（+3）；根 bootstrap 固定点 `stage1.asm`==`stage2.asm`（SHA256 `14553AE1…8DD047` 与 TC-0109 一致），L2 自举 12 模块固定点一致。受控文档：`06-low-level-design.md` 0.32→0.33（§2.1 第六切片）、`07-traceability.md` 0.48→0.49（FR-22 行）、`status.md` 0.124→0.125（本条目）。未引入 phi、未改后端、未退役线性 IR、未做优化 pass、未改 L2 前端。 | `.\test.ps1 -Category ir_ssa -NoReport`（14/14）、`.\test.ps1 -NoReport`（454/454）、`.\bootstrap.ps1 -NoClean`（固定点 `14553AE1…8DD047`）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`python tools/doc_version.py --check`（0 error）、`.ai/task-cards/TC-0110-c1-irgen-ssa-string-newdelete-atomic.md` |
| 2026-12-21T16:05:11+08:00 | **TC-0109 C1 第五切片聚合类型 SSA（ADR-0029，Accepted）收口（已入库 `bf065b4`）**：把 `--ssa` 双发射扩展到聚合类型（数组/结构体）的标量访问与值拷贝——数组下标读/写（`load_arr`/`store_arr` 三操作数）、数组元素地址（`elem_addr`）、结构体标量字段读/写（`add_imm` 基址 + 标量 `load_ind`/`store_ind`）、结构体值拷贝（`struct_copy`）。`ssa.h`/`ssa.c` 增 `ssa_block_add_instr_args` 构造器与 `store_arr`/`load_arr`/`elem_addr`/`add_imm`/`store_ind`/`struct_copy` 渲染，`irgen.c` 各聚合路径补 SSA 双发射；数组/结构体本身仍内存驻留，结构体按值传参/返回（sret）、字符串值、`new`/`delete`、defer、asm、原子/易变仍不发射 SSA。`tests/ir_ssa/` 新增 `test_ssa_array`/`test_ssa_struct_field`/`test_ssa_struct_copy`/`test_ssa_agg_flow` 4 条，套件 **7/7 → 11/11**；`.\test.ps1 -NoReport` 全量 **447→451**（+4）；根 bootstrap 固定点 `stage1.asm`==`stage2.asm`（SHA256 `14553AE1…8DD047` 与 TC-0108 一致），L2 自举 12 模块固定点一致。受控文档：`06-low-level-design.md` 0.31→0.32（§2.1 第五切片）、`07-traceability.md` 0.47→0.48（FR-22 行）、`status.md` 0.123→0.124（本条目）。未引入 phi、未改后端、未退役线性 IR、未做优化 pass、未改 L2 前端。 | `.\test.ps1 -Category ir_ssa -NoReport`（11/11）、`.\test.ps1 -NoReport`（451/451）、`.\bootstrap.ps1 -NoClean`（固定点 `14553AE1…8DD047`）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`python tools/doc_version.py --check`（0 error）、`.ai/task-cards/TC-0109-c1-irgen-ssa-aggregates.md` |
| 2026-12-21T14:12:32+08:00 | **TC-0108 引用类型第二切片（ADR-0033 决策 8/9/10，Accepted）双前端收口（已入库 `8adffa6`）**：落地 `borrow(x)`/`borrow_mut(x)` 创建语法（与 `address` 分家，安全操作、要求左值、`borrow_mut` 要求非 `const` 绑定）、解引用安全边界（`dereference` 作用于 `ref(T)`/`mut ref(T)` 安全、作用于 `pointer(...)` 仍须 `unsafe`）与重绑定语义（默认可重赋值、`const` 禁止）；`borrow`/`borrow_mut` 复用 `address` 的 `IR_LEA` 降级链路（不新增 IR 指令、后端零改动），C11 与 L2 双前端锁步同步（I-05）。`tests/refs/` 迁移第一切片写法 + 新增 7 条，套件 **8/8 → 15/15**；`.\test.ps1 -NoReport` 全量 **440→447**（+7）；根 bootstrap 固定点 `stage1.asm`==`stage2.asm`（SHA256 `14553AE1…8DD047` 与 TC-0107 一致），L2 自举 12 模块固定点一致。受控文档：glossary + requirements FR-32 + traceability FR-32 行 + keywords/design/architecture + os-language-plan C5 行 + status.md（本条目）。 | `.\test.ps1 -Category refs -NoReport`（15/15）、`.\test.ps1 -NoReport`（447/447）、`.\bootstrap.ps1 -NoClean`（固定点 `14553AE1…8DD047`）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`python tools/doc_version.py --check`（0 error）、`.ai/task-cards/TC-0108-reference-types-s2.md` |
| 2026-12-21T10:46:27+08:00 | **TC-0107 引用类型第一切片（ADR-0033，Accepted）双前端收口（已入库 `6dfa40b`）**：落地引用类型第一切片——`ref(T)`（只读引用）/`mut ref(T)`（可变引用）、`pointer(immut T)`（只读原始指针）与通用 `const` 限定符（`const T` 解糖为 `immut T`），构成「引用 vs 指针」×「只读 vs 可变」正交双轴；语义点含 `ref(T)`/`pointer(immut T)` 写透禁止、`const` 绑定重赋值禁止、`pointer(T)`→`pointer(immut T)` 隐式宽化与反向显式 `cast`，C11 与 L2 双前端锁步同步（I-05）。`tests/refs/` 新增 8 条（1 正例 + 7 条 `compile_error`），**8/8**；`.\test.ps1 -NoReport` 全量 **432→440**（+8）；根 bootstrap 固定点 `stage1.asm`==`stage2.asm`（SHA256 `14553AE1…8DD047`），L2 自举 12 模块固定点一致。受控文档：architecture/keywords/design/ptrref 规范 + requirements FR-32 + traceability FR-32 行 + os-language-plan C5 行 + status.md（本条目）。未落地（远期 DESIGN-PTRREF）：`ptr` 重命名、切片 `[]T`、后缀解引用 `.*`、`Option<ref T>`。 | `.\test.ps1 -Category refs -NoReport`（8/8）、`.\test.ps1 -NoReport`（440/440）、`.\bootstrap.ps1 -NoClean`（固定点 `14553AE1…8DD047`）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`python tools/doc_version.py --check`（0 error）、`.ai/task-cards/TC-0107-reference-types.md` |
| 2026-12-19T14:38:19+08:00 | **TC-0102 C1 第一切片：块参数 SSA IR 数据结构 + `--ssa` 观察器（未入库）**：按 ADR-0029 决策 1 落地块参数 SSA 数据模型——`src/ir/ssa.h`/`ssa.c`（`SsaProgram`/`SsaFunc`/`SsaBlock`/`SsaBlockArg`/`SsaValue`/`SsaInst`/`SsaTerminator`，全平台无关，I-02 无寄存器名/段名/ABI 常量）+ `ssa_print_program`（`--ssa` 稳定文本）+ `ssa_probe_structured`（受控 if/else 最小 SSA 结构化探针）；`src/main.c` 新增 `--ssa` 与 `--tokens`/`--ast`/`--ir` 并存互不干扰（FR-22）；`src/codegen.c`/`codegen.h` 新增 `codegen_dump_ssa`（开关关闭即早退，默认零影响）。本切片只落「数据结构 + 观察器 + 结构化探针」，不引入临时桥梁，SSA 构造与真实 `irgen` 直出（决策 2）留待后续切片。测试：`tests/ir_ssa/` 新增 `ssa_expect` 断言（`block`/`br`/`jump`/`%arg`/`ret`），`test_runner.ps1` 采集 `--ssa`、`gen_html.js` 报告新增「块参数 SSA」折叠区。红阶段 `ir_ssa` 0/1；绿阶段 `ir_ssa` 1/1、`.\verify.ps1` **408/408 `VERIFY OK`**（文档门禁 0/0/0）；根 bootstrap 固定点 `stage1.asm`==`stage2.asm` SHA256 `14553AE1…8DD047`，与无 SSA 改动时逐字节一致（本切片零影响）。**顺手修复 TC-0099 遗留**：`matumc.mtm` 15 处 `type` 参数名与 `TOK_TYPE` 关键字冲突致 bootstrap 固定点验证失败，统一改 `ty`（`add_token` 用 `tok_type`），函数名/数组名不动，记 BUG-020。受控文档：`06-low-level-design.md` 0.27→0.28（§2.1 + §7 `--ssa` + §9 报告）、`07-traceability.md` 0.39→0.40（FR-22 行）、`status.md` 0.114→0.115（本条目）。 | `.\test.ps1 -Category ir_ssa -NoReport`（红 0/1 → 绿 1/1）、`.\verify.ps1`（408/408 `VERIFY OK`）、`.\bootstrap.ps1 -NoClean`（固定点 `14553AE1…8DD047`）、`python tools/doc_version.py --check`（0 error）、`.ai/task-cards/TC-0102-c1-block-argument-ssa-ir.md`、`.ai/bug-log.md` BUG-020 |
| 2026-12-19T12:32:46+08:00 | **范围冻结：x64 OS 内核实现转 atalanta**：按 `.trae/rules/project_rules.md` 范围边界，matum 专注语言本身，x64 OS 内核实现（内存管理、调度、驱动、VGA/PIC/ISR 等实际实现）不属于本项目范围，归属 atalanta 项目（待建仓）。路线图 T-20 剩余子项（高半核迁移）、T-21（定时器/多任务调度/Ring 3 用户态）、T-22（存储驱动/文件系统/用户程序加载）标记为「转atalanta（待建仓）」；`--target=x64-freestanding` 保留为语言级能力（编译器生成裸机目标代码），测试中的内核风格代码仅作为验证裸机代码生成能力的夹具，不构成内核实现。本轮仅文档改动（`roadmap.md` 0.54→0.55、`status.md` 0.113→0.114），无源码/测试改动，固定点与全量数字未复跑。 | `.trae/rules/project_rules.md`、`plan/roadmap.md` T-20/T-21/T-22 |
| 2026-12-19T11:31:42+08:00 | **TC-0101 T-19e 泛型直接覆盖（已入库 `4264b11`）**：消除 TC-0099 §11 偏离项 1/2。① `tests/scripts/test_runner.ps1` 新增 `asm_expect` 类型（`-S -c <tmp.asm>` 两次编译、断言 `ExpectAsm` 出现次数与两次 `__T<8hex>` 符号集合一致）；新增 `tests/generics/test_generic_symbol_a/b.mtm`（两个独立编译单元实例化 `id(42)`/`id(7)`，断言 `id__Tcaa7f4a5`）与 `err_infer_type_arg.mtm`。② C11 `src/ir/irgen.c` `infer_type_args()` 对未见类型参数返回 NULL，触发固定文案 `cannot infer type arguments for generic function`。③ L2 `compiler/src/codegen_x64.mtm` 补齐泛型函数单态化：收集 `gen_role=3` 模板、函数内调用点推断实参（字面量/字符串/浮点/单目负号/局部与参数类型/嵌套泛型调用结果）、克隆 AST 并替换类型参数 token、`base__T%08x` 符号、调用点改写与 `cannot infer`/`conflicting inferred types` 诊断；`parser.mtm` 修正泛型函数返回类型为 `T` 时覆写模板标记 `gen_role=3`/`gen_tok_first` 的缺陷；`main.mtm` `-S -c <path>` 与 C11 对齐；`emit_unit_mod` 扩展 src 后后续比较统一指向扩展缓冲。红阶段：C11 8/9（`err_infer_type_arg` 失败）、L2 stage3 6/9（新增 3 条全败）；绿阶段双前端各 9/9，`.\verify.ps1` **407/407 `VERIFY OK`**，L2 固定点 12 模块 SHA256 一致。受控文档：`07-traceability.md` 0.38→0.39（FR-31 补 TC-0101 直接覆盖证据）、`roadmap.md` 0.53→0.54（T-19 条目更新）、`status.md` 0.112→0.113（本条目）。 | `.\test.ps1 -Category generics -NoReport`（C11 9/9）、`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category generics -NoReport`（L2 9/9）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`.\verify.ps1`（407/407 `VERIFY OK`）、`.ai/task-cards/TC-0101-t19e-generics-direct-coverage.md` |
| 2026-12-19T11:05:28+08:00 | **TC-0099 T-19 单态化泛型双前端收口（已入库 `d4e0d2b`）**：在已入库的 C11 实现（`11aa4db`）之上补齐 L2 自举前端，I-05 锁步达成。`compiler/src/ast.mtm` 给 `AstNode` 加 `gen_role`/`gen_tok_first`/`gen_tok_count`/`gen_body` 泛型元数据；`lexer.mtm` 加 `tok_append()` 合成 token；`parser.mtm` 支持 `type Name[T] = struct {...}`（gen_role=1）与无参别名（gen_role=4）、泛型函数 `[T]`（gen_role=3）、方括号类型实参（gen_role=2，区间存 `gen_tok_first`/`gen_body`，避开 VAR_DECL 对 `a/b` 的初值覆盖）、模板内类型参数引用（gen_role=5）、turbofish 固定文案诊断；`codegen_x64.mtm` 在 `emit_unit_mod` 发射前新增单态化 pass——扩展源码缓冲追加合成名尾区（原 token 偏移不变）、类型实参规范串归一、FNV-1a 32 位 `__T<8hex>` 名、克隆模板 struct 替换字段类型参数并注册实例、无参别名使用点改写、类型实参个数/unknown type 诊断；无泛型节点时 pass 为 no-op 保护固定点。修复 C11 与 L2 后端对局部数组 `dereference(arr+k)` 缩放不一致导致的自举差异，改为 `arr[k]` 方括号索引。受控文档：`07-traceability.md` 0.37→0.38（FR-31 缺口→已交付）、`roadmap.md` 0.52→0.53（T-19 待开卡→已落地）、`status.md` 0.111→0.112（本条目），任务卡 TC-0099 转 Completed。全量 **404/404 `VERIFY OK`**，双前端泛型各 6/6，L2 固定点 12 模块一致。 | `.\verify.ps1`（404/404 `VERIFY OK`）、`.\test.ps1 -Category generics -NoReport`（C11 6/6）、`.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category generics -NoReport`（L2 6/6）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`python tools/doc_version.py --bump` |
| 2026-12-18T15:10:04+08:00 | **ADR-0028 单态化泛型（L3，Accepted）**：`docs/adr/0028-monomorphized-generics.md` 0.2——评审修正背景事实错误（C11 与 L2 前端均从未实现参数化类型），落地 `type` 关键字声明参数化类型别名（`type Vec[T] = struct { ... }`，无参退化 `type Name = <type-expr>`）与泛型函数（`function name[T]` 后接值参数表和返回类型）、方括号类型实参（仅限类型位置 `Vec[i32]`，值位置无 turbofish、实参从实参推断或局部标注 `let v: Vec[i32]`）、`__T<hash>` 符号名编码（类型实参规范串的 FNV-1a 32 位、8 位小写十六进制，确定、无路径、无时间戳）、`irgen` 阶段单态化展开（发射阶段只见完全实例化的具体类型）；解禁宪章 §3.2「泛型」Non-goal。同步：`01-charter.md`（non-goal 表移除泛型）、`02-glossary.md`（新增「单态化」「类型参数」「泛型实例」术语与 `__T<hash>`）、`03-requirements.md`（新增 FR-31）、`05-high-level-design.md`（双前端对照表与 irgen 数据流）、`06-low-level-design.md`（§5 命名契约追加 `__T<hash>`）、`07-traceability.md`（FR-31 行，标「缺口」）、`adr/README.md`（0028 转 Accepted）、`plan/os-language-plan.md`（B7 行）、`plan/roadmap.md`（T-19 追加单态化泛型，待开卡 TC-0099）、`plan/status.md`（本条目）。**仅文档改动，无源码/测试改动**；固定点与全量 398/398 仍为 TC-0098 那轮实测，本轮未复跑。 | `python tools/check_docs.py`、`python tools/doc_version.py --check`、`python tools/gen_docs_site.py --check` |
| 2026-12-18T11:38:50+08:00 | **跨仓交接单收口 ×3（已入库 `a370cba`）**：① `T-19e` 高半核/ELF64 裸机链接由 `tatum` P28 交付，`os-kernel-plan.md` §4/§3 与 `roadmap.md` T-19 ② 同步翻为已交付；② 确认 `tests/x64_os/kernel/isr.asm` 两处保留 `tatum` 原生 `iretq`（无 tatum 侧改动需求），`TC-0091` 收口为 Completed；③ `8086-rom` 走 tatum 时补 `--syntax=nasm`——`src/platform/rom8086/rom8086.c` 与 `tests/rom8086/test.py` 均按「`MATUM_TOOLCHAIN=tatum` 或汇编器名含 tatum」双信号判定，NASM 路径命令行逐字节不变。删除三张已处理 `inbox` 单。全量 `.\verify.ps1` `VERIFY OK`。 | `.\test.ps1 -Category rom8086 -NoReport`（NASM 路径与 `MATUM_NASM=tatum.exe` 路径各 15/15）、`.\test.ps1 -Category x64_os -NoReport`（双前端 16/16）、`.\verify.ps1`（`VERIFY OK`）、`.ai/sessions/SESSION-20261218-02.md` |
| 2026-12-18T09:50:02+08:00 | **TC-0097 T-19c 受限函数指针（未入库）**：按 ADR-0026 双前端同步落地 `function(...): R`、`address(fn)`、`fp(args)` 与 struct 字段回调；C11 新增签名注册表 + `IRF_INDIRECT` + 函数符号 `IR_LEA`，自举前端同步类型解析/间接调用/结构式签名诊断/8086 拒绝；`tests/functions` 新增 3 正例 + 3 负例，C11 14/14、L2 手跑双端正负例一致，固定点 12 模块一致；全量 388/395（7 条 git 用例受宿主 MSYS 命名对象权限错误阻塞，单跑曾 8/8）。 | `.\test.ps1 -Category functions -NoReport`（14/14）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`.\test.ps1 -NoReport`（388/395）、`.ai/task-cards/TC-0097-t19c-restricted-function-pointers.md` |
| 2026-12-17T17:43:30+08:00 | **TC-0096 T-20c VMM 动态映射/解映射（未入库）**：不改编译器源码，仅在 `tests/x64_os/` 落地 4 级页表动态映射/解映射（ADR-0023「OS 标准做法」分支）。红阶段只改 `test.py` 新增 2 条用例（`vmm_self_test` × 双前端），`vmmtest` 落入 `Unknown command`、14 PASS / 2 FAIL。实现：`isr.asm` 新增 `invlpg_addr`（`invlpg [rcx]` + `ret`，特权指令汇编封装）；`kernel.mtm` 落地 `vmm_map_page`/`vmm_unmap_page`/`vmm_self_test` + `vmmtest` 命令（页表条目统一用 64 位指针解引用）；`test.py` 新增第 5 个独立镜像 `os_vmm.img` + Boot 5。`tests/x64_os/` 由 14 条扩至 16 条（C11 8 + L2 8），全量 386→389（另含 `2b6f913` 的 `arrays/test_global_ptr` 回归 +1）。 | `.\test.ps1 -Category x64_os -NoReport`（16/16）、`.\test.ps1 -NoReport`（389/389）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`.ai/task-cards/TC-0096-t20c-vmm-dynamic-mapping.md` |
| 2026-12-17T14:27:45+08:00 | **TC-0094 T-20a 统一异常跳板与诊断转储（未入库）**：不改编译器源码，仅在 `tests/x64_os/` 落地 0～31 号 CPU 异常统一入口（ADR-0023「OS 标准做法」分支）。红阶段只改 `test.py` 新增 4 条用例（`exception_ud`/`exception_pf` × 双前端），`ud`/`pf` 落入 `Unknown command`、6 PASS / 4 FAIL。实现：`isr.asm` 32 个异常 stub（带 Error Code 向量只 push 向量号、其余先 push 0）+ `isr_common_stub`（rax..r15 保存 15 个 GPR、`mov rcx,rbp` 传帧、16 字节对齐 + 32 影子栈、`add rsp,16` 后 `iretq`）+ `read_cr2` + `trigger_ud`（`ud2` 移入汇编规避 L2 inline-asm 白名单拒绝）+ 32 项地址表；`kernel.mtm` 落地 `InterruptFrame`（`#[layout(C)]`）、`isr_dispatch`（`EXC vec= err= rip= cs= rflags=`、`vec==14` 追加 `PF cr2=`、停机）、`idt_init` 覆盖 0～31 号门、`ud`/`pf` 命令。`tests/x64_os/` 由 6 条扩至 10 条（C11 5 + L2 5），全量 378→382。 | `.\test.ps1 -Category x64_os -NoReport`（10/10）、`.\verify.ps1`（382/382）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`.ai/task-cards/TC-0094-t20a-unified-exception-stub.md`、`.ai/sessions/SESSION-20261217-05.md` |
| 2026-12-17T05:03:00+08:00 | **TC-0093 T-19 ② 原子操作与内存屏障内建落地（未入库）**：按 `ADR-0025`（Accepted）双前端同步实现 `atomic_load`/`atomic_store`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`memory_barrier`：`IRF_ATOMIC = 128` + 四条新 IR 指令（dump 为 `load_ind.atomic`/`store_ind.atomic`/`atomic_fetch_add`/`atomic_exchange`/`atomic_compare_exchange`/`fence`）；`pointer(T)` 且 `T` 限 1/2/4/8 字节整数标量，16 条固定诊断文案；x64 内联 `mov`/`lock xchg`/`lock xadd`/`lock cmpxchg` + `sete al; movzx eax, al`/`mfence` 无 helper；8086-rom 对 `IRF_ATOMIC` 显式报错拒绝。`tests/os_primitives/` 扩至 49 条（C11 26 + L2 23）。红阶段 20/49，绿阶段 49/49，全量 378/378，L2 固定点 12 模块一致。 | `.\test.ps1 -Category os_primitives -NoReport`（49/49）、`.\test.ps1 -NoReport`（378/378）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`.ai/task-cards/TC-0093-t19-atomic-and-barrier-builtins.md`、`.ai/sessions/SESSION-20261217-04.md` |
| 2026-12-17T03:51:15+08:00 | **TC-0092 T-19 ① volatile 内建落地（未入库）**：按 `ADR-0024`（Accepted）双前端同步实现 `volatile_read`/`volatile_write`：`IRF_VOLATILE` 标志 + `load_ind.volatile`/`store_ind.volatile` dump；`pointer(T)` 且 `T` 为 1/2/4/8 字节整数标量，6 条固定诊断文案；x64 单条 `mov` 无 helper。`tests/os_primitives/` 新建 20 条（C11 11 + L2 9）。红阶段 0/11，绿阶段 20/20，全量 349/349，L2 固定点 12 模块一致。 | `.\test.ps1 -Category os_primitives -NoReport`（20/20）、`.\test.ps1 -NoReport`（349/349）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`（12 modules）、`.ai/task-cards/TC-0092-t19-volatile-access-builtins.md`、`.ai/sessions/SESSION-20261217-03.md` |
| 2026-12-17T03:18:00+08:00 | **TC-0091 原生 `iretq` 收口（未入库）**：tatum 侧 TC-378（`73d92c4`）已交付且在会话交接里按零写入口径对话回执，本仓将 `tests/x64_os/kernel/isr.asm` 两处 `db 0x48,0xCF` 替换为原生 `iretq`。字节等价已取证：`tatum --syntax=nasm -f win64` 分别汇编两版，`isr.obj` 均 598 字节、逐字节相同。`.\test.ps1 -Category x64_os -NoReport` 双前端 **6/6**，固定点 12 模块一致。跨仓来单保留在 tatum 侧、本仓未替对方删除。 | `.\test.ps1 -Category x64_os -NoReport`（6/6）、tatum `SESSION-20261217-01`、`.ai/task-cards/TC-0091-isr-native-iretq.md` |
| 2026-12-17T02:39:00+08:00 | **TC-0090 T-18 收口（未入库）**：`tests/x64_os/kernel/kernel.mtm` 的字符串由 `String` 改为 `pointer(u8)` + NUL 扫描（两端 ABI 分歧：`address(s)+1` 在 L2 读到乱码长度，`s[i]` 按 8 字节步长）；`tests/x64_os/test.py` 扩展为 C11 与 `l2_stage3.exe` 双组 Bochs 验收。实测 `.\test.ps1 -Category x64_os -NoReport` **6/6（x64_os 3/3 + x64_os_l2 3/3）**，`\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点一致。跨仓向 `tatum/.ai/inbox/2026-12-16-matum-iretq-native.md` 发 `TC-378` 原生 `iretq` 交接单（只新增、未动对方仓其余文件）。 | `.\test.ps1 -Category x64_os -NoReport`（6/6）、`.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2`、`tatum/.ai/inbox/2026-12-16-matum-iretq-native.md`、`.ai/sessions/SESSION-20261217-01.md` |
| 2026-12-15T05:35:00+08:00 | **TC-0041 阶段 3 堆分配与内存原语全量脱敏（未入库）**：`backend_masm.c` 过滤 `malloc`/`realloc`/`free`/`memcpy`/`memmove`/`memset`/`memcmp` 外部声明并在 `.code` 段提供 `kernel32`（`GetProcessHeap`/`HeapAlloc`/`HeapReAlloc`/`HeapFree` + `rep movsb`/`stosb`/`cmpsb`）原生实现；`win_masm.c` 默认 `link` 改用 `/nodefaultlib /entry:matum_start kernel32.lib`（彻底移除 `libcmt.lib`/`libvcruntime.lib`/`oldnames.lib`）；`bootstrap.ps1 -Toolchain tatum` 现让 `stage1` 与 `stage2` 均由 `tatum` + `tatum-link` 完成。实测：`.\bootstrap.ps1 -NoClean -Toolchain tatum` 固定点一致（`14553AE1…8DD047`）；`MATUM_TOOLCHAIN=tatum .\test.ps1` **269/270**（唯一失败 `asm/test_inline_asm` 定位为 `tatum` `add dword ptr [sym], 1` 未用 `REL32_1` 重定位，已向 `tatum/.workbuddy/inbox/` 发交接单）；默认 `.\verify.ps1` **270/270**。 | `.\bootstrap.ps1 -NoClean -Toolchain tatum`、`MATUM_TOOLCHAIN=tatum .\test.ps1 -NoReport`（269/270）、`.\verify.ps1`（270/270） |
| 2026-12-15T05:30:00+08:00 | **TC-0040 Tatum + tatum-link 自举闭环（ADR-0021 阶段 2，未入库）**：`bootstrap.ps1` 新增 `-Toolchain <msvc\|tatum>`（阶段 2 使用 `tatum --syntax=masm -f win64` + `tatum-link --image-base 0x400000 -e matum_start --subsystem console -l kernel32`），`src/platform/windows/win_masm.c` 新增 `MATUM_TOOLCHAIN=tatum` 分支。实测 `.\bootstrap.ps1 -NoClean -Toolchain tatum` 一次通过，`stage1.asm == stage2.asm` SHA256 均为 **`14553AE1…8DD047`**。注：C 前端对常规程序仍会为 `memory.mtm` 发射 `EXTERN malloc/realloc/free`，因此 `stage1`（及通用程序脱敏）归阶段 3（TC-0041）。 | `.\bootstrap.ps1 -NoClean -Toolchain tatum`（`native bootstrap OK`）、`.\verify.ps1` |
| 2026-12-15T05:25:00+08:00 | **TC-0038 / TC-0039 剥离自举链 MSVC CRT 依赖（ADR-0021 阶段 1，未入库）**：`backend_masm.c` 与 `matumc.mtm` 新增 `PUBLIC matum_start`（`call main` + `ExitProcess`），`read_file_arg` 改用 `GetCommandLineA` 替代 `__argc`/`__argv`，`masm_os_write`/`masm_os_read` 与 `matumc.mtm` 运行时（`print_str`/`print_chars`/`print_int`/`println`/`print`/`getchar`）全部迁至 `GetStdHandle` + `WriteFile`/`ReadFile`，`stdio_win.mtm` 移除 `_setmode`。`stage1.asm` 仅剩 7 个 `kernel32.dll` `EXTERN`，零 CRT 符号；`link /nodefaultlib /entry:matum_start kernel32.lib` 链接 `stage1.obj` 产出 `stage2_nocrt.exe` 并复现固定点 `14553AE1…8DD047`。 | `.\bootstrap.ps1 -NoClean`（`14553AE1…8DD047`）、`link /nodefaultlib` 验证、`.\verify.ps1` |
| 2026-12-15T04:51:48+08:00 | **TC-0037 I-12 平台抽象收口（未入库）**：在 `src/platform/platform.h` 统一路径（`platform_is_abs_path`/`platform_canonicalize_path`/`platform_getcwd`）、文件系统（`platform_path_kind`/`platform_mkdir_p`/`platform_copy_tree`/`platform_remove_tree`/`platform_list_dir`）与进程/工具（`platform_pid`/`platform_sleep_ms`/`platform_find_git`/`platform_run_capture`）原语，Win32 与 POSIX 实现分别落位 `platform_win.c` 与 `platform_linux.c`；移除 `src/checksum.c`、`src/fetch.c`、`src/module.c`、`src/main.c` 中全部 `#ifdef _WIN32`（`src/` 除 `platform/` 与 `backend/` 外 `_WIN32` 为 0）。全量 `.\verify.ps1` **270 / 270（24 套件）**，`VERIFY OK`。 | `.\verify.ps1`（270/270）、`.ai/task-cards/TC-0037-platform-abstraction-i12.md` |
| 2026-12-15T04:43:41+08:00 | **TC-0036 收口同步 + `fetch.c` 超时保护 + `build.ps1` 缓存自检（未入库）**：① `src/fetch.c` 的 `run_git_capture`（Win32 分支）由 `WaitForSingleObject(..., INFINITE)` 改为 `PeekNamedPipe` + 有界轮询，默认 60 000 ms 超时（`MATUM_GIT_TIMEOUT_MS` 可调）并修正 `git_err` 优先返回缓冲诊断；② `build.ps1` 新增 `CMakeCache.txt` 失效自检（检测 `CMAKE_HOME_DIRECTORY` 搬迁或 `CMAKE_C_COMPILER` 路径失效时自动清理重置缓存，对应 BUG-003 / BUG-015）；③ 补齐 TC-0036（`17c1c9b`）遗漏的受控文档同步（`00-index.md`、`adr/README.md`、`06-low-level-design.md`、`07-traceability.md`、`plan/roadmap.md`、`plan/status.md`）并升版。全量测试 **270 / 270（24 套件）** 退出码 0。 | `.\test.ps1 -NoReport`（270/270）、`.\build.ps1 -SkipTest`、`.\verify.ps1 -DocsOnly` |
| 2026-12-12T18:03:37+08:00 | **TC-0035 `registry:` 本地镜像获取 + 缓存骨架（未入库）**：`src/fetch.c` 新增 `registry:` 分支（按 ADR-0020 D1 在 `<registry 根>/<id>/<ver>/` 找源码树；`*` 只允许由锁钉住，无锁报 `cannot resolve version '*' without a lock entry…`），按 D2 复制进 `<项目根>/.matum/deps/<key>/`（键 = `registry-` + `sha256` 前 16 位 hex），按 D4 `tmp-<pid>` → `rename` 原子落盘（`rename` 失败做 8 次有界重试以抵抗 Windows 实时防护瞬时锁）、命中已有缓存幂等输出 `cached=`，按 D3 复算源树摘要与锁比对。`src/main.c` 新增 `--registry <dir>` CLI 与 `MATUM_REGISTRY`、配置 `registry_root` 的根优先级解析（`--registry` > `MATUM_REGISTRY` > 配置 > 默认 `<manifest 目录>/registry`）；`.gitignore` 新增 `.matum/`。**全离线、零外部工具；`git:` 仍显式报未实现**（归 TC-0036）。自举前端零改动，固定点仍 `C441531D…0494F`。用例 250 → **262**（新增 `registry` 套件 12 条），`.\test.ps1` **262/262**；红阶段 0/12。 | `.\test.ps1`（262/262）、`.\test.ps1 -Category registry`（红 0/12 → 绿 12/12）、`.\build.ps1 -Release -SkipTest`、`.ai/task-cards/TC-0035-registry-cache.md` |
| 2026-12-11T18:03:03+08:00 | **BUG-016 修复（未入库）：`rom8086` 每条用例白等 20 秒 + Bochs 无限刷 `libpng warning`**。根因：这些 ROM 打完证据停在 `_halt` 自旋、**永远不会退出**，而 `run_rom()` 用 `communicate(timeout=20)` 等它退出；20 秒里 Bochs 每帧刷一行 `libpng warning: iCCP: known incorrect sRGB profile`，8 条执行类用例白烧约 160 秒，日志被噪声占满。表现为「测试跑不完 + 满屏报错」，极易误判为 8086 后端坏了——实际一直 14/14。修法：`run_rom(..., stop_on=)` 读线程逐行收流，出现「整行恰好等于证据串」即 kill；只丢弃 `libpng warning:` 行，其它行（含 Bochs 真报错）原样保留。改后 `rom8086` 14/14、单套件 41.5 秒、无残留 `bochs` 进程；全量 250/250、`VERIFY OK`（85.9 秒）。**用例一条没删**，FR-28 的实机执行证据保留。 | `.\test.ps1 -Category rom8086`（14/14，41.5s）、`.\verify.ps1`（250/250，85.9s）、`.ai/bug-log.md` BUG-016 |
| 2026-12-11T16:51:11+08:00 | **TC-0034 `path:` 依赖获取编排（未入库）**：新增 `src/fetch.c/.h`（按 ADR-0020 D1 逐条解析 spec；`path:` 相对清单目录解析、**原地引用不复制**；复算 ADR-0019 D3 源树摘要；按 D3 与锁比对，缺条目打印 `lock=missing` 放行而不是报错）、`--fetch` CLI（须配 `--manifest`，可选 `--lock`；顺序 `manifest → check-specs → verify-lock → fetch`）、`checksum_is_dir`（把 `checksum_tree` 的存在性/类型判定抽出来复用）、`depspec_source_key`（从 `depverify.c` 平移到 `depspec.c` 导出，单一出处）。`registry:`/`git:` **显式报未实现**而非静默跳过（静默跳过会让 `--fetch` 看起来成功却什么都没取到）。**不建缓存目录、不写锁、不调外部 git**（缓存骨架随 registry 卡落地，见卡偏离项 1）。自举前端零改动，固定点仍 `C441531D…0494F`。用例 240 → **250**（新增 `fetch` 套件 10 条），`.\verify.ps1` **250/250 `VERIFY OK`**；红阶段 0/10。 | `.\verify.ps1`（250/250）、`.\test.ps1 -Category fetch`（红 0/10 → 绿 10/10）、`.\bootstrap.ps1 -NoClean`、`.ai/task-cards/TC-0034-fetch-path-orchestration.md` |
| 2026-12-11T10:05:00+08:00 | **ADR-0020 冻结依赖获取面（L3，Accepted，未入库）**：`docs/adr/0020-dependency-fetch-boundary-and-cache.md` 0.1——D1 三支获取路径（`path:` 原地不复制 / `registry:` 读本地镜像目录不发 HTTP / `git:` 调外部 `git.exe` 克隆）、D2 缓存布局 `<project>/.matum/deps/<key>/`（`<key>` = `sha256("<归一化 source>\n<解析后版本>")` 前 16 位 hex，`.` 前缀使源树摘要天然排除缓存）、D3 获取后强制复算摘要与锁比对（无锁条目只打印不写锁）、D4 `tmp-<pid>` → `rename` 原子落位、D5 只允许 `https://` 且 `-c core.hooksPath= -c core.autocrlf=false`、不执行包内脚本、D6 `--fetch` CLI、D7 非目标（HTTP Registry / 依赖树递归 / 范围求解 / 写锁 / 签名）。备选 A～E 与否决理由齐备，I-01～I-12 逐条合规检查已写。同批同步：ADR 索引 0.8→0.9、文档索引 0.8→0.9、追踪矩阵 0.24→0.25、roadmap 0.26→0.27、`04-tech-selection.md` 0.3→0.4（外部工具表加 `git`，明确「不是库依赖、NFR-02 不变」）、`08-security-privacy.md` 0.3→0.4（§5 划清「禁止下载工具」与「获取被编译的依赖源码」的边界）、`plan/risks.md` 0.7→0.8（新增 RISK-18 全局 git 配置挟持，checksum 为唯一兜底）、status 0.51→0.52，三道门禁 0/0/0（站点 55 页）。**只有文档改动，无源码/测试改动**，固定点与 240/240 均为 TC-0033 那轮实测，本轮未复跑。`--fetch` 与缓存目录仍不存在，I-07 要求文档不得写成已实现（04/08 正文已加「当前未实现」标注）。 | `docs/adr/0020-dependency-fetch-boundary-and-cache.md`、`python tools/check_docs.py`、`python tools/doc_version.py --check`、`python tools/gen_docs_site.py --check` |
| 2026-12-11T09:25:40+08:00 | **TC-0033 清单/锁一致性校验（未入库）**：新增 `src/depverify.c/.h`（ADR-0019 D4 四类判定：缺条目、多余条目、版本不符、同 source 歧义；匹配键为归一化 source 串而非别名/包 ID）、`--verify-lock <lock>` CLI（须配 `--manifest`；成功逐条打印 `dep=<alias> source=<s> version=<v|->` 与 `verified=<n>`）、`LockPackage.line` 定位锁块行。**只判定不动作**：不获取、不求解范围（只有 `*` 与精确相等）、不比校验和、不写锁（D5）。**T-16 ① 只读部分由此闭环**。自举前端零改动，固定点仍 `C441531D…0494F`。用例 231 → **240**（新增 `depverify` 套件 9 条），`.\verify.ps1` **240/240 `VERIFY OK`**；红阶段 0/9。 | `.\verify.ps1`（240/240）、`.\test.ps1 -Category depverify`（红 0/9 → 绿 9/9）、`.\bootstrap.ps1 -NoClean`、`.ai/task-cards/TC-0033-manifest-lock-verify.md` |
| 2026-12-11T09:17:38+08:00 | **TC-0032 源树摘要计算（未入库）**：新增 `src/sha256.c/.h`（FIPS 180-4 自写，零依赖）与 `src/checksum.c/.h`（按 ADR-0019 D3 口径：`<相对路径>\0<字节数>\0<文件 SHA-256 hex>\n` 按路径字节序拼接后再求摘要；排除 `.` 段与根层 `matum.lock`，符号链接报错）、`--checksum <dir>` CLI（只给此项时打印 `sha256:<hex>` 并退出 0）。**纯本地**：不联网、不读写锁文件、不做锁比对（ADR-0019 D5）。自举前端零改动，固定点仍 `C441531D…0494F`。用例 225 → **231**（新增 `checksum` 套件 6 条），`.\verify.ps1` **231/231 `VERIFY OK`**；红阶段 0/6。 | `.\verify.ps1`（231/231）、`.\test.ps1 -Category checksum`（红 0/6 → 绿 6/6）、`.\bootstrap.ps1 -NoClean`、`.ai/task-cards/TC-0032-tree-checksum.md` |
| 2026-12-11T08:50:18+08:00 | **TC-0031 依赖 spec 语法校验（未入库）**：新增 `src/depspec.c/.h`（ADR-0019 D1 三 scheme：`path:` 相对路径/`registry:` 两段 id + 精确 SemVer 或 `*`/`git:` 仅 `https://` + 7～40 位 hex rev；省略版本归一化为 `*`）、`--check-specs` CLI（须配 `--manifest <file>`，每条依赖打印 `spec=<alias> scheme=… target=… version=… rev=…`）、`ManifestDep.line` 与 `manifest_check_dep_specs`。**只解析不获取**：不访问网络、不算校验和、不写锁（ADR-0019 D5）；`--manifest` 单独使用时输出与退出码不变（两阶段边界，ADR-0019 D4）。自举前端零改动，固定点仍 `C441531D…0494F`。用例 201 → **225**（新增 `depspec` 套件 24 条），`.\verify.ps1` **225/225 `VERIFY OK`**；红阶段 0/24。 | `.\verify.ps1`（225/225）、`.\test.ps1 -Category depspec`（红 0/24 → 绿 24/24）、`.\bootstrap.ps1 -NoClean`、`.ai/task-cards/TC-0031-dependency-spec-validation.md` |
| 2026-12-11T08:36:12+08:00 | **TC-0030 `matum.lock` v1 只读解析（未入库）**：新增 `src/lockfile.c/.h`（`version = 1`、`[[package]]` 四字段固定顺序、按 `(name, version)` 严格升序、拒绝注释与多余空行、`source` 三型 `local:`/`registry:`/`git:`、`checksum` 为 `sha256:`+64 位小写 hex；全部 `error:`）、`--lock <file>` CLI（无输入时打印 `version=1` 与每包一行后退出 0；与 `.mtm` 共存时校验后继续编译）、`manifest` 的标识符/ID/SemVer 校验器导出复用。**只读不获取**：不算校验和、不写锁、不求解版本（ADR-0019 D5）。自举前端零改动，固定点仍 `C441531D…0494F`。用例 184 → **201**（新增 `lockfile` 套件 17 条），`.\verify.ps1` **201/201 `VERIFY OK`**。 | `.\verify.ps1`（201/201）、`.\test.ps1 -Category lockfile`（17/17）、`.\bootstrap.ps1 -NoClean`、`.ai/task-cards/TC-0030-lockfile-parser.md` |
| 2026-12-11T08:07:34+08:00 | **TC-0029 `matum.toml` 受限清单解析（未入库）**：新增 `src/manifest.c/.h`（手写受限 TOML：`[package]`、双引号字符串、`dependencies = { alias = "spec" }` 内联表、`#` 行注释；白名单外字段/类型/重复字段/缺必填/非法标识符/非法 `id`（须 `owner.name` 两段）/非法 SemVer 全部 `error:`）、`--manifest <file>` CLI（无输入文件时打印 `name/id/version/deps` 四行并退出 0；与 `.mtm` 共存时校验后继续编译）、`CMakeLists.txt` 接线。自举前端零改动，固定点仍 `C441531D…0494F`（stage1 = stage2）。用例 169 → **184**（新增 `manifest` 套件 15 条），`.\verify.ps1` **184/184 `VERIFY OK`**。同时修正 ADR-0018 frontmatter `status: Proposed` → `Accepted`（与正文/提交说明一致）。 | `.\verify.ps1`（184/184）、`.\test.ps1 -Category manifest`（15/15）、`.\bootstrap.ps1 -NoClean`、`.ai/task-cards/TC-0029-manifest-toml-parser.md` |
| 2026-12-11T02:24:04+08:00 | **TC-0028 兼容退出（未入库）**：`src/parser.c` 的 `warn_alias_dot` → `error_alias_dot`（设 `had_error`、退出码非 0，文案前缀 `warning:`→`error:`、后半句沿用冻结措辞），5 处调用点全改；旧 `m.name` 静态限定由提示升为 error。按用户决策**自举前端 `is_sep()` 保留不动**（无 alias 概念，不存在旧限定可升 error），固定点 `C441531D…0494F` 未变。新增 `test_compat_exit_base`/`test_compat_exit_new_type` 两条 `compile_error`，`legacy_dot_hint` 由 warning 断言改写为 error 断言。补修 TC-0027 扫描遗漏 4 处（无 `as` 导入的 `ns_b.value()`、`test_scope_types` 的 `a.color()`）。用例 167 → **169**（`modules` 18→20），`.\verify.ps1` **169/169 `VERIFY OK`**、门禁 0/0/0；红阶段 modules 17/20。文档转正 7 份 + ADR-0016 D1.3 标注收口，各 +0.1；T-16 ③ 分隔符规则 Done（四层模型整体仍未实现）。 | `.\verify.ps1`（169/169）、`.\test.ps1 -Category modules`（红 17/20 → 绿 20/20）、`.\bootstrap.ps1 -NoClean`、`.ai/task-cards/TC-0028-...md` |
| 2026-12-11T02:10:40+08:00 | **TC-0027 存量源码 `::` 迁移（未入库）**：14 文件 103 行——枚举变体 `Color.RED`→`Color::RED`（含 `src/lib/jsonc.mtm` 63 处 `JsonError::`/`JsonType::`）、别名限定 `a.value()`→`a::value()` / `a.Point`→`a::Point` / `a.Color.RED`→`a::Color::RED`。实例成员（`self.err`/`v.kind`/`p.a`）、`module`/`import` 名中的 `.` 全部保留；TC-0025 专项用例（`test_scope_*`/`test_legacy_dot_hint`）不动。红阶段静态扫描 111 处残留 → 绿 0；`.\verify.ps1` **167/167、`VERIFY OK`**（用例数与迁移前一致）、门禁 0/0/0；固定点 `C441531D…0494F` 未变（未改 `matumc.mtm`）。`test_namespace_private` 诊断仍匹配（内部归一名仍是 `a.hidden`） | 静态扫描（红 111／绿 0）、`.\verify.ps1`（167/167）、`.\bootstrap.ps1 -NoClean`、`.ai/task-cards/TC-0027-...md` |
| 2026-12-11T01:47:24+08:00 | **TC-0026 自举前端 `::` 词法 + 过渡解析（未入库）**：根 `matumc.mtm` 追加 `TOK_SCOPE=48`、`::` 优先于单冒号、`:::` 拆 `::`+`:`；新增 `is_sep()` 让 4 处 struct 字段链等价接受 `.`/`::`（迁移期过渡态）。**卡的「五类静态位置 + 3 条 stage1 别名/枚举用例」在自举前端无承载对象**（只有 struct 子集，无 enum/import/alias），经用户 2026-12-11 决策改为词法对齐 + 过渡解析，三条语义用例记为卡偏离项；C 前端未改。用例 166 → **167**（`bootstrap` 24→25：`stage1_scope_fields`）。`.\verify.ps1` **167/167、`VERIFY OK`**、文档门禁 0/0/0；红阶段 bootstrap 24/25。固定点由 `4E495AFA…7BBA6C` 变为 **`C441531D…0494F`**（stage1=stage2 相等，I-05 成立） | `.\verify.ps1`（167/167）、`.\test.ps1 -Category bootstrap`（红绿两轮）、`.\bootstrap.ps1 -NoClean`（新 SHA）、`.ai/task-cards/TC-0026-...md` |
| 2026-12-11T01:23:13+08:00 | **TC-0025 已入库为 `2712624`**（12 文件 +315/−59；上一笔账记「未入库」现已结清）：`pre-commit` 通过（check_docs 0/0、doc_version 0 error/51）。本地领先远程 3 笔（`386601d` / `a23cf58` / `2712624`），未推送 | `git log --oneline -1`、`git status -sb`、`[pre-commit] OK` |
| 2026-12-11T01:16:39+08:00 | **TC-0025 C 前端 `::` 解析（现入库为 `2712624`）**：`src/parser.c` 六处静态位置改吃 `TOK_SCOPE`（基类 / `new` 类型 / 别名标识符 / 枚举变体 / 类型名 / 别名函数调用 + 别名静态赋值链），归一为点号内部名交给 module.c——**module.c/IR/链接符号未改**；旧别名 `.` 写法在 parser 层发冻结的 `::` 迁移提示（只写 stderr，不改退出码）。用例 162 → **166**（`modules` 15→18、`datatypes` 34→35），`.\verify.ps1` **166/166、`VERIFY OK`**、文档门禁 0/0/0（51 份 / 52 页 / selftest 9/9）；固定点 `4E495AFA…7BBA6C` 未变（parser.c 不在自举链）。红阶段 modules 15/18、datatypes 34/35 | `.\verify.ps1`（166/166）、`.\test.ps1 -Category modules/datatypes`（红绿两轮）、`.\bootstrap.ps1 -NoClean`、`.ai/task-cards/TC-0025-...md` |
| 2026-12-11T00:22:46+08:00 | **TC-0024 词法层新增 `TOK_SCOPE`**（已入库为 `a23cf58`，7 文件 +69/−4）：`::` 优先于 `:` 识别，`:::` 拆 `::` + `:`，单冒号既有用途不变；parser 尚未消费 `::`（属 TC-0025）。`pre-commit` 通过；用例 161 → **162**（`basics` 10→11，自定义 token dump 断言；该用例 parse 会失败，只校验 `--tokens`）。固定点 `4E495AFA…7BBA6C` 未变 | `git log --oneline -1`、`[pre-commit] OK`、`.ai/task-cards/TC-0024-...md` |
| 2026-12-10T21:50:00+08:00 | **L3 决策同步（无代码改动）**：ADR-0016 转 Accepted（四层模型为正式目标，实现待 T-16），ADR-0005 转 Superseded（仍是当前实现）；同步宪章 §3.2/§3.3、术语表 §1.1、FR-29 + UC-07、HLD/LLD 目标态提示、追踪矩阵 FR-29「缺口」、RISK-17、路线图 T-16/T-09 废弃。**本轮未改编译器/自举源码，§1–§5 的运行数字与上轮实测同批，不表示本轮复跑** | `docs/adr/0016-...md`、`docs/01-charter.md` §3.3、`python tools/check_docs.py`、`python tools/doc_version.py --check` |
| 2026-12-10T23:49:09+08:00 | **L2 分隔符定案（无代码改动）**：ADR-0017 转 Accepted——`::` 限定命名空间、`.` 访问成员，别名限定全改 `::`；更新 ADR-0016 的「未定案」措辞指向 0017；同步 keywords §6、术语表、architecture §2.4、FR-01、追踪矩阵 FR-01、路线图 T-16 第③切片。**本轮未改词法/解析/自举源码，固定点未复跑；迁移待 T-16 切片** | `docs/adr/0017-...md`、`design/keywords.md` §6、`python tools/check_docs.py`、`python tools/doc_version.py --check` |
| 2026-12-10T20:46:58+08:00 | TC-0023 入库为 `791a514`（13 文件，+637/−34），`pre-commit` 通过（`check_docs` 0/0、`doc_version` 0 error，并提示代码改动需人工跑全量）；§1 基线提交改为该提交 | `git log --oneline -1`、`[pre-commit] OK` |
| 2026-12-10T20:44:22+08:00 | **TC-0023 8086 数据段预算守卫**（已入库为 `791a514`）：`backend_8086.c` 在发射收尾用 C 侧镜像 NASM 布局算出 `mtm_data_start`/`mtm_data_end`，终点 > `0xE000` 报 `error: data segment budget exceeded` 并在写产物前失败，不产出 `.bin`、不调 nasm；6 个可编译用例的计算值与 `nasm -l` 标签地址逐例一致。用例 159 → **161**（`rom8086` 12→14），`.\verify.ps1` **161/161、`VERIFY OK`**、文档门禁 0/0/0；固定点仍 `4E495AFA…7BBA6C`（未碰 `matumc.mtm`）。红阶段 `rom8086` 12/14 | `.\test.ps1 -Category rom8086`（红 12/14、绿 14/14）、`.\verify.ps1`（161/161）、`.\bootstrap.ps1 -NoClean`、`nasm -l` 逐例比对 |
| 2026-12-10T20:05:00+08:00 | TC-0022 入库为 `258d51b`（14 文件，+216/−25），`pre-commit` 通过（`check_docs` 0/0、`doc_version` 0 error，并提示代码改动需人工跑全量）；工作区归零，§1 基线提交改为该提交 | `git log --oneline -1`、`git status --porcelain`（空）、`[pre-commit] OK` |
| 2026-12-10T19:55:00+08:00 | **TC-0022 未声明标识符进语义阶段**（未入库）：`irgen.c` 新增 `ident_is_known()` 判定、`matumc.mtm` 的 `load_ident` 同口径并透传行号（名字经 `print_pool_name()` 用 `print_chars` 输出，避开 stage1 前导库没有的 `print_char`）。用例 156 → **159**（`modules` 13→15、`bootstrap` 23→24），`.\verify.ps1` **159/159、`VERIFY OK`**、文档门禁 0/0/0；固定点变为 **`4E495AFA…7BBA6C`**（stage1 = stage2 仍成立）。红阶段 `modules` 13/15（2 FAIL，旧行为 exit 0） | `.\verify.ps1`（159/159）、`.\test.ps1`（Release，159/159）、`.\bootstrap.ps1 -NoClean`、`.\test.ps1 -Category modules`（红阶段 13/15） |
| 2026-12-10T19:20:00+08:00 | 批 A 的账目与卡片入库：`4c7a3a1`（status / 09-operations / bug-log / 任务卡表，4 文件 +53/−17）、`eb474b3`（TC-0022、TC-0023 两张 L2 卡，+193）；两笔均走 `pre-commit`（`check_docs` 0/0、`doc_version` 0 error） | `git log --oneline -2`、`[pre-commit] OK` ×2 |
| 2026-12-10T19:05:00+08:00 | **22 天后复基线**（无代码改动）：VS 升到 MSVC 14.52 导致 `build/CMakeCache.txt` 钉死旧编译器路径、`verify.ps1` 在配置阶段失败；`.\build.ps1 -Clean` 重建后全量 **156/156（16 套件）**、固定点 `0580094…F02CD` **未变**、文档门禁 0/0/0（49 份 / 50 页 / selftest 9/9）。Debug 437 760 B、Release 218 112 B | `.\build.ps1 -Clean`、`.\bootstrap.ps1 -NoClean`、`.\test.ps1`（156/156，exit 0）、`python tools/check_docs.py`、`python tools/doc_version.py --check`、`python tools/gen_docs_site.py --check`、`python tools/check_docs.py --selftest` |
| 2026-11-18T06:05:00+08:00 | TC-0021 入库为 `951dd59`（14 文件，+646/−46），`pre-commit` 通过（`check_docs` 0/0、`doc_version` 0 error）；工作区归零，§1 基线提交改为该提交 | `git log -1`、`git status --porcelain`（空） |
| 2026-11-18T05:46:00+08:00 | TC-0021 S3b 跨段访问与 ROM 例程调用（未入库）：`asm {}` 支持段超越（`[es:di]` / `[es:0x40]`）与远立即数（`call 0C000h:0003h`），x64 目标按目标拒绝；用例先调 VGA ROM 的 POST 入口装 IVT，再用 `INT 10h` 与 `B8000` 文本显存做三方互证（BIOS 写我们读 / 我们写 BIOS 读 / 语言循环写整行）。`asm` 10 → 12、`rom8086` 11 → 12，全量 **156/156（16 套件）**，`VERIFY OK`，文档门禁 0/0/0，固定点 `0580094…F02CD` 未变。过程里查明两件事：`C000:0003` 是 VGA 的 **POST 入口**而不是 `INT 10h` handler（把它硬填进 IVT 会每次调用都重跑 POST）；ROM 例程**没有 ABI 保证**，VGA POST 破坏 `BP` 会让 `main` 的 `ret` 飞到复位向量、整块 ROM 无限重启 | `.\verify.ps1`（156/156）；`.\bootstrap.ps1 -NoClean`；`.ai/task-cards/TC-0021-rom8086-s3b-segment-override.md` |
| 2026-11-18T04:03:50+08:00 | TC-0020 入库为 `9593c92`（19 文件，+667/−118），`pre-commit` 通过（`check_docs` 0/0、`doc_version` 0 error）；工作区归零，§1 基线提交改为该提交。提交前 `.\verify.ps1` 全量 **153/153（16 套件）**、`VERIFY OK`、文档门禁 0/0/0、固定点 `0580094…F02CD` 未变 | `git log -1`、`git status --porcelain`（空）、`.\verify.ps1`、`.\bootstrap.ps1 -NoClean` |
| 2026-11-18T04:02:00+08:00 | TC-0020 S3a 可写 RAM 数据段（未入库）：段模型改为 `CS=0xF000`（ROM）+ `DS=SS=0x1000`（RAM），启动桩把 `mtm_data_start…mtm_data_end` 整块 `rep movsb` 到相同偏移（零重定位），**全局对象可写**（写标量 / 写数组元素 / 指针写全部落地）；平台层补 ROM 校验字节（整块 64KB 和 mod 256 = 0）。同时修 BUG-014（`a + b` 在 `b` 是 1 字节变量时被算成 `2 * b`）。`rom8086` 10 → 11 条，全量 **153/153（16 套件）**，固定点 `0580094…F02CD` 未变 | `.\test.ps1`（153/153）；`.ai/task-cards/TC-0020-rom8086-s3a-writable-ram.md`；`.\bootstrap.ps1 -NoClean` |
| 2026-11-18T03:26:00+08:00 | TC-0019 入库为 `efdc7a6`（20 文件，+1422/−327），`pre-commit` 通过（`check_docs` 0/0、`doc_version` 0 error）；工作区归零，§1 基线提交改为该提交 | `git log -1`、`git status --porcelain`（空） |
| 2026-11-18T03:18:00+08:00 | TC-0019 S2 指令覆盖（未入库）：8086 后端宽度细分为 1/2 字节两档、ROM 内只读全局数组与指针遍历落地、算术与位运算（含 `IRF_UNSIGNED` 两条路径）全通；语言层零改动（曾一度把 `int` 改成独立类型，被 `datatypes/test_type_aliases` 抓住并回退）。新增 7 条 `rom8086` 用例（3 → 10）。同时修 BUG-012（负数全局初值被静默丢成 0）。全量 **152/152（16 套件）**，固定点 `0580094…F02CD` 未变 | `.\test.ps1`（152/152）；`.\bootstrap.ps1 -NoClean`；`.ai/task-cards/TC-0019-rom8086-s2-coverage.md` |
| 2026-11-18T02:11:47+08:00 | TC-0018 入库为 `027f62e`（22 文件，+1585/−22），`pre-commit` 通过；工作区归零，§1 基线提交改为该提交。全量 **145/145（16 套件）**、`VERIFY OK`、文档门禁 0/0/0、固定点 `0580094…F02CD` 未变 | `git log -1`、`git status --porcelain`（空）、`.\verify.ps1`、`.\bootstrap.ps1 -NoClean` |
| 2026-11-18T02:05:00+08:00 | TC-0018 S1 探针：`--target=8086-rom` 打通 matum -> NASM `-f bin` -> 64KB 镜像 -> Bochs。Bochs 上一轮卡住的 `prefetch: EIP [00010000]` 定位为 **`romimage: address=` 的缓冲错位**（`load_BIOS` 写 `romaddress & BIOS_MASK`、读路径用 `BIOS_MAP_LAST128K` 映到缓冲最后 128KB），省略 `address=` 后复位向量恢复 `jmpf f000:e05b`、引导扇区打出 `BOOT!`。新增 `tests/rom8086` 3 条（手写对照 BIOS / 发射用例 / `f64` 负向） | `.\test.ps1`（145/145）；`bochs -dbg` 单步 + `xp /16xb 0xffff0`；`06-low-level-design.md` §11 |
| 2026-11-18T01:10:16+08:00 | TC-0017 入库为 `49e8daa`（12 文件，+262/−75），`pre-commit` 输出 `[pre-commit] OK`；工作区归零，§1 基线提交改为该提交。提交后在干净树上复跑 `\verify.ps1`：全量 **142/142**、文档门禁 0/0/0、`VERIFY OK` | `git log --oneline -1`、`git status --porcelain`（空）、`.\verify.ps1` |
| 2026-11-18T00:48:46+08:00 | TC-0017 模块阶段诊断补行号（G2 收口）：`AST_PROGRAM` 增 `module_line`、`AST_IMPORT` 补 `line`，`module.c` 的 `resolve_type_symbol`/`resolve_value_symbol`/`rewrite_*`/`load_module` 全部透传行号，14 处诊断由 `line = 0` 改为真实位置；**循环导入改在发起导入的一侧报告**（`cycle_a.mtm: error: circular import` → `cycle_b.mtm:3: …`，避免文件与行号来自两个文件）。25 条断言收紧为 `文件名:行[:列]: error:`（modules 8 / bootstrap 16 / libpath 1）。红阶段 modules 7/13（6 FAIL）与 libpath 4/5（1 FAIL），bootstrap 未红——那 16 条诊断本来就带位置，审计口径已修正。全量 **142/142**、固定点 `0580094…F02CD` 未变（`module.c` 不在自举链里） | `.\test.ps1`；分套件红绿两轮；`.\verify.ps1`；`.\bootstrap.ps1 -NoClean` |
| 2026-11-15T14:05:00+08:00 | 首次建立本文件。129/129 全绿（`cl` 直编产物）；文档门禁 0 error；固定点未复跑 | `.\test.ps1`、`python tools/check_docs.py` |
| 2026-11-15T14:18:00+08:00 | TC-0002 修完 BUG-001/002/006 后，构建改走 CMake + Ninja 并全链路成功；全量 129/129（CMake 产物）；`-Clean` 白名单验证通过 | `.\build.ps1`、`.\test.ps1`、临时副本 `-Clean` 断言 |
| 2026-11-15T14:26:00+08:00 | TC-0003：修 BUG-005/007/008 后**自举固定点首次现场复跑通过**（两份汇编 SHA256 相等）；Release 产物 175 616 字节；GAP-05 关闭，FR-23 / NFR-01 升回「已覆盖」 | `.\bootstrap.ps1 -NoClean`、GAP-05 关闭证据 |
| 2026-11-15T14:33:00+08:00 | 治理框架与构建修复入库（`a2063d9`、`bce50f7`）。版本锁进入真实周期（46 份），负向验证通过；工作区只剩 T-05 遗留代码改动 | `git log --oneline -5`、篡改 `01-charter.md` 触发 `doc_version` 报错后回滚 |
| 2026-11-15T14:50:00+08:00 | Release 产物全量测试在 `test_integer_cast` 处僵死 16 分钟，取证定位为 `build.bat` 重新 `call vcvars64.bat` + 全链路无超时（BUG-009、RISK-15）。Release 产物当时仍无全量结论 | 进程取证（CPU 0.02 s、子进程 `cmd`、中间目录无 `obj`） |
| 2026-11-15T15:13:00+08:00 | TC-0004 修完 BUG-009 后，**Release 产物首次取得全量结论：129/129**。编译与运行均有超时上限；清理失败不再中断测试（全程配额耗尽仍跑完）。固定点 SHA256 与 14:25 完全一致，证明改动未触及代码生成 | `.\test.ps1`、`.\bootstrap.ps1 -NoClean`、`MATUM_MASM_TIMEOUT_MS=1` 超时验证 |
| 2026-11-15T15:34:00+08:00 | TC-0005：新增死循环回归用例 `limits/test_runaway`（`TimeoutSec=2`、`ExpectExit=-1`），超时保护从「代码级确认」变成「有护栏」。全量 **130/130**，被测产物与 15:13 那次是同一个二进制，因此差额仅来自新用例 | `.\test.ps1`（3 分 30 秒，含 2 秒超时用例）、单独启动死循环产物确认 3 秒未退出 |
| 2026-11-15T15:41:00+08:00 | 提交门禁首次通过 **git 自身**调起并做双向验证：干净时 `[pre-commit] OK`（0），篡改 `01-charter.md` 不升版时退出码 1 并报版本锁错误，还原后回 0 | `git hook run pre-commit`（三次） |
| 2026-11-15T15:57:00+08:00 | TC-0006：`stage1.exe` 缺失时 `test.ps1` 自动 `[warn]`（入口 + 汇总），`tests/bootstrap` 留 `[skip]`；补上这个口径陷阱的代码侧兜底。同时清掉 `09-operations.md`／本文件里硬编码的「119」——实测缺失时总数是 120（130 − 10）。用例数与退出码均未变 | 移走 `bootstrap/stage1.exe` 跑全量（120/120 exit 0），还原后复跑（130/130 exit 0，无 `[warn] stage1`） |
| 2026-11-15T16:05:00+08:00 | 回退分支（`PATH` 无 `ml64`/`link`）从"无法验证"改为**已验证可完成**：剥离 PATH 后走 `vswhere`→`vcvars64.bat`，产物运行输出正确，耗时 1.8–2.7 s；同分支再现一次 4 s 预算被中止（BUG-009 症状）。同时查明 GAS/Linux **运行**取证在本机不可能（`wsl.exe` 在 Program Blacklist，无 `gcc`/`as`） | 剥离 `PATH` + 清空 `LIB` 后编译 `control_flow` 用例并运行（输出 `1/1/1/10/1/1`）；`wsl -l -q` 被安全策略拒绝 |
| 2026-11-15T16:26:00+08:00 | TC-0007：装上 MSYS2（binutils 2.47）后，GAS 后端首次**真的被汇编器检验**——用 linux 平台源码临时编出的 `matumc_gas -S` 产物交 GNU as：113 个可编译用例**零报错**，0 个汇编失败。链接/运行仍不可得（缺 Linux libc 与 ELF 仿真），因此 RISK-02 从"完全未验证"降为"仅运行时未验证" | `tests/_test_tmp/gascheck/run.ps1`（临时脚本，不入库）：cl 编 linux 平台版 → 逐用例 `-S` → `as`；`ld` 单独尝试链接，报 `undefined reference to malloc/free/...` |
| 2026-11-15T16:52:00+08:00 | 提交门禁在**真实提交**中首次被执行：`dac17c6`（T-05）提交时钩子输出 `[pre-commit] check_docs` → `doc_version` → `[pre-commit] OK`，退出码 0。同时纠正一条旧结论——此前记的"`git commit` 被沙箱硬拦、只能人工执行"不成立（拦的是特定调用形态）；`git add` + `git commit -F <文件>` 可正常执行，`--dry-run` 也一直是通的 | 真实 `git commit -F .git/matum-commit-t05.msg`（16 文件，+6149/−4199） |
| 2026-11-15T16:56:00+08:00 | 积压两轮会话的改动全部入库：`dac17c6`（T-05）、`c37ace8`（TC-0004/0005/0006）、`a97cc2d`（文档与台账）。工作区归零，RISK-10 解除；三笔提交中 `pre-commit` 均实际执行并输出 `[pre-commit] OK` | `git log --oneline -4`、`git status --porcelain`（空） |
| 2026-11-15T17:00:00+08:00 | 提交后首次跑完整 `.\verify.ps1`，抓到**假绿**：输出同时含 `FAILURE: 1 test(s) failed.` 与 `VERIFY OK`，退出码 0（BUG-010）。失败用例是 `limits/test_runaway`，失败在编译阶段 `ml64/link exceeded 60000 ms`；同一二进制单独重编同一文件 2.2 s、套件单跑 3/3，判定为间歇性环境问题而非回归 | `.\verify.ps1`（108.8 s）、`tests/test_reports/results.json`、单独复现 |
| 2026-11-15T17:19:00+08:00 | TC-0008：`build.ps1` 测试调用后补 `$LASTEXITCODE` 冒泡，`verify.ps1` 不再假绿。修复后 `.\verify.ps1` 全量 **130/130、`VERIFY OK`、退出码 0**（45 s，Debug 产物）；负向用 `MATUM_MASM_TIMEOUT_MS=1` 使 3 个用例编译失败，`build.ps1` 正确返回 **1** 并打印 `TEST FAILED (test.ps1 exit 1)` | `.\verify.ps1`、`.\build.ps1 -Test limits`（正反两个方向） |
| 2026-11-15T17:21:00+08:00 | Release 重建后复跑全量：**130/130、0 失败、15 套件**，退出码 0，耗时 **38.8 s**。与 15:34 那次的 3 分 30 秒差异很大，最可能的原因是本次 `setup_env.ps1` 完整导出了 `LIB`/`PATH`（matumc 因此跳过每次编译的 `call vcvars64.bat`）——**这条只是推断，没有单独测量**；能确认的是单次全量的耗时对环境敏感，不能当性能指标用 | `.\build.ps1 -Release -SkipTest` + `.\test.ps1` |
| 2026-11-15T17:45:00+08:00 | TC-0009：MSYS2 的 **mingw64 GCC 16.2** 首次作为第二编译器参与验证——CMake/Ninja 重建 `matumc.exe`（0 error / 22 warning），逐套件跑完 **130 PASS / 15 套件 exit 0**。此前「只依赖 C11 标准库」这条约束只有 MSVC 一个证据源；GCC 顺带报出 MSVC `/W4` 不报的 6 条 `-Wunused-function`（含 `x64_ir.c` 两处「声明为 static 但从没定义」）。**不构成跨平台证据**：目标仍是 Windows/PE + MASM | `pacman -S mingw-w64-x86_64-gcc`、`cmake -G Ninja -DCMAKE_C_COMPILER=<mingw64>\bin\gcc.exe`、逐套件 `.\test.ps1 -Category <名字>`（见 `09-operations.md` §4.2） |
| 2026-11-16T01:40:00+08:00 | TC-0010 修 BUG-011：单函数栈帧 ≥ 4 KB 时 Windows 上随机 `0xC0000005`（序言一次性 `sub rsp` 跳过 guard page）。`x64_ir.c` 改为逐页探测；6000 条语句的探针从 **6/6 崩**变为 **6/6 通过**，小帧汇编逐字节未变，固定点 SHA256 未变。新增常驻用例 `limits/test_many_statements`，全量升至 **131/131** | `cdb -c "sxe av; g"` 抓故障帧；手工插入探测循环后 12/12 正常；`.\bootstrap.ps1 -NoClean`、`.\test.ps1` |
| 2026-11-16T01:48:00+08:00 | TC-0011：`limits` 两个规模用例提到 **5000**（5000 结构体 / 枚举常量 / 全局变量 / 函数、5000+5000 字面量），由 `tests/limits/gen_scale.py` 生成；用例数不变，期望输出改为 `7/4999/4999/4999` 与 `lit4999/4999.5`。顺带实测自举前端的真实门槛是**输入文件 131071 字节**而非符号条目数（900 符号仍完整编译）。全量 **131/131**、`verify.ps1` 53 秒 | `.\verify.ps1`；`.\tests\limits\test.ps1`（15 秒）；`bootstrap\stage1.exe` 对照 300/900/5000 三档输入 |
| 2026-11-16T02:07:00+08:00 | 提交 `a6362ce` 后在干净工作区上补跑 `.\verify.ps1 -DocsOnly`：`VERIFY OK（docs-only）`、0/0/0、退出码 0，G1 最后一条据此打勾。该入口在无代码改动时先打印「未检测到改动（按全量验证处理）」，随后按纯文档改动跳过构建与测试 | `.\verify.ps1 -DocsOnly` |
| 2026-11-16T02:21:00+08:00 | TC-0012 修 RISK-16：临时值槽位按 [定义, 最后使用] 区间复用（`slot_add_reusable` + 活跃区间登记），`main` 帧 48 032 B → **16 B**（6000 语句）、80 048 B → **32 B**（10 006 语句），`jsonc` 的 `parse_object` 1 368 B → 72 B。新增 `limits/test_big_frame_locals`（600 local → 4 832 B）承接 BUG-011 的探测覆盖。**固定点 SHA256 未变**（`7300B963…ADA944`）——自举链跑的是 `matumc.mtm` 自己的发射逻辑，不经过 `x64_ir.c`。全量 **132/132** | `.\test.ps1`；`.\bootstrap.ps1 -NoClean`；按函数抽取 `.asm` 的 `sub rsp` 与 `mov eax, <frame>` |
| 2026-11-17T16:01:26+08:00 | 入库前在提交 `0600040` 的工作区上复跑 `.\verify.ps1`：Debug 重建（372 736 B）+ 全量 **132/132、15 套件、退出码 0**，文档门禁 0/0/0，`VERIFY OK`。本次只做复核，未改代码。**环境噪声一条**：全程每条用例都打印 `[safe-delete][SAFE_DELETE_BULK_CONFIRM_REQUIRED]`（删除配额钩子拦下 `tests/_test_tmp` 清理）与 `vcvars64.bat` 内 `reg.exe` 被安全策略拦下，均不影响编译与判定——与 RISK-13/RISK-14 记录的现象同源 | `.\verify.ps1` |
| 2026-11-17T23:58:00+08:00 | **范围收缩**：使用者决定「不需要 GAS 语法兼容」。FR-20 改为只承诺 MASM（GAS/Linux 不支持），T-06 关闭为不做，RISK-02 关闭；`src/backend/backend_gas.c` 与 `src/platform/linux/` 保留在树里继续参与编译，但不作为交付目标、不声称可用。G2 的 GAS 条目走「明确写下不支持」分支 | `docs/03-requirements.md` FR-20、`plan/roadmap.md` T-06 与 G2、`plan/risks.md` RISK-02 |
| 2026-11-17T23:52:00+08:00 | TC-0016 入库为 `68b2658`（11 文件，+517/−68），`pre-commit` 输出 `[pre-commit] OK`；工作区归零，§1 基线提交改为该提交。顺带确认：改 `matumc.mtm` 的**注释**不影响自举固定点（重跑后 SHA 一字未变） | `git log --oneline -1`、`git status --porcelain`（空）、`\bootstrap.ps1 -NoClean` |
| 2026-11-17T23:34:00+08:00 | TC-0016 自举前端定长表容量护栏（T-08）：`matumc.mtm` 增加 `cap_*` 常量与 `limit_hit()`，在 `add_token`、`loc_add`、`glob_add`、`fn_add`、`fn_add_param`、结构体/字段、`str_alloc`、`out_put`、`data_put`/`bss_put`/`rodata_put`、`lex_string`、`lex_ident`、`lex_number`、循环嵌套、stdin 输入共 16 处写入点查容量；超限只报一次并置 `g_fatal`，`main` 在写产物前返回 1。新增 `bootstrap/stage1_limit_tokens/_locals/_globals` 3 条用例（红阶段三条 `silent truncation: exit=0, asm written`）。全量 **142/142**；固定点变为 `0580094…F02CD`（`matumc.mtm` 改动所致，stage1 = stage2 仍成立） | `.\test.ps1`；`.\bootstrap.ps1 -NoClean`；`.\verify.ps1` |
| 2026-11-17T22:44:00+08:00 | 本轮改动入库为 `1106253`（9 文件，+109/−21），`pre-commit` 输出 `[pre-commit] OK`；工作区归零，§1 基线提交随之改为该提交 | `git log --oneline -1`、`git status --porcelain`（空） |
| 2026-11-17T22:37:00+08:00 | 本轮收口复核：`.\verify.ps1` 全量 **139/139**、文档门禁 0 / 0 / 48 页、`VERIFY OK`。首跑出现 `bootstrap/bootstrap_test` 60 s 超时（138/139），套件单跑 20/20、重跑全量 139/139，判为环境单例假失败而非回归（见 §3 注） | `.\verify.ps1`（两次）、`.\test.ps1 -Category bootstrap` |
| 2026-11-17T22:33:00+08:00 | 补内联汇编正向护栏：新增 `asm/inline_asm_features`（`run`，块内标签 + `jl` 回跳 + `lock` 前缀 + `lea` 后 `[rdx + rcx*4]` 索引寻址 + `[sym + 8]` 符号位移 + `;` 一行两语句 + 块注释，期望 `100/25/30`）与 `asm/inline_asm_symbol_index`（`compile_error`，锁住 `[sym + rcx*4]` 的 `LNK2017` 拒绝路径）；渲染器补「符号不得与寄存器混用」判定。全量 **139/139**（asm 8→10），固定点 `554DCF9A…21083A` 未变 | `.\test.ps1`；`.\test.ps1 -Category asm` |
| 2026-11-17T22:12:00+08:00 | TC-0015 内联汇编改 tatum 语法子集（T-14）：新增 `src/backend/inline_asm.c/.h`（解析 + MASM/GAS 渲染），`IR_ASM` 携带源行号，`x64_ir` 的 `IR_ASM` 分支改调渲染器并把错误冒泡到 `codegen`；`asm/inline_asm` 迁移到新写法，新增 5 条 `compile_error`（`ptr`、`;` 注释、伪指令、宽度歧义、未闭合块注释）。全量 **137/137**（asm 3→8）；固定点 `554DCF9A…21083A` 未变 | `.\test.ps1`；`.\test.ps1 -Category asm`；`.\bootstrap.ps1 -NoClean`；`matumc_gas.exe -S` + MSYS2 `as` |
| 2026-11-17T18:11:00+08:00 | 全仓行尾归一化（`939f42a`）：把最后 97 个违反 `eol=lf` 的文件转 LF（`src/lib/*.mtm` 8 个、`tests/**/*.mtm` 与 `meta.json` 83 个、`examples/hello.*`、`CMakeSettings.json` 等），2872 增 / 2872 删 —— `git diff --cached --ignore-cr-at-eol` 为空，全部是同一批行的行尾。`.mtm` 行号未变，含「文件名:行:」的断言全部不受影响。全量 **132/132**、15 套件，文档门禁 0/0/0、`VERIFY OK` | `.\verify.ps1`；`git diff --cached --ignore-cr-at-eol` |
| 2026-11-17T18:06:00+08:00 | TC-0014 语义诊断带位置（GAP-04 收尾）：`ASTNode` 增加 `line`（0 = 未知），parser 在 40 余处构造点用 `at_line(node, tok->line)` 就地填，只填会报错的节点类型（字面量/标识符/调用/`new`/cast/一元二元/字段与数组访问/赋值/控制流/类型与函数声明）；`irgen.c` 20 处诊断改走 `irgen_error_at(node, msg)`，源路径由 `codegen_set_source_path()` → `irgen_build(program, start, path)` 传入，同时去掉 `codegen error:` 前缀；`struct_registry_register(decl, path)` 带路径与声明行号，并给「同一声明注册两次」加了去重。7 条语义用例 + 1 条重载用例的断言提到 `文件名:行:`，反向验证改错行号会转红。全量 **132/132**、15 套件，文档门禁 0/0/0；固定点 `554DCF9A…21083A` 未变（本轮未动 `matumc.mtm`） | `.\verify.ps1`；`.\bootstrap.ps1 -NoClean`；逐条比对 8 个错误用例的实际输出行号与源文件 |
| 2026-11-17T16:21:00+08:00 | TC-0013 统一诊断格式（T-07）：有源位置的诊断统一为 `<文件>:<行>[:<列>]: error: <原因>`，出口收敛到 `src/utils.c` 的 `diag_error()`；`Lexer`/`Parser` 各带一个 `path`，`module.c` 的错误改带所属模块路径并去掉重复的 `in '<file>'`；自举前端新增 `diag_begin(line)`，三处诊断同形状。8 条 `compile_error` 用例的断言从「一句话」提到「文件名 + 行号 + 原因」，并做了反向验证（把行号改成 9 后该用例确实 FAIL）。全量 **132/132**、15 套件，文档门禁 0/0/0；固定点更新为 `554DCF9A…21083A`（`matumc.mtm` 源码变化，stage1 = stage2 仍成立） | `.\verify.ps1`；`.\bootstrap.ps1 -NoClean`；`bootstrap/stage1.exe` 编译坏输入比对形状 |

## 8. 维护规则

1. 每次改动代码或跑完一批验证，**必须**回来更新 §1 的时间与 §2–§4 的数字；不更新等于让本文件说谎。
2. 只写实测值。没跑就写"未验证"并说明原因，不写"应该没问题"。
3. 不写耗时与百分比的估算值；要写就贴命令与原始输出位置。
4. 数字变化不需要升版讨论，但受控文档的规则一样适用：改动正文 → `version` +0.1（`process/document-versioning.md`）。
