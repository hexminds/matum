---
title: Matum 各平台编译环境要求
doc_id: BUILD-ENV
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-28
source_of_truth: true
---

# Matum 各平台编译环境要求

本文是 Matum 在 Windows / Linux / macOS 三平台上**编译、测试、自举所需外部工具链的最低版本要求单一事实源**。其它文档（`09-operations.md`、`04-tech-selection.md`、`AGENTS.md`、`tools/doctor.py`、`.githooks/*`）的版本号均以本文为准；出现矛盾时，以本文为准并修正它处。

> 定位：`source_of_truth: true`。本文只规定「最低版本与平台差异」；安装步骤、环境净化机制与五层防线见 [environment-reproducibility.md](./environment-reproducibility.md) 与 [09-operations.md](../09-operations.md) §1。

---

## 1. 平台 × 组件最低版本矩阵

| 组件 | Windows 10/11 x64 | Linux x86_64 | macOS x86_64 | 说明 |
| --- | --- | --- | --- | --- |
| **Python** | **≥ 3.10**（实测 3.13） | **≥ 3.10** | **≥ 3.10**（实测 3.10.0） | 全部 `tools/*.py` 入口；PEP 604 `X \| None` 是 3.10+ 语法，详见 §2 |
| CMake | ≥ 3.21（实测 4.3.1） | ≥ 3.21 | ≥ 3.21 | 见 `09-operations.md` §1 |
| Ninja | 必备 | 必备 | 必备 | 构建默认生成器 |
| C 编译器 | MSVC VS 2022+（实测 VS 18 / 14.52） | GCC | Clang | 见 `09-operations.md` §1 |
| Windows SDK | 10.0.26100 实测 | — | — | 仅 Windows 宿主 |
| Node.js | ≥ 18（实测 22） | ≥ 18 | ≥ 18 | 仅测试报告 HTML |
| `tatum` / `tatum-link` | 必备 | 必备 | 必备 | 汇编与链接（目标工具链） |
| `nasm` | 可选（仅 8086 目标） | 可选 | 可选 | 缺失时 `rom8086` 套件显式跳过 |
| `bochs` | 可选（仅 `rom8086`/`x64_os`） | 可选 | 可选 | 缺失时对应套件显式跳过 |

> 注：本矩阵在 TC-0195（2026-12-28）仅填实 **Python 行**的跨平台最低版本与实测值；其余行先沿用 `09-operations.md` §1 的既有结论，后续卡片按平台实测逐行补全并升版本。

---

## 2. Python 行详情（TC-0195 本次解决）

### 2.1 为什么最低 3.10

Matum 的全部构建/测试/自举/门禁入口（`tools/build.py`、`tools/test.py`、`tools/verify.py`、`tools/bootstrap.py`、`tools/doctor.py`、`tools/check_docs.py`、`tools/doc_version.py`、`tools/gen_ai_index.py` 等）均用 Python 3 标准库编写，其中普遍使用了 **PEP 604 联合类型语法** `X | None`（如 `-> dict | None`）。

- **PEP 604（`X | None` 类型联合）自 Python 3.10 起进入语法**。
- 在 3.7/3.8/3.9 下，解释器把 `dict | None` 解析为运行时 `type.__or__` 调用，而内置类型未实现 `|` 运算符 → **import 即 `TypeError: unsupported operand type(s) for |: 'type' and 'NoneType'`**。
- 注意：`py_compile` 在 3.8 下**不报错**（编译期惰性不 evaluate 注解），造成「编译通过」假象；真正 import 执行到注解行才崩。这是 `doctor.py` 曾以 `>=3.8` 判绿、却一跑测试就炸的根因。

**结论**：门槛必须 ≥ 3.10，由 `tools/doctor.py` 与 `.githooks/*` 共同强制。

### 2.2 各平台安装建议

**Windows**
- 推荐 python.org 官方安装包（3.10+），安装时勾选「Add python.exe to PATH」。
- **避免**依赖 Microsoft Store 的 `python3.exe` App Execution Alias：它在非交互调用时静默失败（pre-commit hook 已跳过它）。

**Linux**
- 优先发行版包管理器（`apt install python3.10` / `dnf install python3.10`），或 `pyenv` 装 3.10+。
- 系统自带的 `/usr/bin/python3` 若 < 3.10（如某些发行版锁 3.8/3.9），须另装 3.10 并确保 `python3` 解析到 3.10+。

**macOS**
- `brew install python@3.10`（或 `python@3.11`/`python@3.12`）。
- **注意**：macOS 自带 `/usr/bin/python3` 仅 3.7.3（Command Line Tools），不满足门槛；Homebrew 的 `/usr/local/bin/python3` 才是 3.10+。

### 2.3 常见坑

| 坑 | 症状 | 处置 |
| --- | --- | --- |
| 本机 `python` 指向 py2.7 | pre-commit 报 `SyntaxError: Non-ASCII character` 或门禁选中 py2 崩溃 | hook 已加 `>=3.10` 版本过滤，py2 自然落选；无需改用户 shell |
| `/usr/bin/python3` = 3.7.3（macOS CLT） | `python3 --version` 显示 3.7，但 `python3.10` 可用 | 用 `python3.10` 调用，或确保 `python3` 解析到 Homebrew 版 |
| 3.8/3.9 跑 `doctor.py` 假绿 | doctor 报 `[OK] python 3.8.x`，一跑 `verify.py` 就 `TypeError` | doctor 门槛已升至 ≥3.10，3.8/3.9 会明确 FAIL 并提示装 3.10+ |
| Windows Store `python3.exe` 别名 | `command -v python3` 成功，但非交互调用静默失败 | pre-commit 已跳过 App Execution Alias |
| `PYTHONPATH` 污染 | import 串到其它 Python 环境的包 | `tools/env_config.py` 已统一剥离 `PYTHONPATH`/`PYTHONHOME` |

---

## 3. 与其它文档的关系

| 文档 | 角色 |
| --- | --- |
| 本文（`build-environment-requirements.md`） | **单一事实源**：各平台编译环境最低版本 |
| `09-operations.md` §1 | 全组件环境表（指向本文） |
| `04-tech-selection.md` §3 | 依赖版本表（指向本文） |
| `AGENTS.md` §8.1 | 快速入口（指向本文） |
| `environment-reproducibility.md` | 环境净化机制与五层防线（不讲版本号） |
| `tools/doctor.py` | 体检门禁实现（Python `>= (3,10)` 强制） |
| `.githooks/pre-commit` / `commit-msg` | 提交期探测（`>=3.10` 过滤候选） |

若本文版本号与它处矛盾，**以本文为准**并修正它处（升版时同步）。