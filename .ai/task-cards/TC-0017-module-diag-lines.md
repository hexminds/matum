---
card_id: TC-0017
title: 模块阶段诊断补行号，收口 G2 的「compile_error 全部带行号断言」
level: L1
status: Done
owner: funnyddq
created: 2026-11-17
related_fr: [FR-17, FR-18, NFR-05]
related_adr: []
related_task: [T-12]
---

# TC-0017 模块阶段诊断补行号，收口 G2

## 目标

Gate G2 有两条一直没勾：`compile_error` 用例全部带行号断言、诊断格式统一（`文件:行[:列]: error: 原因`）。实测审计发现 37 条 `compile_error` 断言里 **17 条**只匹配消息片段，而 `module.c` 的 19 处诊断**全部**传 `line = 0` —— 少了 `文件:行` 根本不是断言懒，是诊断本身没有位置。

本卡把模块阶段的诊断补上源位置，再把 17 条断言提到 `文件:行:`。

## 依据（原文引用）

- `03-requirements.md` G2 条目（`plan/roadmap.md` §4）：「`compile_error` 用例全部带行号断言」「诊断格式统一（文件:行: 原因）」。
- `06-low-level-design.md` §6 诊断契约：`<文件>:<行>[:<列>]: error: <原因>`。
- TC-0013（统一格式）、TC-0014（语义层补行号）已把 parser/irgen 这条路走通，模块阶段是剩下的缺口。

## 变更级别与理由

**L1**。不改诊断格式本身（TC-0013 已定），只给既有诊断补上它们本来就该有的位置；不改语言语义、IR、后端契约。AST 需要补一个「模块声明行」字段（同 TC-0014 的手法），这属实现细节。

## 允许改动的文件（白名单）

- `src/module.c`
- `src/ast.h`（新增 `module_line`）
- `src/parser.c`（填 `module_line`、填 `AST_IMPORT` 的行号）
- `src/main.c`（合并后的程序根带 `module_line`）
- `tests/modules/test.ps1`、`tests/libpath/test.ps1`、`tests/bootstrap/test.ps1`（断言收紧）
- `documents/06-low-level-design.md`（§6 诊断契约补模块阶段样例）
- `documents/plan/roadmap.md`（G2 勾选）
- `documents/plan/status.md`
- `.ai/task-cards/TC-0017-*.md`、`.ai/task-cards/README.md`

## 明确禁止

- 不得放宽任何既有断言；只允许收紧（加 `文件名:行:`）。
- 不得改诊断文案的措辞（除非文案本身有歧义，需在偏离项里写明）。
- 不得改模块合并语义、符号改名规则、导入解析顺序。
- 通用禁止项见 `AGENTS.md` 红区。

## 实现要点

1. `ast.h`：`ASTNode` 增 `int module_line`（仅 `AST_PROGRAM` 用；0 = 未知），parser 在解析 `module name;` 时填该 token 的行。
2. `module.c`：`resolve_type_symbol` / `resolve_value_symbol` 增 `int line` 形参；`rewrite_type_slot` / `rewrite_value_ref` 同样透传（14 个调用点传 `stmt->line` 或 `node->line`）。
3. 逐点补位置：
   - `cannot resolve import '%s'` → `stmt->line`
   - `circular import` → 触发它的那条 `import` 语句行（`load_module` 增 `int import_line` 形参）
   - `ambiguous import alias` / 私有符号 / 未知符号 / 歧义符号 / 未知类型 / 歧义类型 / 未知枚举变体 → 引用处的 `node->line`
   - `duplicate module name` / `module declaration must appear once` / `invalid module name` → `module_line`
4. 断言收紧：17 条补 `文件名:行:`（modules 8、bootstrap 8、libpath 1）。

## 测试计划（先于实现填写）

- 红阶段：把 17 条断言先改成带 `文件名:行:`，跑 `.\test.ps1 -Category modules,libpath,bootstrap` —— 期望当前实现失败（诊断里没有行号）。
- 绿阶段：实现后同命令全绿，再跑全量。
- 回归护栏：不加新用例（本卡只收紧既有断言）；`modules` 13 条、`libpath` 5 条、`bootstrap` 23 条的输出保持不变。

## 验收

- [x] 红阶段：17 条断言先红（记录命令与失败数）
- [x] 绿阶段：`.\test.ps1` 全绿（记录通过数）
- [x] `.\verify.ps1` 通过
- [x] `.\bootstrap.ps1 -NoClean` 固定点一致（改 `module.c` 不影响 `matumc.mtm`，预期不变）
- [x] G2 两条勾选，`roadmap` 记录
- [x] 受控文档已 `--bump`

## 实际改动 / 偏离项（完成后填写）

### 实际改动

| 文件 | 改动 |
| --- | --- |
| `src/ast.h` | `ASTNode` 增 `int module_line;`（仅 `AST_PROGRAM` 用，0 = 未声明） |
| `src/parser.c` | 解析 `module name;` 时填 `program->module_line = module_token->line`；`import` 分支保留 `import_token` 并填 `import_node->line` |
| `src/main.c` | 合并根程序时 `merged->module_line = ast->module_line;` |
| `src/module.c` | 40 处编辑：`resolve_type_symbol` / `resolve_value_symbol` 增 `int line` 形参；`rewrite_type_slot` / `rewrite_value_ref` 增 `line` 并透传；`load_module` 增 `int import_line`；14 个调用点传 `stmt->line` / `node->line` / `method->line`；14 处诊断由 `line = 0` 改为真实位置 |
| `tests/modules/test.ps1` | 8 条 `ExpectErrors` 收紧为 `文件名:行: error: 文案` |
| `tests/bootstrap/test.ps1` | `$TestCases` 8 条收紧为 `文件名:3:18: error: …`；stage1 段 `$errCases` 8 条收紧为 `<name>_s1.mtm:3: error: …` |
| `tests/libpath/test.ps1` | 1 条收紧为 `test_missing_lib.mtm:2: error: …` |

### 验证记录

| 阶段 | 命令 | 结果 |
| --- | --- | --- |
| 红 | `git stash push -- src/` 后用旧源码重建，再分套件跑 `.\test.ps1 -Category modules` / `libpath` / `bootstrap` | **modules 7/13（6 FAIL：`test_private_access`、`test_circular_import`、`test_export_conflict`、`test_duplicate_module_name`、`test_namespace_private`、`test_namespace_alias_conflict`）、libpath 4/5（`missing_library` FAIL）、bootstrap 23/23 未红** |
| 绿 | 恢复源码重建，同样三个套件 | **modules 13/13、libpath 5/5、bootstrap 23/23** |
| 全量 | `.\test.ps1 -NoReport` | **142 / 142 通过，15 套件，退出码 0** |
| 门禁 | `.\verify.ps1` | **`VERIFY OK`**；`check_docs` 0 error / 0 warning、`doc_version` 0 error（47 份）、`docs_site` 0 error |
| 固定点 | `.\bootstrap.ps1 -NoClean` | **通过**：`stage1.asm` = `stage2.asm` = `058009400DCCC2C0720AC4F21C93ABDA0F087544EB7F64F20C0E1685FB3F002CD`（1 458 236 字节），与 TC-0016 一致 |

### 偏离项

1. **`src/main.c` 加入白名单**（原卡未列）。合并根程序时 `module_line` 必须跟着走，否则「重复模块名」在主文件上仍然定位到第 0 行。
2. **循环导入改为在「发起导入的一侧」报告**，与卡里「`load_module` 增 `import_line` 形参」的写法不完全一致：只靠形参，`diag_error(canonical_path, …)` 会把行号挂到**被重新进入的文件**上——`cycle_a → cycle_b → cycle_a` 会报成 `cycle_a.mtm:<cycle_b 的行>`，文件与行号来自两个文件。改法是在 `load_module` 的导入循环里先 `find_module(imported_path)`，命中 `state == 1` 就当场用**本模块路径 + 本行行号**报错；`load_module` 内原有的同一检查保留为兜底。实际输出从 `cycle_a.mtm: error: circular import` 变为 `cycle_b.mtm:3: error: circular import`。
3. **审计口径修正：真正缺位置的是 7 条，不是 17 条**。红阶段 `bootstrap` 的 16 条断言（`$TestCases` 8 + stage1 段 8）一条都没红——它们**输出的诊断本来就带 `文件名:行:`**（字面量错误走 lexer，TC-0013 已补位置；stage1 侧同理），只是断言文本宽松。这 16 条仍按卡的目标收紧（收紧后仍全绿，等于补了防回归能力），但「补位置」的实际工作量只落在 `module.c` 这条路上，与 `bootstrap` 无关。审计时把「断言没带行号」当成「诊断没带位置」，是这次要记住的教训。
4. 断言收紧的**行数**是 25 条而不是 17 条：`bootstrap` 的 stage1 段用的是 `Expect =`（不是 `ExpectErrors`），原有的 grep 审计没数到它。

### 遗留

- 程序级错误仍然只有 `error: <原因>`（配置/命令行/库搜索路径），这些确实没有源文件可指；已在 `06-low-level-design.md` §6 写明。
- `bootstrap/bootstrap_test` 用例内部链式启动编译，本轮未复现 60 s 超时（见 `status.md` §5「单次全量的稳定性」）。
