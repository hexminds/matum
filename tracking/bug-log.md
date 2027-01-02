# 缺陷台账

> 本文件是**缺陷记录的唯一出处**（`docs/01-charter.md` §6）。交接记录只写 `BUG-xxx` 编号，不重复现象。
> 登记口径：凡涉及**仓库已入库代码**的真实缺陷，无论是否当场修复、是否属于本次任务范围，一律登记 `BUG-xxx`（未修标 `Open`，当场修复标 `Fixed` 并附提交号/任务卡；不属于本次授权范围的先记账、不当场修，见 `AGENTS.md` §11/§12）。本次开发过程中**尚未入库**的新增/在改代码问题直接修复即可，无需登记。
> 编号规则：三位递增、永不复用；标题行格式固定为 `### BUG-000 标题`，`tools/check_docs.py` 依赖此格式校验引用。

## 字段说明

| 字段 | 要求 |
| --- | --- |
| 发现时间 | ISO 8601 含秒与时区（`YYYY-MM-DDTHH:MM:SS+08:00`） |
| 位置 | 文件路径（必要时到行） |
| 现象 | 可复现的命令 + 实际输出 |
| 判定 | 是代码缺陷 / 文档错误 / 环境限制 / 设计如此；写清依据 |
| 状态 | `Open` / `Fixed`（写明修复提交） / `Won't fix`（写明理由） / `Degraded`（降级接受，登记风险） |

---

### BUG-001 `build.ps1 -Clean` 用通配删除，可能误删非构建产物目录

- **发现时间**：2026-11-15T13:40:00+08:00（`14:03` 复核影响面，`14:26` 更正一处误判）
- **位置**：`build.ps1` 第 69–99 行 `if ($Clean) { ... }`
- **现象**：`-Clean` 分支实际做了四类删除：
  1. `Remove-Item -Recurse -Force build/`（合理）；
  2. `Get-ChildItem -Path $Root -Recurse -Include @("*.obj","*.exe","*.pdb","*.ilk","*.asm","*.s")` 递归删掉根下所有匹配文件——这些扩展名都在 `.gitignore` 里，属**可再生的编译残留**（`*.asm` 由 `.mtm` 编译产出，测试的期望值写在各套件 `test.ps1` 的 `ExpectOutput` 字段里，**不依赖**磁盘上的 `.asm`），所以这一类误删只损失时间，不损失契约；
  3. `Get-ChildItem -Path $Root -Directory -Filter ".*" | Where-Object { $_.Name -ne ".git" } | Remove-Item -Recurse -Force`——**这一类是真损失**：删掉 `.ai/`（任务卡、会话交接、缺陷台账）、`.githooks/`（提交门禁）、`.trae-html-share-packages/`。`.ai/` 与 `.githooks/` 都不在 `.gitignore` 中，理应入库；但在首次提交前它们只是未跟踪文件，**删了无法从 git 恢复**；
  4. 根下 `out.c`、`out2.c`、`test_out*.txt`、`build_cmake/`、`out/`（合理）。
- **判定**：**代码缺陷**（安全边界缺失）。清理动作把「自己产出的路径」写成了「扩展名通配 + 目录名模式」，缺少显式白名单。
- **影响**：**高**。一次误用会删除审计轨迹与提交门禁；且由于 `-Clean` 是肌肉记忆式的日常命令，误触发概率不低。测试基准本身不受影响（更正此前"会删掉测试基准"的判断）。
- **附带发现 1**：`docs/09-operations.md` 原写「已改为只删 `build/` 与已知临时目录，仍不触碰 `.git`/`.ai`/`.githooks`」——与代码不符（违背 I-07）。本批已把该行改为「危险操作，禁止使用」并指回本条。
- **附带发现 2**：`docs/site/`（`gen_docs_site.py` 产物）原本没进 `.gitignore`，生成的 47 个页面会被 `git add` 一起提交，违背 ADR-0011 的「站点不入库」。本批已在 `.gitignore` 补 `docs/site/`。
- **建议修法**：改为**白名单**删除，只删 `build/`、`tests/test_reports/`、`tests/_test_tmp/`、`docs/site/` 四个由工具生成的路径；逐个 `Remove-Item -LiteralPath`，不使用扩展名通配；删除前打印清单并要求确认；建议把 `-Clean` 改名 `-Reset` 以避免肌肉记忆误触发。
- **状态**：`Fixed`（2026-11-15T14:08:00+08:00，TC-0002）
  - `build.ps1` 的 `if ($Clean)` 改为白名单循环，逐条打印 `remove: <rel>` + `Remove-Item -LiteralPath`；
  - 删除「按扩展名递归 `Remove-Item`」与「按 `.` 目录名匹配」两段；
  - 顺手理顺执行顺序：`-Clean` 移到工具链检查之前（清理不需要编译器）；
  - 验证：临时副本含 `.ai/`、`.githooks/`、`.trae-html-share-packages/`、`docs/design/*.md`、`tests/*.asm`、`tests/*.ps1` 与四个白名单目录，执行后 **6 项全 KEPT、4 项全 removed**。
- **关联**：RISK-12、`docs/09-operations.md` §4、ADR-0011

---

### BUG-002 `setup_env.ps1` 导出的 `INCLUDE` / `LIB` 缺 Windows SDK，默认生成器缺 `rc`

- **发现时间**：2026-11-15T11:20:00+08:00
- **位置**：`setup_env.ps1`、`CMakeLists.txt`
- **现象**：
  1. 按 `setup_env.ps1` 进入环境后直接跑 `cmake` 报 `No CMAKE_C_COMPILER could be found`——因为 `INCLUDE`/`LIB` 只含 MSVC 目录，没有 `Windows Kits\10\Include\<ver>\{ucrt,um,shared}` 与对应 `Lib`。
  2. 换 `Ninja` 生成器后进展到资源编译阶段，报 `rc ... no such file`——Windows SDK 的 `bin\<ver>\x64` 不在 `PATH` 中。
- **判定**：**环境脚本缺陷**。脚本假设 `vcvars64.bat` 能完整导出 SDK 环境，但 `vcvars64.bat` 定位 SDK 依赖 `reg.exe`；本机安全策略禁止启动 `reg.exe`，于是它**只导入了 MSVC 部分**且不报错。
- **影响**：中。构建失败会被误判为代码问题（RISK-08）。
- **建议修法**：`setup_env.ps1` 里显式探测 `Windows Kits\10\Include`/`Lib`/`bin` 的最高版本目录并追加；追加后校验 `stdio.h`、`kernel32.lib`、`rc.exe`，缺件明确报错。
- **状态**：`Fixed`（2026-11-15T14:12:00+08:00，TC-0002）
  - 新增 `Get-SdkVersionDirs`：直接扫描 `${ProgramFiles(x86)}\Windows Kits\10\Include\10.*`，按版本降序取同时具备 `ucrt`/`um`/`shared` 的版本（**不依赖注册表、不调用 `reg.exe`**）；
  - 新增 `Add-EnvPathList`：幂等追加 `INCLUDE`（ucrt/shared/um/winrt）、`LIB`（ucrt\x64、um\x64）、`PATH`（bin\<ver>\x64）；
  - 新增校验段：缺 `ucrt\stdio.h` / `um\x64\kernel32.lib` / `rc.exe` / `cl.exe` 时打印 ERROR 清单并 `return`（不用 `exit`，避免 dot-source 把调用方会话关掉）；
  - 验证：`INCLUDE` 出现 4 条 Windows Kits 路径、`LIB` 出现 2 条、`rc` 解析到 `…\Windows Kits\10\bin\10.0.26100.0\x64\rc.exe`。
  - 注意：这只解决 SDK 缺失；`cmake` 仍失败的真实原因见 BUG-006。
- **关联**：RISK-08、`docs/09-operations.md` §4

---

### BUG-003 仓库搬迁后 `build/` 内 `CMakeCache.txt` 残留旧绝对路径

- **发现时间**：2026-11-15T11:05:00+08:00
- **位置**：`build/CMakeCache.txt`
- **现象**：仓库从旧路径移动到 `src/hexminds/matum` 后，`.\build.ps1` 报
  `CMakeCache.txt ... is different than the directory c:/Users/marcv/src/matum/build`，构建直接失败。
- **判定**：**环境限制**（CMake 行为），非项目缺陷；但错误信息不直观，容易被当成代码问题。
- **影响**：低。删 `build/` 重建即可。
- **建议修法**：`build.ps1` 在检测到该错误时自动提示「删除 build/ 后重试」并给出确切命令；或在脚本开头比对缓存的源码目录与当前目录，不一致则提示重建。
- **状态**：`Degraded`（已写入 `docs/09-operations.md` 已知坑表，脚本未加自动提示）
- **关联**：RISK-08

---

### BUG-004 测试运行器清理临时目录时一次性删除大量文件，触发宿主安全策略拦截

- **发现时间**：2026-11-15T12:35:00+08:00
- **位置**：`tests/scripts/test_runner.ps1`
- **现象**：跑全量套件到中途被宿主拦截：
  `[safe-delete][SAFE_DELETE_BULK_CONFIRM_REQUIRED] {"count":50,...}`，测试在 `datatypes` 中断，后续套件未执行。
- **判定**：**环境限制**（沙箱对批量删除的确认要求）。运行器本身行为合理，但「一次删 50+ 文件」在受限环境下不可用，导致**无法取得可信的全量测试结论**。
- **影响**：中。影响的是验证能力，不是产物正确性。
- **建议修法**：运行器清理时按目录逐个删除并支持 `-KeepTemp` 跳过清理；或把临时产物集中到单一目录，退出时只删该目录。
- **补充观察（2026-11-15T14:26:00+08:00）**：`bootstrap.ps1` 默认路径清理 `tests/_test_tmp`（228 条目）时同样被拦，同一 turn 随后删 `bootstrap/stage1.obj` 也失败（`count:50`）。可确认配额是**按 turn 累计**的删除次数，不是单次目录规模。
- **状态**：`Degraded`（2026-11-15T15:13:00+08:00，TC-0004）
  - 环境限制仍在——删除配额无法从代码侧解除。
  - 但**它不再能中断测试**：`test_runner.ps1` 与 `tests/bootstrap/test.ps1` 的清理统一走 `Remove-PathSafe`，失败时打印一次 `[warn]` 并短路后续清理尝试，用例判定不受影响。
  - 验证：全量跑 `.\test.ps1`，全程 `count:50` 超额，仍跑完 129/129、退出码 0。修复前同样的条件会断在 `asm` 套件。
  - 代价：`tests/_test_tmp` 会留下残留目录，需手工或下次清理时一并处理。
- **关联**：RISK-04（无 CI，验证只能靠本地）、RISK-15

---

### BUG-005 `bootstrap.ps1` 的清理步骤丢参，导致固定点验证无法自动复核

- **发现时间**：2026-11-15T14:02:00+08:00
- **位置**：`bootstrap.ps1` 第 78 行（`stage1`/`stage2` 产物预清理）
- **现象**：执行 `.\bootstrap.ps1`，`setup_env.ps1` 正常识别 VS/SDK 后进入清理，随即失败：
  `Remove-Item: missing path operand`（由宿主包装层抛出）。
- **判定**：**代码缺陷**（参数形式不可靠）。原写法把 7 个路径作为逗号列表直接交给
  `Remove-Item` 的位置参数，在部分包装层/受限环境下参数绑定失败，整条命令报错。
- **影响**：中-高。固定点（本项目最重要的正确性信号，I-05）无法现场复跑，只能靠历史产物间接判断。
- **修法**：改为 `foreach` + `Test-Path -LiteralPath` 过滤 + `Remove-Item -LiteralPath`，逐条显式删除。
- **状态**：`Fixed`（2026-11-15T14:25:00+08:00，TC-0003）
  - 修复后 `.\bootstrap.ps1 -NoClean` 完整跑通：`native bootstrap OK`，
    `stage1.asm` 与 `stage2.asm` SHA256 均为 `7300B963E6AF5F384B52DD7F83BB5F67B51ADC6513C1C24198C4A6E914ADA944`（各 1 422 142 字节）。
- **关联**：I-05、RISK-04、GAP-05（已关闭）、`docs/plan/status.md` §5

---

### BUG-007 `bootstrap.ps1` 的 stage0 会连带跑全量测试，在受限环境下中断自举

- **发现时间**：2026-11-15T14:24:58+08:00
- **位置**：`bootstrap.ps1` 第 53 行（`& build.ps1 @BuildArgs`）
- **现象**：`stage0` 只需构建产物，但调用 `build.ps1` 时未带 `-SkipTest`，于是先跑了全量测试，
  在测试清理临时目录处被宿主拦截，自举直接中断（日志里还混出测试横幅的乱码）。
- **判定**：**代码缺陷**（职责越界）。自举只需要 stage0 编译器，测试是 `build.ps1` 的默认附加行为，
  在自举路径上属于意外副作用。
- **影响**：中。自举在配了删除护栏的机器上必然中断；且无谓地把自举耗时拉长一个数量级。
- **修法**：stage0 显式传 `-SkipTest`。
- **状态**：`Fixed`（2026-11-15T14:25:00+08:00，TC-0003）
- **关联**：BUG-004、`docs/09-operations.md` §4

---

### BUG-008 `build.ps1 -Clean` 逐项删除时不容错，单项失败即整体中断

- **发现时间**：2026-11-15T14:26:00+08:00
- **位置**：`build.ps1` 的 `if ($Clean) { ... }` 白名单循环
- **现象**：默认路径跑 `.\bootstrap.ps1` 时，`-Clean` 在删 `tests\_test_tmp`（228 条目）处被宿主拦下，
  由于 `$ErrorActionPreference = "Stop"`，循环立即终止，排在后面的 `docs\site` 也没清，
  且 `build/` 在那一轮已被清掉、无法继续。
- **判定**：**健壮性缺陷**。白名单本身是对的，但「一项失败 = 全部失败」在受限环境下放大成不可用。
- **影响**：低-中。不影响正确性，但让清理在受限环境中不可预期。
- **修法**：每项 `try/catch` 独立处理，失败项收集后汇总；有失败时打印清单、给出原因提示并 `exit 1`（不静默）。
  `bootstrap.ps1` 收到非零返回码时打印 `[warn] clean incomplete; continuing` 并继续自举（产物会覆盖写）。
- **状态**：`Fixed`（2026-11-15T14:26:00+08:00，TC-0003）
  - 实测：清理输出 `FAILED: tests\_test_tmp` 后仍继续 `remove: docs\site`，随后 `Clean INCOMPLETE` + 退出码 1，
    `bootstrap.ps1` 打印警告并完成 stage0 构建。
- **关联**：BUG-004、BUG-001

---

### BUG-006 MSBuild 因环境变量「仅大小写不同」的重复键崩溃，导致 CMake 认不出编译器

- **发现时间**：2026-11-15T14:09:00+08:00
- **位置**：`build.ps1` 的生成器选择（默认 `Visual Studio 18 2026`）；根因在宿主环境变量
- **现象**：修好 SDK 路径后 `cmake -B build` 仍报
  `The C compiler identification is unknown` / `No CMAKE_C_COMPILER could be found`。
  翻 `build/CMakeFiles/CMakeConfigureLog.yaml` 才看到真实错误：
  ```
  Microsoft.CppCommon.targets(790,5): error MSB6001: "CL.exe" 的命令行开关无效。
  System.ArgumentException: 已添加项。字典中的关键字:"HTTPS_PROXY"所添加的关键字:"https_proxy"
  ```
- **判定**：**环境缺陷触发 + 构建脚本选型不当**。默认生成器调用 MSBuild（.NET），而 `ProcessStartInfo.EnvironmentVariables`
  是大小写不敏感的字典，遇到环境块里同时存在 `HTTPS_PROXY` 与 `https_proxy` 就抛异常——`cl` 还没被真正调用就被判"未知编译器"。
  这个错误**不会**出现在 `cl` 直接编译的路径上，所以手工 `cl` 一直能构建成功，掩盖了问题。
- **影响**：中-高。`.\build.ps1`、`.\verify.ps1` 全链路不可用，门禁形同虚设；且报错信息指向编译器，极易误判成代码问题（RISK-08）。
- **建议修法**：`build.ps1` 优先使用 **Ninja** 生成器（直接调用 `cl`，不经过 .NET）；`ninja` 缺失时才回退默认生成器并明确警告。
- **状态**：`Fixed`（2026-11-15T14:12:00+08:00，TC-0002）
  - `build.ps1` 在 MSVC 分支探测 `ninja`，命中则 `-G Ninja` 并打印路径；
  - `$Generator` 由字符串改为数组，修正 `MinGW Makefiles` 分支的参数拼接；
  - 验证：`cmake -G Ninja -B build` → `The C compiler identification is MSVC 19.51.36260.0`，`cmake --build` 通过；`.\build.ps1` 全链路成功（Ninja 无缓存时重建 19 个目标）。
- **关联**：RISK-08、RISK-13、`docs/09-operations.md` §4

---

### BUG-009 编译与测试链路无超时保护，外部批处理挂起会让整套测试僵死

- **发现时间**：2026-11-15T14:50:00+08:00
- **位置**：`src/platform/windows/win_masm.c`（`write_batch`、`find_vcvars`）+ `tests/scripts/test_runner.ps1`（第 201、211、239 行）
- **现象**：用 Release 产物（175 616 字节）跑 `.\test.ps1`，进程在 `datatypes/test_integer_cast` 处**无限期停住**：

  ```
  datatypes/test_narrow_signed ... PASS
  datatypes/test_integer_cast ...          ← 之后 16 分钟无输出
  ```

  取证：
  - `matumc`（PID 30232）自 14:36:32 启动，CPU 累计 **0.02 秒**——不是在做计算，是在等；
  - 它的子进程是 `cmd.exe /c call <work_dir>\.matum_masm_30232_9448687\build.bat`；
  - 该目录里**只有 `build.bat`，没有 `out.obj`**，说明卡在 `build.bat` 第 2 行 `call "<vcvars64.bat>" >nul`，`ml64` 从未执行；
  - 本次同套件前 4 个用例（`test_bool`、`test_byte`、`test_i8`、`test_narrow_signed`）全部 PASS，说明是**间歇性**的，不是该用例特有。
- **判定**：**代码缺陷（缺超时保护）+ 环境交互**。两者叠加才致命：
  1. `write_batch()` 每编译一个文件都重新 `call vcvars64.bat`，而 matumc 进程本身已在 `setup_env.ps1` 配好的环境中（`vcvars64.bat` 正是通过 `VCINSTALLDIR` 找到的）——这次调用是**冗余**的，每次编译都多一次在本环境不可靠的批处理往返；
  2. `test_runner.ps1` 与 `win_masm.c` 都**没有超时**：前者 `Start-Process -Wait`（第 215 行）、`& $Compiler @compileArgs`（第 201/239 行）无限等待；后者 `system(cmd)` 同样无限等待。任一处挂住，整个套件就此僵死，不报 PASS 也不报 FAIL。
- **影响**：**高**。后果不是"测试失败"，而是"测试永远不结束"——日志看起来像在跑，实际已死。这会产生最危险的一类假象：把僵死当成"慢"，把超时后的进程强杀当成"环境抽风"。本次已消耗 16 分钟才发现。
- **建议修法**：
  1. `write_batch()`：先探测 matumc 进程 `PATH` 里是否已有 `ml64`（`VCINSTALLDIR` 命中时通常已有）；有则**跳过** `call vcvars64.bat`，只保留 `ml64`/`link` 两行。这既减少一次外部往返，也消除了本环境唯一的挂起点。
  2. `test_runner.ps1`：编译与运行都加超时（如 120 s），超时即判 `FAIL` 并写明 `TIMEOUT`，不要用 `-Wait` 死等；
  3. `win_masm.c` 的 `system(cmd)` 若可改，同样需要考虑超时（Windows 下需 `CreateProcess` + `WaitForSingleObject`）。
- **状态**：`Fixed`（2026-11-15T15:13:00+08:00，TC-0004）
  - `win_masm.c`：新增 `tool_on_path()`（遍历 `PATH`、**不搜当前目录**，避免源码目录劫持）与 `run_with_timeout()`（`CreateProcess` + `WaitForSingleObject` + 超时 `TerminateProcess`）。`PATH` 上同时有 `ml64.exe`、`link.exe` 且 `LIB` 非空时，`build.bat` 不再写 `call vcvars64.bat`（`LIB` 一并检查，否则 link 找不到 `kernel32.lib`）；否则回退原逻辑。
  - `win_masm.c`：`system()` 两处全部换成 `run_with_timeout()`——MASM 单步默认 60 s（`MATUM_MASM_TIMEOUT_MS` 可调），`vswhere` 探测 20 s。超时打印 `ml64/link exceeded N ms and was terminated`。
  - `win_masm.c`：`CreateProcess` 不会像 `system()` 那样自动套 `cmd /c`，而 `call` 是 cmd 内置命令，所以命令行显式写成 `cmd.exe /c call "..."`。这是改造过程中被验证抓到的第二个坑（第一次改完编译直接失败，退出码 -1）。
  - `test_runner.ps1`：`run` 与 `run_input` 两处执行改为 `Start-Process -PassThru` + `WaitForExit(ms)`，超时 `Kill()` 并标 `[TIMEOUT after Ns]`（`MATUM_RUN_TIMEOUT_SEC`，默认 60）。清理统一走 `Remove-PathSafe`，失败只警告一次（见 BUG-004）。
  - `tests/bootstrap/test.ps1`：6 处 `Remove-Item` 一并换成 `Remove-PathSafe`。
  - **验证**：`--verbose` 输出 `asm: ml64/link found in PATH, skipping vcvars64.bat`；`MATUM_MASM_TIMEOUT_MS=1` 时 46 ms 内结束并报超时（不再挂）；Release 产物全量 129/129；固定点 SHA256 与改动前**完全一致**（`7300B963…ADA944`），证明未触及代码生成。
  - **验证（超时本身，2026-11-15T15:34）**：当时只做到代码级确认，TC-0005 补了常驻用例 `limits/test_runaway`（`while (1 == 1)`，`TimeoutSec=2`，`ExpectExit=-1`）。全量 130/130 里它 PASS，即真的被 2 秒杀掉并标记 `[TIMEOUT after 2s]`；单独启动该产物 3 秒后仍未退出，证明循环没被优化掉。这条用例本身就是护栏：把 `WaitForExit(ms)` 改回死等，它会挂住而不是假装通过。
- **关联**：RISK-08、RISK-15、`docs/09-operations.md` §4

---

### BUG-010 `verify.ps1` 在测试失败时仍打印 `VERIFY OK`（build.ps1 吞掉测试退出码）

- **发现时间**：2026-11-15T17:00:00+08:00
- **位置**：`build.ps1` 第 206–219 行（测试调用段 + 末尾无条件 `exit 0`）
- **现象**：提交落地后按 `plan/status.md` §7 跑完整 `.\verify.ps1`，末尾同时出现：

  ```
  FAILURE: 1 test(s) failed.
  VERIFY OK
  ```

  进程退出码 **0**。也就是说测试红了、唯一的验证入口报绿。
- **判定**：**代码缺陷**（退出码没有沿调用链冒泡）。调用链三层，只有中间一层掉了：

  | 层 | 行为 |
  | --- | --- |
  | `test.ps1` | 失败时打印 `FAILURE: N test(s) failed.` 并 `exit 1`（**正确**） |
  | `build.ps1` | `& $TestScript` 之后不读 `$LASTEXITCODE`，末尾无条件 `exit 0`（**缺陷**） |
  | `verify.ps1` | 只看 `build.ps1` 的退出码 → 拿到 0 → `VERIFY OK`（逻辑正确，被上游骗了） |
- **影响**：**高**。这条链是 `AGENTS.md` 与 `docs/process/ai-workflow.md` §7 里唯一的验证入口；它假绿时，所有"门禁全绿"的结论都失去意义，而且失败会被当成通过写进文档。产生的原因也很隐蔽：`test.ps1` 的 `exit 1` 确实发生了，只是被上一层吃掉。
- **复现**：任意让测试失败的条件下跑 `.\build.ps1`，观察它仍以 0 退出。本轮实测用 `MATUM_MASM_TIMEOUT_MS=1` 让三个 `limits` 用例全部编译超时。
- **建议修法**：`build.ps1` 在 `& $TestScript` 之后检查 `$LASTEXITCODE`，非零即带原码 `exit`；`verify.ps1` 无需改动。
- **状态**：`Fixed`（2026-11-15T17:10:00+08:00，TC-0008）
  - `build.ps1`：测试调用后新增 `if ($LASTEXITCODE -ne 0) { ... exit $LASTEXITCODE }`，并在红色输出里写明 `TEST FAILED (test.ps1 exit N)`，让失败来源一眼可辨；
  - **验证（负向）**：`MATUM_MASM_TIMEOUT_MS=1` + `-Test limits` → 3 个用例 `FAIL (exit=1)` → 打印 `TEST FAILED (test.ps1 exit 1)` → `build.ps1` 退出码 **1**（修复前是 0）；
  - **验证（机制）**：`& script.ps1`（内含 `exit 7`）后 `$LASTEXITCODE` 为 7，确认脚本 `exit` 能冒泡——这是本修法的前提假设，单独探针确认过；
  - **验证（正向）**：`.\verify.ps1` 全量 **130/130**、`VERIFY OK`、退出码 0、45 s；
  - **未取证的边角**：`verify.ps1` 的 `VERIFY FAILED` 分支没有跑满全量——1 ms 预算下每个失败用例还要等一轮清理超时，10 分钟只跑到 43/130，主动掐掉。它依赖的输入（`build.ps1` 返回 1）已端到端取证，该分支本身只是 `$LASTEXITCODE` 判断。
- **附带发现（同批 129/130 的归因）**：发现本缺陷那次 `verify.ps1` 的失败用例是 `limits/test_runaway`，失败在**编译**阶段：`ml64/link exceeded 60000 ms and was terminated`。单独用同一二进制重编同一文件耗时 **2.2 s**，`limits` 套件随后 3/3 通过——属**间歇性环境问题**（`setup_env.ps1` 里的 `vcvars64.bat` 会调被安全策略拉黑的 `reg.exe`，被拦时 `LIB`/`PATH` 可能不全，matumc 于是退回每次编译都 `call vcvars64.bat`，偶尔拖满 60 s 超时）。不是代码回归，但也说明"超时保护"与"退出码正确"缺一不可：前者防僵死，后者防假绿。
- **关联**：TC-0008、BUG-009、NFR-04、`docs/09-operations.md` §4

---

### BUG-011 大栈帧缺少栈探测，Windows 上以 `0xC0000005` 随机崩溃

- **发现时间**：2026-11-16T01:15:00+08:00
- **位置**：`src/backend/x64_ir.c` `emit_function()` 的序言发射（原为无条件 `sub rsp, <frame>`）
- **现象**：为 G2 的「`limits` 覆盖 5000 符号 / 5000 字面量」做规模探针时，一个只有 5000 条 `use("L")` 调用的 `main` 直接以 `-1073741819`（`0xC0000005`，访问违规）退出。**不稳定**：同一二进制连跑 12 次，7 次崩、5 次正常。程序里没有任何指针、数组或递归。
- **误判过程**（记录下来是为了避免下次重复）：先以为是字面量池相互作用——纯字符串 5000 正常、纯浮点 5000 正常，两者混合才崩。实际上这两个维度都只是在改变 `main` 的栈帧大小，混合探针恰好把帧推过了某个阈值。
- **定位证据**：
  1. `cdb -c "sxe av; g"` 抓到现场：`Access violation - code c0000005 (first chance)`，并给出 `WARNING: Stack overflow detected. The unwound frames are extracted from outside normal stack bounds`，故障帧 `np_s5000_f500+0x85fd`、返回地址 `0`。
  2. 生成的汇编里 `main PROC` 只有一条 `sub rsp, 44016`，中间没有任何页探测。
  3. **因果实验**：把同一份 `.asm` 里那一行换成逐页探测循环后重新 `ml64`+`link`——补丁产物 **12/12 正常**，原产物 **7/12 崩溃**。两份二进制只差这三条指令。
- **根因**：Windows 的栈按需提交，只在写入触发 guard page 时才把下一页提交进来。序言一次性 `sub rsp, N`（N ≥ 一页）后直接写帧底部，等于跳过中间所有 guard page，落进「已保留但未提交」的内存 → `0xC0000005`。是否崩溃取决于进入 `main` 时已提交了多少栈页（环境、加载器、调试器都会改变它），所以表现为随机。这正是 MSVC 用 `__chkstk` 处理的问题，本项目此前没有对应物。
- **影响**：**高**。任何单函数栈帧超过当前已提交栈区的程序都会随机崩，且崩在启动阶段、与源码语义无关，极难归因。触发门槛不高：6000 条语句的函数帧约 48 KB 就稳定复现（6/6 崩）。
- **修法**：`x64_ir.c` 新增 `emit_stack_alloc()`。`frame >= 4096` 且目标为 MASM 时发射逐页探测循环（`sub rsp, 4096` → `or dword ptr [rsp], 0` → 循环 → 余数），否则保持原来的单条 `sub rsp`。`g_target` 由 `x64_emit_program()` 的形参赋值，标签计数器每次发射重置。GAS/Linux 不探测：内核在缺页时自动扩展栈。**未改 `Backend` 结构**，属实现缺陷修复（L1）。
- **验证**：
  - 6000 条语句的探针：修复前 **6/6 崩**（`0xC0000005`），修复后 **6/6 退出码 0**；
  - 小帧程序汇编**逐字节未变**：`tests/control_flow/test_control_flow.mtm` 的 `.asm` 在修复前后 SHA256 均为 `19DAB1AC…1CB3`（做法：`git stash` 回退源码重建旧产物，各自生成汇编后比对）；
  - 常驻用例 `limits/test_many_statements`（6000 条语句）加入 `limits` 套件并通过；
  - 固定点 SHA256 仍是 `7300B963…ADA944`（stage1 = stage2），证明未触及语义；
  - 全量 **131/131**、15 套件、退出码 0。
- **不修的部分**：栈帧随语句数线性增长（6000 条 ≈ 48 KB），原因是槽位不复用。本缺陷只修「大帧会崩」，帧膨胀本身属分配策略，改 `layout_function` 风险另评（TC-0010 边界 2）。
- **状态**：`Fixed`（2026-11-16T02:05:00+08:00，TC-0010）
- **关联**：TC-0010、RISK-16、NFR-04、`docs/09-operations.md` §4

---

### BUG-012 负数全局初值被静默丢成 0（`let g: i8 = -5;` 编出 0）

- **发现时间**：2026-11-18T02:35:00+08:00
- **位置**：`src/ir/irgen.c` `lower_global_var()` 的初值分支
- **现象**：8086 目标的 `s2_tables.mtm` 里 `let small: i8 = -5;` 断言 `small + 5 == 0` 一直为假。查 8086 的发射产物，`.db` 是 `0` 而不是 `0xFB`；换 x64 目标编同一份源码（`let g: i32 = -5;`），数据段同样是 `.long 0`，`main` 打印出来是 `0`。
- **根因**：AST 里负数不是 `AST_NUMBER`，而是 `AST_UNARY("-")` 包一个正数字面量。`lower_global_var()` 只处理 `AST_NUMBER` / 浮点 / 字符串 / 枚举，负号分支不存在，于是初值落到 `IR_INIT_NONE`，发射成 0。**任何目标、任何整数类型都受影响**，与 8086 无关。
- **影响**：**高**。全局常量表里写负数会静默变成 0，没有任何诊断（NFR-05）。
- **修法**：`lower_global_var()` 增加 `AST_UNARY("-"/"+")` 包 `AST_NUMBER` 的分支，取负/取正后写入 `init_int`。
- **验证**：
  - x64：`let g: i32 = -5;` + `println(g)` 输出 `-5`（修复前 `0`）；
  - 8086：`tests/rom8086/s2_tables` 的 `neg_ok` 检查由假转真，用例从 FAIL 转 PASS；
  - 全局数组初值未受影响（走另一条分支），`tests/datatypes/test_global_typed` 等既有用例保持绿；
  - 自举固定点 SHA256 仍为 `058009400DCCC2C0720AC4F21C93ABDA0F087544EB7F64F20C0E1685FB3F02CD`（stage1 = stage2）。
- **状态**：`Fixed`（2026-11-18T02:40:00+08:00，TC-0019）
- **关联**：TC-0019、FR-28、NFR-05

---

### BUG-013 未定义标识符不报错，被当成全局符号发给汇编器

- **发现时间**：2026-11-18T03:15:00+08:00
- **位置**：语义解析阶段（`src/module.c` / `src/ir/irgen.c` 的标识符解析）
- **现象**：写 `let x: int = nosuchname;`（该名字从未声明），`matumc -S` **退出码 0**，产物里是 `lea rdx, matum_g_nosuchname`。8086 目标同理会发 `mov ax, [mtm_g_nosuchname]`。错误要等到 `ml64`/`link`（或 NASM）才以「undefined symbol」暴露，位置与原因都指向汇编/链接阶段，与真正写错名字的那一行无关。
- **判定**：代码缺陷（NFR-05：诊断不得把问题推给下游工具）。
- **影响**：**中**。写错变量名会看到链接期错误，而不是 `文件:行: error: undefined symbol 'nosuchname'`；自举链（走 stdin/stdout + `ml64`）里更绕。
- **修法**：`src/ir/irgen.c` 在 `lower_ident` 的全局回退链末端加 `ident_is_known()` 判定（全局变量 / 顶层数组 / 全局字符串 / 函数名 / 枚举常量五种任一命中即放行，全落空报 `undefined symbol '<名字>'`）；`matumc.mtm` 的 `load_ident` 同口径，行号取 `tok_line[tok_pos - 1]`，名字经 `print_pool_name()` 输出（用 `print_chars` 而非 `print_char`——stage1 的前导库没有后者，属 RISK-01 的双前端差异）。
- **验证**：红阶段 `modules` 13/15（2 FAIL，旧行为 exit 0）；绿阶段全量 **159/159**（新增 `modules/undefined_ident`、`modules/undefined_ident_in_expr`、`bootstrap/stage1_undefined_ident`）。固定点变为 `4E495AFA…7BBA6C`（`matumc.mtm` 改动所致，stage1 = stage2 仍成立）。
- **状态**：`Fixed`（2026-12-10T20:05:00+08:00，TC-0022，提交 `258d51b`）
- **关联**：TC-0019（发现场景）、TC-0022、FR-24、NFR-05

---

### BUG-014 `a + b` 在 `b` 是 1 字节变量时被算成 `2 * b`

- **发现时间**：2026-11-18T03:52:00+08:00
- **位置**：`src/backend/backend_8086.c` `IR_BINOP` 的两个 `load_operand` 调用顺序
- **现象**：`tests/rom8086/s3_ram.mtm` 的第 3 项检查（`table` 填 0..7 后求和应为 28）在 Bochs 里输出 `0`，整套打 `11011`。S2 时期同一个加法形态没暴露，因为 `s2_tables` 的数组全零、`0 + 0` 与 `2 * 0` 无法区分。
- **根因**：`load_operand()` 装载 1 字节操作数时要经 `AL` 做 `cbw`/零扩展，因此**必然破坏 `AX`**。`IR_BINOP` 先 `load_operand(a, "ax")` 把左操作数放进 AX，再 `load_operand(b, "bx")`——当 `b` 是 1 字节时，`mov al, [b]` 把刚装好的左操作数低字节覆盖掉，之后 `mov bx, ax` 得到的是 `b` 的扩展值，`add ax, bx` 实际是 `b + b`。
- **影响**：**高**。任何「16 位左操作数 + 8 位右操作数」的二元运算都错（`+ - * / % & | ^ << >>` 与比较全中），且只在运行期表现为数值不对，无任何诊断。x64 后端不走这条路径，不受影响。
- **修法**：确立 `load_operand` 的寄存器契约（只保证请求的寄存器正确、会破坏 AX），`IR_BINOP` 改为**先装 BX 再装 AX**。其它多操作数指令（`IR_PTR_ADD/PTR_SUB/PTR_DIFF`、`IR_STORE_ARR/STORE_IND`）本来就是「先 BX 后 AX」，不受影响，已在注释里写明契约。
- **验证**：`tests/rom8086/s3_ram` 输出由 `11011` 变为 `11111`（5/5）；`s2_arith` 23 项仍全 1；全量测试与自举固定点见 TC-0020。
- **状态**：`Fixed`（2026-11-18T03:56:00+08:00，TC-0020）
- **关联**：TC-0020、ADR-0015、FR-28、NFR-05

---

### BUG-015 VS 升级后 `build/CMakeCache.txt` 钉死旧编译器路径，`verify.ps1` 在配置阶段失败

- **发现时间**：`2026-12-10T19:02:00+08:00`
- **位置**：`build/CMakeCache.txt` 的 `CMAKE_C_COMPILER`；触发点在 `build.ps1` 的 `[configure] cmake -B build`
- **现象**：间隔 22 天首次跑 `.\verify.ps1`，文档门禁三条静默通过后停在构建：

  ```
  -- The C compiler identification is unknown
  CMake Error at CMakeLists.txt:2 (project):
    The CMAKE_C_COMPILER:
      C:/Program Files/Microsoft Visual Studio/18/Enterprise/VC/Tools/MSVC/14.51.36231/bin/Hostx64/x64/cl.exe
    is not a full path to an existing compiler tool.
  ```

  此时 `setup_env.ps1` 已正确找到 `MSVC/14.52.37025` 的 `cl/ml64/link`——缓存里的旧路径与现装版本不一致，与环境变量无关。
- **判定**：**环境限制**（CMake 缓存语义：`CMAKE_C_COMPILER` 是缓存变量，重配置不会自动改写）。与 BUG-003 同源（缓存里留绝对路径），但触发源不同：BUG-003 是仓库搬家，本条是**工具链换版本**。
- **影响**：**中**。表现为"构建挂了"而报错指向编译器的绝对路径，容易被误判为代码或环境变量问题；`verify.ps1` 的第一条门禁也因此没跑到（日志看起来像部分通过）。
- **修法（已执行）**：`.\build.ps1 -Clean` 白名单清理后重建。重建后全量 156/156、固定点 `0580094…F02CD` 未变（`plan/status.md` §1/§5）。
- **可选根治（未做）**：`build.ps1` 在 configure 失败时读取 `CMAKE_C_COMPILER` 并 `Test-Path`，为假则自动提示或执行白名单清理。属独立 L1 卡，本轮授权范围是复基线，不动脚本。
- **状态**：`Degraded`（降级接受；判定方法与修法已写入 `docs/09-operations.md` §4 坑表）
- **关联**：BUG-003、RISK-08、NFR-04、`plan/status.md` §1

---

### BUG-016 rom8086 套件每条用例白等 20 秒，等待期间 Bochs 无限刷 `libpng warning`

- **发现时间**：`2026-12-11T18:03:03+08:00`（用户在 TC-0034 收口后指出「测试里有 Bochs 反复报错」，复现确认）
- **位置**：`tests/rom8086/test.py` 的 `run_rom()`——原实现 `proc.communicate(timeout=PORT_E9_TIMEOUT)`（`PORT_E9_TIMEOUT = 20.0`）
- **现象**：按套件里的同一份 bochsrc 手工跑 smoke ROM，输出 `MATUM-SMOKE` 后**进程不退出**，随后每帧刷一行：

  ```
  libpng warning: iCCP: known incorrect sRGB profile
  ```

  无限重复，直到外部 kill。套件里 8 条执行类用例各要等满 20 秒再 kill（≈160 秒/轮），捕获文本被噪声占满；结果仍是 14/14 PASS，所以这不是被测代码失败，而是**测试基础设施的等待策略**问题。
- **判定**：**测试基础设施缺陷**，不是被测代码缺陷。ROM 打完证据停在 `_halt` 自旋是设计如此（裸机没有可返回的调用者）；`libpng warning` 来自 Bochs 自带 PNG 资源的 sRGB profile，与客户机程序无关。原实现的错在于「等进程自己退出」，而这类程序永远不会退出。
- **影响**：**中**。表现为「测试跑不完 + 满屏报错」，极易被误判为 8086 后端坏了，进而怀疑整个 ROM 判定通道；实际一直是通过的。另外每次跑都白烧 160 秒。
- **修法（已执行）**：`run_rom(..., stop_on=None)` 改为读线程逐行收流，出现「整行恰好等于 stop_on」（证据串）即 `kill`；同时丢弃 `libpng warning:` 行，**其它行（含 Bochs 真正的报错）原样保留**——不能连带吞掉错误。改后 14/14 仍通过，整轮 **41.5 秒**，无残留 `bochs` 进程。
- **状态**：`Fixed`（`fix(tests): BUG-016 rom8086 早退判据与 libpng 噪声过滤`）
- **关联**：ADR-0014、ADR-0015、T-15、FR-28、`04-tech-selection.md` §3（Bochs 属外部工具）、`plan/status.md` §3

### BUG-017 rom8086 每跑一轮反复弹控制台窗口，干扰工作并使系统看起来卡死

- **发现时间**：`2026-12-12T18:54:56+08:00`（用户第二次反馈「Bochs 测试导致系统反复弹窗、卡死」）
- **位置**：`tests/rom8086/test.py`——`run_rom()` 的 `subprocess.Popen`、`case_smoke()` 的 NASM `subprocess.run`、`compile_rom()` 的 matumc `subprocess.run`
- **现象**：从没有控制台的父进程（桌面端助手 / IDE）启动套件时，Windows 为**每个**子进程新建一个控制台窗口；rom8086 一轮十几个进程，窗口反复弹出，Bochs 还持续往窗口刷帧信息。BUG-016 修掉的是 stdout 里的 `libpng warning` 噪声，**没有**消除宿主窗口，所以用户仍看到弹窗。
- **判定**：**测试基础设施缺陷**，不是被测代码缺陷。bochsrc 里的 `display_library: nogui` 只控制客户机显示，管不到宿主的控制台窗口；两者无法互相替代。
- **影响**：**高**。弹窗打断日常工作，Bochs 刷屏叠满窗口极易被当成系统挂死；用户两次要求处理。
- **修法（已执行）**：新增 `hidden_console()`，Windows 上给所有子进程传 `CREATE_NO_WINDOW` + `STARTUPINFO(SW_HIDE)`，POSIX 返回空字典保持跨平台。三处调用点统一展开，测试判定逻辑一条未改。
- **状态**：`Fixed`（本轮复跑 `.\test.ps1 -Category rom8086 -NoReport`：**14/14 PASS、41.6 秒、无残留 bochs 进程**，三道文档门禁 0/0/0）
- **补充（2026-12-12T19:05:58+08:00）**：控制台窗口确实消除了（`MainWindowHandle=0` 实测），但它**不是**用户反复看到的弹窗——真凶是 BUG-018 的 Bochs 模态 WARNING 框。本条只解决窗口噪声，不解决卡死。
- **关联**：BUG-016、BUG-017→BUG-018、ADR-0014、ADR-0015、FR-28、`09-operations.md` §4

### BUG-018 Bochs 对 IF=0 的 HLT 弹模态 WARNING 框，宿主被模态框卡死

- **发现时间**：`2026-12-12T19:00:57+08:00`（用户贴出截图 `[CPU0] HLT instruction with IF=0!`，标题 WARNING、带「确定」按钮）
- **位置**：两处停机序列——`tests/rom8086/smoke_bios.asm` 的 `done:`，以及 `src/backend/backend_8086.c` 生成的 `_halt:` 序列，原样都是 `cli` + `hlt` + `jmp`。
- **现象**：Bochs 3.1 见到客户机在 IF=0 下执行 HLT，会弹一个**模态** WARNING 框并停在那等用户点「确定」。宿主因此无法操作、浏览器和聊天界面都卡住。这是 Bochs 自身的 GUI 弹窗路径：`display_library: nogui` 管不到它，`-q` 管不到它，stdout 过滤（BUG-016）和 `CREATE_NO_WINDOW`（BUG-017）也都管不到它。抓运行中的 bochs 进程 `MainWindowHandle=0`，说明弹框不是它主窗口，而是 Bochs 内部另起的MessageBox——这也是前两轮没定位到的原因。
- **判定**：**被测 ROM 的停机序列缺陷**，非测试框架、非编译器前端。裸机 ROM 停在那里不需要 HLT；HLT 的语义是「等中断唤醒」，而这里已经 `cli`，Bochs 认为这是错误用法。
- **影响**：**严重**。模态框直接卡死宿主桌面，用户连续三轮反馈，期间无法正常回复。
- **修法（已执行）**：两处 `hlt` 用 `nop` **等长替换**（1 字节 → 1 字节）后接 `jmp` 自旋。等长是关键：`data_budget_boundary` 把代码段终点精确卡在 0xE000，第一次改成删掉 hlt（短 1 字节）导致 `over_by_one` 越界用例反而放行、13/14，改回等长后 14/14 恢复。`run_rom` 见到证据串即 kill，自旋不会长期空转。
- **状态**：`Fixed`（`.\build.ps1 -SkipTest` 重建 + `.\test.ps1 -Category rom8086 -NoReport` → **14/14 PASS、41.5 秒、无残留 bochs**，手工复现确认 Bochs 输出流里证据串仍是整行 `1`）
- **关联**：BUG-016、BUG-017、ADR-0014、ADR-0015、T-15、FR-28、`09-operations.md` §4

---

### BUG-019 L2 自举编译器跨模块全局赋值把立即数当地址写，导致运行时 AV

- **发现时间**：`2026-12-15T22:06:00+08:00`
- **位置**：`compiler/src/codegen_x64.mtm` 的 `AST_ASSIGN` 分支（约 3265–3288 行）；`emit_lvalue_addr` 对跨模块全局符号的左值寻址
- **现象**：`l2_stage3.exe -o build/modchk.exe tests/modules/test_modules.mtm` 链接成功（符号隔离正确），但运行 `exit=139`（`0xC0000005`）。`main` 里的 `factor = 8;`（`factor` 是 math.mtm 的 export 全局，主入口只有 `EXTERN factor:QWORD`）被发射成 `mov rax, 8 / pop rcx / mov qword ptr [rcx], rax`——右值立即数 8 被 `pop` 进 rcx 当作写入地址，向地址 8 写内存而崩溃。期望输出 `43/8/10/2` 全程无输出。
- **判定**：**代码缺陷**（L2 自举编译器左值寻址缺失跨模块全局路径）。主入口单元编译时 `find_global_idx` 找不到定义在别的模块的 `factor`（本单元只有 EXTERN 声明），于是落到通用 `emit_lvalue_addr` 分支；该分支对「外部全局符号」返回的是符号值本身（零初始化为 0 或立即数）而非其地址，导致写入目标错误。C 前端 `src/module.c` 在统一符号分析阶段已解析出这类跨模块全局引用，L2 无对应阶段。
- **影响**：**中**。阻塞 `modules/test_modules`、`test_struct_by_value_module` 等含「主入口写库模块 export 全局」的用例。C 前端路径不受影响（C 前端 modules 20/20）。
- **建议修法**：在 `emit_lvalue_addr`（或 `AST_ASSIGN` 的 fallback 前）补一条：当左值是 AST_IDENT 且解析为跨模块全局（`sr_find_sym` 命中 `sym_kind==1`、且 `sym_mod != cg.cur_mod_idx`）时，发射 `lea rax, <symbol>`（取符号地址）后再按右值写入，而不是把符号当指针解引用。需与 TC-0079 的 export 符号修饰共用同一套链接名。
- **状态**：`Fixed`（在 `emit_lvalue_addr` 的 `AST_IDENT` 分支补齐跨模块 `sr_find_sym` `sym_kind==1` 的 `lea rax, <prefix><sym>` 寻址）
- **关联**：TC-0078、TC-0079、FR-17

---

### BUG-020 TC-0099 引入 `type` 关键字破坏 `matumc.mtm` 自举源码参数名，bootstrap 固定点断裂

- **发现时间**：`2026-12-19T14:10:00+08:00`
- **位置**：`src/lexer.c`（`type` → `TOK_TYPE` 关键字，TC-0099 / commit `11aa4db` 引入）；`matumc.mtm`（15 处 `type` 参数名/引用）
- **现象**：`.\bootstrap.ps1 -NoClean` 在 stage1 编译 `matumc.mtm` 时报 `matumc.mtm:500:20: error: expected ), got 'type' (TYPE)`。`type` 自 2026-11-17 起就是 `matumc.mtm` 的参数名（`add_token(type: int, ...)`，commit `0250e0f`），TC-0099 于 2026-12-18 把 `type` 提升为关键字后，parser 要求参数名是 `TOK_IDENT`（`src/parser.c`），所有 `type` 参数名变非法。
- **判定**：**回归**（TC-0099 引入 `type` 关键字未同步 `matumc.mtm` 自举源码的既有 `type` 参数名）。共 15 处：`add_token`、`expect_tok`、`is_struct_type`、`is_pointer_type`、`pointer_depth`、`pointer_base`、`make_pointer_type`、`pointer_pointee`、`type_size`、`struct_field_find`、`loc_add`、`loc_add_param`、`glob_add`、`fn_add_param`、`emit_struct_copy`。
- **影响**：**高**。bootstrap 固定点（FR-23、I-05）无法现场复跑，`stage1.asm`/`stage2.asm` 无法生成。
- **修法（已执行）**：把 `matumc.mtm` 里 15 处 `type` 参数名/引用重命名为 `ty`（`add_token` 用 `tok_type`），纯词法重命名、语义等价，不影响生成的汇编；函数名 `type_size`/`is_struct_type`/`is_pointer_type` 与数组名 `loc_type`/`glob_type`/`fn_ptype`/`tok_types` 保持不动。修复后 `.\bootstrap.ps1 -NoClean` 通过，`stage1.asm == stage2.asm`（SHA256 `14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047`）。
- **状态**：`Fixed`
- **关联**：TC-0099（ADR-0028）、TC-0102、FR-23

---

### BUG-021 git 套件夹具非幂等，`verify.ps1 -Bootstrap` 的 L2 全量复验二次 `git commit` 报「nothing to commit」

- **发现时间**：`2026-12-20T00:30:09+08:00`
- **位置**：`tests/git/test.ps1`（第 27–48 行动态夹具：`New-TestWorkDir` 按 `$PID` 命名、`$Repo` 固定为 `git-<PID>/repo.git`）
- **现象**：`.\verify.ps1 -Bootstrap` 在同一进程内先由 `build.ps1` 跑一遍全量测试、再由 `tests/test.ps1` 用 L2 自举编译器复跑一遍全量测试；两遍 `New-TestWorkDir` 返回同一个 `tests/_test_tmp/git-<PID>`，第二次进 git 套件时 `repo.git` 已含同名提交，夹具里 `git commit -m "fixture"`（第 48 行）命中 `On branch master nothing to commit, working tree clean`（exit=1），随即 `throw "git commit failed"` 使套件失败。单独跑 `.\verify.ps1`（进程内只跑一遍全量）不触发；git 套件单跑、L2 自举固定点（`stage2.asm == stage3.asm`，12 modules）均正常。
- **判定**：**代码缺陷**（夹具非幂等）。`New-TestWorkDir` 以 `$PID` 作唯一后缀，进程内多次调用返回同一目录，而 git 夹具的 `git init`/`git commit` 假定目录全新；其它套件因逐用例重写夹具文件而恰好幂等，git 套件因「同名提交下 nothing to commit」而暴露。
- **影响**：**中**。`verify.ps1 -Bootstrap` 的 L2 全量复验阶段必然失败；首次全量测试与普通 `verify.ps1` 不受影响。
- **建议修法**：夹具第 33 行 `New-Item -ItemType Directory -Force -Path $Repo` 之前先 `if (Test-Path -LiteralPath $Repo) { Remove-Item -LiteralPath $Repo -Recurse -Force }`（或改用 `git commit --allow-empty`），使夹具对同 PID 二次进入幂等；修后以「同进程连跑两遍 git 套件」复验。
- **状态**：`Fixed`（TC-0119，`2026-12-21T23:34:22+08:00`）
- **修复**：`tests/git/test.ps1` 在创建 `$Repo` 前清理已存在目录。红阶段同进程连跑两遍：第一遍 8/8、第二遍 `git commit failed (exit=1)`；绿阶段两遍均 8/8，`test.ps1 -Category git -NoReport` 8/8；`verify.ps1` 469/469；`verify.ps1 -Bootstrap` 的 L2 git 套件 8/8（原失败点消失），但整条命令仍因 L2 既有 19 条非 git 失败返回 `test-l2`（`ir_ssa` 14、`functions` 3、`basics/scope_token_lex` 1、`limits/test_many_symbols` 1，属 L2 对齐缺口，另记）。
- **关联**：TC-0036（git 依赖获取编排）、TC-0119（修复）、`tests/scripts/test_runner.ps1` `New-TestWorkDir`、`verify.ps1`

---

### BUG-022 函数指针返回 `pointer(T)` 参与重载取址消歧时返回 tag 比对漏匹配（L2 前端）

- **发现时间**：`2026-12-21T21:20:00+08:00`
- **位置**：`compiler/src/codegen_x64.mtm`（`fn_type_matches_func` 第 3147 行：`type_tok_tag(cg, ftp.elem_tok) != fn_ret_type[fi]`）
- **现象**：TC-0111 使函数类型 `function(int): pointer(byte)` 的返回类型解析成功后，函数类型节点的 `elem_tok` 指向最内层元素 token（`byte`）、`ptr_depth=1`。`fn_type_matches_func` 用 `type_tok_tag(elem_tok)` 得到 `TY_U8`，而函数定义侧 `fn_ret_type` 为 `TY_PTR`（`node_type_tag` 对 `ptr_depth>0` 的返回值），两者不等 → 重载取址（`hits>1`）时该候选被判为不匹配。
- **判定**：**代码缺陷**（返回 tag 比对未考虑 `ptr_depth`）。非重载场景（本卡正例）不触发：`emit_fn_addr_typed` 仅在重载时走 `fn_type_matches_func`，单函数直接取址，故 TC-0111 正例双前端均编译通过、16/16 绿。
- **影响**：**低**。仅影响"同名重载函数 + 函数指针返回 pointer 类型 + 取址消歧"的组合场景；当前测试集无此组合。
- **建议修法**：让 `fn_type_matches_func` 依据函数类型节点的 `ptr_depth` 推导返回 tag（`ptr_depth>0` → `TY_PTR`），而非直接用 `type_tok_tag(elem_tok)`；同步复核 `expr_is_str_fn`/`loc_fn_ret` 的 String 判断路径。涉及 `codegen_x64.mtm`（可能 `ast.mtm`），须新开任务卡并复验双前端固定点（I-05）。
- **状态**：`Fixed`（TC-0112，`2026-12-21T21:27:00+08:00`）
- **修复**：L2 codegen 新增 `fn_type_ret_tag`（`ptr_depth > 0 → TY_PTR`），`fn_type_matches_func` 与 `loc_fn_ret`/`glob_fn_ret` 三处写入统一改用该函数；正例 `test_fp_overload_pointer_return`、负例 `err_fp_overload_pointer_return` 入 functions 套件。L2 固定点 12 模块一致，verify 458/458。
- **关联**：TC-0111、TC-0112、ADR-0026、FR-13

### BUG-023 函数指针参数含 pointer(T) 时 L2 错选重载并误计参数个数

- **发现时间**：`2026-12-21T21:22:00+08:00`
- **现象**（`2026-12-21T21:31+08:00` 复核纠正）：目标签名 `function(pointer(byte)): pointer(byte)` 对 `pick(pointer(byte))` / `pick(int)` 取址时，**C11 消歧正确**（选中 `matum_fn_pick__ov0`）；**L2 静默选中 `pick__ov_i32`（int 版本）**。L2 间接调用该指针时报 `function pointer call expects 4 argument(s), got 1`。此前记录的「C11 参数类型不匹配」是另一场景：用 `null` 字面量作实参（`f(null)`）时 C11 在 irgen 报 `expected 'pointer(u8)', got 'pointer(u8)'`，与重载消歧无关，改用有类型的 pointer 变量即可通过。
- **判定**：**L2 代码缺陷**——`fn_type_argc` / `fn_type_arg_tag` / `fn_type_matches_func` 按单个 token 逐个参数计数与比对，`pointer(byte)` 的 4 个 token（`pointer`、`(`、`byte`、`)`）被当成 4 个参数；`type_tok_tag(pointer)` 得 TY_I32，与 `pick(int)` 的 int 参数相等，故静默错选。C11 侧 `null` 字面量实参的类型推导差异属独立小问题，不在本条范围。
- **影响**：中——L2 对「函数指针参数含复合类型」会静默生成调用**错误函数**的代码，非仅报错；标量参数重载消歧（既有 `test_fp_overload_cast`）正常。
- **建议**：新开任务卡修 L2 参数 token 遍历（跳过类型构造器括号、复合类型 tag 取 TY_PTR），正例断言实际输出值（不能只断言编译通过），负例守参数个数不匹配；双前端固定点复验。
- **状态**：`Fixed`（TC-0113，`2026-12-21T21:37:00+08:00`）
- **修复**：L2 新增 `fn_type_param_last`（按配对括号/顶层逗号切分参数）与 `fn_type_param_tag`（`pointer(...)` → TY_PTR），`fn_type_argc` / `fn_type_arg_tag` / `fn_type_matches_func` 统一改用；正例 `test_fp_pointer_param`（输出 77）、负例 `err_fp_pointer_param_count` 入 functions 套件。L2 固定点 12 模块一致，verify 460/460。
- **关联**：TC-0112、TC-0113、ADR-0026、FR-13

### BUG-024 函数指针实参类型不匹配诊断因静态缓冲区复用显示重复类型名

- **发现时间**：`2026-12-21T21:36:00+08:00`
- **现象**：C11 前端用 `null` 字面量作函数指针实参时，报 `function pointer argument 1 type mismatch: expected 'pointer(u8)', got 'pointer(u8)'`——两个类型名相同，诊断不可读。
- **根因**：`src/ir/irgen.c:1644-1645` 在同一条 `snprintf` 中先后调用 `var_type_name(expected)` 与 `var_type_name(actual)`；`src/ast.c:226-280` 的 `var_type_name` 对指针类型复用静态缓冲区 `pointer_name`，第二次调用在格式化前覆盖了第一次的结果。实际类型是 `pointer(void)`（`src/ir/irgen.c:894`）与 `pointer(byte)`，严格不匹配属 ADR-0026 设计，不是误判。
- **判定**：代码缺陷（诊断显示），不影响编译正确性。
- **修复**：TC-0114 在诊断处先把两个类型名分别拷入独立缓冲区（`expected_name` / `actual_name`）再格式化；不改 `var_type_name` 签名。修复后诊断 `expected 'pointer(u8)', got 'pointer(void)'`；红阶段实测纠正了原先推断的 two-name 顺序——expected 是形参 `pointer(byte)`（显示 `u8`），actual 才是 `null` 的 `pointer(void)`。新增 `err_fp_arg_null_type.mtm` 断言具体文案。
- **状态**：`Fixed`（2026-12-21T21:44:41+08:00）
- **关联**：TC-0113、TC-0114、ADR-0026、NFR-05

---

### BUG-025 L2 前端对数组名做 `+` 指针算术不按元素大小缩放（与 C11 不一致）

- **发现时间**：`2026-12-21T22:50:28+08:00`
- **位置**：`compiler/src/codegen_x64.mtm` 的 `expr_ptr_depth`（约 1768–1810 行，`AST_BINARY` 指针算术缩放判定）与 `emit_expr` 的数组/全局数组取址路径
- **现象**：在 L2 自举编译器（`l2_stage1.exe` / `l2_stage2.exe`）下，局部数组 `a: i32[4]` 的 `dereference(a + i)` 按字节偏移而非 4 字节步长寻址：i=0..3 输出 `1 / 33554432 / 131072 / 512`；C11 `build/matumc.exe` 对同一程序输出 `1 / 2 / 3 / 4`。改用 `pointer(i32)` 变量或 `dereference(address(a[0]) + i)` 后两侧均输出 `1 2 3 4`。全局数组 `g: i32[4]` 同样不缩放（`g_gf_off + g_gf_count`、`g_ga_* + i` 等既有编译源码模式均命中）。
- **判定**：**代码缺陷**（L2 前端 `expr_ptr_depth` 对 `AST_IDENT` 只返回 `loc_ptr_depth`，未把局部/全局数组的 `loc_is_arr`/`glob_is_arr` 视为 decay 后 `ptr_depth + 1`，导致 `AST_BINARY` 的 `p_scale` 取 1）。C11 前端与语言契约按元素大小缩放。TC-0116 实现 L2 trait 时先在 `mono_expand` 的 `atoks + j` 处触发 `0xC0000005`（`l2_stage2.exe` 编译正例崩溃），改 `address(atoks[0]) + j` 后恢复；仅新增代码规避，未修根因。
- **影响**：**高**（L2 自举编译器对含数组下标算术的源码生成错误地址；自举固定点因 stage2/stage3 同样错误而掩盖；C11 前端不受影响）。当前 `tests/allocator` 新增代码已改用 `address(arr[0]) + idx` 或经 `pointer(i32)` 参数传递，不依赖该路径。
- **建议修法**：在 `expr_ptr_depth` 的 `AST_IDENT` 分支识别 `loc_is_arr`（`+1`）并为全局数组补充 `glob_ptr_depth`/`glob_is_arr` 信息（`glob_is_arr` 已存在、`expr_pointee_base_size` 已读 `glob_elem_sizes`）；同步 `count`/`AST_INDEX` 分支回归，补一个双前端 `run` 对拍用例（局部数组 + 全局数组 + `pointer(i32)` 三条路径），并复验 L2 固定点 12 模块。属 ADR-0035 之外的前端缺陷，另开任务卡。
- **状态**：`Fixed`（TC-0117，`2026-12-21T23:18:00+08:00`）
- **修复**：L2 `codegen_x64.mtm` 的 `CodegenCtx` 新增 `glob_ptr_depth`（分配/释放/全局注册写入 `cp.ptr_depth`）；`expr_ptr_depth` 的 `AST_IDENT` 对 `loc_is_arr`/`glob_is_arr` 做 decay（`ptr_depth + 1`），`AST_INDEX` 与取址分支补全局对称处理。新增 `tests/arrays/test_ptr_arith_arrays.mtm`（局部/全局 `i32` 数组 + 局部/全局 `pointer(i32)` + 指针差 + 全局 `i64` 数组）；红阶段 L2 arrays 5/6、输出 `1 33554432 131072 512 ...`，绿阶段 C11/L2 双端 6/6；`verify.ps1` 468/468；L2 固定点 12 模块一致；L2 全量 407/426（19 条既有失败，无新增）。
- **关联**：TC-0116（发现于 L2 trait 实现排障）、TC-0117（修复）、TC-0099（泛型单态化源码中大量数组指针算术）、FR-33

---

### BUG-026 L2 前端 `int + pointer/array` 操作数顺序仍按右侧指针缩放

- **发现时间**：`2026-12-21T23:14:00+08:00`
- **位置**：`compiler/src/codegen_x64.mtm` 的 `AST_BINARY` 指针算术发射（约 3675–3752 行：`p_scale` 取 `expr_pointee_size(np.a)`，随后无条件对右操作数 `np.b` 乘 `p_scale`）
- **现象**：`dereference(i + p)` 与 `dereference(i + a)`（`p: pointer(i32)`、`a: i32[4]`、`i=2`）在 C11 输出 `30`、`30`；L2 输出 `1310720`、`1310720`（右操作数是指针却被乘 4，等价于地址被放大：`a` 地址 `0x...` × 4）。`p + i` 与 `a + i` 本身正常（BUG-025 修复后数组名左操作数也正常）。
- **判定**：**代码缺陷**（既有通用指针算术缺陷，与 BUG-025 的数组 decay 无关：BUG-025 修复前 `p + i` 正常但 `i + p` 同样错误）。C11 将加法按可交换处理，只缩放整数侧；L2 未判断哪一侧是指针。
- **影响**：低～中。仅命中 `int + pointer` / `int + array` 写法；既有测试与编译源码多用 `ptr + int`，未暴露。修复需按操作数实际指针深度决定缩放左或右操作数，并同步 `p_scale` 的取地址来源。
- **建议修法**：发射 `AST_BINARY` 时记录哪侧为指针（`ptr_d > 0` 对应 `np.a`，否则 `np.b`），仅对整数侧乘 `p_scale`；指针差仍按左操作数取 `p_scale`。新开任务卡补双前端对拍用例（`i + p`、`i + a`、局部/全局）并复验 L2 固定点。
- **修法**：`AST_BINARY` 记录缩放侧（`scale_a`/`scale_b`）：左指针 `+`/`-` 缩放右整数、右指针 `+` 缩放左整数、指针差不缩放改为事后求商；`u32` 零扩展加 `ptr_db == 0`；`expr_pointee_base_size`/`expr_base_type_tag` 遇到 `AST_BINARY` 选择指针侧。
- **状态**：`Fixed`（TC-0118，`2026-12-21T23:27:12+08:00`）
- **修复**：`compiler/src/codegen_x64.mtm` 按上述修法落地；新增 `tests/arrays/test_ptr_arith_order.mtm`（局部/全局 `i32` 数组与 `pointer(i32)`、局部/全局 `i64` 数组与 `pointer(i64)`、`(i + q) - q`、`u32 + pointer`）。红阶段 L2 arrays 6/7、输出 `131072 131072 1310720 1310720 0 0 0 0 0 0 131072`；绿阶段 C11/L2 双端 7/7、输出 `3 3 30 30 9 9 2 300 300 2 3`；`verify.ps1` 469/469；L2 固定点 12 模块一致；L2 全量 408/427（19 条既有失败，无新增）。
- **遗留**：`int - pointer` C11 报 `unsupported pointer operation`，L2 仍不诊断（范围外未改）。
- **关联**：TC-0117（回归探针发现）、TC-0118（修复）、BUG-025、FR-33、FR-08

---

### BUG-027 L2 自举前端 `loc_fn_node`/`glob_fn_node` 按 `pointer(ast::AstNode)` 缩放但按 8 字节/项分配，746 个全局起堆越界

- **发现时间**：`2026-12-21T23:58:00+08:00`
- **位置**：`compiler/src/codegen_x64.mtm` `emit_unit_mod` 初始化 `cg.loc_fn_node`/`cg.glob_fn_node`（`malloc(8192 * 8)`）；写点 `dereference(cg.glob_fn_node + gi)`（注册）与 `dereference(cg.loc_fn_node + idx)`（局部）
- **现象**：L2 自举编译器编译 `tests/limits/test_many_symbols.mtm` 段错误（`exit 139` / Windows `0xC0000005`）。最小化 `let gN: i32;` 生成 0..N：N≤745 正常；N=746 起 `.data` 中部分全局标签变空或变成 `le`/`let`，引用解析也失效（`g2 = 5` 退化为无 `lea` 的悬空 `pop rcx`）；N 增大时坏项数线性增长（坏标签对数 = N-745，封顶 36 对，步长 22）。
- **判定**：**代码缺陷**（堆越界写）。`pointer(ast::AstNode)` 的 `+ idx` 按 `size_of(ast::AstNode)`（88 字节）缩放，`8192 * 8` 只容纳 744 个节点；第 746 个全局索引 745 越界写 24 字节，踩坏相邻 `glob_lens[2..3]`（L2 运行时 HeapAlloc 布局）。C11 构建的 `l2_stage1.exe` 编译同一输入正常，L2 构建的 `l2_stage2/3` 复现；临时插桩打印首次异常写落在 `gi=745` 的 `glob_fn_node` 写入处。
- **影响**：中。L2 前端编译任何 ≥746 个全局变量或同量级函数类型节点的源文件都会踩堆（符号表损坏/崩溃），`verify.ps1 -Bootstrap` 的 L2 复验因此永远失败一条；C11 前端不受影响。
- **修法**：两处分配改为 `malloc(cast(usize, 8192) * size_of(ast::AstNode))`（容量语义 8192 个节点不变）；仅改分配大小，不改字段类型与其它表。
- **状态**：`Fixed`（TC-0120，`2026-12-22T00:12:36+08:00`）
- **修复**：`compiler/src/codegen_x64.mtm` 两行分配按 `size_of(ast::AstNode)` 缩放并加 BUG-027 注释。红阶段：L2 `limits` 4/5（`test_many_symbols` 段错误 `exit 139`），`g746` 输出空标签；绿阶段：`limits` 5/5，`test_many_symbols` 输出 `7 4999 4999 4999`，`g746`/`g750`/`g1000` 异常标签 0；L2 自举固定点 12 模块 SHA256 一致；`verify.ps1` `VERIFY OK` 469/469（三项文档门禁 0 error）；L2 全量 **409/427**（较修复前 408/427 增 1 条通过，剩 18 条既有差异：`ir_ssa` 14、`functions` 3、`basics/scope_token_lex` 1，无新增失败）。
- **关联**：TC-0120（修复）、TC-0119（`verify.ps1 -Bootstrap` 暴露入口）、FR-27、FR-33、T-08、BUG-011（Windows 大帧相关背景）

---

### BUG-028 L2 前端函数指针诊断文案与 C11 不一致（重载取址无匹配 / 间接调用实参类型）

- **发现时间**：`2026-12-22T00:23:25+08:00`
- **位置**：`compiler/src/codegen_x64.mtm` `emit_fn_addr_typed`（`ftp != null && hits > 1 && match < 0` 路径原报 `no overload matches function pointer type`）；`emit_expr` `AST_CALL` 间接调用实参类型检查（原报 `function pointer call argument type mismatch`）
- **现象**：L2 全量 `functions` 套件 3 条 compile_error 失败：
  - `err_fp_overload_pointer_return`、`err_fp_pointer_param_count`：期望 `cannot take address of overloaded function 'pick': cast to a specific function type first`，L2 输出 `no overload matches function pointer type`；
  - `err_fp_arg_null_type`：期望 `function pointer argument 1 type mismatch: expected 'pointer(u8)', got 'pointer(void)'`，L2 输出 `function pointer call argument type mismatch`。
- **判定**：**L2 诊断文案与类型展示缺失**（非语义差异，3 条用例的错误判定本身正确）。C11 在重载取址无匹配与未指定签名两种路径复用同一句 `cannot take address of overloaded function '<name>': cast to a specific function type first`；间接调用实参错误带参数序号与 expected/actual 类型名（`null` 为 `pointer(void)`，`byte` 在类型系统中归一化为 `u8`）。
- **影响**：低～中。仅影响 compile_error 文案比对（NFR-05 / `05-high-level-design.md` §3 诊断格式双前端对齐）；不影响代码生成，但使 `verify.ps1 -Bootstrap` 的 L2 全量复验失败 3 条。
- **修法**：L2 新增函数类型参数起始定位与类型 token 展示名（`pointer`/`ref`/`mut ref`/`const` 构造器、`int→i32`/`byte→u8` 归一化）、表达式实际类型展示名（`null→pointer(void)`、cast 节点）及重载取址统一诊断辅助；两处改用 C11 同款文案。
- **状态**：`Fixed`（TC-0121，`2026-12-22T00:49:30+08:00`）
- **修复**：`compiler/src/codegen_x64.mtm` 新增 `fn_type_param_start`/`type_tokens_name`/`ty_tag_name`/`expr_type_name`/`diag_overloaded_fn_addr` 并替换两处诊断；红阶段 L2 `functions` 18/21，绿阶段 L2 `functions` 21/21，3 条输出与 C11 逐字一致；L2 固定点 12 模块一致；`verify.ps1 -Bootstrap` VERIFY OK。
- **关联**：TC-0121、TC-0112/TC-0113/TC-0114（同批用例来源）、ADR-0026、FR-13、NFR-05

---

### BUG-029 L2 自举前端 CLI 不识别 `--ssa`，四合一组合转储整条失败（`basics/scope_token_lex`）

- **发现时间**：`2026-12-22T00:23:25+08:00`
- **位置**：`compiler/src/main.mtm` 命令行选项解析（`--ir` 已静默忽略，`--ssa` 落到 `unknown option`）
- **现象**：`tests/scripts/test_runner.ps1` `Get-CompilerDumpText` 以 `--tokens --ast --ir --ssa -S -c <tmp.asm>` 一次调用采集四份快照；L2 因 `unknown option: --ssa` 立即退出（`rc=1`）且 stdout 为空。`basics/test.ps1` 的 `scope_token_lex` 断言 Tokens 中的 `SCOPE '::'`（`test_scope_token.mtm` 在第 5/6 行），得到 `SCOPE=0`，`basics` 10/11。单独调用 `--tokens` 时 L2 输出格式与计数本身正确。
- **判定**：**L2 CLI 兼容性缺口**（双前端差异：L2 无独立 `--ir` 阶段且不实现 `--ssa` 转储，见 `05-high-level-design.md` §3；`--ir` 早已按兼容忽略处理，`--ssa` 漏掉）。非词法/转储内容错误。
- **影响**：低。所有走 `Get-CompilerDumpText` 的 L2 复验用例快照都会为空，唯一断言 Tokens 的 `scope_token_lex` 因此失败；`verify.ps1 -Bootstrap` L2 全量复验失败 1 条。
- **修法**：`compiler/src/main.mtm` 选项解析中接受 `--ssa` 并静默忽略（与 `--ir` 同语义，注释说明仅兼容组合转储、不输出 SSA）。
- **状态**：`Fixed`（TC-0121，`2026-12-22T00:49:30+08:00`）
- **修复**：`compiler/src/main.mtm` 在 `--ir` 分支后新增 `--ssa` 兼容忽略；红阶段 L2 `basics` 10/11（`scope_token_lex` `SCOPE=0`），绿阶段组合参数下 `test_scope_token.mtm` 输出 `SCOPE '::'` ×2、line 4 `: ':'`、line 6 `SCOPE '::'` 均命中，L2 `basics` 11/11。
- **关联**：TC-0121、`tests/scripts/test_runner.ps1` `Get-CompilerDumpText`、FR-22、ADR-0024、NFR-05

---

### BUG-030 `ir_ssa` 套件未按双前端能力差异跳过 L2 自举前端

- **发现时间**：`2026-12-22T00:23:25+08:00`
- **位置**：`tests/ir_ssa/test.ps1`（14 条 `ssa_expect` 用例全部断言 C11 `--ssa` 转储）
- **现象**：`test.ps1 -Compiler bootstrap\l2_stage3.exe` 下 `ir_ssa` 0/14 全 FAIL。L2 自举前端按设计「AST 直接降级（尚无独立 `--ir` 阶段）」（`05-high-level-design.md` §3），不实现 `--ssa` 输出；`Get-CompilerDumpText`/套件调用 `--ssa` 得到空输出。
- **判定**：**测试套件未适配双前端能力差异**（非编译器缺陷；与 `tests/os_primitives/test.py` 已有 `IS_L2` 跳过 C11 专属 `--ir` 转储用例同类）。
- **影响**：中。`verify.ps1 -Bootstrap` 的 L2 全量复验永远多出 14 条失败，掩盖真正的 L2 回归；C11 全量套件 14/14 通过不受影响。
- **修法**：`tests/ir_ssa/test.ps1` 开头按规范化绝对路径识别编译器是否为 `bootstrap/l2_stage3.exe`；是则打印 `[skip]` 说明并返回 `Passed=0/Failed=0/Total=0` 的空结果；不改 C11 测试内容与断言。
- **状态**：`Fixed`（TC-0121，`2026-12-22T00:49:30+08:00`）
- **修复**：`tests/ir_ssa/test.ps1` 新增 L2 检测与跳过分支；验证：`test.ps1 -Category ir_ssa -NoReport -Compiler bootstrap\l2_stage3.exe` 输出 `[skip]`、exit=0；C11 `ir_ssa` 14/14；`verify.ps1 -Bootstrap` VERIFY OK。
- **关联**：TC-0121、`verify.ps1 -Bootstrap`、`tests/os_primitives/test.py`（先例）、FR-22、FR-23、I-05

---

### BUG-031 C11 跨模块 trait 实现匹配失败（模块重命名未覆盖 trait 声明与实现函数名）

- **发现时间**：2026-12-22T01:07:03+08:00
- **位置**：`src/module.c` `rename_top_level_declarations`（无 `AST_TRAIT_DECL` 分支）；`src/ir/irgen.c` `trait_impl_has_method`
- **现象**：`module demo.alloc;` 中定义 `trait Allocator { ... }`、`export struct Arena` 并导出 `alloc_raw(a: Arena, ...)`，调用方模块 `import "alloclib"` 后报：
  `probe_use_mod.mtm:14: error: type 'demo_alloc__Arena' does not implement trait 'Allocator': missing 'alloc_raw' with matching signature`
- **判定**：**代码缺陷**（跨模块 trait 实现缺口）。模块重命名把顶层实现函数 `alloc_raw` 改写为 `demo_alloc__alloc_raw`，而 `trait_impl_has_method` 仍按未改写的 trait 方法名比对；`rename_top_level_declarations` 也未处理 `AST_TRAIT_DECL`（trait 方法签名中的模块内类型/别名引用未重写、trait 名未按模块符号规范化）。
- **影响**：中。`Allocator`/`Arena` 无法落入 `alloc` 层标准库模块供其它模块消费；单文件内 trait 契约不受影响（`tests/allocator/` 12/12 双前端通过）。
- **修法**：模块重命名与符号收集覆盖 `AST_TRAIT_DECL`（trait 名/方法签名类型引用），并让 `trait_impl_has_method` 在规范化后的符号表内匹配实现函数名；另开任务卡处理。
- **状态**：`Fixed`（`2026-12-22T08:49:25+08:00`）
- **修复**：`src/module.c` `module_collect_symbols` 与 `rename_top_level_declarations` 新增 `AST_TRAIT_DECL` 分支：trait 名登记为类型符号并按模块符号表规范化，trait 方法名随同模块内实现函数名改写为规范名（`trait_impl_has_method` 按名比对自然命中），方法签名参数/返回类型复用 `rewrite_type_slot` 重写，`func_type_bounds` 约束名同步规范化。`.tmp_test` 跨模块用例绿阶段输出 `42/16/1/24`（与单文件参考一致）；`tests/allocator` 12/12、`tests/modules` 21/21、`tests/generics` 9/9 通过。
- **关联**：TC-0122（发现于第二刀调研）、FR-33、ADR-0035

---

### BUG-032 L2 跨模块导出泛型未实例化 / 结构体按值返回缺 sret 约定

- **发现时间**：2026-12-22T01:07:03+08:00
- **位置**：`compiler/src/main.mtm`（分单元编译，`.mtmi` 只写不读）、`compiler/src/codegen_x64.mtm`（跨单元调用点无被调函数签名）
- **现象**：
  1. 导出泛型函数跨模块调用：`probe_use_mod.mtm` 用 L2 编译报 `tatum-link: error[LK005]: undefined symbol 'arena_alloc'`（模板仅在本单元登记，调用方单元未实例化/发射实例）。
  2. 跨模块结构体按值返回：`module demo.lib3; export struct Box ...; export function make(v: i32): Box`，调用方 `let b: Box = make(7);` 编译链接成功但运行段错误（生成汇编显示调用方按普通单参约定 `mov rcx, 7` 调用，被调方 `make` 把 `rcx` 当隐藏 sret 指针、`rdx` 当 `v`，返回写向非法地址）。同型结构体按值**传参**与标量返回正常。**（第二例已修复：TC-0123）**
- **判定**：**代码缺陷**（L2 多模块编译契约缺口）。分单元编译但无被调方签名元数据交换（`.mtmi` 仅写出未读取），调用方按未知外部函数约定降级。
- **影响**：中。阻塞 `alloc` 层模块化参考实现（跨模块 trait + `Result` 结构体返回）在 L2 的等价验收（I-05）；simple 跨模块标量/结构体传参正常。
- **修法**：第二例已在 TC-0123 修复——L2 在 `StructReg` 派生的外部函数表内按名解析唯一命中项（`resolve_extern_sr_func`），复用本地函数的 sret 返回契约路径（`has_sret`/sret 槽位尺寸/返回结构体索引/返回类型标签/`ab_fn_sym` 符号发射），无需读 `.mtmi`。第一例由 TC-0124 修复：主驱动收集阶段登记各输入单元设备（`codegen_x64::mono_imp_add`，仅含泛型节点者登记并深拷贝 src/token/AST），编译某单元时把它直接导入且含泛型的依赖单元 AST 合并进当前 pool（`mono_imp_merge_deps`；按字段语义重定位 token/节点/`gen_*` 索引），沿用 `mono_expand` 在调用点实例化并发射实例；合并后由 `mono_refresh_dep_sigs` 用池中 `FUNC_DEF` 刷新外部函数表返回签名（返回参数化类型的跨单元调用恢复 sret 契约）。
- **状态**：`Fixed`（第二例 TC-0123；第一例 TC-0124，`tests/modules/test_generic_cross_module` 输出 42/16/1/24/42，双前端 modules 22/22）
- **关联**：TC-0122（发现于第二刀调研）、TC-0123（第二例修复）、TC-0124（第一例修复）、FR-33、FR-29、I-05

---

### BUG-033 L2 泛型函数返回参数化类型（`Result(T,E)` 等）时模板标记被类型使用点覆盖

- **发现时间**：2026-12-22T01:07:03+08:00
- **位置**：`compiler/src/parser.mtm` `parse_type_into`（解析 `Name(...)` 类型实参时无条件写 `np.gen_role = 2`，覆盖 `FUNC_DEF` 的模板标记 `gen_role = 3`）
- **现象**：`function alloc(A: Allocator)(a: A, n: usize): Result(pointer(byte), i32) { return alloc_raw(a, n, 8); }` 在 L2 编译报 `struct type mismatch in argument 1: expected 'Arena', got 'non-struct'`；C11 同源正常。泛型函数返回普通 `struct` 或返回 `i32` 时正常，仅当返回类型为参数化类型使用点（`Result(...)`）触发。
- **判定**：**代码缺陷**。`AST_FUNC_DEF` 的 `gen_role=3` 被返回类型使用点的 `gen_role=2` 覆盖，模板随后被单态化 pass 当作普通使用点清成 `gen_role=0` 并直接发射（参数 `A` 解不出结构体，trait 调用实参变 `non-struct`）；同时模板单态化失效。
- **影响**：中。trait 方法按契约返回 `Result(T,E)`，任何返回 `Result` 的约束泛型包装函数在 L2 都无法编译；直接调用 `Result`-返回的泛型函数在未使用受约束参数时还会静默按普通函数发射（潜在误编译）。
- **修法**：`AstNode` 增加 `ret_use_lb`/`ret_use_rb` 字段记录模板返回类型的参数化使用点，`parse_type_into` 在 `gen_role==3` 时不覆盖模板标记；`mono_expand` 递归展开 `ret_use_*` 使用点（提取 `mono_expand_type_use` 与 `mono_collect_type_args_at`，保留模板 `gen_role=3`）。
- **状态**：`Fixed`（TC-0122，`2026-12-22T01:07:03+08:00`）
- **修复**：`compiler/src/ast.mtm`/`parser.mtm`/`codegen_x64.mtm` 按上述修法落地；红阶段 `.tmp_test/g6.mtm` L2 报 `struct type mismatch in argument 1: expected 'Arena', got 'non-struct'`，绿阶段输出 `6`（C11 同为 `6`）；`tests/allocator/test_trait_full_allocator_arena` L2 12/12 套件通过；L2 自举固定点 12 模块 SHA256 一致。
- **关联**：TC-0122、FR-33、FR-31、ADR-0028、ADR-0035

---

### BUG-034 L2 全局「指针元素数组」元素尺寸与写入宽度生成错误

- **发现时间**：2026-12-22T11:40:00+08:00
- **位置**：`compiler/src/codegen_x64.mtm` 全局数据发射 + 数组下标寻址（`pointer(T)[N]` 元素尺寸按 `size_of(T)` 计算）
- **现象**：TC-0124 首次实现用全局指针数组做模板登记表时，运行期退出码 `0xC0000005`，`mono_imp_add` 写入后读回指针为 `192`。检查 `bootstrap*/codegen_x64.asm` 数据段：
  - `g_imp_src: pointer(byte)[64]` 只发 `DB 64 DUP(0)`（应为 512 字节），`g_imp_src[g_imp_count] = p` 发成 `mov byte ptr [g_imp_src + count], al`（无 ×8 缩放、只写 1 字节）；
  - `g_imp_tl: pointer(TokenList)[64]` 按 `imul rax, 48`（`sizeof(TokenList)`）定位元素，应为 ×8；
  - 对照：`i32[64]` 同类下标生成正确（`imul 4` + `mov dword ptr`）。
- **判定**：**代码缺陷**（L2 代码生成）。全局数组的元素尺寸被错误地取成被指对象大小而不是指针宽度，`pointer(byte)` 数组的写入退化为单字节。
- **影响**：中。任何在全局位置使用指针元素数组的 L2 代码都会静默破坏相邻数据；局部指针数组（`larr[i]`）正常。
- **修法**：`emit_lvalue_addr` 的 AST_INDEX 全局分支在 `glob_is_arr != 0 && glob_ptr_depth > 0` 时强制 `elem_sz = 8`（下标缩放）；`emit_data_section` 全局数组发射分支在 `glob_ptr_depth > 0` 时强制 `total_b = 8 * arr_len`（数据段尺寸）。
- **复现**：`.tmp_test/ptrarr.mtm`（L2 输出 `7` 后崩溃）。纯指针数组下标 `g_parr[i]` 部分 C11 正常；但该夹具还含结构体数组字段存取 `g_rec[i].p`，C11 stage0 前端无法解析该语法（见 BUG-036），故「C11 正常」仅指纯指针数组下标部分。
- **状态**：`Fixed`（TC-0124，`2026-12-22T11:48:43+08:00`）
- **修复**：`compiler/src/codegen_x64.mtm` 按上述修法落地；`.tmp_test/ptrarr.mtm` L2 输出 `7 9 11 13`；新增回归用例 `tests/arrays/test_global_ptr_array.mtm`（C11/L2 双前端通过，输出 `9`）；L2 自举固定点 12 模块 SHA256 一致；`tests/modules` 22/22、`tests/arrays` L2 9/9、C11 8/8（1 例 skip）。
- **关联**：TC-0124、FR-31、I-01、I-06

---

### BUG-035 L2 全局结构体数组元素的字段偏移被忽略

- **发现时间**：2026-12-22T11:40:00+08:00
- **位置**：`compiler/src/codegen_x64.mtm` 全局结构体数组元素的字段存取
- **现象**：`.tmp_test/recarr.mtm`：`struct Rec { p: pointer(byte); n: i32; }`、`let g_rec: Rec[4];`，循环内 `g_rec[i].p = ...; g_rec[i].n = i + 10;`。生成汇编中 `.n` 的写入落在元素基址（`+0`，即 `.p` 的位置），读取同样忽略 `+8` 字段偏移；随后通过被覆盖的 `g_rec[3].p` 解引用导致 `0xC0000005`。数据段尺寸 `DB 64 DUP(0)`（4×16）正确，元素跨度 `imul 16` 正确。
- **判定**：**代码缺陷**（L2 代码生成）。数组元素字段偏移未参与地址计算。
- **影响**：中。全局结构体数组（含登记表式布局）不可靠；局部结构体数组与全局标量数组未发现同型问题。
- **修法**：`expr_struct_idx` 新增 AST_INDEX 分支，递归取基节点的结构体索引，使全局结构体数组元素的字段偏移能被正确识别并在地址计算中叠加。
- **状态**：`Fixed`（TC-0124，`2026-12-22T11:48:43+08:00`）
- **修复**：`compiler/src/codegen_x64.mtm` 按上述修法落地；`.tmp_test/recarr.mtm` L2 输出 `11 13`；新增回归用例 `tests/arrays/test_global_struct_array.mtm`（因 C11 stage0 无法解析 `arr[i].field`，见 BUG-036，仅 L2 前端运行，输出 `11 13`）；L2 自举固定点 12 模块 SHA256 一致；`tests/modules` 22/22、`tests/arrays` L2 9/9、C11 8/8（1 例 skip）。
- **关联**：TC-0124、FR-31、I-01、I-06

---

### BUG-036 C11 stage0 前端无法解析数组元素字段存取 `arr[i].field`

- **发现时间**：2026-12-22T11:58:14+08:00
- **位置**：C11 stage0 前端 `build\matumc.exe` 解析器
- **现象**：`g_rec[i].p = ...`、`g_rec[0].n = ...`、`print(g_rec[3].n)` 等结构体数组元素字段存取在 C11 前端报 `expected =, got '.'` 解析错误（字面量下标与变量下标均失败）；L2 前端（`bootstrap\l2_stage3.exe`）可正常解析并生成正确代码。
- **判定**：**C11 前端能力缺口**（解析器缺陷，非 L2 代码生成）。C11 解析器不支持「数组下标后接成员访问」`arr[idx].field`；L2 与语言契约支持该语法。
- **影响**：低。当前无既有测试用例依赖 `arr[i].field`；仅 BUG-035 新增回归用例 `tests/arrays/test_global_struct_array.mtm` 需要该语法，已通过测试套件 `SkipCompiler = "matumc"` 机制在 C11 下跳过。修复前 C11 前端对结构体数组字段存取的源码均无法编译。
- **修法**：C11 前端 `src/parser.c` 在 `parse_primary` 数组下标后缀后补上 `.field` 成员访问链，并在 `parse_assign_or_call` 数组元素赋值处补上 `.field` 字段赋值链；同时补全后端类型推导链 `src/ir/irgen.c`：全局/局部数组登记表新增结构体元素名存储、`expr_struct_name_cx` 与 `lower_struct_base` 新增 `AST_ARRAY_ACCESS` 分支、`lower_global_array`/`lower_array_decl` 记录 `var_struct_name`、`ast.c` 克隆 `AST_ARRAY_DECL` 的 `var_struct_name`。
- **复现**：`struct Rec { p: pointer(byte); n: int; }`、`let g_rec: Rec[4];`、`g_rec[i].p = ...;` 用 `build\matumc.exe` 编译报 `expected =, got '.'`。
- **状态**：`Fixed`（`2026-12-22T12:00:00+08:00`）
- **修复**：按上述修法落地后，`build\matumc.exe` 可解析并正确生成 `arr[i].field` 存取代码；移除 `tests/arrays/test_global_struct_array.mtm` 的 `SkipCompiler = "matumc"` 标记，C11/L2 双前端均通过（输出 `11 13`）；新增 `tests/arrays/test_local_struct_array.mtm` 覆盖局部结构体数组字段存取（C11/L2 双前端均通过，输出 `7 103`）；`tests/arrays` 10/10。
- **关联**：BUG-034、BUG-035、TC-0124

---

### BUG-037 L2 裸库名导入（`import "lib"`）下结构体注册表模块归属标记未写入导致字段偏移错误

- **发现时间**：2026-12-22T22:00:00+08:00
- **位置**：`compiler/src/codegen_x64.mtm` 的 `struct_reg_collect_mod`
- **现象**：L2 编译 `tests/allocator/test_alloc_layer_vec.mtm`（`import "alloc"` 裸库名导入，模块下标 `mod_idx=-1`）触发访问违规崩溃；`vec_push__Tb2f0ee32` 函数栈帧从正确的 176 字节错误变为 160 字节，`Arena` 结构体参数的字段访问偏移整体上移 8 字节，触发栈越界写入。C11 前端编译同一输入正常。
- **判定**：**代码缺陷**（L2 代码生成）。`struct_reg_collect_mod` 原逻辑 `if (mod_idx >= 0 && sr.m_count < 512)` 在 `mod_idx < 0`（裸库名导入）时跳过整条记录的模块归属标记 `m_sidx` 写入，`sr.m_sidx + mi` 保留未初始化值，结构体字段偏移查表错位。
- **影响**：中。凡「裸库名导入（`import "lib"`，非相对/绝对路径）+ 该库定义结构体/类」的 L2 编译都会产生错误的字段偏移，静默破坏或崩溃。
- **修法**：`struct_reg_collect_mod` 将条件改为 `if (sr.m_count < 512)`，`mod_idx >= 0` 时赋 `-1 - mod_idx`、否则赋 `-1`（保留记录但标记无模块归属），`m_offs`/`m_lens`/`m_must_use` 照常写入。
- **复现**：`import "alloc"` 后用 `VecCore`/`Arena` 编译到 L2，访问 `vec_push` 内 `Arena` 字段即崩溃。
- **状态**：`Fixed`（`2026-12-22T22:49:21+08:00`，TC-0125）
- **修复**：`compiler/src/codegen_x64.mtm` 按上述修法落地；L2 编译并运行 `test_alloc_layer_vec.mtm` 输出 `7 9 16 12 16 1 20`；`tests/allocator/` 14/14（C11 与 L2）；L2 自举固定点 12 模块 SHA256 一致。
- **关联**：TC-0125、FR-33、ADR-0030、ADR-0035、I-01、I-06

---

### BUG-038 L2 跨模块调用对 MASM 关键字函数（如 `label`）引用端缺少 `mtm_fn_` 前缀导致运行时访问违规

- **发现时间**：2026-12-22T22:50:00+08:00
- **位置**：`compiler/src/codegen_x64.mtm` 的 `ab_fn_sym` 跨模块引用分支（`fo < 0` 导入函数）
- **现象**：`verify.ps1 -Bootstrap` 运行时 4 条 `tests/libpath/` 用例崩溃（exit=-1073741819 / 0xc0000005）。`tests/libpath/test_import_by_name.mtm`（`import "mathx"`）调用库中 `label()` 函数（`label` 为 MASM 保留字）即崩溃；`tests/libpath/lib/mathx.mtm` 定义端自动生成 `mtm_fn_label` 符号，EXTERN 声明循环也生成 `mtm_fn_label`，但引用端 `ab_fn_sym` 跨模块分支生成裸名 `label`，call 指令跳转目标非法，运行时访问违规。
- **判定**：**代码缺陷**（L2 代码生成）。`ab_fn_sym` 的 `fo < 0`（导入函数）分支生成跨模块调用引用符号时未做 `is_masm_kw_sym` 判断，而本地函数定义分支与 EXTERN 声明循环都一致地给 MASM 保留字追加 `mtm_fn_` 前缀；引用端与定义端/EXTERN 端前缀不一致。该缺陷在 BUG-037 修复前被掩盖（裸库名导入的函数未写入 `sr.m_*` 表，不经过该分支），BUG-037 修复后暴露。
- **影响**：高。凡「跨模块调用以 MASM 保留字命名的函数」（如 `label`/`ptr`/`proc`/`size`/`length` 等 20 个关键字）均运行时崩溃或跳转错乱。
- **修法**：`ab_fn_sym` 跨模块引用分支在生成模块前缀之后、写函数名 span 之前，新增 `is_masm_kw_sym(cg.sr.names, m_offs, m_lens)` 判断，命中则追加 `mtm_fn_`，与定义端/EXTERN 端保持一致。
- **复现**：`import "mathx"` 后调用 `label()`，L2 编译运行即崩溃。
- **状态**：`Fixed`（`2026-12-22T23:29:26+08:00`，TC-0125）
- **修复**：`compiler/src/codegen_x64.mtm` 按上述修法落地；`tests/libpath/` 5/5（含 4 条运行用例）通过，无崩溃；`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 12 模块固定点 SHA256 一致；全量 `test.ps1 -Compiler bootstrap\l2_stage3.exe -SkipRom8086 -NoReport` 411/411（Failed 0）。
- **关联**：BUG-037、TC-0125

---

### BUG-039 跨模块泛型 `enum` 类型实例无法在 C11 根文件解析阶段完成实例化

- **发现时间**：2026-12-23
- **位置**：`src/parser.c` 类型解析、跨模块枚举符号重写与泛型实例化
- **现象**：`import "core"` 后使用 `Result(i32, i32)`、`Result::Ok`/`Result::Err` 时，根文件解析可能把实例名作为普通类型或把变体静态访问降级为 turbofish/field access；使用泛型实例作为 trait 返回类型时也无法稳定解析。
- **判定**：**代码缺陷**（跨模块泛型 enum 实例化缺口）。当前泛型 enum 实例化依赖定义已进入 `enum_registry`；跨模块定义在根文件解析前尚未注册，类型与变体推断无法一次完成。
- **影响**：中。直接阻塞 TC-0131 的 `Result(T,E)` 从 `alloc` alias 迁入 `core` 及跨模块 `Result` trait 签名；也影响其他跨模块泛型 enum 的公开接口。
- **修法**：调整模块加载顺序，使导入模块的枚举模板先于根文件解析注册；或实现模块解析后的泛型实例 AST 二阶段实例化，并确保实例符号、变体名、sret 与双前端一致。不得只在 C11 侧绕过。
- **复现**：`build/matumc tests/allocator/test_alloc_layer_vec.mtm`（迁移试验版）报泛型 Result 实例推断或返回类型错误；恢复 `alloc.mtm` 原结构体 alias 后现有用例回绿。
- **状态**：`Fixed`（TC-0131，2026-12-24）
- **修复**：枚举注册表为泛型模板持有独立 AST 克隆（identity substitution）；跨模块入口预注册导入枚举；模块实例规范名重写复用已有实例；泛型实例克隆按具体实参替换 payload；`AST_NULL` 不参与泛型推断，pointer payload 接受 `null`。
- **验证**：定向用例覆盖 `Result(i32,i32)`、`Result(pointer(i32),i32)`（typed null 与 pointer value），三例均编译运行并输出预期 `41`；现有 `test_alloc_layer_vec` 回归输出 `7/9/16/12/16/1/20`。
- **关联**：TC-0131、FR-34、ADR-0036、ADR-0037

---

### BUG-040 跨模块枚举限定名 `core::Name` 在类型位置无法解析

- **发现时间**：2026-12-24
- **位置**：`src/parser.c` 类型解析、`src/module.c` 模块类型重写
- **现象**：`import "core"` 后使用 `core::AllocError` 或裸 `AllocError` 时，泛型类型参数位置报 `unknown type 'core.AllocError'` / `unknown type 'AllocError'`。
- **判定**：**代码缺陷**（跨模块枚举符号解析缺口）。裸名和限定名枚举类型尚未在 parser/module 两阶段稳定解析。
- **影响**：中。阻塞 TC-0131 将 `AllocError` 枚举替代 i32 错误码占位。
- **修法**：在模块符号解析完成后统一重写 enum 类型槽，并让类型解析不依赖 parser 阶段的全局 enum registry；补裸名/限定名正例与负例。
- **状态**：`Fixed`（TC-0131，2026-12-24）
- **修复**：泛型类型实参解析识别枚举裸名/`core::Name` 限定名；核心 `AllocError` 通过裸名与限定名两种形式定向绿。
- **关联**：TC-0131、FR-34、BUG-039

---

### BUG-041 L2 自举前端跨模块泛型 `enum` 实例化缺口（`core::Result` 无法在 L2 单文件正例中构造/match）

- **发现时间**：2026-12-24
- **位置**：`compiler/src/codegen_x64.mtm`（`emit_match`/`expr_enum_idx`/`mono_known_type`）
- **现象**：L2 自举前端（`bootstrap/l2_s3/l2_stage3`）编译 `tests/allocator/test_core_result.mtm`（`import "core"` 后 `Result(i32, AllocError)` + `Result::Ok(41)` + `match`）时报 `error: match requires an enum variable`。同一文件内本文件定义的泛型 `enum MyRes(T,E)` 可正常构造与 match，但跨模块导入的 `core::Result` 无法解析为枚举类型。
- **判定**：**代码缺陷**（L2 自举前端跨模块泛型 enum 实例化缺口，为 C11 侧 BUG-039/BUG-040 的 L2 对应缺口）。本轮 TC-0131 仅给 `mono_known_type` 追加 `ge_find`/`AllocError`/`StringError` 三行以保 L2 自举固定点通过，但未落地跨模块泛型 enum 的实例化与变体解析。
- **影响**：中。阻塞 TC-0131 验收项「C11 与 L2 对同一 `Result` 正例行为一致」；不影响 L2 自举固定点（编译器自身源码未使用 `core::Result`）。
- **修法**：在 L2 前端落地与 BUG-039/BUG-040 对等的跨模块泛型 enum 模板预注册 + 实例符号/变体名解析，并补 L2 定向正例与固定点复验。建议单独立卡（TC-0132）。
- **复现**：`./bootstrap/l2_s3/l2_stage3 --target=linux-x64 --asm-dialect=tatum -L src/lib -S /tmp/o.s tests/allocator/test_core_result.mtm` → `error: match requires an enum variable`。
- **状态**：`Fixed`（2026-12-24）：
  - `enum_payload_arg_ok` 放行 `null` 字面量给 `TY_PTR()` 枚举负载；
  - `resolve_all_imports` 将 `maybe_add_prelude("memory"/"buffer")` 前移至 import 扫描循环前，使 `buffer.mtm` 的 `import "core"` 边进入 `mono_expand`（消除 `LK005: undefined symbol 'Ok'`）；
  - `emit_unit_mod` 在 `g_imp_merged != 0` 时预注册合并依赖的非泛型 enum（修复 `StringError::INVALID_UTF8` 错误加载）；
  - `mono_refresh_dep_sigs` 补齐跨单元 payload enum 返回函数的 `fn_nodes` 刷新（去掉提前 `break`）；
  - `resolve_extern_sr_func` 去掉多余的 `fn_nodes < 0` 过滤（循环已从 `cg.fn_local_count` 起，防止刷新后的外部函数被自身过滤）。
  - 验证：L2 固定点一致（SHA256 `39602da00f4ed4eed2cc05a026fa2fc292584a4838f1c0c3622bc793c8a2a780`）；L2 `-o` 多单元实测 `test_core_result.mtm`（`41`）、`test_core_result_pointer.mtm`（`41`）、`test_core_result_pointer_value.mtm`（`41`）、`test_utf8_result.mtm`（`3`）、`test_qmark_basic.mtm`（`42/-7/20/-5`）全部退出码 0。
- **关联**：TC-0131、FR-34、ADR-0036、BUG-039、BUG-040

---

### BUG-042 `new`/`delete` 内联分配器调用在 Linux 上用了错误 ABI 寄存器（`clone()` 路径 SIGSEGV）

- **发现时间**：2026-12-24
- **位置**：`src/backend/x64_ir.c` `emit_new()` 与 `IR_DELETE` 分支（内联 `call malloc`/`call free` 的实参寄存器选择）
- **现象**：`tests/memory/test_strbuf.mtm` 与 `tests/memory/test_bytebuffer.mtm` 运行时段错误（SIGSEGV，exit 139），崩溃点在 `clone()` 路径。经 HEAD 基线（`c31747b`）验证为上游既有缺陷，非 TC-0131 引入。
- **判定**：**代码缺陷**。`emit_new()` 把 `malloc` 的尺寸写进 `rcx`、`IR_DELETE` 把 `free` 的指针写进 `rcx`，这是 Windows x64（MASM）调用约定；Linux 采用 System V AMD64 约定，首参必须放 `rdi`。于是 Linux 上 `malloc` 拿到的是 `rdi` 里的陈旧值（表现为返回 null 或错误指针），随后 `new` 无条件对返回值做零初始化循环，写 null 指针触发 SIGSEGV；`delete` 同理 `free` 到错误指针。GDB 反汇编定位为 `mov rcx, 24; call malloc` 后直接进入零初始化循环，排除了 `buffer.mtm` 中 `clone()` 业务逻辑错误的可能。
- **影响**：低-中。Linux 目标上任何 `new ClassName` / `delete` 都错误，`clone()` 只是最先触发崩溃的路径；不影响 Windows（MASM）路径与 TC-0131 收口。
- **修法**：`emit_new()` 与 `IR_DELETE` 分支改用 `sysv_enabled()` 选择实参寄存器——Linux 用 `rdi`、Windows 保持 `rcx`。
- **状态**：`Fixed`（2026-12-24）
  - `emit_new()`：`sysv_enabled()` 时 `mov rdi, <size>`，否则保持 `mov rcx, <size>`；
  - `IR_DELETE`：`sysv_enabled()` 时 `mov rdi, rax`，否则保持 `mov rcx, rax`；
  - 验证：`test_strbuf`/`test_bytebuffer` 输出与期望逐行一致、退出码 0；memory 套件 6/6 全通过；`tests/class` 11 条 `run` 用例（覆盖 `new`/`delete`）全部通过且输出与期望一致。
- **关联**：TC-0131、FR-33

---

### BUG-043 L2 自举前端全量套件 6 条既有漂移（T-16 ⑤ 复验登记）

- **发现时间**：2026-12-24T14:54:47+08:00
- **位置**：`compiler/src/codegen_x64.mtm`（跨模块泛型 enum 实例化与 `1::2` 四种参数转储）、`compiler/src/main.mtm`（freestanding 单单元导入合并）
- **现象**：`.\test.ps1 -Compiler bootstrap/l2_stage3.exe -NoReport` 459/465（6 failed）：
  - `allocator/test_alloc_layer_vec`、`memory/test_strbuf`、`memory/test_views`：`error: match requires an enum variable`（跨模块 `core::Result` 实例化缺口，BUG-041 同类）；
  - `memory/test_alloc`：编译成功但运行 SIGSEGV（139，Windows 宿主 exit `-1073741819`）；
  - `basics/scope_token_lex`：四合一转储 `--tokens --ast --ir --ssa -S -c` 时 L2 把 `test_scope_token.mtm:5:25: error: expected member name` 写到 stdout，runner 取不到 `=== Tokens ===` 段，得 `SCOPE=0`；
  - `freestanding/core_memory_no_heap_refs`：L2 freestanding 单单元编译不合并库模块 EXTERN，断言 `EXTERN memcpy:PROC` 失败（TC-0133 已登记）。
- **判定**：**既有缺陷，非 TC-0132/0133/0134 引入**。以 `e316d66`（本轮 T-16 ④ 切片前最后一个提交）只读导出快照编译出的基线 L2 编译器 `l2_stage1.exe` 在同一工作区逐条对比：上述 5 条编译期错误逐字相同，`test_alloc` 基线与当前均运行 exit 139；故 `verify.ps1 -Bootstrap` 的 `test-l2` 失败与 BUG-041 的 Fixed 结论存在偏差，需单独立卡修复。
- **影响**：中。C11 全量 `verify.ps1` 513/513 与 L1/L2 固定点均不受影响；L2 全量双前端复验不能作为全绿门禁，I-05 的语义一致性在跨模块泛型 enum 与四合一转储路径上仍有缺口。
- **修法**：分三刀——① 在 L2 `codegen_x64.mtm` 补齐跨模块泛型 enum 模板预注册与实例变体解析（重验 BUG-041 全部用例）；② 修复 L2 对 `1::2` 的语法接受与诊断输出通道，使四合一转储 stdout 只含中间表示；③ 定位 `memory/test_alloc` L2 运行崩溃根因。若需 L2 freestanding 合并库 EXTERN，另开卡评估。
- **状态**：`Fixed`（2026-12-24，TC-0135）
  - 跨模块泛型模板传递可见性（`mono_imp_closure_units/mods` + 预置隐式导入边 `sr_register_import_edge` + 限定类型实参 `mod::Type` + 指针算术 `TY_PTR` + 依赖节点可见性范围隔离 `mono_mr_*` / `mono_node_can_see_tmpl`）：修复 `memory/test_strbuf`、`memory/test_views`、`allocator/test_alloc_layer_vec`、`allocator/test_trait_*` 与 `modules/test_generic_cross_module`；
  - `compiler/src/main.mtm`：修复 `dump_ast_rec` 误递归非节点字段导致的 `memory/test_vec` AST 转储无限递归（原表现为套件在 `test_views` 前挂起）并删除重复 `dump_ast_tree`；修复 `resolve_all_imports` 在 `--tokens` 下 parse 失败提前返回前输出 token 序列（`basics/scope_token_lex`）；
  - `compiler/src/diag.mtm`：`diag_error_lit` 拷贝至静态缓冲 `g_lit_buf`，修复 `cg.src` 释放后打印空名 `''`（`modules/test_export_conflict`、`modules/undefined_ident`、`modules/undefined_ident_in_expr`）；
  - `compiler/src/codegen_x64.mtm` + `compiler/src/main.mtm`：freestanding 路径接入 `resolve_all_imports(..., skip_prelude=1)` 与 `struct_reg_collect_mod`，将 `AST_EXTERN_DECL` 登记为 `sym_kind=3`（过滤出跨模块同名冲突判定）并在 `is_lib == 2` 时去重输出 `EXTERN <name>:PROC`（`freestanding/core_memory_no_heap_refs`）；
  - 验证：L1 `stage1.asm == stage2.asm`、L2 12 模块 `l2_stage2.asm == l2_stage3.asm`；L2 全量 **466/466（0 失败）**；C11 全量 **514/514（0 失败）**；文档门禁全 0 error。
- **关联**：T-16 ⑤、BUG-029、BUG-041、BUG-042、TC-0133、TC-0135

### BUG-044 `docs/plan/os-language-plan.md` §3 缺口表与 `docs/plan/status.md` §6 注释滞后于实际实现

- **发现时间**：2026-12-24T17:41:00+08:00
- **位置**：`docs/plan/os-language-plan.md` §3（A 层 / B 层 / C 层表格）；`docs/plan/status.md` §6「复现命令」代码块内的注释
- **现象**：
  1. `os-language-plan.md` §3 仍把 **A1 堆钩子契约**、**B1 `Result(T,E)` + `?`**、**B7 单态化泛型**、**C2 三层标准库**、**C5 引用类型**列为「未完成缺口」，并写「T-19d 待实现」「T-16 ④ 命名空间与 Runtime 分离待实现」「实现待开卡」；实际这五项已分别由 TC-0098（ADR-0027）、TC-0126～0128 与 TC-0131（ADR-0036 / ADR-0039）、TC-0099（ADR-0028）、TC-0132～0134（ADR-0030）、TC-0107 / TC-0108（ADR-0033）交付。
  2. `status.md` §6 复现命令注释写「预期 240 / 0 失败 / 21 套件」，而同文件 §1 最近一次实测为 **513/513**（TC-0134，2026-12-24）。
- **判定**：**文档错误（文档滞后于实现）**。受控文档的现状描述与代码/任务卡事实不符，触碰 I-07（文档不得把已实现能力写成未实现，也不得把过期数字写成当前值）。
- **影响**：低—中。不影响编译行为；但会误导接手者按 `os-language-plan.md` §4 的 P1/P2/P3 阶段去重做已交付项，也会让运维照 §6 注释误判测试套件规模。
- **修法**：① `os-language-plan.md` §3 各缺口行补「已交付（任务卡号）」标注，§4 阶段表与 §6 决策记录同步；② `status.md` §6 注释改为不写死数字（指向 §1 的实测值）或更新为当前值；③ 两份文档按 §9.1 各升 +0.1，并跑 `.\verify.ps1 -DocsOnly`。
- **状态**：`Fixed`（2026-12-25）
  - `os-language-plan.md` §3：A1/B1/B7/C2 行补「已落地」标注与任务卡号（C5 原文已正确），C1 切片计数四→六（TC-0109/0110 补记）；§4 阶段表与 §6 决策记录复核无需改动（已是收口口径）；
  - `status.md` §6 注释改为指向 §1 实测值并写明条件跳过口径，不再写死 240/21 套件；
  - 两份文档 +0.1（0.8→0.9、0.137→0.138），文档门禁三项 0 error。
- **关联**：ADR-0030、ADR-0033、ADR-0036、ADR-0039、TC-0098、TC-0099、TC-0126、TC-0132、TC-0134

---

### BUG-045 ADR-0042 实现状态描述滞后于 TC-0136/0137 已落地的事实

- **发现时间**：2026-12-24T23:12:00+08:00
- **位置**：`docs/adr/0042-version-solving-semver-range.md`（状态段第 17 行、后果节实现卡清单第 181 行）；`docs/adr/README.md` ADR-0042 行；`docs/00-index.md` ADR-0042 行
- **现象**：三处仍写「实现待开卡 / 实现未落地 / `src/` 下不存在 SemVer 比较器与求解器 / 状态 `Confirmed`、待实现」；实际 TC-0136（比较器与范围解析）与 TC-0137（求解器与 `--resolve`）均已于 2026-12-24 Done（提交 `7a9fd6d`，全量 538/538）。
- **判定**：**文档错误（文档滞后于实现）**。触碰 I-07——把已实现能力写成未实现；与 BUG-044 同类（本轮起草 ADR-0043 时发现，不在本会话授权范围内）。
- **影响**：低。不影响编译行为；但会误导接手者以为还要实现求解器，或按 ADR-0042「批准的是语义契约，不是实现」的口径重复开卡。
- **修法**：① ADR-0042 状态段补「实现已落地（TC-0136/0137，提交 `7a9fd6d`）」并同步后果节实现卡清单；② `adr/README.md` 与 `00-index.md` 的 ADR-0042 行改为「实现已落地（TC-0136/TC-0137）」；③ 三份文档各 +0.1，跑文档门禁。注意 ADR-0042 变更记录表是历史记录，不改写。
- **状态**：`Fixed`（2026-12-25）
  - ADR-0042 状态段改为「实现已落地（TC-0136/0137，提交 `7a9fd6d`）」并同步「后果」节实现卡清单为 Done；变更记录表按历史口径不改写、追加 0.3 行（0.2→0.3）；
  - `adr/README.md`（0.33→0.34）与 `00-index.md`（0.36→0.37）的 ADR-0042 行改「实现已落地 TC-0136/0137」；
  - 文档门禁三项 0 error。
- **关联**：ADR-0042、TC-0136、TC-0137、BUG-044

---

### BUG-046 `depclosure.c` 的 `CL_VER_MAX=128` 静默截断超长锁版本

- **发现时间**：2026-12-25T12:56:00+08:00
- **位置**：`src/depclosure.c:38`（`#define CL_VER_MAX 128`）及行 460 `resolve_solve_registry(..., version, sizeof(version), ...)`
- **现象**：TC-0144 编写 SL-10 超长预发布标识用例时，锁里 `version = "1.0.0-0a<300 个 0>"`（共 308 字节）经 `--resolve --lock` 输出为 127 字节截断版本（`resolved=json ... version=1.0.0-0a000...` 缺少尾部）。截断同时影响闭包求解传给目录定位的版本字符串。
- **判定**：**既有缺陷，非 TC-0142/0143/0144 引入**。不在 TC-0144 白名单（`src/depclosure.c` 未列入），按红线 §0.4 仅记账不动手。
- **影响**：中。`>= 128` 字节的合法 SemVer 版本在 `--resolve` / `--lock` / `--update-lock` 闭包路径被静默截断，可能定位到错误版本目录或输出与锁不一致的版本；不触碰不变量，但违背「不伪造结果」的口径。
- **修法**：把 `CL_VER_MAX` 与 SemVer 合法长度上限对齐（或改为按长度动态分配），并在截断前走诊断而非 `snprintf` 静默截断；补 `tests/resolve/` 超长版本回显用例。
- **状态**：`Fixed`（2026-12-25，TC-0145）
  - `src/depclosure.c`：`CL_VER_MAX` 128→1024（与 `CL_KEY_MAX` 同量级），新增 `cl_copy_version()` 检长拷贝（超限经 `diag_error` 报 `version string for '<id>' is too long (<n> bytes, limit <cap-1> bytes)`，锚在声明/清单/锁来源行），覆盖 registry 精确版本直通分支、path 清单版本、git 的 `spec.rev`/锁版本/清单版本；registry 的 `pkg_dir` 拼接增加截断诊断 `package path for '<id>' is too long`。
  - `src/resolve.c`：新增 `write_version_out()`，锁优先与无锁求解两条 `out_version` 写入超限走同一文案诊断并返回 0，不再静默 `snprintf` 截断。
  - 回归用例（`tests/resolve`，先红后绿）：`bug046_long_lock_version`（308 字节锁版本 `--resolve --lock` 完整回显）、`bug046_overlong_lock_version`（1108 字节锁版本报 `limit 1023 bytes`）、`bug046_long_manifest_version`（path 依赖清单 1108 字节版本报同诊断）。
  - `resolve` 套件 35/35；全量 602/609，唯一失败为 `git` 套件 7 条已知沙箱 `sh.exe` `0xC0000022`（与本缺陷无关）。
- **关联**：ADR-0042、TC-0144、TC-0145、SL-10

---

### BUG-047 `src/main.c` 的 `registry_root[1024]` 等 CLI/配置来源静默截断

- **发现时间**：2026-12-25T12:40:00+08:00（TC-0146 盘点同源截断点时发现，按「不在白名单只记账」登记）
- **位置**：`src/main.c` 五处 `registry_root[1024]` / `guard_registry[1024]` / `verify_registry[1024]` 及 `read_config_registry_root` 的 `base_dir[1024]` / `value[1024]`
- **现象**：拷贝 `--registry` / `MATUM_REGISTRY` / 配置项时用 `snprintf` 静默截断到 1023 字节；下游 `depclosure`/`resolve`/`fetch` 路径上限为 2047（`CL_PATH_MAX` / `FETCH_PATH_MAX`），≥1024 的合法注册表根会被无声改写成另一条路径，随后落到错误候选/缓存目录或报出与用户输入不符的路径。
- **判定**：**代码缺陷（同源静默截断）**，非 TC-0146 引入；因不在 TC-0146 白名单未当场改，按红线 §0.4 记账。
- **影响**：中。超长 `--registry`/`MATUM_REGISTRY` 被截断后可指向错误镜像或误报「目录不存在」，违背「不伪造结果」。
- **修法**：与 TC-0146 同口径改为检长诊断（超限 `diag_error` 报 `<what> is too long (<n> bytes, limit <cap-1> bytes)`，锚 CLI 或配置文件行）；对齐缓冲上限与下游 `CL_PATH_MAX`（或改为有界校验后传长度）；补超长 `--registry`/配置回归用例。
- **状态**：`Fixed`（2026-12-25，TC-0147）
  - `src/main.c`：新增 `MAIN_REGISTRY_MAX 2048`（与 `CL_PATH_MAX` / `FETCH_PATH_MAX` 对齐）与
    `main_check_len`；`json_parse_string_ex` 报告解码总长/溢出；`read_config_registry_root`
    对 config 路径、`registry_root` 值及相对拼接总长超限报诊断；新增 `resolve_registry_root`
    统一五处入口（`--fetch` / `--resolve` / `--update-lock` / `--locked`·`--frozen` /
    `--verify-lock`）的优先级与检长，超限报
    `<--registry|MATUM_REGISTRY|config>: error: registry root is too long (N bytes, limit 2047 bytes)`。
  - 回归（`tests/registry`，先红 12/18 → 绿 18/18）：6 条 tc0147 用例覆盖 CLI/环境变量/配置
    与五个入口；夹具 `tests/registry/tc0147_registry_root_too_long.json`。
  - 全量 `.\verify.ps1` 620/620 `VERIFY OK`；`.\bootstrap.ps1 -NoClean` 固定点
    `14553AE1…8DD047` 一致。
- **关联**：TC-0146、TC-0147、ADR-0019、ADR-0020

---

### BUG-048 `src/main.c` 其余配置/路径读取仍存在同源静默截断

- **发现时间**：2026-12-25T14:24:33+08:00（TC-0147 修 BUG-047 时盘点发现，按红线 §0.4 只记账）
- **位置**：`src/main.c` 的 `parse_lib_config`（`base_dir[1024]`、`value[1024]`）、
  `add_config_lib_path`（`resolved[4096]`）、`add_lib_path_list`（`copy[4096]`）、
  `directory_of`（`snprintf` 拷贝）、锁/运行时默认路径缓冲（`guard_default[1024]`、
  `default_lock[1024]`、`input_default[1024]`、`target_lock[1024]` 等）
- **现象**：配置 `lib_path` / `lib_paths`、`MATUM_LIB_PATH`、`--config` 目录解析与锁/运行时
  路径仍可能被 `snprintf` 或 `json_parse_string` 静默截断到缓冲容量-1，超长输入被改写为
  另一条路径或截短的库路径，且无任何诊断。
- **判定**：**代码缺陷（同源静默截断）**。不属 BUG-047 白名单（TC-0147 只授权 registry 根
  来源与 `read_config_registry_root`），按红线 §0.4 记账。
- **影响**：中。超长配置库路径或锁/运行时路径会被静默改写到错误位置，可能落到错误库目录或
  错误锁文件，违背「不伪造结果」。
- **修法**：沿用 TC-0147 的 `main_check_len` / 检长 JSON 解析口径：`parse_lib_config` 对
  config 路径/base_dir/value 检长并报诊断；`add_config_lib_path`/`add_lib_path_list` 拼接
  前检长；`directory_of` 改返回长度/溢出状态；默认锁路径与运行时路径锚 `--lock` /
  `MATUM_RUNTIME` / `--manifest` 报诊断；补超长 lib_path/锁路径回归用例。
- **状态**：`Fixed`（TC-0148，2026-12-25）：`MAIN_PATH_MAX 2048` / `MAIN_PATH_LIST_MAX 4096`
  + `join_path`；`directory_of` 返回溢出状态、`default_lock_path` 返回溢出诊断；
  `parse_lib_config` / `add_config_lib_path` / `add_lib_path_list` / `read_runtime_source`
  / `--update-lock` 显式锁路径超限一律 `diag_error`（预览：红 `libpath` 5/12、`registry`
  18/19 → 绿 12/12、19/19）；`PreludePaths.paths` / `runtime_path` / 四个锁默认缓冲提到 2048。
  派生默认锁路径溢出分支在 Windows 不可运行验证，登记 RISK-25。
- **关联**：BUG-047、TC-0147、TC-0148、ADR-0020、RISK-25

---

### BUG-049 `src/main.c` 构建产物输出路径缓冲仍存在静默截断

- **发现时间**：2026-12-25T14:2x+08:00（TC-0148 修 BUG-048 时盘点发现，按红线 §0.4 只记账）
- **位置**：`src/main.c` 包构建分支 `out_dir[1024]`（拷贝时被 `len >= sizeof(out_dir)` 静默
  截到 1023）、`mtmi_path[1024]`、`asm_paths[u] = malloc(1024)` + `snprintf`；单文件输出
  `default_asm_file[512]`、`default_bin_file[512]`、`default_kex[512]`、
  `default_obj_file[512]`（`snprintf` 拷贝输入路径后 `strcat` 扩展名）、`obj_file[1024]`
  （已检长）外其余均无溢出检查。
- **现象**：输入/输出路径接近或超过 511（或包构建 1023）字节时，`snprintf` / `strcat`
  静默截断或越界写入（`strcat` 在 511 字节输入 + 扩展名时写穿缓冲），产物写到截短的
  另一条文件名或破坏栈。
- **判定**：**代码缺陷（同源静默截断 + 潜在缓冲区写穿）**。不属 BUG-048 白名单（TC-0148
  只授权库搜索/配置/锁/运行时路径），按红线 §0.4 记账。
- **影响**：中-高。超长 `-o` / `-c` / 输入路径可写错产物位置；`strcat` 写穿属内存安全。
- **修法**：统一用 `join_path` / 检长构造产物路径，上限对齐 `MAIN_PATH_MAX`（或按平台
  `MAX_PATH` 评估后写文档）；超限 `diag_error` 锚 `-o` / `-c` / 输入文件；补超长输出
  路径回归用例（含 `default_asm_file` 511→512 边界）。
- **状态**：`Fixed`（TC-0149）
- **关联**：BUG-048、TC-0148、TC-0149、ADR-0020

---

### BUG-050 平台层 `platform_default_exe_name` 与汇编/链接临时路径仍可能静默截断

- **发现时间**：2026-12-25T14:5x+08:00（TC-0149 修 BUG-049 时盘点 `src/platform/` 发现，按红线 §0.4 只记账）
- **位置**：`src/platform/windows/platform_win.c` 与 `src/platform/linux/platform_linux.c` 的
  `platform_default_exe_name`（`static char name[512]`：basename 超长时 `len` 被截到
  `sizeof(name)-5` 或 `-1` 后静默拼 `.exe` / 直接截断）；`win_masm.c` / `platform_win.c`
  内 `PLAT_PATH_MAX 2048` 的 `snprintf` 路径拼接（main 现允许 2047 字节的 `-o`/`-c`，
  平台层再拼临时文件名/相对路径时可能被截到 2047 字节而不报错）。
- **现象**：单文件不带 `-o` 编译且输入 basename 超过 ~507 字节时，默认可执行文件名被
  静默截短；`-o`/`-c` 接近 2047 字节时平台层内部临时路径静默截断。
- **判定**：**代码缺陷（平台层同源静默截断）**；不属 TC-0149 白名单（本卡只修 `src/main.c`），
  按红线 §0.4 记账。
- **影响**：中。超长输入/输出路径可能写错产物名或在平台层内部报错失真；不涉及写穿。
- **修法**：`platform_default_exe_name` 改为调用方传缓冲/返回状态并检长诊断；平台层
  内部路径拼接逐处检长（或统一上限并在超限时返回错误）；补超长 basename / 近限 `-o`
  回归用例；需评估是否动平台接口契约（L2，需任务卡）。
- **修复（TC-0150，2026-12-25）**：
  - `platform.h`：`platform_default_exe_name(input, out, out_cap, &needed)` 返回 1/0，
    溢出时写所需长度不写 out；`platform_win.c`（去扩展 + `.exe`）与 `platform_linux.c`
    （去扩展）实现；`main.c` 单文件预检（读源前）与包构建分支预检诊断
    `output file path is too long (N bytes, limit 2047 bytes)`，usage 用小缓冲回退。
  - `win_masm.c`：`PATH_BUF 2048`；`join_path`/`to_abs_path`/`path_dirname` 改返回 int；
    `make_work_dir` 区分 -1 超限并报
    `temporary MASM working directory path is too long (...)`；汇编/对象/批处理/命令行
    拼接逐处检长报 `<what> is too long (...)`；工具探测超限跳过候选。
  - `linux_asm.c`：`link_cmd` 首拼与逐对象拼接检查 `snprintf` 返回值，超限报
    `linker command line is too long` 并返回 1（消除 `pos` 超限后 size 下溢写穿）。
  - `platform_win.c` / `platform_linux.c`：`mkdir_p`/`copy_tree`/`remove_tree`/`list_dir`
    拼接改先判长；mk/copy/list 返回 0，remove 跳过超限子项，禁止截断后使用。
  - 回归：`tests/outpath` 新增 `tc0150_default_exe_path_too_long`、
    `tc0150_masm_workdir_path_too_long`（红 7/9 → 绿 9/9）；受影响套件全绿；
    `verify.ps1` 全量 637/637；RISK-26 登记不可运行验证分支。
- **状态**：`Fixed`（TC-0150）
- **关联**：BUG-049、TC-0149、TC-0150、ADR-0006、RISK-26

---

### BUG-051 Windows 上 260–2047 字节路径在 OS 失败点无可操作提示

- **发现时间**：2026-12-25T15:24:00+08:00
- **位置**：`src/main.c` 的文件/链接失败分支（`read_file` / `write_file` /
  `parse_lib_config` / `read_config_registry_root` / prelude / 包构建 / 各平台链接调用）；
  相关根因在 `src/platform/windows/*.c` 使用 ANSI 文件与进程 API（`fopen` /
  `MoveFileExA` / `FindFirstFileA` / `CreateProcessA` / `_access`），受 Win32
  `MAX_PATH`（260 字符）约束。
- **现象**：`main.c` 的 2048 字节检长通过后，260–2047 字节的路径落到 Windows OS 调用
  会失败，但 stderr 只有 `error: cannot open file '...'`、`error: failed to write
  assembly file '...'` 或 `error: compilation failed (exit code N)`，用户无从判断是
  路径超过 `MAX_PATH`。实测 `-S -c <300 字节目录>/out.asm`、`--config <300 字节>.json`、
  `-o <300 字节目录>/out.exe` 均无任何长度提示。
- **判定**：**代码缺陷（诊断可操作性缺口，非截断/越界）**。`MAIN_PATH_MAX 2048` 是
  防截断的安全上限，不是 Windows 可用路径承诺；`docs/09-operations.md` 与 RISK-26 已
  记录本机为何无法构造 2048 字节真实目录。
- **影响**：低。只影响 260–2047 字节路径失败时的可诊断性，不影响短路径与退出码。
- **建议修法（方案 A，已由 TC-0151 实施）**：不在调用前按 260 预拒绝（Linux
  `PATH_MAX` 4096、开启长路径的 Windows 260+ 合法）；在 `main.c` 的 OS 打开/写入/
  链接失败分支、路径长度 ≥ 260 时追加一行
  `hint: path is N bytes; Windows cannot open paths over 260 characters unless
  long-path support is enabled (LongPathsEnabled); enable it or use a shorter path`。
  端到端 >260 支持（平台层宽 API + `\\?\`，方案 C）未做，另开卡。
- **状态**：`Fixed`（2026-12-25T15:34:00+08:00，TC-0151）
  - `src/main.c` 新增 `path_failure_hint(path)`（`MAIN_WIN_MAX_PATH 260`，纯长度判断，
    无平台 `#ifdef`）；接入读失败（config / registry config / 输入源 / prelude）、
    写失败（包 `.mtmi` / 包汇编 / 单文件汇编）与平台失败（ROM / KEX 汇编与链接 /
    freestanding / 普通链接 / 包链接）分支。
  - 回归：`tests/outpath/test.ps1` 新增 6 条（`tc0151_*`，含短路径不提示反例）；
    红 10/15（5 failed）→ 绿 15/15；受影响套件与 `verify.ps1` 见 SESSION-20261225-16。
- **关联**：TC-0151、FR-24、ADR-0006、RISK-26

### BUG-052 计划文档误称结构体负载报 err_payload_illegal_type

- **发现日期**：2026-12-25T16:15:00+08:00
- **位置**：`docs/plan/type-system-and-utf8-plan.md` §8 T1b 行（0.2）；`.ai/task-cards/TC-0152-*.md` 目标段与偏离项；`.ai/sessions/SESSION-20261225-17.md`
- **现象**：三处写「`struct` 作 payload 当前报 `err_payload_illegal_type`」。实测 C11 编译器对 `enum Res { Ok(Str), Err(StringError) }` 的声明、`Res::Ok(s)` 构造与返回均能编译通过（exit 0）；解析器只拒绝 `void` 负载（`src/parser.c` `payload type cannot be 'void'`，负例 `tests/generics/err_payload_illegal_type.mtm` 断言的正是该文案）。真正的拒绝点是 `match binding of aggregate payload is not supported`、`match arm result type must be scalar`、`'?' on aggregate payload is not supported`，另有构造复制缺失（BUG-053）。
- **修法**：修正受控文档 `docs/plan/type-system-and-utf8-plan.md` §8 T1b 行并升版 0.2→0.3（本轮 BUG-052 归档时完成）；`.ai/` 历史记录保留不改写，以本条为准。
- **状态**：`Fixed`（2026-12-25T16:15:00+08:00，TC-0153 起草附带文档修订）
- **关联**：BUG-053、ADR-0048、TC-0152、TC-0153

### BUG-053 带负载枚举的聚合负载构造未按尺寸整块复制

- **发现日期**：2026-12-25T16:15:00+08:00
- **位置**：
  - C11：`src/ir/irgen.c` `emit_enum_payload_writes_at`（对每个构造实参统一 `IR_STORE_IND`）；`src/backend/x64_ir.c` `IR_STORE_IND` 只对 `TYPE_STRING` 双字、浮点、标量宽度分支，`TYPE_STRUCT`/`TYPE_ENUM` 落入标量单次存储；
  - L2：`compiler/src/codegen_x64.mtm` `enum_payload_arg_ok`（只比标量标签）、`emit_enum_payload_arg`（`emit_expr` 后按 1/2/4/8 字节单次存储）。
- **现象**：结构体/枚举负载（如 `Str` 16 字节、结构体多字段、嵌套带负载枚举）在构造时不会被整块复制到负载联合区；C11 探针 `Res::Ok(s)` 能编译但负载字节不可依赖。目前无读取负载字段的正例，因此全量测试未暴露。
- **建议修法**：C11 聚合负载改用 `IR_STRUCT_COPY`（源 `lower_struct_base`、目的 `addr+off`、尺寸 `enum_payload_layout`）；L2 聚合负载按尺寸内联复制并在 `enum_payload_arg_ok` 比较结构体/枚举名。范围与验收见 ADR-0048 / TC-0153。
- **状态**：`Fixed`（2026-12-25，TC-0153）
  - C11：`emit_enum_payload_writes_at` 对聚合负载（`TYPE_STRUCT`/`TYPE_ENUM`，含 tagless/带负载）改用 `IR_STRUCT_COPY`（源 `lower_struct_base(arg)`、目的 `addr+off`、尺寸 `enum_payload_layout`），并校验名义名（`agg_names_equal`，规范化 `<mod>__<name>` 与简名等价）；`build_call_args` 同口径比对结构体名。
  - L2：`enum_payload_arg_ok` 比较 `node_agg_ref`/`expr_agg_ref`（`StructReg`/`en_*` 下标编码身份），`emit_enum_payload_arg` 对块聚合调用 `__matum_mem_copy` 按 `agg_ref_size` 整块复制；诊断沿用 `payload type mismatch in argument N of enum variant 'E::V'`。
  - 回归：`tests/generics/test_aggregate_payload_struct`、`test_aggregate_payload_str`、`test_aggregate_payload_nested_enum`、`err_payload_aggregate_struct_mismatch`；C11 与 L2 双前端 generics 47/47。
- **关联**：ADR-0037、ADR-0048、FR-34、TC-0153

### BUG-054 带负载枚举按值作函数参数在 C11 前端丢负载（L2 正确）

- **发现日期**：2026-12-25（TC-0153 实施探针对拍）
- **位置**：C11 前端 `src/ir/irgen.c` 函数调用实参降级/枚举值按值传参路径（未定位到具体行）。
- **现象**：探针
  `enum R { A(i32), B(i32) }`、`function show(r: R): i32 { return match r { A(v) => v, B(e) => e + 100 }; }`，
  `main` 调用 `show(R::A(42))` 与 `show(R::B(7))`：
  - C11 `build/matumc.exe` 输出 `0` / `100`（参数负载被清零，只剩判别位或零值）；
  - L2 `bootstrap/l2_stage3.exe` 输出 `42` / `107`（正确）。
  同一程序两端编译均 exit 0，无诊断；直接对局部枚举值 `match`（不经函数参数）两端均正确。
- **判定**：**C11 代码缺陷（既有，非 TC-0153 引入）**。ADR-0037 的判别联合按值传参/复制在 C11 调用实参路径未整块复制负载；L2 已按结构体/聚合实参路径处理。TC-0153 新测试均未依赖该路径（枚举负载均先经 `match` 绑定或按值返回/构造后在本函数内使用）。
- **影响**：**中**。C11 前端对「带载荷枚举按值作为函数实参」静默生成错误结果，无诊断；不触发固定点（`matumc.mtm` 不使用该模式），L2 自举与既有 656 条 C11 用例均不受影响。
- **建议修法**：在 C11 调用实参降级处对 `TYPE_ENUM`（含带负载）按 `enum_total_size` 复制/传址，或按 ABI 约定整块压栈；补 C11+L2 双前端 `run` 对拍正例（`A(v)`/`B(e)` 双变体、多参数、与标量混用）；另开任务卡，勿混入 TC-0153。
- **状态**：`Fixed`（2026-12-25，TC-0157）
  - 根因：C11 `src/ir/irgen.c` `build_call_args` 的 `param_is_struct_value` 只认 `TYPE_STRUCT`，带负载
    `TYPE_ENUM` 实参落入标量分支只传 4 字节判别位；被调方 `src/backend/x64_ir.c` `param_is_struct_value`
    同样只复制 `TYPE_STRUCT`，`emit_params` 只把 4 字节寄存器值写入参数槽。
  - 修复：`build_call_args` 对带负载枚举形参（`payload_enum_lookup` 命中）改用 `IR_ARG_STRUCT` 传源地址
    （`AST_ENUM_VARIANT` 走 `emit_enum_variant_construct` 物化到隐藏命名槽，其余走 `lower_struct_base`，
    `pass_type` 保留 `TYPE_ENUM` 供 SysV 按枚举分类）；`x64_ir.c` `param_is_struct_value` 改名
    `param_is_aggregate_value` 并纳入带负载枚举，Win64 `emit_params` 复制尺寸改用 `type_size_named`。
  - 验证：红阶段 C11 `datatypes` 36/38（新增 2 条失败）→ 绿阶段 C11 `datatypes` 39/39、L2 `datatypes`
    38/38（`test_payload_enum_by_value_direct` 因 BUG-057 对 L2 跳过）；原探针 C11 输出 `42/107`。
- **关联**：ADR-0037、ADR-0048、FR-34、TC-0153（发现）、BUG-053、TC-0157（修复）、BUG-057（实施中新发现的 L2 同源表达缺口）

---

### BUG-055 L2 在 `match` 聚合绑定分支内对 `dereference(binding.ptr)` 的类型推断错误

- **发现日期**：2026-12-25（TC-0154 实施测试时探针）
- **位置**：`compiler/src/codegen_x64.mtm` `emit_match` 聚合绑定（`g_pb_aggs`）与 `expr_type_tag` 对 `AST_DEREF(AST_FIELD(binding, ...))` 的推断（未定位到具体行）。
- **现象**：探针 `.tmp_test/bug55_probe.mtm`：
  `let r: Result(Str, StringError) = str_slice_checked(s, 0, 2);`
  `let b: i32 = match r { Ok(sub) => dereference(sub.ptr), Err(_) => -1 };`
  - C11 `build/matumc.exe`：exit 0，输出 `65`；
  - L2 `bootstrap/l2_stage3.exe`：exit 1，`bug55_probe.mtm:12: error: match arm type mismatch: expected 'pointer', got 'i32'`。
  即 L2 把 `Ok(sub) => dereference(sub.ptr)` 这一臂推断成 `pointer` 而非 `byte`，导致与 `Err(_) => -1`（`i32`）臂统一失败。`is_char_boundary(s, idx)` 等函数形参 `Str` 内 `dereference(s.ptr + i)` 正常；测试改为 `byte_at(sub, 0)`（把 `Str` 传给普通函数）在双前端均正确。
- **判定**：**L2 代码缺陷（既有，非 TC-0154 引入）**。C11 同源表达式正常；`sub` 为 `match` 聚合绑定（隐藏局部、带 `struct_name`）时字段指针解引用的结果类型标签未取到 pointee 基础类型，回落成指针标签。
- **影响**：低／中。L2 前端对「聚合负载绑定字段的指针解引用」直接写在 `match` 臂内会误报臂类型不匹配；赋值到局部或经普通函数传参可绕开。
- **建议修法**：`expr_type_tag` / `node_base_elem_size` 对 `AST_DEREF` 的字段访问（尤其 `match` 聚合绑定局部）统一按 `StructReg` 字段类型解析；补 C11+L2 双前端对拍用例。另开任务卡，勿混入 TC-0154。
- **状态**：`Fixed`（2026-12-25，TC-0158）
  - 根因：`dereference(...)` 在 AST 中为 `AST_UNARY`（`tok_idx` 为关键字 `dereference`），而 `codegen_x64.mtm`
    `expr_type_tag` 的 `AST_UNARY` 分支只特判了 `address`/`borrow`/`borrow_mut` 与 `-`，`dereference` 落入默认分支
    递归返回操作数的类型标签——`sub.ptr` 是指针，于是 `dereference(sub.ptr)` 被误判为 `TY_PTR`，与 `Err` 臂的
    `i32` 统一失败报 `expected 'pointer', got 'i32'`。此前未误报处多因外层有 `cast(i32, ...)` 或普通函数包装绕开。
  - 修复：`expr_type_tag` `AST_UNARY` 分支补 `"dereference"` 分支——`expr_ptr_depth(np.a) > 1` 返回 `TY_PTR()`，
    否则返回 `expr_base_type_tag(np.a)`（与 `volatile_read` 点穿基础类型同口径）；`node_base_elem_size` 原本正确未改。
  - 验证：新增双前端 `tests/memory/test_deref_match_arm.mtm`（红阶段 L2 `memory` 12/13、C11 13/13；绿阶段双前端
    `memory` 均 13/13、`generics` 均 49/49）；L2 12 模块固定点一致；L2 全量 42 条失败均为改前既有基线（无新增）；
    `verify.ps1` 664/664 全绿。
- **关联**：ADR-0048、FR-34、FR-31、TC-0153（聚合绑定落地）、TC-0154（发现）、TC-0158（修复）

---

### BUG-056 C11 解析期拒绝以非预置模块结构体作泛型类型实参（`Result(ImportedStruct, ...)`）

- **发现日期**：2026-12-25（TC-0155 实施 T2 时探针）
- **位置**：`src/parser.c` `parse_type_arg_list` 第 470–477 行（`struct_registry_lookup(sname) == NULL` 即报 `unknown type '%s'`）。
- **现象**：在 `module app; import "alloc";` 的消费模块里写
  `let r: Result(CString, StringError) = cstring_from_str(a, s);`（`CString` 定义于
  `src/lib/alloc.mtm`，非预置模块），C11 报 `unknown type 'CString'`；同一文件里
  `let x: CString;` 解析正常，且 `alloc.mtm` 自身可编译。原因：解析类型实参时
  `CString` 尚未注册进全局 `struct_registry`（被导入模块的解析晚于主文件，预置模块
  `Str`/`Buffer` 类型则先注册故可用）。
- **判定**：**C11 代码缺陷（既有，非 TC-0155 引入）**。类型实参的合法性判定放在词法/语法
  阶段过早，应推迟到 `module.c` 命名空间解析完成后（与 `rewrite_type_slot` 同口径）。
- **影响**：中。任何「非预置模块导出的结构体」都不能直接作为 `Result(T, E)` 等泛型类型
  实参的实参类型，消费方被迫绕行（不能标注类型、不能声明对应变量）；L2 同源是否受影响
  未单独确认。
- **临时规避**：TC-0155 把 `CString` 定义在预置模块 `src/lib/buffer.mtm`
  （`module alloc.buffer`，与 `StrBuf` 同层），消费方即可正常书写
  `Result(CString, StringError)`；代价是 `cstring_from_str` 未带显式 `Allocator`
  参数（与 `StrBuf` 一致走 `alloc`/`dealloc` 堆钩子）。
- **建议修法**：`parse_type_arg_list` 对未在 `struct_registry` 命中的 `TYPE_STRUCT`
  不立即报错，保留名字到 module 解析阶段统一 `resolve_type_symbol`；补消费模块
  `import` 后使用 `Result(ImportedStruct, StringError)` 的双前端正例与未知类型负例。
  另开任务卡，勿混入 TC-0155。
- **状态**：`Fixed`（TC-0156，2026-12-25）
- **修复**：
  - `src/main.c`：`pre_register_imported_enums` 扩展为 `pre_register_imported_types`，先递归
    `import` 依赖再解析当前文件，除 `AST_ENUM_DECL` 外把 `AST_STRUCT_DECL` 也
    `struct_registry_register` 进全局表（根文件解析期类型实参校验与泛型实例布局因此可见
    导入的非预置模块结构体）；同时修正 import 文本扫描——校验 `import` 词边界并要求其后
    跳过空白即为 `"`，不再因注释/文件名含 `import` 子串而提前终止扫描。
  - 测试：新增 `tests/generics/imported_types_mod.mtm`（夹具导出 `ImportedBox`）、
    `tests/generics/test_imported_struct_type_arg.mtm`（`Result(ImportedBox, StringError)`
    与 `Holder(ImportedBox)` 布局 `static_assert` 24/24、Ok/Err 字段读、`?` 传播）与负例
    `tests/generics/err_unknown_result_arg.mtm`（未知实参仍报 `unknown type`）。
  - 验证：红阶段 C11 `generics` 48/49（新正例 `unknown type 'ImportedBox'`）→ 绿阶段
    C11 与 L2 `generics` 均 **49/49**（L2 改动前该路径本已可编译）；全量 `.\verify.ps1`
    **VERIFY OK**（见 `docs/plan/status.md`）；`.\bootstrap.ps1 -NoClean -Mode all`
    固定点一致（未改 L2 编译器源码）。
  - 后续：`CString` 仍暂留预置 `buffer.mtm`（与 `StrBuf` 一致走堆钩子），是否迁回
    `alloc.mtm` 的显式 `Allocator` 版本另议。
- **关联**：FR-34、FR-31、TC-0155（发现）、TC-0156（修复）

---

### BUG-057 L2 函数实参位置的枚举值表达式与宽/聚合负载枚举按值传参缺口

- **发现日期**：2026-12-25（TC-0157 双前端对拍测试时探针）
- **位置**：L2 `compiler/src/codegen_x64.mtm` 函数调用实参降级与枚举按值传参/复制路径（未定位到具体行）。
- **现象**（`bootstrap/l2_stage3.exe` 实测，C11 在 TC-0157 修复后均正确）：
  1. 实参位置直接写带负载构造器 `show_r(R::A(42))`：L2 编译期通过或报
     `error: calling extern function 'B' requires an unsafe block or function`，链接报
     `tatum-link: error[LK005]: undefined symbol 'A'`（把变体名当函数调用）；先 `let r: R = R::A(42);` 再传参则正常。
  2. 函数返回枚举直接作实参 `show_r(make_r(0, 55))`（`make_r` 返回 `R::B(55)`）：L2 编译 exit 0、运行输出 `0`
     （期望 `155`）；先赋给局部变量 `let r3: R = make_r(1, 77);` 再传参则 L2 输出 `177`（正确）。
  3. 非 8 字节或聚合负载枚举按值传参：如 `Wide`（`W1(i64)`/`W2(i32,i64)`/`Empty`）与 `Boxed`（结构体负载），
     即使先 `let` 绑定再传参，L2 也输出 `0`/`4198620` 等错误值（期望 `10000000000`/`7000000006`/`58`）；
     而 8 字节 `R { A(i32), B(i32) }` 局部变量按值传参 L2 正常。
- **判定**：**L2 代码缺陷（既有，非 TC-0157 引入）**。C11 这三类形态经 TC-0157 修复后均正确；L2 只在「先 `let`
  绑定为 8 字节标量负载枚举局部、再按值传参」的窄口径下正确，与 BUG-054 初版记录中的 `show(R::A(42))` 字面实参描述不符
  （该描述在现行 L2 上未复现，实际须先经 `let` 绑定）。
- **影响**：中。L2 对实参位置直接枚举构造/函数结果传参、以及大负载/结构体负载枚举按值传参静默出错或链接失败。
- **临时规避**：构造结果先赋给局部变量（仅适用于 8 字节标量负载枚举）；`test_payload_enum_by_value_direct`
  暂以 `SkipCompiler = "l2_stage3"` 仅对 C11 断言。
- **建议修法**：核查 L2 调用实参对 `AST_ENUM_VARIANT` 构造与 `AST_FUNC_CALL` 枚举返回值的类型/地址物化，
  以及按值枚举参数的槽位尺寸与整块复制宽度（对齐 C11 的 `IR_ARG_STRUCT` + `total_size` 口径）；修复后去掉上述
  `SkipCompiler` 并把三类形态并入双前端 `run` 正例。另开任务卡，勿混入 TC-0157。
- **状态**：`Fixed`（2026-12-25，TC-0159）
  - 根因：L2 `compiler/src/codegen_x64.mtm` 三处叠加——① `emit_expr` 的 `AST_CALL` 实参循环只对 struct
    （`expr_struct_idx >= 0`）走 `emit_lvalue_addr` 传源地址，枚举构造 `Enum::Variant(...)` 落入 `emit_expr` 被当成普通
    函数调用（链接 undefined symbol `A` 或误报 extern 调用），枚举返回调用结果与局部枚举也只按标量值传递；② 被调方
    `emit_func` 形参落槽 `prm_is_st` 只认 `sidx >= 0`（struct），带负载枚举参数槽直接写入调用方传来的值/地址而不从源地址
    整块复制；③ `emit_enum_payload_arg` 对 8 字节负载按 `expr_type_tag`（大整数字面量默认 `TY_I32`）执行 `movsxd rax, eax`，
    把超出 32 位的字面量负载截成低 32 位。
  - 修复：新增 `fn_param_enum_idx`（按形参序号取枚举类型下标）与 `emit_enum_value_addr`（构造实参在栈帧分配并零化临时槽、
    调 `emit_enum_ctor_to` 物化后返回其地址；非构造实参经 `emit_lvalue_addr` 取地址，sret 调用结果即 sret 槽地址）；实参循环对
    `en_total_size > 4` 且非泛型模板的枚举改传物化源地址；`emit_func` 形参落槽把 `en_total_size > 4` 的枚举形参纳入 `prm_is_st`
    走既有入口 `__matum_mem_copy` 整块复制（tagless 枚举仍走标量路径）；`emit_enum_payload_arg` 对整数字面量/负号字面量负载跳过
    重复 32 位重扩展（`enum_arg_is_int_lit`）。
  - 测试：`test_payload_enum_by_value_direct` 去掉 `SkipCompiler = "l2_stage3"` 转双前端；新增双前端
    `tests/datatypes/test_payload_enum_by_value_agg.mtm`（转发、负宽字面量 `-10000000000`、无负载变体、按值参数改写不影响实参、
    结构体负载嵌套构造/调用结果直传、9 参数宽枚举+结构体负载枚举+tagless 枚举寄存器与栈溢出混排，期望
    `10000000001/-10000000000/-4/243/240/7/33/101/44/8453`）。
  - 验证：红阶段 C11 `datatypes` 40/40、L2 `datatypes` 38/40；绿阶段 C11 与 L2 `datatypes` 均 **40/40**、`generics` 均 **49/49**；
    `.\bootstrap.ps1 -NoClean -Mode l2` 退出码 0、12 模块固定点一致；全量验证与 `verify.ps1` 结果见 `docs/plan/status.md`。
- **关联**：ADR-0037、ADR-0048、FR-34、BUG-054（对照发现）、TC-0157（发现）、TC-0159（修复）

---

### BUG-058 C11 参数化 `type` 别名模板借用指针被模块临时 AST 释放导致实例字段丢失

- **发现时间**：2026-12-25T21:06:28+08:00（TC-0160 在 `core` 引入 `type Slice(T)` 并跨模块使用）
- **位置**：`src/ast.c` `type_alias_register`（`def->template_struct = decl->type_body` 借用指针）与 `type_alias_def_free`（未释放 `template_struct`），对比 `enum_registry_register`（深拷贝 `template_decl`）
- **现象**：在被 prelude/导入链提前解析的模块（如 `core`）中写 `type Slice(T) = struct { data: pointer(T); length: usize; };`，用户文件实例化 `Slice(u8)` 得到 `size_of == 8`（正常应为 16），访问字段报 `unknown field in field access`。调试打印显示 `generic_struct_instantiate` 创建的实例 `fc=0`（0 字段）：`main.c` `pre_register_imported_types` 解析完模块后 `ast_free(import_ast)` 释放 `decl->type_body`（`ast_free` 会递归释放 `type_body`），使 `TypeAliasDef.template_struct` 指向已释放内存，后被复用成 `field_count == 0`。
- **判定**：**C11 代码缺陷（既有）**。本文件内 `type` 别名因根 AST 生命周期长未暴露；跨模块 `type` 别名模板在预注册临时 AST 释放后即悬空。
- **影响**：高（若跨模块 `type` 别名被广泛使用）。静默生成错误布局或字段查找失败。
- **状态**：`Fixed`（2026-12-25，TC-0160，随本卡工作区未提交）
  - 修复：`type_alias_register` 改为以 identity `TypeArg`（`type_make_param(k)`）经 `ast_clone_subst` 深拷贝 `decl->type_body`（避免 `argc=0` 把类型参数 `T` 替换为 `TYPE_VOID`），`type_alias_def_free` 配套 `ast_free(def->template_struct)`。
  - 测试：`tests/memory/test_core_slice.mtm`（`Slice(i32)`/`Slice(u8)` 跨模块实例字段与尺寸）、`tests/generics/err_slice_nominal_mismatch.mtm`。

---

### BUG-059 C11 预置模块同名枚举后缀条目遮蔽根模块本地同名 enum

- **发现时间**：2026-12-25T21:06:28+08:00（TC-0160 在 `core` 新增 `Option(T)` 后 `test_payload_enum_option` 回归红）
- **位置**：`src/ast.c` `enum_registry_resolve_name`（`best` 后缀匹配优先于 `exact` 精确匹配）与 `src/main.c` `pre_register_imported_types`（模块临时 AST 枚举以短名预注册入全局表）
- **现象**：`core` 经预置链解析后 `enum_registry` 存在 `core__Option`（规范名）与短名占位条目。根文件声明本地 `enum Option(T) { None, Some(T) }`（`None` 值 0、`Some` 值 1）并在 `main` 中写 `let n: Option(i32) = Option::None;`，解析与 irgen 时 `enum_registry_lookup("Option")` / `enum_registry_resolve_name("Option")` 因 `best` 后缀匹配优先返回 `core__Option`（`Some` 值 0、`None` 值 1），导致 `test_payload_enum_option` 运行输出 `1\n0` 而非期望 `0\n1`；`core.Result` 因本地 `Result` 变体顺序同为 `Ok, Err` 而未显形。
- **判定**：**C11 代码缺陷（既有）**。`enum_registry_resolve_name` 让带模块前缀的规范名压过根模块用户真实的本地同名定义，违反本地声明优先原则。
- **影响**：中。凡 `core` 预置泛型枚举名（`Option`、后续新增同名枚举）与用户本地同名 enum 都会错绑。
- **状态**：`Fixed`（2026-12-25，TC-0160，随本卡工作区未提交）
  - 修复：`EnumDef` 增加 `pre_registered` 标记；`enum_registry_register` 设 0，新增 `enum_registry_register_pre` 供 `pre_register_imported_types` 标记短名占位；`enum_registry_resolve_name` 在精确命中条目的 `pre_registered == 0`（真实本地/模块定义）时优先返回 `exact`，其余情况保持原 `best`（规范名）优先逻辑不变。
  - 测试：既有 `tests/generics/test_payload_enum_option.mtm`（本地 `Option` 与 `core.Option` 同名共存）与新增 `tests/memory/test_core_option.mtm`（`import "core"` 的 `Option`）在 C11/L2 双前端通过。

---

### BUG-060 L2 泛型 struct 指针字段单态化未更新 `elem_tok` 导致点穿按 8 字节读与缩放

- **发现时间**：2026-12-25T21:06:28+08:00（TC-0160 绿阶段 L2 `test_core_slice` / `test_core_option` 输出错误值）
- **位置**：`compiler/src/codegen_x64.mtm` `mono_inst_struct`（替换泛型字段类型参数分支）与 `node_elem_size` / `node_struct_idx`（指针深度为 1 时读 `np.elem_tok`）
- **现象**：实例化 `Slice(i32)` 后 `dereference(sl.data)` 输出 `85899345930`（一次读取 8 字节，把 `arr[0]=10` 与 `arr[1]=20` 拼成 `20<<32 | 10`），`dereference(sl.data + 2)` 按 8 字节步长越界读到 `0`；期望分别输出 `10` 和 `30`（元素 4 字节）。非指针字段或 `Slice(u8)` 标量赋值路径掩盖了该问题。
- **判定**：**L2 代码缺陷（既有）**。`mono_inst_struct` 对 `gen_role=5` 类型参数字段只改写 `fip.type_tok`，未同步改写指针元素 token `fip.elem_tok`（仍指向模板形参 `T`），`node_elem_size` 对 `prim_size_span("T")` 回退为 8。
- **影响**：中。所有指针元素依赖 `T` 泛型实参的泛型 struct 指针字段在算术缩放与解引用读写时按错误宽度处理。
- **状态**：`Fixed`（2026-12-25，TC-0160，随本卡工作区未提交）
  - 修复：`mono_inst_struct` 在替换 `type_tok` 时同步把指针/已有点穿字段的 `elem_tok` 更新为实参 token（`arg_tok[pi]`）；同卡补齐 `mono_parse_type_desc` 对内层 `Slice(i32)` 等嵌套泛型实例作类型实参的实例化支持（抽出共享 `mono_expand_type_range`）。
  - 测试：`tests/memory/test_core_slice.mtm` 与 `test_core_option.mtm`（L2 均 15/15 内通过）。

---

### BUG-061 C11 与 L2 裸 struct 默认布局分歧

- **发现时间**：2026-12-25T22:30:00+08:00（T0③ TC-0161 DoR 调研实测）
- **位置**：`src/ast.c` `struct_registry_register`（`LAYOUT_DEFAULT` 字段最小对齐 4、`max_align` 初值 8）对比 `compiler/src/codegen_x64.mtm` `register_struct`（mode 0 走自然字段对齐）
- **现象**：同一裸 `struct Hdr { a: u8; b: u32; c: u16; }`，`#[layout(C)]` 双前端均为 offsets `(0,4,8)`、size=12、align=4，而裸默认 C11 为 size=16/align=8、L2 为 size=12/align=4，违反 I-05 双前端一致。
- **判定**：**代码缺陷（历史兼容分歧）**。TC-0046（f260bae）引入 `#[layout]` 时为兼容保留 C11 旧默认；L2 后补 `layout` 时 mode 0 与 mode 1 走了自然字段对齐路径。
- **状态**：`Fixed`（2026-12-25，TC-0161：C11 `LAYOUT_DEFAULT` 走与 `LAYOUT_C` 相同字段对齐并保留最小 `size_of=8`，L2 mode 0 不变；双前端 `layout/packed_align` 断言 `Hdr` 裸默认 offsets (0,4,8)、size 12、align 4 通过）

---

### BUG-062 带 `total_align` 的 struct 全局/局部变量真实地址未按对齐排放

- **发现时间**：2026-12-25T22:35:00+08:00（TC-0161 存储对齐探针实测）
- **位置**：`src/backend/x64_ir.c`（`slot_add` 与全局 `.data`/BSS 循环无对齐伪指令）、`compiler/src/codegen_x64.mtm`（`add_local_ex` 与全局 `.data` 标签前无 `ALIGN`）
- **现象**：`align_of(T)` 已返回 struct `total_align`，但全局 struct 变量按声明顺序紧邻排放且无对齐伪指令，实测全局对齐 16 的 struct 变量地址 `% 16` 分别为 3（C11）与 6（L2）；局部栈槽也只按 8 字节粒度累加偏移。
- **判定**：**代码缺陷**。`size_of` 补齐只保证数组步长，不保证单个变量或栈槽首地址满足 `align_of(T)`。
- **状态**：`Fixed`（2026-12-25，TC-0161：x86-64 局部栈槽 `slot_add`/`slot_add_reusable`/L2 `add_local_ex` 与全局 `.data`/BSS 符号标签前按 `total_align`（≤16）对齐，全局发射 `ALIGN n`/`align n`；双前端 `layout/packed_align` 运行时 `% 16 == 0` 断言通过）

---

### BUG-063 C11 `address(struct_arr[i])` 与 `borrow` 数组元素步长用 `type_size(TYPE_STRUCT)` 导致地址算错

- **发现时间**：2026-12-25T23:10:00+08:00（TC-0161 `layout/packed_align` 中 `address(h_arr[3]) % 16` 实测为 12 而 `h_arr` 基址为 0）
- **位置**：`src/ir/irgen.c` `address(...)`、`borrow`/`borrow_mut` 的 `AST_ARRAY_ACCESS` 分支（`IR_ELEM_ADDR` 的 `in->imm = type_size(elem)` 且 `dst` 的 `struct_name` 为 `NULL`）
- **现象**：`#[align(16)] struct A16 { a: u8; b: u32; }`，`size_of(A16) = 16`，`address(h_arr)` `% 16 == 0`，但 `address(h_arr[3]) % 16` 为 12（元素步长按 `type_size(TYPE_STRUCT)` 而非 16 计算）。
- **判定**：**C11 代码缺陷（既有）**。同文件普通 `arr[i]` 作为 struct 基址路径已用 `type_size_named(elem, elem_struct)`（BUG-036 修复模式），`address`/`borrow`/`borrow_mut` 三处遗漏同步。
- **状态**：`Fixed`（2026-12-25，TC-0161：三处 `ELEM_ADDR` 改为 `elem_struct = expr_struct_name_cx(...)`，struct 元素 `in->imm = type_size_named(elem, elem_struct)` 并传给 `ir_new_temp`；`layout/packed_align` 对局部/全局 struct 数组下标取址 `% 16 == 0` 双前端通过）

---

### BUG-064 外部 `tatum` 汇编器 `-f win64` COFF64 长符号名 Name 联合写成 ASCII `"/N"` 导致 MSVC `link` 无法解析 `PUBLIC` 符号

- **发现时间**：2026-12-25T22:40:00+08:00（TC-0162 `extern let` 测试夹具探针实测）
- **位置**：仓库外 `../tatum` 的 COFF64 目标文件写出器（本机 `../tatum` 提交 `7ee6547f`）；触发入口为 matum `matumc --target=x64-freestanding -c` 内部调用 `tatum` 汇编 `.asm`
- **现象**：仅含 `unsafe function kernel_main(): i64 { return 42; }` 的源码经 `matumc --target=x64-freestanding -c c11.asm -o c11.obj` 产出 `.obj` 后，用 MSVC `link /nodefaultlib /entry:kernel_main ...` 链接报 `LNK2019: 无法解析的外部符号 kernel_main` / `LNK1120`（尽管 `c11.asm` 中有 `PUBLIC kernel_main` 且标签存在）。解析 `.obj` 符号表原始字节：外部符号 #3 的 8 字节 Name 字段是 ASCII `b'/25\x00\x00\x00\x00\x00'`，节符号 #2 为 `b'/4\x00\x00\x00\x00\x00'`，而字符串表中 `kernel_main` 确在偏移 25；正确 COFF 编码应为前 4 字节 `Zeros=0` + 后 4 字节二进制偏移 `25`。同一份 `.asm` 改用 `ml64 /c` 汇编后链接成功且运行退出码为 42。
- **判定**：外部依赖 `tatum` 的代码缺陷（COFF `IMAGE_SYMBOL.Name` 字符串表引用未按 `Zeros=0` + `Offset` 二进制结构写入，导致 MSVC `link.exe` 把 `"/25"` 当内联符号名）。受 `AGENTS.md` 红线 11 约束，matum 本仓不改 `../tatum` 代码。
- **状态**：`Fixed`（2026-12-26T11:11:46+08:00，`tatum@6522c142` 修复 COFF64 长符号名 Name 字段为 `Zeros=0` + 二进制偏移；NP-01 已消费回执、删除 `.ai/inbox/TATUM-BUG064-coff64-long-symbol-name-fixed.md`，`tests/extern_let/` 正例从临时 `ml64` 切回 `tatum --syntax=masm -f win64` 并经 MSVC `link` 实跑；脚本内置长符号名编码自检以避开本机尚未重建的旧 release 二进制）

---

### BUG-065 L2 自举 `register_struct` 单结构体字段收集硬上限 128（`nfields < 128`），超限字段静默漏注册导致尾部字段访问错位/崩溃

- **发现时间**：2026-12-25T23:30:00+08:00（TC-0162 为 `CodegenCtx` 增加 5 个字段触发自举 `l2_stage2` 访问违例实测）
- **位置**：`compiler/src/codegen_x64.mtm` `register_struct`（约 1139–1143 行：`let fidxs: i32[128];`、`while (cur >= 0 && nfields < 128)`），以及 `StructReg.fld_*` 池固定 16384 项
- **现象**：`CodegenCtx` 原有约 127 个字段，位于字段表中部的字段偏移注册正常；在 `glob_count` 后新增 5 个字段使总字段数超过 128 后，排在末尾的第 128 名之后的字段（如 `unsafe_depth` 等）被 `nfields < 128` 条件截断而不写入 `sr` 字段偏移表。L2 自举编译出的 `l2_stage2.exe` 随后连普通 `let g: u8 = 5;` 都触发 `0xC0000005` 访问违例（栈上 `cg` 字段偏移读取错误）。
- **判定**：L2 既有编译器代码缺陷/硬限制。结构体字段超 128 时不报错、不扩容，静默漏注册尾部字段，错误延迟到使用被挤出字段时才以野偏移形式爆发，难以排查。
- **状态**：`Fixed`（2026-12-25，TC-0163：① `register_struct` 去掉 `fidxs: i32[128]`/`nfields < 128` 硬截断，先扫 AST 子链精确计数字段数并动态 `malloc` 临时索引/对齐数组，支持 `#[layout(auto)]` 任意字段数稳定排序与任意字段数偏移计算；② `StructReg` 增加 `names_cap`/`fld_cap` 容量字段，`sr.names` 与 `sr.fld_*`（9 个并行数组）在 `sr_intern`/`sr_ensure_fld_cap` 中按需倍增 `realloc`；③ 所有扩容/字段名 intern 失败走统一诊断出口 `diag::diag_error`，`register_struct` 回滚 `sr.fld_count`、释放临时缓冲且不递增 `st_count`，不产生越界写入或半成品结构体。TDD 红基线：C11 `limits` **7/7**，L2 **5/7**（`test_struct_many_fields` 期望 `1200/555/2400/4280/632/2141` 实测输出 `512/1024/1024/8970/576/3210`，`test_field_pool_growth` 期望 `6000/6000/4276/1819` 实测输出 `512/512/5996/3598`）；绿阶段双前端 `limits` 均 **7/7**，`bootstrap.ps1 -NoClean -Mode l2` 退出码 0、12 模块固定点一致，L2 全量 **512/554**（Failed 42，失败名集合与基线 42 条比对新增 0、消失 0），C11 `.\verify.ps1` **693/693**、`VERIFY OK`。OOM 分配失败路径未做真实物理内存耗尽实测，经代码审查确认临时指针判空与回滚。改动在工作区收口时状态为未提交——用户本轮未授权 commit）
- **关联**：`docs/06-low-level-design.md` §12、`TC-0162`、`TC-0163`

## BUG-065 — 跨仓确认：tatum ADR-0260 / TC-411 移除 --frontend/-a/--assemble，统一 --syntax

- **现象**：tatum 侧完成 CLI 与公开 C API 破坏性变更（移除 `--frontend`/`-a`/`--assemble`，统一为 `--syntax`；C API 改为 `TatumOptions.mode`/`TATUM_MODE_*`）。matum 为下游消费方，需确认调用层兼容。
- **位置**：全仓 grep；`bootstrap.ps1:212`、`bootstrap.sh:48`、`compiler/src/main.mtm` 多处；`src/platform/*`。
- **判定**：matum 仅以子进程调用 tatum，所有调用已使用 `--syntax=`；未检索到 `--frontend`/`-a`/`--assemble`/`TATUM_FRONTEND_*`/`TatumOptions`/`tatum.h` 引用。公开 C API 变更不影响 matum。验收建议 1/2/3 全部满足（grep 无命中；调用层兼容）。
- **状态**：`Fixed`（2026-12-25，确认记录；无代码改动）。
- **关联**：tatum ADR-0260 / TC-411；matum 交接单 `TATUM-TC411-unify-cli-dialects.md`（已处理并删除）。

### BUG-066 L2 `expr_agg_ref` 未识别模块限定枚举变体常量（`module::Enum::VARIANT`）

- **发现时间**：2026-12-26（NP-03 排查 L2 `allocator/test_alloc_layer_vec` 唯一非驱动层失败）
- **位置**：`compiler/src/codegen_x64.mtm` `expr_agg_ref` 的 `AST_FIELD` 分支
- **现象**：`Result::Err(core::AllocError::OUT_OF_MEMORY)` 在 L2 编译时报错 `enum variant 'Result::Err' payload type mismatch in argument 1`；不带模块前缀的 `AllocError::OUT_OF_MEMORY` 正常。原因是 `expr_agg_ref` 只处理 `base.kind == AST_IDENT` 的 `Enum::VARIANT`，未处理 `base.kind == AST_FIELD` 的 `module::Enum::VARIANT`。
- **判定**：L2 代码缺陷（既有）。
- **状态**：`Fixed`（2026-12-26，TC-0165：`expr_agg_ref` 补 `base.kind == AST_FIELD` 分支，核对枚举短名与变体名后返回 `AGG_ENUM_BASE() + ei`；L2 `allocator` **17/17 PASS**，L2 12 模块固定点一致，L2 全量 **513/554** Failed **41**（较基线 42 减少 `allocator/test_alloc_layer_vec` 且新增 0），C11 `verify.ps1` **693/693** `VERIFY OK`）。
- **关联**：`TC-0165`、`ADR-0034`、`ADR-0048`、`FR-34`

### BUG-067 L2 编译器（`l2_stage3.exe`）并发调用时存在临时文件路径竞态

- **发现时间**：2026-12-26T14:23:26+08:00
- **位置**：`compiler/src/main.mtm`（L2 自举驱动层；原记录误记为 `compiler/src/driver.mtm`；临时 `.asm`/`.obj` 路径与 `TMP`/`TEMP` 未按进程隔离）
- **现象**：`python tools/test.py --compiler bootstrap/l2_stage3.exe` 以默认 6 路并发运行时，偶发 `os_primitives/atomic_basic`（`error: tatum assemble failed / 系统找不到指定的路径`）和 `generics/test_generic_id`（exit=1）失败；单并发（`-j 1`）复验两套件均 100% 通过（`os_primitives` 24/24、`generics` 51/51）。
- **判定**：代码缺陷（L2 驱动层缺少与 C11 `win_masm.c` 同等的进程级临时目录隔离）。
- **修复**：`TC-0169` 在 `compiler/src/main.mtm` 新增 `.matum_masm_<pid>_<tick>` 隔离工作目录，覆盖 `TMP`/`TEMP`/`TMPDIR` 并在退出时恢复与尽力清理；`mode == 2` 内部过渡 `.asm`/`.obj` 全部写入隔离目录，`-S -c <asm>` 与 `--manifest` 模块 `.asm`/`.mtmi` 显式契约不变；`tools/verify.py` 移除 `-j 1` 规避，`tools/bootstrap.py` 固定点改为比对最终二进制 SHA-256。
- **实测证据**（2026-12-26）：新增 `tests/l2_tmp_isolation/` 改前 L2 **1/4**（3 条失败）、改后 C11 与 L2 均 **4/4 PASS**；`python tools/verify.py --bootstrap` **VERIFY OK**（C11 **729/729**，L2 12 模块二进制固定点一致，L2 默认 6 路 **541/541 PASS, 0 Failed**）；`python tools/test.py --compiler bootstrap/l2_stage3.exe -j 12` **541/541 PASS, 0 Failed**。
- **状态**：`Fixed`（2026-12-26，TC-0169）。
- **关联**：`TC-0169`、`ADR-0024`、`FR-34`

### BUG-068 L2 代码生成 `return` + `defer` 用 `push rax` 暂存返回值，破坏 Win64 栈对齐

- **发现时间**：2026-12-26T19:30:00+08:00（TC-0169 复盘中定位）
- **位置**：`compiler/src/codegen_x64.mtm` `AST_RETURN` 的 `cg.defer_count > 0` 分支（原 7916-7922 行）
- **现象**：L2 对带 `defer` 的 `return` 发射 `push rax`（128 位再 `push rdx`）→ `unwind_defers` → `pop rax`；单 `push` 让清理调用点 `rsp` 相对 Win64 ABI 偏移 8 字节（应 `call` 前 16 字节对齐、被调入口 `≡8 mod 16`）。清理函数内部调 Win32 API（如 `GetEnvironmentVariableA`/`FindFirstFileA`/`DeleteFileA`）访问对齐栈槽时触发访问冲突崩溃；TC-0169 中 `cleanup_tmp_work_dir` 挂在 `defer` 上即因此崩溃，当时以 `main` 拆 `driver_main` + 薄包装规避。
- **判定**：L2 代码生成缺陷（跨调用区间用 `push/pop` 暂存寄存器）。C11 在 IR 层把返回值落 SSA 栈槽，无此问题。
- **修复**：`TC-0170` 在 `CodegenCtx` 新增 `ret_save_slot`，首次需要时从 `cg.next_slot` 惰性分配 8 字节（128 位 16 字节）帧槽，`mov qword ptr [rbp - slot], rax`（128 位并 `[rbp - (slot - 8)]` 存 `rdx`）/ `unwind_defers` / 同址恢复 `rax`（与 `rdx`），删除四处 `push`/`pop`；`emit_func` 函数级初始化 `ret_save_slot = 0`。
- **实测证据**（2026-12-26）：新增 `tests/defer/stack_align.mtm`（`#[naked]` 内联汇编探针写回 `rsp & 15`，覆盖 i32 早退/末尾双 `return`、双 `defer` LIFO、i128 返回值、结构体 sret 五条路径）；改前 C11 **5/5 PASS**、L2 **4/5**（`stack_align` 探针读到 `0`，期望 `8`；i128 路径因双 `push` 恰 16 字节仍为 `8`），改后 C11 与 L2 均 **5/5 PASS**；`python tools/bootstrap.py --mode l2` 12 模块二进制固定点一致（SHA-256 `6F9EFC5E0725E0EE92246AA73DB410CE5893192072834A4299DA0D2EF1327FE7`）；L2 全量默认并发 **542/542 PASS, 0 Failed**。
- **状态**：`Fixed`（2026-12-26，TC-0170）。
- **关联**：`TC-0170`、`TC-0169`、`ADR-0024`、`FR-34`

### BUG-069 L2 代码生成以 `push` 暂存实参/操作数跨过嵌套调用，同样破坏栈对齐相位

- **发现时间**：2026-12-26T20:20:00+08:00（TC-0170 排查 BUG-068 时顺带确认）
- **位置**：`compiler/src/codegen_x64.mtm` 共 19 处「活值跨调用压在机器栈上」：`emit_expr` 的 `AST_CALL` 分支（sret 指针、方法接收者、普通实参、128 位实参、`ac<=4`/`ac>4` 实参搬运）、类构造 `AST_OBJ_NEW` 分支实参、`AST_ASSIGN` 分支（标量/浮点/i128/聚合拷贝/枚举构造）、枚举构造 5 处、`emit_volatile_call`、`emit_atomic_call`（store/fetch_add/exchange）、指针与整数算术 2 处
- **现象**：实参按序求值，已求值实参 `push rax` 留在栈上时再求下一个实参；若后者含函数调用，该调用点 `rsp` 已偏移 8 字节。探针复现：`add2(probe_v(address(pa)), probe_v(address(pb)))` 在 L2 上第一个探针读到 `8`、第二个读到 `0`（C11 两个均为 `8`，输出 `2 / 8 / 8` vs L2 `2 / 8 / 0`）。当前所有被调函数为自研无 SSE 对齐约束的 helper 或用户函数，故未表现为崩溃；调用 Win32 API/MSVC 编译代码时会与 BUG-068 同机理触发访问冲突。
- **判定**：L2 代码生成缺陷（既有，系统性的「跨调用不改变 `rsp`」约束缺失）。与 BUG-068 同族但范围更广（非 defer 专属），按任务卡范围约束只登记不在 TC-0170 顺手修。
- **修复**：`TC-0171` 在 `codegen_x64.mtm` 新增 `push_live_rax` / `push_live_rdx` 助手，把跨调用存活的压栈统一改为 **16 字节相位槽**（8 字节值 + 8 字节填充，填充置于值下方，故 `[rsp]` 读法与 `pop` 序列不变）；调用实参区由 8 字节/槽改为 16 字节/槽（槽 j 的值在 `[rsp + 16*(ac-1-j)]`），`ac<=4` 改为按偏移装载 `rcx/rdx/r8/r9` 后 `add rsp, 16*ac`；`ac>4` 栈参路径改为 `sub rsp, 32 + stack_area`（`stack_area = 8*(ac-4)` 向上取整到 16）后搬运栈参；其余 13 处 `push`/`pop` 配对补 `sub rsp, 8` / `add rsp, 8`（丢弃型改 `add rsp, 16`）。
- **实测证据**（2026-12-26）：新增 `tests/stack_phase/`（1 条，9 类路径探针：普通调用实参、>4 实参栈参路径、结构体字段赋值右值、`volatile_write` 值表达式、`atomic_store` 值表达式、指针算术右操作数、类构造实参、方法调用实参、sret 函数实参）；改前 C11 **1/1 PASS**、L2 **0/1**（9 条路径相位读到 `0`），改后双前端 **1/1 PASS**；`python tools/bootstrap.py --mode l2` 12 模块二进制固定点一致（SHA-256 `7BEC26A81344717917CC99B40DFE81352E49F98ED9B0B991022F933817CA441F`）；L2 全量 **543/543 PASS, 0 Failed**；C11 全量 **731/731 PASS, 0 Failed**；`python tools/verify.py --bootstrap` 退出码 0，`VERIFY OK`。
- **状态**：`Fixed`（2026-12-26，TC-0171）
- **关联**：`BUG-068`、`TC-0170`、`TC-0171`、`ADR-0024`、`FR-34`

### BUG-070 C11 manifest 多单元包路径下跨单元的 `#[panic_handler]` 对其它单元不可见

- **发现时间**：2026-12-27（TC-0172 落地 ADR-0051 时对照 L2 行为发现，实验复现）
- **位置**：`src/module.c` 的 `clone_extern_from_func`：为其它单元可见函数生成 extern 签名声明时只拷贝 `is_must_use` 与结构体名，不携带 `is_panic_handler`
- **现象**：manifest 包（`[[module]]` 多单元）里处理器定义在非入口单元（如 `hlib`）时，入口单元（`app`）的 `panic("pkg")` 识别不到处理器，静默回落到 hosted 默认行为（stderr `panic: pkg` + 退出码 101），而不是调用处理器。实验：`tests/multimod/pkg_ok` 同形的双模块包，C11 输出 `go` / `panic: pkg`（exit 101）；同一程序 L2（`bootstrap/l2_stage3.exe --manifest`）输出 `go` / `H` / `pkg`（exit 101，处理器被调用）。单文件 `import "x.mtm"` 路径不受影响（导入库模块的定义被内联进入口单元，见 `tests/panic/xmod_handler`）。
- **判定**：C11 前端缺陷（ADR-0051 决策 2「处理器可定义在任意模块」在 manifest 多单元路径未成立）；L2 因从源文件收集依赖单元符号而无此问题。`src/module.c` 不在 TC-0172 白名单，按任务卡范围约束只登记不在本卡顺手修。
- **建议修法**：`clone_extern_from_func` 同时增补 `ext->is_panic_handler = fn_decl->is_panic_handler;` 与 `ext->is_unsafe = fn_decl->is_unsafe;`。后者不可省（2026-12-27 开卡时核对代码更正，原建议只写了前者）：导入单元的 `resolve_panic_handler` 会对该 extern 克隆校验 `is_unsafe`，而 `ast_new_extern_decl` 不设置该位，只补前者会误报 `'#[panic_handler]' function must be declared 'unsafe function'`。`is_unsafe` 的读取点已核对：调用点只对内建做 `unsafe_depth` 校验，给克隆补该位不新增跨单元调用诊断。另在 `tests/panic/` 增加 manifest 多单元处理器的双前端 `run` 正例（期望输出处理器内容、退出码 101）。修复见 `TC-0173`。
- **状态**：`Fixed`（2026-12-27，TC-0173）
  - `clone_extern_from_func` 同时拷 `is_panic_handler` 与 `is_unsafe`；新增 `tests/panic/pkg_handler/`（manifest 双模块包，处理器在非入口单元）与自定义检查 `panic/pkg_handler`。
  - 实测：改前 C11 `tests/panic` 15/16（`panic/pkg_handler` 失败，实际输出 `go` / `panic: pkg`、退出码 101，回落到 hosted 默认行为）、L2 15/15；改后 C11 16/16、L2 15/15。L2 前端未改动。
- **关联**：`TC-0172`、`TC-0173`、`ADR-0051`、`FR-19`、`FR-30`

### BUG-071 C11 驱动在 `-o` 模式下把汇编产物写在输入源文件旁（测试套件目录累积被忽略的 `.asm`）

- **发现时间**：2026-12-27T01:21:58+08:00（TC-0172 收口清理 `tests/panic/` 时发现，对照实验复现）
- **位置**：`src/main.c` 单文件分支：`default_asm_file` 由 `derive_output_path(…, input_file, ".asm", …)` 从**输入路径**派生，`write_file(output_asm, asm_code)` 写入后不清理；manifest 包分支的 `out_dir` 则取自 `-o` 所在目录，两条分支口径不一
- **现象**：`matumc <src>.mtm -o <另一目录>\x.exe` 成功后，`<src>.asm` 留在**源文件旁**而不是输出目录（临时目录实测：输出目录只有 `good.exe`，源目录多出 `panic_default.asm`；编译失败时不留文件）。测试运行器对每条 `run` 用例都用 `-o <临时目录>\…` 编译，于是 C11 全量每跑一次就重写各套件目录下的 `.asm`：`python tools/test.py -c panic`（C11）后 `tests/panic/` 出现 3 个 `.asm`，同一命令换 `bootstrap/l2_stage3.exe`（L2）则不出现（TC-0169 后 L2 把中间产物写进输出目录下的隔离目录并清理）。发现时 `tests/` 下（不含 `_test_tmp/`）共 238 个 `.asm`，其中 4 个为入库的手写汇编，其余 234 个为被 `.gitignore` 忽略的生成物，合计约 99 MB（这 234 个已于 2026-12-27 按用户指示一次性删除；修复前每次 C11 全量会再生成）；`tools/` 下没有清理入口（`build.py --clean` 只清构建目录）。
- **判定**：**代码缺陷**（2026-12-27 更正：开卡时读到 ADR-0006「中性 / 后续义务」——汇编中间文件必须在任何退出路径清理）。C11 驱动的默认汇编路径由输入派生，`-o` 不改变它；产出可执行文件等非汇编目标时，该 `.asm` 是中间产物却从不清理；不是 TC-0172 引入。ADR-0006 所称「`tests/scripts/test_runner.ps1` 会兜底清扫」只覆盖运行器的工作目录（`Remove-StaleMasmDirs`），覆盖不到写在套件源目录里的这些文件。L2 驱动经 TC-0169 已满足该义务，故同一命令行在两个前端下留下的文件不同。现有 `tests/l2_tmp_isolation` 用例只断言输出目录，看不到本问题。
- **建议修法**：按 ADR-0052（`Accepted`，2026-12-27 用户批准）与 `TC-0174` 设计方案：非 `-S` 且无 `-c` 的产出模式把汇编文本交给平台层，写入其工作目录（`.matum_masm_<pid>_<tick>`）并在所有退出路径清理，带不带 `-o` 都一样；`-S` / `-S -c` / 显式 `-c` 与 `--manifest` 模块 `.asm` / `.mtmi` 契约不变。实现前须排查 `tests/outpath` 等对「默认汇编路径由输入派生」的依赖。
- **状态**：`Fixed`（2026-12-27，TC-0174）
  - 实现（ADR-0052 方案 A1）：`src/platform/platform.h` 新增 `PlatformBuildKind`（`EXE` / `OBJ` / `OBJ_WIN64` / `KEX` / `ROM_BIN`）与 `platform_build_from_asm`；Windows 侧 `masm_build_from_asm` 在输出目录的工作目录 `.matum_masm_<pid>_<tick>` 落 `unit_0.asm` 并复用 `remove_work_dir`，`rom8086_build_from_asm` 用输出旁的 `<out>.matum-<pid>-<tick>.asm` 并 `remove`，Linux `linux_build_from_asm` 沿用 `/tmp/matum_<pid>_0.s` 并 `unlink`；`src/main.c` 仅在 `asm_only && !output_asm` 时派生默认汇编路径，无显式汇编输出时四种产出改调 `platform_build_from_asm`。
  - 实测：`l2_tmp_isolation` 先红（C11 6/11，5 条新用例失败，源目录多出 `<名>.asm`）后绿（C11 11/11、L2 6/6）；C11 全量 754/754、L2 全量 560/560；一次 C11 全量前后 `tests/` 下（不含 `_test_tmp/`）`.asm` 183 → 183，新增 0、消失 0；手工探测 `--object-format=win64`、`--user-program`、显式 `-c` 与 `-o` 并给时 `keep.asm`/`keep.exe` 同时保留，链接失败（输出路径被目录占用）后工作目录已清空。
  - 连带：`tests/rom8086/test.py` 的 `compile_rom` 原依赖默认编译留下的 `<stem>.asm`，经用户批准改为显式 `-c <asm> -o <bin>`（既有断言全部保留），套件 16/16。
  - 附带发现 BUG-073（L2 驱动在 `-o` 模式下 `--target=x64-freestanding` / `--target=8086-rom` 仍把过渡 `.asm` 写在输入源旁），本卡禁止改 `compiler/src/**`，另记待开卡。
- **关联**：`TC-0174`、`TC-0169`、`BUG-067`、`BUG-073`、`BUG-001`、`ADR-0006`、`ADR-0052`、`FR-21`、`FR-26`

### BUG-072 `tests/compiler_pkg` 两处逐输入汇编哈希的固定点比对是空断言

- **发现时间**：2026-12-27T01:57:00+08:00（为 BUG-071 开卡排查「残留 `.asm` 的消费者」时发现）
- **位置**：`tests/compiler_pkg/test.ps1` 第 13 项 `compiler_pkg/self_compile_fixed_point`（约第 318～328 行）与第 17 项原生 `--manifest` 自举（约第 417～427 行）
- **现象**：两处都对 `"<exe>_<i>.asm"` 逐个取 `Get-FileHash`，比较 stage2 与 stage3。TC-0169 之后 L2 驱动把多输入模式的过渡汇编写进 `.matum_masm_<pid>_<tick>` 并在退出时清理，`build/_cp_stage2.exe_<i>.asm` 与 `_cp_stage3.exe_<i>.asm` 已不存在（全量后实测 0 个）；manifest 模式下模块汇编命名为 `<out_dir>/<module>.asm`（`compiler/src/main.mtm` 的 `mod_asm_path`），`_cp_man_s2.exe_<i>.asm` 同样不存在。文件缺失时 `Get-FileHash` 得 `$null`，PowerShell 实测 `($null -ne $null)` 为 `False`，循环永不报 mismatch，两项检查恒为 PASS——只剩编译与运行两步还能失败。
- **判定**：测试缺陷（断言被无意削弱，违背 `AGENTS.md` §5「断言必须校验具体值」）。真实的 12 模块固定点目前由 `tools/bootstrap.py --mode l2` 的二进制 SHA-256 比对守住（`verify.py --bootstrap`），覆盖面没有丢，但这两项的 PASS 有误导性。
- **建议修法**：改成与 TC-0169 一致的判据——比对 stage2 与 stage3 **可执行文件**的 SHA-256，并在取哈希前 `Test-Path`、取哈希后判非空，取不到具体值即失败。已开卡 `TC-0175`（`Confirmed`，2026-12-27 用户确认）；开卡时实测多输入路径下两份可执行文件 SHA-256 相同，判据可行。
- **状态**：`Fixed`（2026-12-27，TC-0175）
  - `tests/compiler_pkg/test.ps1` 新增 `Test-FixedPointExe`：先 `Test-Path` 两份可执行文件，缺失即失败；再取 SHA-256，任一为空即失败；两者不等即失败（失败消息带两份哈希）。两处检查（`self_compile_fixed_point` 与 `manifest_self_build`）改用该函数，删掉对已不存在 `<exe>_<i>.asm` 的哈希循环与对应清理循环；保留 stage3 编译并运行 `HelloWorld` 的步骤。
  - 失败注入（抽取脚本内真实函数执行）：同文件 → `Ok=true`（sha256 非空）；`build/matumc.exe` vs `bootstrap/l2_stage3.exe` → `Ok=false`（`fixed-point exe mismatch`）；缺失路径 → `Ok=false`（`fixed-point exe missing`）。
  - 绿：`python tools/test.py -c compiler_pkg` 20/20；`python tools/verify.py --bootstrap` `VERIFY OK`。
- **关联**：`TC-0175`、`TC-0169`、`BUG-067`、`BUG-071`、`ADR-0004`、`FR-23`

### BUG-073 L2 驱动在 `--target=x64-freestanding` / `--target=8086-rom` 的 `-o` 模式下仍把过渡汇编写在输入源文件旁

- **发现时间**：2026-12-27（TC-0174 核对 ADR-0052 决策 5「两个前端留下的文件一致」时实测）
- **位置**：`compiler/src/main.mtm:2390`（`target_8086` 分支）与 `:2409`（`g_target_freestanding` 分支）：`derive_ext_path(path_pool + in_offs[0], ".asm", ...)` 从输入源派生汇编路径，并直接交给 `compile_8086_rom` / freestanding 编译路径
- **现象**：L2 驱动（`bootstrap/l2_stage3.exe`）以 `-o <另一目录>\prog.obj`（或 `prog.bin`）编译 `--target=x64-freestanding` / `--target=8086-rom` 源文件后，源目录多出 `<名>.asm`（实测 `prog.asm` 落在输入源旁，输出目录只有最终产物）。C11 侧经 TC-0174 已在 `-o` 模式下不落盘，两个前端留下的文件不一致，亦与 ADR-0052 决策 5 不符。默认 hosted 编译（`compiler/src/*.mtm`）走 `g_tmp_work_dir`，不受影响。
- **判定**：L2 前端缺陷（中间汇编写入源目录且不清理）。`TC-0174` 白名单明确禁止改 `compiler/src/**`，按范围约束只登记不在该卡顺手修。
- **建议修法**：开新卡按 ADR-0052 决策 2，让 L2 驱动的 8086-rom 与 freestanding 分支把过渡汇编写入 `g_tmp_work_dir`（同 TC-0169 契约）并在任何退出路径清理；同步在 `tests/l2_tmp_isolation/test.py` 放开 L2 下的 `tmp_isolation/freestanding_no_asm_left`、`tmp_isolation/rom8086_no_asm_left`（或补 L2 专用用例）。
- **状态**：`Fixed`（2026-12-27，TC-0176）
  - `compiler/src/main.mtm`：`target_8086` 与 `g_target_freestanding` 在 `mode == 2 && clen == 0` 时调用 `ensure_tmp_work_dir(out_dir_ptr, out_dir_len)`，把过渡汇编路径构造到 `<g_tmp_work_dir>\rom8086.asm` / `<g_tmp_work_dir>\freestanding.asm`，由 `main()` 收尾的 `cleanup_tmp_work_dir` 在任何退出路径清理；freestanding 的工作目录创建提前到 `compile_one_unit_mod` 之前（原实现晚于过渡汇编落盘）。显式 `-c`（任意模式）与 `-S`（含默认派生）路径规则不变。
  - `tests/l2_tmp_isolation/test.py`：`freestanding_no_asm_left`、`rom8086_no_asm_left` 改为双前端共用，其余 3 条仍为 C11 专属并跳过。
  - 实测：红阶段 L2 **6/8**（两条失败：源目录出现 `prog.asm`）；绿阶段 C11 **11/11 PASS**、L2 **8/8 PASS**；`bootstrap.py --mode l2 --no-build` 固定点一致（`l2_stage2.exe == l2_stage3.exe` SHA-256 `48CEEBA479D4CA0445658336B61850DD1BAD92F7EF1DE1910EE3695DDD5563E3`）；手工探测 L2 `--target=x64-freestanding -c keep.asm -o prog.obj` 与 `--target=8086-rom -c keep86.asm -o prog.bin` 源目录不变、显式汇编保留；`verify.py --bootstrap` → `VERIFY OK`（C11 754/754、L2 562/562）。
- **关联**：`TC-0176`、`TC-0174`、`TC-0169`、`ADR-0052`、`FR-21`、`FR-26`

### BUG-074 `check_docs.py` 链接检查把行内代码中的示例误判为 Markdown 链接

- **发现时间**：2026-12-27T21:30:00+08:00（完善 CMake 文档时 `python3 tools/check_docs.py` 报错）
- **位置**：`tools/check_docs.py` 的 `check_links` / `check_index_coverage` / `check_zh_mirrors`（链接提取 `LINK_RE` 前仅过 `strip_fences`，未剔除行内代码）
- **现象**：`docs/design/special-syntax.md` 附录速查表行 ``| 泛型函数 | `[T]` | `fn f[T](...)` | ✅ |`` 触发 `check_docs.py` 报 `docs/design/special-syntax.md: 链接目标不存在 -> ...`；`fn f[T](...)` 是行内代码中的语法示例，不是 Markdown 链接。
- **判定**：**工具缺陷**（检查器误报，非文档错误）。文档原写法符合语法示例与本仓文档规范，不应修改文档迁就脚本。
- **根因**：链接检查在剔除围栏代码块（```）后直接对全文跑链接正则，没有区分行内代码跨度（反引号包裹），导致 `` `fn f[T](...)` `` 被匹配为 `[T](...)` 链接。
- **修复**：新增 `strip_inline_code()`，按反引号跨度（支持多反引号）掩码行内代码；`check_links`、`check_index_coverage`、`check_zh_mirrors` 三处链接扫描均改为 `strip_inline_code(strip_fences(...))`；`--selftest` 增加行内代码伪链接回归用例（合法文档写入 `` `fn f[T](...)` `` 与 `` `[x](not-a-link)` ``，断言 0 error）。`docs/design/special-syntax.md` 保持原写法（版本维持 0.1，相对 HEAD 无改动）。
- **验证**：`python3 tools/check_docs.py --selftest` → `SELFTEST OK：9/9 条规则均能捕获注入的错误，行内代码链接不误报，且最小合法仓库 0 error`；`python3 tools/check_docs.py` → `0 error / 0 warning`；`python3 tools/doc_version.py --check` → `0 error`。
- **流程说明**：该修复此前未经任务卡即提交（`7a0e8a7`），定级 L1（修复门禁实现误报，未放宽真实链接检查、未改门禁口径、自带回归用例）；按 `docs/process/task-card.md`「不得事后按实现回填授权」，不补伪造的事前卡，只在本台账与交接记录留痕；如需按最严口径视作门禁判定变化，应走 `change-control.md` §7 hotfix 补办流程（任务卡 + ADR 且标注补办）。
- **状态**：`Fixed`（提交 `7a0e8a7`）
- **关联**：`TC-0183`、`docs/design/special-syntax.md`、`tools/check_docs.py`

### BUG-075 `lower_field_access` 丢失结构体字段地址的 `struct_name`，SysV 下结构体字段按值传参按标量字节数拷贝

- **发现时间**：2026-12-27（TC-0187 / MAC-07 在 macOS 首跑全量时实测 `datatypes/test_struct_by_value` 失败）
- **位置**：`src/ir/irgen.c` 的 `lower_field_access`（`ft == TYPE_STRUCT` 分支）：`IrOperand addr = ir_new_temp(cx->fn, type_make_pointer(ft), NULL);`，结构体字段的地址临时量 `struct_name` 为空，随后 `lower_struct_base` 把它作为 `IR_ARG_STRUCT` 实参传给 `sysv_describe_value(TYPE_STRUCT, NULL, 1)`，`type_size_named(TYPE_STRUCT, NULL)` 回退到 `type_size(TYPE_STRUCT)`，实参尺寸/分类/拷贝退化为 4 字节。
- **现象**：macOS（SysV ABI）下 `tests/datatypes/test_struct_by_value.mtm` 的 `print(sum_point(box.p))` 输出 `12` 而非期望 `71`（`box.p.x=7, y=8, inner=56`）；生成汇编中该调用点 `sub rsp, 16` 且只做一次 `mov r10d, dword ptr [rax]` 拷贝 4 字节后即 `call sum_point`；`--ir` 中 `%t80 <- %t79 + 0` 对应的实参无结构体名。Win64 路径结构体按地址传参，不依赖调用方尺寸，故 Windows 基线 `datatypes` 一直通过而未暴露；Linux SysV 路径此前无常驻宿主实跑。
- **判定**：**代码缺陷**（IR 阶段语义信息丢失，跨平台潜在正确性缺陷）。建议修法：在 `lower_field_access` 对 `TYPE_STRUCT` 字段用 `struct_registry_field_struct_name(obj_struct, node->field_name)` 作为 `ir_new_temp` 的 `struct_name`；诊断与 SSA 路径不受影响。
- **修复**：`src/ir/irgen.c` 单行改动（`addr` 临时量按 `ft == TYPE_STRUCT` 携带字段结构体名）。该文件原在 TC-0187 白名单「明确禁止」清单内，2026-12-27 经用户确认扩白名单后修（记为 TC-0187 偏离项）。
- **验证**：修复后 `./build/debug/matumc -o /tmp/mprobe7/sbv tests/datatypes/test_struct_by_value.mtm && /tmp/mprobe7/sbv` 输出与期望逐行一致（`3 4 12 made41 3 3 12 4 7 71 42 4 32`，exit 0）；`datatypes` 套件 **46/46 FAIL→PASS**（C11 全量 **668 PASS / 79 FAIL / 747 例**）；临时强制 GAS 路径（验证后回滚）7 份样例 `-S` 与改前 `/tmp/mac07_before/` 逐字节一致。
- **状态**：`Fixed`（2026-12-27，TC-0187）
- **关联**：`TC-0187`、`FR-20`、`ADR-0054`、`src/ir/irgen.c`、`tests/datatypes/test_struct_by_value.mtm`

### BUG-076 `defer/stack_align` 与 `stack_phase` 的 `#[naked]` 栈相位探针写死 Win64 首参寄存器 `rcx`，SysV 宿主访问野地址崩溃

- **发现时间**：2026-12-27（TC-0187 / MAC-07 macOS 全量实测）
- **位置**：`tests/defer/stack_align.mtm`、`tests/stack_phase/stack_phase.mtm` 的 `probe_rsp(slot: pointer(i32))`：`mov rax, rsp; and eax, 15; mov dword [rcx], eax; ret`；期望值注释与断言按 Win64 ABI 编写（首参在 `rcx`，要求调用前 16 字节对齐）。
- **现象**：macOS（SysV ABI，首参在 `rdi`）下 `defer/stack_align` SIGSEGV（`exit=-11`）、`stack_phase/stack_phase` SIGBUS（`exit=-10`）——`rcx` 非指针参数寄存器的值被当作地址写入。把两份探针的 `[rcx]` 临时改为 `[rdi]` 后：`stack_phase` 输出与 `tests/stack_phase/test.py` 期望逐值一致（`2 8 8 16 8 8 8 1 8 1 8 1 8 42 8 1 8 6 8 1 2 8`，exit 0），`defer/stack_align` 输出与 `tests/defer/test.py` 期望逐值一致（`11 8 22 8 5000000000 8 8 1 8 21 42 8`，exit 0），说明后端栈相位/对齐行为本身正确，缺陷在夹具的 ABI 写死。
- **判定**：**测试夹具缺陷**（夹具平台化/ABI 感知范围，MAC-03/04）。不属 `TC-0187` 白名单（只允许改 `tests/modules/test.py`），按红线 4 记账不顺手改。
- **建议修法**：在夹具平台化切片中让探针按宿主 ABI 选首参寄存器（Win64 `rcx` / SysV `rdi`）或按宿主提供等价探针，保持断言强度不变、不加 skip。
- **状态**：`Fixed`（TC-0193 / MAC-04b：`tests/defer/test.py`、`tests/stack_phase/test.py` 按 `arg_regs_int[0]` 生成替换探针寄存器的同文副本运行，夹具原文保留 Win64 形态；macOS `defer` 5/5、`stack_phase` 1/1，2026-12-28）
- **关联**：`TC-0187`、`TC-0170`、`TC-0171`、`BUG-068`、`BUG-069`、`tests/defer/test.py`、`tests/stack_phase/test.py`

### BUG-077 POSIX 侧剩余 Win32 兼容垫片仍为空桩（`FindFirstFileA` 等 7 个符号）

- **发现时间**：2026-12-28T02:10:00+08:00（TC-0188 / MAC-08 补齐环境/进程/目录垫片后核对 `compiler/src/*.mtm` 全部 `extern function` 与两端 trailer）
- **位置**：`src/backend/backend_gas.c` 的 Linux `gas_file_trailer` 与 Darwin `darwin_file_trailer` 末尾垫片区：`FindFirstFileA` 返回 `-1`；`FindNextFileA`/`FindClose`/`CreatePipe`/`SetHandleInformation`/`TerminateProcess`/`CopyFileA` 返回 `0`
- **现象**：`compiler/src/main.mtm` 的 `cleanup_tmp_work_dir` 依赖 `FindFirstFileA`/`FindNextFileA`/`DeleteFileA`/`RemoveDirectoryA` 遍历删除临时目录内容；POSIX 下 `FindFirstFileA` 恒返回 `-1`，清理循环无法枚举目录内文件，只能重试若干次后退出（`TC-0188` 实测 `matumc --manifest compiler/matum.toml` 仍能构建并运行 `HelloWorld`，但临时目录清理不完整）；依赖目录枚举（`FindFirstFileA/FindNextFileA/FindClose`）或管道（`CreatePipe`/`SetHandleInformation`）的 Win32 API 调用方在 macOS/Linux 行为缺失；`CopyFileA`/`TerminateProcess` 恒返回 0。
- **判定**：实现缺口（超出 `TC-0188`「编译→运行」最小闭包的垫片，任务卡明确留待后续切片并登记）；`TC-0188` 白名单与「逐符号补并各补 1 条断言」策略下不在本卡顺手扩展，按红线 4 记账。
- **建议修法**：按符号逐个补最小语义并各补 1 条断言（沿用 `shim_env_roundtrip` 的临时 `.mtm` 编译运行模式）：`FindFirstFileA/FindNextFileA/FindClose` 需在 Darwin `getdirentries64`/`open` 或 `fdopendir` 语义与 `WIN32_FIND_DATAA` 布局间做映射；`CreatePipe`/`SetHandleInformation` 用 `pipe(2)`（Darwin/Linux raw syscall 号分别核对 SDK `sys/syscall.h` 与 Linux x86_64 表）或用户态缓冲实现；`TerminateProcess` 用 `kill`；`CopyFileA` 用读写循环 + `unlink`/`chmod`。
- **状态**：`Fixed`（2026-12-28，TC-0208）——C11 双端 trailer 与 L2 Darwin `emit_darwin_win64_shims` 共 7 个符号按 Win32 语义补齐：目录枚举（16 槽 `WIN32_FIND_DATAA` 320 字节，`getdirentries64`/`getdents64` + 1024 缓冲）、`pipe`、`fcntl(FD_CLOEXEC)`、`kill`、4096 字节分块拷贝；`tests/compiler_pkg` 新增 4 条探针（`shim_find_file_enum`/`shim_pipe_handle_info`/`shim_copy_file`/`shim_terminate_process`），红→绿（改前 4 条 FAIL，改后 `compiler_pkg` 26/26）；Linux 侧仅代码审查未实跑（见 RISK-29）。
- **关联**：`TC-0188`、`TC-0208`、`RISK-29`、`compiler/src/main.mtm`、`src/backend/backend_gas.c`

### BUG-078 `src/main.c` 路径上限诊断把 `int` 实参传给 `%zu`，64 位 SysV 下限值输出垃圾数字

- **发现时间**：2026-12-28（TC-0189 / MAC-09 复现 `outpath` 失败时实测）
- **位置**：`src/main.c` 四处路径上限诊断（`check_unit_artifact_path`、库路径、runtime 路径，约第 106/431/845/853 行）：`diag_error(..., "%zu bytes, limit %zu bytes", ..., MAIN_PATH_MAX - 1)`
- **现象**：`matumc --manifest tests/multimod/pkg_ok/matum.toml -c <2039 个 d>/out.asm -o build/_outpath_dummy.exe` 实际输出 `-c: error: interface file path is too long (2048 bytes, limit 140728898422783 bytes)`；`-o <2039 个 e>/out.exe` 同为 `limit 140728898422783 bytes`（macOS x86_64 SysV 变参按 8 字节读取 `int` 实参，高位为垃圾；Windows 上同位置高位恰为 0，未暴露）。
- **判定**：**代码缺陷**（变参类型不匹配，未定义行为）。修法：四处实参改 `(size_t)(MAIN_PATH_MAX - 1)`，不改文案与判定逻辑。
- **验证**：修复后 `-c`/`-o` 两条实测均输出 `limit 2047 bytes`；`tests/outpath` **16/16 PASS**（含新增 2 条边界断言）。
- **状态**：`Fixed`（2026-12-28，TC-0189）
- **关联**：`TC-0189`、`src/main.c`、`tests/outpath/test.py`、`NFR-05`

### BUG-079 `inline_asm.c` 在 Tatum 目标下按 GAS 写法渲染 `[rip + sym]`/裸 `lea sym`，且未映射 `matum_g_` 前缀

- **发现时间**：2026-12-28（TC-0189 / MAC-09 在 macOS 实测 `asm` 10/12）
- **位置**：`src/backend/inline_asm.c` 的 `format_operand()`、`parse_statement()` 渲染循环、符号文本输出
- **现象**：Tatum 目标（`CODEGEN_GAS`/`CODEGEN_DARWIN`）下 `tests/asm/inline_asm.s` 汇编报 20×`error[AS012]: undefined symbol 'rip'`；`tests/asm/inline_asm_features.s` 报 `error[AS103]: operand 2 of 'lea' must be a memory operand`；手工改 `[rel matum_g_value]` 后又报 `error[AS012]: undefined symbol 'matum_g_value'`（POSIX 后端全局标签实际为 `value`，`gas_mangle_global` 为恒等映射）。Windows MASM 路径不触发。
- **判定**：**代码缺陷**（跨平台方言渲染与符号名映射）。修法：Tatum 目标内存操作数渲染 `<size> [rel <sym>]`（不写 `ptr`），`lea` 第 2 操作数为符号时渲染 `[rel <sym>]`，符号文本经 `map_tatum_symbols` 剥离 `matum_g_` 前缀；MASM/NASM16 分支不变。
- **验证**：`asm` 10/12 → **12/12 PASS**；连续两次编译 `tests/asm/inline_asm.mtm` 产物 sha256 均 `45cc2df034edf083bc818eac419c7862129f9fb26694b7107543f3e248ddd11a`（`cmp` 一致）。
- **状态**：`Fixed`（2026-12-28，TC-0189）
- **关联**：`TC-0189`、`src/backend/inline_asm.c`、`ADR-0013`、`FR-15`、`FR-20`

### BUG-080 后端生成代码自身 5 处 `[rel sym], imm` 在 Tatum Mach-O 下受 PC32 addend 缺陷影响（写偏 tail 字节）

- **发现时间**：2026-12-28T02:25:00+08:00（TC-0189 为内联汇编 `add dword [rel value], 1` 写偏定位 tatum Mach-O 目标文件缺陷后，复查后端自身生成文本）
- **位置**：`src/backend/inline_asm.c`（内联汇编写偏源头由本卡规避）；后端生成文本（`-S` 产物，约第 18704/18706/19262/19278/19293 行）：`cmp byte [rel __matum_cmdline_init], 0`、`mov byte [rel __matum_cmdline_init], 1`、3 处 `mov dword [rel __matum_last_error], 0`（`DeleteFileA`/`CreateDirectoryA`/`RemoveDirectoryA` 成功路径）
- **现象**：tatum `macho64` 目标文件写 PC32 重定位时未回写节字节 addend（`tatum/src/lang_asm_mem_encode.c:409` 计算 `field - 4 - tail`，`tatum/src/lang_obj_macho.c` 不回写，`tatum/src/link/link_macho.c` 读取后只 `addend -= 4`），所以任何 RIP 相对内存操作数带尾随立即数的指令在链接后都偏移 `tail` 字节执行。内联汇编 `add dword [rel value], 1` 实测值 1234→1490（应为 1235，写到 `value+1`）；本卡已对 `asm {}` 的 `mem_sym + imm` 两操作数形态用 `push r11 / lea r11, [rel sym] / op [r11], imm / pop r11` 规避（`tests/asm` 12/12），但后端自身这 5 处不在 `inline_asm.c` 渲染路径内，无法由本卡规避。潜在后果：`__matum_last_error` 清零写到 `__matum_last_error+4` 即 `__matum_env_n` 低 32 位（若环境覆写表已使用则计数被清零）；`__matum_cmdline_init` 的写 1 落在 `__matum_cmdline[0]`（首调后被 cmdline 内容覆盖，二调非零恰好跳过初始化，目前表现为「碰巧可用」）。
- **判定**：**上游工具链缺陷**（tatum Mach-O 目标文件 addend 处理）+ matum 侧受影响面记账。已按红线 11 向 `tatum/.ai/inbox/MATUM-TC0189-tatum-macho-pc32-addend-tail.md` 提交五段式交接单（含指令表、源码位置、两种修法与验收建议）；tatum 修复并回执后 matum 应移除 `inline_asm.c` 的 `push r11` 规避并复核本 5 处。
- **状态**：`Fixed`（2026-12-28，tatum `e96740f0` / `TC-472` / `BUG-075` 修复 PC32 addend 回写，回执 `.ai/inbox/TATUM-TC472-receipt-macho-pc32-addend-tail.md`；TC-0204 复验并移除 r11 规避）
- **复核记录（TC-0204，2026-12-28）**：① tatum 本地二进制运行 `macho64_pc32_tail4_add` 夹具退出码 `114`（= `(1234+100000)&0xFF`，与回执 §4 一致），确认 PC32 尾随立即数重定位已正确；② 移除 `src/backend/inline_asm.c` 的 `push r11/lea r11/[r11]/pop r11` 规避与 `compiler/src/codegen_x64.mtm` 的同类 Darwin 内联汇编规避：C11 `-S` 现输出 `add dword [rel value], 1`（全文 0 处 `push r11`），L2 `-S` 输出 `add dword [value], 1`（Tatum 默认 RIP 相对）；`tests/asm` 双前端各 **13/13**（12 既有 + 新增形态检查 `asm/inline_asm_direct_rel_imm`，`1234\n1235`）；③ 后端自身 5 处（`cmp/mov byte [rel __matum_cmdline_init], …`、3 处 `mov dword [rel __matum_last_error], 0`）随 tatum 修复不再写偏；新增 `compiler_pkg/shim_last_error_clear_keeps_env` 探针（设 env → `DeleteFileA` 失败置 last error → `CreateDirectoryA` 成功清 last error → 断言 POSIX `GetLastError()==0` 且 env 仍可读，防止写偏清零 `__matum_env_n`）；`tests/compiler_pkg` C11 **22/22**、L2 随 `verify.py --bootstrap` 复验；④ `python3 tools/bootstrap.py --mode l2` 两次固定点一致（新 SHA-256 `B4B563E015306303ACC1FA33A66A5B50EA421BAFBC979A1A5CFC312293E78546`）。`RISK-30` 标关闭；`src/backend/inline_asm.c` 注释保留 tatum 修复提交号引用。
- **关联**：`TC-0189`、`TC-0204`、`RISK-30`、`src/backend/backend_gas.c`、`src/backend/inline_asm.c`、`tatum` `e96740f0`（`TC-472` / `BUG-075`）、`.ai/inbox/TATUM-TC472-receipt-macho-pc32-addend-tail.md`

### BUG-081 `tests/freestanding/test.py` 的 `naked_and_port_io` 夹具在 `asm {}` 内用 MASM 十六进制后缀 `20h`，Tatum 目标报 `LX003`

- **发现时间**：2026-12-28T02:40:00+08:00（TC-0189 修完 `rip`/`lea` 后复跑 `freestanding` 仍 20/28，手工复现 `naked_and_port_io` 得 `exit=1`）
- **位置**：`tests/freestanding/test.py` 第 5 项 `naked_and_port_io` 夹具（约第 168 行）：`asm { mov dx, 20h; mov al, 20h; out dx, al }`
- **现象**：`matumc --target=x64-freestanding -c /tmp/fs/naked.asm -o /tmp/fs/naked.obj /tmp/fs/naked.mtm` 在 macOS 报 `/tmp/fs/naked.asm:14:13: merror[LX003]: invalid numeric literal`、`:15:13: error[LX003]: invalid numeric literal`（首条为宏内重复输出），`error: freestanding assembly failed`，exit 1。生成的 `.asm` 为 `mov dx, 20h`、`mov al, 20h`（`OP_IMM` 文本原样透传）。
- **判定**：**测试夹具缺陷**（夹具按 Windows MASM 字面量书写，而 `ADR-0013` §1 规定立即数子集为 `123`/`0x1F`/`-1`「与 tatum 数字字面量一致」，Tatum 手册 §3.5 明确不支持 `12h` 后缀；Windows MASM 接受 `20h` 故 Windows 基线通过）。不属 `TC-0189` 白名单，按红线 4 记账不顺手改；修法归夹具平台化切片（改 `0x20` 或用目标条件字面量，保持断言强度不变；`src/backend/inline_asm.c` 不扩张 ADR-0013 立即数语法）。
- **状态**：`Fixed`（TC-0192 / MAC-04：夹具 `20h`→十进制 `32`，两方言同值；`freestanding` 28/28、全量 721/36 实测通过，2026-12-28）
- **关联**：`TC-0189`、`ADR-0013`、`tests/freestanding/test.py`、`FR-15`、`MAC-03`/`MAC-04`

### BUG-082 `docs/09-operations.md` §5、`docs/04-tech-selection.md` §5 与 `docs/plan/roadmap.md` T-10 仍写「无远端/无 CI」，与既有远端和 CI 冲突

- **发现时间**：2026-12-28T16:22:10+0800（TC-0198 / MAC-13 开卡核对 CI 现状时发现）
- **位置**：`docs/09-operations.md` §5「当前无远端仓库、无 CI、无安装包」「启用 CI 的触发条件（满足任一即需新增 ADR）」、§2 平台表 macOS 行；`docs/04-tech-selection.md` §5「CI 服务与远端（GitHub Actions 等）」行；`docs/plan/roadmap.md` T-10 行。
- **现象**：`origin` 为 `https://github.com/hexminds/matum`，`.github/workflows/ci.yml` 已由 `9053079` 落地（`docs-and-governance` + `build-windows` + `build-linux`），但上述受控文档仍声明无远端、无 CI，且 T-10 指向已过时的「启用 CI 需新增 ADR」触发条件；§2 平台表仍写「夹具平台化与 L2 固定点尚未打通」，与 MAC-11/MAC-12 已收口不符。
- **判定**：**文档过时**（按 `AGENTS.md` §12 判定：对照 ADR-0054 决策 7/8、既有 CI 配置与测试断言，无代码违反不变量；CI 增加 macOS job 已由 Accepted 的 ADR-0054 决策 7 授权，无需为既有 CI 补开 ADR）。修法：按 L0/L1 直接修文档并各 +0.1，不扩大代码范围。
- **状态**：`Fixed`（TC-0198 / MAC-13：同步 `04-tech-selection.md` 0.9、`06-low-level-design.md` 0.65、`09-operations.md` 0.26、`07-traceability.md` 0.99、`plan/status.md` 0.183、`plan/roadmap.md` 0.66；2026-12-28）
- **关联**：`TC-0198`、`ADR-0054`、`T-10`、`docs/09-operations.md` §2/§5、`docs/04-tech-selection.md` §5、`.github/workflows/ci.yml`

### BUG-083 macOS 上 L2 编译器全量复验存在 60 条 L2 宿主缺口，`verify.py --bootstrap` 未达 `VERIFY OK`

- **发现时间**：2026-12-28T17:13:56+0800（TC-0199 / MAC-14 收口复验基线实测；与 MAC-11 登记的 539/60 失败数一致，新增 3 例为 MAC-12 `hosted_smoke` 3/3 全通过）
- **位置**：`bootstrap/l2_s3/l2_stage3` 作为编译器执行 `python3 tools/verify.py --bootstrap` 的「L2 编译器全量复验（0 Failed 门禁）」阶段（C11 全量 760/0 与 L2 12 模块固定点均通过）
- **现象**：`python3 tools/verify.py --bootstrap` → `VERIFY FAILED：L2 编译器全量复验失败`（602 例 542 PASS / 60 FAIL）。逐条清单（按套件，合计 60）：
  - `abi` 8：`export_name/global`、`section/data_init`、`section/bss`、`section/dotted_data_init`、`section/dotted_bss`、`section/dotted_num_segment`、`err/address_nondefault_abi`、`err/cast_nondefault_abi`
  - `asm` 1：`test_inline_asm`
  - `checksum` 4：`tree`、`single`、`hidden_only`、`symlink`
  - `compiler_pkg` 1：`shim_env_roundtrip`
  - `defer` 1：`stack_align`
  - `extern_let` 6：`scalar_rw_widths`、`address_and_linker_sym`、`array_and_struct_ref`、`unreferenced_no_extern`、`export_public_prefix`、`s2_immut_and_linker_symbol`
  - `fetch` 5：`checksum_mismatch`、`path`、`two_deps`、`lock_ok`、`lock_missing`
  - `freestanding` 2：`tatum_coff64_obj`、`naked_and_port_io`
  - `git` 7：`clone`、`cached`、`lock_ok`、`lock_missing`、`checksum_mismatch`、`short_rev`、`core_config_override`
  - `l2_tmp_isolation` 3：`manifest_mtmi_contract_preserved`、`freestanding_no_asm_left`、`rom8086_no_asm_left`
  - `multimod` 1：`mtmi_emit`
  - `os_primitives` 2：`ir_volatile_flag`、`ir_atomic_markers`
  - `registry` 8：`checksum_mismatch`、`fetch`、`star_locked`、`lock_ok`、`cached`、`root_cli`、`root_env`、`root_config`
  - `rom8086` 9：`emit_loop`、`s2_tables`、`s2_arith`、`s3_ram`、`s3b_seg`、`s3c_interrupt`、`image`、`reject_data_budget`、`data_budget_boundary`
  - `stack_phase` 1：`stack_phase`
  - `x64_os` 1：`build_image`
- **判定**：**L2 编译器自身宿主能力缺口**（非 C11 前端回归，非测试断言写错）。按根因分四类：① L2 包管理/工具链 Windows 路径与命令（`cmd`、反斜杠、`.exe`）27 条（checksum 4、fetch 5、git 7、registry 8、l2_tmp_isolation 3）；② L2 沿用 Win64 MASM 代码生成模型（`PUBLIC`/`EXTERN`、section/export_name 属性、freestanding/rom8086/x64_os 目标命令）27 条（abi 8、extern_let 6、freestanding 2、rom8086 9、x64_os 1、multimod 1）；③ L2 垫片/运行时与 IR 标记差异 5 条（compiler_pkg 1、defer 1、stack_phase 1、os_primitives 2）；④ L2 内联汇编实现差异 1 条（asm 1）。按 `AGENTS.md` 红线 2 禁止以 skip/改期望换绿；用户已裁定路线 A（保持 ADR-0054 决策 6 与 `verify.py` 门禁不变，另开 L2/L3 清零卡逐条修复）。
- **状态**：`Fixed`（2026-12-28，TC-0201 清零全部 60 条宿主缺口；`python3 tools/verify.py --bootstrap` 达 `VERIFY OK`，MAC-14 终态达成）
- **转绿记录（TC-0200，2026-12-28）**：第一类 27 条逐条转绿——`checksum` 4（`tree`/`single`/`hidden_only`/`symlink`）、`fetch` 5、`git` 7、`registry` 8、`l2_tmp_isolation` 3（`manifest_mtmi_contract_preserved`/`freestanding_no_asm_left`/`rom8086_no_asm_left`）；5 套件单独复验 **44 PASS / 0 FAIL**（基线 17/27）。实现：`compiler/src/codegen_x64.mtm` 补齐 Darwin `FindFirstFileA`/`FindNextFileA`/`FindClose`（`opendir`/`readdir`/`lstat(0x2000152)`，不跟随符号链接）、`CopyFileA`（`open/read/write/close`）、`CreatePipe`（`pipe(42)`）与 `CreateProcessA` 的 `_posix_spawn_file_actions_*` 管道连接；`compiler/src/main.mtm` 新增 `g_host_darwin` 并按宿主选择路径分隔符/汇编后缀 `.s`/freestanding 命令；`compiler/src/backend_8086.mtm` 的 `b86_run_nasm` 去 `cmd /c`。同批宿主路径与命令修正还使 `abi` 8、`extern_let` 6、`freestanding` 2、`multimod` 1、`rom8086` 9 转绿；`python3 tools/verify.py --bootstrap` → C11 760/0、L2 固定点 OK、L2 全量复验 **587 PASS / 15 FAIL**（余 `abi` 8、`os_primitives` 2、`asm` 1、`compiler_pkg` 1、`defer` 1、`stack_phase` 1、`x64_os` 1）。
- **转绿记录（TC-0201，2026-12-28）**：余 15 条（第二～四类）逐条转绿——`abi` 8（`export_name/global`、`section/data_init`、`section/bss`、`section/dotted_data_init`、`section/dotted_bss`、`section/dotted_num_segment`、`err/address_nondefault_abi`、`err/cast_nondefault_abi`）、`os_primitives` 2、`asm` 1（`test_inline_asm`）、`compiler_pkg` 1（`shim_env_roundtrip`）、`defer` 1（`stack_align`）、`stack_phase` 1、`x64_os` 1（`build_image`）；7 套件单独复验 **119 PASS / 0 FAIL**（基线 99/15）。实现：`compiler/src/codegen_x64.mtm` 的 Darwin 数据标签独占行与 `nobits` 节 `resb`、显式 `extern "win64"/"efiapi"` 非默认 ABI 诊断、内联汇编 `[sym],imm` 的 r11 间接、`__mtm_denv_*` 环境覆写表（`__mtm_denv_n`/`__mtm_denv_names`/`__mtm_denv_vals`，`SetEnvironmentVariableA`/`GetEnvironmentVariableA`/`CreateProcessA` 合并 envp）；`compiler/src/main.mtm` 新增 `--object-format=win64` 供 Darwin freestanding 产 COFF64；`tests/abi/test.py`、`tests/os_primitives/test.py`、`tests/defer/test.py`、`tests/stack_phase/test.py` 按编译器前端平台化判定（L2 固定 Win64）。收口：两次 `python3 tools/bootstrap.py --mode l2` 最终 Mach-O SHA-256 均为 `98781A6509AD7AEF6905B249695814DF7A016FFCA983EFD2FAA73B13E63EE17C`；`python3 tools/verify.py --bootstrap` → C11 760/0、L2 固定点 OK、L2 全量复验 **607 PASS / 0 FAIL** → **`VERIFY OK`**。
- **关联**：`TC-0199`、`TC-0200`、`TC-0201`、`ADR-0054` 决策 6、`docs/plan/macos-hosted-target-plan.md` §6、`docs/plan/status.md`、`compiler/src/`、`tools/verify.py`


### BUG-084 Windows 基线 `compiler_pkg/self_compile_fixed_point` 与 `compiler_pkg/manifest_self_build` 失败

- **发现时间**：2026-12-28T20:44:00+08:00（TC-0202 在 Windows 跑 `python tools/verify.py` 全量 813 例得 811 PASS / 2 FAIL）
- **位置**：`tests/compiler_pkg/test.py`（`self_compile_fixed_point`、`manifest_self_build`）；根因在 `compiler/src/codegen_x64.mtm` 的 `emit_expr` `AST_CAST` 分支
- **现象**：Windows 上 L2 自编译 Stage2 运行 `compiler_pkg/self_compile_fixed_point` 时以 `system: error[LK019]: cannot find dynamic library` 失败；`manifest_self_build` 同。探针对比 C11 与 L2：`cast(i32, u32)`、`cast(u32, i32)`、`cast(i32, u64)`、`cast(u32, i64)`、`cast(i32, f64)`、`cast(u16, i32)` 等均与 C11 不一致（L2 保留源宽度扩展或不转换）。
- **根因**：L2 前端 `AST_CAST` 分支只处理 128 位转换，普通 `cast(T, x)` 不按目标类型归一化 `rax`。`compiler/src/main.mtm` 的 `host_is_darwin()` 使用 `cast(i32, GetFileAttributesA(...)) != -1`，L2 自编译产物把 `0xFFFFFFFF` 零扩展成 `4294967295`，误判为 macOS 宿主并走 `-l system` 链接。
- **修复**：`compiler/src/codegen_x64.mtm` 的 `AST_CAST` 分支补齐整数/浮点转换（对齐 C11 `emit_integer_cast_conversion` / `emit_float_to_integer_cast`），并跳过整数字面量源的 64 位符号扩展（`enum_arg_is_int_lit`，字面量已由 `emit_expr` 装入完整 64 位 `rax`，避免截断 `cast(u64, 9223372036854775807)` 等）；新增 `tests/datatypes/integer/test_cast_widths.mtm`（19 行输出，C11/L2 逐项一致）。
- **状态**：`Fixed`（2026-12-28，TC-0205；`compiler_pkg` 22/22 PASS；T3 819/819 PASS；L2 固定点 `D9E5D19837310FD67661C93A9782DA66B3BBE6F967432E2560EC2632701D1CF7`）
- **关联**：`TC-0205`、`TC-0202`、`TC-0196`、`TC-0194`、`tests/datatypes/integer/test_cast_widths.mtm`

### BUG-086 `asm/inline_asm_direct_rel_imm` 在 Windows + L2 下期望形态写成 C11 的 `[matum_g_value]`

- **发现时间**：2026-12-28（TC-0205 在 Windows 跑 L2 全量复验：624 PASS / 1 FAIL）
- **位置**：`tests/asm/test.py` 的 `_check_direct_rel_imm`
- **现象**：Windows 上 L2 编译器 `-S` 输出 `add dword ptr [value], 1`（L2 转换器直接输出原符号名），测试在 MASM 方言下固定期望 C11 形态 `add dword ptr [matum_g_value], 1`，导致 L2 全量唯一失败。
- **修复**：`_check_direct_rel_imm` 按编译器名 `l2_stage*` 区分前端：MASM 下 L2 期望 `add dword ptr [value], 1`、C11 保持 `add dword ptr [matum_g_value], 1`；Tatum 方言下 L2 期望 `add dword [value], 1`、C11 保持 `add dword [rel value], 1`（TC-0206）。
- **状态**：`Fixed`（2026-12-28，TC-0206；`asm` 双前端各 13/13 PASS）
- **关联**：`TC-0206`、`TC-0204`、`tests/asm/test.py`

### BUG-087 C11 的 `print(i32)` 打印 `i32` 最小值 `-2147483648` 输出 `-8`

- **发现时间**：2026-12-28（TC-0205 对比双前端 `cast` 探针时实测）
- **位置**：C11 前端 `print` 重载 / prelude 的 `print_int` 路径（`matum_fn_print__ov0` → `matum_fn_print_int`）
- **现象**：`let x: i32 = cast(i32, 2147483648u32); print(x);` C11 输出 `-8`（`x == -2147483648` 为 `1`，`cast(i64, x)` 输出 `-2147483648`）；L2 输出 `-2147483648`。`print(-2147483648)` 字面量路径正常。
- **判定**：C11 打印路径对 `INT_MIN` 的 `neg` 溢出/循环条件缺陷，与 `cast` 语义无关；本卡不扩大范围，登记待修。
- **状态**：`Fixed`（2026-12-29，TC-0232：`src/lib/stdio.mtm` 将 `print_int` 提升到 `i64` 后委托 `print_i64`，消除 `INT_MIN` 取负溢出；新增双前端 `datatypes/test_print_int_min` 用例）
- **关联**：`TC-0205`、`TC-0232`、`tests/datatypes/integer/test_cast_widths.mtm`、`tests/datatypes/integer/test_print_int_min.mtm`

### BUG-088 L2 前端接受 `cast(f64, int)`，C11 前端报 `cast target must be a pointer, function, or integer type`

- **发现时间**：2026-12-28（TC-0205 对比双前端 `cast` 探针时实测）
- **位置**：L2 前端 `compiler/src/codegen_x64.mtm` / 解析与类型检查路径；C11 侧 `src/ast.c` / `src/ir/irgen.c`
- **现象**：`let f: f64 = cast(f64, x);`（`x: i32`）C11 以 exit 1 报上述诊断；L2 无诊断并生成产物（数值按未转换的整数位模式解释）。
- **判定**：双前端诊断一致性缺口；本卡只对齐已允许的 `cast` 转换语义，不扩大诊断范围，登记待修。
- **状态**：`Fixed`（2026-12-29，TC-0232：`compiler/src/codegen_x64.mtm` 的 `AST_CAST` 发射入口校验目标类型 tag，仅允许 pointer/function/integer，否则报与 C11 逐字一致的 `cast target must be a pointer, function, or integer type`；新增双前端 `datatypes/err_cast_to_f64` 编译错误用例）
- **关联**：`TC-0205`、`TC-0232`、`compiler/src/codegen_x64.mtm`、`tests/datatypes/integer/err_cast_to_f64.mtm`

### BUG-085 Windows 上 `tests/scripts/bochs_caps.py` 与 `tests/rom8086/test.py` 缺少隐藏窗口与 `panic: action=fatal`，导致弹窗/卡死系统

- **发现时间**：2026-12-28T20:49:00+08:00
- **位置**：`tests/scripts/bochs_caps.py`、`tests/rom8086/test.py`
- **修复**：`bochs_caps.py` 新增 `_no_window_kwargs()`（`CREATE_NO_WINDOW + SW_HIDE`）；`probe.bochsrc` 与 `rom8086/test.py` 顶部补齐 `panic: action=fatal`、`error: action=report`、`info: action=ignore`、`debug: action=ignore`。
- **状态**：`Fixed`（2026-12-28，`rom8086` 16/16 + `x64_os` 16/16 = 32/32 PASS in 8.4s）
- **补充（2026-12-28）**：Windows 上 `panic: action=fatal` 仍会弹标题 `PANIC` 的模态框并阻塞，探测每次白等 8 秒；本条修复不完整，真正根因与修复见 BUG-089。
- **关联**：`TC-0191`、`tests/scripts/bochs_caps.py`、`tests/rom8086/test.py`

### BUG-089 Windows 上 Bochs 能力探测仍弹 `PANIC` 模态框并阻塞 8 秒（BUG-085 修复不完整）

- **发现时间**：2026-12-28T22:40:00+08:00（用户再次反馈「bochs 反复弹窗」）
- **位置**：`tests/scripts/bochs_caps.py` 的 `_probe_e9_dialect`、`tests/rom8086/test.py`、`tests/x64_os/test.py` 的 bochsrc 日志动作
- **现象**：运行 `python tools/test.py -c rom8086,x64_os` 时窗口监控抓到 2 个新可见 `bochs.exe` 窗口（class `#32770`，标题 `PANIC`，分别在 +2.09s/+2.19s）；套件仍 32/32 PASS，但耗时 10.1s（每个探测被弹窗阻塞到 8 秒超时）。手工用 `panic: action=fatal` + 不存在 romimage 的探测配置复现：Bochs 弹出 PANIC 框并阻塞；`panic: action=report` 不弹框；`panic: action=ignore` 不被支持（rc=1）。
- **根因**：Windows 版 Bochs 3.1 的 `ask`/`fatal`/`warn` 三种日志动作都会弹模态对话框（`CREATE_NO_WINDOW`/`SW_HIDE` 管不到 MessageBox）；探测配置故意用不存在的 ROM 触发 panic，`fatal` 仍弹框阻塞；另外三处 bochsrc 均未配置 `warn:`（默认 `warn` 动作即弹框），x64_os 的 `panic/error/info/debug` 还写在配置末尾，且 `mbr.asm`/`loader.asm` 的 `.halt` 保留 `cli; hlt`（BUG-018 同类隐患）。
- **修法**：`bochs_caps.py` 新增 `SAFE_LOG_LINES`（`panic/error: report`，`warn/info/debug: ignore`）与 `build_probe_bochsrc()`：探测不再引用 ROM，改为在候选 `port_e9_hack` 行后放非法指令让配置解析期报错退出（实测 rc=1、0.06s、无窗口）；rom8086/x64_os 统一复用 `SAFE_LOG_LINES`；`mbr.asm`/`loader.asm` 的 `hlt` 用等长 `nop` 替换；`rom8086/test.py` 新增 `rom8086/bochs_guard` 回归守卫（断言无 `action=fatal/ask/warn`、探测无 romimage、探测耗时 <3s）。
- **验证**：`bochs_caps.get_bochs_caps` 0.062s、无新窗口；`python tools/test.py -c rom8086,x64_os` → `rom8086` 17/17、`x64_os` 16/16、合计 33/33 PASS，Wall 1.9s（改前 10.1s），窗口监控无 Bochs 弹窗；`python tools/verify.py` → 47 套件 **820 PASS / 0 FAIL**，`VERIFY OK`。
- **状态**：`Fixed`（2026-12-28，TC-0207）
- **关联**：`TC-0207`、`BUG-085`、`BUG-017`、`BUG-018`、`tests/scripts/bochs_caps.py`、`tests/rom8086/test.py`、`tests/x64_os/test.py`

### BUG-090 C11 POSIX `CreateProcessA` 忽略 `STARTF_USESTDHANDLES`，管道句柄无法重定向子进程 stdio

- **发现时间**：2026-12-28（TC-0208 补齐 `CreatePipe`/`SetHandleInformation` 后对照 `compiler/src/codegen_x64.mtm` 的 L2 Darwin `_posix_spawn_file_actions` 实现）
- **位置**：`src/backend/backend_gas.c` 的 Linux `gas_translate_child`（约 877 行起 `fork+execve /bin/sh -c`）与 Darwin `_posix_spawn` 实现（约 2057 行起）
- **现象**：C11 两端 `CreateProcessA` 只取 `cmdline` 与 `PROCESS_INFORMATION*`，不解析 `STARTUPINFOA` 的 `dwFlags & STARTF_USESTDHANDLES`（`hStdInput/hStdOutput/hStdError`），`_posix_spawn` 也传 `file_actions=NULL`；`rf_run_capture` 一类「`CreatePipe` + `SetHandleInformation` + 重定向子进程输出」调用方在 C11 产物上读不到子进程输出（L2 Darwin 实现已对接）。
- **判定**：实现缺口（`BUG-077` 7 个垫片之外的独立缺口）；按 TC-0208 否决方案 E 记账不顺手实现。
- **修法**：Linux 子进程 `fork` 后 `dup2` 三路句柄再 `execve`；Darwin 在 `_posix_spawn` 前后用 `_posix_spawn_file_actions_init/adddup2`（已有 libSystem 动态导入路径）接线；补一条 `rf_run_capture` 风格的管道捕获探针。
- **修复**（TC-0210，2026-12-29）：Darwin `CreateProcessA` 解析第 9 参 `lpStartupInfo`，`dwFlags & STARTF_USESTDHANDLES(0x100)` 时用 `_posix_spawn_file_actions_init` + 三路 `_posix_spawn_file_actions_adddup2(si+80/88/96 → 0/1/2)` 接线，spawn 后 `destroy`（`darwin_code_header` 增加 3 个 libSystem extern）；Linux `CreateProcessA` 同步在 `fork` 后子进程按 `STARTF_USESTDHANDLES` 做三路 `dup2(33)`（本机无 Linux 未实跑）。
- **验证**：新增探针 `compiler_pkg/shim_create_process_stdio`（stdout `printf out-ok` 与 stderr `printf err-ok >&2` 管道捕获各一轮，`compiler_pkg` 红 26/27 → 绿 27/27，C11 debug 100.7s、L2 `bootstrap/l2_s3/l2_stage3` 55.9s）。
- **状态**：`Fixed`（2026-12-29，TC-0210）
- **关联**：`TC-0208`、`TC-0210`、`BUG-077`、`src/backend/backend_gas.c`、`tests/compiler_pkg/test.py`

### BUG-091 L2 `expr_type_tag` 对 `extern` 声明调用回落 `TY_I32()`，TC-0205 的 cast 归一化插入 `movsxd rax, eax` 截断 64 位指针

- **发现时间**：2026-12-28（TC-0208 在 macOS 复验 `compiler_pkg`：`compile_run_sys`、`self_compile_fixed_point`、`manifest_self_build` 失败）
- **位置**：`compiler/src/codegen_x64.mtm` 的 `expr_type_tag`（`AST_CALL` 分支只查 `cg.fn_*`，`extern` 声明只登记在 `ext_decl_*`）与 `emit_expr` 的 `AST_CAST` 分支（TC-0205 新增 `cast_src == TY_I32()` → `movsxd rax, eax`）
- **现象**：`let p: pointer(i32) = cast(pointer(i32), malloc(8));` 被 L2 编译器（TC-0205 之后）生成 `call malloc` 后接 `movsxd rax, eax`，堆指针高 32 位被截断导致段错误；`compiler_pkg/compile_run_sys` 实际输出停在 `14\n15\n42`（期望 `14\n15\n42\n77\n88\n88`），`self_compile_fixed_point`/`manifest_self_build` 自编译产物同样崩溃（`s3=`）。用普通函数 `myalloc()` 返回指针不触发，仅 `extern` 声明函数触发。
- **根因**：`expr_type_tag` 对 `extern` 声明函数调用回落到 `TY_I32()`：本单元声明只在 `cg.ext_decl_*` 表；来自其它编译单元的 `extern` 声明（如 `buffer` 单元调用 `alloc_heap.mtm` 声明的 `realloc`）只在共享 `StructReg` 登记了符号名（`sym_kind=3`），没有返回类型。TC-0205 的 cast 归一化据此认为源是 `i32` 并做符号扩展，掩盖了 `malloc`/`realloc` 声明的 `pointer(byte)` 返回类型。
- **修复**：① `CodegenCtx` 新增 `ext_decl_ret_type`/`ext_decl_ret_sidx`，在 `AST_EXTERN_DECL` 收集时记录 `node_type_tag` 与 `node_struct_idx`，新增 `extern_decl_index` 查询；② `StructReg` 新增跨单元 extern 声明签名表 `ed_offs/ed_lens/ed_ret_type/ed_ret_sidx`（`struct_reg_collect_mod` 对每个输入的 `AST_EXTERN_DECL` 登记，`sr_extern_decl_index` 按名查询）；③ `expr_type_tag` 在本单元表未命中后回落共享表，按声明返回类型返回（含 `TY_PTR()`/`TY_VOID()` 与结构体 `sidx`）；保留 TC-0205 对真 `i32` 源（如 `cast(i32, u32)`、`tests/datatypes/integer/test_cast_widths.mtm`）的归一化。
- **验证**：最小探针 `cast(pointer(usize), realloc(null, 32))` 在 L2 下由段错误恢复输出 `7`；`memory` 套件 L2 复跑 15/15（`memory/test_vec` 转绿）；`compiler_pkg` 26/26 PASS；L2 自举固定点两次一致（重建后 SHA-256 `996B327BE1C95AA6AC41CA2BDE1FB18F667E66734194EC1CB4F8F0278E8B9E70`）。
- **状态**：`Fixed`（2026-12-28，TC-0208）
- **关联**：`TC-0205`、`TC-0208`、`compiler/src/codegen_x64.mtm`、`tests/compiler_pkg/test.py`

### BUG-092 TC-0207 的 `SAFE_LOG_LINES` 在 macOS Bochs 2.7 写入不支持的 `warn:` 指令，`rom8086`/`x64_os` 全量失败

- **发现时间**：2026-12-28（TC-0208 在 macOS 跑 `tools/verify.py --bootstrap`：C11 全量 `rom8086` 9/17、`x64_os` 1/8 失败）
- **位置**：`tests/scripts/bochs_caps.py` 的 `SAFE_LOG_LINES`（TC-0207 无条件包含 `warn: action=ignore`）；`tests/rom8086/test.py` 的 `rom8086/bochs_guard` 断言
- **现象**：macOS Homebrew Bochs 2.7 启动即报 `os.bochsrc:3: directive 'warn' not understood` 并 exit（`bochs --help` 实测 2.7 接受 `panic/error/info/debug`，不接受 `warn`）；Windows Bochs 3.1 需要 `warn: action=ignore` 防弹框（BUG-089）。
- **判定**：TC-0207 修复只按 Windows Bochs 3.1 方言写死，未做平台化；非 Windows 端属回归。
- **修复**：`SAFE_LOG_LINES` 按 `os.name == "nt"` 分支（Windows 保持原 5 行逐字节不变；非 Windows 去掉 `warn:` 行 4 行）；`rom8086/bochs_guard` 同步按平台断言（Windows 必含 `warn:`，非 Windows 必不含）。
- **验证**：`python3 tools/test.py -c rom8086,x64_os` → `rom8086` 17/17、`x64_os` 8/8 = **25/25 PASS**（2.8s）。
- **状态**：`Fixed`（2026-12-28，TC-0208 范围补充）
- **关联**：`TC-0207`、`TC-0208`、`BUG-089`、`tests/scripts/bochs_caps.py`、`tests/rom8086/test.py`
### BUG-093 L2 库模块局部枚举变量作 `Result::Err` 负载时报 payload type mismatch

- **发现时间**：2026-12-29T01:10:00+08:00（TC-0211 编写 `src/lib/sys.mtm`）
- **位置**：`compiler/src/codegen_x64.mtm`（`Result::Err` 构造/泛型负载类型校验对局部枚举变量取类型标记）
- **现象**：`let e: SysError = NOT_FOUND; Err(e)` 在库模块（`is_lib`）内被 L2 报 payload type mismatch，同源 C11 通过。
- **判定**：原判「L2 缺陷」经 TC-0234 实测更正：当前 HEAD 为 **C11 缺陷**（`src/ir/irgen.c`），L2 已通过。
- **修复**：① `src/ir/irgen.c` 新增 `enum_short_vs_canonical`，`agg_names_equal` 在 `TYPE_ENUM` 时除规范名相等外，仅当一侧精确命中短名占位、另一侧是其在枚举注册表中的 `<mod>__<Name>` 规范名时视为同一名义枚举；不改 `enum_registry_resolve_name` 全局优先级；② `src/lib/sys.mtm` `__err_result` 恢复为 `let e: SysError = __err_from_raw(raw); Result::Err(e)`（移除规避 if 链）。
- **验证**：红 C11 `std_sys` 1/16（`payload type mismatch in argument 1 of enum variant 'core__Result::Err'`）；绿 C11 与 L2 `std_sys` 16/16，`python3 tools/verify.py --bootstrap --force` → VERIFY OK（L2 全量 687/687、固定点 `e05dc7c2…`）。
- **状态**：`Fixed`（2026-12-29，TC-0234）
- **关联**：`TC-0211`、`TC-0234`、`src/lib/sys.mtm`、`src/ir/irgen.c`

### BUG-094 L2 把无体前向声明误当 `extern` 声明，非 `unsafe` 函数内调用报 requires an unsafe block

- **发现时间**：2026-12-29T01:20:00+08:00（TC-0211 编译 `src/lib/sys.mtm` 的 `file_close`/`__err_result`）
- **位置**：`compiler/src/parser.mtm` 的 `parse_func_or_extern`、`compiler/src/ast.mtm`、`compiler/src/codegen_x64.mtm` 的 `is_extern_declared`
- **现象**：L2 对 `function __sys_file_close(...);` 这类前向声明与 `Err` 枚举构造声明（带 `;` 无体）统一置 `AST_EXTERN_DECL`，`is_extern_declared` 命中后在非 `unsafe` 函数内报 `calling extern function '__sys_file_close' requires an unsafe block or function`（`compiler_pkg/manifest_self_build`、`self_compile_fixed_point` 失败）；C11 只对 `is_extern_decl == 1` 报错。
- **修复**：`AstNode` 新增 `is_extern_decl`（parser 记录 `is_extern`，前向声明为 0）；`CodegenCtx` 新增 `ext_decl_is_extern`（仅 `AST_EXTERN_DECL` 登记时写入），`is_extern_declared` 改为查 `ext_decl_*` 且仅 `is_extern == 1` 命中。
- **验证**：`compiler_pkg` 31/31（含两自举用例）、`std_sys` 8/8（C11 与 L2）。
- **状态**：`Fixed`（2026-12-29，TC-0211）
- **关联**：`TC-0211`、`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`

### BUG-095 L2 `--target=8086-rom` 未在编译期拒绝 `__syscall6`

- **发现时间**：2026-12-29T01:30:00+08:00（TC-0211 新增探针 `compiler_pkg/self_syscall6_reject_8086`）
- **位置**：`compiler/src/codegen_x64.mtm` 的 `target8086_check_panic`
- **现象**：L2 `--target=8086-rom -S -c out.s probe.mtm` 未报目标拒绝诊断，改为汇编器报 `symbol 'mtm_f___syscall6' not defined`。
- **修复**：`target8086_check_panic` 的 `AST_CALL` 分支对 `__syscall6` 报与 C11 同一文案 `intrinsic '__syscall6' is only supported on POSIX hosted targets`。
- **验证**：`compiler_pkg` 4 条探针（C11 2 + L2 2）全过，`compiler_pkg` 31/31。
- **状态**：`Fixed`（2026-12-29，TC-0211）
- **关联**：`TC-0211`、`tests/compiler_pkg/test.py`、`compiler/src/codegen_x64.mtm`

### BUG-096 L2 驱动在多文件/清单模式下未为 `std.sys` 补齐平台实现与 `core` 模板可见性

- **发现时间**：2026-12-29T01:40:00+08:00（TC-0211 验证 L2 清单自举与多文件自举）
- **位置**：`compiler/src/main.mtm` 的 `load_manifest_sources` 与 `resolve_all_imports`
- **现象**：`--manifest` 模式 L2 自举报 `tatum-link: error[LK020]: undefined symbol 'Err'`；多文件自举 Stage2 报 `undefined symbol '__sys_file_open'`。
- **判定**：L2 驱动接线缺陷（`sys.mtm` 依赖 `core` 泛型模板需 `g_dep_*` 可见性边；显式输入 `src/lib/sys.mtm` 时平台单元追加原只在新追加分支执行）。
- **修复**：清单模式同步追加 `src/lib/core.mtm` 并 `sr_register_import_edge(sr, sys_unit, core_unit)`；`resolve_all_imports` 的 `import "sys"` 平台单元追加移到 `dst_idx` 分支之外（`path_already_added` 去重）。
- **验证**：L2 `--manifest compiler/matum.toml` 自举 rc=0、多文件 Stage2 rc=0；`compiler_pkg` 31/31、`std_sys` 8/8。
- **状态**：`Fixed`（2026-12-29，TC-0211）
- **关联**：`TC-0211`、`compiler/src/main.mtm`

### BUG-097 `tools/gen_docs_site.py` 对孤立 `|` 开头行死循环，文档门禁挂死

- **发现时间**：2026-12-29T01:50:00+08:00（TC-0211 运行 `verify.py --bootstrap`）
- **位置**：`tools/gen_docs_site.py` 的 `render()`（表头分支要求下一行是分隔线，段落分支遇 `|` 开头立即结束）
- **现象**：`docs/plan/risks.md` 的 RISK-31 行与 RISK-30 之间误留空行成为孤立 `|` 行；`render()` 表格分支不成立，段落分支 `buf` 为空且 `i` 不前进，无限追加 `<p></p>`；`python3 tools/gen_docs_site.py --check` 长时间 98% CPU 不退出。
- **判定**：工具健壮性缺陷；文档侧已修（删除 `risks.md` 空行使 RISK-31 留在表内），工具侧未改（超出本卡白名单）。
- **验证**：修复 `risks.md` 后 `gen_docs_site.render` 即时返回，`gen_docs_site.py --check` 0 error。
- **状态**：`Fixed`（2026-12-29，TC-0232：`render()` 段落分支在 `buf` 为空时按普通段落文本消费孤立 `|` 行，保证 `i` 必前进；新增 `--selftest` 纯内存自检并接入 `tools/verify.py` 文档门禁）
- **关联**：`TC-0211`、`TC-0232`、`tools/gen_docs_site.py`、`tools/verify.py`、`docs/plan/risks.md`

### BUG-098 C11 预置库在 `--target=8086-rom` 下也加载 `platform_sys_file()`，`sys_darwin.mtm` 的 `__syscall6` 被语义阶段拒绝

- **发现时间**：2026-12-29T02:05:00+08:00（TC-0211 运行 `verify.py --bootstrap`：C11 全量 804 例 10 FAIL）
- **位置**：`src/main.c` 的 `read_stdio_pair`/`read_runtime_source`
- **现象**：`l2_tmp_isolation/rom8086_no_asm_left` 与 `rom8086` 9 条失败；`./build/debug/matumc --target=8086-rom tests/rom8086/emit_loop.mtm -o out.bin` 报 `intrinsic '__syscall6' is only supported on POSIX hosted targets`（8086 目标也合并 stdio prelude，新增的 sys 平台实现被一并解析）。
- **修复**：`read_stdio_pair`/`read_runtime_source` 增加 `include_sys` 参数，调用点传 `!target_8086`；8086-rom 预置库路径保持原 7 个文件，hosted 目标仍为 8 个。
- **验证**：`python3 tools/test.py --compiler build/debug/matumc -c rom8086,l2_tmp_isolation,std_sys` → **36/36 PASS**（`rom8086` 17/17、`l2_tmp_isolation` 11/11、`std_sys` 8/8）。
- **状态**：`Fixed`（2026-12-29，TC-0211）
- **关联**：`TC-0211`、`src/main.c`、`src/lib/sys_darwin.mtm`

### BUG-099 L2 库模块导出符号共享扁平常量命名空间，跨库同名函数链接期 `LK004`

- **发现时间**：2026-12-29T02:12:00+08:00（TC-0211 C11 全量转绿后 L2 全量复验 `sys_exec` 0/1）
- **位置**：`compiler/src/codegen_x64.mtm` 的 `sr_sym_is_cross_mod`/`sym_is_cross_mod` 与 `compiler/src/main.mtm` 把库单元的 `in_mods[i]` 设为 `-1`
- **现象**：程序同时 `import "sys";` 与 `import "fileio";` 时，`std.sys` 新导出 `file_read`/`file_write`/`file_close` 与 `std.fileio` 同名导出在 L2 多文件链接期报 `tatum-link: error[LK004]: symbol 'file_close' is defined more than once`（C11 经模块前缀 mangle 不受影响）；最小探针 `import "sys"; import "fileio"; function main(): void { println(1); }` 复现；`tests/sys_exec/exec_and_io.mtm` 触发。
- **判定**：L2 缺陷（库单元 `sym_mod == -1`，`sym_is_cross_mod` 无法区分两个不同库模块，TC-0079 的冲突前缀不生效）。原规避保留（`std.sys` 导出名 `*_file` 仍不复名）。
- **修复**：① `compiler/src/main.mtm` 每个输入单元（含 `src/lib` / prelude / bare-import 库单元）分配唯一 `in_mods[ai] = ai`，新增 `unit_is_lib` 并在 `resolve_all_imports` 与清单模式下经 `sr_register_lib_mod` 标记库单元；`unit_effective_mod` 同步返回唯一索引；② `compiler/src/codegen_x64.mtm` `StructReg` 新增 `mod_is_lib` 与 `sr_register_lib_mod`/`sr_mod_is_lib`，`check_cross_mod_vis` 跳过库模块符号的 `foreign_private`（保住 TC-0081 库符号同 package 语义），`ab_fn_sym`/`emit_unit_mod` 的库私有前缀判定同样以 `sr_mod_is_lib == 0` 守卫；跨库同名导出由 TC-0079 `mtm_m<idx>__` 前缀消解。
- **验证**：红 L2 双库夹具报 `tatum-link: error[LK004]: symbol 'clash' is defined more than once`（C11 通过）；绿 `tests/modules/test_lib_module_clash.mtm` 双前端输出 `11\n22`，L2 `modules` 25/25、`cfg` 46/46（L2 POSIX `-S` 基线未变），`python3 tools/verify.py --bootstrap --force` → VERIFY OK（L2 全量 687/687、固定点 `e05dc7c2…`）。
- **状态**：`Fixed`（2026-12-29，TC-0234）
- **关联**：`TC-0211`、`TC-0234`、`tests/sys_exec/exec_and_io.mtm`、`src/lib/sys.mtm`、`src/lib/fileio.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/main.mtm`、`tests/modules/test_lib_module_clash.mtm`

### BUG-100 `src/lib/sys_linux.mtm` 用保留字 `match` 作局部变量名，独立解析即报语法错误

- **发现时间**：2026-12-29T02:20:00+08:00（TC-0212 对 `sys_linux.mtm` 做独立语法检查）
- **位置**：`src/lib/sys_linux.mtm` 的 `__sys_env_get`（原 `let match: i32 = 1;`、`match = 0`、`if (match == 1)`）
- **现象**：`build/debug/matumc -S -c /tmp/x.s src/lib/sys_linux.mtm` 解析报错（`match` 是语言保留字，不能作标识符）。macOS 宿主 C11 预置库只加载 `sys_darwin.mtm`，故 TC-0211 未暴露；Linux 宿主 C11 预置库加载 `sys_linux.mtm` 时会直接编译失败。
- **判定**：既有缺陷（TC-0211 引入文件时未在 Linux 宿主实跑）。本卡在 `sys_linux.mtm` 内一并修正。
- **修复**：变量改名 `is_match`（声明/赋值/判断两处路径）。
- **验证**：`build/debug/matumc -S -c /tmp/mtm_probe/linux.s src/lib/sys_linux.mtm` rc=0。
- **状态**：`Fixed`（2026-12-29，TC-0212）
- **关联**：`TC-0212`、`src/lib/sys_linux.mtm`

### BUG-101 Darwin 裸 `pipe` 系统调用（0x200002a）走双寄存器返回，不把 fd 写入用户缓冲

- **发现时间**：2026-12-29T02:35:00+08:00（TC-0212 `sys_proc_spawn` 管道用例初跑）
- **位置**：`src/lib/sys_darwin.mtm` 的 `__sys_pipe_create`（初版 `__syscall6(0x200002a, address(fds), 0)`）
- **现象**：调用返回 0，但两个 fd 槽保持旧值（0/0）；子进程写 stdout 失败、父进程读端立即 EOF。`cc` 写的 C 探针直接发 `syscall 0x200002a` 同样不写用户缓冲（Darwin 把读写 fd 放在返回寄存器），而 libSystem `_pipe(fds)` 正常写入。
- **判定**：Darwin 平台语义差异（实现误用裸系统调用）。`src/backend/` 与自举垫片的 `CreatePipe` 同走 Darwin pipe 路径，是否受同类假设影响未核查（超出本卡白名单），建议 S3 一并复核。
- **修复**：`__sys_pipe_create` 改调 libSystem `_pipe(fds: pointer(i32)): i32`，非 0 时经 `___error()` 读 errno 映射 `SysError`。
- **验证**：C11 `std_sys` 12/12、L2 `std_sys` 12/12（含 `pipe_create` + 子进程 stdout 重定向读取）。
- **状态**：`Fixed`（2026-12-29，TC-0212）
- **关联**：`TC-0212`、`src/lib/sys_darwin.mtm`

### BUG-102 L2 自举前端 `println` 固定输出 CRLF（`0d 0a`），与 C11 的 LF（`0a`）不一致

- **发现时间**：2026-12-29T02:45:00+08:00（TC-0212 L2 复验 `sys_proc_spawn`）
- **位置**：`compiler/src/codegen_x64.mtm:10089`（`ab_str(ab, "matum_nl_str DB 13, 10, 0\n");`）
- **现象**：最小探针 `/tmp/nl_probe.mtm`（`println("A")`）C11 产物输出 `41 0a`；`bootstrap/l2_s3/l2_stage3` 编译同一源码输出 `41 0d 0a`。L2 编译的宿主程序在 POSIX 上逐字节输出与 C11 不一致（含输出重定向到文件/管道的场景）。
- **判定**：L2 代码缺陷（既有，硬编码 Windows 换行）；回归面广（L2 全量期望输出、固定点、S2 迁移后的编译器自身输出），不宜随 TC-0212 改。
- **规避**：`tests/std_sys/sys_child.mtm` 改用 `write_file` 显式写数字与 `\n`，不经 `println`，双前端断言一致。
- **修复**：`TC-0233`（L2）——`compiler/src/codegen_x64.mtm` 按目标平台标志 `g_darwin_x64` / `g_linux_x64` 在 `__matum_print_nl` 发射 `mov edx, 1`（LF）或 `mov edx, 2`（CRLF），在 `emit_data_section` 发射 `matum_nl_str DB 10, 0` 或 `DB 13, 10, 0`，对齐 C11 `stdio.mtm` + `stdio_win.mtm` 的分工；新增 `tests/hosted_smoke/println_newline.mtm` 与二进制 stdout 逐字节断言（POSIX `b"A\n"`、Windows `b"A\r\n"`），并重算 L2 POSIX 两条 `-S` 全文件基线哈希与 L2 12 模块固定点。红：L2 `hosted_smoke/println_newline_bytes` 实测 `b"A\r\n"` ≠ `b"A\n"`；绿：C11/L2 `hosted_smoke` 4/4、`verify.py --bootstrap --force` 全绿。
- **状态**：`Fixed`（2026-12-29，TC-0233）
- **关联**：`TC-0212`、`TC-0233`、`compiler/src/codegen_x64.mtm`、`tests/hosted_smoke/println_newline.mtm`、`tests/cfg/test.py`、`tests/std_sys/sys_child.mtm`

### BUG-103 `sys_win.mtm` 把 `MB_ERR_INVALID_CHARS`(0x8) 误作 `WideCharToMultiByte` 的严格标志（实为 `WC_ERR_INVALID_CHARS`=0x80），flag 非法导致全部调用失败

- **发现时间**：2026-12-29T03:12:08+08:00（TC-0211/TC-0212 Windows 宿主首次实跑复验 `tests/std_sys`）
- **位置**：`src/lib/sys_win.mtm:374`、`src/lib/sys_win.mtm:377`（`__sys_arg_get` 内两处 `WideCharToMultiByte(65001, 8, ...)`）
- **现象**：Windows 宿主 `python tools/test.py -c std_sys` → 10/12，`sys_proc_args` 与 `sys_proc_spawn` 失败。`arg_get` 对任意参数（含纯 ASCII `"a b"`）返回 `INVALID_ENCODING`；`arg_count` 正常（5）。子夹具 `sys_child` 因 `arg_get(1)` 失败 `return 92`，父夹具各 spawn 段 wait_code 全为 92；cap 不足/零容量/恰好相等用例本应返回 `INVALID_ARGUMENT`/`Ok(len)` 也全变 `INVALID_ENCODING`（说明 `need <= 0` 先于 `need > cap` 触发，即 `WideCharToMultiByte` 返回 0）。macOS 宿主同套件 12/12 通过（POSIX 分支不经过该调用）。
- **判定**：代码缺陷。`WideCharToMultiByte` 的 `dwFlags` 无 `0x8` 位——严格无效输入失败标志是 `WC_ERR_INVALID_CHARS = 0x00000080`，且仅当 CodePage 为 65001 时合法；flag=0x8 属非法组合，API 以 `ERROR_INVALID_FLAGS` 失败返回 0。`0x8` 是 `MultiByteToWideChar` 方向的 `MB_ERR_INVALID_CHARS`（同文件 `__to_wide`/`__w_try_append_arg` 用法正确，故文件路径转换与 spawn 命令行构建不受影响）。TC-0211/TC-0212 交付时未在 Windows 宿主实跑（交接「未验证面」），本缺陷由 Windows 实机复验暴露。
- **修复**：两处 flag `8` → `128`（`WC_ERR_INVALID_CHARS`）。L1 单文件缺陷修复（不改公开契约，恢复既定契约行为）；`tests/std_sys` 双前端套件即为回归护栏（Windows 上由红转绿）。
- **状态**：`Fixed`（2026-12-29，Windows 宿主修复并复验通过：C11/L2 `std_sys` 各 12/12）
- **关联**：`TC-0211`、`TC-0212`、`src/lib/sys_win.mtm`、`tests/std_sys/`

### BUG-104 `sys_win.mtm` `__w_try_append_arg` 引号分支不转义内嵌 `"`，含引号参数经 MSVCRT 解析后引号丢失并与相邻参数合并

- **发现时间**：2026-12-29T03:18:31+08:00（BUG-103 修复后 Windows 宿主复跑 `tests/std_sys`，`sys_proc_spawn` 仍 FAIL）
- **位置**：`src/lib/sys_win.mtm` `__w_try_append_arg` 引号分支普通字符透传处（约 562 行）
- **现象**：Windows 宿主 `sys_proc_spawn` section A：`spawn_argv` 传 `q"uote` 与 `back\slash`，子进程 echo 输出 28 字节 `你好\na b\nquote back\slash\n`（期望 29 字节 `你好\na b\nq"uote\nback\slash\n`）。`q"uote` 被原样（引号不转义）写进命令行 `"q"uote back\slash"`，MSVCRT 规则解析时首个内嵌 `"` 提前闭合引号段，其后 `uote back\slash` 全部并入同一参数，且引号本身丢失。
- **判定**：代码缺陷。`__w_try_append_arg` 对含空格/制表/引号的参数会加外层引号并按反斜杠规则 doubling，但普通字符分支把 `"`(34) 与普通字符同样裸写——MSVCRT 引号段内字面引号必须转义为 `\"`。同文件子侧解析器 `__sys_arg_get` 已按 MSVCRT 规则处理 `\"`（bs 奇数 + 引号 → 输出字面引号），父侧发射与子侧解析不对称。
- **附带约束**：`__sys_spawn_shell` 的命令尾巴走 `cmd.exe /d /s /c`，`/s` 语义是剥最外层引号后**原样**执行剩余部分（cmd 自身解析，非 MSVCRT 参数规则）；本修复使引号转义生效后，shell 尾巴若仍经 `__w_try_append_arg` 会把夹具命令中的 `\"` 双倍反斜杠化（`\\\"`）导致 cmd 解析出多余反斜杠。故同批把 `__sys_spawn_shell` 改为：命令转换 UTF-16 后加最外层引号**原样**传递，不经参数引号转义。
- **修复**：`__w_try_append_arg` 引号分支对 `c == 34` 发射 `\` + `"`；`__sys_spawn_shell` 命令尾巴改为 raw append（外层引号包裹、内部原样）。L1 单文件缺陷修复（不改公开契约，恢复 spawn 契约既定行为）；`tests/std_sys/sys_proc_spawn` section A 即回归护栏。
- **状态**：`Fixed`（2026-12-29，Windows 宿主修复并复验通过：C11/L2 `std_sys` 各 12/12）
- **关联**：`TC-0212`、`src/lib/sys_win.mtm`、`tests/std_sys/sys_proc_spawn.mtm`、BUG-103

### BUG-105 `tests/compiler_pkg` 三条 TC-0208/TC-0210 shim 探针含 POSIX 专属假设，Windows 宿主首次运行稳定 3 败

- **发现时间**：2026-12-29（Windows 宿主接手 `SESSION-20261229-03` 后首次跑 `python tools/verify.py --bootstrap` 的 C11 全量阶段，单独重跑 `compiler_pkg` 亦 28/31 稳定复现）
- **位置**：`tests/compiler_pkg/test.py` 的 `shim_find_file_enum`、`shim_copy_file`、`shim_create_process_stdio` 三处探针（约 367/371、444、518/519 行）
- **现象与取证**：Windows 宿主 `compiler_pkg` 28/31：① `shim_find_file_enum` `Actual: exit=3`（`files` 计数为 0，Windows 真实 `FindFirstFileA` 对新建 `a.txt` 返回 `dwFileAttributes=FILE_ATTRIBUTE_ARCHIVE(32)`，探针按 POSIX 合成垫片假定 `a0==128`）；② `shim_copy_file` `Actual: shim-copy-ok; dst=b'copy-src-42\r\n' expected=b'copy-src-42\n'`（`write_text` 文本模式在 Windows 把 `\n` 翻译成 `\r\n`）；③ `shim_create_process_stdio` `Actual: exit=16: err-ok`（`"printf err-ok >&2"` 未经 shell 解析，`>&2` 被当参数传给 `printf.exe`，`err-ok` 输出到继承的 stdout 而非 stderr 管道，且外部 `printf.exe` 依赖 Git `usr/bin` 在 PATH）。
- **判定**：测试夹具平台假设缺陷（TC-0208/TC-0210 均在 macOS 收口，Windows 未实跑过这 3 条探针；与本次 `src/lib/sys_win.mtm` 修复无关——独立目录复现简化探针 `enum`/`copy` 在 Win32 下均正常返回 rc=0）。不是 Win32 API 或编译器后端缺陷。
- **修复**：`TC-0213`（L1）——`shim_find_file_enum` 在 Windows 按 `FILE_ATTRIBUTE_DIRECTORY` 位 `(a0 & 16)` 判别目录/文件（POSIX 保持 `a0==16`/`a0==128` 字面不变）；`shim_copy_file` 源文件改 `write_bytes(b"copy-src-42\n")`；`shim_create_process_stdio` Windows 命令改用纯 cmd 内建 `cmd.exe /d /s /c "<nul set /p=out-ok"` 与 `cmd.exe /d /s /c "1>&2 <nul set /p=err-ok"`（精确 6 字节输出，无外部 `printf.exe` 依赖；POSIX 命令串不变）。断言计数、逐字节期望、`files=1 dirs=1` 均不放宽，不加 skip。
- **状态**：`Fixed`（2026-12-29，Windows 宿主验证见 `TC-0213` / `SESSION-20261229-04`）
- **关联**：`TC-0213`、`TC-0208`、`TC-0210`、`tests/compiler_pkg/test.py`

### BUG-106 L2 前端对未声明函数调用不在编译期报未定义符号，留到链接期失败；C11 报 `call to undeclared function`

- **发现时间**：2026-12-29（TC-0214 实现 `#[cfg]` 期间，编写“激活代码引用被裁符号”负例时）
- **位置**：`compiler/src/codegen_x64.mtm` 函数调用解析/发射路径（C11 对应 `src/ir/irgen.c` `call to undeclared function '<name>'`）
- **现象**：`function main(): i32 { return nonexistent_fn_xyz(); }` 在 C11 下报 `error: call to undeclared function 'nonexistent_fn_xyz'`；在 L2 下编译阶段无诊断，`-S` 成功，`-o` 进入链接阶段报 `error: tatum-link failed`。未定义**全局变量**访问两端一致报 `undefined symbol '<name>'`。
- **判定**：双前端既有行为差异（非 TC-0214 引入）。TC-0214 的 `err_ref_excluded` 改为引用被裁掉的全局 `let` 符号以在双端得到同一 `undefined symbol 'EXCLUDED_G'` 诊断；函数调用场景保留既有行为。
- **修复**：`TC-0233`（L2）——`compiler/src/codegen_x64.mtm` 在 `AST_CALL` 的 `resolved_fi < 0` 分支新增编译期判定：裸 `AST_IDENT` 调用且无函数指针/方法/模块限定/内建（`is_*` 白名单）、无本单元 `extern_decl_index`、无跨单元 `sr_extern_decl_index`、无 `is_defined_func_any`、无歧义时，经 `diag::diag_error_lit(np.line, 0, "call to undeclared function", cg.src, cname_off, cname_len)` 报与 C11 `src/ir/irgen.c:1761` 逐字一致的诊断并 `return`，消除链接期 `tatum-link failed` 泄漏。新增 `tests/functions/err_undeclared_call.mtm` 双前端 `compile_error` 用例。红：L2 `functions` 21/22（无编译期诊断，落链接期）；绿：C11/L2 `functions` 22/22、`cfg` 46/46、`verify.py --bootstrap --force` 全绿。
- **状态**：`Fixed`（2026-12-29，TC-0233）
- **关联**：`TC-0214`、`TC-0233`、`compiler/src/codegen_x64.mtm`、`tests/functions/err_undeclared_call.mtm`、`tests/cfg/test.py`（`err_ref_excluded`）、`FR-13`、`FR-24`、`FR-37`

### BUG-107 `type Alias = struct { ... }` 的 `size_of` 与字段访问双前端不一致

- **发现时间**：2026-12-29（TC-0214 `cfg_predicates` 夹具编写期间）
- **位置**：C11 `src/parser.c` `parse_type_decl`；L2 `compiler/src/parser.mtm` `parse_type_decl`
- **现象**：`type ActiveT = struct { x: i32; y: i32; };` 下 `size_of(ActiveT)` C11 输出 `4`、L2 输出 `8`；`type ActiveT = struct { x: i32; };` 时 C11 输出 `4`、L2 输出 `8`。另：`let at: ActiveT; at.x = 5;` C11 报 `unknown field in field assignment`，L2 可正常赋值但探针 `at.x = 5; at.y = 7; println(at.x + at.y);` 输出 `14`（字段偏移重叠），且 `type ActiveT3 = struct { a: i64; b: i64; };` 的 `size_of` 在 L2 为 `8`。普通 `struct S { x: i32; }` 的 `size_of` 双端均为 `8`。
- **判定**：双前端缺陷。C11 未对无参 `type Alias = struct { ... };` 调用 `struct_registry_register` 且未设置 `alias_target_type = TYPE_STRUCT` / `alias_target_struct`（保持默认值 `0 == TYPE_INT`）；L2 将其误标为 `gen_role = 1` 参数化模板而未作为普通 `AST_STRUCT_DECL` 注册。
- **修复**：`TC-0230`（L2）——C11 `src/parser.c` 在 `type_param_count == 0` 且体为 `struct` 时注册结构体并设置别名目标；L2 `compiler/src/parser.mtm` 在 `tp_count == 0` 且体为 `struct` 时直接消费 `;` 并返回 `st`（`AST_STRUCT_DECL`）。`tests/cfg/test.py` 新增 `type_alias_struct` 双前端回归用例（`8 / 8 / 16 / 12`）。
- **状态**：`Fixed`（2026-12-29，TC-0230）
- **关联**：`TC-0214`、`TC-0230`、`tests/cfg/test.py`（`type_alias_struct`）

### BUG-108 既有 `#[align(3)]` 诊断列号双前端不一致（L2 带列号，C11 无列号）

- **发现时间**：2026-12-29（TC-0214 `err_active_other_attr` 负例编写期间）
- **位置**：C11 `src/parser.c:3248` 布局属性诊断 `diag_error(..., 0, ...)`；L2 `compiler/src/parser.mtm:2178` 布局属性诊断传 `cl`
- **现象**：`#[align(3)]` 修饰 struct：C11 输出 `file.mtm:2: error: align attribute requires N to be a power of two between 1 and 16`，L2 输出 `file.mtm:2:1: error: ...`（带列号 `:1:`）。
- **判定**：双前端既有诊断格式差异（C11 `src/parser.c` 96/109 处 `diag_error` 使用 `col=0`，L2 `compiler/src/parser.mtm` 44/89 处使用 `col=0`）。
- **修复**：`TC-0230`（L2）——L2 `compiler/src/parser.mtm` 的 `align attribute requires N to be a power of two between 1 and 16` 诊断列号由 `cl` 改为 `0`，与 C11 及 `#[cfg]` 诊断一致；`tests/cfg/test.py` 移除 `err_active_other_attr` 的 `is_l2` `:1:` 特判分支。
- **状态**：`Fixed`（2026-12-29，TC-0230）
- **关联**：`TC-0214`、`TC-0230`、`tests/cfg/test.py`（`err_active_other_attr`）

---

### BUG-109 L2 前端在多模块包内对 `Result` 做 `match` 报 `match requires an enum variable`（跨模块 Result 实例化缺口，阻塞 `main.mtm` 环境变量迁移）

- **现象**：`compiler/src/main.mtm` 里 `let r: Result(i64, sys::SysError) = sys::env_get(name, out, cap); let n: i32 = match r { Ok(v) => cast(i32, v), Err(e) => -1 };`：C11 前端编译 `compiler/matum.toml` 通过，L2 stage2（`bootstrap/l2_stage1.exe --manifest compiler/matum.toml`）报 `main.mtm:31: error: match requires an enum variable`。
- **复现**：同一写法在单模块探针通过（`tests\_test_tmp\matchprobe\p1.mtm` 直写 `let r ... match`、`p3.mtm` helper 内 `return match r {...}`、`p5/p6.mtm` 加 `namespace` + `use sys::SysError;` 的限定/未限定标注，`bootstrap\l2_stage1.exe -L src\lib -S` 全部编译通过）；仅在 `compiler/matum.toml` 多模块包内失败。反之 `use sys::SysError;` + 未限定标注在 C11 前端报 `main.mtm:31: error: unknown type 'SysError'`（`use` 不引入枚举类型）。
- **判定**：属 `.ai/bug-log.md` 既有「跨模块 `core::Result` 实例化缺口」（BUG-041 族，~730 行 `error: match requires an enum variable`）在 `std.sys`（`sys::SysError`）上的同源复现，不是 TC-0215 引入的回归。TC-0215 因此撤回 `main.mtm` 环境变量迁移，保留 `GetEnvironmentVariableA`（`docs/06-low-level-design.md` §8 表行与 ADR-0055 S2 进度已注明）。
- **状态**：`Fixed`（2026-12-29，TC-0219：随 `TC-0216` 补齐 manifest `"sys"` 别名与 `TC-0217`/`TC-0218` `StructReg.m_*` 动态扩容后，跨模块 `match Result(i64, sys::SysError)` 在 `compiler/src/main.mtm` 已可正常编译运行；全部 4 处 `GetEnvironmentVariableA` 已迁至 `env_read_lit`（包装 `sys::env_get` 并保证 NUL 结尾），删除死 extern，`verify.py --bootstrap` 全绿：C11 887/887、L2 693/693、固定点 `DC6D41F9301747BEF1E7BC0DBC90ED552030F5E494050968E40D4B68CA78F6A9`）
- **关联**：`TC-0215`、`TC-0216`、`TC-0217`、`TC-0218`、`TC-0219`、`BUG-041`、`docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md`、`compiler/src/main.mtm`

### BUG-110 L2 自举前端在多模块 `compiler` 构建中将跨模块枚举常量 `sys::StdStream::OUT` / `ERR` 误编为空指针解引用（`0xC0000005`），阻塞 `TC-0215` 收口

- **发现时间**：2026-12-29T06:51:00+08:00
- **位置**：`compiler/src/main.mtm`（`out_bytes`/`err_bytes` 调用 `sys::std_handle(sys::StdStream::OUT)` 与 `ERR`）与 `bootstrap/driver.asm`（`out_bytes PROC` / `err_bytes PROC`）
- **现象**：`python tools/verify.py --bootstrap` 全量测试 **864 PASS / 23 FAIL**（退出码 1）：`os_primitives_l2` 16/16 负例与 `unsafe_l2` 7/7 负例全部 `exit=3221225477`（`0xC0000005`）；直接运行 `bootstrap/l2_stage3.exe --compile` 或 `bootstrap/l2_stage3.exe -S -c out.asm tests/unsafe/err_deref_not_unsafe.mtm` 均以 `0xC0000005` 崩溃且无输出。反查生成的 `bootstrap/driver.asm`，`out_bytes PROC` 与 `err_bytes PROC` 在调用 `std_handle` 前直接发射 `mov rax, qword ptr [rax]`（此时 `rax == 0`，未载入枚举常量 `1`/`2`）。同一调用在单模块探针中编译运行均通过。
- **判定**：**代码缺陷**（L2 多模块构建下跨模块枚举常量解析缺口，与 `BUG-109` 属同源族）。`TC-0215` 白名单禁止修改 `compiler/src/codegen_x64.mtm`，故不在此卡直接修代码生成器。
- **状态**：`Fixed`（2026-12-29，TC-0216：`compiler/src/main.mtm` 在 `--manifest` 模式下记录每个含 `import "sys"` 的源单元并调用 `sr_register_import_alias` 登记 `"sys" -> dst_mmod=-1`；`bootstrap/driver.asm` 的 `out_bytes`/`err_bytes` 已正确发射 `mov rax, 1` / `mov rax, 2`，不再出现空指针解引用。注：随后复验暴露同源但独立的 `BUG-111`）
- **关联**：`TC-0215`、`TC-0216`、`BUG-109`、`BUG-111`、`docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md`

### BUG-111 L2 自举前端跨模块调用返回带负载枚举（如 `Result(i64, SysError)`）的函数时漏传隐藏 `sret` 指针，导致 `0xC0000005`

- **发现时间**：2026-12-29T07:08:00+08:00
- **位置**：`compiler/src/codegen_x64.mtm:15241`（导入跨模块函数时置 `cg.fn_nodes[fi] = -1`）、`3053`（`fn_payload_enum_ret_idx` 遇 `fn_node < 0` 直接返回 `-1`）、`7477`/`7742`（SysV / Win64 调用点判定 `sret`）
- **现象**：`TC-0216` 修复 `BUG-110` 后，`bootstrap/driver.asm` 的 `out_bytes`/`err_bytes` 已正确发射 `mov rax, 1`/`2`，但 `bootstrap/l2_stage2.exe` 与 `bootstrap/l2_stage3.exe` 在 `--compile` 与 `os_primitives_l2`/`unsafe_l2` 23 条报错用例上仍以 `0xC0000005` 崩溃；`l2_stage1.exe`（由 C11 编译）正常输出 `unknown option: --compile` 并退出 1。反查 `bootstrap/driver.asm` 的 `call write_file` 调用点：未分配并传入隐藏 `sret` 指针，而是把 `handle=1` 放进 `rcx`、`buf` 放 `rdx`、`count` 放 `r8`；而被调用的 `sys::write_file`（返回 16 字节 `Result(i64, SysError)`，C11 汇编确认 `mov [rbp-8], rcx` 为 `sret` 指针）尝试向 `[0x1]` 写入 `Result`，触发 `0xC0000005`。
- **判定**：**代码缺陷**（L2 `StructReg` 未跨模块传递带负载枚举 / 泛型 `Result` 返回的 `sret` 元数据；与 `BUG-109` 同源族）。
- **状态**：`Fixed`（2026-12-29，TC-0217：根因是 `compiler/matum.toml` 共含 1,074 个函数定义，超出 `compiler/src/codegen_x64.mtm` 中 `StructReg.m_*` 硬编码上限 `512` 导致 `sys::write_file` 被静默丢弃、`mono_refresh_dep_sigs` 无法刷新其 `sret` 签名；将 `sr.m_*` 13 个数组与 2 处上限判断扩至 `2048` 后，`driver.asm` 正确传递 `sret` 指针，`python tools/verify.py --bootstrap` 全绿：C11 887/887、L2 693/693、固定点 `D8666D5611F8B9CC211C933ED6459D02DE5AFF80B3095D1E8F438C5931EE5CE6`）
- **关联**：`TC-0215`、`TC-0216`、`TC-0217`、`BUG-109`、`BUG-110`

### BUG-112 `tests/fetch/test.py` 的 `closure_dir` 未先清理残留目录，可能偶发 `fetch/closure_registry` 失败

- **发现时间**：2026-12-29T08:20:00+08:00
- **位置**：`tests/fetch/test.py:39-40`
- **现象**：`TC-0220` 首次 `python tools/verify.py --bootstrap` 中 C11 为 886/887，仅 `fetch/closure_registry` 失败；紧接着单独重跑 `python tools/test.py -c fetch` 为 16/16，再次全量 `verify.py --bootstrap` 为 887/887。
- **判定**：**测试夹具非幂等缺陷**。`tests/fetch/test.py` 中 `path_dir`（第 48-49 行）会先 `shutil.rmtree(path_dir)`，但 `closure_dir`（第 39-40 行）只做了 `mkdir(parents=True, exist_ok=True)`，若工作目录残留 `.matum/deps/` 缓存，则期望 `fetched=` 的 `fetch/closure_registry` 会命中 `cached=`。
- **建议修法**：在 `tests/fetch/test.py:39` 创建 `closure_dir` 前补 `if closure_dir.exists(): shutil.rmtree(closure_dir)`。
- **状态**：`Fixed`（2026-12-29，TC-0228：在 `tests/fetch/test.py` 创建 `closure_dir` 前补 `if closure_dir.exists(): shutil.rmtree(closure_dir)`，与 `path_dir` 保持一致）
- **关联**：`TC-0220`、`TC-0228`、`tests/fetch/test.py`

### BUG-113 `tests/cfg/test.py` 的 C11 `noncfg_baseline_*` 静态哈希耦合了隐式加载的 `sys_win.mtm`

- **发现时间**：2026-12-29T09:00:00+08:00
- **位置**：`tests/cfg/test.py:143-152`
- **现象**：`TC-0223` 在 `src/lib/sys_win.mtm` 新增 `__sys_process_id` 与 `__sys_path_kind` 后，`cfg/noncfg_baseline_hw` 与 `cfg/noncfg_baseline_multi`（C11 后端）失败，而 L2 后端两个哈希完全未变。
- **判定**：**测试基线耦合缺陷**。C11 后端会发射隐式引入的 `sys_win.mtm` 函数符号，故任何 `std.sys` 扩展都会改变 `HelloWorld.mtm` 等无 `#[cfg]` 程序的 C11 `-S` 汇编 SHA-256。
- **建议修法**：后续可改为不依赖 `sys_win.mtm` 的独立无 `#[cfg]` 夹具或改做语义/符号对比；本轮经用户批准（选项 A）先更新 C11 两个基线 SHA-256。
- **状态**：`Fixed`（2026-12-29，TC-0229：C11 侧 `noncfg_baseline_hw` / `noncfg_baseline_multi` 改为只对用户 `PROC..ENDP` 块计算精确 SHA-256，与隐式加载的 `sys_win.mtm` 彻底解耦；L2 侧整文件 SHA-256 保持不变）
- **关联**：`TC-0223`、`TC-0214`、`TC-0229`、`tests/cfg/test.py`

### BUG-114 macOS 宿主 `std.sys` Darwin 布局错位、旧面无 `O_CREAT`、`sys_exec_ptr` 与 L2 git 缺失诊断偏离

- **发现时间**：2026-12-29T18:30:00+08:00
- **位置**：`src/lib/sys_darwin.mtm`（`__sys_path_kind` / `__sys_dir_next`）、`src/lib/sys.mtm`（`file_copy_cstr` / `sys_file_open_write` / `sys_exec_ptr`）、`compiler/src/pkg_fetch.mtm`（`pf_run_capture`）、`tests/cfg/test.py`（`extract_user_procs` / `base_hashes`）
- **现象**：macOS 11.7.11 宿主重建后全量基线 **798/858**（4 套件 60 FAIL）：`std_sys` 12/16、`compiler_pkg` 22/31、`sys_exec` 0/1、`cfg` 44/46；L2 全量另有 `git/matum_git_missing` 失败（`git command failed` 而非 `git is not available`）。
- **判定**：**代码缺陷 + 测试平台化缺口**。
  1. clang SDK 的 64-bit ino_t 布局为 `st_mode@4`、`d_type@20`、`d_name@21`（链接 `_lstat$INODE64`/`_readdir$INODE64`），但 Matum 裸 `_lstat`/`_readdir` 实际走 legacy 32-bit ino_t 布局（`st_mode@8`、`d_type@6`、`d_name@8`）；本机探针与 clang `offsetof` 双证。
  2. `sys_file_open_write` 与 `file_copy_cstr` 用 `WRITE_TRUNCATE`，Darwin/Linux 无 `O_CREAT`，与 Windows `CREATE_ALWAYS` 不等价，连带 `compiler/src/main.mtm` 的 `write_all_file` 写 `-S` 失败。
  3. `sys_exec_ptr` 实现走 `spawn_argv`，偏离 TC-0215 与 `docs/06-low-level-design.md` §8 的 `spawn_shell` 契约，POSIX 上 `sys_exec("exit 0")` 返回 127。
  4. `tests/cfg/test.py` 的 `extract_user_procs` 与基线哈希只覆盖 Windows MASM，macOS Tatum 形态报 `MISSING_PROC`；L2 `pf_run_capture` 经 `/bin/sh -c` 时显式路径缺失仍返回 shell 127。
- **状态**：`Fixed`（2026-12-29，TC-0231：按 legacy ABI 偏移、调用点 `WRITE_CREATE`、`sys_exec_ptr` 回归 `__sys_spawn_shell`、`pf_cmd_first_exe_missing` 入口检查、`tests/cfg/test.py` 增补 Tatum 分支与平台基线；`python3 tools/verify.py --bootstrap` → **VERIFY OK**，C11 858/858、L2 固定点 `146F3F3E…`、L2 682/682）
- **关联**：`TC-0231`、`TC-0215`、`TC-0229`、`ADR-0055`、`tests/std_sys/test.py`、`tests/cfg/test.py`、`tests/git/test.py`

### BUG-115 Windows 下 `sys_exec/exec_and_io` 调用不存在可执行文件返回 `1` 而非 `-1`

- **发现时间**：2026-12-30T02:17:00+08:00
- **位置**：`tests/sys_exec/exec_and_io.mtm`、`src/lib/sys.mtm` / `src/lib/sys_win.mtm`
- **现象**：`python tools/verify.py` 全量回归与单独运行 `python tools/test.py -c sys_exec` 均失败（0/1）；实测 `build/debug/matumc.exe -o build/tmp_sys_exec.exe tests/sys_exec/exec_and_io.mtm` 运行输出中，`sys_exec("non_existent_matum_tool_12345.exe")` 返回 `1` 并向 stderr 打印 `'non_existent_matum_tool_12345.exe' is not recognized as an internal or external command...`，而用例期望 `-1` 且无该行输出。
- **判定**：**基线既有缺陷**（与 `TC-0250` 的 SSA/IR 改动无关；疑为 `TC-0231` 将 `sys_exec_ptr` 回归 `__sys_spawn_shell` 后 Windows `cmd /c` 行为差异）。
- **建议修法**：单独开卡核对 `docs/06-low-level-design.md` §8 对 Windows `sys_exec` 的契约口径（直调 `CreateProcessA` 返回 `-1`，还是走 `cmd /c` 并对齐 `exec_and_io.mtm`）。
- **状态**：`Fixed`（`TC-0251`：在 `tests/sys_exec/test.py` 新增 `_windows_exec_case()`，镜像 `_posix_exec_case()`，为不存在命令追加 `2>nul` 隔离 cmd.exe 诊断并期望精确退出码 `1`，遵循 `docs/06-low-level-design.md` §8 的 `__sys_spawn_shell` 契约）
- **关联**：`TC-0231`、`TC-0215`、`TC-0251`、`tests/sys_exec/test.py`

### BUG-116 `python tools/verify.py` 全量并发下 `compiler_pkg/self_compile_fixed_point` 失败（独立 L2 固定点通过）

- **发现时间**：2026-12-30T02:17:00+08:00
- **位置**：`tests/compiler_pkg/test.py`（`compiler_pkg/self_compile_fixed_point`）
- **现象**：`python tools/verify.py`（6 路并发，Debug `matumc.exe`）中 `compiler_pkg` 为 **30/31**，仅 `self_compile_fixed_point` 失败（耗时 144.5s）。随后独立运行 `python tools/bootstrap.py --mode l2`（Release `matumc.exe`）**完全通过**，`l2_stage2.exe` 与 `l2_stage3.exe` 的 SHA-256 均为 `42C1AD4F6BED816D8BCF9BB47161B255449EE335964CC0CC7B531BAD624554EB`（12 模块二进制固定点）。
- **判定**：**确定性失败，非并发超时**。串行运行 `python tools/test.py -c compiler_pkg` 仍 30/31；定位到 `self_modules` 显式把 `src/lib/sys.mtm` 置于 `unit 0`（`in_is_lib[0]=0`）时，`s2` 调用 `tatum-link` 会丢失 `-L "..." ... -l kernel32` 尾部参数（即使 `LIB=""` 也丢失 `-l kernel32`），报错 `The system cannot find the path specified. / error: tatum-link failed`。移除该冗余显式前置项后（改由 `main.mtm` 按 `import "sys"` 自动解析 `sys.mtm` + 平台单元 `in_is_lib=1`，与 `compiler/matum.toml` 一致），`s2 == s3` 二进制固定点通过（`7E62F8C988250EE7702EC845881EEC94B55B17FF29D938DA0BC56A8F9FA0E17D`）。底层 `unit 0 = sys.mtm` 误编问题另记 `BUG-117`。
- **建议修法**：`tests/compiler_pkg/test.py` 从 `self_modules` 移除冗余显式 `src/lib/sys.mtm`；底层问题在 `BUG-117` 单独跟进。
- **状态**：`Fixed`（`TC-0251`）
- **关联**：`TC-0250`、`TC-0251`、`BUG-117`、`tests/compiler_pkg/test.py`

### BUG-117 显式将 `src/lib/sys.mtm` 作为 CLI `unit 0` 传入时，`s2` 的 `run_tatum_link` 丢失 `-L ... -l kernel32`

- **发现时间**：2026-12-30T02:34:00+08:00
- **位置**：`compiler/src/main.mtm`（`run_tatum_link` / CLI 多文件单元 `in_is_lib` 处理）
- **现象**：以 `build/compiler_pkg_test.exe`（`s1`）直编 12 文件（`src/lib/sys.mtm` 置 `unit 0`，`diag..main` 置 `1..11`）产出 `s2`（1470464 字节）。`s2` 编译 `HelloWorld.mtm -o ...` 时传给 `tatum-link` 的参数尾部缺失全部 `-L "..." ... -l kernel32`（即使 `LIB=""` 也缺失 `-l kernel32`）；对照：`--manifest compiler/matum.toml` 产出 `m2`（同为 1470464 字节）以及去掉显式 `src/lib/sys.mtm` 的 11 文件直编 `s2_alt`（同为 1470464 字节）均正常传递 `-L ... -l kernel32`。
- **判定**：**已定位并根治**（`TC-0252`）：`mod_idx == 0` 在 `StructReg.m_sidx` 中编码为 `-1 - 0 = -1`，与 `src/lib` 哨兵 `-1` 碰撞（`compiler/src/codegen_x64.mtm:15499`），导致 `cg.fn_ext_mod[qi] == -1`。`resolve_call_fn`（`codegen_x64.mtm:5272`）按 `fn_ext_mod == qm` 查找失败（`-1 != 0`），`env_read_lit` 退化为 3 参数非 sret 调用（丢失 `Result(i64, SysError)` 隐藏 `sret` 指针），破坏 `run_tatum_link` 参数。已在 `codegen_x64.mtm:5272` 补齐 `qm == 0 && qi >= cg.fn_local_count && fn_ext_mod == -1` 匹配。
- **建议修法**：见 `TC-0252`。
- **状态**：`Fixed`（`TC-0252`）
- **关联**：`BUG-116`、`TC-0251`、`TC-0252`、`compiler/src/codegen_x64.mtm`

### BUG-118 Windows 下 L2 编译器（`l2_stage1`/`l2_stage2`）运行 `tests/git` 为 `1/8`（报 `git is not available`）

- **发现时间**：2026-12-30T02:51:00+08:00
- **位置**：`compiler/src/pkg_fetch.mtm`（`pf_run_capture`） / `src/lib/sys_win.mtm`（`__sys_spawn`）
- **现象**：`python tools/verify.py --bootstrap` 中 C11 全量 `916/916 PASS`（含 `git 8/8`），L2 12 模块固定点通过（`10B2E91396453D31738845B13D4D29E7717845F2B8C716A319C4580C99240D38`），L2 全量 **697/704**，仅 `git` 套件 **1/8**（`git/matum_git_missing` PASS，其余 7 条报 `git clone ... failed: git is not available`）。直接跑 `bootstrap/l2_stage1.exe`（由 C11 编译产出）同样复现 `git 1/8`。
- **判定**：**代码缺陷**（`pf_cmd_first_exe_missing` 首 token 解析未区分引号内外空格）。`compiler/src/pkg_fetch.mtm:337` 原为 `if (c == 0 || c == 32 || c == 9) { break; }`，当 `cmdline` 以引号包裹含空格的 Windows 路径（如 `"C:\Program Files\Git\cmd\git.exe" ...`）时，`quoted == 1` 仍在空格处提前截断为 `C:\Program`，`pf_path_kind` 返回 `0` 导致 `pf_run_capture` 未启动进程即返回 `-1`。
- **修复**：改为 `if (c == 0) { break; }` + `if (quoted == 0 && (c == 32 || c == 9)) { break; }`，仅在引号外按空格/制表符终止首 token。
- **状态**：`Fixed`（2026-12-30，`python tools/verify.py --bootstrap` 全绿：C11 916/916、L2 固定点 `C518038F…`、L2 704/704 含 `git 8/8`）
- **关联**：`TC-0252`、`tests/git/test.py`、`compiler/src/pkg_fetch.mtm`

### BUG-119 双前端仍接受枚举变体旧点号写法 `Color.RED`（`exit=0`）

- **发现时间**：2026-12-30T06:55:00+08:00
- **位置**：`src/parser.c` / `compiler/src/parser.mtm`（枚举变体静态限定符解析）
- **现象**：回溯 git 历史（`735d8a7` / `943e741`，`TC-0027` / `TC-0028`）复测最小用例 `enum Color { RED, GREEN } function main(): i32 { let c: Color = Color.RED; return 0; }`，当前 `build/debug/matumc.exe` 与 `bootstrap/l2_stage3.exe` 均返回 `exit=0` 且无任何诊断；对比模块别名旧点号写法（`a.Point` / `a.value`）已被 `modules/test_compat_exit_base`、`modules/test_compat_exit_new_type`、`modules/legacy_dot_hint` 正确拒绝。
- **判定**：**发现的不一致**（`ADR-0017` 已将静态限定符统一为 `::`，但枚举变体 `.` 写法在双前端仍被放行）。本次任务仅补充负面回归用例、不改编译器代码，故只记账不动手。
- **建议修法**：确认 `ADR-0017` 是否要求对枚举变体 `.` 同样兼容退出；若要求，单开任务卡在双前端同步报错并补充 `compile_error` 用例。
- **状态**：`Fixed`（2026-12-30，双前端同步新增 `error_enum_dot` / `emit_enum_dot_error` 并迁移 `tests/limits/test_many_symbols.mtm:20014` 为 `E::V4999`；新增回归用例 `modules/test_compat_exit_enum_dot`；`python tools/verify.py --bootstrap` 全绿：C11 `975/975`、L2 固定点 `EBAF0184…69CDA`、L2 `748/748`）
- **关联**：`ADR-0017`、`TC-0027`、`TC-0028`

---

## 汇总

| 状态 | 编号 |
| --- | --- |
| `Open` | （无） |
| `Fixed` | BUG-149、BUG-148、BUG-147、BUG-146、BUG-145、BUG-144、BUG-143、BUG-142、BUG-141、BUG-140、BUG-139、BUG-138、BUG-137、BUG-136、BUG-135、BUG-134、BUG-133、BUG-132、BUG-131、BUG-130、BUG-129、BUG-128、BUG-127、BUG-126、BUG-125、BUG-124、BUG-123、BUG-122、BUG-120、BUG-119、BUG-118、BUG-117、BUG-115、BUG-116、BUG-093、BUG-099、BUG-106、BUG-102、BUG-097、BUG-088、BUG-087、BUG-114、BUG-108、BUG-107、BUG-113、BUG-112、BUG-109、BUG-111、BUG-110、BUG-105、BUG-104、BUG-103、BUG-100、BUG-101、BUG-098、BUG-096、BUG-095、BUG-094、BUG-090、BUG-092、BUG-091、BUG-077、BUG-089、BUG-086、BUG-084、BUG-085、BUG-080、BUG-001、BUG-002、BUG-005、BUG-006、BUG-007、BUG-008、BUG-009、BUG-010、BUG-011、BUG-012、BUG-013、BUG-014、BUG-016、BUG-017、BUG-018、BUG-019、BUG-020、BUG-021、BUG-022、BUG-023、BUG-024、BUG-025、BUG-026、BUG-027、BUG-028、BUG-029、BUG-030、BUG-031、BUG-032、BUG-033、BUG-034、BUG-035、BUG-036、BUG-037、BUG-038、BUG-039、BUG-040、BUG-041、BUG-042、BUG-043、BUG-044、BUG-045、BUG-046、BUG-047、BUG-048、BUG-049、BUG-050、BUG-051、BUG-052、BUG-053、BUG-054、BUG-055、BUG-056、BUG-057、BUG-058、BUG-059、BUG-060、BUG-061、BUG-062、BUG-063、BUG-064、BUG-065、BUG-066、BUG-067、BUG-068、BUG-069、BUG-070、BUG-071、BUG-072、BUG-073、BUG-074、BUG-075、BUG-076、BUG-078、BUG-079、BUG-081、BUG-082、BUG-083 |
| `Degraded` | BUG-003、BUG-004、BUG-015 |
| `Won't fix` | （无） |

### BUG-120 L2 `codegen_x64.mtm` 对 `pointer(MaybeUninit(Pair))` 的两层嵌套字段赋值 `q.value.a / q.value.b` 偏移错位

- **状态**：`Fixed`（2026-12-30，`mono_expand_type_use` 与其 `gen_role == 2` 调用点兼容 `ptr_depth > 0 && elem_tok >= 0`；回归测试 `definite_init/ok_m4a_maybe_uninit_layout` 直接断言 `q.value.a = 15; q.value.b = 5;`）
- **发现时间**：2026-12-30（`TC-0268` / `ADR-0061` M4a 复验）
- **现象**：在 `tests/definite_init/ok_m4a_maybe_uninit_layout.mtm` 中，通过 `q: pointer(MaybeUninit(Pair))` 执行 `q.value.a = 15; q.value.b = 5;` 后，C11 输出 `mp.value.a + mp.value.b == 20`，而 L2 `l2_stage3.exe` 输出 `5`（`a` 与 `b` 写偏/覆盖）。改为整体结构体写入 `q.value = pv;` 后双前端均输出 `20`。
- **位置**：`compiler/src/codegen_x64.mtm`（`mono_expand_type_use` 与其 `gen_role == 2` 调用点）。
- **判定**：代码缺陷（双前端行为不一致，I-05）：`compiler/src/parser.mtm` 解析 `pointer(Generic(Arg))` 时将泛型基名写入 `elem_tok` 并保持 `type_tok = -1`，而 `codegen_x64.mtm` 仅扫描并改写 `type_tok >= 0`，导致 `q` 的 `loc_struct_idx` 为 `-1`，`q.value.a` / `q.value.b` 均落到默认偏移 0、宽度 8 字节。
- **修法**：在 `mono_expand_type_use` 与其 `gen_role == 2` 调用点兼容 `np.ptr_depth > 0 && np.elem_tok >= 0`，展开后按 `ptr_depth > 0` 写回 `elem_tok`。


### BUG-121 多份受控文档仍残留已移除的 `build.ps1` / `test.ps1` / `verify.ps1` 与旧工具链描述

- **status**: Fixed（2026-12-30，L0 文档校准：对齐 18 份受控文档现行入口至纯 Python 3 `tools/*.py` 与 `tests/<suite>/test.py`，并逐一 `doc_version.py --bump` +0.1；历史排障与里程碑记录保留历史注记）
- **severity**: Low（文档一致性漂移，不影响编译/测试）
- **discovered**: 2026-12-30（用户审阅 `docs/04-tech-selection.md` 后全仓核查）
- **location**: `docs/01-charter.md`、`docs/02-glossary.md`、`docs/03-requirements.md`、`docs/05-high-level-design.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`、`docs/09-operations.md`、`docs/plan/roadmap.md`、`docs/process/*.md`、`docs/reference/bootstrap-guide.md`
- **evidence**: 仓库已于 `TC-0182` 全量迁为纯 Python 3 入口并移除全部 `.ps1`（`Get-ChildItem -Filter "*.ps1" -Recurse -Depth 2` 为 0 个），但上述受控文档仍把 `.\build.ps1` / `.\test.ps1` / `.\verify.ps1` / `test.ps1` 写成现行入口。`docs/04-tech-selection.md` 已在本次校准（升版 `0.13`）。
- **resolution**: 批量将上述 18 份受控文档中的现行入口与测试说明对齐为 `python tools/build.py` / `python tools/test.py` / `python tools/verify.py` / `python tools/bootstrap.py` / `tests/<suite>/test.py`（`build/debug|release/matumc[.exe]`），历史记录（如 `09-operations.md` §4/§4.1 与 `roadmap.md` G1 历史达成说明）显式标注历史属性，未触碰历史日志 `development-log.md` 与已接受 ADR。

### BUG-122 L2 跨单元导入重载函数丢失参数签名与 `__ov` 修饰

- **发现时间**：2026-12-30T09:24:00+08:00
- **位置**：`compiler/src/codegen_x64.mtm:15709-15756`
- **现象**：当 `src/lib/alloc.mtm` 新增同名重载 `alloc_raw(a: LinearArena, ...)` 时，L2 在 `alloc` 单元将两者均修饰为 `alloc_raw__ov...`，但在消费单元 `tests/allocator/test_alloc_layer_vec.mtm` 中 `dereference(cg.fn_nodes + fi) = -1` 且 `cg.fn_is_overloaded = 0`，发出裸调用 `alloc_raw`，导致 `tatum-link: error[LK005]: undefined symbol 'alloc_raw'`。
- **判定**：代码缺陷（双前端能力差异，I-05）。
- **状态**：`Fixed`（2026-12-30，`TC-0271`：`StructReg` 新增 `m_ov_off`/`m_ov_len` 以 `|` 分隔记录参数标签；导入时按同 `m_sidx` 同名检测 `fn_is_overloaded`；`ab_fn_name` 与 `EXTERN` 发射走 `__ov_<tags>`；`resolve_extern_sr_call` 支持跨单元多候选签名匹配。回归：`modules/test_cross_module_overload`，`python tools/verify.py --bootstrap` 全绿：C11 `1024/1024`、L2 固定点 `CFD5554B…`、L2 `797/797`）
- **建议修法**：在 L2 的 `StructReg` 导入函数元数据中同步 `is_overloaded` 与修饰名（或参数类型签名）。
- **关联**：`TC-0270`、`TC-0271`、`ADR-0062`

### BUG-123 泛型约束 `A: Trait` 语法暂不支持命名空间限定名 `A: ns::Trait`

- **发现时间**：2026-12-30T09:18:00+08:00
- **位置**：`src/parser.c` / `compiler/src/parser.mtm`（泛型类型参数约束解析）
- **现象**：`unsafe function on_irq[A: alloc::NonBlockingAllocator](a: A)` 报错 `expected ], got '::' (SCOPE)`。
- **判定**：代码缺陷/语法缺口（跨模块命名空间内 `trait` 不能以限定名直接用于下游泛型约束）。
- **状态**：`Fixed`（2026-12-30，`TC-0271`：双前端约束解析支持 `ident ('::' ident)*`，C11 经 `join_qualified_name` + `resolve_type_symbol` 解析，L2 `mono_tp_name_tok`/`mono_tp_bound_tok` 跳过 `::` 段并取最末段 trait token。回归：`allocator/test_qualified_trait_bound`）
- **建议修法**：允许泛型约束位置解析 `ident ('::' ident)*` 并在 `module.c` / L2 命名空间解析中重写。
- **关联**：`TC-0270`、`TC-0271`、`ADR-0062`

### BUG-124 C11 SSA 双发射漏绑无负载枚举局部变量且 `lower_binop` 未清理残留 `cx->ssa_last`

- **发现时间**：2026-12-31T09:50:00+08:00
- **位置**：`src/ir/irgen.c`（`lower_var_decl` 的 `AST_ENUM_VARIANT` 分支；`lower_binop` 浮点与整数/枚举路径）
- **现象**：26 个语言套件 `-O0` vs `-O1` 差分验证中，`tests/datatypes/test_enum2.mtm` 在 `-O0` 下返回 `1113`，在 `-O1` 下返回 `1112`。`--ssa` 显示 `if (c == Color::RED)` 误发射 `br RED`（值 `0`），`--ssa-opt` 将其常量折叠为恒假分支，漏执行 `result = 1`。
- **判定**：**代码缺陷**（C11 前端 SSA 双发射缺陷）。
  1. `lower_var_decl`（`AST_ENUM_VARIANT` 分支）对无负载枚举局部变量未调用 `ssa_bind_local` 绑定 SSA 值（带负载枚举亦未置 `incomplete = 1`）。
  2. `lower_binop` 在 `ssa_a`/`ssa_b` 无效导致未发射 SSA `IR_BINOP` 时，缺少 `else if (cx->ssa_on)` 分支清空 `cx->ssa_last` 并置 `incomplete = 1`，致使右操作数 `ssa_b`（`Color::RED`）残留并泄漏至外层 `if`。
- **状态**：`Fixed`（2026-12-31T09:56:00+08:00，提交 `6b77536`，`TC-0299`）
  - 回归用例：`ir_ssa/test_opt_o1_enum`（`-O1` 运行 `tests/datatypes/test_enum2.mtm` 返回 `1113`）。
  - 验证：26 套件 `-O0` vs `-O1` 差分 `passed=204, failed=0, skipped=203`；`python tools/verify.py` 全绿（60 suites | 1128/1128 passed | 0 failed）。
- **关联**：`TC-0299`、`ADR-0029`、`SESSION-20261231-15`

### BUG-125 `--manifest` 多模块编译路径未传递 `unit_user_stmt_start` 及 SSA / `-O1` 开关

- **发现时间**：2026-12-31T10:11:00+08:00
- **位置**：`src/main.c`（`--manifest` 单元编译循环，`codegen_generate` 调用前）
- **现象**：执行 `matumc -O1 --manifest tests/multimod/pkg_ok/matum.toml -c ... -o ...` 或 `matumc -O1 --manifest compiler/matum.toml -o ...` 时，`-O1` 产物与 `-O0` 完全相同（`stage1_o0.exe` 与 `stage1_o1.exe` SHA-256 均为 `614247c2fc1c9bf03c472a6617e6bfb79b3eae12b077a796d2f324de51c06a68`，`app.asm` 均为 `854,970` B，`core_mod.asm` 均为 `2,412` B）。
- **判定**：**代码缺陷**（已入库多模块驱动层漏接参数）。`--manifest` 路径未调用 `codegen_set_ssa_codegen` / `codegen_set_ssa_regalloc_codegen` 且未调用 `codegen_set_ir_dump(..., unit_user_stmt_start)`，导致 `g_user_stmt_start` 停留在默认值 `-1`、所有模块 `IrFunc.from_input == 0`，SSA 构建/优化/寄存器分配发射与 `--ssa-codegen` 在多模块模式下均静默空跑。
- **状态**：`Fixed`（2026-12-31T10:21:00+08:00，工作区待提交，`TC-0300`）
  - 回归用例：`ir_ssa/test_opt_o1_manifest`（验证 `tests/multimod/pkg_ok/matum.toml` 在 `-O1` 下运行输出 `42` 且 `app.asm` 与 `-O0` 不同）。
  - 验证：修复后 `multimod/pkg_ok` 的 `app.asm` 由 `854,970` B 降至 `410,375` B、`core_mod.asm` 由 `2,412` B 降至 `2,290` B；`python tools/verify.py` 全绿（60 suites | 1129/1129 passed | 0 failed）。
- **关联**：`TC-0298`、`TC-0300`、`SESSION-20261231-16`

### BUG-126 `ssa_lower_to_ir_with_meta` 丢失跨模块外部调用元信息导致链接 `LK005`

- **发现时间**：2026-12-31T10:14:00+08:00
- **位置**：`src/ir/ssa.c`（`ssa_lower_to_ir_with_meta` 的 `IR_CALL` 与 `IR_LEA (IRV_FUNC)` 分支）
- **现象**：修复 `BUG-125` 后执行 `matumc -O1 --manifest compiler/matum.toml -o stage1_o1.exe`，链接失败：`tatum-link: error[LK005]: undefined symbol 'tokens__buf_eq_lit'`。
- **判定**：**代码缺陷**（已入库 SSA 降级缺陷）。`ssa_lower_to_ir_with_meta` 仅在 `meta->funcs` 定义表中查找被调函数元信息；跨模块外部函数不在本单元定义表中，未命中时 `sym_is_user` / `sym_plain_extern` / `sym_overloaded` / `sym_export_name` / `call_abi` 全部丢失，导致发射裸调用名 `tokens__buf_eq_lit` 而非 `matum_fn_tokens__buf_eq_lit`。
- **状态**：`Fixed`（2026-12-31T10:21:00+08:00，工作区待提交，`TC-0300`）
  - 新增 `ssa_apply_call_meta` 助手：先查 `meta->funcs`，未命中时回查调用者原始 `IrFunc->code` 的 `IR_CALL` / `IR_LEA (IRV_FUNC)` 指令拷贝元信息。
  - 验证：`stage1_o1.exe` 12 模块编译链接通过（无 `LK005`）；`python tools/verify.py` 全绿（60 suites | 1129/1129 passed | 0 failed）。
- **关联**：`TC-0300`、`ADR-0029`、`SESSION-20261231-16`

### BUG-127 `lower_logical` 嵌套 `&&`/`||` 时将终结符误写进旧 `right_idx` 而非 `cx->ssa_cur`

- **发现时间**：2026-12-31T10:33:00+08:00
- **位置**：`src/ir/irgen.c:3326-3330`（`lower_logical`）
- **现象**：`-O1 --manifest compiler/matum.toml` 编译出的 `stage1_o1.exe` 执行 `--tokens hello_ok.mtm` 在 5s 内超时；单模块混链二分显示 `only driver = O1` 触发 `0xC0000005` AV、`only lexer = O1` 将所有小写字母误判为 `SYMBOL`、`only parser = O1` 报 `unexpected top-level token`。`--ssa` 转储 `lexer::is_alpha` 显示 `block5` 提前发射 `br %t5, block6, block7`（`%t5` 未定义），而右侧子表达式 `c <= 122` 所在的 `block9`–`block12` 成为不可达孤儿块并在 `--ssa-opt` 中被消除。
- **判定**：**代码缺陷**（已入库 C11 前端 SSA 双发射缺陷）。当 `node->right` 本身包含控制流（如嵌套 `&&`/`||`）时，`lower_expr(cx, node->right)` 会新建块并切换 `cx->ssa_cur`，但外层 `lower_logical` 仍将分支终结符写入 `&sf->blocks[right_idx]` 而非 `cx->ssa_cur`。
- **状态**：`Fixed`（2026-12-31T10:40:00+08:00，`TC-0301`）
  - 回归用例：`ir_ssa/test_opt_o1_nested_logical`（`-O1` 运行返回 `1110`）。
  - 验证：`only lexer = O1_fixed` 从 `rc=1`（小写字母全拆成 `SYMBOL`）恢复为 **`rc=0, len=290`**；`alpha_o1` 返回 `1110` 且 `--ssa` 无孤儿块。
  - 剩余独立问题：`only driver = O1_fixed` 与 `only parser = O1_fixed` 仍触发 `0xC0000005`（`rc=3221225477`）AV 崩溃，待下一卡 `TC-0302` 排查。
- **关联**：`TC-0301`、`ADR-0029`

### BUG-128 C11 SSA 双发射未将 `AST_ASM` 标为 `incomplete` 且优化/内联未跳过 `incomplete` 函数

- **发现时间**：2026-12-30T05:07:36+08:00（补登自提交 `5d904cb`）
- **位置**：`src/ir/irgen.c`、`src/ir/ssa.c`
- **现象**：含内联汇编 `AST_ASM` 的函数在 SSA 降级中丢失汇编块（导致 `asm` 11/13 与 `freestanding/atalanta_reject_asm` 失败）；SSA 优化与叶函数内联未跳过 `incomplete` 函数（导致 `std_sys/sys_time` 与 `std_sys/sys_timeout` 失败）。
- **判定**：代码缺陷（SSA 完整性守卫缺失）。
- **状态**：`Fixed`（2026-12-30T05:07:36+08:00，提交 `5d904cb`，`TC-0259`）
- **关联**：`TC-0259`、`TC-0302`

### BUG-129 C11 SSA 未拦截 `panic`/非默认 ABI/`plain extern` 调用且降级未拷贝符号名指针

- **发现时间**：2026-12-30T04:46:05+08:00（补登自提交 `32272fe`）
- **位置**：`src/ir/irgen.c`、`src/ir/ssa.c`
- **现象**：`lower_panic()` 以及非默认 ABI / `plain extern` / `export_name` 调用未被标为 `incomplete`；`ssa_validate_program()` 未跳过 `incomplete` 函数；`ssa_lower_to_ir_with_meta()` 未拷贝 `sym_name` / `sym_export_name` 存在悬垂指针风险。
- **判定**：代码缺陷（SSA 对齐与内存安全缺陷）。
- **状态**：`Fixed`（2026-12-30T04:46:05+08:00，提交 `32272fe`，`TC-0258`）
- **关联**：`TC-0258`、`TC-0302`

### BUG-130 x64 负 64 位立即数加载误零扩展、SSA 窄整数常量折叠未截断及 `i128`/结构体/枚举守卫缺失

- **发现时间**：2026-12-30T04:36:08+08:00（补登自提交 `23712e7`）
- **位置**：`src/backend/x64_ir.c`、`src/ir/irgen.c`、`src/ir/ssa.c`
- **现象**：`emit_load_scalar` 加载负 64 位立即数发生零扩展错误；SSA `IR_MOVE` / `IR_CAST` 常量折叠未对 `i32`/`u32`/窄整数截断；`i128`/`u128`、sret、非标量参数、枚举构造、`match`、`?` 等未加守卫；5 处 SSA 绑定/存储/返回发射位于 `convert_to()` 之前。
- **判定**：代码缺陷（后端与 SSA 类型/语义守卫缺陷）。
- **状态**：`Fixed`（2026-12-30T04:36:08+08:00，提交 `23712e7`，`TC-0257`）
- **关联**：`TC-0257`、`TC-0302`

### BUG-131 SSA 降级 `IR_STORE_IND`/`IR_ELEM_ADDR` 操作数映射错误且常量传播/DCE 未避开别名与全局变量

- **发现时间**：2026-12-30T04:21:17+08:00（补登自提交 `23f0118`）
- **位置**：`src/ir/irgen.c`、`src/ir/ssa.c`
- **现象**：`ssa_lower_to_ir_with_meta` 中 `IR_STORE_IND`/`IR_ELEM_ADDR` 操作数映射错误；常量传播与 DCE 未跳过别名/全局变量，叶内联未排除数组操作；`IRV_LOCAL`/`IRV_GLOBAL` 元信息丢失。
- **判定**：代码缺陷（SSA 降级与优化正确性缺陷）。
- **状态**：`Fixed`（2026-12-30T04:21:17+08:00，提交 `23f0118`，`TC-0256`）
- **关联**：`TC-0256`、`TC-0302`

### BUG-132 C11 `--ssa-codegen` 缺少 `incomplete` 守卫、字符串实参双发射与数组操作数降级缺陷

- **发现时间**：2026-12-30T03:15:53+08:00（补登自提交 `ad5a7a6`）
- **位置**：`src/codegen.c`、`src/ir/irgen.c`、`src/ir/ssa.c`、`src/ir/ssa.h`
- **现象**：`codegen_splice_ssa_funcs` 未跳过 `incomplete` 函数；`build_call_args` 未双发射字符串实参；`ssa_lower_to_ir_with_meta` 未拷贝 `IR_LOCAL_DECL`；叶内联 `ssa_find_func` 未匹配 `sym_overload_index`；`IR_LOAD_ARR`/`IR_STORE_ARR` 操作数降级有误。
- **判定**：代码缺陷（SSA 双发射与降级缺陷）。
- **状态**：`Fixed`（2026-12-30T03:15:53+08:00，提交 `ad5a7a6`，`TC-0253`）
- **关联**：`TC-0253`、`TC-0302`

### BUG-133 模块可见性仅凭布尔 `in_same_package` 判定，未按 `[package].id` 隔离跨包访问

- **发现时间**：2026-12-30T04:07:18+08:00（补登自提交 `e4793e4`）
- **位置**：`src/module.c`
- **现象**：`Module.in_same_package` 布尔标志无法区分不同包，导致 `module_can_use_target()` 与 `symbol_accessible()` 缺少基于 `[package].id` 的精确隔离。
- **判定**：代码缺陷（包可见性边界不严）。
- **状态**：`Fixed`（2026-12-30T04:07:18+08:00，提交 `e4793e4`，`TC-0255`）
- **关联**：`TC-0255`、`TC-0302`

### BUG-134 L2 Darwin 后端未初始化运行时全局变量未发射进 `.bss` 段

- **发现时间**：2026-12-29T22:53:50+08:00（补登自提交 `a82cd32`）
- **位置**：`compiler/src/codegen_x64.mtm`
- **现象**：L2 Darwin 运行时未初始化全局变量（`__mtm_argc`..`__mtm_cmdline`）未切入 `section .bss` 且在 `times` 初始化缓冲前未切回 `section .data`。
- **判定**：代码缺陷（Darwin 段属性与双前端一致性问题）。
- **状态**：`Fixed`（2026-12-29T22:53:50+08:00，提交 `a82cd32`，`TC-0238`）
- **关联**：`TC-0238`、`TC-0302`

### BUG-135 C11 Darwin 后端仍沿用旧绕过方案，未在 `darwin_file_trailer` 恢复 zerofill `.bss` 段

- **发现时间**：2026-12-29T22:17:44+08:00（补登自提交 `09e0582`）
- **位置**：`src/backend/backend_gas.c`
- **现象**：`tatum TC-469` 修复后，C11 Darwin 后端仍保留 `darwin_bss_section()` 绕过方案，未在 `darwin_file_trailer()` 恢复 `section .bss`（Mach-O `__DATA.__bss` `S_ZEROFILL`）。
- **判定**：代码缺陷（遗留绕过未清理导致段类型不符）。
- **状态**：`Fixed`（2026-12-29T22:17:44+08:00，提交 `09e0582`，`TC-0237`）
- **关联**：`TC-0237`、`RISK-28`、`TC-0302`

### BUG-136 `semver_range_matches` 预发布版本匹配范围过宽，未限定同子句与同 `(M,m,p)` 元组

- **发现时间**：2026-12-29T21:41:40+08:00（补登自提交 `0d6dadf`）
- **位置**：`src/semver.c`、`src/semver.h`
- **现象**：`semver_range_matches` 未要求预发布版本必须命中同子句同 `(M,m,p)` 元组的预发布比较器锚点，违背 ADR-0042 D2.1 / SL-08。
- **判定**：代码缺陷（依赖解析语义过宽）。
- **状态**：`Fixed`（2026-12-29T21:41:40+08:00，提交 `0d6dadf`，`TC-0235`）
- **关联**：`TC-0235`、`ADR-0042`、`TC-0302`

### BUG-137 `tools/check_docs.py` 链接扫描未忽略行内反引号代码片段

- **发现时间**：2026-12-27T21:58:12+08:00（补登自提交 `7a0e8a7`）
- **位置**：`tools/check_docs.py`
- **现象**：`check_links`、`check_index_coverage` 与 `check_zh_mirrors` 未屏蔽反引号代码片段，导致 `fn f[T](...)` 等泛型语法示例被误判为 Markdown 链接。
- **判定**：工具缺陷（静态门禁误报）。
- **状态**：`Fixed`（2026-12-27T21:58:12+08:00，提交 `7a0e8a7`）
- **关联**：`TC-0302`

### BUG-138 `CMakeLists.txt` 非 MSVC 严格 C11 分支未定义 `_XOPEN_SOURCE=700`

- **发现时间**：2026-12-23T11:35:23+08:00（补登自提交 `0c8ef7e`）
- **位置**：`CMakeLists.txt`
- **现象**：在 `CMAKE_C_EXTENSIONS OFF` 的严格 C11 下，非 MSVC 平台 glibc 默认不暴露 POSIX `strdup` 声明，导致编译失败或隐式声明告警。
- **判定**：构建缺陷（跨平台特性宏缺失）。
- **状态**：`Fixed`（2026-12-23T11:35:23+08:00，提交 `0c8ef7e`）
- **关联**：`TC-0302`

### BUG-139 L2 `codegen_x64.mtm` 全局指针解引用误用 `glob_sizes` 按 8 字节发射宽度

- **发现时间**：2026-12-17T17:14:08+08:00（补登自提交 `2b6f913`）
- **位置**：`compiler/src/codegen_x64.mtm`
- **现象**：`expr_pointee_base_size` 误用 `glob_sizes` 而非 `glob_elem_sizes`；`emit_lvalue_addr` 受限于 `glob_is_arr` 分支；`emit_unit_mod` 未用 `node_elem_size` 填充全局元素宽度，导致全局指针解引用按 8 字节错误发射。
- **判定**：代码缺陷（L2 访存宽度计算错误）。
- **状态**：`Fixed`（2026-12-17T17:14:08+08:00，提交 `2b6f913`；回归用例 `tests/arrays/test_global_ptr.mtm`）
- **关联**：`TC-0302`

### BUG-140 `backend_masm.c` 为本地运行时符号 `read_file_arg` 误发射 `EXTERN`

- **发现时间**：2026-12-15T09:27:20+08:00（补登自提交 `90b6bbd`）
- **位置**：`src/backend/backend_masm.c`
- **现象**：`is_masm_local_runtime` 漏列 `read_file_arg`，导致对其误发射 `EXTERN` 并破坏 tatum 与 MSVC 双路径的 stage1/stage2 自举固定点。
- **判定**：代码缺陷（MASM 后端外部符号判定遗漏）。
- **状态**：`Fixed`（2026-12-15T09:27:20+08:00，提交 `90b6bbd`）
- **关联**：`TC-0302`

### BUG-141 模块阶段诊断缺少行号且循环导入报告文件归属错误

- **发现时间**：2026-11-18T01:10:16+08:00（补登自提交 `49e8daa`）
- **位置**：`src/ast.h`、`src/parser.c`、`src/main.c`、`src/module.c`
- **现象**：模块层 14 处诊断全部传 `line = 0`（`AST_IMPORT` 未填行号、`AST_PROGRAM` 缺 `module_line`）；循环导入 `cycle_a -> cycle_b -> cycle_a` 错误挂在被重入文件而非发起导入侧。
- **判定**：代码缺陷（诊断契约缺失）。
- **状态**：`Fixed`（2026-11-18T01:10:16+08:00，提交 `49e8daa`，`TC-0017`）
- **关联**：`TC-0017`、`TC-0302`

### BUG-142 C11 浮点 `==`/`!=` 仅查 `ZF` 未并入 `PF`，违反 IEEE 754 NaN 比较语义

- **发现时间**：2026-10-29T09:32:01+08:00（补登自提交 `371e750`）
- **位置**：`src/codegen.c`
- **现象**：`ucomisd` 遇到 unordered 时 `ZF=1, PF=1`，原实现只用 `sete`/`setne`，导致 `NaN == NaN` 返回 `1`、`NaN != NaN` 返回 `0`。
- **判定**：代码缺陷（违反 IEEE 754 NaN 语义）。
- **状态**：`Fixed`（2026-10-29T09:32:01+08:00，提交 `371e750`；回归用例 `tests/datatypes/float/test_float_nan_compare.mtm`）
- **关联**：`TC-0302`

### BUG-143 C11 浮点隐式转换与整数操作数宽度感知缺失，导致静默误编译

- **发现时间**：2026-10-29T01:53:01+08:00（补登自提交 `3893fbf`）
- **位置**：`src/codegen.c`
- **现象**：变量初始化、赋值、结构体字段、数组元素、return 五条路径跳过或缺失 `f32`/`f64` 与整数间的转换；二元运算整数操作数未按宽度感知（`i64` 经 `eax` 截断、`u32` 被当有符号）；`expr_type` 对浮点比较与逻辑运算结果判错。
- **判定**：代码缺陷（浮点/整数混合表达式静默误编译）。
- **状态**：`Fixed`（2026-10-29T01:53:01+08:00，提交 `3893fbf`；回归用例 `tests/datatypes/float/test_float_conversion.mtm`）
- **关联**：`TC-0302`

### BUG-144 C11 64 位整数运算、条件测试及溢出助手按 32 位寄存器执行，超 `2^31` 静默算错

- **发现时间**：2026-10-28T22:12:18+08:00（补登自提交 `50cf8e2`）
- **位置**：`src/codegen.c`、`src/lib/memory.mtm`、`src/lib/stdio.mtm`
- **现象**：整数二元/一元运算与条件测试全部走 32 位寄存器，`i64`/`u64`/`usize`/`isize` 超 `2^31` 时静默算错；缺乏 `print_i64` / `print(i64)` 重载；`memory` 溢出助手未按 `2^64` 回绕判定。
- **判定**：代码缺陷（64 位整数宽度截断）。
- **状态**：`Fixed`（2026-10-28T22:12:18+08:00，提交 `50cf8e2`；回归用例 `tests/datatypes/integer/test_i64_wide.mtm`）
- **关联**：`TC-0302`

### BUG-145 `x64_ssa.c` 寄存器分配入口参数传递未分两阶段暂存，导致参数互相覆盖

- **发现时间**：2026-12-31T09:21:22+08:00（补登自提交 `c7ee2f7`）
- **位置**：`src/backend/x64_ssa.c`
- **现象**：函数入口参数寄存器分配搬运未通过 `edge_tmp_base` 分两阶段暂存，发生寄存器参数互相覆盖（param clobber）。
- **判定**：代码缺陷（SSA 寄存器分配并发赋值冲突）。
- **状态**：`Fixed`（2026-12-31T09:21:22+08:00，提交 `c7ee2f7`，`TC-0295`）
- **关联**：`TC-0295`、`TC-0302`

### BUG-146 `x64_ir.c` 带初值全局变量误发射进只读段，缺少 `emit_data_section`

- **发现时间**：2026-12-24T11:59:47+08:00（补登自提交 `278d2cb`）
- **位置**：`src/backend/backend.h`、`src/backend/backend_gas.c`、`src/backend/backend_masm.c`、`src/backend/x64_ir.c`
- **现象**：`x64_emit_program` 发射带初值的可写全局变量时调用了 `emit_rodata_section`（MASM 下为 `.const`），导致全局变量落入只读数据段。
- **判定**：代码缺陷（后端数据段属性错误）。
- **状态**：`Fixed`（2026-12-24T11:59:47+08:00，提交 `278d2cb`，`TC-0131`）
- **关联**：`TC-0131`、`TC-0302`

### BUG-147 L2 编译器 `String` 返回值跟踪、`print`/`println` 换行语义及无符号局部变量零扩展缺陷

- **发现时间**：2026-12-15T11:13:54+08:00（补登自提交 `b54d586`）
- **位置**：`compiler/src/codegen_x64.mtm`、`compiler/src/lexer.mtm`、`compiler/src/parser.mtm`
- **现象**：L2 `StructReg`/`CodegenCtx` 未跟踪返回 `String` 的函数/变量/字段，`print`/`println` 换行语义错误，无符号局部变量加载缺少零扩展。
- **判定**：代码缺陷（L2 基础语义与代码生成缺陷）。
- **状态**：`Fixed`（2026-12-15T11:13:54+08:00，提交 `b54d586`，`TC-0061`）
- **关联**：`TC-0061`、`TC-0302`

### BUG-148 C11 浮点表达式赋给整数目标时未按目标宽度向零截断

- **发现时间**：2026-10-29T09:17:38+08:00（补登自提交 `d86f628`）
- **位置**：`src/codegen.c`
- **现象**：浮点表达式赋给整数目标时未执行按目标宽度的向零截断（`cvtt*`），导致静默误编译。
- **判定**：代码缺陷（类型转换代码生成错误）。
- **状态**：`Fixed`（2026-10-29T09:17:38+08:00，提交 `d86f628`；回归用例 `tests/datatypes/float/test_float_int_assign.mtm`）
- **关联**：`TC-0302`

### BUG-149 `lower_while` 当循环条件含 `&&`/`||` 等控制流时将分支终结符误写进旧 `header_idx` 而非 `cx->ssa_cur`

- **发现时间**：2026-12-31T10:54:00+08:00
- **位置**：`src/ir/irgen.c:6894-6903`（`lower_while`）
- **现象**：`-O1 --manifest compiler/matum.toml` 编译的 `stage1.exe` 执行 `--tokens` 时崩溃或超时。函数级二分定位至：
  - `driver::matum_fn_cmd_append_str`（`rc=3221225477`，`0xC0000005` AV）：`matum_L4621` 读取未初始化栈槽 `dword ptr [rbp -64]`。
  - `parser::matum_fn_parser__parse_mul`（超时）：`matum_L3009` 读取未初始化栈槽 `dword ptr [rbp -112]`。
- **判定**：**代码缺陷**（已入库 C11 前端 SSA 双发射缺陷，与 `BUG-127` 同根）。当 `node->while_cond` 含 `&&`/`||` 等子表达式时，`lower_expr(cx, node->while_cond)` 会新建块并切换 `cx->ssa_cur`，但 `lower_while` 仍将 `ssa_term_branch` 写入旧 `&sf->blocks[header_idx]` 而非 `cx->ssa_cur`，且实参使用 `ssa_snapshot_values(header_snap, header_count)` 而未按 `entry_snap` 键集对齐。这导致短路分支块沦为孤儿块被 `--ssa-opt` 消除，分支条件引用未定义的栈槽。
- **状态**：`Fixed`（2026-12-31T10:55:00+08:00，`TC-0303`）
  - 改写 `ssa_term_branch(cx->ssa_cur, ssa_cond, body_id, header_args, entry_count, exit_id, header_args, entry_count)`，用 `ssa_args_for_keys(header_snap, header_count, entry_snap, entry_count)` 对齐块参数；`!ssa_value_valid(ssa_cond)` 时置 `incomplete = 1` 并以常量 `0` 占位。
  - 回归用例：`ir_ssa/test_opt_o1_while_logical`（`-O1` 运行返回 `460`）。
- **关联**：`TC-0303`、`BUG-127`、`ADR-0029`

### BUG-150 `x64_ssa.c` 未对窄整数参数、返回值及运算结果执行符号/零扩展归一化，导致高 32 位脏值误判

- **发现时间**：2026-12-31T11:37:00+08:00
- **位置**：`src/backend/x64_ssa.c`（`emit_params`、`emit_call`、`emit_binop`、`emit_unop`）
- **现象**：`-O1 --manifest compiler/matum.toml` 编译出的 `stage1_o1.exe` 运行 `tests/basics/HelloWorld.mtm` 及大量含 `match` 用例失败，报 `memory.mtm:584: error: non-exhaustive match: missing variant 'Result__Tb4287c64::'`。模块级 + 函数级二分定位至唯一元凶函数 `matum_fn_codegen_x64__mono_imp_remap_node(idx: i32, pool_base: i32): i32`。
- **根因**：`-O1` 的 `x64_ssa.c` 假设所有非浮点 SSA 值都是 64 位规范值（已按类型符号/零扩展）。`emit_params` 直接 `mov r8, rcx` 接 `i32` 参数，`emit_binop` 直接执行 64 位 `cmp rax, 0` / `setl al`。在 Win64 ABI 下调用者（如 `-O0` 代码或窄值计算路径）传 `i32` `-1` 时高 32 位可能为 0（`0x00000000FFFFFFFF`），导致 `cmp rax, 0; setl al` 误判 `-1 < 0` 为假，返回了 `pool_base + (-1)` 而非 `-1`。同理 `emit_call` 返回值与 `emit_binop`/`emit_unop` 算术结果也未按窄整数宽度归一化。
- **状态**：`Fixed`（2026-12-31T11:42:00+08:00，`TC-0306`）
  - 新增 `is_narrow_int_type()` / `emit_normalize_int_rax()`，在 `emit_params()`、`emit_call()`、`emit_binop()`（算术/移位/除模）及 `emit_unop()`（`-`/`~`）对窄整数（`bool`/`i8`/`u8`/`i16`/`u16`/`i32`/`u32`）执行符号/零扩展归一化。
  - 回归用例：`ir_ssa/test_opt_o1_i32_param_sign`（断言 `-O1` 汇编含 `movsxd rax, eax` 且运行时返回 `42`）。
  - 复验：`stage1_o1_fixed.exe` 跑 `basics,arrays,functions` 从 `20/52` 恢复至 `52/52` 全绿。
- **关联**：`TC-0306`、`ADR-0029`、`CM-09`


### BUG-151 L2 自举编译器在模块限定调用 `alias::fn(...)` 与本模块同名函数并存时误调本地函数导致栈溢出（`0xC00000FD`）

- **发现时间**：2026-12-31T17:36:24+08:00
- **位置**：`compiler/src/codegen_x64.mtm`（限定调用解析路径，具体行号待定位）
- **现象**：`TC-0311` 初版拆分 `compiler/src/asm_buf.mtm` 时，公开函数命名为 `ab_reserve`/`ab_ch`/`ab_str`/`ab_span`，并在 `compiler/src/codegen_x64.mtm` 保留同名私有转发包装（如 `unsafe function ab_reserve(...) { asm_buf::ab_reserve(...); }`）。结果：
  - C11 `matumc` 编译出的 `l2_stage1.exe` 正常编译 `l2_stage2.exe`（`17.31s`）；
  - L2 `l2_stage1.exe` 编译出的 `l2_stage2.exe` 在执行 `bootstrap\l2_stage2.exe --manifest compiler/matum.toml -o bootstrap\l2_stage3_test.exe` 时崩溃，退出码 `3221225725`（`0xC00000FD`，栈溢出），无 stdout/stderr。
  - 仅将 `asm_buf.mtm` 公开函数重命名为 `buf_reserve`/`buf_ch`/`buf_str`/`buf_span`（消除与 `codegen_x64.mtm` 局部包装同名）后，`l2_stage2.exe` 与 `l2_stage3.exe` 一次通过固定点。
- **判定**：**代码缺陷**（已入库 L2 自举编译器缺陷，C11 与 L2 行为不一致）。L2 在处理 `alias::fn(...)` 调用时，疑似未优先限定模块作用域或先命中了本模块同名函数 `fn(...)`，导致转发函数自递归栈溢出。
- **影响**：**中**。任何在模块 `A` 中定义与被导入模块 `B` 同名的函数、并在 `A` 内通过 `B::fn(...)` 调用的场景均可能静默误调或无限递归崩溃；目前 `TC-0311` 仅通过改名规避，根因未修。
- **建议修法**：在 `compiler/src/codegen_x64.mtm` 的函数调用解析处（尤其是处理 `use` 别名限定名 `::` 的路径）确保带显式模块限定符 `alias::fn` 时只查目标模块符号，绝不回退匹配本模块未限定同名函数；并补充最小双前端回归用例（`modules` 或 `compiler_pkg`）。
- **状态**：`Fixed`（2026-12-31T17:53:34+08:00，`TC-0312`）
  - `compiler/src/driver.mtm`：清单模式下记录已校验的 `[[module]].deps` 并在 `sr` 初始化后通过 `sr_register_import_alias` 登记模块名别名；
  - `compiler/src/codegen_x64.mtm`：`resolve_func_call` 对显式 `::` 限定调用（`callee.flags != 0`）未命中别名表时返回 `-1`，禁止回退至本地同名函数；`emit_call` 在 `em_e < 0 && cal_mod >= 0` 时改传 `cal_mod` 给 `add_extern_unique_mod`，避免 `mod_idx == 0` 哨兵碰撞漏发 `EXTERN`；
  - 回归用例：`tests/compiler_pkg/test.py::compiler_pkg/bug151_qualified_same_name`（双模块同名 `foo`，修复前 `0xC00000FD`，修复后退出码 `42`）。
  - 复验：`python tools/verify.py --bootstrap` 全绿（L2 15 模块固定点 `B759FC7FE822605FB0CA31AAAB6175F92E45FB8F8A732B9FDECF1BFAF731BD32`、C11 `1122/1122`、L2 `862/862`）。
- **关联**：`TC-0311`、`TC-0312`、`71bef69`


### BUG-152 L2 清单模式下 `use ns::mod as alias;` 重命名别名未登记到 `sr.imp_*`，同名调用时漏发 `EXTERN`

- **发现时间**：2026-12-31T17:55:00+08:00
- **位置**：`compiler/src/driver.mtm`（清单模式别名登记）与 `compiler/src/codegen_x64.mtm`（`AST_USE` / `emit_call`）
- **现象**：复核 `BUG-151` 在其它模式下的覆盖面时，实测 5 种模式：
  - `import "libmod.mtm" as lm;`（非清单）：C11 `42`、L2 `42`（正常）；
  - `import "libmod.mtm";`（非清单默认别名）：C11 `42`、L2 `42`（正常）；
  - `--manifest` 三模块链 `m2::foo → m1::foo → m0::foo`：C11 `42`、L2 `42`（正常）；
  - `--manifest` 局部变量初始化 `let y = libmod::foo(x);`：C11 `42`、L2 `42`（正常）；
  - **`--manifest` + `use repro::libmod as lm;`**（`mainmod` 定义本地 `foo` 并调用 `lm::foo(x)`）：C11 `RUN rc=42`，L2 生成 `call foo`（已无 `BUG-151` 自递归），但**缺少 `EXTERN foo:PROC`** 并报 `error: tatum assemble failed`。
- **判定**：**代码缺陷**（已入库 L2 自举编译器缺陷，C11 与 L2 行为不一致）。`TC-0312` 为 `[[module]].deps` 注册了模块原名别名（`libmod`），但未解析/登记源文件里的 `use ... as lm;` 重命名别名，导致 `resolve_import_alias(cg, "lm")` 返回 `ALIAS_NONE()`，`emit_call` 传 `mod_idx = -1` 给 `add_extern_unique_mod` 命中本地同名函数守卫而漏发 `EXTERN`。
- **影响**：**中**。清单模式下使用 `use ns::mod as alias;` 且调用与本模块同名的函数时 L2 会汇编/链接失败（不会再静默自递归崩溃）。
- **建议修法**：在 `driver.mtm` 清单模式收集模块时解析各单元 `AST_USE` 中的 `alias_tok`，将 `alias → dst_mmod` 登记进 `sr.imp_*`；并补充 `compiler_pkg` 回归用例。
- **状态**：`Fixed`（2026-12-31T18:02:00+08:00，`TC-0313`）
  - `compiler/src/codegen_x64.mtm`：`resolve_import_alias` 在 `cg.sr.imp_*` 直接未命中时，回退查询当前文件 `cg.use_alias_*` / `cg.use_target_*` 表，将别名还原为目标模块名后再查 `cg.sr.imp_*`（限定 `imp_src_mmod == cg.cur_mod_idx`），严格保持 `use` 文件级作用域；
  - 回归用例：`tests/compiler_pkg/test.py::compiler_pkg/bug152_use_as_same_name`（红灯复现 `36/37` 失败，绿灯通过退出码 `42`）；
  - 复验：`python tools/verify.py --bootstrap` 全绿（L2 15 模块固定点 `F51B7F0D8B8364A712C3A5C0BAA5915F5F62EB8F677AC94D980BE0DA35F8E994`、C11 `1123/1123`、L2 `863/863`）。
- **关联**：`BUG-151`、`TC-0312`、`TC-0313`、`488a7be`

---

### BUG-153 L2 `-O1` `asm_peephole.mtm` Rule 6 误删 32 位自拷贝 `mov eax, eax`，破坏 x86-64 `u32` 零扩展截断语义

- **发现时间**：2026-12-31T18:28:00+08:00
- **位置**：`compiler/src/asm_peephole.mtm`（Rule 6 自拷贝消除）
- **现象**：`function wrap(a: u32): u32 { return (a + 2) / 2; }` 在 `a = 4294967295` 时，`-O0` 返回 `0`（用例退出 `42`），`-O1` 因 Rule 6 删去 `mov eax, eax` 导致 `rax = 0x1_0000_0001` 未截断为 32 位，最终右移/除法返回 `2147483648`（`0x80000000`）。
- **判定**：**代码缺陷**。x86-64 下 32 位寄存器自拷贝 `mov r32, r32` 会将高 32 位清零，属于语义相关的零扩展操作，不可当作无操作删除。
- **影响**：中（仅影响 L2 `-O1` 下内联 `u32` 溢出后未落栈直接参与右移/除法/比较的表达式）。
- **状态**：`Fixed`（2026-12-31，TC-0315）
  - 新增 `ph_is_reg32`，Rule 6 仅消除非 32 位寄存器的自拷贝；
  - 在 `tests/compiler_pkg/test.py` 的 `compiler_pkg/cm18_s2_strength_reduce` 增加 `test_u32_wrap(4294967295)` 回归断言。
- **关联**：`TC-0314`、`TC-0315`、`CM-18`

### BUG-154 `src/lib/sys_win.mtm` `__sys_exec_shell` 的 `wcmd` 缓冲区仅 `u16[2048]`，与 `sys.mtm` 契约的 4096 字节上限不符导致 18 模块 `tatum-link` 失败

- **状态**：Fixed（`TC-0318`）
- **发现时间**：2026-12-31
- **严重度**：高（阻塞 `CM-11` 拆分新增模块后的 L2 自举链接）
- **现象**：`CM-11` 拆分新增 `codegen_abi.mtm` 与 `codegen_types.mtm`（共 18 模块）后，`l2_stage2` 在 `VsDevShell`（`LIB` 约 374 字节）环境下报 `error: tatum-link failed`，而移除 `LIB` 后可链接成功。
- **根因**：`src/lib/sys.mtm:520` 约定 `command` 上限为 4095 UTF-8 字节（`cbuf: char[4096]`），`src/lib/sys_win.mtm` 最终命令行缓冲 `cmd` 为 `u16[8192]`，但中间宽字符缓冲 `wcmd` 仅为 `u16[2048]`；18 个 `.obj` 路径加上 5 个 `-L` 路径后命令超过 2048 字符，触发 `MultiByteToWideChar` 失败并返回 `-7`。
- **修法**：将 `src/lib/sys_win.mtm:719-720` 的 `wcmd` 扩至 `u16[4096]`，与 `sys.mtm` 契约及 `cmd: u16[8192]` 对齐。
- **验证**：见 `TC-0318` 的 `python tools/verify.py --bootstrap` 全量复验结果。

### BUG-155 `src/backend/x64_ir.c` 的 `extern_cap = 256` 固定上限导致大模块跨单元 + 内建 `EXTERN` 静默截断（丢 `WriteFile`）
- **状态**：Fixed（随 `TC-0323` 发现并修复）
- **发现时间**：2026-12-31
- **现象**：`TC-0323` 从 `codegen_x64.mtm` 抽离 `codegen_i128.mtm` 后，`bootstrap/codegen_x64.asm` 在 L2 stage1 汇编失败：`error[AS012]: undefined symbol 'WriteFile'`。
- **位置**：`src/backend/x64_ir.c`（`x64_emit_program` 中 `int extern_cap = 256;` 与 `build_externs` 循环的 `n < cap` 截断）。
- **根因**：`build_externs` 按顺序收集 `p->externs`、可达跨模块调用和 `g_be->builtin_externs`，总上限硬编码为 `256`。`codegen_x64.mtm` 拆出 `codegen_i128.mtm` 后新增跨模块调用，挤满 `256` 槽位，导致内建 `WriteFile`（紧跟 `ReadFile` 之后）被静默截断而未发射 `EXTERN WriteFile:PROC`。
- **修复**：将 `extern_cap` 提升至 `1024`（后续可按需改为动态扩容）。
- **关联**：`TC-0323`

### BUG-156 `src/ir/irgen.c` 两处 SSA `IR_STRUCT_COPY` 字节尺寸硬编码为 `0`，导致 `-O1` 枚举/结构体拷贝丢失
- **状态**：Fixed（随 `TC-0333` 发现并修复）
- **发现时间**：2026-12-31
- **现象**：`CM-09` 全量 `-O0` vs `-O1` 差分测试中，`memory/test_core_option.mtm` 在 `-O1` 下输出 `0\n0\n0\n0\n` 并触发 AV（`rc=3221225477`）。
- **位置**：`src/ir/irgen.c:6549-6550`（带负载枚举局部初始化）、`src/ir/irgen.c:6747-6748`（结构体字段赋值拷贝）。
- **根因**：线性 IR `in->imm = sz;` 正确，但对应 SSA 双发射 `ssa_block_add_instr(..., IR_STRUCT_COPY, ..., 1, 0, 0)` 将字节尺寸 `imm` 硬编码为 `0`，导致降级后发射 0 字节拷贝。
- **修复**：将两处 `imm` 参数从 `0` 改为 `sz`。
- **关联**：`TC-0333`、`CM-09`

### BUG-157 `src/ir/irgen.c` `lower_match_expr` 对无负载枚举绑定误将隐藏槽栈地址写入 `ssa_env`
- **状态**：Fixed（随 `TC-0333` 发现并修复）
- **发现时间**：2026-12-31
- **现象**：`CM-09` 全量 `-O0` vs `-O1` 差分测试中，`std_sys` 6 条用例（`sys_bad_utf8`、`sys_env`、`sys_errno`、`sys_meta`、`sys_proc_args`、`sys_timeout`）在 `-O1` 下 `to_number(e)` 返回 `1441308` 等栈地址而非判别位整数。
- **位置**：`src/ir/irgen.c:6326-6329`（`lower_match_expr`）。
- **根因**：`match_type_is_aggregate(pt)` 对所有枚举（含无负载 `SysError`）为真；SSA 双发射 `IR_STRUCT_COPY` 后直接 `ssa_env_set(cx, hname, ssa_laddr)`，将栈地址绑定给 `hname`，后续 `lower_ident` 读取该值得到地址而非判别位。
- **修复**：仅在 `payload_type_is_block(pt, ps)` 时绑定 `ssa_laddr`；对无负载枚举在 `IR_STRUCT_COPY` 后额外发射 `IR_LOAD_IND` 读取判别位整数并写入 `ssa_env`。
- **关联**：`TC-0333`、`CM-09`

### BUG-158 C11 编出的 `l2_stage1`（`-O0`/`-O1` 共有）在 7 个套件上触发 `0xC0000005` AV，而自举后的 `l2_stage2`/`l2_stage3` 全部通过
- **状态**：Fixed（2026-12-31）
- **发现时间**：2026-12-31
- **现象**：使用 C11 `build/debug/matumc.exe` 编译 `compiler/matum.toml` 产出的 `l2_stage1`（无论是 `-O0` 还是 `-O1`）在 `union/err_linear_field`、`linear`、`borrow_b1_g2`、`definite_init`、`std_sys`、`utf8_types`（2 条）、`refs`（1 条）上均返回 `exit=3221225477`（`0xC0000005` AV）。但由该 `l2_stage1` 自举产出的 `l2_O1_s2.exe` 与既有 `bootstrap/l2_stage3.exe` 在上述 7 个套件上全部 100% 通过。
- **位置**：
  1. `src/ir/irgen.c:3021`（`build_call_args`）与 `src/backend/x64_ir.c:1249/1282/1340/1355/1400`（`emit_call_win64`）：字符串字面量/String 传给 `pointer(T)` 形参时仍按 `{ptr, len}` 双槽展开，导致 `lin_report` 第 5~7 参全部错位，`suffix` 读到 `len=1` 崩溃；
  2. `src/ir/irgen.c:6860`（`lower_array_assign`）与 `src/backend/x64_ir.c:546`（`emit_array_base`）：`in_mods[plat_idx] = plat_idx;` 对 `pointer(i32)` 形参取参数槽地址（`lea rdx, [rbp-38h]`）并按 `sizeof(pointer(i32)) = 8` 缩放写入，覆盖栈帧 `[rbp-10h]` 上的 `path_pool` 为 `5`，导致 `std_sys` 在 `dir_of_path(0x21, 0x12)` 崩溃；
  3. `compiler/src/sema_mem.mtm:686`（`di_is_variant_call`）：参数 `lit` 误标为 `pointer(byte)` 却透传给期望 `String` 的 `tokens::buf_eq_lit`，此前仅靠第 1 处 ABI 错位巧合将长度留在 `[rsp+20h]`，修复第 1 处后 `linear/linear_basic` 的 `R::Err(1)` 误报未消费。
- **修复**：
  1. `src/ir/irgen.c` `build_call_args`：当 `is_str` 且形参类型为 `pointer(T)` 时将 `val.type` 与 `pass_type` 设为 `expected_type`（单槽传指针）并置 `*ssa_ok = 0`；
  2. `src/backend/x64_ir.c` `emit_call_win64`：将 4 处 `is_string_type(arg->op.type)` 统一改为 `is_string_type(arg->pass_type)`（对齐 `sysv_emit_call`），并在单槽传 `IRV_STR`/字符串槽且目标非 `rdx` 时通过 `r11` 保存恢复 `rdx`；
  3. `src/ir/irgen.c` `lower_array_assign`：非数组 `pointer(T)` 局部/形参取 `type_pointee(...)` 作为元素类型；`src/backend/x64_ir.c` `emit_array_base`：指针类型槽位用 `mov rdx, [rbp off]` 而非 `lea`；
  4. `compiler/src/sema_mem.mtm` `di_is_variant_call`：`lit: pointer(byte)` 改为 `lit: String`。
- **验证**：
  - `l2_stage1_fix.exe` 复测 7 个原失败套件全绿：`union 10/10`、`linear 11/11`、`borrow_b1_g2 14/14`、`definite_init 13/13`、`std_sys 17/17`、`utf8_types 18/18`、`refs 23/23`；
  - `python tools/verify.py --bootstrap`：7 项门禁全 `[PASS]`，`build (release)` PASS，L2 28 模块固定点 PASS（`EEDD7748A76A08828AF4092E9E90EE7A1FF638C79458634E7E01332D07C496D9`），C11 测试 59/60 套件通过（`1126/1133`，`git` 7 条为本机 MSYS2 `0xC0000022` 环境限制，同 `SESSION-20261231-44`）。
- **关联**：`TC-0334`、`CM-09`

### BUG-159 L2 `compiler/src/codegen_x64.mtm` 对 `extern function` 返回 `pointer(u8)` 与无注解 `let p = cast(pointer(u8), ...)` 误发射 8 字节写（`mov qword ptr [rcx], rax`）
- **状态**：Fixed（`TC-0342`）
- **发现时间**：2027-01-01
- **现象**：核查 `atalanta/kernel/kernel.mtm` 注释中提到的 L2 `dereference(pointer(u8))` 8 字节误写时，用 `bootstrap/l2_stage3.exe --target=x64-freestanding -S -c` 实测确认：
  - 普通形参/局部/全局/结构体字段 `pointer(u8)` 及 `address(...)`、`cast(pointer(u8), ...) + 1`、`g_bitmap[idx]` 均正确发射 `mov byte ptr [rcx], al`；
  - `dereference(get_u8_ptr()) = cast(u8, 3)` 与 `dereference(get_u8_ptr() + 1) = cast(u8, 4)`（`extern function get_u8_ptr(): pointer(u8)`）**误发射 `mov qword ptr [rcx], rax`**（8 字节）；
  - `let p_inferred = cast(pointer(u8), 0x1000); dereference(p_inferred) = cast(u8, 9)` **误发射 `mov qword ptr [rcx], rax`**（8 字节）；
  - 副现象：多次调用 `extern function get_u8_ptr()` 时汇编顶部重复输出两条 `EXTERN get_u8_ptr:PROC`。
- **位置**：
  1. `compiler/src/codegen_x64.mtm:10345-10356`（`AST_EXTERN_DECL` 仅登记到 `cg.ext_decl_*`，未记录返回指针元素宽度与深度）；
  2. `compiler/src/codegen_x64.mtm:2751-2753`（`expr_pointee_base_size` 仅查 `resolve_func_call` 即 `cg.fn_*`，未查 `ext_decl_*`，导致回退 `return 8;`）；
  3. `compiler/src/codegen_x64.mtm:8708-8721`（无类型注解 `let` 的 `node_base_elem_size(cg, np)` 返回默认 `8`，未从初值 `np.a` 推导 `ptr_depth` / `elem_sz`）。
- **建议修法**：
  1. 在 `CodegenCtx` 增设 `ext_decl_ret_elem_size` / `ext_decl_ret_ptr_depth` 并在 `AST_EXTERN_DECL` 登记，在 `expr_pointee_base_size`（及 `expr_ptr_depth`）的 `AST_CALL` 分支补查 `ext_decl_*`；
  2. 无注解 `let`（`np.type_tok < 0 && np.elem_tok < 0`）若初值 `np.a >= 0` 且 `expr_ptr_depth(cg, np.a) > 0`，同步推导 `ptr_depth` 与 `elem_sz`。
- **关联**：`atalanta/kernel/kernel.mtm`、T0 优先级 1（`CM-22` 写宽核查）

### BUG-160 L2 `add_extern_unique_mod` 未归一化负 `mod_idx` 导致重复发射 `EXTERN <name>:PROC`
- **状态**：Fixed
- **发现时间**：2027-01-01
- **现象**：`BUG-159` 复现中发现，同一文件声明 `extern function get_u8_ptr(): pointer(u8);` 并多次调用时，汇编顶部重复输出两条 `EXTERN get_u8_ptr:PROC`。
- **位置**：`compiler/src/codegen_x64.mtm:9871-9889`（`add_extern_unique_mod`）、`L10597`（`add_extern_unique` 传入 `-1`）、`L8015`（无限定调用点传入 `ALIAS_NONE() = -2`）。
- **根因**：去重比较 `dereference(cg.ext_mods + i) == mod_idx` 区分了 `-1` 与 `-2`，但发射阶段（`L10695`）对所有 `em < 0` 等价处理，导致同一无限定 `extern` 符号入表两次并重复输出。
- **修法**：在 `add_extern_unique_mod` 入口增加 `if (mod_idx < 0) { mod_idx = -1; }`；在 `tests/compiler_pkg/test.py` 新增 `compiler_pkg/bug160_extern_decl_dedup` 断言 `EXTERN get_u8_ptr:PROC` 仅出现 1 次。
- **验证**：`python tools/verify.py --bootstrap` — L2 28 模块固定点一致（`SHA256: 1F47EA9FF02F810A36446BE91922C2195D81B1246B087521AF09F8CD8DEE0B54`）、`compiler_pkg 43/43`、总计 `59/60` 套件 `1135/1142`（`git 1/8` 为既有 MSYS2 环境限制）。
- **关联**：`BUG-159`、`TC-0342`


### BUG-161 C11 `parse_struct` 在调用方写入 `struct_layout` 前提前调用 `struct_registry_register`，导致 `#[packed]` 位域结构体误报 `bitfield requires a #[packed] struct`
- **状态**：Fixed（工作区已修，待授权提交；2027-01-01T01:44:00+08:00）
- **发现时间**：2027-01-01T01:30:00+08:00
- **位置**：`src/parser.c:719`（`struct_registry_register(decl, p->path)`）；调用方写入 `decl->struct_layout = pending_layout;` 位于 `src/parser.c:3805`、`3853`、`3947`、`4010`。
- **现象**：运行 `.\build\release\matumc.exe tests\layout\bitfield_layout_ok.mtm -o ...` 时，stderr 重复输出两遍：
  `tests\layout\bitfield_layout_ok.mtm:2: error: bitfield requires a #[packed] struct`（对应 4 个 `#[packed]` 位域结构体各打两遍），但 `diag_error` 未置 `p->had_error`，随后二次注册覆写了 `LAYOUT_PACKED`，导致 `layout/bitfield_layout_ok` 与 `layout/bitfield_rw_ok` 仍可通过。
- **判定**：代码缺陷（S1 `TC-0345` 遗留，非 S2 改动引入）。
- **修法**：移除 `parse_struct_decl` 内的提前 `struct_registry_register(decl, p->path)`，改为在 4 处调用方应用完 `is_linear`、`struct_layout`、`explicit_align`、`is_must_use` 后统一注册；在 `tests/scripts/test_runner.py` 增加可选 `ForbidCompileOutput` 校验，并在 `tests/layout/test.py` 的 `layout/bitfield_layout_ok` 与 `layout/bitfield_rw_ok` 上断言 `'ForbidCompileOutput': 'error:'`。
- **验证**：`.\build\release\matumc.exe tests\layout\bitfield_layout_ok.mtm -o build\tmp_bf_repro.asm` 无 stderr 误报（退出码 0）；`python tools/test.py -c layout` → `40/40 PASS`；`python tools/verify.py` → 7 项门禁全 `[PASS]`、debug 构建 `[PASS]`、`58/59` 套件通过（`1114/1121 passed | 7 failed`，唯一失败为既有 MSYS2 环境限制 `git 1/8`）。
- **关联**：`ADR-0076`、`TC-0345`、`TC-0346`


### BUG-162 C11 `diag_error` 未累计全局错误计数，导致 `struct_registry_register` 等路径报错后 `matumc` 仍以退出码 `0` 结束
- **状态**：Fixed（工作区已修，待授权提交；2027-01-01T01:49:00+08:00）
- **发现时间**：2027-01-01T01:47:50+08:00
- **位置**：`src/utils.c:9`（`diag_error`）、`src/utils.h:13`、`src/main.c:1782` / `1880`
- **现象**：运行 `.\build\release\matumc.exe tests\layout\err_bitfield_not_packed.mtm -o build\tmp_bf_err.asm` 时 stderr 输出 `error: bitfield requires a #[packed] struct`，但退出码仍为 `0`。
- **判定**：代码缺陷。`struct_registry_register` 等非 `Parser`/`Codegen` 阶段直接调用 `diag_error(...)` 但无 `p->had_error` 或 `g_irgen_error` 可置位，`main.c` 仅检查 `parser->had_error` / `module_had_error` / `codegen_had_error()`，导致退出码漏报为 `0`。
- **修法**：在 `src/utils.c` / `src/utils.h` 增加静态计数器 `g_diag_error_count` 与 `diag_error_count(void)`（每次 `diag_error` 递增）；在 `src/main.c` 的解析与代码生成出口同时检查 `diag_error_count() > 0`。
- **验证**：`.\build\release\matumc.exe tests\layout\err_bitfield_not_packed.mtm -o build\tmp_bf_err.asm` → 退出码 `1`；`python tools/verify.py` → 7 项门禁全 `[PASS]`、debug 构建 `[PASS]`、测试 `58/59` 套件通过（`1114/1121 passed | 7 failed`，`layout 40/40`；唯一失败为既有 MSYS2 环境限制 `git 1/8`）。
- **关联**：`BUG-161`、`ADR-0076`


### BUG-163 双前端 `str` 字面量含内嵌 `\u0000` 时 `.len` 被截断为首个 NUL 前长度
- **状态**：Fixed（2027-01-01；`TC-0358`，待授权提交；stage0 与 self-hosted 均通过 `verify.py --bootstrap`）
- **发现时间**：2027-01-01T02:03:30+08:00
- **位置**：
  - C11：`src/ir/ir.h`（`IrLit` 仅有 `char *value` 无 `len`）、`src/backend/x64_ir.c:319` / `1053`（调用 `strlen(...)` 计算字面量长度）、词法/AST 字符串存储均为 C 字符串
  - L2：`compiler/src/codegen_x64.mtm:7900-7916`（`str.len` 发射运行期 NUL 扫描循环 `cmp byte ptr [rax + rcx], 0`，且 L2 内部 `String`/`str` 为单指针表示）
- **现象**：运行 `let s: str = "a\u0000bc"; return s.len;` 时，C11 与 L2 **均返回 `1`**（期望 `4`，违背 `ADR-0065` 允许内嵌 `\0` 与 O(1) `.len` 的契约）。
- **判定**：代码缺陷（双前端共有）。修法涉及词法 `Token`、AST、IR 字面量与 L2 `str` 表示全面改为 `{ptr, len}`，改动面大。
- **建议修法**：另开 L2 任务卡：C11 为 `Token`/`ASTNode`/`IrLit` 增加字节长度 `len` 并在后端直接发射常量长度；L2 为 `str` 改存真实字节长或字面量静态长度表，消除运行期 NUL 扫描。
- **关联**：`ADR-0065`、`docs/04-tech-selection.md` §4.10

### BUG-164 L2 `parse_var_decl` 漏检变量名必须为 `"_"`，意外放行无类型 `let x = ...;`
- **状态**：Fixed（2027-01-01T16:35:00+08:00；待授权提交）
- **发现时间**：2027-01-01T16:21:00+08:00
- **位置**：
  - L2：`compiler/src/parser.mtm:1726-1736`（`if (name >= 0 && cur_kind(p) == tokens::TK_ASSIGN())`）
  - 对照 C11：`src/parser.c:2537-2545`（明确要求 `strcmp(name->literal, "_") == 0`）
- **现象**：Matum 语法设计禁止普通变量声明省略 `: Type`（仅允许 `let _ = expr;` 丢弃绑定与 `let (a, b) = expr;` 元组解构）。C11 对 `let x = 0x20000000;` 报 `expected ':'`，但 L2 未校验变量名是否为 `"_"`，意外放行了该写法。
- **判定**：代码缺陷（双前端不一致，违背 I-05 与显式类型原则）。
- **建议修法**：在 `compiler/src/parser.mtm:1727` 增加 `tokens::buf_eq_lit(p.src, dereference(p.tl.offs + name), dereference(p.tl.lens + name), "_")` 条件，并补 L2 `compile_error` 回归用例。
- **关联**：`CM-21`、`ADR-0079`

### BUG-165 C11 `dynamic(Trait)` 按值传参与值接收者 thunk 在 SysV ABI（macOS/Linux）下错传裸 `TYPE_STRUCT` 及漏判 `type_is_dyn_trait`
- **状态**：Fixed（工作区已修，待授权提交；2027-01-01T17:05:00+08:00）
- **发现时间**：2027-01-01T16:50:36+08:00（GitHub Actions `build-macos` run `53111714483` / `53115623292`）
- **位置**：
  - `src/ir/irgen.c:3177`（`build_call_args` 中 `dynamic(Trait)` 按值传参分支误传 `TYPE_STRUCT` 而非 `expected_type`）
  - `src/ir/irgen.c:4684`（`ensure_dyn_thunk` 中值接收者 struct/enum 转发误传 `TYPE_STRUCT` 而非 `inner_type`）
  - `src/backend/x64_ir.c`（`sysv_classify_at`、`sysv_describe_value`、`sysv_emit_value_address`、`sysv_emit_call` 4 处漏判 `type_is_dyn_trait`）
- **现象**：macOS（SysV ABI）下 `dynamic_trait` 套件 `test_heterogeneous_array`、`test_supertrait_dispatch`、`test_value_receiver_thunk` 三条用例均以 `exit=-11`（SIGSEGV）崩溃：caller 将 16 字节胖指针按未知 `TYPE_STRUCT`（size=4，`memory=1`）拷贝 4 字节上栈，而 callee 按 `rdi:rsi` 接收。修复 `build_call_args` 后前两条通过，`test_value_receiver_thunk` 因 thunk 转发同样误传裸 `TYPE_STRUCT` 返回 `exit=24`（期望 `42`）。
- **判定**：C11 代码缺陷（SysV ABI 与 Win64 分支差异导致 Windows 下未暴露）。
- **修法**：① `build_call_args` 改传 `expected_type`；② `ensure_dyn_thunk` 改传 `inner_type`；③ `src/backend/x64_ir.c` 上述 4 处 SysV ABI 助手补齐 `type_is_dyn_trait` 判断。
- **验证**：`silverfox` (macOS) `dynamic_trait` **11/11 PASS** (2.8s)；Windows `dynamic_trait` **11/11 PASS** (1.5s)；`python tools/format.py src/ir/irgen.c src/backend/x64_ir.c` 0 改动。
- **关联**：`ADR-0077`、`TC-0349`

### BUG-166 POSIX（macOS/Linux）下 `generics` / `ir_ssa` / `utf8_types` / `cfg` 4 个测试套件残留 Windows 假设与过期基线
- **状态**：Fixed（工作区已修，待授权提交；2027-01-01T17:05:00+08:00）
- **发现时间**：2027-01-01T16:50:36+08:00（GitHub Actions `build-macos` run `53111714483` / `53115623292`）
- **位置**：
  - `tests/generics/test.py:37-47`（`test_generic_symbol_a/b` 未固定 `-O0`）
  - `tests/ir_ssa/test.py`（`-S` 缺 `-c <asm_path>`、`app.asm` 写死后缀、正则写死 `matum_fn_`+`ENDP`、退出码未按 POSIX 8 位 `& 0xFF` 截断）
  - `tests/utf8_types/test.py:136`（`test_str_freestanding_no_heap` 的 `-S` 缺 `-c <out_asm>` 且写死读 `.asm`）
  - `tests/cfg/test.py:207`（POSIX `noncfg_baseline_hw` SHA-256 基线仍为旧值）
- **现象**：macOS 上 `generics` 51/53、`ir_ssa` 0/1（先在 `FileNotFoundError: test_ssa_regalloc_codegen.asm` 中止，补 `-c` 后暴露其余 7 条 Windows 假设失败）、`utf8_types` 18/19、`cfg` 45/46。
- **判定**：测试夹具跨平台缺陷与过期 POSIX 基线（`cfg/noncfg_baseline_hw` 实测 `main:` 仅 `matum_str4` / `print__ov3` 序号随标准库演进变化）。
- **修法**：① `tests/generics/test.py` 为两条符号确定性用例显式加 `'CompilerArgs': ['-O0']`（保留 `ExpectAsmMin: 2` 不放宽断言）；② `tests/ir_ssa/test.py` 补齐 `-c <asm_path>`、`app.asm`/`app.s` 回退、兼容 Tatum 标签/块解析与 POSIX 退出码 `& 0xFF`；③ `tests/utf8_types/test.py` 补齐 `-c str(out_asm)`；④ `tests/cfg/test.py` 更新 POSIX `noncfg_baseline_hw` SHA-256 为 `25A2B55699CB7BBBD70515BD174E254D95BEF75A0D37DEB25D95B61BD8E92863`。
- **验证**：`silverfox` (macOS)：`generics` **53/53**、`ir_ssa` **74/74**、`utf8_types` **19/19**、`cfg` **46/46** 全部 PASS；Windows 同 4 套件全部 PASS。
- **关联**：`ADR-0054`、`TC-0334`

### BUG-167 L2 `codegen_x64.mtm` `ext_*` 符号表固定上限 `256`/`512` 且满表时静默丢弃 `EXTERN`
- **状态**：Fixed（工作区已修，待授权提交；2027-01-01T20:10:00+08:00，`TC-0356`）
- **发现时间**：2027-01-01T19:52:00+08:00
- **位置**：`compiler/src/codegen_x64.mtm:11517` / `11742-11744`（`cg.ext_count`、`cg.ext_offs/lens/mods`），同类固定 `256` 还有 `el_ext_count`（`3825`）、`cg.ext_data_count`（`6344`）、`cg.ext_decl_count`（`12046`）
- **现象**：新增 `cty_CSTR` 后 `codegen_x64.mtm` 跨模块引用达到 `257` 个，满表时 `if (cg.ext_count < 256)` 静默丢弃 `cck_target8086_check_panic`，不报编译器诊断，直到 `tatum` 汇编阶段才报 `AS012: undefined symbol 'cck_target8086_check_panic'`。
- **判定**：代码缺陷（违背 `low-level-design.md` §1.2 超限显式终止 / 动态扩容要求）。
- **建议修法**：另开 L2 任务卡，复用 `TC-0163` / `TC-0218` 的 `realloc` 动态倍增扩容模式，统一消除 `cg.ext_*`、`el_ext_*`、`cg.ext_data_*`、`cg.ext_decl_*` 的固定上限与静默截断。
- **关联**：`TC-0355`、`TC-0163`、`TC-0218`

### BUG-168 `#[interrupt]` 在 x64（C11 与 `matumc`）只把 `ret` 改为 `iretq`，未按 ADR-0023 决策 1 保存/恢复被修改的易失寄存器
- **状态**：Fixed（`TC-0359`；2027-01-01T21:18:58+08:00）
- **发现时间**：2027-01-01T21:06:52+08:00
- **位置**：
  - `src/backend/x64_ir.c:2082-2084`（`emit_function_epilogue` 仅 `iretq`；`is_interrupt` 无其他序言/尾声处理）
  - `compiler/src/codegen_x64.mtm:11474-11476`（仅 `iretq` 替代 `ret`）
  - `docs/adr/0023-os-interrupt-and-mmio-primitives.md` §决策 1（要求后端在序言保存被修改的易失寄存器并在 `iretq` 前恢复）
- **现象**：用 `build/release/matumc-stage0.exe --target=x64-freestanding -S -c` 编译
  `#[interrupt] unsafe function isr(): void { g = helper(g); }`，产出
  `matumc_fn_isr PROC` 直接 `push rbp; mov rbp, rsp; ...; call matumc_fn_helper; ...; iretq`，
  全程无 `push/pop` 保存 `rcx`/`rdx`/`r8`/`r9`/`rax` 等易失寄存器；被中断上下文在中断返回后寄存器已被破坏。
- **判定**：实现与 `ADR-0023` 决策 1 契约不一致（双前端同缺，属 `CM-22` 评估面）；现有测试 `freestanding/interrupt_emits_iretq` 只断言 `iretq` 存在，未覆盖寄存器保存。
- **建议修法**：另开 L2 任务卡，在两端 `#[interrupt]` 序言/尾声按 ABI 保存全部易失 GP（及被使用的 XMM）寄存器或在文档中明确收窄决策 1 为「仅裸函数跳板用法」并新增相应诊断/回归。
- **修复（`TC-0359`）**：两端 `#[interrupt]` 序言在 `push rbp` 前压入全部 14 个 GP 寄存器（`rax`/`rbx`/`rcx`/`rdx`/`rsi`/`rdi`/`r8`–`r15`，112 字节保持 16 字节调用对齐），尾声在 `mov rsp, rbp; pop rbp` 后逆序弹出再 `iretq`。新增 `tests/freestanding/test.py` 用例 `freestanding/interrupt_saves_gp_regs`。
- **验证**：红基线（改前）`freestanding` stage0 `28/29`、self-hosted `20/21`（仅新用例缺全部 GP push/pop 失败）；绿：`python tools/verify.py --bootstrap --force` → `VERIFY OK`（230.33s；stage0 `63 suites | 1196/1196 passed`，self-hosted `63 suites | 927/927 passed`，28 模块固定点 SHA-256 `053589E3E8849953527627BBFB8B68AA17193333EA801D318F89E6856B14A295`）。
- **关联**：`ADR-0023`、`CM-22`、`FR-30`、`TC-0359`

### BUG-169 `src/ir/irgen.c` 使用 `errno`/`ERANGE` 但缺 `#include <errno.h>`，Linux/glibc 构建失败
- **状态**：Fixed（`TC-0360`；2027-01-01T22:35:00+08:00，工作树已修待授权提交）
- **发现时间**：2027-01-01T21:36:00+08:00
- **位置**：`src/ir/irgen.c:1326`（`errno = 0;`）、`1329`（`ERANGE`）；引入提交 `6b2fe32`（`TC-0352` contextual integer literal typing）
- **现象**：ubuntu 宿主（glibc/gcc 15.2.0）`python3 tools/verify.py --bootstrap --force` 在 build (stage0) 门禁失败：`irgen.c:1326:5: error: errno undeclared`、`1329:18: error: ERANGE undeclared`。Windows/MSVC 因传递包含侥幸编译通过，属平台差异回归。
- **判定**：代码缺陷（TC-0288 之后最后一次 Linux stage0 构建于 `de70957`，`6b2fe32` 在其后落地且未经 Linux 实测）。
- **修复（`TC-0360`）**：`src/ir/irgen.c` 头部按字母序新增 `#include <errno.h>`；全仓扫描确认仅此一处实际使用 `errno` 而缺包含（`backend_gas.c`/`x64_ir.c` 仅注释提及）。
- **验证**：远端打 patch 后 `python3 tools/verify.py --bootstrap --force` build (stage0) PASS（4.49s），bootstrap（自举定点 29.70s）PASS。
- **关联**：`TC-0352`、`TC-0360`、`CM-03`、`RISK-02`

### BUG-170 测试夹具 Linux 宿主平台分支缺失：compiler_pkg 平台表、freestanding 物件格式期望、l2_tmp_isolation 汇编后缀、cfg POSIX 基线、extern_let ELF 入口垫片
- **状态**：Fixed（`TC-0360`；2027-01-01T22:40:00+08:00，工作树已修待授权提交）
- **发现时间**：2027-01-01T21:48:00+08:00
- **位置**：
  - `tests/compiler_pkg/test.py:60-63`（`is_darwin` 两档分支，Linux 落入 win64/masm/`.asm`/`.obj`）
  - `tests/freestanding/test.py` `tatum_coff64_obj`（物件格式仅 COFF/Mach-O 两档，无 ELF64 档）
  - `tests/l2_tmp_isolation/test.py:25`（`ASM_EXT` 仅 darwin 为 `.s`）
  - `tests/cfg/test.py` `base_hashes`（C11 `hw` POSIX 档仅有 macOS 实测值）
  - `tests/extern_let/test.py` `build_and_link_run`（POSIX 链接 `-e kernel_main`，ELF 静态可执行无 PE 入口返回包装）
- **现象**：Linux 宿主 stage0 全量 38 例失败中，上述夹具缺陷贡献 10 例：freestanding `tatum_coff64_obj`（期望 Mach-O magic 实得 ELF `0x464c457f`）、cfg `noncfg_baseline_hw`（C11 SHA 基线不含 Linux 实测档）、l2_tmp_isolation `manifest_mtmi_contract_preserved`/`explicit_S_default_asm_preserved`（期望 `.asm` 实得 `.s`）、extern_let 6 例（`ret` 弹出 argc 当返回地址，gdb 实测 RIP=0x1=argc 导致 SIGSEGV）。
- **判定**：测试夹具跨平台缺陷（与 BUG-115/BUG-116 macOS 同类，Linux 版本）；extern_let 段错误非 matum 编译器缺陷——freestanding 契约禁止产物含运行时胶水（`test_linux.py:252` 禁 `syscall`/`matum_start`），进程退出属 OS/链接侧职责，Windows 由 PE 入口返回语义隐式覆盖。
- **修复（`TC-0360`）**：compiler_pkg 头部改三档宿主分支（Linux：`.s`/`.o`/`--syntax=tatum -f elf64`，hosted 链接 `-e _start`）；freestanding 物件校验加 ELF64 档（magic `0x7f454c46`、EI_CLASS=2、EI_DATA=1、e_type=1、e_machine=62）；l2_tmp_isolation `ASM_EXT` 改 Windows/POSIX 两档；cfg C11 `hw` 新增 Linux 档 `85A187013F74A32501108915993CF30FDEF28ECAD88284AC1A0CB5AE6BED74BE`（实测见卡附注；C11 `multi` 与 L2 两档 Linux 实测与既有 POSIX 档一致故不新增）；extern_let Linux 分支组装 `_start` 启动垫片（`xor ebp,ebp; call kernel_main; mov edi,eax; mov eax,60; syscall`）参与链接。
- **验证**：远端 `python3 tools/test.py -c freestanding,cfg,extern_let,l2_tmp_isolation --compiler build/release/matumc-stage0` 后 freestanding `29/29`、cfg `46/46`、extern_let `23/23`、l2_tmp_isolation `10/11`（仅 rom8086 例阻塞于宿主未装 nasm，环境项）；全量 `--bootstrap --force` stage0 失败 38 降至 28。
- **关联**：`TC-0360`、`BUG-115`、`BUG-116`、`TC-0334`、`CM-03`、`ADR-0054`

### BUG-171 matumc Linux 宿主分支缺失：`driver.mtm` 硬编码 `cmd /c tatum` 且发射的方言汇编 `extern sym:TYPE` 不被 tatum elf64 接受
- **状态**：Fixed（`TC-0362`；2027-01-01T23:05:00+08:00，工作树已修待授权提交）
- **发现时间**：2027-01-01T21:52:00+08:00
- **位置**：
  - `compiler/src/driver.mtm`（汇编/链接命令硬编码 `cmd /c tatum ...`，仅 TC-0200/TC-0201 增加 Darwin 分支，无 Linux 分支）
  - `compiler/src/codegen_x64.mtm`（hosted 产物 `extern sym:BYTE/WORD/...` 方言，tatum elf64 报 `AS156: extern requires a list of symbol names`）
- **现象**：Linux 宿主 stage0 全量 28 例失败中 20 例由此产生：compiler_pkg 15 例（`out_exe` 为 matumc 自举编译器 `build/compiler_pkg_test`：`-o` 全流程报 `/bin/sh: 1: cmd: not found` 8 例；两步汇编报 AS156 5 例）+ os_primitives_l2 5 例（同 `cmd: not found`）。
- **判定**：matumc Linux 宿主支持缺口。目标分派（`assemble_one`/`run_tatum_link` 的 `g_target_linux` 分支）、Linux Win32 shim 层（`emit_linux_win64_shims` + `convert_masm_to_linux`，含 `_start` 入口）均已存在，缺的只是宿主探测与默认目标接线——Linux 宿主无显式 `--target=` 时默认发射 Win64/MASM 形态并走 `cmd /c` 工具链。
- **修复（`TC-0362`）**：`driver.mtm` 新增 `g_host_linux` + `host_is_linux()`（探测 `/etc/os-release`、`/proc/version`）；`path_sep_byte()` Linux 宿主返回 `/`；无显式 `--target=` 时 Linux 宿主默认 `linux-x64`（镜像 Darwin 宿主默认 `darwin-x64` 模式）；`assemble_freestanding_one` 新增 Linux 宿主分支（`tatum --syntax=tatum -f elf64/bin`，无 `cmd /c`）；UEFI 链接分支扩为含 Linux 宿主；manifest 多模块中间产物 Linux 宿主用 `.s`；临时清理 Linux 宿主走已知名删除（追加 `.s/.o` 变体）；`backend_8086.mtm` 新增 `set_host_linux()`，`b86_run_nasm` Linux 宿主直接调 nasm。
- **验证**：Linux（ubuntu）`python3 tools/verify.py --bootstrap --force`（含 nasm PATH）：gates + build + bootstrap 全 PASS（自举定点 stage2==stage3 SHA-256 `C568A638...`），stage0 失败 28 → 10，compiler_pkg 15 → 3、os_primitives_l2 5 → 0；Windows 自举定点 stage2==stage3 SHA-256 `03DAFD27...`，compiler_pkg 43/43。
- **关联**：`TC-0362`、`ADR-0053`、`ADR-0081`、`CM-03`、`NP-15`

### BUG-172 compiler_pkg cm18/cm19 优化断言按 Win64/MASM 文本形态检查，Linux 宿主路径断言失效
- **状态**：Fixed（`TC-0362` 追加；2027-01-01T23:25:00+08:00，工作树已修待授权提交）
- **发现时间**：2027-01-01T22:52:00+08:00
- **位置**：`tests/compiler_pkg/test.py`（cm18_s2_strength_reduce、cm19_s1_leaf_loop_opt、cm19_s2_callee_saved_xmm 三处提取与断言）
- **现象**：`TC-0362` 接线后 Linux 宿主 stage0 全量余 3 例：cm18_s2_strength_reduce、cm19_s1_leaf_loop_opt、cm19_s2_callee_saved_xmm。三例运行结果正确（exit 42/42、双次编译确定性通过、O1 行数 1733→1541），但断言按 MASM 文本标记提取与匹配：`test_i32 PROC`/`main ENDP` 提取函数体、`idiv rcx`/`div rcx`/`imul rax, rcx`/`shl rax,`/`EXTERN sym:PROC` 精确串。Linux 宿主 matumc `-S` 发射 Tatum 语法（`test_i32:` 无 PROC/ENDP、lea 带 `[rel ...]`），全部匹配不上。
- **判定**：测试夹具跨平台缺陷（BUG-170 同族，Win64/MASM 文本形态假设），非编译器缺陷——优化在 SysV 路径同样生效（运行值与确定性均正确）。此前被 BUG-171 的 `cmd: not found`/AS156 失败掩盖。
- **修复（`TC-0362` 追加）**：三处提取按 `is_linux` 分档（Linux 用 `name:` 标签，函数体边界 `test_i32:`→`main:`、`leaf_loop:`→`add_via_ptr:`、`leaf_fp_many:`→`main:`）；断言按 Linux 实测（ubuntu `build/compiler_pkg_test` O1 产物）分档：cm18_s2 移位序列 `shl rax,`/`shr rax,`/`sar rax,`/`and rax,`；cm19_s1 reg_cache 改测 `xmm2`（SysV 循环体实测仅占 xmm0-xmm4，标量留内存，r8/r9 缓存为 Win64 形态）；cm19_s2 改断言产物无 `movdqu` callee-saved 保存序列（SysV xmm0-15 全 caller-saved，无须保存/恢复，Win64 的 xmm6 保存断言仅 Windows 分档要求）。
- **残项（跟踪）**：SysV 路径循环内存在 `[rbp - 16]` spill（Win64 循环无 spill）——SysV 寄存器分配器质量差距，属优化质量非正确性缺陷，随 CM-19 后续工作跟踪；本次不新增 BUG 编号，在 cm19_s2 Linux 分档注释中注明。
- **验证**：ubuntu `python3 tools/test.py -c compiler_pkg --compiler build/release/matumc-stage0` → **43/43**；Windows（matumc.exe）→ **43/43**（Win64 断言形态原样，零回归）；Linux 全量 stage0 失败 10 → **7**（余全部为 tatum 跨仓：abi 4 + uefi 3）。
- **关联**：`TC-0362`、`BUG-170`、`BUG-171`、`CM-18`、`CM-19`、`CM-03`

### BUG-173 C11 Linux 平台层链接命令未向 `tatum-link` 透传 `-g`，`matumc -g` 的 ELF64 宿主可执行不含 `.debug_*`/`.symtab`
- **发现时间**：2027-01-01T23:38:00+08:00
- **位置**：`src/platform/linux/linux_asm.c:75`（`linux_assemble_link_many` 固定拼 `tatum-link -e _start -o <exe>`，未按 `g_debug_info` 追加 `-g`）；对照 `src/platform/macos/macos_asm.c:136-148` 同样未传（Mach-O 当前不支持 `--emit-symtab`）
- **现象**：ubuntu 上 `build/release/matumc-stage0 -O0 -g -o dbg dbg.mtm` 与不带 `-g` 的产物逐字节相同（均 4756 B）。分步验证：`tatum --syntax=tatum -f elf64 -g dbg.asm -o dbg_g.o` 产出含 `.debug_abbrev/.debug_info/.debug_line/.debug_aranges/.rela.debug_*` 的 72600 B 对象；再执行平台层同款 `tatum-link -e _start -o exe dbg_g.o`（无 `-g`）仍得 4756 B，调试节被丢弃。`tatum-link --help` 显示 `-g, --emit-symtab` 为 opt-in（仅静态 ELF64/PE 输出支持），需显式传入才会合并 `.debug_*` 与 `.symtab/.strtab`。
- **判定**：matum 代码缺陷。`ADR-0071` 决策 4 的「平台层向 tatum 转发 `-g`」只覆盖了汇编阶段（`linux_assemble_freestanding` 与 `linux_assemble_link_many` 的 `tatum` 调用），漏掉链接阶段的 `tatum-link`。既有 `tests/ir_ssa` 的 `-g` 用例只断言 `%line` 标记与程序退出码，未断言 ELF 节存在，故未暴露。同类缺口（只登记、不在本卡修）：`src/platform/windows/win_masm.c` 的宿主 PE 链接批处理 `write_tatum_batch_many` 同样只在 `tatum` 汇编行带 `-g`，`tatum-link` 行无 `-g`；Windows 暂无 CodeView/PE 调试节验证手段，留作后续。
- **状态**：Fixed（`TC-0363`；2027-01-02T09:12:40+08:00 实测收口）。`src/platform/linux/linux_asm.c:75` 按 `g_debug_info` 在链接命令中追加 `-g`（`tatum-link -g -e _start -o <exe>`）。红基线：`ir_ssa/test_cm10_s3_linux_debug_sections` 失败 `hosted -g ELF lacks .debug_line/.symtab: ['', '.bss', '.data', '.shstrtab', '.text']`（74/75）；绿阶段：同套件 75/75 PASS，ubuntu `matumc-stage0 -O0 -g` 产出 `.debug_abbrev/.debug_info/.debug_line/.debug_aranges/.symtab/.strtab`，`readelf --debug-dump=decodedline` 显示 `%line` 行号 2/3/4；无 `-g` 产物 SHA-256 `995bb1f0d2bbef33435902e31eca6b1d04028b85bb47d0c399abf00ca4da26b1` 与改动前一致（I-05）。残留（非本卡）：`src/platform/windows/win_masm.c` `write_tatum_batch_many` 的 `tatum-link` 行仍不传 `-g`；macOS 不支持 `--emit-symtab`。
- **关联**：`ADR-0071`、`TC-0336`、`TC-0337`、`TC-0363`、`CM-10`、`BUG-174`、`BUG-180`

### BUG-174 外部 `tatum-link` ELF64：NOBITS `.bss` 的 `file_off` 对齐填充写入文件流，默认输出节头表错位且 `-g` 链接报 `LK011`
- **发现时间**：2027-01-01T23:38:00+08:00
- **位置**：外部 `tatum` `src/link/link_elf_out.c`（`f8b47ca2`，本地 master `c28e6e01` 同）：`set_section_offsets` rw 循环为 `.bss` 写 `file_off` 并按对齐推进；`link_elf_build` / `link_elf_build_debug` 的可分配节输出循环对 `bss` 同样执行 `put_zero(out, s->file_off - out->len)` 对齐填充
- **现象**：最小复现 `repro.asm`（`.text` 返回 42、`.data` 3 字节 `db 1,2,3`、`.bss` `resb 16`），ubuntu 源码全新构建 `f8b47ca2`：
  - `tatum --syntax=tatum -f elf64 repro.asm -o repro.o && tatum-link -e main -o repro_nog repro.o` → rc=0、可运行，但 `readelf -S` 报 `Size of section 1 is larger than the entire file!`、`Reading 120259084288 bytes extends past end of file`，节头字段整体错位（`.data` 末尾 4099，`.bss` 对齐到 4104，多填的 5 字节把关后所有偏移挤偏）。
  - `tatum --syntax=tatum -f elf64 -g repro.asm -o repro_g.o && tatum-link -g -e main -o repro_g repro_g.o` → `repro_g: error[LK011]: cannot build ELF image`（rc=1）。临时副本插桩确认：`rw_file_end=4099`、`.bss off=4104`、`.debug_abbrev off=4099`，写调试节前 `out->len=4104 > 4099` 触发 `goto fail`。
  - 对照：去掉 `section .bss` 的 `repro2.asm`，默认与 `-g` 链接均成功且 `readelf -S` 干净。
  - matum 宿主 ELF 必中：运行时 `.data` 307 B（结尾 4403）+ 8 对齐 `.bss`（起 4408）。
- **判定**：外部依赖 `tatum` 代码缺陷（matum 不修改 tatum，红线 11）。已向 `tatum/.ai/inbox/` 发交接单 `MATUM-20270101-tatum-link-elf64-bss-layout.md`（含复现、插桩证据、修复与回归建议，并提示 ubuntu `tatum/build/release/bin` 二进制过期——2026-12-27 构建自 `aeb7dd0b`，源码已是 `f8b47ca2`）。
- **状态**：Fixed（上游 tatum `04f381bf` / `6144c789` 修复，ubuntu 重建 release 二进制后实测解阻：2027-01-02T09:10+08:00 `tatum --syntax=tatum -f elf64 -g -o app_hosted.o app_hosted.asm` + `tatum-link -g -e _start -o app_hosted_linked app_hosted.o` → rc=0、含 `.debug_abbrev/.debug_info/.debug_line/.debug_aranges/.symtab/.strtab`、运行退出码 42；原 `LK011` 与节头错位不再复现）
- **关联**：`ADR-0071`、`CM-10`、`BUG-173`、交接单 `MATUM-20270101-tatum-link-elf64-bss-layout.md`

### BUG-175 matumc Linux 宿主生成程序的 Win32 兼容垫片缺口：缺 `SetEnvironmentVariableA`，且 `FindFirstFileA`/`CreatePipe`/`CopyFileA`/`TerminateProcess`/`CreateProcessA` 探针行为不符
- **状态**：Fixed（`TC-0365`；2027-01-02T00:05:00+08:00 登记；2027-01-02T00:42:00+08:00 经用户确认，修复并入 `CM-12` S2 范围——垫片按 SysV 寄存器映射在 ADR-0072 S2 原生发射路径上一次性移植（C11 `src/backend/backend_gas.c` 实现集为蓝本），不另开承接卡，避免先按 Win64 映射移植、S2 翻默认 ABI 后二次改造；2027-01-02T03:26:37+08:00 验证通过收口）
- **修复（`TC-0365`）**：`compiler/src/codegen_target.mtm` `emit_linux_win64_shims` 整段改写为 SysV 参数映射（`rdi/rsi/rdx/rcx/r8/r9`），`is_linux_shim_sym` 与全局符号表纳入 `SetEnvironmentVariableA`；补齐 env override 表、getdents64 目录枚举状态机、`CreatePipe`/`SetHandleInformation`、`CopyFileA`、`TerminateProcess`、`CreateProcessA` `__matum_child_envp` + `STARTF_USESTDHANDLES` dup2、`GetLastError`/`Sleep` 及 `.bss` 状态。
- **验证**：ubuntu 上 `bootstrap/matumc` `compiler_pkg` 43/43（7 个 `shim_*` 全绿），自宿主 `872/880`（余 8 项 = tatum 外部 7 + `extern_let` 1 环境限制）；Windows 侧 `compiler_pkg` 43/43 不变。
- **发现时间**：2027-01-02T00:05:00+08:00
- **位置**：`compiler/src/codegen_target.mtm` `is_linux_shim_sym`（符号清单未含 `SetEnvironmentVariableA`）与 `emit_linux_win64_shims`（既有 Linux 垫片行为）
- **现象**：ubuntu 上以自举 `bootstrap/matumc` 运行 `python3 tools/test.py --compiler bootstrap/matumc --include-bootstrap -j 4`，`compiler_pkg` 套件 36/43，7 例失败：
  - `compiler_pkg/shim_env_roundtrip`、`compiler_pkg/shim_last_error_clear_keeps_env`：链接失败 `tatum-link: error[LK005]: undefined symbol 'SetEnvironmentVariableA'`（垫片符号表与发射清单均无该 API，EXTERN 未被过滤也未定义）。
  - `compiler_pkg/shim_find_file_enum`（exit=1）、`compiler_pkg/shim_pipe_handle_info`（exit=1）、`compiler_pkg/shim_copy_file`（exit=1，目标文件未生成）、`compiler_pkg/shim_terminate_process`（exit=3）、`compiler_pkg/shim_create_process_stdio`（exit=1）：编译/链接成功，运行结果与 `tests/compiler_pkg/test.py` 的 shim 探针契约不符。
- **判定**：matumc Linux 目标的 Win32 兼容垫片实现缺口（`convert_masm_to_linux` 追加的 `emit_linux_win64_shims` 覆盖不全/行为未对齐）；C11 Linux 后端走自有垫片路径不受影响（stage0 `compiler_pkg` 43/43）。
- **验证**：修复前 `bootstrap/matumc` 自举套件 888/902（14 失败 = tatum 侧 abi 4 + uefi 3 + 本条目 7）。
- **关联**：`TC-0364`、`CM-03`、`CM-12`、`TC-0362`、`ADR-0055`、`ADR-0052`、`ADR-0072`

### BUG-176 matumc Linux 宿主对显式非默认目标未设置方言标志，`--target=x64-freestanding`/`uefi` 仍发射 MASM 文本
- **状态**：Fixed（`TC-0364`；2027-01-02T00:32:52+08:00 补录登记，修复随本轮授权提交入库）
- **发现时间**：2027-01-02T00:05:00+08:00（`TC-0364` 自举套件首跑 32 例失败分类）
- **位置**：`compiler/src/driver.mtm`（Linux 宿主分支仅在非显式默认目标路径调用 `codegen_x64::set_linux_x64(1)`；Darwin 宿主为无条件 `set_darwin_x64(1)`）
- **现象**：ubuntu 上 `bootstrap/matumc` 自举套件 870/902 中 12 例失败（`extern_let` 6、`freestanding` 2、`l2_tmp_isolation` 1、`uefi` 3）：显式 `--target=x64-freestanding`/`uefi` 编译出的 `.s` 含 MASM 文本（`PUBLIC`、`EfiMain PROC`、`EXTERN sym:TYPE`），`tatum --syntax=tatum` 报 `AS156`/`AS121`。
- **判定**：代码缺陷。x64 方言是宿主工具链属性（Linux 宿主只有 tatum/NASM 链），与目标是否显式指定无关，应镜像 Darwin 宿主的无条件设置。
- **修复（`TC-0364`）**：`driver.mtm` Linux 宿主检测处无条件 `set_linux_x64(1)`（与 `backend_8086::set_host_linux(1)` 并列），并从默认目标分支移除（`g_target_linux = 1` 保留）；freestanding/库单元经 `is_lib` 仍抑制 Win32 垫片追加。
- **验证**：修复后 ubuntu 自举套件 888/902（`extern_let` 23/23、`freestanding` 21/21、`l2_tmp_isolation` 8/8、`dynamic_trait` 11/11）；Windows `verify.py --bootstrap --force` VERIFY OK（stage0 1196/1196、self-hosted 927/927，固定点 `3CED1242...`）。
- **关联**：`TC-0364`、`CM-03`、`ADR-0053`、`ADR-0072`、`BUG-175`

### BUG-177 `codegen_x64.mtm` 动态 vtable 发射硬编码 MASM（`PUBLIC`/`QWORD`/`.const`），POSIX 目标产出非法汇编
- **状态**：Fixed（`TC-0364`；2027-01-02T00:32:52+08:00 补录登记，修复随本轮授权提交入库）
- **发现时间**：2027-01-02T00:05:00+08:00（`TC-0364` 自举套件首跑 32 例失败分类）
- **位置**：`compiler/src/codegen_x64.mtm` `dyn_ensure_vtable` 与 vtable 段头发射（约 `:12584`）
- **现象**：ubuntu 自举套件 `dynamic_trait` 3 例失败（`test_heterogeneous_array`、`test_supertrait_dispatch`、`test_value_receiver_thunk`）：POSIX 输出含 `PUBLIC name`、`    QWORD sym`、`    .const`，`tatum` 报 `AS165: got '.'`、`AS121: unsupported instruction 'QWORD'`；Darwin POSIX 路径同潜伏（本会话无 macOS 宿主未复验）。
- **判定**：代码缺陷。动态 vtable 发射未走 `ADR-0072` S1 引入的 dialect-aware emitter helper（`emit_public_prefix`/`emit_data_int_prefix`），与静态数据的发射路径不一致。
- **修复（`TC-0364`）**：`dyn_ensure_vtable` 改用 `emit_public_prefix(vb, is_pos)` 与 `emit_data_int_prefix(vb, 8, is_posix_target())`；vtable 段头 POSIX 发射 `section .rodata`，非 POSIX 保持 `.const` + `ALIGN 8` 字节不变。
- **验证**：ubuntu `dynamic_trait` 11/11；Windows 全量 VERIFY OK（同 BUG-176）；非 POSIX 发射字节不变。
- **关联**：`TC-0364`、`CM-03`、`ADR-0072`、`BUG-176`

### BUG-178 C11 编译出的 `matumc-stage1` 在编译任意含 `str` 形参的函数时段错误

- **状态**：Fixed（`TC-0368`；2027-01-02T10:05:26+08:00 双平台 VERIFY OK 后关闭）
- **发现时间**：2027-01-02T04:45:00+08:00
- **位置**：`src/ir/irgen.c:3402`（`build_call_args`）与 `src/ir/irgen.c:2648`（`resolve_overload`）；误编译的 L2 源码为 `compiler/src/codegen_x64.mtm:11492-11495` 的 `ab_str(fn_ab, ...)` / `ab_int(fn_ab, ...)`（`fn_ab: asm_buf::AsmBuf` 隐式传给 `pointer(AsmBuf)` 形参），使 C11 stage0 编出的 `bootstrap/matumc-stage1.exe` 在双槽形参序言首次 `ab_str` 处崩溃；外显为任何含 `str`/`i128` 形参的编译崩溃
- **根因**：L2 前端对「结构体左值传给 `pointer(T)` / `ref(T)` 形参」采用隐式取址（`emit_lvalue_addr`），而 C11 `build_call_args` 无该分支，落到 `lower_ident` 的 `IR_LOAD` 并把结构体首字段当指针，发射 `mov eax, dword ptr [rbp-40]` 而非 `lea rax, [rbp-40]`。经隔离插桩副本 `build/probe/bug178/ctree` 的 C11 生成汇编比对确认；同条件 `i128` 形参亦触发，说明是通用的指针形参取址缺口而非 `str` 专属。
- **现象**：`bootstrap/matumc-stage1.exe` 编译任何含 `str` 形参的函数即崩溃（无输出产物）：
  - 最小复现 `sp_min.mtm`：`function take(x: str): i32 { return 0; } function main(): i32 { return 0; }` → `bootstrap/matumc-stage1.exe sp_min.mtm -S -o sp_min.s`，退出码 `139`（Segmentation fault）；不带 `-S` 同样 `139`。
  - 对照：`function take(x: String)` 与 `function take(x: i32)` 同一输入 `-S` 均 `rc=0`；C11 stage0 自身编译 `sp_min.mtm` `-S` `rc=0`；`bootstrap/matumc-stage2.exe` / `bootstrap/matumc.exe`（由 stage1 生成）编译同一输入 `-S` `rc=0` 且可运行（`strparam_bug.mtm` 编译产物返回 `3`）。
  - HEAD 已存在：用 `HEAD` 快照 `build/probe/oldtree/build/release/matumc-stage0.exe`（HEAD 版 C11，`--version` 输出 `matumc 0.1.0`）编译 `oldtree/compiler/matum.toml` 得 `old_s1_from_oldc11.exe`，对同一 `sp_min.mtm` 同样 `rc=139`；`TC-0366` 改动的 C11 编译出的 stage1 行为一致。
- **判定**：代码缺陷（C11→L2 代码生成缺陷，`stage1` 由 C11 编译产生时触发；与 `BUG-158` 同属一类）。非 `TC-0366` 回归：HEAD 快照复现、stage2/stage3 自举固定点不受影响（编译器自身源码不触发该路径），但会影响所有使用 C11 stage0 产出的 stage1 编译含 `str` 形参用户程序的场景。
- **修复（`TC-0368`）**：`src/ir/irgen.c` `build_call_args` 在形参为指针/引用且实参为同名义类型的结构体/枚举值时调用 `lower_struct_base` 传源地址（单 GP 槽、`*ssa_ok = 0`），并在名义类型不符时复用既有 `struct type mismatch in argument N` 诊断；`resolve_overload` 同步允许该隐式取址匹配（+2 惩罚分，精确指针匹配优先）。新增双前端用例 `tests/refs/test_struct_arg_decay.mtm`（期望 `13\n4\n3`）与 `tests/compiler_pkg/test.py::bug178_stage1_str_param`（新 stage1 编译 `str` 形参源码）。
- **验证**：红阶段 `tests/refs` 23/24（`test_struct_arg_decay` FAIL，stage0 编译产物 `run=139`；L2 stage2 同用例 `13\n4\n3`），`tests/compiler_pkg` 43/44（`bug178_stage1_str_param` FAIL `exit=3221225477`），原复现 `sp_min.mtm` `rc=139`。绿阶段 `tests/refs` 24/24、`tests/compiler_pkg` 44/44，新 stage1 编译 `p2.mtm`/`sp_min.mtm` 均 `rc=0`；双平台 `python tools/verify.py --bootstrap` 退出 `0`（ubuntu `79.04s`、stage0 `1196/1196` + 自托管 `943/943`、固定点 `81E077FB35DB044E59EB1C7786299201BB991710D9D4338AEA7F2ED97043E71E`；Windows 结果见 `SESSION-20270102-06.md`）。
- **关联**：`TC-0368`、`TC-0366`、`ADR-0082`、`BUG-158`

### BUG-179 Linux 宿主 L2 `assemble_freestanding_one` 将 UEFI 对象汇编为 elf64，自托管 `uefi` 3 例报 LK009

- **状态**：Fixed（`TC-0367`；2027-01-02T05:24:51+08:00 双平台 VERIFY OK 后关闭）
- **发现时间**：2027-01-02T05:13:27+08:00（ubuntu 自托管全量验证）
- **位置**：`compiler/src/driver.mtm:813-819`（`g_host_linux` 分支）
- **现象**：ubuntu 自托管 `matumc` `tests/uefi/` 3 例（`basic_pe32plus`、`custom_entry`、`default_efi_ext`）失败，`tatum-link: error[LK009]: --reloc and --def are only valid for PE output` / `--subsystem is only valid for PE output`；同环境 stage0 `uefi` 5/5 PASS。
- **判定**：代码缺陷。C11 `src/platform/linux/linux_asm.c:206-218` 的 `PLAT_BUILD_UEFI` 固定 `-f win64` 产 COFF64；L2 Linux 分支仅按 `.bin`→`bin`、其余→`elf64` 推导，导致 UEFI `.obj` 被汇编成 ELF64，`tatum-link` 对非 PE 输入拒绝 PE-only 参数。对照实验：同一 `efi_basic.s`，`-f elf64` + efi 链接 → `LK009` rc=2；`-f win64` + 同链接 → rc=0 且产出 1024 B PE32+ `.efi`。
- **修复（`TC-0367`）**：`driver.mtm` Linux 宿主分支在 `g_target_uefi != 0 || g_win64_tatum != 0` 时选择 `fs_fmt = "win64"`；其余路径不变。
- **验证**：Linux `python3 tools/verify.py --bootstrap --force`（tatum `6144c789`）`VERIFY OK` 79.36s，stage0 `1193/1193`、自托管 `941/941`、固定点 `246F64FD6BB96CB66BDF5A2DC657DFF6FB7DCEA2893FF914DCBBC0CFDF42503C`；Windows PowerShell `python tools/verify.py --bootstrap` `VERIFY OK` 213.21s，stage0 `1234/1234`、自托管 `965/965`、固定点 `D3788D30BF985B8B7287505686E03CDE240F09CDB9F0F7962EE45BDE13F77844`。
- **关联**：`TC-0367`、`CM-03`、`NP-13`、`ADR-0031`、`BUG-175`

### BUG-180 外部 tatum DWARF `.debug_line` 文件名取汇编输入名而非 `%line` 源文件名，GDB 无法按 `.mtm` 源码行下断点

- **状态**：Fixed（2027-01-02T09:36:34+08:00 双平台 VERIFY OK 后关闭）。上游 tatum `e0585079`（`TC-533` / `BUG-094`）使 DWARF `DW_AT_name`/`file_names` 跟随 `%line` 文件名；此外 matum `src/backend/x64_ir.c`（`TC-0363` 附录）在宿主 `emit_code_header` 前补 `%line 1 "<source>"`，使首个产出字节的 `.text` span 受源文件标记管辖（tatum `ADR-0099` D2/D3 单表契约）。ubuntu 实测 `matumc-stage0 -O0 -g -o app_g app.mtm` → `gdb -batch -ex "break app.mtm:3"` 停在 `main () at app.mtm:3`，`list` 打印 `.mtm` 源码、`bt`/`info line` 正确；`-O1 -g` 非折叠程序停在 `calc () at app_o1.mtm:3` 且 `bt` 显示 `calc`→`main` 帧。红阶段 74/75（`.debug_line file name is not cm10_s3_dbg.mtm: ['CU: /tmp/matum_583515_0.s:']`）→ 绿 75/75；无 `-g` 产物 SHA 不变。
- **发现时间**：2027-01-02T09:11:00+08:00
- **位置**：外部 `tatum` `src/lang_run.c:315,518` 将汇编输入路径 `name` 传给 `dwarf_emit_elf`；`tatum/src/dwarf.c:243-276`（`emit_line`）以 `put_cstr(b, name)` 写唯一 `file_names` 表项（`emit_info` 的 `DW_AT_name` 同），而 `src_line` 走 `lang_ir_debug_line` 取 `%line` 行号
- **现象**：ubuntu `matumc-stage0 -O0 -g -o app_g app.mtm` 产出含 DWARF 的 ELF，`readelf --debug-dump=decodedline` 显示 `%line` 行号 2/3/4 但文件名为 `/tmp/matum_<pid>_0.s`（链接后已删除的临时汇编）；`gdb 17.1 -batch -ex "break app.mtm:3"` 报 `No source file named app.mtm.` / `No stack.`；`break /tmp/matum_564655_0.s:3` 可停在 `%line 3` 对应指令（`main () at /tmp/matum_564655_0.s:3`，`bt` 为 `#0 main ()`，`info line` 可解析地址区间），但无法显示 `.mtm` 源码文本。
- **判定**：外部依赖 `tatum` 的 DWARF 源文件名字段缺陷（`ADR-0071` §背景 2/正例假设 `%line` 中的 `foo.mtm` 成为 `.debug_line` 文件名，与 tatum 实现不符）。matum `BUG-173` 修复后行号映射已正确，按红线 11 不改 tatum，通过交接单请求在 `emit_line`/`emit_info` 中优先采用 `%line` 携带的文件名。
- **关联**：`TC-0363`、`CM-10`、`BUG-173`、`ADR-0071`、交接单 `2027-01-02-matum-dwarf-line-file-from-srcmark.md` 与回执 `TATUM-20270102-dwarf-line-file-from-srcmark-receipt.md`、tatum `TC-533` / `BUG-094` / `e0585079`

### BUG-181 L2 `matumc` compiling `let m: u64 = 9223372036854775808;` fails with `error: tatum assemble failed`

- **Status**: Fixed (2027-01-02, pending commit)
- **Discovered**: 2027-01-02 during `CM-16 S2` (`TC-0375`) while running `tests/bit_ops/test.py` on self-hosted `bootstrap/matumc.exe`.
- **Symptom**: `function main(): void { let m: u64 = 9223372036854775808; println(popcnt(m)); }` exited `1` with `error: tatum assemble failed` and stderr `The system cannot find the path specified.`. By contrast, `let z: u64 = 0;`, `let a: u64 = 18446744073709551615;`, and `let m: u64 = 1; m = m << 63;` all compiled and ran cleanly on L2.
- **Root cause**: `compiler/src/codegen_abi.mtm` `cfg_ab_int(ab, v: i64)` negated negative values in signed `i64` (`x = 0 - x`). For `INT64_MIN` (`-9223372036854775808`, i.e., `9223372036854775808u64`), `0 - x` wrapped back to negative, so `while (x > 0)` emitted zero digits and produced `mov rax, -`, causing Tatum to fail assembling.
- **Fix**: Negate and format digits using `u64` (`let ux: u64 = cast(u64, v); if (v < 0) { neg = 1; ux = 0 - ux; }`) in `cfg_ab_int`, and replaced the shift workaround in `tests/bit_ops/test.py` with the literal `let msb: u64 = 9223372036854775808;`.
- **Verification**: `python tools/verify.py --bootstrap` passed (`matumc-stage2.exe == matumc-stage3.exe` SHA256 `22C34E6990A5E9288F09BAE93A9810BECD3A19E1EED0E8A878527822810E2FE9`; stage0 `1261/1261`, `bit_ops` `12/12`; self-hosted `990/990`, `bit_ops` `11/11`).

### BUG-182 L2 `backend_8086.mtm` `b86_int` / `b86_write_int` negate `i32` in signed arithmetic (`INT32_MIN` overflow)

- **Status**: Fixed (2027-01-02, pending commit)
- **Discovered**: 2027-01-02 while fixing `BUG-181` (auditing `x = 0 - x;` integer-formatting patterns across `compiler/src/*.mtm`).
- **Symptom**: For `v == -2147483648` (`INT32_MIN`), `b86_int` and `b86_write_int` negate in signed `i32` (`x = 0 - x`), which wraps back to `-2147483648`; the `while (x > 0)` digit loop runs 0 times and emits only `"-"`. Reproduced with `bootstrap/matumc.exe --target=8086-rom` on `function main(): void { let x: i16 = -2147483648; }`, which emitted `integer literal -- does not fit in 16 bits on target 8086-rom (minimum is -32768)`.
- **Location**: `compiler/src/backend_8086.mtm:85-109` (`b86_int`) and `compiler/src/backend_8086.mtm:156-180` (`b86_write_int`).
- **Impact**: Low — `b86_write_int` is used for diagnostics (e.g., line numbers), and 8086 is a 16-bit target so `INT32_MIN` rarely occurs in practice.
- **Fix**: Converted `v` to `u32` before negation (`let ux: u32 = cast(u32, v); if (v < 0) { ... ux = 0 - ux; }`) in both `b86_int` and `b86_write_int`, mirroring the `BUG-181` fix in `codegen_abi::cfg_ab_int`.
- **Verification**: `python tools/bootstrap.py` passed (`matumc-stage2.exe == matumc-stage3.exe` SHA256 `D3E7CDBC8314F993C2952D3E71AA0A310BE1523F81DEEB755A369CEBF9676E59`); the same repro now calls `b86_write_int(-12, -2147483648)` and formats `-2147483648` (exposing the separate `gate_lit` prefix issue logged as `BUG-183`).

### BUG-183 L2 `backend_8086.mtm` `gate_lit` double-negates negative literals `>= 2147483648` in diagnostic message

- **Status**: Fixed (2027-01-02, pending commit)
- **Discovered**: 2027-01-02 while verifying `BUG-182`.
- **Symptom**: Compiling `function main(): void { let x: i16 = -2147483648; }` with `bootstrap/matumc.exe --target=8086-rom` emits `error: integer literal --2147483648 does not fit in 16 bits on target 8086-rom (minimum is -32768)` (double minus sign).
- **Location**: `compiler/src/backend_8086.mtm:462-463` (`gate_lit` prints `"integer literal -"` and then passes `cast(i32, val)` to `b86_write_int`).
- **Impact**: Low — diagnostic text formatting only; compilation still fails with the expected error on out-of-range 8086 literals.
- **Fix**: Mirrored the positive branch in `gate_lit`: only call `b86_write_int(-12, cast(i32, val))` when `val <= cast(u64, 2147483647)`, otherwise emit `"overflow"`.
- **Verification**: `python tools/verify.py --bootstrap` passed (`180.67s`, `matumc-stage2.exe == matumc-stage3.exe` SHA256 `8A77AEE1BF46A287211BC21ADF96BC7811A1435BA9E53F5F1081F97FB56863BD`, stage0 `1261/1261`, self-hosted `990/990`). Repro confirmed: `-2147483648` emits `integer literal -overflow does not fit in 16 bits on target 8086-rom (minimum is -32768)`; `-40000` emits `integer literal -40000 does not fit in 16 bits on target 8086-rom (minimum is -32768)`.

### BUG-184 L2 `matumc` Win64 caller passes `f64` argument in GP register (`r8`) instead of `xmm2`

- **Status**: Fixed (2027-01-02)
- **Discovered**: 2027-01-02 during `CM-16` S3 (`TC-0376`) while running `tests/avx2_vec/edge_scalar_run` on self-hosted `bootstrap/matumc.exe`.
- **Symptom**: Calling `poly_sum(start: i64, n: i64, init: f64)` with `poly_sum(0, 0, 10.0)` compiled by `bootstrap/matumc.exe -O1` returns `0` instead of `10`, and `poly_sum(0, 100, 5.0)` returns `10000` instead of `10005`.
- **Evidence**: The callee prologue correctly reads `movsd xmm7, xmm2`, but the caller (`main PROC`) emits `lea rax, matum_flt_0; movsd xmm0, qword ptr [rax]; sub rsp, 8; push rax; mov r8, qword ptr [rsp + 0]` — pushing the literal's address instead of the float value and passing it in `r8` instead of `xmm2`.
- **Location**: `compiler/src/codegen_x64.mtm` (Win64 call-argument emission path; `git grep "movsd xmm2," compiler/src/` has 0 matches).
- **Impact**: Medium — any L2-compiled Win64 call passing `f64`/`f32` in mixed GP+XMM register slots 1–3 passes garbage/address in GP regs instead of `xmm1`–`xmm3`.
- **Fix**: Tracked per-slot float tag `win_fty[16]` in the Win64 caller path in `compiler/src/codegen_x64.mtm`; for `TY_F32()`/`TY_F64()` scalar arguments, evaluated via `emit_expr_as_type(cg, cur, w_fty)` and stored `xmm0` into the 16-byte arg slot via `movss`/`movsd`, then loaded register slots 0–3 into `xmm0`–`xmm3` (matching parameter position) in both the `ac <= 4` and stack-arg (`ac > 4`) branches. Re-enabled `avx2_vec/init_scalar_run` for `bootstrap/matumc.exe` in `tests/avx2_vec/test.py`.
- **Verification**: `python tools/verify.py --bootstrap` passed (`249.09s`, `matumc-stage2.exe == matumc-stage3.exe` SHA256 `1FBB05C3E576C4C769E0ED79DA9D6FED559F1094B11124964CA8DBBC884D80E5`, stage0 `1273/1273`, self-hosted `993/993`, `avx2_vec` `12/12` on stage0 and `3/3` on self-hosted including `init_scalar_run`). Also verified mixed GP + `f32` + `f64` across register slots 0–3 and stack slots 4–5 under `-O0` and `-O1`.
