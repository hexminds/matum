# Matum 跨 AI 接手排障速查索引（handoff-practices）

> 本文件是「症状 → 判据 → 权威出处」的排障索引，**不是事实源**。
> 每轮会话学到可复用的坑时，先补这里，再写 `.ai/sessions/` 交接记录。

| 症状 | 根因与判据 | 处理方式与权威出处 |
| --- | --- | --- |
| 冷终端下 `cmake` / `cl.exe` / `tatum` 找不到，或 CMake 误选了 `clang` | 未走 `tools/build.py`，手工跑裸 `cmake` 缺少 `Launch-VsDevShell.ps1` 环境 | 一律使用 `python tools/build.py` / `python tools/verify.py`，先跑 `python tools/doctor.py` 定位；详见 `docs/09-operations.md`、`docs/process/environment-reproducibility.md` |
| `doctor.py` 报 `[WARN] tatum_coff64_long_names` | 兄弟仓 `../tatum/build/release/bin/tatum.exe` 为旧版二进制，缺少 COFF64 长符号修复 | 在 `tatum` 仓重编 release，或临时通过 `.matum.local.json` 指向 `../tatum/build/debug/bin/tatum.exe` |
| 迭代阶段反复跑全量测试导致耗时过长 | 未按四档分层策略选择验证入口 | TDD 迭代用 `python tools/verify.py --category <suite>` 或 `--fast`，单卡收口跑一次 `python tools/verify.py`（改 L2 时跑 `--bootstrap`）；见 `docs/process/dev-test-playbook.md` |
| 改动 `compiler/src/*.mtm` 后 C11 全绿但 L2 固定点或复验失败 | 常见问题：① `diag` 存了临时源缓冲指针；② 共享表新增枚举值未全仓 `grep` 过滤；③ 跨模块模板表未加可见性谓词 | 遵循 `AGENTS.md` §4 L2 护栏与 `docs/06-low-level-design.md` §12，收口必跑 `python tools/verify.py --bootstrap` |
| 用多路并发跑 L2 编译器测试偶发 `系统找不到指定的路径` | `l2_stage3.exe` 临时文件路径未按进程 PID 隔离（`BUG-067`） | L2 复验使用 `-j 1`（`tools/verify.py --bootstrap` 已默认串行跑 L2 复验） |
| `pre-commit` 报 `.ai/*/INDEX.md` 不一致 | 新增/修改了 `.ai/sessions/` 或 `.ai/task-cards/` 后未重生成索引 | 执行 `python tools/gen_ai_index.py` 后重新暂存 |
| `pre-commit` 报 `doc_version` 错误 | 改动受控文档正文未将 `version` `+0.1`，或单次提交连升两级 | 按 `docs/process/document-versioning.md` 调整 `version`（可用 `python tools/doc_version.py --bump <files>`） |
| 遇到跨仓依赖问题（如 `tatum` 汇编/链接缺陷或 `atalanta` 需求） | 严禁直接修改本仓之外的文件（红线 11） | 只读核查后，在对方 `.ai/inbox/` 新建五段式交接单（事实 → 依据 → 请求事项 → 验收建议 → 回执方式） |
| `asm_expect` 用例报 `no __T<8hex> symbol found in asm` | 该类型专用于泛型实例符号（`__T<8hex>`）确定性断言，不是通用的「汇编包含」检查 | 一般汇编文本断言在 `test.ps1` 的 `Invoke-TestCases` 之后自行编译（`-S -c`）并并入结果计数，先例见 `tests/modules/test.ps1`、`tests/panic/test.ps1` |
| L2 下 `-S -c <asm>` 通过而 `-o <exe>` 报 `duplicate` 或符号类诊断 | 两条路径的符号收集不同：`-o` 会给每个输入分配模块下标并把入口单元自己也收进 `sr`，顶层函数因此有「定义 + 别名」两条登记；`-S -c` 不收入口单元。另 `m_sidx` 把模块 0 与「无模块」都编码成 `-1`，不能据此判断归属 | 按函数做唯一性判定时要排除本单元别名（见 `codegen_x64.mtm` 的 `panic_entry_is_own`），需要精确模块归属时另存一份 `mod_idx`；两种调用方式都要复验 |
| L2 `-o` 构建只报 `系统找不到指定的路径` + `error: tatum assemble failed` | 两类根因，真实报错都被 `>nul 2>&1` 吞掉：① 在仓库根目录以外的工作目录里直接运行 `l2_stage3.exe`（实测：同一命令在仓库根下成功，在临时目录下即报此错）；② 某个单元汇编失败（如库单元缺 `EXTERN` 声明） | 先确认是在仓库根下、经 `python tools/test.py` 等正规入口运行；仍失败则把各单元用 `-S -c` 单独编出汇编，手工跑 `tatum --syntax=masm -f win64` 看真实报错；库单元里新引用的宿主符号要补 `EXTERN` |
| 测试套件目录里出现与用例同名的 `.asm`（每个 `run` 用例一个，全量后修改时间一起变） | 不是调试残留：C11 驱动的默认汇编路径由输入派生，`-o` 到别处也写在源文件旁（`BUG-071`）；L2 驱动不留 | 已被 `.gitignore` 忽略，不影响期望值与门禁；不必手工逐个删（下次 C11 全量会再生），等 `BUG-071` 裁定 |
| 手写运行时 helper 调 Win32 后崩溃（退出码 `-1073741819` / `0xC0000005`） | `push` 之后 `sub rsp, N` 的 `N` 不是 16 的倍数：入口 `rsp % 16 == 8`，`push` 后对齐，再减非 16 倍数会破坏调用相位 | 帧大小取 16 的倍数；`call` 宿主 API 前 `rsp` 必须对齐并预留 32 字节影子空间（`docs/06-low-level-design.md` §3） |
| `test.ps1` 报 `ParserError`（哈希表内某个键「意外的标记」） | 哈希表字面量 `@{ ... }` 内用反引号续行，会把下一行拼到同一行而丢失条目分隔 | 哈希表内靠换行分隔条目，不要用反引号续行；多行条目每个键单独一行 |
| `--manifest` 包构建的用例怎么跑都在编译那个「随手给」的位置参数文件（输出为空或与包无关） | C11 驱动在 `--manifest` 与位置参数并存时只校验清单，仍按单文件流程编译位置参数（`tests/manifest/with_source` 即此契约）；运行器原生用例必带位置参数 | 包构建的运行断言用自定义检查：不带位置参数调用 `--manifest <toml> -o <exe>` 再运行；先例见 `tests/multimod/test.ps1` 的 `pkg_ok`、`tests/panic/test.ps1` 的 `panic/pkg_handler` |
| Tatum `macho64` 目标里 `[rel sym], imm` 类指令运行结果不变或写到 `sym+tail`（如 `add dword [rel value], 1` 值不变） | tatum Mach-O 目标文件不回写 PC32 重定位节字节 addend（`lang_asm_mem_encode.c` 算 `field-4-tail`、`link_macho.c` 只 `addend-=4`），尾随立即数字节使目标偏移 `tail`；无尾随立即数（寄存器源、`inc`）不受影响；ELF 用 RELA 不受影响 | matum 内联汇编对 Tatum 目标 `mem_sym+imm` 暂用 `push r11; lea r11,[rel sym]; op <size> [r11], imm; pop r11` 规避；tatum 交接单 `MATUM-TC0189-tatum-macho-pc32-addend-tail.md`；详见 `docs/plan/risks.md` RISK-30、`.ai/bug-log.md` BUG-080 |
| `rom8086`/`x64_os` 的 Bochs 用例全无 E9 输出：配置报 `port_e9_hack directive: wrong # args`，或输出停在 `<bochs:N>` 后退出 | 配置方言与构建形态随 Bochs 版本/构建而变：2.7 只接受 `port_e9_hack: enabled=1`（`all_rings=1` 报错并 SIGSEGV）；调试器构建（`bochs --help` 含 `-rc filename`）需用 `-rc <file 含 c>` 才会继续执行；探测入口 `tests/scripts/bochs_caps.py`（运行时能力探测+缓存，不带版本号判断） | `rom8086`/`x64_os` 已按探测结果生成配置并追加 `-rc`；排障见 `docs/09-operations.md` §4 坑表、`.ai/bug-log.md`、会话 `SESSION-20261228-03.md` |
| POSIX 上工具不存在时 `platform_run_capture()` 返回 127 而不是 `-1`，导致 `git is not available` 退化成 `git command failed` | `execvp` 失败由子进程 `_exit(127)` 折叠成正常退出码；`fetch.c` `git_err()` 只认 `rc < 0` | 已用 `FD_CLOEXEC` 错误管道在两 POSIX 平台层修（TC-0191）；同类问题（其它外部工具）应复用同一原语语义，见 `docs/09-operations.md` §4 坑表 |
| macOS 上 `tests/x64_os` 构建内核后与 `isr.obj` 混链报 `LK013` 或 PE 引导器加载失败 | `isr.asm` 固定 `tatum --syntax=nasm -f win64` 产 COFF64；非 Windows 宿主 `matumc --target=x64-freestanding` 默认产 Mach-O/ELF64（SysV ABI） | 内核编译追加 `--object-format=win64`（TC-0192 已在 x64_os 套件内按 `object_format` 分支），引导器/内核源码不动 |
| macOS Homebrew Bochs 的 `x64_os` 启动找不到 BIOS/VGA ROM | Homebrew 把 ROM 放在 `<prefix>/share/bochs`（如 `/usr/local/share/bochs`），不在 `bin/bochs` 旁边 | 用 `bochs_caps.get_bochs_rom_dir(bochs)` 探测（Windows 首选 `dirname(bochs)` 不变，TC-0192） |
