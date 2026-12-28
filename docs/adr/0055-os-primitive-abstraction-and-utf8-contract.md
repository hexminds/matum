---
title: OS 原语抽象层与 UTF-8 单一文本契约
adr_id: ADR-0055
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-29
source_of_truth: false
---

# ADR-0055：OS 原语抽象层与 UTF-8 单一文本契约

## 状态

`Accepted`（2026-12-29 用户批准；此前于 2026-12-29 起草为 Proposed）。本 ADR 自接受起作为 L2 变更的授权记录，按「决策 6」的切片逐卡实施，不一次性铺开：S1 由 `TC-0211` 起各片独立开卡（五要素方案先行、先红后绿、`python tools/verify.py --bootstrap` 收口）。

**过渡态口径（P-04）**：截至本 ADR 接受时，`src/lib/sys.mtm` 仍直接 `extern` Win32 接口并以 `sys_*` 旧函数面服务 `compiler/src/`；POSIX 目标仍由后端 trailer 的同名 Win32 垫片承接；`sys_win`/`sys_linux`/`sys_darwin` 实现与 `std.sys` 平台无关原语面随 S1 落地，旧垫片在 S3 才从 POSIX trailer 移除。落地进度以 `docs/plan/status.md` 与 `.ai/task-cards/` 为准，未完成前不得把目标态写成现状。

**S2 进度（滚动更新，细节以任务卡为准）**：`TC-0215`（2026-12-29）完成 S2 第一批——`src/lib/sys.mtm` 去掉全部 Win32 `extern`，旧 `sys_*` 面退化为只调 `__sys_*` 的垫片段（`sys_argv` 缓冲不足改 `-1`、argv 走 `GetCommandLineW` 分词、`sys_exec_ptr` 经 `spawn_shell`、`sys_file_close` 成功 `0`/失败 `-1`）；`compiler/src/main.mtm` 的 STDOUT/STDERR 原始写与 `Sleep` 迁到 `write_file`+`std_handle` / `sleep_ms`；`GetEnvironmentVariableA` 因 L2 跨模块 `Result` 匹配缺口（BUG-041 族，BUG-109）暂留，随该缺口修复再迁 `env_get`。目录枚举、文件属性、`SetEnvironmentVariableA` 与进程管道仍在后续卡。

本 ADR 为 **L2** 变更：触及标准库契约（预置库 `std` 层新增平台无关 OS 原语面）、`compiler/src/` 自举编译器源码、C11 与 L2 双前端/双后端运行时、平台层选文件机制与测试契约。批准后按「决策 6」的切片逐卡实施，不一次性铺开。

## 背景

1. **字符串与文本的既有契约是 UTF-8。** `ADR-0008` 规定字符串字面量为 UTF-8 字节串、`len` 为字节数；`src/lib/memory.mtm`（`core.memory`）已提供严格 `utf8_validate`、编解码、字符边界与字符计数原语；`docs/design/memory.md` 定义 `Str` 为借用 UTF-8 文本、`CStr` 为不保证 UTF-8 的 NUL 结尾字节串；`char` 是 1 字节整数，不是宽字符。语言层面没有 `wchar_t` / UTF-16 字符串类型。
2. **当前编译器与预置库把 Win32 API 当作跨平台运行时原语。** `src/lib/sys.mtm` 首行注释即 `CRT-free CLI arguments & child process execution (Windows)`，直接 `extern` 声明 `GetCommandLineA`、`CreateFileA`、`CreateProcessA`、`WaitForSingleObject`、`ReadFile`、`WriteFile`、`CloseHandle` 等；`compiler/src/` 的 `main.mtm`、`pkg_fetch.mtm`、`pkg_verify.mtm`、`pkg_meta.mtm`、`codegen_x64.mtm`、`backend_8086.mtm` 与 `src/lib/sys.mtm` 合计约 230 处 Win32 符号引用（`GetEnvironmentVariableA`、`SetEnvironmentVariableA`、`FindFirstFileA`/`FindNextFileA`、`CreateDirectoryA`、`RemoveDirectoryA`、`DeleteFileA`、`MoveFileA`、`CopyFileA`、`CreatePipe`、`SetHandleInformation`、`TerminateProcess` 等）。
3. **POSIX 目标用「伪造同名 Win32 符号」承接上述调用。** `ADR-0054` 决策 4 把「`compiler/` 所需 Win32 surface 兼容垫片按目标选择实现」固化为 macOS 运行时边界；实现上 C11 后端 `src/backend/backend_gas.c` 的 Linux/Darwin trailer 与 L2 自举前端 `compiler/src/codegen_x64.mtm` 各发射一份 Win32 垫片（实际存在四份：C11 Linux、C11 Darwin、L2 Linux、L2 Darwin）。调用方代码依赖 104 字节 `STARTUPINFO` 偏移（`dwFlags` 在 +60、`hStdInput/Output/Error` 在 +80/88/96）、`FIND_DATA` 布局、`HANDLE_FLAG_INHERIT`、Win32 错误码（如 183、145）；POSIX 版 `CreateProcessA` 只能隐式经 `/bin/sh -c` 解释命令行，且忽略 `lpApplicationName` 与 `lpCurrentDirectory`。
4. **窄/宽文本语义在 Windows 与非 Windows 之间不一致。** Windows 目标目前调用 `*A` 接口，编码是系统 ANSI 代码页（中文 Windows 为 CP936）；非 Windows 目标只处理字节串（约定 UTF-8）；`src/lib/stdio_win.mtm` 又通过 `SetConsoleOutputCP(65001)` / `SetConsoleCP(65001)` 全局切换控制台代码页。结果：中文路径、中文命令行参数、中文环境变量在 Windows 上是否可用取决于机器区域设置与 ACP，跨平台语义不一致，且 `*A` 与 CP65001 混用。
5. **已有正确的分层先例。** `src/lib/stdio.mtm` 定义平台无关 API，`stdio_intrinsics.mtm` 提供底层 intrinsic，`stdio_win.mtm` / `stdio_linux.mtm` / `stdio_darwin.mtm` 由平台层 `platform_stdio_file()` 按目标选择实现。OS 原语层应沿用同一模式，而不是继续在汇编 trailer 中冒充 Win32。
6. **2026-12-29 用户方向**：不应以 Windows 接口 API 定义原语，至少应设计一个抽象层、由各平台实现；同时必须给出窄字节与宽字节的合理方案。

## 约束

- `I-02` / `I-12`：`src/ir/` 必须保持平台无关；平台相关代码只允许出现在 `src/platform/**`、`src/backend/**` 与按目标选择的平台实现文件中（沿用 `stdio_{win,linux,darwin}.mtm` 先例，目标选择由平台层提供，不进入 IR 与驱动公共路径）。
- `I-05`：自举固定点必须保持可复现；迁移导致编译器源码与运行时变化时，固定点 SHA-256 允许且必须在某一确定性切片上一次性更新基准，并登记旧值、新值与切片依据，不得漂移两次。
- `I-06`：每条原语契约需正/负/边界用例；不得新增 skip、不得放宽既有断言；`compile_error` 仍需断言诊断片段。
- `I-10`：本 ADR 是 L2 变更的授权记录，`Accepted` 前不得改实现。
- `ADR-0008`：语言字符串保持 `{ptr, len}` UTF-8 胖指针，不引入宽字符类型；`P-01` 确定性、`P-02` 语义显式、`P-04` 文档不把未实现写成现状。
- `ADR-0054`：macOS x86_64 hosted 目标已立项；Windows 目标为基线主平台，行为不得下降；Linux 既有目标不得回归。
- `ADR-0030`：预置库按 `core` / `alloc` / `std` 分层；`std.sys` 属 `std` 层，`core.memory` 的零堆 UTF-8 原语保持无堆。
- `P-06` / `ADR-0006`：不引入第三方依赖；仍经 `tatum` / `tatum-link` 等外部汇编器与链接器落地（`I-04`）。
- 首期只覆盖 Windows x64、Linux x86_64、macOS x86_64 hosted 与既有受控目标（`x64-freestanding`、`uefi`、`8086-rom`）的能力边界，不新增目标架构。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A：在 Matum 预置库中建立平台无关 OS 原语层 `std.sys`，按目标选择 `sys_win` / `sys_linux` / `sys_darwin` / 裸机子集实现；上层只依赖 `std.sys`；文本统一 UTF-8，Windows 边界严格 `UTF-8 ↔ UTF-16LE`；后端只保留入口/内存/syscall 运行时，Windows 目标的 CRT-free Win32 兼容层保留但收敛 | 原语以 Matum 语义（枚举/结构体/返回码）定义，不再是 Win32 方言；编码差异封装在平台实现内；新目标只需实现原语面；编译器源码摆脱 Win32 常量/结构体偏移；与既有 `stdio` 分层同构；可逐片迁移保绿 | 工程量跨标准库、双前端、双后端与 `compiler/src/`；需一次性重算 L2 固定点；Windows `*A→*W` 改动需 Windows 实跑验证（本机 macOS 覆盖不到）；短期存在旧垫片与新原语并存的过渡态 | **采纳** |
| B：保留现有垫片机制，只把符号改成中性命名的 `__matum_os_*`，仍由后端汇编生成实现 | 改动量最小；名字上不再出现 Win32 | 调用方仍手写结构体偏移、错误码与句柄语义，方言只是改头换面；编码与错误模型仍泄漏；每新增平台仍要重写整套 ABI；未解决窄/宽字节问题 | 否决：治标不治本，`P-02` 不满足 |
| C：上层按平台分支（条件编译或运行期 `host_is_*`）分别调用 Win32 / POSIX 原生 API | 各平台能用最自然的接口 | 平台差异泄漏进 `compiler/src/` 与用户源码；语言尚无 `#[cfg]` 条件编译（在后续计划内），运行期分支会编出不可达平台代码并破坏确定性与固定点；同一逻辑三份实现，违背 `I-12` | 否决：把方言问题扩散到所有调用点 |
| D：全平台统一采用 UTF-16 宽字符串作为原语文本表示 | Windows 侧无转换 | 与 `ADR-0008` UTF-8 字符串、`StrBuf`、`core.memory` UTF-8 原语直接冲突；POSIX 路径/argv/env 是字节串，反向往返转码；`wchar_t` 宽度跨平台不同（2 vs 4 字节）反而制造新的平台差异；文本体积与序列化/锁文件字节序约定全部受影响 | 否决：破坏既有语言与库契约 |
| E：维持 `*A` 接口，依赖 Windows 应用清单的 `activeCodePage=UTF-8` 或用户手动切换系统区域设置 | 不改调用点 | `tatum-link` 产物不保证携带清单；无法依赖用户机器设置；Linux/macOS 不存在 ACP 概念；中文等非 ACP 字符仍可能乱码 | 否决：依赖外部不可控条件，不可移植 |

## 决策

采纳方案 A。具体边界如下：

### 1. 原语归口：`std.sys` 是唯一平台无关 OS 原语面

- 平台无关 API 定义在 `src/lib/sys.mtm`（`module std.sys`）。上层（`compiler/src/*.mtm` 与用户程序）只通过该模块访问 OS；`compiler/src/` 不得新增 Win32 `extern`、不得按宿主写平台分支。
- 原语域固定为：进程参数（argc/argv）、环境变量读取/设置、文件打开/读取/写入/关闭、文件元数据/删除/移动/复制、目录创建/删除/枚举、管道创建、进程创建/等待/退出码/终止、标准句柄（stdin/stdout/stderr）、时间与睡眠、进程退出、统一错误。超出该域的 OS 能力暂不纳入。
- API 以 Matum 语义表达：用 `enum` 描述模式与标准流策略（如 `StdioKind { Inherit, Pipe, Null }`）、用 `struct` 描述请求（如 `ProcSpec { argv..., stdin/stdout/stderr 策略, 重定向句柄, 环境覆写, cwd }`）、用统一错误码枚举表达失败（见决策 5）。具体签名与内存所有权（借用缓冲 / 调用方缓冲 / 分配器参数）由实施任务卡五要素定稿，但**不得出现 Win32 常量、结构体偏移、`HANDLE` / `DWORD` 语义或错误码数值**。
- 预置库各模块若需要 OS 能力（`fileio`、`sys` 等）一律经 `std.sys`，不再各自 `extern` Win32。

### 2. 平台实现按目标选择

- 沿用 `stdio` 分层与平台层 `platform_*` 选文件机制：
  - `sys_win`：直接调用 Win32（文本接口全部 `*W`，见决策 4）；
  - `sys_linux`：Linux 系统调用封装；
  - `sys_darwin`：Darwin 系统调用封装；仅对 Darwin 无可用系统调用覆盖的能力（目前为进程创建）借 libSystem `_posix_spawn` 与 `_posix_spawn_file_actions_*`，且引用按需发射，不破坏无进程创建产物的静态 Mach-O；
  - 裸机/受限目标（`x64-freestanding`、`uefi`、`8086-rom`）：只提供能力表允许的子集，越界调用在编译期报错，不生成链接期未定义符号。
- 平台实现内部允许出现该目标的系统调用号、结构体布局、libSystem 符号与平台错误码；这些细节不得泄漏到公共 API、`src/ir/` 或驱动层。
- 平台选择由平台层统一提供（与 `platform_stdio_file()` 同机制）；目标实现文件沿用 `stdio_{win,linux,darwin}.mtm` 先例置于 `src/lib/`，与 `I-12` 约束的编译器平台代码（`src/platform/**`、`src/backend/**`）分工一致。

### 3. 后端运行时收缩

- C11（`src/backend/backend_gas.c`）与 L2（`compiler/src/codegen_x64.mtm`）的 POSIX trailer 不再发射 `CreateProcessA`、`CreateFileA`、`FindFirstFileA`、`GetEnvironmentVariableA` 等 Win32 命名垫片；只保留目标入口 `_start`、内存例程（`memcpy`/`memset`/`memmove`/`memcmp`/`malloc` 等）、panic 默认终止与最小 syscall/intrinsic 封装。
- Windows 目标保留 CRT-free Win32 兼容层（那是 Windows 自身运行时语义，不是跨平台方言），但它只服务于 Windows 目标的 `sys_win` 实现与既有 Win32 ABI 兼容需求；不得被其他目标复制或复用。
- `CreateProcessA` 在 POSIX 上以 `/bin/sh -c` 隐式解释命令行的做法取消：原语层按 `argv` 数组定义进程创建（见决策 4）。

### 4. 文本编码契约（UTF-8 单一表示，转换只发生在平台边界）

1. **上层唯一文本表示是 UTF-8。** 语言字符串、`Str`/`StrBuf`、`std.sys` 的文本参数与返回值、诊断输出、环境变量、路径、命令行参数一律是 UTF-8 字节串；不引入 `wchar_t` / UTF-16 字符串类型，不向上层暴露 ACP、代码页或代理项概念。比较与排序按 UTF-8 字节序（沿用 `ADR-0019` / `ADR-0042` 约定），不依赖 locale collation。
2. **平台映射：**
   - **Linux**：路径、argv、env 为字节串，约定 UTF-8；`sys_linux` 原样透传，不转码，不引入 `wchar_t` / `iconv` / locale 转换。
   - **macOS**：同 POSIX 字节语义；文件名常为 NFD，`sys_darwin` **不自动做 NFC/NFD 归一化**，原样返回 OS 字节，是否归一由上层显式决定。
   - **Windows**：`sys_win` 是唯一出现 UTF-16LE 的模块。所有带文本的 Win32 接口改用 `*W` 版本：`GetCommandLineW`、`GetEnvironmentVariableW` / `SetEnvironmentVariableW`、`CreateFileW`、`CreateDirectoryW`、`RemoveDirectoryW`、`DeleteFileW`、`MoveFileW`、`CopyFileW`、`GetFileAttributesW`、`FindFirstFileW` / `FindNextFileW`、`CreateProcessW`。**禁止**调用 `*A` 文本接口、禁止 `CP_ACP` / `CP_OEMCP`、禁止依赖清单 `activeCodePage=UTF-8`。边界转换统一为一对 `UTF-8 ↔ UTF-16LE` 例程：优先使用 `MultiByteToWideChar(CP_UTF8=65001, MB_ERR_INVALID_CHARS, ...)` 与 `WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, ...)`，或等价的严格自实现；双向均拒绝非法 UTF-8、超长编码与孤立代理项（surrogate），不静默替换 `?` 或 `U+FFFD`。`WIN32_FIND_DATAW`、`STARTUPINFO`、进程信息等布局与偏移全部封在 `sys_win` 内部。
   - **UEFI**：固件字符串为 `CHAR16`，`sys_uefi` 复用同一对 `UTF-8 ↔ UTF-16` 转换实现（不复用 Win32 API）；**8086 / 裸机**：无 OS 文本原语，或仅提供显式 ASCII 最小子集，不假装支持 Unicode。
3. **进程创建按 `argv` 数组定义。** Windows 侧由 `sys_win` 按 Windows 命令行引号规则（含空格/制表符/引号时加引号、反斜杠加倍、行尾反斜杠处理）把 argv 拼成可变 UTF-16 命令行后调用 `CreateProcessW`；POSIX 侧直接用 `posix_spawn` 传 argv 数组，不再经 `/bin/sh -c` 包装。需要 shell 语义的调用方使用显式 `spawn_shell(command)` 原语，由各平台显式实现各自 shell。子进程环境块在 Windows 侧须转成 UTF-16 的 `Key=Value\0...\0\0` 并按名称不区分大小写排序。
4. **标准流与重定向分两类处理。** 重定向到文件或管道时，`stdout`/`stderr` 始终是裸 UTF-8 字节流（`WriteFile` 直接写字节，不做代码页转换），这是编译器产物通道与测试捕获的路径。Windows 附着控制台时控制台通道是 UTF-16：长期方案由 `sys_win` 以 `GetConsoleMode` 判定句柄是否为控制台，控制台输入/输出走 `ReadConsoleW` / `WriteConsoleW` 并做 UTF-8 与 UTF-16 双向转换；`src/lib/stdio_win.mtm` 现有的 `SetConsoleOutputCP(65001)` / `SetConsoleCP(65001)` 作为过渡可保留，但登记为临时实现，最终随控制台封装收敛。上层只感知字节流，不感知句柄类型。
5. **异常编码不静默吞掉。** 上层传入非 UTF-8 文本时，POSIX 入口校验与 Windows 转换失败统一映射为 `InvalidEncoding` 错误。OS 返回的文本转换失败（POSIX 上非法 UTF-8 文件名、Windows 孤立代理项）按条目返回 `InvalidEncoding`，不得把文件名悄悄改写成替换字符；确需操作任意 POSIX 字节路径的场景另设显式 `raw` 字节路径 API 并标注不可移植，不混入主 API。
6. **接口用长度化文本，缓冲归平台。** 原语接口接收长度化 UTF-8（`Str` / 指针加长度），不要求调用方手工拼 NUL 结尾 C 串；路径进入系统调用前的 NUL 终止与 Windows 的宽字符缓冲由平台实现临时准备（栈上快路径 + 堆回退），NUL 字节出现在路径中在入口即报 `InvalidArgument`。转换缓冲不跨调用持有、不向上层暴露；`core.memory` 的 UTF-8 原语可作无 Win32 环境的转换实现后备。

### 5. 错误模型统一

- 平台实现将 Win32 错误码（如 `ERROR_FILE_NOT_FOUND`、`ERROR_ALREADY_EXISTS`、`ERROR_DIR_NOT_EMPTY`、`ERROR_NO_UNICODE_TRANSLATION`）与 POSIX `errno` 映射为平台无关的统一错误枚举（至少覆盖 `NotFound`、`AlreadyExists`、`PermissionDenied`、`NotEmpty`、`InvalidArgument`、`InvalidEncoding`、`Other`；完整集合由任务卡定稿）。
- 不再向调用方暴露 Win32 错误码数值、`GetLastError` 语义或 errno 数值；现有 `__matum_last_error` 的兼容语义在迁移期内保留于 Windows 目标内部。

### 6. 迁移切片与验收

按以下切片推进，每片独立任务卡（五要素方案先行）、先红后绿、跑 `python3 tools/verify.py --bootstrap` 并保持其余套件零回归：

- **S1 原语层与平台实现**：定义 `std.sys` 契约，落地 `sys_win` / `sys_linux` / `sys_darwin` 实现与平台探针（进程、管道、文件、目录、环境、时间、错误映射、编码往返）。旧 Win32 垫片保留给尚未迁移的调用方，测试套件新增独立 `std.sys` 原语用例。
- **S2 编译器源码迁移**：把 `src/lib/sys.mtm` 与 `compiler/src/{main,pkg_fetch,pkg_verify,pkg_meta,codegen_x64,backend_8086}.mtm` 的 Win32 依赖迁到 `std.sys`；双前端同步（`compiler/src` 为 L2 自举输入，C11 与 L2 均须能编译该源码）。
- **S3 后端运行时收缩与固定点重算**：移除 C11 与 L2 的 Linux/Darwin trailer 中的 Win32 命名垫片，保留入口/内存/syscall 封装；L2 12 模块固定点 SHA-256 在此切片一次性更新基准并登记（旧值、新值、切片编号与原因），此后保持稳定。`compiler_pkg` 现有 `shim_*` 探针改写为 `std.sys` 原语语义探针（Windows 与 POSIX 同一套断言）。
- **S4 Windows 宽字符切换与实跑验证**：Windows 目标 `*A → *W` 全量切换、Windows 引号规则与环境块、控制台封装；在 Windows 机器上实跑 `verify.py` 与编码用例（macOS 本机只能验证 POSIX 分支，Windows 未验证面须登记进 `docs/plan/status.md` 与 `docs/plan/risks.md`）。

验收用例至少覆盖：中文/emoji 临时路径的创建→写入→打开→枚举→删除往返；含中文、空格、引号、反斜杠的 argv 经 spawn 原样回传；中文环境变量读/写/子进程继承；重定向捕获中文 stdout 与 stderr 逐字节一致；非法 UTF-8 输入返回统一 `InvalidEncoding`；macOS 上 NFD 文件名按原始字节返回且不归一；`compile_error` 目标能力门禁用例断言诊断片段。不得以新增 skip 或放宽断言换取通过。

### 7. 文档与发布口径

- 本 ADR `Accepted` 后：`docs/03-requirements.md`（`FR-21` / `NFR-03` 补充 OS 原语抽象与编码契约）、`docs/05-high-level-design.md`、`docs/06-low-level-design.md`（平台契约、`std.sys` 与编码契约、`stdio` 控制台口径）、`docs/09-operations.md`（Windows 编码已知坑）、`docs/07-traceability.md`（对应行同步）、`docs/plan/status.md`、`docs/plan/risks.md` 逐篇 +0.1 同批更新。
- 过渡态文档必须明确写出「旧 Win32 surface 垫片仍存在、新原语层尚未成为唯一入口」，不得把目标态写成现状（`P-04`）。

## 理由

- **直接对应 `P-02` 语义显式与 `I-02`/`I-12` 平台隔离。** 把 OS 原语从 Win32 名字与结构体偏移中解放出来，用 Matum 枚举/结构体/错误枚举定义语义，平台差异只存在于按目标选择的实现文件中；这使 `src/ir/` 与驱动层保持无平台分支，也让新目标接入成本从「复刻整套 Win32 surface」降为「实现一份 `std.sys` 原语面」。
- **编码契约是同一问题的另一半。** Matum 已用 `ADR-0008` 与 `core.memory` 选定 UTF-8 作为唯一文本表示；若原语层继续承认 `*A` 接口，语义就依赖 Windows ACP，这与 `P-01` 确定性（同输入同输出）和 `P-02` 显式语义冲突。把 `UTF-8 ↔ UTF-16LE` 严格转换封在 `sys_win` 内，既保留 Windows 全 Unicode 能力，又让两平台上层看到同一套 UTF-8 语义。
- **有现成先例且可证伪。** `stdio` 已采用「平台无关模块 + 平台实现文件 + 平台层选择」并通过全量验证；OS 原语层复制的是成熟模式而非新机制。结论可证伪：若完成 S1–S4 后 POSIX trailer 仍需发射 Win32 命名符号、或 Windows 上非 ASCII 路径/参数/环境变量实跑仍依赖 ACP 或出现乱码、或固定点无法在 S3 后一次性稳定，则本决策需复审。
- **成本可控但必须分片。** 一次性替换会同时触动双前端、双后端、标准库与自举固定点；分片保证每步都有可判定验收与可回归基线，并允许 Windows `*A→*W` 的验证独立于抽象层落地（Windows 原生实跑延迟不影响 S1–S3 在 macOS/Linux 上的验证，但 S4 未实跑前不得宣称 Windows 编码已修复）。
- **否决方案不满足约束。** B 只换名不换语义；C 把平台差异扩散到所有调用点且缺少条件编译能力；D 与 `ADR-0008` 及 `core.memory` 冲突；E 依赖不可控的外部区域设置与清单。

## 后果

- **正面**：原语以平台无关语义定义，编译器自身成为 `std.sys` 的第一个真实用户；四份重复 Win32 垫片收敛；非 ASCII 路径/参数/环境变量在 Windows 上脱离 ACP 依赖；后续 UEFI/新目标只需实现原语面与转换例程；错误处理与编码行为跨平台一致，便于测试。
- **负面**：新增一层标准库抽象与每个目标一份实现，短期维护面增加；迁移期间旧垫片与 `std.sys` 并存，存在双轨过渡成本；L2 12 模块固定点 SHA-256 会变更一次，需重新登记基准；Windows `*A→*W` 需在 Windows 机器重跑全量并补夹具编码假设；`std.sys` 的具体 API 形态一旦定稿即成公开库契约，后续调整需再走 ADR/版本策略。
- **中性 / 后续义务**：`Accepted` 后同步 `docs/03-requirements.md`（`FR-21`、`NFR-03`）、`docs/05-high-level-design.md`、`docs/06-low-level-design.md`、`docs/09-operations.md`、`docs/07-traceability.md`、`docs/plan/status.md`、`docs/plan/risks.md`；S1–S4 各自开任务卡并登记 `docs/07-traceability.md`；现有 `compiler_pkg` 的 Win32 语义探针迁移时保持等价覆盖强度；Windows/Unix 未实跑面必须如实登记。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 否 | 编译管线方向不变；`std.sys` 属预置库，不引入反向依赖 |
| I-02 | 是 | 必须守住：`src/ir/` 不出现平台 API、寄存器、方言或编码分支；平台差异只在后端/平台实现 |
| I-03 | 否 | 类型与语义解析仍只在 AST/`irgen` 完成 |
| I-04 | 否 | 仍经外部 `tatum` / `tatum-link` 产目标文件，不自写目标格式 |
| I-05 | 是 | 编译器源码与后端变化导致 L2 固定点 SHA-256 变更；在 S3 一次性更新基准并登记，此后保持稳定，不得漂移两次 |
| I-06 | 是 | S1–S4 每片配正/负/边界用例；编码与错误契约新增探针；不加 skip、不降断言 |
| I-07 | 是 | 过渡态须写明旧垫片仍在、新原语未成为唯一入口；未实现不写成现状 |
| I-08 | 是 | 受影响受控文档逐篇 +0.1 并同批提交 |
| I-09 | 否 | 生成物与报告不作为事实源 |
| I-10 | 是 | 本 ADR 即该 L2 变更的授权记录，`Accepted` 后方可改实现 |
| I-11 | 是 | `Accepted` 与实施时同步 `07-traceability.md` 的 FR/NFR ↔ 设计 ↔ ADR ↔ 测试映射 |
| I-12 | 是 | 编译器平台代码仍限于 `src/platform/**` 与 `src/backend/**`；`std.sys` 平台实现沿用 `stdio_*.mtm` 先例（按目标由平台层选择），不进入 `src/ir/` 或驱动公共路径 |

## 复审触发条件

- S1–S4 完成后，C11 或 L2 的 POSIX trailer 仍需发射任何 Win32 命名符号，或 `compiler/src/` 仍存在新增 Win32 `extern`；
- Windows 实跑中非 ASCII 路径/命令行/环境变量仍取决于 ACP（系统区域设置），或出现乱码/替换字符；
- L2 12 模块固定点在 S3 基准更新后连续两次不一致，或 `tools/verify.py --bootstrap` 在 macOS/Linux/Windows 任一宿主无法通过；
- 平台差异或编码判断被迫出现在 `src/ir/`、驱动公共路径或所有调用点的运行期分支（`I-02` / `I-12` 被破坏）；
- 语言引入 `#[cfg]` 条件编译（NP 后续计划）或原生 `String` 表示从 UTF-8 改变（`ADR-0008` 被修订），需重新评估原语层平台实现选择与编码契约；
- 新增 hosted 目标（如 ARM64/Apple Silicon）或 UEFI 进入实现阶段，需要扩展 `std.sys` 原语域或 `UTF-8 ↔ UTF-16` 例程边界。

## 关联

- 需求：`FR-21`（平台抽象）、`NFR-03`（跨平台）、`FR-20`（目标后端）、`NFR-02`（零第三方运行时依赖）
- 文档：`docs/03-requirements.md`、`docs/05-high-level-design.md`、`docs/06-low-level-design.md`、`docs/09-operations.md`、`docs/07-traceability.md`、`docs/plan/status.md`、`docs/plan/risks.md`
- ADR：`ADR-0008`（String 胖指针与 UTF-8）、`ADR-0030`（三层标准库）、`ADR-0054`（macOS hosted 目标与现有 Win32 surface 垫片口径）、`ADR-0019`（UTF-8 字节序约定）
- 追踪矩阵：`Accepted` 并完成 S1 后同步 `FR-21` / `NFR-03` 对应行（当前为提案，尚未修改矩阵）
