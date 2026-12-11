---
card_id: TC-0032
title: T-16 ①d：Package 源树摘要计算与 --checksum 入口
level: L2
status: Done
owner: funnyddq
created: 2026-12-11
related_fr: [FR-29]
related_adr: [ADR-0016, ADR-0018, ADR-0019]
related_task: [T-16]
---

# TC-0032 T-16 ①d 源树摘要计算

## 目标

按 ADR-0019 D3 冻结的口径，对 Package 根目录求「源文件树规范化摘要」，经 `--checksum <dir>`
打印 `sha256:<64 位小写 hex>`。**纯本地计算**：不获取依赖、不联网、不读写 `matum.lock`、
不做与锁文件的比对（比对属消费方，另开卡）。

依赖：ADR-0019 已 Accepted（2026-12-11，L2）；D3 摘要口径已冻结到字节级。

## 依据（原文引用）

ADR-0019 D3：

```
对 Package 根目录下每个普通文件（不含目录、不含符号链接）：
  相对路径（POSIX 形式，UTF-8 字节）
  0x00
  文件字节数的十进制 ASCII
  0x00
  文件内容的 SHA-256（64 位小写 hex）
  0x0A

按「相对路径字节序升序」拼接上述记录，对整段字节流再求一次 SHA-256，
写成 "sha256:" + 64 位小写 hex。
```

- 排除项（只有两条）：`matum.lock` 自身；任一路径段以 `.` 开头的文件或目录（覆盖 `.git/`、`.workbuddy/`）。
- 符号链接不跟随、不参与，**遇到即报错**——避免摘要随链接目标漂移。
- 构建产物（如 `build/`）不排除：分发归档应只含源码；归档格式 ADR 落地前由发布方保证目录干净。
- C2 零第三方依赖：SHA-256 只能自写或复用 C11 标准库能力（后者不存在，故自写）。

## 变更级别与理由

**L2**：新增两个编译单元 + 新 CLI 公开契约（`--checksum`）+ 新诊断；不改 IR/调用约定/链接层，
不动不变量。自举前端零改动，固定点应不变（本卡仍需复验）。

## 加载的上下文

- [x] `documents/adr/0019-dependency-spec-and-lock-format.md` D3/D5
- [x] `src/platform/platform.h`、`src/platform/linux/platform_linux.c`（平台抽象目前只含汇编/链接）
- [x] `src/utils.c` 的 `read_file`（整文件读入，已用于清单/锁解析）
- [x] `src/main.c` 的 `--manifest` / `--lock` / `--check-specs` 接线与参数循环
- [x] `tests/manifest/test.ps1`、`tests/depspec/test.ps1`（本地断言编译器 stdout 的范式）

## 允许改动的文件（白名单）

- `src/sha256.c`、`src/sha256.h`（新增）
- `src/checksum.c`、`src/checksum.h`（新增）
- `src/main.c`（仅 `--checksum` 选项 + 调用 + usage）
- `CMakeLists.txt`（仅 `SOURCES` 追加 `sha256.c`、`checksum.c`）
- `tests/checksum/`（新增套件：`test.ps1`、`meta.json`、目录树素材）
- `.ai/task-cards/README.md`、`.ai/task-cards/TC-0032-*.md`（本卡）
- 受控文档：`documents/06-low-level-design.md` §7（CLI 加 `--checksum`）、
  `documents/07-traceability.md`（FR-29 行）、`documents/plan/roadmap.md`（T-16 ① 进度）、
  `documents/plan/status.md`（§1 测量、§3 用例数、§7 记录）

## 明确禁止

- 不得实现依赖获取、版本求解、锁文件写入、与锁文件的自动比对（ADR-0019 D5）。
- 不得改动清单/锁/spec 解析行为与既有用例断言。
- 不得改 `matumc.mtm` 或 `bootstrap/`。
- 不得引入第三方库（含 OpenSSL、mbedTLS 等）；SHA-256 必须自写。
- 不得静默跳过符号链接或读失败的文件——必须报错退出非 0。

## 实现要点

1. `src/sha256.h`：`Sha256Ctx` + `sha256_init/update/final`，`sha256_hex(const unsigned char *data, size_t len, char out[65])`。
   按 FIPS 180-4：`0x80` 填充、长度按位大端 64 位、64 轮、K 常量表。
2. `src/checksum.c`：
   - 递归遍历根目录；目录项按名字收集后**统一排序**（不依赖文件系统返回顺序，保证确定性）。
   - 跳过路径段以 `.` 开头的文件与目录（在进入子目录前剪枝）。
   - 跳过**根目录下**的 `matum.lock`（ADR 只写「自身」，不扩大到任意层级）。
   - 符号链接（Windows 的 reparse point / POSIX 的 `lstat` 非普通文件）→ 报错返回 0。
   - 每条记录：`rel\0<size>\0<hex64>\n`，追加到动态缓冲；`rel` 用 `/` 分隔。
   - 最终对整段缓冲求 SHA-256，打印 `sha256:<hex>`。
3. 平台分支：Windows 用 `FindFirstFileA/FindNextFileA`，其它用 `opendir/readdir/lstat`，
   均以 `#ifdef _WIN32` 隔离在 `checksum.c` 内（偏离项：未抽到 `src/platform/`，理由见卡末）。
4. `main.c`：`--checksum <dir>` 单独使用时打印并退出 0；与输入 `.mtm` 共存时校验后继续编译。
5. 错误诊断（均带路径、无行号）：
   - `error: cannot read directory '<dir>'`
   - `error: '<dir>' is not a directory`
   - `error: symbolic link '<rel>' is not allowed in a package tree`
   - `error: cannot read file '<rel>'`

## 测试计划（先于实现填写）

新增 `tests/checksum/` 套件，共 6 条：

- 正例（本地断言编译器 stdout，期望值由独立实现 Python `hashlib` 按同一口径预先算出并写死）：
  1. `tree`：多文件 + 子目录 + `.hidden/` + `matum.lock`（后两者必须被排除）
  2. `single`：单文件 `abc`
  3. `hidden_only`：目录里只有 `.keep` → 记录集为空 → `sha256:e3b0c442…b855`（SHA-256 空串已知值）
- 错误路径（`compile_error` 走 runner）：
  4. 目录不存在
  5. 路径是普通文件（`not a directory`）
  6. 符号链接（若当前环境不能创建符号链接，则改为「未运行时验证」并在卡内记偏离）
- 红阶段：套件与素材先落盘、实现未写 → `--checksum` 被当未知选项，全部 FAIL。
- 绿阶段：`checksum` 套件全绿 + 全量 `.\verify.ps1` + 固定点 `C441531D…0494F` 不变。

## 验收

- [x] 红阶段：先写用例并看到失败（`.\\test.ps1 -Category checksum` → **0/6，6 FAIL**，全部为 `unknown option: --checksum`）
- [x] 绿阶段：`.\\test.ps1` 全绿（**231/231、20 套件、`VERIFY OK`**）
- [x] `.\\verify.ps1` 通过（有代码改动，未用 `-DocsOnly`）
- [x] `.\\bootstrap.ps1 -NoClean` 固定点一致（`C441531D8B2B…80494F` 未变，stage1 = stage2）
- [x] 三道文档门禁全绿（check_docs 0/0、doc_version 0 error/53 份、docs_site 0 error/54 页）
- [x] 受控文档已升版（06 0.17 / 07 0.23 / roadmap 0.25 / status 0.50，各一轮）
- [x] 提示音：done / attention
- [x] DoD 任务级清单全部勾选

## 需要同步的文档

- [x] `documents/06-low-level-design.md` §7 CLI 增加 `--checksum <dir>`
- [x] `documents/07-traceability.md` FR-29 行（摘要计算已实现，获取仍未实现）
- [x] `documents/plan/roadmap.md` T-16 ① 进度
- [x] `documents/plan/status.md` §1 测量 / §3 用例数 / §7 收口记录

## 实际改动 / 偏离项（完成后填写）

**实现**

- `src/sha256.h` / `src/sha256.c`（新增）：FIPS 180-4 SHA-256，`init/update/final` + `sha256_hex` 便捷入口；
  长度字段在追加填充前取（`update` 会继续累加 `total`），`pad[72]` 覆盖 `buf_len ∈ [0,63]` 的最坏 64 字节填充。
- `src/checksum.h` / `src/checksum.c`（新增）：
  - 先判根：不存在 → `cannot read directory '<root>'`；非目录 → `'<root>' is not a directory`。
  - 遍历时跳过 `.`/`..` 与**任何以 `.` 开头的名字**（目录剪枝，覆盖 `.git/`、`.workbuddy/`）；
    根层 `matum.lock` 跳过（ADR 只写「自身」，未扩大到任意层级）。
  - reparse point / `S_ISLNK` → `symbolic link '<rel>' is not allowed in a package tree`，中止并返回 0。
  - 记录 `<rel>\0<size>\0<hex64>\n`，`rel` 统一 `/` 分隔；收集后 `qsort` + `strcmp` 排序，再对整段求摘要。
  - 空记录集即对空字节流求摘要 → `sha256:e3b0c442…b855`（由用例 `hidden_only` 固定）。
- `src/main.c`：`--checksum <dir>`；只给此项时打印 `sha256:<hex>` 退出 0，与 `.mtm` 共存时校验后继续编译。
- `CMakeLists.txt`：`SOURCES` 追加 `sha256.c`、`checksum.c`。
- `tests/checksum/`：`meta.json`、`test.ps1`、`tree`/`single`/`hidden_only` 三棵素材树，共 **6 条**用例。

**偏离项**

1. **平台分支未抽到 `src/platform/`**：`src/platform/` 目前只抽象「汇编 + 链接」（`platform.h` 六个函数），
   目录遍历不属于那条契约；把 Win32/POSIX 分支放进 `checksum.c` 并加注释说明，避免为一张工具卡扩大平台接口。
   若将来 Linux 需实测，再抽 `platform_walk_dir` 并另开卡。
2. **符号链接素材不入库**：Windows 的 `core.symlinks` 默认 false，提交 symlink 会在 checkout 时退化成普通文件，
   导致用例行为随环境变化。改为运行期在临时目录造树；本机可建（实测 `SYMLINK_OK`），建不出时明确打印
   `SKIP` 且**不计入总数**（总数随环境变化，与 `rom8086` 缺 nasm 时同口径）。
3. **期望值来源**：三条摘要由 `tests/checksum/_gen.py`（用后即删，算法留在本卡）以 Python `hashlib`
   按 ADR 口径独立算出后写死，避免「实现自证实现」；`single` 的内层摘要 `ba7816bf…` 即标准向量 `sha256("abc")`，
   可单独核对。
4. **`build/` 等产物不排除**：ADR-0019 D3 明确「本 ADR 不排除构建产物」，本卡照字面实现，不做额外过滤。
