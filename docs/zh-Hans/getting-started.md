---
title: Matum 快速上手与源码地图
doc_id: GETTING-STARTED
version: 0.3
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-28
source_of_truth: false
---

# Matum 快速上手与源码地图

> 本文件为 [`docs/getting-started.md`](../getting-started.md) 的中文译文镜像；英文文档为唯一事实源，只改本镜像无需升级版本号。
>
> 想了解 `tatum → matum → atalanta` 三仓协同全景？请阅读 [`docs/zh-Hans/reference/tri-repo-overview.md`](./reference/tri-repo-overview.md)。

本指南帮助新开发者或新 AI 协作者在 **15 分钟内** 完成克隆体检、构建 `matumc`、跑通定向/全量/自举测试，并一眼看清编译器各子系统的源码位置。

---

## 1. 环境与目录摆放

建议将 `tatum`、`matum`（以及可选的 `atalanta`）放在同一父目录下，`tools/env_config.py` 会自动探测兄弟仓产物：

```text
<workspace>/
├── tatum/      # 汇编器与链接器（tatum / tatum-link）
├── matum/      # 本仓库（matumc）
└── atalanta/   # 操作系统内核与用户态（可选下游消费方）
```

必备工具：**Python 3.10+**、**CMake 3.21+**、**Ninja**、Windows 下 **MSVC (VS)** 或 Linux 下 **GCC**，以及已构建的兄弟仓 `tatum`。Windows 下**无需手动打开 VS 开发者命令行**，`tools/build.py` 会自动经 `Launch-VsDevShell.ps1` 加载 MSVC 与 SDK。

---

## 2. 前 10 分钟：体检、构建、测试与自举

```sh
# 1. 配置本地 git pre-commit + commit-msg 钩子（首次克隆执行一次）
python tools/setup_hooks.py

# 2. 环境体检（<1 秒，检查 MSVC/GCC、CMake、Ninja、兄弟仓 tatum 能力探针）
python tools/doctor.py

# 3. 构建宿主编译器（Debug -> build/debug/matumc[.exe]，Release -> build/release/matumc[.exe]）
python tools/build.py -c release
./build/release/matumc --version

# 4. 跑单套件快测（T1，~3~5 秒）
python tools/verify.py --category basics

# 5. 跑快速回归（T2，~30 秒）或 C11 全量并发（T3，~60~90 秒）
python tools/verify.py --fast
python tools/verify.py

# 6. 跑 L2 自举固定点 + L2 全量 0-Fail 复验（T4）
python tools/verify.py --bootstrap
```

如果工具安装在非默认路径，复制 `.matum.local.example.json` 为 `.matum.local.json`（不入库）覆盖路径即可，不要手工修改全局 `PATH` 或仓库脚本。

---

## 3. 一页源码地图（C11 L1 vs Matum L2）

Matum 维护两套共享同一语言规范的前端（`I-05`）：
- **L1（`src/`）**：C11 宿主种子编译器（同时承载清单/SemVer/锁文件/依赖获取驱动）。
- **L2（`compiler/src/`）**：Matum 自举编写的 12 模块编译器。

| 子系统 | C11 宿主（`src/`） | L2 自举前端（`compiler/src/`） | 新增测试去哪 |
| --- | --- | --- | --- |
| CLI 与驱动 | `src/main.c` | `compiler/src/driver.mtm` | `tests/outpath/`、`tests/libpath/` |
| 词法与记号 | `src/tokens.{h,c}`、`src/lexer.{h,c}` | `compiler/src/tokens.mtm`、`lexer.mtm` | `tests/basics/`、`tests/datatypes/` |
| 语法与 AST | `src/ast.{h,c}`、`src/parser.{h,c}` | `compiler/src/ast.mtm`、`parser.mtm` | `tests/basics/`、`tests/generics/` |
| 模块与可见性 | `src/module.{h,c}` | `compiler/src/driver.mtm` | `tests/modules/`、`tests/multimod/` |
| 平台无关 IR / SSA | `src/ir/ir.{h,c}`、`irgen.c`、`ssa.c` | *(直出 x64)* | `tests/ir_ssa/` |
| x64 / 8086 代码生成 | `src/backend/x64_ir.c`、`backend_masm.c`、`backend_8086.c` | `compiler/src/codegen_x64.mtm`、`backend_8086.mtm` | `tests/freestanding/`、`tests/rom8086/`、`tests/x64_os/` |
| 平台层 | `src/platform/windows/`、`src/platform/linux/` | `compiler/src/driver.mtm` | `tests/sys_exec/`、`tests/extern_let/` |
| 包管理 / SemVer / 锁 | `src/manifest.c`、`semver.c`、`lockfile.c`、`resolve.c`、`fetch.c` | `compiler/src/pkg_meta.mtm`、`pkg_verify.mtm`、`pkg_fetch.mtm` | `tests/manifest/`、`tests/resolve/`、`tests/lockwrite/` |
| 预置标准库 | `src/lib/core.mtm`、`stdio.mtm`、`alloc.mtm`、`memory.mtm` | *(共用)* | `tests/memory/`、`tests/allocator/` |

---

## 4. 标准开发闭环

遵循 [`docs/process/dev-test-playbook.md`](../process/dev-test-playbook.md) 与 [`AGENTS.md`](../../AGENTS.md)：

```text
Design（任务卡 + 五要素方案）→ Pre-Review → Implement（TDD）
  → Verify（tools/verify.py）→ Code Review → Handoff（.ai/sessions/）→ Commit → Push
```

- 严禁在 `src/ir/` 中泄漏平台寄存器或汇编方言（`I-02`）。
- 凡改动语言语义或代码生成，须保证 C11 与 L2 双前端一致并以 `python tools/verify.py --bootstrap` 收口。
- 修改受控文档须同批升版 `+0.1`（`docs/zh-Hans/` 中文译文镜像豁免）。
