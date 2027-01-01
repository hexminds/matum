---
card_id: TC-0173
title: 修复 BUG-070：C11 manifest 多单元包下跨单元的 #[panic_handler] 对其它单元不可见
level: L1
status: Done
owner: funnyddq
created: 2026-12-27
related_fr: [FR-19]
related_adr: [ADR-0051]
related_bug: [BUG-070]
---

# TC-0173 修复 BUG-070：跨单元的 `#[panic_handler]` 对其它单元不可见

## 目标

让 C11 前端在 manifest 多单元包（`[[module]]`）里也能找到定义在**非入口单元**的 `#[panic_handler]`：
入口单元调用 `panic(msg)` 时应执行该处理器并以退出码 101 终止，而不是静默回落到 hosted 默认行为。
L2 前端已经正确（它从依赖单元的源文件收集符号），本卡只需让 C11 对齐，并补一条双前端 `run` 正例。

## 依据（原文引用）

- FR-19 验收标准：「`panic/` 覆盖 hosted 默认行为（stderr 文案与退出码 101）、用户处理器优先与跨模块处理器（C11 与 L2 双前端）」
- ADR-0051 决策 2：「处理器可定义在任意模块，但**全程序至多一个**；」
- ADR-0051 决策 3：「hosted 下用户提供的处理器**优先于**默认行为。」
- `.ai/bug-log.md` BUG-070：现象、实验与判定。
- `src/module.c` `clone_extern_from_func`：为其它单元可见函数生成 extern 签名声明时，只拷贝 `is_must_use` 与结构体名。
- `src/ir/irgen.c` `resolve_panic_handler`：按函数符号的 `is_panic_handler` 解析处理器，并校验 `is_unsafe` 与签名。

## 变更级别与理由

**L1**：单文件实现改动（`src/module.c`），不改语言语法、AST / IR 契约、CLI 与不变量；补的是 ADR-0051 已定契约
在一条编译路径上的缺失。L2 前端无需改动；新增用例须双前端通过。

## 加载的上下文

- [x] AGENTS.md、`.ai/bug-log.md`（BUG-070）、`docs/plan/status.md`
- [x] `docs/adr/0051-panic-and-panic-handler.md`（决策 2、决策 3）
- [x] `src/module.c`（`clone_extern_from_func` 与包构建单元里对它的调用点）
- [x] `src/ir/irgen.c`（`resolve_panic_handler`、`lower_panic`、`is_unsafe` 的全部读取点）
- [x] `src/ast.c`、`src/ast.h`（`ast_new_extern_decl` 不设置 `is_unsafe`；解析器在 `src/parser.c` 对 extern 签名另行赋值）
- [x] `tests/panic/panic_xmod_lib.mtm`、`tests/panic/test.ps1`（处理器写法与用例表）
- [x] `tests/multimod/pkg_ok/`、`tests/multimod/test.ps1`、`tests/manifest/test.ps1`（manifest 包的组织与运行器写法）
- [x] `src/main.c`、`tests/multimod/test.ps1`（开卡时写下的假设「`--manifest` 模式下位置参数被忽略」经复核**不成立**：`--manifest` 与位置参数并存时驱动只校验清单，仍按单文件流程编译那个位置参数；只有不带位置参数才构建包。`tests/multimod` 的 `pkg_ok` 因此走自定义检查）

## 设计方案（五要素，编码前必填）

1. **改动点与文件**：
   - `src/module.c`：`clone_extern_from_func` 增拷 `is_panic_handler` 与 `is_unsafe`。
   - `tests/panic/pkg_handler/`（新增）：`matum.toml`、`hlib.mtm`（定义处理器）、`app.mtm`（入口，调用 `panic`）。
   - `tests/panic/test.ps1`：新增 1 条运行器原生 `run` 用例 `panic/pkg_handler`。
   - `.ai/bug-log.md`（BUG-070 → `Fixed`）、`docs/plan/status.md`、`docs/07-traceability.md`、
     `docs/plan/next-phase-plan.md`（各 +0.1）、`.ai/task-cards/TC-0173-*.md`、`.ai/task-cards/INDEX.md`、
     `.ai/sessions/**`、`docs/site/`。
2. **技术取向**：extern 克隆应忠实镜像定义的属性。只补 `is_panic_handler` 不够——导入单元里
   `resolve_panic_handler` 会对这个克隆做 `is_unsafe` 校验，而 `ast_new_extern_decl` 不设置该位，
   会误报 `'#[panic_handler]' function must be declared 'unsafe function'`，所以两个标志一起拷。
   `is_unsafe` 的读取点已全仓核对：调用点只对内建做 `unsafe_depth` 校验，用户函数的 `is_unsafe`
   只在被降级的函数体上生效，给 extern 克隆补该位不会新增跨单元调用诊断。
3. **兼容性与影响面**：只影响 manifest 多单元包里「处理器在非入口单元」这一条路径。单文件 `import`
   （库模块被内联进入口单元）、同单元处理器、原型与定义分写的归并都不变。`.mtmi` 文本取自原始定义
   而非克隆，输出不变。受影响的包在运行期从默认行为变为调用处理器，属修复预期。
4. **被否决方案与理由**：
   - **否决 A：只拷 `is_panic_handler`，并让 `resolve_panic_handler` 跳过 extern 克隆的校验**。理由：
     克隆丢失了定义的属性，校验逻辑要额外引入「生成节点」特判（`is_extern_decl == 2`），把包构建的
     内部表示带进语义阶段；直接拷标志更简单，也不产生特判。
   - **否决 B：让包构建把处理器的函数体内联进入口单元**。理由：违背多单元分别编译的设计，且只为一个属性开特例。
5. **验证方式与期望值来源**：
   - TDD 红：`python tools/test.py -c panic`，新增用例在 C11 下失败（实际输出为入口的 `go` 与 stderr
     `panic: pkg`，退出码 101，即回落到默认行为）；同一命令加 `--compiler bootstrap/l2_stage3.exe`
     在 L2 下通过。失败形态取自 BUG-070 记录的实验。
   - 绿：改后双前端全绿；`python tools/verify.py --bootstrap` 全绿。
   - 期望值来源：ADR-0051 决策 2（任意模块）与决策 3（hosted 下用户处理器优先）；退出码 101 取自决策 3。

## 测试计划（先于实现填写）

| 用例 | 类型 | 期望 |
| --- | --- | --- |
| `panic/pkg_handler`：自定义检查，`--manifest tests/panic/pkg_handler/matum.toml -o <工作目录>/panic_pkg_handler.exe`，**不带位置参数**；编译后运行 | 自定义 `run` | 退出码 101；输出 `go`、`handler:`、`pkg` |

- 处理器以 `export unsafe function` 暴露（与 `tests/panic/panic_xmod_lib.mtm` 同写法），入口模块 `deps` 依赖它；
  包内输出一律用 `println`。
- 不能用运行器原生 `run` 用例：原生用例必带位置参数，而 `--manifest` 与位置参数并存时驱动只校验清单、
  仍按单文件流程编译位置参数（红阶段首版即因此失效，见「实际改动 / 偏离项」）。
- 红阶段命令与预期失败：见设计方案第 5 点。绿阶段命令：同上两条命令全绿。

## 允许改动的文件（白名单）

- `src/module.c`
- `tests/panic/**`
- `docs/plan/status.md`、`docs/07-traceability.md`、`docs/plan/next-phase-plan.md`（各 +0.1）
- `.ai/bug-log.md`、`.ai/task-cards/TC-0173-*.md`、`.ai/task-cards/INDEX.md`、`.ai/sessions/**`、`docs/site/`

## 明确禁止

- 不改 L2 前端（`compiler/src/**`）：L2 行为已正确，改动只会引入固定点漂移。
- 不改 ADR-0051 的决策，不改 IR 指令集与调用约定。
- 不弱化既有测试断言、不跳过门禁、不执行 `git add/commit/push`（除非用户另行授权）。

## 验收标准

- [x] 红阶段：新增用例在 C11 下失败、在 L2 下通过。首版用运行器原生 `run` 用例失效（两端都 FAIL 且 exit=0，
  见「实际改动 / 偏离项」）；改为自定义检查后有效：C11 **15/16**（`panic/pkg_handler` FAIL）、L2 **15/15**。
- [x] 绿阶段：`python tools/test.py -c panic` C11 **16/16**、`--compiler bootstrap/l2_stage3.exe` L2 **15/15**。
- [x] `python tools/verify.py --bootstrap` 通过（`VERIFY OK`；C11 全量 747/747，L2 全量 558/558，固定点一致）。
- [x] `python tools/gen_ai_index.py` 已更新索引。
- [x] 受控文档已 `--bump` 且本卡只升一轮（`docs/07-traceability.md` 0.87 → 0.88、
  `docs/plan/status.md` 0.161 → 0.162、`docs/plan/next-phase-plan.md` 0.8 → 0.9）。
- [x] `.ai/bug-log.md` BUG-070 置 `Fixed` 并附实测证据。
- [ ] 提示音：done / attention

## 需要同步的文档

- [x] `docs/07-traceability.md` FR-19 行（新增 `pkg_handler` 与 TC-0173 注记）、FR-30 行（BUG-070 未修 → 已修复）
- [x] `docs/plan/status.md`（本轮 bump，含门禁数字）
- [x] `docs/plan/next-phase-plan.md` §2.2 的遗留注记与 §2.1 的 `Open` 计数

## 实际改动 / 偏离项（完成后填写）

- **改动文件**：`src/module.c`（`clone_extern_from_func` 补拷 `is_panic_handler` 与 `is_unsafe`，+6 行）、
  `tests/panic/pkg_handler/`（`matum.toml`、`hlib.mtm`、`app.mtm`，新增）、`tests/panic/test.ps1`
  （新增自定义检查 #16）、`.ai/bug-log.md`（BUG-070 → `Fixed` + 汇总表）、`docs/07-traceability.md` 0.87 → 0.88、
  `docs/plan/status.md` 0.161 → 0.162、`docs/plan/next-phase-plan.md` 0.8 → 0.9、
  `.ai/task-cards/TC-0173-*.md`、`.ai/handoff-practices.md`（+1 行）、`.ai/sessions/SESSION-20261227-01.md`、
  `.ai/task-cards/INDEX.md`、`docs/site/`。白名单内未动：其余全部。
- **红阶段证据**：`python tools/test.py -c panic` → C11 **15/16**，`panic/pkg_handler` FAIL
  （编译退出 0、运行输出 `go` / `panic: pkg`、退出码 101，即回落到 hosted 默认行为）；
  `python tools/test.py -c panic --compiler bootstrap/l2_stage3.exe` → L2 **15/15**（新检查通过）。
- **绿阶段证据**：改后 C11 **16/16**、L2 **15/15**；`python tools/verify.py --bootstrap` 退出码 0、`VERIFY OK`
  （C11 全量 **747/747 PASS, 0 Failed**，Wall 87.0s；L2 12 模块二进制固定点一致；L2 全量 **558/558 PASS, 0 Failed**，
  Wall 78.1s）；`python tools/format.py --check src/module.c` 通过。
- **偏离项**：
  - 用例形态与「测试计划」原稿不同（原稿已同步改写）：原计划用运行器原生 `run` 用例 + `File` 指向
    `tests/manifest/empty.mtm`，红阶段首版两端都 FAIL 且 exit=0——实测发现 `--manifest` 与位置参数并存时
    驱动只校验清单、仍按单文件流程编译那个位置参数（开卡时写下的「位置参数被忽略」假设不成立）。
    改为自定义检查（不带位置参数编译包后运行），红阶段随之有效。该行为与已记入
    `.ai/handoff-practices.md` 的排障要点一致。
  - `.ai/handoff-practices.md` 不在本卡白名单，按其文件头与 AGENTS §13 追加 1 行，特此声明。
- **未解决 / 剩余风险**：无新增。修复不改变 L2 行为与任何产物路径；L2 编译器二进制未变（固定点数字见上）。
- **提示音**：`done`。
