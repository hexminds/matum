# 任务卡目录

每张任务卡是**一次实现任务的授权边界**（模板见 `docs/process/task-card.md`）。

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
| TC-0022 | 未定义标识符在语义阶段报错（BUG-013），双前端同口径 | L2 | Done |
| TC-0023 | 8086 ROM 目标的数据段预算守卫（ADR-0015 已知缺口） | L2 | Done |
| TC-0024 | 词法层新增 `TOK_SCOPE`（`::`），双冒号优先于单冒号 | L2 | Done |
| TC-0025 | C 前端支持 `::` 静态限定链与 `.` 成员链，兼容期给迁移提示 | L2 | Done |
| TC-0026 | 自举前端同步支持 `::` 词法与解析，双前端同口径并复验固定点 | L2 | Done |
| TC-0027 | 存量源码迁移 `::` 限定名（枚举变体与别名限定），不动 module 名 | L2 | Done |
| TC-0028 | 兼容期收口：旧 `.` 限定名升为错误，目标态文档转正 | L2 | Done |
| TC-0029 | T-16 ①a：`matum.toml` 受限清单解析与 `--manifest` CLI 入口 | L2 | Done |
| TC-0030 | T-16 ①b：`matum.lock` v1 解析与 `--lock` CLI 入口 | L2 | Done |
| TC-0031 | T-16 ①c：依赖 spec 语法校验与 `--check-specs` 入口 | L2 | Done |
| TC-0032 | T-16 ①d：Package 源树摘要计算与 `--checksum` 入口 | L2 | Done |
| TC-0033 | T-16 ①e：清单与锁一致性校验与 `--verify-lock` 入口 | L2 | Done |
| TC-0129 | Linux C11 前端生成 x64-freestanding ELF64 目标 | L3 | Done |
| TC-0130 | Linux L1/L2 自举默认使用 Tatum 原生语法 | L2 | Done |
| TC-0131 | Result 推广 S4：core 层迁移与错误码枚举化 | L3 | Done |
| TC-0132 | T-16 ④：三层标准库命名空间分离（core/alloc/std） | L2 | Open |
| TC-0141 | `--update-lock` 锁写入与 `--locked` / `--frozen` 只读构建开关 | L2 | Confirmed |
| TC-0142 | Phase 1 SemVer 规范正确性与 ADR-0042 D8 候选诊断（SL-01～SL-04） | L2 | Done |
| TC-0143 | Phase 2 求解器与锁写入稳健性（SL-05～SL-07） | L2 | Done |
| TC-0144 | Phase 3 边界与持久化硬化（SL-09～SL-12） | L2 | Done |
| TC-0145 | 修复 BUG-046 depclosure/resolve 版本串静默截断 | L2 | Done |
| TC-0146 | 收口 BUG-046 同源截断点（depclosure/resolve/fetch 标识、源键与路径） | L2 | Done |
| TC-0147 | 修复 BUG-047：main.c 的 registry 根来源与配置读取改为检长诊断 | L2 | Done |
| TC-0148 | 修复 BUG-048：main.c 的库路径、配置路径与锁/运行时路径改为检长诊断 | L2 | Done |
| TC-0149 | 修复 BUG-049：main.c 构建产物输出路径与派生默认名改为检长诊断 | L2 | Done |
| TC-0150 | 修复 BUG-050：平台层默认产物名与内部路径拼接改为检长诊断 | L2 | Done |
| TC-0151 | 方案 A：main.c 的 OS 路径失败点追加 Windows MAX_PATH 提示（BUG-051） | L2 | Done |
| TC-0152 | T1a：core.memory 零堆 UTF-8 原语集（标量负载部分） | L2 | Done |
| TC-0153 | T0 ①：聚合负载（构造复制、match 绑定/聚合臂结果、? 传播） | L2 | Done |
| TC-0154 | T1b：core.memory 落地零堆 str_slice_checked | L2 | Done |
| TC-0155 | T2：CStr 双向转换 API 与 alloc 层 CString | L2 | Done |
| TC-0156 | 修复 BUG-056：C11 跨模块预注册导入结构体（泛型类型实参） | L2 | Done |
| TC-0157 | 修复 BUG-054：C11 带负载枚举按值作函数参数丢负载 | L2 | Done |
| TC-0158 | 修复 BUG-055：L2 expr_type_tag 对 dereference 误判为指针类型 | L2 | Done |
| TC-0159 | 修复 BUG-057：L2 带负载枚举按值实参物化与按值参数整块复制缺口 | L2 | Done |
| TC-0160 | T0②：core 层 Option(T) 与泛型 Slice(T) 共存落地及 L2 嵌套泛型类型实参 | L2 | Done |
| TC-0161 | T0③：#[packed] / #[align(N)] 与裸 struct 默认布局统一，批准 ADR-0047 | L2 | Done |
| TC-0162 | 落地 `extern let` 外部数据符号声明（ADR-0047 S1+S4 双前端同卡） | L2 | Done |
| TC-0163 | 修复 BUG-065：L2 结构体字段注册与共享字段/名字池固定上限改按需扩容 | L2 | Done |
| TC-0165 | 修复 BUG-066：L2 expr_agg_ref 未识别模块限定枚举变体常量 | L2 | Confirmed |

## T-16 分隔符切片依赖顺序

`TC-0024 → TC-0025 → TC-0026 → TC-0027 → TC-0028`（严格串行，前一卡 Done 才开下一卡）。
TC-0026 是自举前端闸门：在它 Done 前，宿主前端不得单独切换语法（ADR-0017 D4 / I-12）。
TC-0025 只加 `::` 解析并保留旧写法的完整行为（仅追加 stderr 提示，退出码/产物/固定点不变），属双写法并存而非切换，不违反该闸门。
TC-0026 已 Done（2026-12-11）：自举前端加 `TOK_SCOPE` 词法 + struct 字段链过渡解析，固定点 `C441531D…0494F` 复验通过；卡的「别名/枚举语义用例」因自举前端只有 struct 子集无承载对象，经用户决策记为卡偏离项，闸门按过渡态口径通过。
TC-0028 的兼容退出条件已冻结：存量扫描剩余 0 且 TC-0027 全绿后，旧写法由提示升为错误。
TC-0027 已 Done（2026-12-11）：14 文件 103 行迁移完成，静态扫描残留 111→0，全量 167/167；固定点 `C441531D…0494F` 未变。兼容退出条件首项（扫描剩余 0）已满足，TC-0028 可开。
TC-0028 已 Done（2026-12-11）：旧 `m.name` 升为 error，全量 169/169、固定点未变；8 份受控文档转正，**T-16 ③ 分隔符规则收口**。T-16 ①②④（Package / Module 多文件 / 标准库命名空间）仍需另开卡与 ADR；ADR-0016 D1.3 已标注关闭。
TC-0029 已 Done（2026-12-11）：`--manifest <file>` + `src/manifest.c` 受限 TOML 解析落地，新增 `manifest` 套件 15 条，全量 184/184、固定点 `C441531D…0494F` 未变；本卡只做「清单读入与校验」，依赖获取/版本求解/锁文件/Workspace 仍属 ADR-0018 D4 非目标。
TC-0030 已 Done（2026-12-11）：`--lock <file>` + `src/lockfile.c` 只读解析 `matum.lock` v1（四字段顺序、排序、source 三型、checksum 格式），新增 `lockfile` 套件 17 条，全量 201/201、固定点未变。**只读不获取**：不算校验和、不写锁、不求解版本（ADR-0019 D5）；依赖获取仍待新 ADR。
TC-0031 已 Done（2026-12-11）：`src/depspec.c` + `--check-specs`（须配 `--manifest`）落地 ADR-0019 D1 三 scheme 语法校验，新增 `depspec` 套件 24 条（红 0/24 → 绿 24/24），全量 225/225、固定点 `C441531D…0494F` 未变。**两阶段边界保持**：`manifest_parse` 仍把 spec 当字符串，只有显式 `--check-specs` 才校验；依赖获取/版本求解/摘要计算仍未实现。
TC-0032 已 Done（2026-12-11）：`src/sha256.c`（自写 FIPS 180-4）+ `src/checksum.c` + `--checksum <dir>` 落地 ADR-0019 D3 源树摘要，新增 `checksum` 套件 6 条（红 0/6 → 绿 6/6），全量 231/231、固定点未变。**纯本地**：不联网、不读写锁、不做锁比对；期望摘要由 Python `hashlib` 独立算出后写死。
TC-0033 已 Done（2026-12-11）：`src/depverify.c` + `--verify-lock`（须配 `--manifest`）落地 ADR-0019 D4 四类判定（缺条目/多余条目/版本不符/同 source 歧义），新增 `depverify` 套件 9 条（红 0/9 → 绿 9/9），全量 240/240、固定点未变。匹配键是归一化 source 串而非别名/包 ID。**T-16 ① 只读部分由此闭环**；依赖获取与版本求解仍需新 ADR。
TC-0034 已 Done（2026-12-11）：`src/fetch.c` + `--fetch`（须配 `--manifest`）落地 ADR-0020 D1 的 `path:` 分支——原地引用不复制、复算源树摘要、按 D3 与锁比对（`lock=ok|missing|none`）；`registry:`/`git:` 显式报未实现。新增 `fetch` 套件 10 条（红 0/10 → 绿 10/10），全量 250/250、固定点 `C441531D…0494F` 未变。**缓存骨架（`<key>`/`SOURCE`/`tmp→rename`）不在本卡**：`path:` 不复制，硬塞即无测试的死代码，随 registry 卡落地（卡偏离项 1）。
