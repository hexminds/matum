---
title: Matum 当前状态
doc_id: STATUS
version: 0.166
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-27
source_of_truth: true
---

# 当前状态

本文件是**最新运行数字的唯一出处**（`01-charter.md` §6、RISK-07），体积上限 24 KB。历史实测与变更流水已归档至 [development-log.md](./development-log.md)（append-only）。

## 1. 最近一次实测（2026-12-27）

- **TC-0177 / ADR-0053 S1 收口**（2026-12-27，`#[export_name]` 与 `#[section]` 双前端同步）：C11（`src/ast.{h,c}`、`src/parser.c`、`src/module.c`、`src/ir/{ir.h,ir.c,irgen.c}`、`src/backend/{backend.h,backend_masm.c,backend_gas.c,backend_8086.c,x64_ir.c}`）与 L2（`compiler/src/{ast,parser,codegen_x64,main}.mtm`）双前端锁步落地 `#[export_name("SYM")]`（绕过模块前缀与方言 mangle 并始终公开导出）与 `#[section("NAME")]`（按代码/已初始化数据/BSS 发射 Tatum `section NAME(...)` 并在默认节与自定义节间无副作用切换），语义阶段完成名称形状/默认节/内部点号/重复属性/错挂目标/`private`/`package` 冲突/节用途混用/重复导出符号（同模块与跨模块）及 8086-rom 拒绝诊断。新增 `tests/abi/`（24 条：7 正例 + 17 负例）：红阶段 C11 **0/24**、L2 **0/24**；绿阶段 C11 **24/24 PASS**、L2 **24/24 PASS**；抽样对照 `tests/basics/HelloWorld.mtm` `-S` 输出 SHA-256 改动前后逐字节一致（C11 `F7EB4BF22A93622F9A64B03504360C773B03FE816DC8CCBB3E865C2DE400B116`、L2 `2AB339DAD1C2B410967059D6053F37FDAB4A584E455898CE267E27FEC2A0555A`）；`python tools/bootstrap.py --mode l2 --no-build` **12 模块固定点一致**（`l2_stage2.exe == l2_stage3.exe` SHA-256 `07FFE74BD23A74E16FF080850612671763B1DA975869475788F5294FF6FBCB67`）；`python tools/verify.py --bootstrap` → **`VERIFY OK`**（46 套件，C11 **778/778 PASS, 0 Failed**，Wall 90.8s；L2 **586/586 PASS, 0 Failed**，Wall 96.2s）。
- **TC-0176 / BUG-073 收口**（2026-12-27，`L2 驱动过渡汇编残留`）：`compiler/src/main.mtm` 的 `target_8086` 与 `g_target_freestanding` 在 `mode == 2 && clen == 0`（`-o` 且无显式 `-c`）时调用 `ensure_tmp_work_dir(out_dir_ptr, out_dir_len)`，把过渡汇编路径构造到 `<work_dir>\rom8086.asm` / `<work_dir>\freestanding.asm`，由 `main()` 收尾的 `cleanup_tmp_work_dir` 在任何退出路径清理；freestanding 的工作目录创建提前到 `compile_one_unit_mod` 之前；显式 `-c`、`-S`（含默认派生）与 mode 0 路径不变。`tests/l2_tmp_isolation/test.py` 把 `freestanding_no_asm_left`、`rom8086_no_asm_left` 放开为双前端共用（L2 **6/8 → 8/8**，跳过项仅剩 3 条 C11 专属）。红阶段 L2 **6/8**（两条失败：源目录出现 `prog.asm`）；绿阶段 C11 **11/11 PASS**、L2 **8/8 PASS**；`python tools/bootstrap.py --mode l2 --no-build` **12 模块固定点一致**（`l2_stage2.exe == l2_stage3.exe` SHA-256 `48CEEBA479D4CA0445658336B61850DD1BAD92F7EF1DE1910EE3695DDD5563E3`）；手工探测 L2 `--target=x64-freestanding -c keep.asm -o prog.obj` 与 `--target=8086-rom -c keep86.asm -o prog.bin` 源目录不变、显式汇编保留。`python tools/verify.py --bootstrap` → `VERIFY OK`（C11 **754/754**，L2 **562/562**）。
- **TC-0175 / BUG-072 收口**（2026-12-27，`tests/compiler_pkg 两处固定点比对空断言`）：`tests/compiler_pkg/test.ps1` 新增 `Test-FixedPointExe`（先 `Test-Path` 两份可执行文件，缺失即失败；再取 SHA-256，任一为空即失败；不等即失败，失败消息带两份哈希），`self_compile_fixed_point` 与 `manifest_self_build` 两处改用该函数，移除对已不存在 `<exe>_<i>.asm` 的哈希循环与对应清理循环，保留 stage3 编译并运行 `HelloWorld` 的步骤。失败注入（抽取脚本内真实函数执行）：同文件 → `Ok=true`；`build/matumc.exe` vs `bootstrap/l2_stage3.exe` → `Ok=false`（`fixed-point exe mismatch`）；缺失路径 → `Ok=false`（`fixed-point exe missing`）。绿：`python tools/test.py -c compiler_pkg` **20/20 PASS**（Wall 77.0s）；`python tools/verify.py --bootstrap` → `VERIFY OK`。
- **TC-0174 / BUG-071 收口**（2026-12-27，`中间汇编由平台层统一管理，ADR-0052`）：`src/platform/platform.h` 新增 `PlatformBuildKind`（`PLAT_BUILD_EXE` / `PLAT_BUILD_OBJ` / `PLAT_BUILD_OBJ_WIN64` / `PLAT_BUILD_KEX` / `PLAT_BUILD_ROM_BIN`）与 `platform_build_from_asm`；Windows `win_masm.c` 抽出 `run_assemble_link`（工作目录内汇编+链接）并实现 `masm_build_from_asm`（汇编文本写进输出目录下 `.matum_masm_<pid>_<tick>\unit_0.asm`，所有退出路径 `remove_work_dir`），`platform_win.c` 分派 ROM；`rom8086.c` 新增 `rom8086_build_from_asm`（文本落输出镜像旁 `.matum-<pid>-<tick>.asm`，成败都删除）；Linux `linux_asm.c` / `platform_linux.c` 同步实现（临时文件 `/tmp/matum_<pid>_0.s`，未在本机实跑）；`src/main.c` 只在 `-S` 且未给 `-c` 时派生默认 `.asm`，显式 `-c` 仍走文件接口并保留产物，其余模式把汇编文本交平台层——默认编译（不带 `-o`）与 `-o` 到别处都不再在源文件旁留下 `<输入>.asm`。测试：`tests/l2_tmp_isolation/test.py` 新增 7 条（`single_no_asm_beside_source`、`failed_build_no_asm_left`、`default_build_no_asm_left`、`explicit_S_default_asm_preserved`、`freestanding_no_asm_left`、`rom8086_no_asm_left`、`kex_no_asm_left`），红阶段 C11 **6/11**（5 条失败：源目录多出 `<名>.asm`）、L2 **6/6**（后 5 条为 C11 专属并跳过）；绿阶段 C11 **11/11 PASS**、L2 **6/6 PASS**。`tests/rom8086/test.py` 的 `compile_rom` 改为显式 `-c <asm> -o <bin>`（用户确认扩白名单；原断言全部保留），`rom8086` **16/16 PASS**。一次 C11 全量前后对比 `tests/`（不含 `_test_tmp`）`.asm` 集合：**183 → 183，新增 0**；C11 全量 **754/754 PASS, 0 Failed**（Wall 128.3s）；L2 全量 **560/560 PASS, 0 Failed**（Wall 78.8s）。另实测（未入库）链接失败路径（输出路径被目录占用）工作目录被清干净、`--object-format=win64` / `--user-program` 默认产出 `.obj` 且源目录不变。新登记 `BUG-073`（`Open`）：L2 驱动在 `--target=x64-freestanding` 与 `--target=8086-rom` 的 `-o` 模式下仍把过渡 `.asm` 写在输入源文件旁（与 ADR-0052 决策 5「两前端一致」不符，待开卡）。
- **TC-0173 / BUG-070 收口**（2026-12-27，`C11 manifest 多单元包的跨单元 #[panic_handler]`）：`src/module.c` 的 `clone_extern_from_func` 在为其它单元可见函数生成 extern 签名声明时补拷 `is_panic_handler` 与 `is_unsafe`（后者不可省：导入单元会对该克隆做 `unsafe` 校验）。新增 `tests/panic/pkg_handler/`（manifest 双模块包，处理器在非入口单元）与自定义检查 `panic/pkg_handler`；改前 C11 **15/16**（`panic/pkg_handler` 失败：实际输出 `go` / `panic: pkg`，回落到 hosted 默认行为）、L2 **15/15**；改后 C11 **16/16**、L2 **15/15**。L2 前端未改动。收口门禁：`python tools/verify.py --bootstrap` 退出码 0，`VERIFY OK`；C11 全量 **747/747 PASS, 0 Failed**（Wall 87.0s）；L2 全量 **558/558 PASS, 0 Failed**（Wall 78.1s）。
- **TC-0172 / ADR-0051 收口**（2026-12-27，`panic` 内建与 `#[panic_handler]`）：C11（`src/ast.h`、`src/ast.c`、`src/parser.c`、`src/ir/ir.h`、`src/ir/irgen.c`、`src/backend/x64_ir.c`、`src/backend/backend_8086.c`）与 L2（`compiler/src/ast.mtm`、`parser.mtm`、`codegen_x64.mtm`、`main.mtm`）双前端锁步落地 `#[panic_handler]` 属性（独立 AST 字段、按函数符号归并的唯一性与签名校验）与 `panic(msg: String)` 内建（新增平台无关内建 `IRI_PANIC_DEFAULT` / `IRI_TRAP`：hosted 默认向 stderr 打印 `panic: <msg>` 并以退出码 101 终止，用户处理器优先，freestanding 缺处理器诊断，8086-rom 拒绝，Atalanta 静态用户程序以 `sys_exit(101)` 终止）。新增 `tests/panic/`（运行器原生 12 条 + 自定义检查 3 条）：红阶段 C11 **0/11**、L2 **0/11**；绿阶段 C11 **15/15**、L2 **14/14**（`--user-program` 为 C11 驱动选项，L2 不参与该条）。`python tools/bootstrap.py --mode l2` **12 模块二进制固定点一致**（`l2_stage2.exe == l2_stage3.exe`）；C11 全量 **746/746 PASS, 0 Failed**（Wall 85.9s）；L2 全量 **557/557 PASS, 0 Failed**（Wall 93.3s）；`python tools/verify.py --bootstrap` 退出码 0，`VERIFY OK`。新登记 `BUG-070`（`Open`）：C11 manifest 多单元包路径下跨单元的 `#[panic_handler]` 对其它单元不可见（`src/module.c` 的 `clone_extern_from_func` 不携带属性），同形程序 L2 行为正确。收口时另登记 `BUG-071`（`Open`，非本卡引入）：C11 驱动 `-o` 模式把汇编产物写在输入源文件旁，测试套件目录持续累积被忽略的 `.asm`。
- **TC-0171 / BUG-069 收口**（2026-12-26，`L2 跨调用暂存的栈相位`）：`compiler/src/codegen_x64.mtm` 把跨调用存活的 8 字节 `push` 统一改为 **16 字节相位槽**（8 字节值 + 8 字节填充，填充置于值下方，`[rsp]` 读法与 `pop` 序列不变），覆盖普通调用实参（sret 指针、方法接收者、128 位实参）、类构造实参、枚举构造 5 处、指针算术 2 处、`volatile_write`、`atomic_store`/`atomic_fetch_add`/`atomic_exchange`、赋值族 4 处共 19 处；实参区由 8 字节/槽改为 16 字节/槽（槽 j 的值在 `[rsp + 16*(ac-1-j)]`），`ac>4` 栈参路径改为 `sub rsp, 32 + stack_area` 后搬运栈参。新增 `tests/stack_phase/`（1 条，9 类路径探针）：改前 C11 **1/1** 而 L2 **0/1**（9 条路径相位读到 `0`），改后双前端 **1/1 PASS**；`python tools/bootstrap.py --mode l2` **12 模块二进制固定点一致**（`l2_stage2.exe == l2_stage3.exe`，SHA-256 `7BEC26A81344717917CC99B40DFE81352E49F98ED9B0B991022F933817CA441F`）；L2 全量默认并发 **543/543 PASS, 0 Failed**（Wall 82.3s）；C11 全量 **731/731 PASS, 0 Failed**（Wall 77.9s）；`python tools/verify.py --bootstrap` 退出码 0，`VERIFY OK`。
- **TC-0170 / BUG-068 收口**（2026-12-26，`L2 return+defer 栈对齐`）：`compiler/src/codegen_x64.mtm` 把带 `defer` 的 `return` 返回值暂存由 `push rax`/`pop rax` 改为函数帧内 `ret_save_slot` 专用槽（128 位额外 `rdx` 槽），清理调用点 `rsp` 保持 Win64 16 字节对齐；新增 `tests/defer/stack_align.mtm`（`#[naked]` 内联汇编探针写回 `rsp & 15`，覆盖早退/末尾双 `return` 共槽、双 `defer` LIFO、i128 返回值、结构体 sret），改前 C11 **5/5** 而 L2 **4/5**（探针读 `0`），改后双前端 **5/5 PASS**。顺手确认并登记 `BUG-069`（`Open`）：L2 普通调用实参等路径同样以 `push` 跨嵌套调用，第二个实参探针读 `0`，不在本卡范围。
- **L2 自举与全量复验**（2026-12-26，TC-0170 改动后）：`python tools/bootstrap.py --mode l2` **12 模块二进制固定点一致**（`l2_stage2.exe == l2_stage3.exe`，SHA-256 `6F9EFC5E0725E0EE92246AA73DB410CE5893192072834A4299DA0D2EF1327FE7`）；`python tools/test.py --compiler bootstrap/l2_stage3.exe` 默认 6 路并发 **542/542 PASS, 0 Failed**（Wall 79.2s）；`python tools/test.py`（C11，6 路并发）**730/730 PASS, 0 Failed**（Wall 62.0s）；`python tools/verify.py --bootstrap` 退出码 0，`VERIFY OK`。
- **TC-0169 / BUG-067 收口**（2026-12-26，`L2 驱动层临时目录按进程隔离`）：`compiler/src/main.mtm` 对齐 C11 `win_masm.c`，在输出目录下建 `.matum_masm_<pid>_<tick>` 隔离工作目录并覆盖 `TMP`/`TEMP`/`TMPDIR`，`mode == 2` 内部过渡 `.asm`/`.obj` 全部写入该目录、退出时恢复环境并尽力清理；`-S -c <asm>` 与 `--manifest` 模块 `.asm`/`.mtmi` 输出契约保持不变。新增 `tests/l2_tmp_isolation/`（4 条：单文件、6 路并发、`-S` 显式路径、manifest 契约），改前 L2 为 **1/4**（3 条失败）而 C11 **4/4**，改后双前端均 **4/4 PASS**。
- **C11 全量并发验证**（`python tools/verify.py --bootstrap`，2026-12-26，43 套件，6 路并发）：**729/729 PASS**（`VERIFY OK`，Wall 75.4s）。
- **L2 自举与全量复验**（同一次 `python tools/verify.py --bootstrap`）：`python tools/bootstrap.py --mode l2` **12 模块二进制固定点一致**（`l2_stage2.exe == l2_stage3.exe`，SHA-256 `7233C99682B70EAE010C41F1DFE13BC5097423FD66A3ED1D8DA57437C734510E`）；L2 全量复验取消 `-j 1` 规避，按默认 6 路并发 **541/541 PASS, 0 Failed**（Wall 67.6s）；另以 `-j 12` 压测 **541/541 PASS, 0 Failed**（Wall 84.6s）。
- **门禁全绿**：`check_docs` 0/0、`doc_version` 0、`gen_ai_index` OK、`check_context_budget` ok、`docs_site` 0 error、`VERIFY OK`。
- **TC-0168 `extern let` S2 收口**（2026-12-26，`SESSION-20261226-41`，`NP-04`）：C11（`src/ast.h`、`src/parser.c`、`src/ir/ir.h`、`src/ir/irgen.c`、`src/module.c`）与 L2（`compiler/src/ast.mtm`、`parser.mtm`、`codegen_x64.mtm`）双前端锁步落地 `extern let immut name: Type;`（静态禁止写入，含经 `address()` 别名写透与 `volatile_*`/`atomic_*` 写）与 `#[linker_symbol] extern let name: Type;`（静态禁止直接读写符号值、只允许 `address()`），后端发射契约不变；`tests/extern_let/` 新增正/边/负 9 条，C11 与 L2 均 **23/23 PASS**。
- **C11 全量并发验证**（`python tools/verify.py --bootstrap`，基座 `4586f2d` + 工作区 TC-0168 改动，2026-12-26）：**725/725 PASS**（42 套件，6 路并发，`VERIFY OK`；全量 Wall 75.9s）。
- **L2 自举与全量复验**（同一次 `python tools/verify.py --bootstrap`）：`python tools/bootstrap.py --mode l2` **12 模块固定点一致**（`native L2 bootstrap OK`，`l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`）；L2 全量复验（`-j 1`）**537/537 PASS, 0 Failed**，Wall 212.5s。
- **门禁全绿**：`check_docs` 0/0、`doc_version` 0、`gen_ai_index` OK、`check_context_budget` + `--boot` ok、`docs_site` 0 error、`format --check --staged` OK、`check_commit_msg` OK。
- **上一轮快照（TC-0164 S3，2026-12-26，`SESSION-20261226-40`）**：C11 716/716 PASS、L2 12 模块固定点一致、L2 528/528 PASS（0 Failed）；`python tools/doctor.py` `14 OK, 0 WARN, 0 FAIL`（含 `tatum_coff64_long_names`: `COFF64 long-symbol binary offset OK`）。
- **TC-0164 `i128`/`u128` S3 收口**（2026-12-26，`SESSION-20261226-40`）：S3a 算术/位运算/移位/一元负、S3b 全局/数组/指针解引用、S3c Win64/SysV 函数传参返回，C11 与 L2 双前端锁步；`tests/datatypes/` 新增 `test_i128_s3_arith`/`test_i128_s3_mem`/`test_i128_s3_abi`（`datatypes` 46/46）。
- **C11 全量并发验证**（`python tools/verify.py --bootstrap`，基座 `383f2c3` + 工作区 TC-0164 S2/S3 改动，2026-12-26）：**716/716 PASS**（42 套件，6 路并发，`VERIFY OK`；单独 `python tools/test.py -j 6` Wall 66.0s）。
- **L2 自举与全量复验**（同一次 `python tools/verify.py --bootstrap`，2026-12-26）：
  - `python tools/bootstrap.py --mode l2 --no-build`：**12 模块固定点一致 OK**（`l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`，`native L2 bootstrap OK`）；
  - L2 全量复验（`-j 1`）：**528/528 PASS, 0 Failed**，Wall 214.5s；
  - 当时已知待修：`BUG-067`（已于 TC-0169 修复，见本轮最新实测）。
- **门禁全绿**：`check_docs` 0/0、`doc_version` 0、`gen_ai_index` OK、`check_context_budget` + `--boot` ok、`format --check --staged` OK、`check_commit_msg` OK。

## 2. 未验证面

- Linux 全量语言套件尚未在 CI 上自动化跑通（见 [toolchain-capabilities.md](../reference/toolchain-capabilities.md)）；`TC-0164` 的 C11 SysV `i128`/`u128` 参数/返回路径已按 `LLD` §3 契约实现，但本机 Windows 宿主仅实跑 Win64 MASM 路径，SysV 路径待 Linux 宿主复验。
- macOS / Mach-O 后端不在承诺范围内（`01-charter.md` §1）。
- `tools/bootstrap.py` 的 Linux 分支需在 Linux 宿主环境复验。
- `TC-0168` 的 `#[linker_symbol]` 地址差值用例在本机通过外部汇编相邻 `PUBLIC` 符号模拟链接脚本边界符号；真实 GNU ld ELF 链接脚本场景待 Linux 宿主复验。
- `TC-0172` 的 Linux 目标 `panic` 默认输出与终止序列（C11 GAS 分支、L2 的 MASM→Linux 转换与 `ExitProcess` / `GetStdHandle` / `WriteFile` shim）已按 `LLD` §2 / §3 实现，但本机为 Windows 宿主，仅实跑 MASM 路径，Linux 路径待 Linux 宿主复验；Atalanta 静态用户程序的 `sys_exit(101)` 终止序列只做了汇编断言，未在内核上实跑。
- `TC-0174` 的 Linux 后端 `platform_build_from_asm` 实现（`src/platform/linux/linux_asm.c` 的 `linux_build_from_asm` 与 `src/platform/linux/platform_linux.c` 的分派，覆盖 EXE / OBJ / OBJ_WIN64 / KEX 与 ROM 共用的 `rom8086_build_from_asm`）已按 `ADR-0052` 落地，但本机为 Windows 宿主，未在 Linux 宿主构建与实跑，待 Linux 复验（RISK-02）；Windows 侧实测见 §1 首条。
- `TC-0177`（`ADR-0053` S1）自定义节发射采用 Tatum `section NAME(...)` 语法，`MATUM_TOOLCHAIN=msvc`（ml64 回退路径）不支持；节名内部点号（如 `.text.boot`）受限于当前 Tatum 词法器而禁止，待向 `tatum/.ai/inbox/` 投递交接单并获支持后再放宽；`extern "<abi>"` 显式调用约定属 S2/S3 另卡。

## 3. 复现命令

```sh
python tools/doctor.py               # 环境体检与上游 tatum 能力探针
python tools/verify.py --docs-only   # T0：文档与协作门禁
python tools/verify.py --fast        # T2：快速回归
python tools/verify.py               # T3：C11 全量并发验证
python tools/verify.py --bootstrap   # T4：C11 全量 + L2 12 模块固定点 + L2 0-Fail 复验
```

## 4. 维护规则

1. 本文件只保留最近 1~3 轮有效实测快照（≤ 24 KB）；旧记录归档至 [development-log.md](./development-log.md)。
2. 所有运行数字必须来自真实命令实测并注明日期，禁止凭记忆填写。
