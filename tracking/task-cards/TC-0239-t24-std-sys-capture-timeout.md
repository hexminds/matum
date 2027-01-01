---
card_id: TC-0239
title: T-24 std.sys 子进程捕获真超时控制（read_pipe_timeout / wait_process_timeout / pf_run_capture）
level: L2
status: Done
owner: funnyddq
created: 2026-12-29T23:03:00+08:00
related_fr: [FR-21]
related_adr: [ADR-0055]
related_task: [T-24]
---

# TC-0239 — T-24 `std.sys` 子进程捕获真超时控制

## 1. 目标

补齐 `T-24`：为 `std.sys` 增加平台无关的读管道超时与等待进程超时原语，并将 `compiler/src/pkg_fetch.mtm::pf_run_capture` 升级为「读管道 + 等待进程」全链路真超时（超时时强杀并回收子进程，返回 `-1`），在 `silverfox`（macOS 11.7.11 x86_64）上完成 C11 与 L2 双前端全量及固定点验证。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `src/lib/sys.mtm`：`SysError` 末尾追加 `TIMEOUT = 9`（不改动 0..8）；`__err_from_raw` 增加 `code == 9 -> TIMEOUT`；新增内部声明 `__sys_file_read_timeout` 与 `__sys_wait_timeout`；新增导出 `read_pipe_timeout` 与 `wait_process_timeout`。
   - `src/lib/sys_darwin.mtm`：新增 `_poll` 声明，实现 `__sys_file_read_timeout`（`_poll` + `EINTR` 重试）与 `__sys_wait_timeout`（`_waitpid(WNOHANG)` + `_nanosleep` 退避轮询）。
   - `src/lib/sys_linux.mtm`：新增 `SYS_POLL = 7`，同构实现 `__sys_file_read_timeout` 与 `__sys_wait_timeout`（`SYS_WAIT4` + `WNOHANG` + `SYS_NANOSLEEP`）。
   - `src/lib/sys_win.mtm`：新增 `PeekNamedPipe` 声明，实现 `__sys_file_read_timeout`（`PeekNamedPipe` + `ERROR_BROKEN_PIPE` EOF + `Sleep` 退避）与 `__sys_wait_timeout`（`WaitForSingleObject(timeout_ms)`）。
   - `compiler/src/pkg_fetch.mtm`：`pf_run_capture` 按 `timeout_ms` 计算统一截止时间 `deadline`，读循环改用 `sys::read_pipe_timeout`，等待阶段改用 `sys::wait_process_timeout`；超时即 `terminate_process` + `wait_process` 回收 + `close_process` 并返回 `-1`。
   - `tests/std_sys/sys_timeout.mtm` 与 `tests/std_sys/test.py`：新增超时契约用例（管道读超时/正常读出、子进程等待超时/强杀回收、参数校验）。
   - `tests/cfg/test.py`：若 L2 POSIX 全文件汇编哈希因 `sys_darwin.mtm` 变动而变化，按实测重算更新。

2. **技术取向**：
   - 在 `std.sys` 抽象层提供最小超时原语，POSIX 走 `poll` + `waitpid(WNOHANG)`，Windows 走 `PeekNamedPipe` + `WaitForSingleObject(timeout_ms)`；不引入线程、异步运行时或 `SIGALRM`。

3. **兼容性与影响面**：
   - `SysError` 仅末尾追加 `TIMEOUT = 9`，既有枚举值 0..8 与 `read_file`/`wait_process` 签名及行为零变化。
   - 改动 `compiler/src/pkg_fetch.mtm` 与 `src/lib/sys*.mtm`，需跑 `verify.py --bootstrap` 更新/校验 L2 固定点。
   - Windows 与 Linux 侧代码同批补齐但本轮仅在 `silverfox`（macOS 11.7.11）实跑，未实跑平台须在交接与风险说明中明列。

4. **被否决方案及理由**：
   - **否决 A**：仅在 `pf_run_capture` 内用 `sleep_ms(timeout)` 后粗暴 `terminate_process`。会拖慢正常快命令且无法复用到其他调用方。
   - **否决 B**：使用 `SIGALRM` 打断阻塞 `read`。污染进程级信号处理、不可重入，且 Windows 无等价语义。

5. **验证方式与期望值来源**：
   - 同步至 `silverfox` 后执行 `python3 tools/verify.py --bootstrap`，要求：C11 全量 0 Failed、L2 12 模块固定点一致、L2 全量 0 Failed。
   - 新增 `std_sys/sys_timeout` 断言：`read_pipe_timeout` 无数据超时返回 `SysError::TIMEOUT(9)`、有数据读回原字节；`wait_process_timeout` 对 `sleep 10` 超时返回 `9`，`terminate_process` 后 `wait_process` 回收成功（退出码非 0）；非法参数返回 `INVALID_ARGUMENT(5)`。

## 3. 验收标准

- [x] `src/lib/sys.mtm` 与三平台实现编译通过，无新增告警/错误。
- [x] `pf_run_capture` 对 `timeout_ms > 0` 执行全链路读+等超时，超时强杀并回收子进程。
- [x] `silverfox` `python3 tools/verify.py --bootstrap` 退出码 0（`VERIFY OK`），含新增 `std_sys/sys_timeout` 用例：
  - C11 全量：49 套件 **873/873 PASS**（Wall 111.9s）
  - L2 固定点：`l2_stage2` == `l2_stage3` Mach-O SHA256 `02AC436014DD0BE961911A1D5DA48E1CB94DAE84F159AE5B888638DAA626DD38`
  - L2 全量：49 套件 **689/689 PASS**（Wall 107.0s）
- [x] 文档门禁 `python tools/verify.py --gates-only` 退出码 0。
