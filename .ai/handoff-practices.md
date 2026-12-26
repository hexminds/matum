# Matum 跨 AI 接手排障速查索引（handoff-practices）

> 本文件是「症状 → 判据 → 权威出处」的排障索引，**不是事实源**。
> 每轮会话学到可复用的坑时，先补这里，再写 `.ai/sessions/` 交接记录。

| 症状 | 根因与判据 | 处理方式与权威出处 |
| --- | --- | --- |
| 冷终端下 `cmake` / `cl.exe` / `tatum` 找不到，或 CMake 误选了 `clang` | 未走 `tools/build.py`，手工跑裸 `cmake` 缺少 `Launch-VsDevShell.ps1` 环境 | 一律使用 `python tools/build.py` / `python tools/verify.py`，先跑 `python tools/doctor.py` 定位；详见 `docs/09-operations.md`、`docs/process/environment-reproducibility.md` |
| `doctor.py` 报 `[WARN] tatum_coff64_long_names` | 兄弟仓 `../tatum/build/release/bin/tatum.exe` 为旧版二进制，缺少 COFF64 长符号修复 | 在 `tatum` 仓重编 release，或临时通过 `.matum.local.json` 指向 `../tatum/build/debug/bin/tatum.exe` |
| 迭代阶段反复跑全量测试导致耗时过长 | 未按四档分层策略选择验证入口 | TDD 迭代用 `python tools/verify.py --category <suite>` 或 `--fast`，单卡收口跑一次 `python tools/verify.py`（改 L2 时跑 `--bootstrap`）；见 `docs/process/dev-test-playbook.md` |
| 改动 `compiler/src/*.mtm` 后 C11 全绿但 L2 固定点或复验失败 | 常见问题：① `diag` 存了临时源缓冲指针；② 共享表新增枚举值未全仓 `grep` 过滤；③ 跨模块模板表未加可见性谓词 | 遵循 `AGENTS.md` §4 L2 护栏与 `docs/06-low-level-design.md` §12，收口必跑 `python tools/verify.py --bootstrap` |
| 用多路并发跑 L2 编译器测试偶发 `系统找不到指定的路径` | `l2_stage3.exe` 临时文件路径未按进程 PID 隔离（`BUG-067`） | L2 复验使用 `-j 1`（`tools/verify.py --bootstrap` 已默认串行跑 L2 复验） |
| `pre-commit` 报 `.ai/*/INDEX.md` 不一致 | 新增/修改了 `.ai/sessions/` 或 `.ai/task-cards/` 后未重生成索引 | 执行 `python tools/gen_ai_index.py` 后重新暂存 |
| `pre-commit` 报 `doc_version` 错误 | 改动受控文档正文未将 `version` `+0.1`，或单次提交连升两级 | 按 `docs/process/document-versioning.md` 调整 `version`（可用 `python tools/doc_version.py --bump <files>`） |
| 遇到跨仓依赖问题（如 `tatum` 汇编/链接缺陷或 `atalanta` 需求） | 严禁直接修改本仓之外的文件（红线 11） | 只读核查后，在对方 `.ai/inbox/` 新建五段式交接单（事实 → 依据 → 请求事项 → 验收建议 → 回执方式） |
