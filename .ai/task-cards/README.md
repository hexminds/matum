# 任务卡目录

每张任务卡是**一次实现任务的授权边界**（模板见 `documents/process/task-card.md`）。

- 命名：`TC-<四位序号>-<slug>.md`，序号永不复用。
- 状态：`Draft → Confirmed → Done`（或 `Abandoned`）。
- 黄区及以上任务没有 `Confirmed` 卡片时不得写实现代码。
- 完成后在卡末补"实际改动 / 偏离项"，与会话交接记录互相印证，**不回删**。

| 卡片 | 标题 | 级别 | 状态 |
| --- | --- | --- | --- |
| TC-0001 | 移植 lucia 文档与治理框架 | L2 | Done |
| TC-0002 | 修复构建入口的两个安全缺陷（`-Clean` 白名单化、SDK 路径补齐） | L2 | Done |
| TC-0003 | 修通自举固定点验证（bootstrap 三处缺陷）并关闭 GAP-05 | L2 | Done |
