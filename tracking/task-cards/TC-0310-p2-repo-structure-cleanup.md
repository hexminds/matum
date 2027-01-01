---
id: TC-0310
title: P2 目录结构与命名统一（ByteBuffer.mtm、string_design 归档、src/pkg 归拢）
level: L2
status: Done
owner: funnyddq
created: 2026-12-31T12:51:00+08:00
related: [TC-0309]
---

# TC-0310 — P2 目录结构与命名统一

## 1. 背景与目标

继 P0（本地构建残留清理与 `temp/` 归档）与 P1（`banner.txt` 迁入 `docs/assets/`、孤立 `tests/types/` 归档、`matumc_linux.mtm` 头注释修正、补齐 3 个现役套件 `meta.json`，已提交 `da9d4ea`）之后，本卡完成剩余三项低风险高收益的仓库结构与命名统一：

1. 将 `src/lib/` 中唯一 PascalCase 文件 `ByteBuffer.mtm` 重命名为 `byte_buffer.mtm`，统一 `src/lib/` 全 `snake_case`。
2. 将不在 `CMakeLists.txt` 构建表内的设计草图目录 `src/string/string_design/` 迁至 `docs/reference/string_design/`，使 `src/` 只存放正式源码。
3. 将 `src/` 顶层平铺的 21 个包管理与供应链源文件归拢至 `src/pkg/`，降低 `src/` 根目录认知密度（与 `src/ir/`、`src/backend/`、`src/platform/`、`src/lib/` 对齐）。

## 2. 五要素设计方案

### 2.1 改动点与文件白名单

- **批次 A1 — `ByteBuffer.mtm` 重命名**
  - `src/lib/ByteBuffer.mtm` → `src/lib/byte_buffer.mtm`（内容不变）
  - `src/main.c`（L319 注释、L337 文件名字符串）
  - `tests/modules/test.py`（L149 映射表键名）
  - `docs/design/memory.md`（更新文件名引用并升版 `+0.1`）
- **批次 A2 — `src/string/string_design/` 归档**
  - `src/string/string_design/{README.md,example.c,sys_string.c,sys_string.h}` → `docs/reference/string_design/`（内容不变；移除空目录 `src/string/`）
  - `docs/09-operations.md`、`docs/design/memory.md`、`docs/implementation/memory-implementation.md`（更新路径说明并升版 `+0.1`）
- **批次 B — `src/pkg/` 归拢**
  - 移动以下 21 个文件至 `src/pkg/`：
    `manifest.{c,h}`、`depspec.{c,h}`、`semver.{c,h}`、`lockfile.{c,h}`、`sha256.{c,h}`、`checksum.{c,h}`、`depverify.{c,h}`、`fetch.{c,h}`、`resolve.{c,h}`、`depclosure.{c,h}`、`depgraph.h`
  - `CMakeLists.txt`：更新 `SOURCES`（L16–25）为 `src/pkg/*.c`，并在 `target_include_directories` 中加入 `src/pkg`（与 `src/platform` 做法一致）

### 2.2 技术取向

- **纯移动 + 最小引用更新**：不改任何符号名、函数签名、IR 契约、CLI 参数或运行时行为。
- **`src/pkg/` 头文件查找走 CMake `target_include_directories`**：在 `CMakeLists.txt` 增加 `src/pkg`，保留现有 `#include "manifest.h"` 等写法，避免对 21 个文件及 `main.c`/`module.h` 做无收益的批量 `#include` 改写。
- **`docs/reference/string_design/README.md` 不进受控文档**：`check_docs.py` 检查范围不含参考原型目录内自带 `README.md`（实施后以 `verify.py` 实测为准）。

### 2.3 兼容性与影响面

- **编译器行为**：零语义变化；`matumc` 仍从 `src/lib/` 加载同名逻辑模块 `core::bytebuffer`。
- **外部脚本/构建**：已 grep 确认 `tools/`、`tests/`、`CMakeLists.txt` 中除本卡白名单外无对 `ByteBuffer.mtm`、`string_design/` 或上述 21 个 `.c`/`.h` 的路径引用。
- **不在范围内**：
  - 不改 `src/lib/buffer.mtm` 内的 `class ByteBuffer` 标识符。
  - 不改 `docs/` 下已 `Deprecated` 的手写 `.html`（ADR-0011 明确不再维护）。
  - 不改 `docs/design/` 两个历史中文文件名（涉及 10+ 处历史 ADR/索引引用，另行评估）。
  - 不触碰 L2 自举源码 `compiler/src/*.mtm`（已核实无 `ByteBuffer.mtm` 硬编码）。

### 2.4 被否决方案及理由

- **否决方案 1：将 21 个包管理文件的 `#include` 全部改为 `#include "pkg/xxx.h"`。**
  理由：会扩大 diff 到十余个无关业务文件且增加与并发分支的合并冲突风险；参照 `src/platform/` 现有约定（在 `CMakeLists.txt` 中加 include 目录）更简洁一致。
- **否决方案 2：将 `src/lib/ByteBuffer.mtm` 直接合并进 `src/lib/buffer.mtm`。**
  理由：二者职责与符号不同（前者为 `namespace core::bytebuffer` 的定长字节缓冲助手，后者为 L5 owning `ByteBuffer` class），合并涉及语义与命名空间变更，超出本卡纯结构整理范围。

### 2.5 验证方式与期望值来源

- `python tools/verify.py`（T3：文档/索引/预算/站点/clang-format 门禁 + CMake 重编 + C11 全量并发测试），期望全绿退出码 `0`。
- `python tools/test.py -c modules`（覆盖 `tests/modules/test.py` 中更新的 `byte_buffer.mtm` 映射），期望全部通过。
- 若 `src/lib/` 改动触发预置源加载检查，额外核对 `git status` 与 `git diff` 确认无无关改动。
- 文档站点：若 `docs/` 改动导致 `docs/site/` 过期，执行 `python tools/gen_docs_site.py` 后复验 `--gates-only`。

## 3. 验收标准

1. `src/lib/ByteBuffer.mtm` 已重命名为 `src/lib/byte_buffer.mtm`，全仓代码无残留 `ByteBuffer.mtm`。
2. `src/string/` 已移除，`docs/reference/string_design/` 完整保留 4 个原型文件。
3. 21 个包管理文件位于 `src/pkg/`，`src/` 顶层文件数从 40 降至 19（保留核心前端与 `utils`/`main`）。
4. `python tools/verify.py` 全绿（退出码 `0`）。
5. 任务卡更新为 `Done` 并通过 `python tools/gen_ai_index.py` 刷新索引。

## 4. 实施与验证记录

- **执行变动**：
  - `src/lib/ByteBuffer.mtm` → `src/lib/byte_buffer.mtm`；同步更新 `src/main.c`、`tests/modules/test.py`、`docs/design/memory.md`（`0.8 → 0.9`）。
  - `src/string/string_design/` → `docs/reference/string_design/`（移除空 `src/string/`）；为 `docs/reference/string_design/README.md` 补齐受控文档 frontmatter（`doc_id: REF-STRING-DESIGN`, `version: 0.1`）并登记进 `docs/00-index.md`（`0.83 → 0.84`）；同步更新 `docs/09-operations.md`（`0.30 → 0.31`）、`docs/design/memory.md`（`0.8 → 0.9`）、`docs/implementation/memory-implementation.md`（`0.8 → 0.9`）。
  - 21 个包管理与供应链文件移至 `src/pkg/`（`src/` 顶层文件数 40 → 19）；更新 `CMakeLists.txt` 的 `SOURCES` 与 `target_include_directories`（加入 `src/pkg`）；对因移动纳入门禁校验的 14 个 `src/pkg/*.{c,h}` 运行 `python tools/format.py`。
- **实测验证（`python tools/verify.py`，退出码 0，总耗时 37.56s）**：
  - `check_docs`: 0 error / 0 warning
  - `doc_version`: 0 error (126 locked docs checked)
  - `gen_ai_index`: 3 ok
  - `check_context_budget`: ok
  - `docs_site_selftest`: OK
  - `docs_site`: 0 error
  - `clang_format`: OK (22 files)
  - `build (debug)`: 3.40s (`build/debug/matumc.exe`)
  - `test (debug)`: **59 suites | 1039/1039 passed | 0 failed | wall 27.0s (sum 159.1s)**
  - 注：`bootstrap/stage1.exe` 在 P0 清理中已删，因此 `bootstrap` 套件跳过 `stage1`（预期行为，未修改 L2 自举源码）。
