---
card_id: TC-0209
title: 修复 tools/test.py 在 macOS/Linux 误报 bootstrap/stage1.exe 不存在的告警文案与平台路径
level: L1
status: Done
completed: 2026-12-28
owner: funnyddq
created: 2026-12-28
related_fr: [FR-21, NFR-03]
related_adr: [ADR-0054]
related_task: [TC-0208]
---

# TC-0209 修复 bootstrap stage1 缺失告警的平台误报

## 目标

`tools/test.py` 每次运行都按 Windows 文件名 `bootstrap/stage1.exe` 打 `[warn]`，而 macOS 上 L1 自举尚未支持、`tools/bootstrap.py --mode l2` 只产出 `bootstrap/l2_stage1`；Linux 的 L1 产物名为 `bootstrap/stage1`（无扩展名）。导致 macOS 每次测试启动都出现误导性的 `[warn] bootstrap\stage1.exe 不存在：bootstrap 套件将少跑 stage1 段。`，`tests/bootstrap/test.py` 的 `[skip]` 文案也硬编码 `.exe` 且建议在 macOS 上跑永远会跳过 L1 的 `--mode all`。

修复为平台感知：Windows 查 `bootstrap/stage1.exe`，Linux 查 `bootstrap/stage1`，macOS 不打该告警；`bootstrap` 套件 skip 提示改为实际相对路径，并在 macOS 说明 L1 尚不支持。

## 依据（原文引用）

- `tools/test.py:393-396`（原文）：
  ```python
  if not (REPO_ROOT / "bootstrap" / "stage1.exe").is_file():
      print(
          "[warn] bootstrap\\stage1.exe 不存在：bootstrap 套件将少跑 stage1 段。"
      )
  ```
- `tests/bootstrap/test.py:113`（原文）：`exe_ext = ".exe" if os.name == "nt" else ""`；`stage1 = root / "bootstrap" / f"stage1{exe_ext}"`；`:265` `print("  [skip] stage1 pass skipped: bootstrap/stage1.exe not found.")`。
- `tools/bootstrap.py` `_run_darwin`：「L1 single-module fixed point 尚无 macOS 切片……`--mode l1` 直接 fail，`--mode all` `[SKIP] L1`」；`_run_linux` 产物 `bootstrap/stage1`；`_run_l1_windows` 产物 `bootstrap/stage1.exe`。
- `docs/09-operations.md:100`：告警口径为 Windows 全量基线少 10 个用例。
- `AGENTS.md` §5（测试/验收口径）。

## 变更级别与理由

**L1**：测试编排脚本与 bootstrap 套件提示文案的单点修正，不改编译器、公开契约、门禁判定，不改受控文档正文。

## 允许改动的文件（白名单）

- `tools/test.py`（仅 stage1 缺失告警判断）
- `tests/bootstrap/test.py`（仅 stage1 skip 提示文案）
- `.ai/task-cards/TC-0209-warn-stage1-platform-path.md`、`.ai/task-cards/INDEX.md`（生成器）
- `.ai/STATUS.md`

## 明确禁止

- 不改 `tools/bootstrap.py`、编译器源码、`tests/**` 其它文件、受控文档正文。
- 不新增 `skip`、不删用例、不放宽断言。
- 未获用户明确授权不 `git add`/`git commit`/`git push`。

## 设计方案（五要素）

1. **改动点与文件**：`tools/test.py` 改为 `stage1_name = "stage1.exe" if os.name == "nt" else "stage1"`，`sys.platform != "darwin"` 时才检查并打告警，文案用 `bootstrap/{stage1_name}`；`tests/bootstrap/test.py` 用 `stage1.relative_to(root).as_posix()` 打印真实路径，macOS 改提示 `L1 bootstrap is not supported on macOS yet (L2 only).`。
2. **技术取向**：只做事实判断（平台→产物名），不引入新配置项或环境变量；与 `tests/bootstrap/test.py` 既有 `exe_ext` 口径对齐。
3. **兼容性与影响面**：Windows/Linux 告警行为保持（Linux 从「误报 stage1.exe」改为正确检查 `stage1`）；macOS 不再告警；测试用例数与退出码不变。
4. **被否决方案**：
   - 让 `tools/bootstrap.py` 在 macOS 产出 `stage1.exe` 占位：伪造产物违背不伪造结果红线；L1 自举尚未移植。
   - 直接删掉 `tools/test.py` 的告警：Windows 缺失 stage1.exe 时该告警有真实提醒价值（TC-0006 口径），不能删。
5. **验证方式与期望值来源**：`python3 tools/test.py --compiler build/release/matumc -c bootstrap` 输出的头部不再含 `[warn] ... stage1.exe`；直接跑 `tests/bootstrap/test.py` 尾部 skip 文案为 `bootstrap/stage1 not found.` 且提示 macOS 仅支持 L2。期望值来源：`tools/bootstrap.py` 的 `_run_darwin`/`_run_linux`/`_run_l1_windows` 产物名。

## 验收

- [x] `tools/test.py` 与 `tests/bootstrap/test.py` 平台感知修正
- [x] 实跑验证：macOS 无 `[warn]`，skip 文案路径正确
- [x] 未改受控文档正文（无需 `--bump`）

## 实际改动 / 偏离项

- `tools/test.py`：stage1 名称按平台取 `stage1.exe`/`stage1`，`sys.platform == "darwin"` 不再打告警，文案用 `bootstrap/{stage1_name}`。
- `tests/bootstrap/test.py`：skip 文案改为实际相对路径（`bootstrap/stage1 not found.`），macOS 提示 L1 尚未支持。
- 验证：`python3 tools/test.py --compiler build/release/matumc -c bootstrap` → 10/10 PASS，头部无 `[warn]`；直接运行 `tests/bootstrap/test.py` 尾部 skip 文案正确（直跑因 PATH 缺 tatum 的 2 条失败与本次改动无关，经 `tools/test.py` 全绿）。
