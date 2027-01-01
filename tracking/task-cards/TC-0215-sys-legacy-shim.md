---
card_id: TC-0215
title: std.sys 旧 Win32 面垫片化（一）：原语接管 + 编译器标准流/环境读取/睡眠迁移
level: L2
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0055]
related_task: [T-16]
---

## 目标

ADR-0055 S2 的第一张卡：把 `src/lib/sys.mtm` 残留的 Win32 旧面**签名不变地**改写成对平台无关原语 `__sys_*` 的薄垫片，并把 `compiler/src/main.mtm` 的标准流输出、环境变量读取、睡眠三处直调 Win32 改为调用 `std.sys` 公共面。完成后：

- `src/lib/sys.mtm` 内不再出现任何 Win32 extern 声明，旧面函数只剩参数形态与返回码映射（旧面本身的删除留到 TC-0218）。
- `compiler/src/main.mtm` 的 `WriteFile` / `GetStdHandle` / `GetEnvironmentVariableA` / `Sleep` 直调归零；目录枚举（`FindFirstFileA` 等）、目录/文件属性（`GetFileAttributesA`、`CreateDirectoryA`、`DeleteFileA`、`RemoveDirectoryA`）与 `SetEnvironmentVariableA` 的直调按 §范围 留给后续卡。
- 两处语义收紧（§2.3），其余行为逐字节等价。

## 依据（原文引用）

- `docs/03-requirements.md` FR-21（可移植标准库）：标准库只依赖平台无关接口，平台差异收在平台层。
- `docs/03-requirements.md` NFR-03（可移植性）：非 `src/platform/` 之外的代码不得直接引用 OS API。
- `docs/adr/ADR-0055-sys-portability-and-solidification.md` 决策 6（S2）：旧 Win32 面在新原语上线后按模块迁移并删除，迁移期内旧面保留、只改实现。
- `docs/adr/ADR-0055-sys-portability-and-solidification.md` 决策 5：`__sys_*` 无体声明是模块内部实现细节，公共面只暴露 `Result`/枚举形式；退出码/错误码约定见 `docs/06-low-level-design.md` §8。
- `.ai/sessions/2026-12-28-*.md`（ADR-0055 S1 收口）：S1 已交付文件/路径/目录/环境/时钟/参数/进程/管道 30 个原语，`tests/std_sys` 12/12 绿。

## 变更级别与理由

L2：跨模块（`src/lib/sys.mtm` + `compiler/src/main.mtm`）、改动自举前端源码（影响 L2 固定点哈希）。不改公开 API 签名、不改 IR/CLI、不动不变量实现方式，故需任务卡与追踪矩阵条目，不需新 ADR（ADR-0055 已 Accepted 并明确 S2 内容）。

## 加载的上下文

- [x] `docs/00-index.md`、`docs/01-charter.md`（I-01～I-12 未触及）
- [x] `docs/03-requirements.md` FR-21 / NFR-03
- [x] `docs/05-high-level-design.md`、`docs/06-low-level-design.md` §8（标准库分层与原语错误约定）
- [x] `docs/adr/ADR-0055-sys-portability-and-solidification.md`（全部决策与 S1～S3 划分）
- [x] `src/lib/sys.mtm`、`src/lib/sys_win.mtm`、`src/lib/stdio.mtm`
- [x] `compiler/src/main.mtm`（迁移点）、`compiler/src/backend_8086.mtm`、`compiler/src/pkg_meta.mtm`、`compiler/src/pkg_fetch.mtm`、`compiler/src/pkg_verify.mtm`（直调清点）
- [x] `tests/std_sys/test.py`、`meta.json`、现有 12 个夹具
- [x] `.ai/task-cards/TC-0212-std-sys-process-pipe-streams.md`（同批卡的段式与验收写法）

## 允许改动的文件（白名单）

- `src/lib/sys.mtm`
- `compiler/src/main.mtm`
- `tests/std_sys/test.py`、`tests/std_sys/sys_legacy_shim.mtm`（新增夹具）
- `docs/06-low-level-design.md`（§8 补「旧面 = 垫片」一段）
- `docs/adr/ADR-0055-sys-portability-and-solidification.md`（进度段追加 S2 第一批）
- `docs/07-traceability.md`（T-16 ↔ TC-0215 ↔ 用例）
- `docs/plan/status.md`、`.ai/task-cards/INDEX.md`（`gen_ai_index.py` 生成）、`.ai/sessions/2026-12-29-*.md`、`.ai/bug-log.md`（本卡发现的不一致）

## 明确禁止

- 不改 `src/lib/sys.mtm` 公共面任何函数签名、枚举值、错误码。
- 不删除旧面函数（TC-0218）；不删除 `sys_exec`（无调用者，同样留到 TC-0218 一并处理）。
- 不碰 `src/platform/`、`src/ir/`、`src/backend/`、`compiler/src/codegen_x64.mtm`（S3 垫片）、`pkg_*`、`backend_8086.mtm`。
- 不改任何现有测试断言；不为过门禁而放宽用例。
- 不在 `main.mtm` 引入 `match` 之外的新风格；不顺手重构无关函数。

## 设计方案（五要素，编码前必填）

### 1. 改动点与文件

**A. `src/lib/sys.mtm` 旧面 12 个函数改垫片（签名不变）**

| 旧面 | 新实现 |
| --- | --- |
| `sys_argc()` | `return cast(i32, __sys_arg_count());` |
| `sys_argv(index, out_buf, max_len)` | `__sys_arg_get(index, buf, max_len - 1)`，成功补 NUL 并返回长度；失败写 `out_buf[0] = 0` 返回 -1 |
| `sys_exec_ptr(cmd_ptr)` | `__sys_spawn_shell(cmd_ptr, null, IO_INHERIT, IO_INHERIT, IO_INHERIT, address(proc))` + `__sys_wait` + `__sys_close_process`，返回子进程退出码，失败 -1 |
| `sys_file_open_read(path)` | `__sys_file_open(path, to_number(SysOpenMode::READ))`，失败 -1 |
| `sys_file_open_write(path)` | `__sys_file_open(path, to_number(SysOpenMode::WRITE_TRUNCATE))`，失败 -1 |
| `sys_file_read(handle, buf, count)` | `__sys_file_read(cast(i64, handle), buf, count)`，<0 → -1 |
| `sys_file_write(handle, buf, count)` | `__sys_file_write(cast(i64, handle), buf, count)`，<0 → -1 |
| `sys_file_close(handle)` | `__sys_file_close(cast(i64, handle))`，<0 → -1，成功 0 |
| `sys_exec(cmd: String)` | 不动（继续走 `sys_exec_ptr`；无调用者） |

删除 7–45 行的 Win32 extern 块与文件头「Windows」注释，改为「旧 Win32 兼容面：S2 过渡期垫片，TC-0218 删除」。仍需要的平台相关种类（目录枚举/属性）本卡不引入。

**B. `compiler/src/main.mtm`**

- 新增三个内部辅助（放在现有辅助函数区，跟随现有 `unsafe function` 风格）：
  - `out_bytes(buf: pointer(byte), n: i32): void` → `sys::write_file(sys::std_handle(sys::StdStream::OUT), buf, n)`，丢弃结果；
  - `err_bytes(buf: pointer(byte), n: i32): void` → 同上用 `StdStream::ERR`；
  - `env_read_lit(name: String, out: pointer(byte), cap: i32): i32` → `sys::env_get`，`return match r { Ok(v) => cast(i32, v), Err(e) => -1 };`（`match` 表达式写法沿用 `tests/std_sys/sys_env.mtm`）。
- 替换 7 处 stdout 原始写（450 / 507 / 538 / 549 / 555 及 stderr 组）为 `out_bytes(...)` / `err_bytes(...)`；替换 3 处 `GetEnvironmentVariableA`（1224 `LIB`、1413 `MATUM_LIB_PATH`、2566 `MATUM_REGISTRY`）与 `tmp_getenv_lit` 内部调用为 `env_read_lit`；替换 2 处 `Sleep`（352 / 383）为 `sys::sleep_ms(30)`。
- 删除 Grep 可证的死 extern：`GetEnvironmentVariableA`、`GetStdHandle`、`WriteFile`、`Sleep`。保留 `SetEnvironmentVariableA`、`CreateDirectoryA`、`DeleteFileA`、`RemoveDirectoryA`、`FindFirstFileA`、`FindNextFileA`、`FindClose`、`GetFileAttributesA`（后续卡）。

### 2. 技术取向

**2.1 垫片而非改调用点。** 语言侧无法从 `pointer(byte)` 构造 `String`（`cast(String, p)` 报 `error: cast target must be a pointer, function, or integer type`，2026-12-29 用 `build/debug/matumc.exe` 实测），而 `std.sys` 公共面全部收 `String`。要绕过只有两条路：扩语言加 `String` 构造内建（改公共契约，L3/ADR），或在 `sys.mtm` 内部直接用 `__sys_*`。选后者：零公共 API 变更、零新增依赖、风险局限在 12 个薄函数。

**2.2 错误映射统一为「<0 → -1，否则原值」。** 旧面调用点只判 `-1` 与非负（`main.mtm:116/132`、`backend_8086.mtm:1621`、`pkg_meta.mtm:189` 等），新原语是 `0 / -err` 约定且 `__sys_file_read` 成功返回字节数，故垫片按 `<0 → -1` 归并，调用点判定不变。

**2.3 语义收紧（行为变化，须写进 06 §8 与本卡偏离项）**

1. `sys_argv` 缓冲不足：旧实现静默截断到 `max_len - 1`，新实现返回 -1（`__sys_arg_get` 在 `need > cap` 时返回 -6，垫片直接透传为 -1）。理由：截断结果一定是错误路径却假装成功，`-1` 与「越界」同义，调用方已有 `-1` 分支。
2. `sys_argc` / `sys_argv` 的分词规则：旧实现手扫 `GetCommandLineA` 单字节、只认 `"` 与空白；新实现走 `GetCommandLineW` + MSVCRT 反斜杠规则。命令行含 `\` 引号序列时结果不同（更接近 MSVCRT/argv 实际语义）。
3. `sys_exec_ptr` 的进程创建：旧 `CreateProcessA(null, cmd, …, inherit=0)`；新 `__sys_spawn_shell`（`cmd.exe /d /s /c "<cmd>"`）。编译器现有命令串本身以 `cmd /c` 开头、以 `>nul 2>&1` 结尾，多一层 `cmd.exe /d /s /c` 只是等价包装；退出码仍取子进程真实退出码。
4. `sys_file_close` 返回值：旧为 `CloseHandle` 的 BOOL（成功 1），新为 `0/-1`。全仓 10 处调用点均为 `let _ = sys::sys_file_close(...)`（grep 实测），无判定，影响为零。

### 3. 兼容性与影响面

- 调用点不改：`main.mtm` 的 `write_all_file` / `read_source_file`、`backend_8086.mtm` 1621–1632、`pkg_meta.mtm` 189–211、`pkg_fetch.mtm` 246–258 继续用旧面 → 本卡不触碰它们的行为。
- 自举前端：`src/lib/sys.mtm` 参与 L2 编译，`tools/bootstrap.py` 的固定点是自洽校验（`l2_stage2` 哈希 == `l2_stage3`），改模块不会撞哈希常量；S3 才把新哈希写进文档。
- `main.mtm` 属 C11 编译器源码：全部 C11 套件重编译，T3 全量必跑。
- 输出顺序：`stdio.mtm` 的 `print` 无用户态缓冲，与 `write_file` 直写混用顺序与现状一致。

### 4. 被否决方案及理由

- **否决：直接删旧面、把 130 处调用点改成 `String`/句柄新 API。** 语言无 `String` 构造内建，全部调用点持有的是 NUL 结尾 `pointer(byte)`；照此改必须同时扩语言（L3）。且一次性改 130 处自举前端调用点，无法在本卡内取得可判定的失败面。
- **否决：给 `std.sys` 加 `*_cstr` 平行面（收 `pointer(byte)`）。** 等于把公共面翻倍，且与 S1 已收口（TC-0211/0212 已 Done）的 API 冻结冲突，后续删除旧面时还要再删一遍。
- **否决：保留旧面 Win32 实现、只迁 `main.mtm`。** `sys.mtm` 仍是 Win32 模块，S2 目标（非 platform 代码零 OS 直调）无法收敛，且 `main.mtm` 调 `sys_file_*` 时实际仍在跑 Win32 路径。

### 5. 验证方式与期望值来源

- 红阶段：新增 `tests/std_sys/sys_legacy_shim.mtm` 断言「缓冲不足时 `sys_argv` 返回 -1」（旧实现返回截断长度 7，故先红）；同一夹具另含旧面文件往返（open_write/write/close → open_read/read/close）、`sys_argc` 与 `PROC_ARGS` 逐项比对、`sys_file_open_read` 不存在路径返回 -1。
- 绿阶段：`python tools/test.py -c std_sys` 期望 13/13（现有 12 + 新 1）；`python tools/build.py` 期望增量构建成功且无新增警告。
- 回归：`python tools/test.py --fast`（T2）期望全绿；代码冻结后 `python tools/verify.py --bootstrap`（T4）期望全绿并把实测数字写进本卡与 session。期望值来源：`tests/std_sys/test.py` 的 `FIXTURES` 逐行期望输出（夹具内 `println` 与注释标值），不来自历史记忆。

## 测试计划（先于实现填写）

| 用例 | 型 | 断言 | 覆盖路径 |
| --- | --- | --- | --- |
| `sys_legacy_shim` | `run` | 见下 | 旧面 12 函数中的 8 个（argv/argc/文件读写开关/exec 不触发） |

夹具输出序列（期望值写在 `tests/std_sys/test.py` 的 `FIXTURES`）：

1. `sys_argc()` >= 1；
2. `sys_argv(0, buf, 512)` > 0；
3. `sys_argv(1, buf, 64)` == 2（`PROC_ARGS[0]` 为 2 字节 `你好`）；
4. `sys_argv(1, buf, 8)` == -1（缓冲不足，**红→绿**的分界）；
5. `sys_argv(99, buf, 64)` == -1（越界）；
6. `sys_file_open_write` → 写 `legacy` → `close` → `open_read` → 读回 6 字节且内容相等 → `close`；
7. `sys_file_open_read("不存在的路径")` == -1；
8. `sys_file_read(-1, buf, 4)` == -1（无效句柄错误路径）。

## 验收

- [x] `src/lib/sys.mtm` 无 Win32 API token（`GetCommandLineA|CreateFileA|CreateProcessA|WaitForSingleObject|GetExitCodeProcess|CloseHandle|ReadFile|WriteFile` 代码零命中；仅第 527 行注释提及 `CreateProcessA`）。
- [x] `compiler/src/main.mtm` 中 `WriteFile|GetStdHandle|Sleep` 零命中；`sys::write_file`/`sys::std_handle`/`sys::sleep_ms` 调用点均在。`GetEnvironmentVariableA` 按偏离项 1 保留（BUG-109 阻塞）。
- [x] `tests/std_sys` 13/13；新用例在第 4 步断言由红转绿（红阶段输出贴进 TDD 证据）。
- [x] `python tools/verify.py --bootstrap` 全绿（2026-12-29，`TC-0216` 修复 `BUG-110` + `TC-0217` 修复 `BUG-111` 后实测：C11 **887/887**、L2 12 模块固定点 `D8666D5611F8B9CC211C933ED6459D02DE5AFF80B3095D1E8F438C5931EE5CE6`、L2 全量 **693/693** → `VERIFY OK`）。
- [x] `docs/06-low-level-design.md` §8 增「旧面 = 垫片」与两处语义收紧；ADR-0055 进度段追加 S2 第一批；`docs/07-traceability.md` 的 T-16 行新增 TC-0215 ↔ `sys_legacy_shim`。
- [x] 文档升版 `+0.1` 且与提交同批；`doc_version.py --check` 通过。
- [x] `.ai/sessions/SESSION-20261229-06.md` 写清进度与后续计划。

## 需要同步的文档

`docs/06-low-level-design.md`（§8）、`docs/adr/ADR-0055-sys-portability-and-solidification.md`（进度段）、`docs/07-traceability.md`（T-16）、`docs/plan/status.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/2026-12-29-*.md`。

## 实际改动 / 偏离项（完成后填写）

**实际改动**

- `src/lib/sys.mtm`：删除 Win32 `extern` 块（`GetCommandLineA`/`CreateFileA`/`CreateProcessA`/`WaitForSingleObject`/`GetExitCodeProcess`/`CloseHandle`/`ReadFile`/`WriteFile`），文件头注释改为「旧 Win32 兼容面：S2 过渡期垫片，TC-0218 删除」；`sys_argc`/`sys_argv`/`sys_exec_ptr`/`sys_exec`/`sys_file_open_read`/`sys_file_read`/`sys_file_open_write`/`sys_file_write`/`sys_file_close` 重写为只调 `__sys_arg_count`/`__sys_arg_get`/`__sys_spawn_shell`/`__sys_wait`/`__sys_close_process`/`__sys_file_open`/`__sys_file_read`/`__sys_file_write`/`__sys_file_close` 的垫片段（新增内部 `sys_argv_i32` 适配 `__sys_arg_get` 的 i64 返回）。
- `compiler/src/main.mtm`：新增 `out_bytes`/`err_bytes`（`sys::write_file` + `sys::std_handle(sys::StdStream::OUT/ERR)`），替换 5 处 STDOUT 与 7 处 STDERR 原始写；`Sleep(30)` 2 处改 `sys::sleep_ms(30)`；删除死 `extern` `GetStdHandle`/`WriteFile`/`Sleep`。
- `tests/std_sys/sys_legacy_shim.mtm`（新夹具）+ `tests/std_sys/test.py`（`FIXTURES` 追加 15 行期望输出）+ `tests/std_sys/meta.json`（用例表）。
- 文档：`docs/06-low-level-design.md` v0.70 §8 新表行；`docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md` v0.3 S2 进度段；`docs/07-traceability.md` v0.109 T-16 行。
- `.ai/bug-log.md`：BUG-109（阻塞项，见偏离 1）。

**TDD 证据**

- 红：用旧 `sys.mtm`（`git show HEAD:src/lib/sys.mtm`）跑 `python tools/test.py -c std_sys` → `12/13`，`[FAIL] std_sys/sys_legacy_shim`：期望第 4 行 `-1`，实际 `3`（旧实现把 `"你好"` 静默截断到 `max_len-1`）。
- 绿：垫片化后同一命令 → `13/13`，`Wall: 8.1s`。
- L2 固定点：`python tools/bootstrap.py --mode l2 --no-build` → `native L2 bootstrap OK (12 modules, binary fixed point)`，`l2_stage2.exe == l2_stage3.exe`（SHA256 `399C503D403DB551EC0164864AA3D51356154FA7E0F0585C71200BFF027943B8`）。

**偏离项**

1. **环境变量迁移撤回（范围缩小）**：`main.mtm` 的 `tmp_getenv_lit`、`LIB`（1224 行）、`MATUM_LIB_PATH`（1413 行）、`MATUM_REGISTRY`（2566 行）四处及 extern `GetEnvironmentVariableA` 保留。原因：改用 `sys::env_get` 需在 `compiler` 多模块包内对 `Result(i64, sys::SysError)` 做 `match`，L2 stage2 报 `error: match requires an enum variable`（BUG-109，BUG-041 族跨模块 `Result` 实例化缺口）；同一写法在单模块探针（`p1`/`p3`/`p5`/`p6.mtm`）通过，而 `use sys::SysError;` + 未限定标注被 C11 前端判 `unknown type 'SysError'`。待缺口修复后与 `SetEnvironmentVariableA` 同批迁移。
2. `env_read_lit` 辅助函数未落地（随偏离 1 撤回），本卡 `main.mtm` 仅新增 `out_bytes`/`err_bytes`。

**剩余风险**

- `sys_argv` 改走 `GetCommandLineW` + MSVCRT 分词，含反斜杠引号序列的命令行结果与旧单字节扫描不同（已登记 06 §8 语义收紧 ②；`sys_proc_args` 夹具覆盖 `q"uote back\slash` 形态）。
- POSIX 目标下旧面垫片依赖 trailer 的 `__sys_*` 实现，S3 前未在非 Windows 宿主实跑（既有事实，未变）。
