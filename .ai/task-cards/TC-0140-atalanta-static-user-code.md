# TC-0140 Atalanta 静态用户代码

级别 L2，状态 Done，依据 ADR-0044（用户已批准）。

范围为 C11 后端、CLI、平台工具调用与 freestanding 测试。先实现显式静态 PIC 对象模式及 Win64 ABI，随后验证启动与 syscall 包装。KEX 链接依赖 Tatum 支持，跨仓通过 inbox 协调。

验收包括 Win64 参数与栈、RIP 相对引用、COFF 对象、拒绝不支持选项、确定性、现有目标回归及自举固定点。KEX 加载与端到端运行需 Atalanta 配合。禁止修改其他仓库已有文件。

## 当前结果

已实现 Win64 COFF 对象模式、用户启动与 syscall 包装、静态 KEX 链接调用。Windows 定向套件 27/27 通过，统一验证 570/570 通过，x64_os 16/16 通过。Tatum ADR-0264 已支持 KEX；已适配 --target=kex 与 --image-base=0x8000000000。Linux 独立复验与 Atalanta 加载执行验收均已闭环（见下）。TC-0139 保留给依赖闭包 CLI。

固定点验证 .\bootstrap.ps1 -NoClean -Mode all 退出码 0，L1 stage1/stage2 SHA256 为 14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047，L2 12 模块一致。

已独立检查 KEX v2 头、CRC、段权限、基址、BSS 与重复链接字节一致性。Linux 主机链接复验与 Atalanta 加载、执行、退出验收见以下章节，均已闭环。

## 跨仓回单处理（2026-12-25）

处理 `.ai/inbox/` 三份 Tatum 来单（`20261225-tatum-kex-linux-verification.md`、
`20261225-tatum-kex-windows-recheck.md`、`20261225-tatum-kex-linux-receipt.md`），
按回执要求记录如下并删除来单。

- Linux 链接证据：Tatum 在 Ubuntu 26.04.1（GCC 15.2.0）主机以提交 `57fb359a` 复验静态
  KEX；Debug 与 Release 各 329/329 通过（NASM 3.02），两次链接 `start.obj`+`worker.obj`
  输出 SHA-256 `950a7f7d0f0c99215fdf5283f80a840b184d4448e73919695bc6cc200f3f9c50`，
  entry `0x8000001000`、base `0x8000000000`、段权限 RX/RW `[5, 3]`、头 CRC 有效；
  CI run `51693966417`（57fb359a）的 `bin_e2e`/`nm_e2e` 通过，`51697442781`（6fdcf080，
  NASM 3.02 固定）全绿。
- Matum 侧复核：用当前 Tatum release `tatum-link` 在 Windows 以同命令复跑两次，产物逐字节
  一致且 SHA-256 同上；独立解析本地 `build/kex-cross/a.kex`、`b.kex`：magic `0x58454B7F`、
  KEX 2.0 x64 EXEC、flags `0x32`、entry `0x8000001000`、base `0x8000000000`、两个 LOAD 段
  权限 `[5, 3]`、目录表 0 项（无加载重定位/动态依赖）、`header_crc32` 重算等于存储值
  `0x1fee5e97`、段范围在文件内且互不重叠。当前主机无 WSL，未在本机复跑 Linux 命令。
- 回执：已向 `tatum/.ai/inbox/20261225-matum-kex-linux-receipt-ack.md` 写入回单；剩余
  未收口项仍为 Atalanta 加载、执行与退出（交接单 `20261225-matum-kex-image-ready.md` 与
  `20261225-tatum-kex-loader-followup.md` 待回执）。

## 远程 Linux 独立复验（2026-12-25）

在远程主机 `ubuntu`（`matrix`，Ubuntu 26.04.1，GCC 15.2.0）的临时目录
`/tmp/matum-kex-verify` 中，从两个仓库 HEAD 源码独立构建并复跑，未改动远程仓库工作区：

- `matum` HEAD `2d7a2cb` 用 `cmake` Release 构建 `matumc`；以
  `--target=x64-freestanding --object-format=win64 -c <asm> -o <obj> <src>` 编译
  `start.mtm`、`worker.mtm`，产出 COFF 与 Windows 本地产物逐字节一致：
  `start.obj` SHA-256 `3b1742f5320a62f21c11a4c13aa1bdb7637942c0c01c9ed936c5dc6ffdc8c42d`、
  `worker.obj` `110ab8f57e9d62f550aa30fd1f2a0d54016716be00ccbd1ebc7e6624f81f049b`。
- `tatum` HEAD `57fb359a` 用 `cmake` Release 独立构建 `tatum-link`；执行
  `tatum-link --target=kex --image-base=0x8000000000 -e _start -o <out>.kex start.obj worker.obj`
  两次，产物逐字节一致，8196 字节，SHA-256
  `950a7f7d0f0c99215fdf5283f80a840b184d4448e73919695bc6cc200f3f9c50`，与 Tatum 报告及
  Windows 侧结果相同；独立解析：magic `0x58454B7F`、KEX 2.0 x64 EXEC flags `0x32`、
  entry `0x8000001000`、base `0x8000000000`、权限 `[5, 3]`、目录表 0 项、
  `header_crc32` 重算 `0x1fee5e97` 等于存储值。
- 远程主机未安装 qemu/bochs 模拟器，Atalanta 仓库 TC-038 仍为部分实现（存在未提交改动），
  Atalanta 加载、执行与退出验证仍待对方完成。

## Atalanta 加载执行回执（2026-12-25）

处理 `.ai/inbox/20261225-atalanta-kex-loader-receipt.md`，按回执记录并删除来单。Atalanta 在
提交 `8c8a30f`（KEX 校验与映射）、`822e19b`（syscall 快速路径运行静态 KEX）、`03342e1`
（putstr 用户字符串校验）上完成加载执行验证，均已推送 `origin/master`；其仓库侧已删除
Matum 的两份交接单。

- 工具链输入：Matum `2d7a2cb`、Tatum `1ad1a060`（Windows）；按
  `matumc --target=x64-freestanding --format=kex --static --pie=no --no-relocations --entry=_start`
  生成 `hello.kex`（12296 字节），经 `tatum -f win64` 嵌入内核对象并以
  `tatum-link --image-base 0x100000 -e kernel_main` 链接。
- 运行观测（Bochs，COM1 实录）：`kextest` 输出 `kex validation: OK`；`spawn hello`
  输出 `spawn ok id=1` 与 `hello from ring 3`；`kexstat` 输出 `kex syscalls: 2`
  （putstr 与 exit 均走 `syscall`/`sysret` 快速路径）；`ps` 仅剩 `0 main running`，
  确认线程注销、进程拆除（释放用户页帧与页表）及内核栈回收。
- 权限与 ABI 确认：代码页 `U/S+R+X`、只读数据 `U/S+R+NX`、可写数据 `U/S+R/W+NX`、
  BSS 尾部零填充、用户栈 `U/S+R/W+NX`，W+X 段被拒绝；syscall 号与返回值用 RAX、首参用
  RDI，0 为 `putstr`（≤4096 字节，`-14` 非法地址、`-36` 缺 NUL 且无输出），1 为 `exit`；
  初始栈 `RSP = 0x8040000000 - 128`、`argc = 0`、argv/envp 以 NULL 终止并附 auxv，envp
  计算位置与 Matum 启动约定一致。
- 测试：`python tools/build_os.py --check-golden` 39 passed / 0 failed（含 `kex_validation`、
  `kex_load`、`putstr_validation`；floppy sha256
  `879cd32c10e84f1426b82c5a5681d6bb7b44a4419614fa65474b7db22ed8b3d7`、root sha256
  `34f5429205268e52437f4e39241b5127ec4176e0ab57e4f07d46312f43bc1b1e`）；
  `python tools/build.py -c both --test` Debug/Release 各 6/6 CTest 通过。
- 回执声明的边界：加载执行用的是 Matum syscall hello 单对象夹具，未使用跨对象 42 返回夹具
  （其 SHA-256 已由 Matum/Tatum 侧确认）；当前 KEX 范围限静态 PIC、无重定位/动态/TLS/
  ASLR，固定 4 进程 8 线程、每进程至多 256 个 KEX 页，单核，syscall 仅 putstr/exit，
  初始 argv/envp 为空。
- 结论：TC-0140 验收项（Win64 COFF 对象、启动与 syscall 包装、静态 KEX 链接、Linux 复验、
  Atalanta 加载/执行/退出）全部闭环，状态 Confirmed → Done。
