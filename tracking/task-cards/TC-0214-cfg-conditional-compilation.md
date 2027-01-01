---
card_id: TC-0214
title: 落地条件编译属性 #[cfg]（顶层声明与导入的编译期静态剔除，双前端同步）
level: L3
status: Done
owner: funnyddq
created: 2026-12-29
related_fr: [FR-37]
related_adr: [ADR-0056]
related_task: [T-23]
---

# TC-0214 落地条件编译属性 `#[cfg]`（顶层声明与导入的编译期静态剔除）

> 本卡已由用户确认并完成（`status: Done`）：ADR-0056 `Accepted`、用户已批准 L3 立项，五要素与迁移方案已写就；C11 与 L2 双前端实现、`tests/cfg/` 45 用例与文档同步均已落地，实测记录见下方「实际改动 / 偏离项」与「验收」。

## 目标

在 C11 宿主前端（`src/`）与 L2 自举前端（`compiler/src/`）同步落地 `#[cfg(<predicate>)]` v1：顶层声明与 `import`/`use` 前的封闭谓词静态求值、未激活项在调用 `parse_*` 前的完整 token 区间跳过（零符号表/AST/模块合并副作用）、双前端逐字一致诊断与目标快照注入，新增 `tests/cfg/` 套件覆盖正/边/负三路径与 `x64-freestanding`/`8086-rom` 目标。本卡只建机制与独立探针，不迁移 `compiler/src` 业务代码、不改 `src/lib/` 预置库与既有测试夹具。

## 依据（原文引用）

- `FR-37` 验收标准（逐字摘自 `03-requirements.md`）：
  「`#[cfg(<predicate>)]` 在 v1 仅允许修饰顶层函数定义与声明（含 `extern`/`extern "<abi>"`/`unsafe`）、全局 `let` 与 `extern let`、`import`/`use`、`struct`/`class`/`enum`/`type`/`trait`（可带既有可见性与属性修饰），不支持 `module` 语句、语句级、表达式级、字段或方法级挂载；谓词支持 `target_os` 取 `"windows"`、`"linux"`、`"darwin"`、`"uefi"`、`"none"` 与 `target_arch` 取 `"x86_64"`、`"x86"` 的字符串键值对，裸谓词 `freestanding`，以及 `all(...)`/`any(...)`（1..n 个参数，禁空括号与尾逗号）和 `not(...)`（恰 1 个参数）的嵌套组合；同一项多个 `#[cfg]` 按逻辑与处理。未激活项在顶层连续属性块预扫描求值后、调用任何 `parse_*` 函数前按括号配平跳过完整 token 区间，不注册 struct/enum 等全局类型、不产生 AST 节点、不进入 `module.c` 合并与 `.mtmi` 导出、不加载未激活 `import` 的文件路径；同一目标下不同 `#[cfg]` 分支可声明同名 `struct` 或同名函数；被激活代码引用被裁掉的符号时按现有规则报未定义符号。未激活项内部不做语法与类型检查，但词法及圆/方/花括号配平必须合法，扫描至 EOF 未闭合或多出闭合括号须报错。cfg 谓词自身的未知键、未知值、非法算子参数或括号结构、裸 `#[cfg]` 以及挂载位置非法必须报错，错误文案与 ADR-0056 §5 表逐字一致，`compile_error` 断言文件名、行号与文案片段。C11 目标快照由 `src/platform/` 提供目标 OS 查询并结合驱动目标参数组装、在解析前注入 parser，parser 内不出现平台预处理宏。不含 `#[cfg]` 的既有程序 `-S` 汇编输出与改动前逐字节一致，`python tools/verify.py --bootstrap` 全绿且 L2 Stage2==Stage3 固定点自洽并登记新 SHA-256。**当前状态：未实现**（ADR-0056 于 2026-12-29 获用户批准转 `Accepted`，实施见任务卡 `TC-0214` / 路线图 `T-23`）」
- 设计章节：`docs/06-low-level-design.md` §1.3、§6 `cfg` 诊断行（均已标未实现）；`ADR-0056` 决策 1–8 为本卡约束。
- 相关 ADR：`ADR-0056`（Accepted）、`ADR-0055`（决策 1 对 `compiler/src` 的 Win32 `extern` 禁令继续生效）、`ADR-0053`。

## 变更级别与理由

L3：新增语言属性与过滤语义、改双前端 parser、L2 固定点一次性变化。L3 四要件核对：

1. **任务卡**：本文件 `TC-0214`（编码前确认转 `Confirmed`）。
2. **Accepted ADR**：`ADR-0056`（2026-12-29 用户批准）。
3. **用户显式批准**：2026-12-29 本会话用户直接回复「批准」（批准 ADR-0056 并进入实施流程）。
4. **迁移方案**：见下方 `## 迁移与回退方案`。

## 加载的上下文

- [x] `AGENTS.md`、`docs/01-charter.md`（I-01～I-12）、`docs/03-requirements.md`、`docs/07-traceability.md`、`docs/06-low-level-design.md`、`docs/05-high-level-design.md`
- [x] `docs/adr/0056-cfg-conditional-compilation.md`、`docs/adr/0055-os-primitive-abstraction-and-utf8-contract.md`、`docs/process/task-card.md`、`docs/plan/roadmap.md`、`docs/plan/next-phase-plan.md`
- [x] `src/parser.c`（顶层 `TOK_HASH` 属性循环、`pending_*`/`ok_target`、`struct_registry_register` 355、泛型查表 499、`advance`、`parser.c:186` import 递归解析、`parse_stmt`/`parse_struct_body`/`parse_trait_decl`/`parse_enum_decl`/`parse_primary`）与 `src/parser.h`
- [x] `src/main.c`（目标局部变量 975–976、`--target` 1089–1102、`platform_sys_file` 334、`parser_parse_program` 调用点）与 `src/platform/platform.h`、三个 `platform_*.c`（`platform_sys_file` 所在文件）
- [x] `compiler/src/parser.mtm`（`Parser` 字段与 token helper、1640 起属性循环、`parse_program` 1611、`parse_stmt` 1013、`parse_struct_decl` 1349、`parse_trait_decl` 1258、`parse_enum_decl` 1449、`parse_primary` 485）与 `compiler/src/main.mtm`（目标全局 220–222、`--target` 2392–2405、模块解析循环）
- [x] `tools/check_docs.py`、`tools/doc_version.py`、`tests/std_sys/`（test.py/meta.json 模式）与 `tests/compiler_pkg/test.py`（compile_error 模式）

## 允许改动的文件（白名单）

源码（仅 `status: Confirmed` 后）：
- `src/platform/platform.h`、`src/platform/windows/platform_win.c`、`src/platform/linux/platform_linux.c`、`src/platform/macos/platform_macos.c`
- `src/parser.h`、`src/parser.c`、`src/main.c`
- `compiler/src/parser.mtm`、`compiler/src/main.mtm`

测试与文档：
- 新增目录 `tests/cfg/`（`meta.json`、`test.py`、本目录 `.mtm` 夹具；不改其它套件目录）
- `docs/06-low-level-design.md`（§1.3/§6 改已实现）、`docs/07-traceability.md`（`FR-37` 行）、`docs/03-requirements.md`（`FR-37` 状态口径）
- `docs/05-high-level-design.md`（§3 补 `#[cfg]` 行）、`docs/plan/roadmap.md`（`T-23`）、`docs/plan/next-phase-plan.md`（`NP-14`）、`docs/plan/status.md`（实测与固定点登记）
- `.ai/task-cards/TC-0214-cfg-conditional-compilation.md`、`.ai/sessions/` 新交接与 `gen_ai_index.py` 生成索引（`.ai/STATUS.md`、两个 `INDEX.md`）
- `.ai/handoff-practices.md`（仅当新增可复用排障要点时）

## 明确禁止

- `Draft` 期间改 `src/`、`compiler/src/`、`tests/`；未经授权 commit、用 `--no-verify`、按进程名杀进程。
- 改 lexer/`tokens`（`src/lexer.c`、`src/tokens.*`、`compiler/src/lexer.mtm`、`compiler/src/tokens.mtm`）：`cfg` 及谓词名均按 `TOK_IDENT`/`TK_IDENT` 文本匹配，`cfg` 保留普通标识符身份。
- 改 `src/ir/`、`src/backend/`、`compiler/src/` 白名单外模块（含 `codegen_x64.mtm`）、`src/lib/`、CLI 或 `platform_sys_file()`；在 `compiler/src` 业务代码顺手用 `#[cfg]` 或加 Win32 `extern`。
- 改其它 48 套件断言/期望值、加 skip 或 `SkipCompiler`；在 `src/parser.c`/`src/main.c` 新增平台 `#ifdef` 或按环境变量/文件系统求值谓词。
- 同一受控文档未提交连升两次版。

## 设计方案（五要素，编码前必填）

1. **改动点与文件**（实现级细节以 `## 实际改动 / 偏离项` 为准）：
   - `src/platform/platform.h` + 三个 `platform_*.c`：`CfgOsKind`/`CfgArchKind`/`CfgTargetInfo` 与 `platform_target_os_name()`（分别返回 `"windows"`/`"linux"`/`"darwin"`，无 `#ifdef`）。
   - `src/parser.{h,c}`：`parser_set_cfg_target(CfgTargetInfo)` 模块级静态快照；`eval_cfg_predicate` 递归求值（非短路 `&`/`|`，`depth` 上限 64）；`parse_cfg_attr_body`；顶层属性循环预扫描连续 `#[...]` 块，激活项消费 `cfg` 属性、未激活项清零 pending 后跳过剩余属性块与整项；跳过器按白名单起点分类（块类停匹配 `}`、分号类停全深度 0 的 `;`），闭合括号变负报 `unexpected closing bracket in cfg-excluded item`、EOF 报 `unclosed cfg-excluded item`；错位钩子接入 `parse_stmt`/`parse_struct_body`/`parse_trait_decl`/`parse_enum_decl`/`parse_primary`；诊断文案逐字按 ADR-0056 §5 与 `06` §6（行号取 `cfg` token 行；插值带英文单引号）。
   - `src/main.c`：根解析前组装快照并调 `parser_set_cfg_target`（8086-rom → `NONE/X86/1`；freestanding → `NONE/X86_64/1`；否则 `platform_target_os_name()` + `X86_64/0`）。
   - `compiler/src/parser.mtm` + `main.mtm`：同构模块级 `g_cfg_os_id`/`g_cfg_arch_id`/`g_cfg_freestanding` 与 `set_cfg_target`；只用 `cur_kind`/`kind_at`/`p.tl.*`/`tokens::buf_eq_lit`/`advance`；L2 只存整数 ID 不存 `p.src` 指针；`main.mtm` 在目标解析后、任何解析前注入（`4,1,1` / `4,0,1` / `2,0,0` / `1,0,0` / `0,0,0`）。
   - `tests/cfg/`：新增 `meta.json`（`order` 取现有最大值 +1）与 `test.py`（`test_runner` 的 `run_cmd`/`add_custom_result`/`emit_suite_result`/`get_host_caps`；按运行时编译器与目标参数计算期望激活分支）。

2. **技术取向**：不改 lexer（按标识符文本匹配）；数值快照一次注入（守 `I-01` 单向、parser 无平台宏）；谓词直接递归求值不建树 + 非短路位运算；`parse_*` 前纯 token 跳过避开 `struct_registry_register`（355 行）与 `parser.c:499` 副作用；激活项用 `pending_cfg` 复用原 `ok_target` 链。

3. **兼容性与影响面**：不含 `#[cfg]` 的程序行为与 `-S` 汇编输出须与改前**逐字节一致**；`cfg` 仍可做普通标识符；不改 ABI/布局/IR/CLI/预置库清单。修改 L2 `parser.mtm`/`main.mtm` 会改变 L2 编译器二进制，但自举编译 Stage2==Stage3 仍须逐字节一致；本机 Windows 改前 L2 基线 SHA-256 为 `A8C0378B5F377E51FCA0287FA3513CDEC9435AA8743C39CE598937A6A6DE8825`（`TC-0213` 实测），改后新 SHA-256 回填 `status.md` 与本卡。C11 目标 OS 由宿主平台文件决定（`platform_target_os_name()`），L2 目标 OS 由 L2 驱动目标变量决定。

4. **被否决方案与理由**：
   - 解析 AST 后再删未激活节点：C11 `parse_struct` 内已注册 `struct_registry`，同名跨平台类型冲突且无法撤销，`parser.c:499` 已提前报 `unknown type`。
   - 物理删除 `p->tokens`/`tl` 平行数组中的 `cfg` token：L2 多平行数组同步 memmove 与 `p->pos` 偏移调整易错位，不如用 `pending_cfg` 消费。
   - 块声明跳至 `}` 后顺带吞一个尾随 `;`：会把源文件非法裸 `;` 静默吃掉，停在 `}` 最干净。
   - 跳过 false `#[cfg]` 后的并列 `#[cfg]` 不校验谓词：会让拼错的 `cfg` 谓词漏报，故仍校验。
   - 引入 `target_env`：CRT-free/裸 syscall 下无 `gnu`/`msvc` 分叉（ADR-0056 决策 2 已论证）。

5. **验证方式与期望值来源**：期望值手工推导（真值表、ADR 决策 3 映射表、§6 锁定诊断串、魔法数 `613`/`937` 哨兵）。`tests/cfg/` 全部用例双前端执行且无 skip：
   - `cfg_predicates`（`run`）：`target_os` 五值（含 `"uefi"` false 分支引用未定义符号 `only_uefi_sym_123` 仍编译通过）、`target_arch` 两值、`freestanding`/`not`、`all`/`any`/`not` 嵌套真值表、多 `cfg` AND、与可见性/`#[export_name]` 混排、`use`/`import` 分支裁剪，外加 `function cfg()` 与局部 `let cfg` 标识符可用性断言；打印固定数字序列比对 stdout。
   - `cfg_same_name`（`run`）：`#[cfg(target_os = "windows")]` 与 `#[cfg(not(target_os = "windows"))]` 声明**同名** `struct WinVal`（不同字段数/布局）与同名 `function pick(): i32`，断言激活结构体 `size_of` 与 `pick()` 返回值；两分支同名结构体互不污染注册表。
   - `cfg_import_skip`（`run`）：`#[cfg(false 分支)]` 内 `import "missing_cfg_module_does_not_exist_xyz";`（磁盘不存在）仍编译运行通过；激活分支 `import` 测试脚本拷入工作目录的真实辅助模块 `cfg_helper.mtm` 并断言导出常量。
   - `cfg_skip_safety`（`run`）：未激活函数体含多层嵌套块、字符串内含 `"}"`/`";"`/`"]"`、`type` 别名内嵌 `struct` 分号、局部语句故意漏分号（验证内部语法不检查）；紧跟激活函数返回 `613`、激活全局初值 `937` 并断言输出 `613`/`937`；未激活 `function fwd();` 前向声明后紧跟激活 `struct` 正常解析。
   - `cfg_freestanding` 与 `cfg_rom8086`（目标边界）：`--target=x64-freestanding` 下断言 `freestanding`/`target_os="none"`/`arch="x86_64"` 分支命中（按 `tests/freestanding/` 稳定可运行/链接方式验证，禁止引用 `std` 层模块）；`--target=8086-rom` 下断言 `freestanding`/`"none"`/`"x86"` 分支命中——通过 `-S` 产物文本断言激活常量标签出现、未激活常量不出现（避免依赖 Bochs 交互，若走 Bochs 则复用现有 `rom8086` 运行器模式，卡内记录所选方式）。
   - `cfg_noncfg_unchanged`（宿主侧探针）：在实现前把 `tests/basics/HelloWorld.mtm` 及一个多文件代表样本的基线 `-S` 汇编文本 SHA-256（C11 与 L2 各一份）记入 `test.py` 常量，实现后断言生成汇编哈希与基线逐字节一致（测试不运行时调 git）。
   - `compile_error` 负例（每条断言 `文件名:行:` 行号与精确文案片段）：
     - 谓词语法 8 组（覆盖 ADR §5 前 6 条文案）：裸 `#[cfg]`、`target_platform = "windows"` 与裸 `linux`、`target_os = "window"` 与 `target_arch = "arm64"`、`target_os == "windows"` 与 `target_os = 123`、`all()` / `not(a, b)` / `any(freestanding,)` / `freestanding = 1`（统一断言 `invalid cfg predicate operator arguments`）、`#[cfg(target_os = "windows", target_arch = "x86_64")]`（断言 `top-level cfg predicate...`）、`all(freestanding, unknown_inner_key)` 在 hosted（`freestanding=false`）下仍报 `unknown cfg predicate 'unknown_inner_key'`（验证非短路校验）。
     - 挂载位置 7 组（语句前、字段前、方法前、表达式内、enum 变体前、trait 方法签名前、`module` 语句前），每组对激活与 false 两种 `cfg` 各测一次，全部断言 `cfg attribute must precede a top-level declaration or import`。
     - 跳过器边界与语义：`#[cfg(false 条件)] function f() {` 未闭合到 EOF → `unclosed cfg-excluded item`；`#[cfg(false 条件)] let x: i32 = );` 括号深度变负 → `unexpected closing bracket in cfg-excluded item`；激活代码调用被裁函数 → 现有未定义符号诊断（若 C11/L2 现有未定义符号文案不同，`test.py` 按编译器类型分别断言两端既有精确诊断并在卡末注明）；激活项上 `#[align(3)]` 非法值仍报原有 `align attribute requires...`（证明 active 项原有校验不被 `cfg` 绕过）。

## 测试计划（先于实现填写）

- 新增用例：仅新套件 `tests/cfg/`（上述正例与负例，C11 与 L2 同一套断言，不改其它套件文件）。
- 红阶段（先写夹具与 `test.py`，再写实现代码）：
  - C11：`python tools/test.py -c cfg` → 预期非零退出，正例因 `unknown attribute`（`cfg`）失败（实测 PASS/FAIL 数回填验收栏）；
  - L2：用当前基线 `bootstrap/l2_stage3.exe` 跑 `python tools/test.py --compiler bootstrap/l2_stage3.exe -c cfg` → 预期同样失败（记录实测失败数）。
- 绿阶段：C11 与 L2 `-c cfg` 全绿；`python tools/bootstrap.py --mode l2` 固定点自洽；冻结代码后一次性跑 `python tools/verify.py --bootstrap`（Windows 需前缀 `env 'ProgramFiles(x86)=C:\Program Files (x86)' 'ProgramFiles=C:\Program Files'`），按 AGENTS §8.4 两段式收口后跑 `--gates-only`。

## 迁移与回退方案（L3 必需产物）

- **迁移性质**：纯增量语言属性，不改既有关键字、运算符、布局、ABI、清单/锁格式与 CLI 参数；现有 `.mtm` 文件**零迁移成本、零改写步骤**。
- **迁移步骤**：① 本卡只交付双前端机制与独立 `tests/cfg/`，不改 `src/lib/` 预置库、`compiler/src/` 业务代码或既有测试夹具写法；② 同步受控文档状态从「未实现」改为「已实现」并回填实测数字；③ 后续如需把 Python 改写式测试夹具或标准库平台小段迁到 `#[cfg]`，逐处另开独立任务卡做双前端等价迁移，不随本卡铺开。
- **回退方案**：① 源码级——删除文件中的 `#[cfg(...)]` 标注即恢复原编译路径（标注不改变保留项语义）；② 版本级——`git revert` 本卡实现提交并还原文档升版，无持久化数据/缓存格式迁移残留。

## 验收

- [x] 用户确认本卡，`status` 已从 `Draft` 改为 `Confirmed` 后才开始改源码/测试
- [x] 红阶段：先写 `tests/cfg/` 并看到失败（C11 首跑 `python tools/test.py -c cfg` → 35/43，8 FAIL；L2 首跑 `python tools/test.py --compiler bootstrap/l2_stage3.exe -c cfg` → 39/43，4 FAIL）
- [x] 绿阶段：C11 与 L2 `-c cfg` 全绿（各 **45/45**）；`noncfg_unchanged` 与 `noncfg_baseline_{hw,multi}` 汇编 SHA-256 与改动前 HEAD 基线逐字节一致
- [x] `python tools/verify.py --bootstrap` 通过（实测输出与数字见下方「实际改动 / 偏离项」；文档回填后 `python tools/verify.py --gates-only` 通过）
- [x] 新用例与 `FR-37` 对应，无 skip、未改其它套件；`python tools/gen_ai_index.py` 与站点生成已更新
- [x] 受控文档相对实现提交 HEAD 仅 `+0.1` 一轮，`doc_version.py --check` 通过
- [x] 提示音 `done`；DoD 清单全部勾选（含新会话交接与未修问题记账）

## 需要同步的文档

- [x] `docs/06-low-level-design.md`（§1.3/§6 改已实现）、`docs/07-traceability.md`（`FR-37` 改 `已覆盖`）、`docs/03-requirements.md`（状态口径）、`docs/05-high-level-design.md`（§3 对照行）
- [x] `docs/plan/roadmap.md`（`T-23`）、`docs/plan/next-phase-plan.md`（`NP-14`）、`docs/plan/status.md`（实测与 L2 固定点旧/新 SHA-256）；均在实现提交内只升一轮（ADR 入库批次的升版已先提交）

## 实际改动 / 偏离项（完成后填写）

- **接手状态**：工作区遗留未提交的 C11 侧改动（`src/platform/platform.h` + 三个 `platform_*.c`、`src/parser.{h,c}`、`src/main.c`）与 `tests/cfg/`（夹具 + `test.py` + `meta.json`），L2 侧 `compiler/src/` 尚未改动；`src/parser.c` 的 cfg 辅助块插在 `current`/`advance` 定义之前导致 C11 编译失败。
- **C11 实现（`src/parser.c` 等）**：cfg 辅助块移至 `advance` 之后；`handle_top_cfg_block` 改为**只消费当前一个 `#[cfg(...)]` 属性 token**（激活时不物理删除 `p->tokens` 数组元素——原实现删 token 使 `src/main.c` 按原 `token_count` 释放造成 double free 段错误；后续属性/多个 `#[cfg]` 由原循环继续处理，等价 AND）；位置校验在预扫描时对连续属性块末尾 `scan_end` 做 `cfg_classify_item_start`（等价原 `has_pending_cfg`/`ok_target` 检查链，不新增 parser 字段）；未激活时跳过剩余属性块与项并清零全部 `pending_*` 状态；`kind == 0` 报错时置 `p->pos = scan_end` 防重复触发；错位钩子接入 `parse_stmt`/`parse_struct_body`/`parse_trait_decl`/`parse_enum_decl`/`parse_primary`；`src/main.c` 在目标确定后调用 `parser_set_cfg_target`。
- **L2 实现（`compiler/src/parser.mtm`、`main.mtm`）**：模块级 `g_cfg_os_id`/`g_cfg_arch_id`/`g_cfg_freestanding` 与 `set_cfg_target`；`cfg_tok_kind`/`tok_line`/`tok_eq`/`cfg_str_eq`（TK_STRING span 含引号，比较时 `+1/-2`）；`cfg_tok_kind` 原名 `tok_kind` 与 `codegen_x64.mtm:786` 同名，在非 manifest 直接多文件编译（`compiler_pkg/self_compile_fixed_point`）下触发 `tatum-link error[LK004]: symbol 'tok_kind' is defined more than once`，故加 `cfg_` 前缀；`eval_cfg_predicate` 非短路位运算；`invalid value '<value>' for cfg predicate '<key>'` 用 `cfg_put_ascii` 逐字节写入局部 `char[256]` 缓冲后 `diag_error_raw`（`parser.mtm` 不 import stdio，不能调 `str_len`/`str_byte_at`，且 C11 前端编译 L2 源码时也不识别它们）；错误路径不恢复 `p.pos`（L2 无 `had_error` 提前退出，恢复会死循环；`kind == 0` 置 `p.pos = scan_end`）；`main.mtm` 在目标解析后、任何解析前调 `parser::set_cfg_target`。
- **测试偏离（均记账未修）**：
  - `err_ref_excluded` 改为引用被裁掉的全局 `let` 符号，双端统一断言 `undefined symbol 'EXCLUDED_G'`（L2 对未定义**函数**调用为既有链接期行为，见 `BUG-106`）。
  - `err_active_other_attr` 对 L2 断言带列号的既有 `align` 诊断（`file:2:1: error:`，C11 为 `file:2: error:`，见 `BUG-108`）。
  - `cfg_predicates` 的 `type ActiveT` 改为 `= i32`（双前端 `type X = struct{}` 的 `size_of`/字段访问既有差异，见 `BUG-107`）。
  - `noncfg_baseline_{hw,multi}`：基线哈希由 HEAD（改前）源码构建的旧 C11 与旧 L2 编译器对 `tests/basics/HelloWorld.mtm` 与 `tests/cfg/noncfg_multi_{main,helper}.mtm` 生成 `-S` 汇编计算并写入 `test.py` 常量（C11/L2 各 2 份，测试不调 git）。
- **实测（2026-12-29，Windows 宿主）**：
  - C11 `python tools/test.py -c cfg` → **45/45 PASS**；L2 `python tools/test.py --compiler bootstrap/l2_stage3.exe -c cfg` → **45/45 PASS**。
  - `python tools/bootstrap.py --mode l2` → `L2 BOOTSTRAP FIXED-POINT OK`，Stage2==Stage3 SHA-256 `D44CE724A63C281A8989488AB84E2117CC24C57CBA1485BA8CA442C9C334047B`（改前基线 `A8C0378B5F377E51FCA0287FA3513CDEC9435AA8743C39CE598937A6A6DE8825`）。
  - 收口 `python tools/verify.py --bootstrap` → 文档/协作门禁全过、Release 构建 OK、C11 全量 **886 PASS / 0 FAIL**（49 套件，Wall 168.1s）、L2 12 模块固定点 OK（SHA-256 `D44CE724A63C281A8989488AB84E2117CC24C57CBA1485BA8CA442C9C334047B`）、L2 全量复验 **692 PASS / 0 FAIL**（Wall 129.1s）→ **VERIFY OK**（详见 `docs/plan/status.md` §1）。
