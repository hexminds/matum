---
title: Matum 跨开发者环境可复现与分发规范
doc_id: ENV-REPRO
version: 0.2
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-26
source_of_truth: false
---

# Matum 跨开发者环境可复现与分发规范

本文记录 Matum 针对「项目分发后不同开发者机器上环境变量、Shell 版本、行尾设置与工具链路径不一致」问题的**五层防线设计、已落地实现与后续演进路线**。

> 定位：`source_of_truth: false`（工程实践与规范记录）。日常运行命令以 [09-operations.md](../09-operations.md) 为准，四档验证流程以 [dev-test-playbook.md](./dev-test-playbook.md) 为准，实测数字以 [plan/status.md](../plan/status.md) 为准。

---

## 1. 问题背景（跨机器分发常见失效模式）

Matum 坚持零第三方运行时依赖，但开发与测试链依赖外部工具（MSVC/GCC、CMake、Ninja、`tatum`/`tatum-link`、可选 `nasm`/`bochs`/`node`）。在不同开发机上常见五类环境故障：

1. **隐式环境变量污染**：宿主机存在 `HTTP_PROXY`/`http_proxy` 大小写重复键导致 MSBuild 崩溃（`MSB6001`）、`PYTHONPATH` 劫持工具脚本、或 `core.autocrlf` 不同导致 CRLF 警告与源树摘要漂移。
2. **工具路径硬编码与静默错用旧版本**：不同开发者把 `tatum`、`nasm`、`bochs` 安装在不同位置，或兄弟仓 `release`/`debug` 构建版本不同步，导致链接期才报晦涩错误（如 `BUG-064` 旧 release COFF64 符号表编码）。
3. **双构建目录割裂**：`tools/build.py` 输出 `build/debug|release/matumc[.exe]`，旧 `build.ps1` 输出 `build/matumc.exe`，容易测到旧产物。
4. **Shell 方言差异**：Windows PowerShell 5.1 与 PowerShell 7、CMD、Git Bash、Linux Bash 在参数绑定、stderr 错误处理、`Start-Process` 退出码、UTF-8 编码上行为迥异。
5. **缺少开机体检手段**：缺件或版本不匹配往往在构建/链接中段才以难以理解的下游报错暴露。

---

## 2. 五层防线架构与当前落地状态

| 层级 | 防线目标 | 核心机制与载体 | 当前状态（2026-12-26） |
| --- | --- | --- | --- |
| **第 1 层：环境净化与显式配置** | 消除隐式宿主机污染与行尾漂移 | ① 仓库根 `.gitattributes` 钉死源码/文档 LF、`.bat` CRLF、二进制 `binary`；<br>② `.matum.local.json`（不入库，模板 `.matum.local.example.json`）声明本机工具覆盖路径；<br>③ `tools/env_config.py` 统一剥离毒化变量（`http_proxy`/`https_proxy`/`PYTHONPATH`/`PYTHONHOME`）并固定 `PYTHONIOENCODING=utf-8` | **已落地** |
| **第 2 层：开机体检（Doctor）** | 1 秒排雷，区隔必需项与可选项并给出修复命令 | `python tools/doctor.py`（支持 `--json` / `--strict`）：检查 Python、`.matum.local.json`、代理重复键、Git `core.hooksPath`、CMake/Ninja、MSVC+SDK 或 GCC/Clang、`matumc`、`tatum`/`tatum-link`（含 **COFF64 长符号名实测探针**）、以及可选 `nasm`/`bochs`/`node` | **已落地** |
| **第 3 层：跨平台 Python 统一编排** | 消灭 PowerShell 5.1/7、Bash、CMD 差异 | 纯 Python 3 标准库入口：`tools/doctor.py`、`tools/build.py`、`tools/test.py`、`tools/bootstrap.py`、`tools/verify.py`、`tools/format.py`、`tools/check_commit_msg.py` | **已全部落地**（根部 `.ps1`/`.sh` 壳脚本已移除） |
| **第 4 层：外部工具链版本锁定与解耦分发** | 解除对同级目录 `../tatum` 源码仓的隐式假设 | ① `tools/env_config.py` 已支持仓库内 `.tools/bin` 目录（`.gitignore` 忽略）承接预编译工具包；<br>② 后续可补 `toolchain.json` 最低版本契约与 SHA256 校验下载脚本 | **目录钩子已就绪**，版本锁待按需立项 |
| **第 5 层：容器化开发环境与干净 CI** | 脱离原作者本机的终极复现验证 | `.devcontainer/` + `Dockerfile`（Linux 一键容器）与远端干净虚拟机 CI（`windows-latest` / `ubuntu-latest` 执行 `doctor → verify → bootstrap`） | **规划中**（随远端/CI 里程碑 `T-10` 推进） |

---

## 3. 确定性工具发现优先级（全仓统一契约）

[tools/env_config.py](../../tools/env_config.py) 为所有 Python 工具入口提供唯一解析链，且运行首行打印**实际生效的编译器与 `tatum` 绝对路径及来源**：

```
1. CLI 显式参数（如 --compiler）
2. 显式环境变量（MATUM_COMPILER / MATUM_TATUM / MATUM_TATUM_LINK / MATUM_NASM / MATUM_BOCHS）
3. 仓库本地配置 `.matum.local.json`（gitignored）
4. 系统 PATH
5. 仓库 `.tools/bin`（预编译工具包落点，gitignored）
6. 兄弟仓开发目录 / 常见 OS 安装位置兜底（如 ../tatum/build/release|debug/bin）
```

对 `matumc` 可执行产物，自动扫描 `build/matumc[.exe]`、`build/debug/matumc[.exe]`、`build/release/matumc[.exe]`（及对应 MSVC 多配置目录），多份并存时**按最近修改时间优先**，避免新编译完却测到旧二进制。

对 Windows 侧 C 运行时驱动 `src/platform/windows/win_masm.c`，`find_tatum_tool` 通过 `GetModuleFileNameA` 从 `matumc.exe` 自身所在目录向上推导，彻底脱离当前工作目录 `cwd` 限制。

---

## 4. 新开发者（与新 AI）标准上手路径

```powershell
# 1. 克隆后一键体检环境（1 秒识别缺件、钩子、代理冲突与旧版 tatum）
python tools/doctor.py

# 2. 若某工具装在非默认位置，复制模板配置（不入库，无需污染系统 PATH）
Copy-Item .matum.local.example.json .matum.local.json

# 3. 跨平台一键构建 + 快速回归（自动净化环境变量、自动加载 MSVC/Ninja）
python tools/verify.py --fast

# 4. 收口全量验证（或 Windows 原生入口 .\verify.ps1 / .\verify.ps1 -Bootstrap）
python tools/verify.py
```

---

## 5. 后续演进建议（按触发条件启动）

1. **工具链版本锁（`toolchain.json`）**：当外部贡献者增加或 `tatum` 频繁升级时，在 `doctor.py` 中对 `tatum --version` 做最低版本号硬校验。
2. **统一 `tools/bootstrap.py`**：与 `tools/build.py`、`tools/test.py`、`tools/verify.py` 合拢，消除 `bootstrap.ps1` 与 `bootstrap.sh` 双份维护成本。
3. **Dev Container 与 CI 矩阵**：开启远端仓库后（`roadmap.md` `T-10`），在全新 `windows-latest` 与 `ubuntu-latest` 虚拟机上把 `doctor → verify → bootstrap` 纳入必过门禁。

---

## 6. 跨仓上游探针与 `.ai/inbox/` 命名规范（三仓统一）

1. **上游修复 → 下游探针闭环**：凡上游仓库（`tatum` / `matum`）修复曾阻塞下游的 ABI、编码或 CLI 缺陷，必须在下游 `tools/doctor.py` 补充 1 秒级最小能力探针（如 `tatum_coff64_long_names`、`matumc_freestanding`），防止旧二进制或跨机环境复发。
2. **`.ai/inbox/` 文件命名规范**：三仓统一采用 `YYYYMMDD-<from>-<topic>.md`（例如 `20261226-matum-tri-repo-governance.md`），仓库内保留 `.ai/inbox/.gitkeep`；处理方闭环后删除来单，保持收件箱「空 = 无待办」。
