---
title: Hexminds 原生三仓全景导览（tatum / matum / atalanta）
doc_id: TRI-REPO-OVERVIEW
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-26
source_of_truth: false
---

# 原生三仓全景导览（`tatum` → `matum` → `atalanta`）

> 本文件为 [`docs/reference/tri-repo-overview.md`](../../reference/tri-repo-overview.md) 的中文译文镜像；英文文档为唯一事实源，只改本镜像无需升级版本号。

`tatum`、`matum`、`atalanta` 共同构成 Hexminds 原生系统软件（Python 3 标库 Profile）的一条单向、零第三方运行时依赖的工具链栈。

---

## 1. 端到端依赖栈与数据流

```mermaid
flowchart LR
    T["1. tatum<br/>汇编器 / 链接器 / 反汇编<br/>(C11 + .dat 数据表)"]
    M["2. matum<br/>编译器 + L2 自举 + 包管理<br/>(C11 L1 + Matum L2)"]
    A["3. atalanta<br/>16->32->64 引导 + 裸机内核 + KEX<br/>(Matum + Tatum 汇编)"]
    T -->|"tatum + tatum-link<br/>(COFF64 / ELF64 / flat bin)"| M
    T -->|"MBR/loader flat bin + PE64 链接"| A
    M -->|"matumc --target=x64-freestanding<br/>--format=kex"| A
```

---

## 2. 推荐目录摆放

将三仓克隆到同一父目录，各仓 `tools/env_config.py` 会按确定性顺序自动探测兄弟仓 `build/release/bin` 与 `build/debug/bin` 产物：

```text
<workspace>/
├── tatum/      # build/release/bin/tatum[.exe], tatum-link[.exe]
├── matum/      # build/release/matumc[.exe], build/debug/matumc[.exe]
└── atalanta/   # boot/, kernel/, user/, Bochs Golden 镜像
```

---

## 3. 三仓统一命令行入口

三仓暴露完全一致的纯 Python 3 标准库工具入口：

| 命令 | 职责 | `tatum` | `matum` | `atalanta` |
| --- | --- | --- | --- | --- |
| `python tools/setup_hooks.py` | 启用 `.githooks/`（`pre-commit` + `commit-msg`） | 支持 | 支持 | 支持 |
| `python tools/doctor.py` | 只读环境体检 + 上游能力探针 | 13 项 | 14 项（含 `tatum` COFF64 探针） | 12 项（含 `tatum` 与 `matumc` 探针） |
| `python tools/build.py` | 跨平台 CMake/Ninja 构建（`-c debug\|release\|both`） | 支持 | 支持 | 支持 |
| `python tools/verify.py --docs-only` | T0：文档/镜像/索引/上下文预算门禁 | 支持 | 支持 | 支持 |
| `python tools/verify.py --fast` | T2：迭代快速回归 | Debug 核心 CTest | 38 套件快测 | 6 路 Bochs 冒烟 |
| `python tools/verify.py` | T3：标准收口全量门禁 | Debug+Release CTest + 对拍 | C11 42 套件全量并发 | CTest + 32 路 Bochs + Golden |
| T4 深度门禁 | 各仓专属发布门禁 | 全量矩阵 | `--bootstrap`（L2 固定点 + 0-Fail） | `--determinism`（双次构建 SHA-256） |

---

## 4. 跨仓联调与推送顺序

跨仓联动改动一律严格遵循**自底向上**顺序：

```text
1. tatum（编译 release + debug → verify → commit → push）
   → 2. matum（doctor.py 探针 → verify --bootstrap → commit → push）
      → 3. atalanta（doctor.py --strict → verify → commit → push）
```

- **严格隔离**：未获 owner 明确授权时不得修改本仓外源码，跨仓需求统一在对方 `.ai/inbox/YYYYMMDD-<from>-<topic>.md` 投递五段式交接单。
- **上游修复 → 下游探针**：凡 `tatum` 或 `matum` 修复曾阻塞下游的 ABI/编码/CLI 缺陷，必须在下游 `tools/doctor.py` 保留 1 秒级回归探针。
