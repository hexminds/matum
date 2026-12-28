---
card_id: TC-0211
title: ADR-0055 S1（上）：std.sys 平台无关原语契约、POSIX 原始 syscall 原语与平台实现（文件/目录/环境/时间/错误/编码）
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

# TC-0211 ADR-0055 S1（上）：`std.sys` 原语契约 + 平台实现（文件/目录/环境/时间/错误/编码）

## 目标

按 ADR-0055（Accepted，2026-12-29）决策 1/2/4/5 落地**第一段** `std.sys` 平台无关 OS 原语面：

1. 在 C11 与 L2 双前端新增唯一的原始系统调用内建 `__syscall6(nr, a1..a6): i64`（POSIX 目标：Linux 返回原始 rax（负 errno），Darwin 把 CF 置位的 `rax=errno` 归一为 `-errno`；Windows/裸机在语义阶段拒绝）。
2. 在 `src/lib/sys.mtm`（`module std.sys`）新增平台无关契约：统一错误枚举 `SysError`、打开模式枚举 `SysOpenMode`、以及文件/目录/环境/时间域原语（UTF-8 文本、长度化、统一错误）；旧 `sys_*` Win32 面保留给尚未迁移的调用方（S2/S3 再迁移与移除）。
3. 落地平台实现 `src/lib/sys_darwin.mtm` / `sys_linux.mtm` / `sys_win.mtm`（同名内部函数，沿用 `stdio_{win,linux,darwin}.mtm` 先例）：POSIX 用 `__syscall6` 直发系统调用；Windows 用 `*W` 接口 + 严格 `UTF-8 ↔ UTF-16LE` 边界转换（`MultiByteToWideChar`/`WideCharToMultiByte`，失败返回 `INVALID_ENCODING`）。
4. 平台层新增 `platform_sys_file()` 选文件（Windows→`sys_win.mtm`、Linux→`sys_linux.mtm`、macOS→`sys_darwin.mtm`），C11 预置库表与 L2 导入解析接入该文件。
5. 新增独立套件 `tests/std_sys/`，用同一套断言覆盖错误映射、UTF-8 中文路径往返、环境变量往返、重命名/删除、目录创建/删除、时间单调与睡眠、非法 UTF-8 路径 `INVALID_ENCODING`；并在 `tests/compiler_pkg/` 增 `compile_error` 探针锁住 `__syscall6` 在非 POSIX 目标的拒绝诊断（`--target=x64-freestanding`、`--target=8086-rom`）。

**不在本卡范围（S1 其余域与后续切片）**：目录枚举（`readdir`）、管道与进程创建（`spawn`/`argv` 数组/标准流策略）、文件元数据/复制、Windows `compiler/src` 迁移（S2）、POSIX trailer Win32 垫片移除与 `compiler_pkg` 探针改写（S3）、Windows 实机 `*A→*W` 全量切换验证（S4）。目录枚举/管道/进程作为 S1 下段另开任务卡。

## 依据（原文引用）

- `FR-21`：「平台抽象：汇编+链接、默认产物名、源文件后缀、路径列表分隔符、`stdio` 实现文件选择…」（已由 ADR-0055 扩展为 `std.sys` 平台实现文件选择与 UTF-8 单一文本契约）
- `NFR-03`：「跨平台：Windows x64 与 Linux x86_64…」（ADR-0055 补充：平台文本语义统一 UTF-8、错误模型统一原语错误枚举）
- 设计章节：`docs/06-low-level-design.md` §8「OS 原语层 `std.sys` 契约（ADR-0055）」
- ADR：`ADR-0055`（Accepted，2026-12-29）决策 1/2/4/5/6

## 变更级别与理由

L2：新增编译器原始 syscall 内建（C11 `src/ir/` + `src/backend/x64_ir.c`，L2 `compiler/src/codegen_x64.mtm`）、平台层选文件契约（`platform.h` + 三平台实现）、预置库/导入解析接入与标准库公开契约（`std.sys` 新原语面）。依据 ADR-0055 决策 6 的 S1 切片。

## 加载的上下文

- [x] AGENTS.md
- [x] docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md
- [x] docs/06-low-level-design.md §2（IR 内建契约）、§8（预置库契约）
- [x] src/lib/sys.mtm、stdio.mtm、stdio_{win,linux,darwin}.mtm、memory.mtm（UTF-8 原语）
- [x] src/main.c（`read_stdio_pair`/`read_runtime_source`）、src/platform/*/platform_*.c、src/backend/x64_ir.c（`emit_intrinsic`）、compiler/src/main.mtm（导入解析）、compiler/src/codegen_x64.mtm（内建调用发射与运行时助手）

## 允许改动的文件（白名单）

- `src/ir/ir.h`、`src/ir/irgen.c`（新增 `IRI_SYSCALL6` 与 `__syscall6` 内建识别/降级/不安全门槛/目标拒绝）
- `src/backend/x64_ir.c`（`IRI_SYSCALL6` 发射）
- `compiler/src/codegen_x64.mtm`（L2 `__syscall6` 内建发射 + `__matum_syscall6` 运行时助手 + 栈参路径目标映射；`is_extern_declared` 仅认 `is_extern == 1`；8086 拒绝 `__syscall6`）
- `compiler/src/ast.mtm`、`compiler/src/parser.mtm`（偏离补加：`AstNode.is_extern_decl` 区分 `extern` 声明与无体前向声明，见 BUG-094）
- `compiler/src/main.mtm`（解析到 `sys` 导入/清单模式预置 `src/lib/sys.mtm` 时同时加入平台 `sys_<target>.mtm`；清单模式补 `core.mtm` 可见性边）
- `src/lib/sys.mtm`（`std.sys` 契约新增）；新增 `src/lib/sys_darwin.mtm`、`src/lib/sys_linux.mtm`、`src/lib/sys_win.mtm`
- `src/main.c`（`PRELUDE_MAX_FILES` 7→8，预置加入 `platform_sys_file()`）
- `src/platform/platform.h`、`src/platform/windows/platform_win.c`、`src/platform/linux/platform_linux.c`、`src/platform/macos/platform_macos.c`（`platform_sys_file()`）
- 新增 `tests/std_sys/`（`meta.json`、`test.py`、夹具 `.mtm`）；`tests/compiler_pkg/test.py`（`compile_error` 探针）
- 文档：`docs/06-low-level-design.md`（§2 内建表 + §8 `std.sys` 契约现状）、`docs/07-traceability.md`、`docs/03-requirements.md`、`docs/05-high-level-design.md`、`docs/plan/status.md`、`docs/plan/risks.md`、`.ai/bug-log.md`（如发现缺陷）、`.ai/sessions/`、索引（`gen_ai_index.py` 产物）；ADR-0055 转 Accepted 同批的 `docs/00-index.md`、`docs/adr/README.md`、`docs/09-operations.md`

## 明确禁止

- 不迁移 `compiler/src/` 调用方、不删 POSIX trailer Win32 垫片（S2/S3 范围）；不改 `compiler_pkg` 现有 `shim_*` 探针。
- 不在公共 `std.sys` API 暴露 Win32 常量/`HANDLE`/`DWORD`/错误码数值或 errno 数值；不在 `src/ir/` 出现寄存器/方言文本。
- 不放宽/删除既有断言，不新增 skip；`compile_error` 不得用跳过目标代替。
- 不引入第三方依赖；不改调用约定、不改 `core.memory` UTF-8 原语语义。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `src/ir/ir.h`：`IRI_*` 末尾追加 `IRI_SYSCALL6`（既有编号不变）。
   - `src/ir/irgen.c`：`is_intrinsic`/`is_unsafe_intrinsic` 加入 `__syscall6`；`lower_call_expr` 在 `arg_count == 7` 时降级；`lower_intrinsic` 结果类型 `TYPE_I64`；`g_freestanding || !g_target_default_sysv` 时报 `intrinsic '__syscall6' is only supported on POSIX hosted targets`。
   - `src/backend/x64_ir.c`：`IRI_SYSCALL6` 发射：7 实参逐个 `emit_load_scalar` 落 64 字节栈槽 → `rdi/rsi/rdx/r10/r8/r9` + `rax=nr` → `syscall`；Linux 原样返回 rax，Darwin `jnc ok; neg rax; ok:`；非 POSIX 分支发 `ud2`（语义阶段已拒绝，仅兜底）。
   - `compiler/src/codegen_x64.mtm`：内建识别 `is_syscall6`（7 参）跳过常规符号解析；在 `ac<=4` 与栈参两条调用路径均把调用目标写为 `__matum_syscall6`；运行时助手区新增 `__matum_syscall6 PROC/ENDP`（Win64 参数布局 `rcx=nr, rdx=a1, r8=a2, r9=a3, [rsp+40..56]=a4..a6`，映射到 SysV syscall 寄存器；Darwin 目标追加 CF→`neg rax` 归一）。
   - `compiler/src/main.mtm`：导入解析遇到裸 `sys`、以及清单模式预扫到 `src/lib/sys.mtm` 时，调用 `maybe_add_prelude` 追加按 `g_target_darwin/g_target_linux` 选择的 `sys_darwin/sys_linux/sys_win` 到输入表（去重由 `path_already_added` 承担）。
   - `src/lib/sys.mtm`：新增 `SysError`（`OK, NOT_FOUND, ALREADY_EXISTS, PERMISSION_DENIED, NOT_EMPTY, INVALID_ARGUMENT, INVALID_ENCODING, IO, OTHER`）、`SysOpenMode`（`READ, WRITE_CREATE, WRITE_TRUNCATE, READ_WRITE`）与导出 API：`env_get/env_set/open_file/read_file/write_file/close_file/path_exists/path_remove/dir_create/dir_remove/path_rename/time_ms/sleep_ms`；入口用 `core.memory` 的 `utf8_validate` 校验全部文本参数，非法 UTF-8 返回 `INVALID_ENCODING`；内部以 `__sys_*` 无体声明 + 平台实现，返回约定：`>=0` 成功值，`-1-err` 表示 `SysError` 枚举数值（`OK=0` 起）。
   - `src/lib/sys_darwin.mtm` / `sys_linux.mtm` / `sys_win.mtm`：定义同名 `__sys_*`；POSIX 经 `__syscall6` 直发系统调用并映射各自 errno 到统一错误；Windows 经 `*W` Win32 调用与严格 `UTF-8 ↔ UTF-16LE` 转换。平台文件只用枚举序号的字面量（注释标明对应 `SysError` 成员），不 import 其他模块。
   - `src/platform/platform.h` + 三个 `platform_*.c`：新增 `const char *platform_sys_file(void);`。
   - `src/main.c`：`PRELUDE_MAX_FILES` 7→8；`read_stdio_pair` 追加 `platform_sys_file()` 路径。
   - `tests/std_sys/`：新增套件与夹具（`sys_errno.mtm`、`sys_file_utf8.mtm`、`sys_env.mtm`、`sys_dirs.mtm`、`sys_time.mtm`、`sys_bad_utf8.mtm`）；`tests/compiler_pkg/test.py` 增 `compile_error` 探针。
2. **技术取向**：原语面按 Matum 语义（枚举/`Result(T, SysError)`/长度化 UTF-8）定义，平台实现细节（系统调用号、errno 数值、Win32 结构体与 `*W` API）全部封闭在 `sys_<target>.mtm`；原始系统调用由唯一内建 `__syscall6` 承担，Windows 目标不使用该内建（由 `sys_win` 的 `*W` 调用实现），语义阶段按目标拒绝；平台选择复用 `platform_stdio_file()` 同机制，C11 走预置库表、L2 走导入解析注入。
3. **兼容性与影响面**：C11 预置库多加载一个平台原语模块（仅 hosted，`no_runtime` 的 freestanding 不受影响）；旧 `sys_*` 函数与 Win32 垫片行为不变；IR 仅追加内建编号；L2 `codegen_x64.mtm` 变化会改变 L2 自举固定点 SHA-256（自一致性判据 `stage2==stage3` 不变，新值登记进交接记录）；Linux/Windows 分支在本机 macOS 不可实跑，按未验证面登记。
4. **被否决方案与理由**：
   - 在 `sys_darwin.mtm` 里用 `extern` 直接声明 libSystem C 函数（`open`/`read`/...）：Linux 目标不链接 libc，无法同构；且 `sys_linux` 仍需原始 syscall 或后端垫片。
   - 在 Matum 源码里用 `asm { }` 手写 `syscall` 包装函数：内联汇编无操作数绑定（只能访问全局符号），无法读取函数参数，易受寄存器分配影响。
   - 沿用现有 Win32 垫片（`CreateFileA` 等）作为 POSIX 平台实现：实质是 ADR-0055 被否决方案 B，且 S3 要删除这些符号，会让 `sys_darwin` 立刻失效。
   - 复用 `__file_open` 等现有 intrinsic 扩展：语义绑定 Win32 常量且无法表达目录/环境/时间域，仍会把方言留在 IR 层。
5. **验证方式与期望值来源**：
   - C11（`build/debug/matumc`）与 L2（`bootstrap/l2_s3/l2_stage3`）在 macOS 本机分别跑 `tests/std_sys`，期望输出由 POSIX 语义手工推导（如对不存在路径 `open_file(READ)`→`NOT_FOUND=1`；对已存在目录 `dir_create`→`ALREADY_EXISTS=2`；对非空目录 `dir_remove`→`NOT_EMPTY=4`；非法 UTF-8 字节序列路径→`INVALID_ENCODING=6`；`sleep_ms(30)` 后 `time_ms` 差 ≥ 10）。
   - `compile_error` 探针期望诊断片段 `error: intrinsic '__syscall6' is only supported on POSIX hosted targets`（C11 `--target=x64-freestanding` / `--target=8086-rom`；L2 若无法解析目标诊断则改由 C11 专属断言，并在卡末记偏离）。
   - 回归：`python tools/verify.py --bootstrap`（C11 全量 + L2 固定点 + L2 全量复验）必须全绿且无新增 skip；`git diff` 核对无白名单外改动。

## 测试计划（先于实现填写）

- 红阶段：先写 `tests/std_sys/` 夹具与 `tests/compiler_pkg` 探针；在实现前运行 `python3 tools/test.py --compiler build/debug/matumc -c std_sys,compiler_pkg`，预期 `std_sys` 因 `sys::open_file` 等符号未定义编译失败、`compiler_pkg` 新探针因 `__syscall6` 未识别失败。
- 绿阶段：实现完成后同命令全绿；再跑 L2 编译器同一套件；最后 `python3 tools/verify.py --bootstrap`。

## 验收

- [x] 红阶段：先写 `tests/std_sys/` 夹具与 4 条 `__syscall6` 拒绝探针；实现前 `std_sys` 因 `sys::open_file` 等符号未定义失败、`__syscall6` 探针因内建未识别/8086 未拒绝失败（逐条失败数未留档，记入偏离说明）
- [x] 绿阶段：实现后 `std_sys` 8/8、`compiler_pkg` 31/31（C11 与 L2 双前端），`sys_exec` L2 1/1
- [x] `python3 tools/verify.py --bootstrap` 通过（最终结果见会话与 `docs/plan/status.md` §1）
- [x] `python3 tools/gen_ai_index.py` 已更新索引
- [x] 受控文档已 `--bump` 且本卡只升一轮（06/07/03/05 等各 +0.1，ADR-0055 0.1→0.2）
- [x] 提示音：done（完成后响铃）
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `docs/07-traceability.md`：`FR-21` / `NFR-03` 行补 `tests/std_sys` 覆盖、`__syscall6` 探针与 ADR-0055 状态
- [x] `docs/06-low-level-design.md`：§2 内建表补 `__syscall6`、§8 `std.sys` 契约由「S1 实施中」更新为 S1（上）已落地范围与剩余范围
- [x] `docs/plan/status.md`、`docs/plan/risks.md`（RISK-31 进度）、`docs/03-requirements.md`（FR-21/NFR-03 探针状态）、`docs/05-high-level-design.md`（现状口径）
- [x] `.ai/sessions/SESSION-20261229-02.md`

## 实际改动 / 偏离项（完成后填写）

- **C11**：`src/ir/ir.h` 追加 `IRI_SYSCALL6`；`src/ir/irgen.c` 识别 `__syscall6`（7 参、unsafe、结果 `i64`）、`--ir` 显示 `syscall6`、`g_freestanding || !g_target_default_sysv` 报 `intrinsic '__syscall6' is only supported on POSIX hosted targets`；`src/backend/x64_ir.c` 发射 SysV syscall（Linux 原始 rax，Darwin CF 置位 `neg rax`）；平台层新增 `platform_sys_file()` 并在 `src/main.c` 预置到 8 个文件（仅在 hosted 目标；`--target=8086-rom` 保持 7 个，见 BUG-098）。
- **标准库**：`src/lib/sys.mtm` 新增 `SysError`/`SysOpenMode` 与 `env_get`/`env_set`/`open_file`/`read_file`/`write_file`/`close_file`/`path_exists`/`path_remove`/`dir_create`/`dir_remove`/`path_rename`/`time_ms`/`sleep_ms`（旧 `sys_*` Win32 面保留）；新增 `src/lib/sys_darwin.mtm`（`__syscall6` + libSystem `_getenv`/`_setenv`/`_nanosleep`/`___error`）、`sys_linux.mtm`、`sys_win.mtm`。
- **L2**：`compiler/src/codegen_x64.mtm` 新增 `__syscall6` 内建与 `__matum_syscall6` 助手（Win64 参数布局映射到 SysV syscall 寄存器、Darwin CF 归一）、`target8086_check_panic` 报同一拒绝文案；`compiler/src/main.mtm` 清单模式追加 `sys.mtm`+`core.mtm` 并 `sr_register_import_edge`，`import "sys"` 无条件补平台单元（去重）；`compiler/src/ast.mtm`/`parser.mtm` 新增 `is_extern_decl`（BUG-094）。
- **测试**：`tests/std_sys/`（`meta.json`、`test.py`、6 夹具 + 2 宿主侧校验 = 8 用例）在 C11 与 L2 下全绿；`tests/compiler_pkg/test.py` 新增 `syscall6_reject_freestanding`/`syscall6_reject_8086`/`self_syscall6_reject_freestanding`/`self_syscall6_reject_8086` 与自举前端环境判定。
- **偏离 1（API 改名）**：设计初稿文件原语名 `file_open`/`file_read`/`file_write`/`file_close` 与既有 `std.fileio` 导出 `file_read`/`file_write`/`file_close` 在 L2 库扁平符号空间冲突（BUG-099），改名 `open_file`/`read_file`/`write_file`/`close_file`，`tests/std_sys` 夹具与文档同步；C11 与 L2 行为不变。
- **偏离 2（白名单补加）**：`compiler/src/ast.mtm`、`parser.mtm`（BUG-094 修复需要 `is_extern_decl`），`docs/03-requirements.md`、`docs/05-high-level-design.md`（现状口径同步），ADR 接受同批的 `docs/00-index.md`/`docs/adr/README.md`/`docs/09-operations.md`。
- **缺陷记账**：`BUG-093`（Open，L2 库模块局部枚举负载误报，`sys.mtm` 以枚举字面量 if 链绕开）、`BUG-094`/`BUG-095`/`BUG-096`/`BUG-098`（Fixed，L2 前向声明误当 extern / L2 8086 未拒绝 `__syscall6` / L2 驱动未补齐平台实现与 `core` 模板可见性 / C11 8086 预置库误加载平台 sys 实现）、`BUG-097`（Open，`gen_docs_site.py` 孤立 `|` 行死循环）、`BUG-099`（Open，L2 库模块同符号链接冲突，本卡改名规避）。
- **未验证面**：`sys_linux.mtm`/`sys_win.mtm` 分支本机 macOS 未实跑（仅编译期接线与代码审查，待 Linux/Windows 宿主复验）；`tests/std_sys` 仅 macOS 实跑。L2 12 模块固定点新 SHA-256 由 `tools/verify.py --bootstrap` 实测登记在会话与 `plan/status.md`。
