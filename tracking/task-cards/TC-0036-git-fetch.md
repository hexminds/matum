# TC-0036 git: 依赖获取分支实现

## 状态

已完成

## 依据

- ADR-0020 D1/D2/D3/D4/D5（依赖获取编排边界与缓存布局，Accepted）
- ADR-0019 D3（源树摘要口径）
- 前置：TC-0031（depspec 语法）、TC-0032（checksum）、TC-0034（path:）、TC-0035（registry:）

## 目标

在 `--fetch` 中实现 `git:` 分支，替换现有「未实现」显式报错桩：

1. 仅接受 `https://` URL（ADR-0020 D5）；调用外部 `git.exe` 前清空 `GIT_CONFIG_*` /
   `GIT_DIR` / `GIT_WORK_TREE` / `GIT_CEILING_DIRECTORIES` 等干扰配置；
2. 解析 rev 为 40 位 commit：优先用 lock 中钉住的 rev；无 lock 时拒绝短/缺省 rev；
3. 不做浅克隆、不执行子模块/钩子/脚本（`--no-checkout` 之外的净参数）；
4. 缓存键 `git-` + `sha256("git:<url>\n<40 位 commit>")` 前 16 位小写 hex；
5. 克隆进 `.matum/deps/<key>.tmp-<pid>` → 校验摘要 → 写 SOURCE → `rename` 原子落盘；
6. 命中缓存幂等输出 `cached=`，否则 `fetched=`，均复算摘要并与锁比对。

## 白名单文件

| 文件 | 改动 |
| --- | --- |
| `src/fetch.c` | 实现 `fetch_one_git` 与 `run_git` 辅助；替换 `fetch_deps` 中的 git 桩 |
| `src/fetch.h` | 无变化（`fetch_deps` 签名不变） |
| `src/main.c` | 移除 `--help` 中「git: 未实现」提示 |
| `tests/fetch/test.ps1` | 将 `git_not_implemented` 用例改为确定性错误断言 |
| `tests/fetch/git.toml` | fixture 调整为无 rev 场景 |
| `tests/git/` | 新增套件：`test.ps1`、`meta.json`、静态源文件 fixture |

## 禁止项

- 不改 `src/depspec.*`、`src/checksum.*`、`src/lockfile.*`（已冻结，无缺口）。
- 不引入第三方库 / 不新增 CMake 源文件。
- 不在克隆后手动删除 `.git/`（`checksum_tree` 已自动排除点开头路径）。
- 不写锁文件、不做版本求解、不做依赖树递归（ADR-0020 D7）。
- 不在 `run_git` 中使用 `system()`（避免 cmd.exe 引号/注入问题），用 CreateProcess 传 argv。

## 测试计划

- `tests/fetch`：`git:` 无 rev 且无 lock → `cannot resolve git revision without a lock entry`。
- `tests/git`：克隆 + 40 位 commit 落盘、短 rev + lock 解析、无 rev + lock、缓存幂等命中、
  校验与锁比对（匹配 / 失配）、`GIT_CONFIG` 环境干扰被清空、git 缺失时 skip。
