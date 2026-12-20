---
title: ADR-0018 Package 清单格式与零依赖解析边界
adr_id: ADR-0018
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-11
source_of_truth: false
---

# ADR-0018 Package 清单格式与零依赖解析边界

## 状态

**Accepted（2026-12-11，funnyddq 批准 L3）**。本 ADR 冻结 T-16 ① 切片的清单格式与解析边界，据此可开实现卡；
D4 非目标所列能力仍需另开 ADR。批准的是格式契约，不是依赖解析的完整实现。

本 ADR 是 ADR-0016（四层模型，L3 Accepted）T-16 ① 切片的**前置设计冻结**：只定 `matum.toml` / `matum.lock`
的最小格式与解析器边界，不实现依赖解析、Registry、Git、Workspace 或版本求解。ADR-0016 D2 的其余内容仍为目标态。

## 背景与问题

ADR-0016 D2 把「Package 身份 / SemVer 约束 / Registry·Git·Local Path 三类依赖 / 锁文件固定校验和 / Workspace」
一并写入目标模型，但这些能力互相耦合：没有冻结的清单字段集，就无法定义锁文件；没有锁文件，就无法谈可复现解析；
而 C5（零第三方依赖，P-06 / ADR-0002）要求 TOML 解析必须由编译器本体自写，C2（自举前端不支持 module/import）
又要求新语法进入双前端时的边界先行明确。若直接写实现卡，范围会不受控地扩展到整个包管理器。

因此先把「清单长什么样、解析器支持到哪、明确拒绝什么」冻结成 L2/L3 契约，后续实现卡逐项落地。

## 决策

**一句话**：`matum.toml` 采用受限 TOML 子集（仅项目段与最小字段），由 C 前端自写解析器读入；`matum.lock`
采用规范化文本格式固定解析结果与校验和；**本 ADR 只授权「格式 + 解析边界」**，不授权依赖获取、版本求解、
Registry/Git 访问、Workspace 构建或任何新语法进入 `matumc.mtm` 自举前端。

### D1 `matum.toml` 最小字段集

顶层 `[package]` 段，字段名与类型冻结如下（未列字段一律视为未知字段并报错）：

| 字段 | 类型 | 必填 | 语义 |
| --- | --- | --- | --- |
| `name` | 字符串 | 是 | Package 名，规则沿用现有模块名校验（字母/数字/`-`/`_`，不以数字开头） |
| `id` | 字符串 | 是 | 稳定唯一 ID，格式 `owner.name`，`owner` 与 `name` 同规则 |
| `version` | 字符串 | 是 | Semantic Versioning `MAJOR.MINOR.PATCH`，可选 `-prerelease`；不接受范围表达式 |
| `dependencies` | 表（内联表） | 否 | `alias = "spec"`，`alias` 同标识符规则；`spec` 语法本 ADR 不冻结（留给依赖解析 ADR） |

明确拒绝：数组、多行字符串、日期/时间、浮点、布尔、嵌套表、`[[array of tables]]`、注释以外的裸值。
理由：这些类型的最小实现仍需完整的 TOML 词法/值系统，与本切片「单例编译、无依赖获取」的目标无关（C5）。

### D2 解析器边界（C5 / C2）

- 解析器置于 C 前端编译单元，只处理 `matum.toml` 与 `matum.lock` 两个固定文件名；不提供通用 TOML 库。
- 词法只识别：节标题 `[package]`、`key = value`、双引号字符串、`#` 行注释、空白与换行。
- 诊断沿用统一出口（`文件:行[:列]: error:`），未知字段、非法值、重复字段、缺必填字段均为编译期错误。
- **自举前端 `matumc.mtm` 不解析清单**：清单是编译驱动层输入，不进入 `.mtm` 源码语法，故不触及 I-12 双前端；
  固定点（I-05）不受本切片影响。若将来清单要参与自举链，须另开 ADR。

### D3 `matum.lock` 最小格式

锁文件由后续实现卡生成，本 ADR 只冻结形状：

```
version = 1
[[package]]                # 本 ADR 不接受 [[...]] 于 matum.toml，但 lock 采用独立格式
name = "owner.name"
version = "1.2.3"
source = "local:<path>"    # source 取值域留给依赖解析 ADR
checksum = "sha256:<hex>"
```

`[[package]]` 仅用于 lock，不复用 `matum.toml` 解析器（两个格式各自独立，避免通用化压力）。
校验和算法固定 SHA-256；未解析出校验和的依赖不得写入锁文件。

### D4 非目标（本 ADR 明确不授权）

- 依赖获取：Registry / Git / Local Path 的解析与拉取（ADR-0016 D2 其余部分，另开卡 + ADR）。
- 版本求解与 SemVer 范围比较：本 ADR 只冻结 `version` 字段的书写格式。
- Workspace、构建配置、发布信息：字段未纳入最小集，后续需要时另开 ADR 增补。
- 稳定二进制模块 ABI、自研链接器、目标文件写入（ADR-0016 D3 边界，不解禁）。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A 受限子集 + 自写解析（本 ADR） | 契合 C5 零依赖；边界小、可证伪；双前端不受影响 | TOML 兼容性有限，后续扩展需改解析器 | **采纳** |
| B 引入现成 TOML 库 | 完整兼容 TOML | 违反 C5 零第三方依赖（P-06 / ADR-0002） | 否决 |
| C 用 JSON 代替 TOML | 可用现有 `jsonc.mtm` 能力 | 与 ADR-0016 D1 冻结的 `matum.toml` 文件名/格式冲突 | 否决 |
| D 一次性授权整个 D2（含 Registry/Git/Workspace） | 减少 ADR 数量 | 范围不可控；C5/C2 风险集中爆发，无法逐卡验收 | 否决 |

## 负面后果

1. 受限 TOML 子集不是完整 TOML，用户写数组/嵌套表会得到明确的未知字段/非法值错误，需文档说明。
2. `matum.lock` 与 `matum.toml` 采用两套独立解析器，存在格式漂移风险；缓解：两者字段各自冻结、互不复用。
3. 本 ADR 之后仍需至少一张「依赖解析」ADR 与多张实现卡，才能兑现 ADR-0016 D2 的完整目标。

## 不变量检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 三阶段边界 | 否 | 清单在编译驱动层读入，不进入 lexer/parser/IR 管线 |
| I-04 不自研汇编/链接 | 否 | 链接仍用 host `link.exe` |
| I-05 固定点逐字节相同 | 否 | 自举前端不解析清单，stage1/stage2 不受影响 |
| I-07 文档与实现一致 | 是（需保证） | 本 ADR 只是 Proposed，批准且实现落地前，文档仍标目标态 |
| I-09 零第三方依赖 | 是（需保证） | C5：自写解析器，不引入 TOML 库（方案 B 已否决） |
| I-10 契约变更先有 Accepted ADR | 是 | 本 ADR 即授权记录；批准前不得写实现 |
| I-12 双前端一致 | 否 | 清单不进入 `.mtm` 语法，自举前端不参与 |

## 复审触发条件

1. 实现卡发现最小字段集不足以支撑单例编译（例如 `dependencies` 必须带版本范围才能表达本地路径）。
2. 自写 TOML 解析器需要引入第三方依赖，或代码量超出单张 L2 卡的验收范围。
3. `matum.lock` 格式与 `matum.toml` 出现语义冲突，无法各自独立演化。

## 变更记录

| 版本 | 日期 | 变更 |
| --- | --- | --- |
| 0.1 | 2026-12-11 | 初稿：冻结 `matum.toml` 最小字段集、受限 TOML 解析边界、`matum.lock` 形状与非目标；状态 Proposed。 |
| 0.1 | 2026-12-11 | funnyddq 批准 L3，状态转 Accepted。版本保持 0.1（新文档首次提交前不 bump）。 |
