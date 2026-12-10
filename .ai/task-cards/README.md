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
| TC-0004 | 消除编译与测试链路的无超时挂起（BUG-009） | L2 | Done |
| TC-0005 | 为测试运行器超时保护补常驻回归用例 | L1 | Done |
| TC-0006 | stage1.exe 缺失时给出显式告警，避免总数变少被误判为回归 | L1 | Done |
| TC-0007 | 用 MSYS2 的 GNU as 校验 GAS 后端的生成物 | L1 | Done |
| TC-0008 | 修 `verify.ps1` 假绿：`build.ps1` 吞掉测试退出码 | L1 | Done |
| TC-0009 | 用 MSYS2 的 mingw64 GCC 重建 matumc 并跑全套件（第二编译器取证） | L1 | Done |
| TC-0010 | 修 BUG-011：大栈帧缺少探测，Windows 上随机 `0xC0000005` | L1 | Done |
| TC-0011 | limits 规模用例提升到 5000，关闭 G2「5000 符号 / 5000 字面量」 | L1 | Done |
| TC-0012 | 栈槽复用：按活跃区间分配临时值槽位，消除帧线性膨胀（RISK-16） | L1 | Done |
| TC-0013 | 诊断格式统一：`文件:行[:列]: error: 原因`（T-07，部分关闭 GAP-04） | L2 | Done |
| TC-0014 | 语义诊断带位置：ASTNode 加行号、irgen 传源路径（GAP-04 收尾） | L2 | Done |
| TC-0015 | 内联汇编改用 tatum 语法子集（T-14，ADR-0013） | L2 | Done |
| TC-0016 | 自举前端固定数组上限登记与超限显式终止（T-08） | L1 | Done |
| TC-0017 | 模块阶段诊断补行号，收口 G2「compile_error 全部带行号断言」 | L1 | Done |
| TC-0018 | S1 探针：matum 产出可启动 16 位 ROM，Bochs 里留下可比对证据 | L3 | Done |
| TC-0019 | S2 指令覆盖：宽度细分、ROM 只读全局数组/指针、算术与位运算全通，测试脚本迁 Python | L2 | Done |
| TC-0020 | S3a 可写 RAM 数据段：`DS/SS = 0x1000`、数据镜像启动拷贝、全局可写、ROM 校验和定稿 | L2 | Done |
| TC-0021 | S3b 跨段访问：`asm` 段超越与远立即数、调 VGA POST 装 IVT、Bochs 三向互证 | L2 | Done |
| TC-0022 | 未定义标识符在语义阶段报错（BUG-013），双前端同口径 | L2 | Draft |
| TC-0023 | 8086 ROM 目标的数据段预算守卫（ADR-0015 已知缺口） | L2 | Draft |
