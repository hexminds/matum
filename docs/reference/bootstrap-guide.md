---
title: Matum 自举指南
doc_id: REF-BOOTSTRAP
version: 0.6
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-30
source_of_truth: false
---

# Matum 自举指南

本指南手把手演示如何在 Windows x64 环境下，从零完成 Matum 编译器的**三阶段自举（Stage 0 → Stage 1 → Stage 2 → Stage 3）**、固定点校验、产出可执行文件与 8086 ROM 镜像，以及运行全量回归验证。

> 本仓库提供两种自举形态：
> - **L2 多模块自举（推荐，完整编译器）**：`compiler/` 下 12 个 Matum 模块，通过 `--manifest compiler/matum.toml` 编译自身，支持 x64、8086-rom 与包管理全部功能。
> - **L1 单文件自举（早期内核）**：根目录 `matumc.mtm` 单文件前端。

---

## 1. 前置环境准备

请先确认已安装以下工具链（版本要求见 `docs/04-tech-selection.md` 与 `docs/09-operations.md`）：

- **Visual Studio / MSVC（x64）** 与 **Windows SDK**（提供 `cl`、`ml64`、`link`、`kernel32.lib`）
- **CMake** 与 **Ninja**
- **Tatum 工具链**（`tatum.exe`、`tatum-link.exe`：L2 无 CRT 编译与链接所需；置于 `..\tatum\build-release\bin\Release\` 或加入 `PATH`，亦可通过 `MATUM_TATUM` / `MATUM_TATUM_LINK` 指定）
- **NASM** 与 **Bochs**（仅 8086-rom 目标及 `rom8086` 测试套件需要）
- **Python 3.10+**（门禁、构建、测试与自举脚本统一使用纯 Python 3 标准库，见 `docs/process/build-environment-requirements.md` §2）

无需手工配置环境变量（`tools/build.py` 与 `tools/bootstrap.py` 会通过 `vswhere.exe` + `Launch-VsDevShell.ps1` 自动加载 MSVC/SDK）。首次克隆建议先体检环境并启用 Git 提交门禁钩子：

```powershell
python tools/doctor.py
python tools/setup_hooks.py
```

---

## 2. 一键自举（推荐方式）

仓库的 `tools/bootstrap.py` 封装了完整的跨平台自动化自举流程：

```powershell
# 仅执行 L2 多模块自举（12 模块固定点校验；工具链默认 tatum）
python tools/bootstrap.py --mode l2

# 同时执行 L2（12 模块）与 L1（matumc.mtm）双固定点校验
python tools/bootstrap.py --mode all

# 如需改用 MSVC（ml64/link）工具链，显式指定：
python tools/bootstrap.py --mode l2 --toolchain msvc
```

**判定标准**：脚本退出码为 `0`，且终端打印 `native L2 bootstrap OK (12 modules)` 与 `l2_stage2.asm[0..11] == l2_stage3.asm[0..11]`。最终自举编译器位于 `bootstrap\l2_stage3.exe`。

---

## 3. 手工分步走通完整编译过程

如果你想亲手走完每一步、理解编译器是如何「用自己编译自己」的，可以按以下 6 步逐条执行：

### 步骤 1：构建 Stage 0 宿主编译器（C11）

使用 CMake 编译 `src/` 下的 C11 宿主前端，得到 `build\release\matumc.exe`：

```powershell
python tools/build.py -c release
```

### 步骤 2：Stage 0 → Stage 1（首次用 C 编译器编译 Matum 编译器）

设置工具链为 `tatum`（默认值，可省略；如需 MSVC 改为 `msvc`），用 `build\release\matumc.exe` 解析包清单 `compiler/matum.toml` 并编译全部 12 个模块，生成 `l2_stage1.exe`：

```powershell
$env:MATUM_TOOLCHAIN = "tatum"
New-Item -ItemType Directory -Force -Path bootstrap | Out-Null
.\build\release\matumc.exe --manifest compiler/matum.toml -o bootstrap\l2_stage1.exe
```

> 此时 `bootstrap\l2_stage1.exe` 是由 C 编译器生成的初代原生 Matum 编译器。

### 步骤 3：Stage 1 → Stage 2（首次自编译）

脱离 C 编译器，使用 `l2_stage1.exe` 编译 `compiler/matum.toml`，生成 `l2_stage2.exe` 及 12 个模块的汇编产物 `bootstrap\l2_stage2.exe_0.asm` ~ `bootstrap\l2_stage2.exe_11.asm`：

```powershell
.\bootstrap\l2_stage1.exe --manifest compiler/matum.toml -o bootstrap\l2_stage2.exe
```

### 步骤 4：Stage 2 → Stage 3（固定点复编译）

使用 `l2_stage2.exe` 再次编译 `compiler/matum.toml`，生成 `l2_stage3.exe` 及 12 个模块的汇编产物 `bootstrap\l2_stage3.exe_0.asm` ~ `bootstrap\l2_stage3.exe_11.asm`：

```powershell
.\bootstrap\l2_stage2.exe --manifest compiler/matum.toml -o bootstrap\l2_stage3.exe
```

### 步骤 5：校验固定点（SHA-256 逐字节一致）

比较 Stage 2 与 Stage 3 产出的全部 12 份汇编文件的 SHA-256 摘要。只有每一份都完全一致，才证明编译器自身在编译自己时行为完全确定（架构不变量 I-05）：

```powershell
for ($i = 0; $i -lt 12; $i++) {
    $h2 = (Get-FileHash "bootstrap\l2_stage2.exe_$i.asm" -Algorithm SHA256).Hash
    $h3 = (Get-FileHash "bootstrap\l2_stage3.exe_$i.asm" -Algorithm SHA256).Hash
    if ($h2 -ne $h3) { throw "Module $i mismatch: $h2 != $h3" }
    Write-Host "module $i OK: $h2"
}
```

### 步骤 6：使用自举产物编译实际程序

至此，`bootstrap\l2_stage3.exe` 已是完全由 Matum 自己编译出来的独立编译器。你可以直接用它编译程序：

```powershell
# 1. 编译并运行 x64 原生程序
.\bootstrap\l2_stage3.exe tests\basics\HelloWorld.mtm -o bootstrap\hello.exe
.\bootstrap\hello.exe

# 2. 编译 16 位 8086 实模式 ROM 镜像（需要 NASM）
.\bootstrap\l2_stage3.exe --target=8086-rom tests\rom8086\emit_loop.mtm -o bootstrap\emit_loop.bin

# 3. 校验包清单与依赖（如 matum.toml）
.\bootstrap\l2_stage3.exe --manifest compiler/matum.toml
```

---

## 4. 全量测试与门禁验证

使用自举产物 `bootstrap\l2_stage3.exe` 跑一遍全部测试套件（含语言核心、包管理与 `rom8086`），或使用统一验证入口同时校验 C 前端与 L2 自举：

```powershell
# 用自举产物跑全量测试套件
python tools/test.py --compiler bootstrap\l2_stage3.exe

# 统一门禁：文档检查 + C 前端构建/全量测试 + L2 固定点 + L2 全量复验
python tools/verify.py --bootstrap
```

---

## 5. 常见故障排查

| 现象 | 原因与处理 |
| --- | --- |
| `tatum.exe` / `tatum-link.exe` 未找到 | 确认 `tatum` 已构建，或设置 `$env:MATUM_TATUM` 与 `$env:MATUM_TATUM_LINK` 指向可执行文件路径 |
| `CMakeCache.txt is different than the directory` | 仓库路径移动过，执行 `python tools/build.py -c release --clean` 清空预设目录后重建 |
| `Clean INCOMPLETE` / 删除配额提示 | 宿主环境限制批量删除时，使用 `-NoClean` 参数跳过清理即可 |
| 8086 ROM 用例报 `nasm failed` | 确认 `nasm.exe` 在 `PATH` 中，或设置 `$env:MATUM_NASM` |
