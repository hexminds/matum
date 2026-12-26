# Matum 编程语言与自举编译器

> 本文为 [README.md](README.md) 的中文导览入口；仓库治理与新增文档以英文为唯一事实源。

Matum 是一门面向底层系统与操作系统内核开发的静态类型编译型语言，具备：

- **双前端自举架构**：C11 宿主编译器（L1）与 Matum 自举 12 模块编译器（L2），支持固定点等价验证；
- **平台无关 IR 与多目标后端**：支持 Win64（Tatum / MSVC）、Linux x64（ELF64）、`x64-freestanding`（面向 Atalanta 内核）与 `8086-rom`；
- **零第三方运行时依赖**：开发、构建、测试与门禁工具链全部基于 C11 + CMake/Ninja + Python 3 标准库。

## 快速开始

```sh
python tools/setup_hooks.py
python tools/doctor.py
python tools/build.py
python tools/verify.py
```

详细文档导航见 [docs/00-index.md](docs/00-index.md) 与 [AGENTS.md](AGENTS.md)。
