---
card: TC-0009
title: 用 MSYS2 的 mingw64 GCC 重建 matumc 并跑全套件
level: L1
status: Done
owner: AI 协作（WorkBuddy）
created: 2026-11-15T17:45:00+08:00
related_requirements: [NFR-02, NFR-04]
related_adr: [ADR-0002]
related_risks: [RISK-02]
---

# TC-0009 用 MSYS2 的 mingw64 GCC 重建 matumc 并跑全套件

## 背景

`04-tech-selection.md` §2 把「编译器本体零第三方依赖、只允许 C11 标准库与目标平台 API」列为硬约束，但到 2026-11-15 为止**这条约束只用 MSVC 验证过**：所有构建与全量测试都出自 MSVC 14.51 一个编译器。单一编译器既分不清「代码是标准 C11」和「代码是 MSVC 方言」，也挡不住编译器特定行为掩盖的缺陷。

用户指出「之前 MSYS2 是可用的」。上一轮（TC-0007）只把 MSYS2 当成了 `as` 的提供者，没意识到它同样提供完整 GCC 工具链（`mingw-w64-x86_64-gcc`，pacman 可装）。这不是跨平台问题，是可以当场取证的**第二个编译器**问题。

## 目标

1. 用 MSYS2 的 mingw64 GCC 配 CMake/Ninja 重建 `matumc.exe`，记录编译期诊断。
2. 用它跑完整测试套件，给出数字（不是「应该也能过」）。
3. 划清边界：**同一平台换编译器 ≠ 跨平台证据**；GCC 不进入必需工具链清单。

## 范围（白名单）

- 文档：`plan/status.md` §5/§7、`09-operations.md` §4.2
- `.ai/`：本卡、索引、会话记录
- 构建产物：`tests/_test_tmp/gccbuild/`（gitignored，**不入库**）

不允许改动：`src/`、`CMakeLists.txt`、任何套件与用例、`documents/04-tech-selection.md`（GCC 只是验证手段，不改技术选型的依赖清单）。本卡不改 `test.ps1`（无 `-Compiler` 参数时用临时替换产物的办法取证，见「实际做法」）。

## 验收标准

| # | 判据 | 检查方式 | 结果 |
| --- | --- | --- | --- |
| C1 | GCC 能配置并通过 CMake 构建 | `cmake -G Ninja -DCMAKE_C_COMPILER=<mingw64>\bin\gcc.exe` → `--build` | **通过**：0 error，19/19 目标链接成功 |
| C2 | 产出的编译器能正常编译与运行 | `control_flow/test_control_flow.mtm` → 运行产物比对 `ExpectOutput` | **通过**：输出 `1/1/1/10/1/1` |
| C3 | 全套件在 GCC 产物下通过 | 15 个套件逐个跑，统计 `PASS` 与退出码 | **通过**：**130 PASS / 0 FAIL / 15 个套件全部 exit 0** |
| C4 | 编译期诊断可解释，无隐藏错误 | 解析构建日志的 `warning:` | **通过**：22 条（16 `-Wformat-truncation`、6 `-Wunused-function`），0 error |
| C5 | 主产物已还原，工作区不带污染 | `build/matumc.exe` 字节数回到 MSVC 值；`build/` 无 `.bak` 残留 | **通过**：178 176 字节，`.bak` 已删 |
| C6 | 文档门禁全绿 | 四条命令 | **通过**（0/0/0/0） |

## 实际做法

1. `pacman --noconfirm -S --needed mingw-w64-x86_64-gcc`（装到 `C:\Users\marcv\Tools\msys64`）。
2. `cmake -S . -B tests/_test_tmp/gccbuild -G Ninja -DCMAKE_C_COMPILER=.../mingw64/bin/gcc.exe -DCMAKE_BUILD_TYPE=Release`。
3. 跑套件时临时把 `build/matumc.exe` 备份成 `build/matumc-msvc.bak`、换成 GCC 产物，跑完立刻还原——根 `test.ps1` 没有 `-Compiler` 参数（各套件脚本有，但根入口靠固定路径探测）。

## 实际结果

| 项 | 值 |
| --- | --- |
| 编译器 | `gcc.exe (Rev4, Built by MSYS2 project) 16.2.0` |
| 构建配置 | CMake 4.3.1（VS 自带）+ Ninja，`CMAKE_BUILD_TYPE=Release` |
| 产物 | `tests/_test_tmp/gccbuild/matumc.exe`，**288 478 字节**（MSVC Release 为 178 176 字节） |
| 警告 | 22 条：`win_masm.c` 11、`main.c` 4、`parser.c` 3、`irgen.c` 2、`x64_ir.c` 2 |
| 警告构成 | 16 `-Wformat-truncation`（`snprintf` 拼接可能截断，均为窄缓冲拼路径）、6 `-Wunused-function` |
| 套件结果 | **15/15 exit 0，130 PASS，0 FAIL** |
| 耗时 | 逐套件合计 3 分 21 秒（`datatypes` 单套件 64 s 为主） |

## 偏离项与边界

偏离 1（没跑一次连续全量）：第一次尝试 `.\test.ps1` 跑全量时，在进入 `modules` 套件前**停滞超过 5 分钟无任何输出**（进程空闲、无子进程），被迫终止；随后同产物单独跑 `modules` **19 s 通过**，`tests/modules/test_modules.mtm` 单独编译也正常（exit 0）。**未复现，未定性**；现象与清理配额触顶时的 safe-delete 反复告警同时出现，怀疑与清理/回收站交互有关，但没有证据，不写结论。因此改用「逐套件跑」取得等价覆盖。

偏离 2（不改根入口）：取证需要一个可指定编译器的入口，本次靠临时替换产物完成，没有给 `test.ps1` 加 `-Compiler`。代价是这条验证无法一键复跑（命令记在 `09-operations.md` §4.2）。若要长期化，需另开卡。

边界 1（**不是跨平台证据**）：GCC 产物仍是 Windows/PE 目标，走的还是 MASM 后端。GAS/Linux 的链接与运行缺口一字未动（见 `plan/status.md` §5）。

边界 2（GCC 不在必需工具链里）：`04-tech-selection.md` §3 仍然只列 MSVC。GCC 是本卡的验证手段，缺了它不影响构建与发布。

遗留观察（未修，不属本卡）：`x64_ir.c` 的 `gp32`/`gp64` 是「声明为 `static` 但从未定义」的死声明，`parser.c` 的 `is_struct_keyword`/`skip_struct_decl`/`skip_enum_decl` 与 `irgen.c` 的 `emit_move` 是完全未调用的函数。MSVC `/W4` 不报这些，GCC 报了。清理属代码改动，需另开卡。

## 收口

- 状态：`Done`（2026-11-15T17:45:00+08:00）
- 验证：C1–C6 全过；130 PASS / 15 套件 exit 0；主产物已还原为 MSVC 178 176 字节
