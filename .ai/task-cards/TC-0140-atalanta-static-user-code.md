# TC-0140 Atalanta 静态用户代码

级别 L2，状态 Confirmed，依据 ADR-0044（用户已批准）。

范围为 C11 后端、CLI、平台工具调用与 freestanding 测试。先实现显式静态 PIC 对象模式及 Win64 ABI，随后验证启动与 syscall 包装。KEX 链接依赖 Tatum 支持，跨仓通过 inbox 协调。

验收包括 Win64 参数与栈、RIP 相对引用、COFF 对象、拒绝不支持选项、确定性、现有目标回归及自举固定点。KEX 加载与端到端运行需 Atalanta 配合。禁止修改其他仓库已有文件。

## 当前结果

已实现 Win64 COFF 对象模式、用户启动与 syscall 包装、静态 KEX 链接调用。Windows 定向套件 27/27 通过，统一验证 570/570 通过，x64_os 16/16 通过。Tatum ADR-0264 已支持 KEX；已适配 --target=kex 与 --image-base=0x8000000000。Linux 主机和 Atalanta 执行验收尚未执行。TC-0139 保留给依赖闭包 CLI。

固定点验证 .\bootstrap.ps1 -NoClean -Mode all 退出码 0，L1 stage1/stage2 SHA256 为 14553AE1B26044BA5661A54D7311D8D2AAF9D3CE1759D8DE996FB1A03A8DD047，L2 12 模块一致。

已独立检查 KEX v2 头、CRC、段权限、基址、BSS 与重复链接字节一致性。未完成验收为 Linux 主机实际运行及 Atalanta 加载、执行、退出。Atalanta 交接单位于 atalanta/.ai/inbox/20261225-matum-kex-image-ready.md。
