---
title: 条件编译属性 #[cfg]（顶层声明与导入的编译期静态剔除）
adr_id: ADR-0056
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-29
source_of_truth: false
---

# ADR-0056 条件编译属性 `#[cfg]`（顶层声明与导入的编译期静态剔除）

> 本文已于 **2026-12-29** 由用户明确回复「批准」转为 `Accepted`（首次入库即 `version: 0.1`，此前草稿未单独提交）。本 ADR 是 `#[cfg]` L3 变更的授权记录（`I-10`）；实现代码须先确认实施任务卡 `TC-0214` 的五要素方案后方可编写。

## 状态

`Accepted`（2026-12-29 用户回复「批准」；L3：新增语言属性与条件编译语义、修改双前端 parser 与驱动目标上下文传递，涉及 L2 自举固定点一次性变化；实施见 `TC-0214` / `FR-37` / `T-23`）。本 ADR 对应 `plan/next-phase-plan.md` 中 `NP-14`（T4 语言完整度收尾）列出的条件编译项，路线图任务编号 `T-23`，实施任务卡 `TC-0214`。

## 背景

1. **语言目前没有编译期条件剔除能力。** 顶层属性体系已有 `#[layout]`/`#[packed]`/`#[align]`、`#[section]`/`#[export_name]`、`#[naked]`/`#[interrupt]`、`#[must_use]`、`#[linker_symbol]`、`#[panic_handler]`，但全部是无条件生效的标注；`plan/next-phase-plan.md` 的 `NP-14` 已把条件编译列入语言完整度收尾清单。
2. **缺少条件剔除直接扭曲了标准库与跨平台代码的组织方式。**
   - `ADR-0055`（`std.sys` OS 原语层）否决「上层按平台分支」方案 C 的明确理由就是：「语言尚无 `#[cfg]` 条件编译……运行期分支会编出不可达平台代码并破坏确定性与固定点」。于是平台实现文件选择只能靠 C 驱动层 `platform_sys_file()` 与 L2 驱动导入解析特判。
   - 跨平台测试夹具目前由 Python 驱动在测试时改写 `.mtm` 源码生成临时副本（例如裸机/非 Win64 寄存器替换、`sys_exec` 去 `cmd /c`），或者用户在代码里写运行期平台判断，被迫同时编译两个平台的分支代码。
3. **parser 解析期存在符号注册副作用，「先解析 AST 再按条件摘除」不安全。** C11 前端 `src/parser.c` 在 `parse_struct` 内部（约 355 行）直接调用 `struct_registry_register` 把结构体写进全局类型表，并在解析泛型类型实参时（约 499 行）立即用 `struct_registry_lookup` 报 `unknown type`。如果把不同平台的两份**同名** `struct`（例如平台各自的 `FileStat`）都解析成 AST 再删除未激活的那份，未激活那份已经污染了全局结构体表，导致同名冲突或字段偏移串台。
4. **平台判断不能散落在 parser 的 C 预处理宏里。** 项目红线禁止在非 `src/platform/` 目录用 `#ifdef _WIN32` 判断平台（`AGENTS.md` §4/§11，`I-12`）。因此 C11 parser 里的 `#[cfg]` 目标求值必须消费驱动层传入的目标常量快照，不能在 `src/parser.c` 里写宿主宏分支。

## 约束

- `I-01`（管线单向）：`lexer → parser → module → irgen → backend → platform`，不允许 parser 反向调用驱动或后端函数来查询目标。
- `I-03`（语义只解析一次）：未激活项不得进入 AST、模块合并与 `irgen` 类型检查；`#[cfg]` 过滤本身不得做成 `irgen` 里的二次语义判断。
- `I-05` / `NFR-01`（确定性与固定点）：相同源码与相同目标下输出逐字节确定；不读环境变量（如 `OS`、`HOST`）、时间戳、绝对路径或文件系统状态来决定条件。L2 自举前端二进制因 parser 改动而变化时，固定点 SHA-256 只允许在指定切片一次性更新基准并登记旧值/新值。
- `I-06`：正/边/负用例齐全，`compile_error` 必须断言诊断文案片段（含文件名与行号）；不得新增 skip 或放宽既有断言。
- `I-10` / `I-11`：必须本 ADR 转 `Accepted` 才可动实现；落地时同步需求表与 `07-traceability.md`（新 FR 编号届时按 `03-requirements.md` 顺延分配，本草案不预占编号）。
- `I-12` 与 `AGENTS.md` 平台隔离红线：C11 侧目标平台信息由 `src/platform/` 提供统一查询接口，驱动层在解析前组装目标常量传给 parser；`src/parser.c` 内不得出现 `#ifdef _WIN32` / `__linux__` / `__APPLE__`。
- `AGENTS.md` §4 L2 护栏：改动 `compiler/src/*.mtm` 收口必须跑 `python tools/verify.py --bootstrap`；写入诊断的字节切片值拷贝；共享枚举/标志新增值须全仓 grep 过滤点。
- `P-02`（语义显式）与 `I-07`（未实现不写成现状）：本 ADR 虽已 `Accepted`，但在 `TC-0214` 实现落地并同步文档前，`06-low-level-design.md` 等现状态章节必须显式标注 `#[cfg]` 未实现，不得描述为已可用语法。

## 备选方案

| 方案 | 优点 | 缺点 | 结论 |
| --- | --- | --- | --- |
| A：沿用 `#[...]` 属性外壳新增 `#[cfg(谓词)]`，v1 仅允许顶层声明与 `import` 前；在顶层属性循环解析完连续属性块后求值，false 则用括号配平的 token 区间跳过器消费整项，不调用任何 `parse_*` | 与现有属性语法/诊断风格完全一致；同名跨平台声明互不污染 `struct_registry` 与符号表；未激活项不进 AST、不触发 `module.c` 导出/改名与 `.mtmi` 生成；谓词静态求值天然确定 | 双前端各需实现并严格对齐一个顶层项 token 跳过器；未激活分支内部语法错误不报错（仅词法/括号配平报错） | **采纳** |
| B：正常解析所有顶层项生成 AST，再按 `#[cfg]` 结果从 AST 列表摘除 | 未激活分支也会做完整语法检查；不新增 token 跳过器 | C11 `parse_struct` 内即注册全局结构体表（`src/parser.c:355`），解析过程已产生不可撤副作用；同名跨平台 `struct` 冲突；parser 泛型实参 `unknown type` 检查已提前报错 | 否决，副作用模型不成立 |
| C：C 预处理器式行首 `#if` / `#ifdef` / `#else` / `#endif` 指令 | 未激活区连括号都无需配平 | 给 lexer 引入第二套行首指令状态机；与现有 `#` 属性起始 token（`TOK_HASH`）争抢词法含义；不支持表达式式组合谓词，指令分支嵌套易写错且难做逐字一致诊断 | 否决，破坏语言属性体系一致性 |
| D：维持运行期 `if host_is_*` / 后端 Win32 垫片兼容 | 不用改语言语法 | 不可达分支照样做类型检查与代码生成、引用不存在的外部符号导致链接失败；与 ADR-0055 否决方案 C 的理由相同 | 否决，不解决根本问题 |
| E：v1 同时支持函数体语句级、表达式级与 `struct` 字段级 `#[cfg]` | 表达粒度更细 | 单语句/无花括号 `if/else if` 链的跳过边界极易吞语句；字段级条件改变结构体布局，跨模块/跨平台 ABI 风险大 | 否决（v1 不做，列入复审触发条件） |
| F：v1 同步引入 `--cfg NAME` 自定义用户旗标 | 用户可按项目自定义条件 | 自定义旗标成为编译输入的一部分，需同步改包清单、构建缓存键与 `NFR-01` 输入定义；范围膨胀 | v1 不做，后续按需另开 ADR |

## 决策

本 ADR 采用方案 A，边界如下（`TC-0214` 落地前属已批准目标契约，非当前实现现状）。

### 1. 语法形式与 v1 可挂载位置

- 属性名固定为 `cfg`（大小写敏感），必须带括号：`#[cfg(<predicate>)]`。
- v1 仅允许出现在**编译单元顶层的声明或导入之前**（与 `#[section]` 等属性一样可连续排列多个 `#[...]`，位置与可见性/修饰关键字 `export`/`public`/`package`/`private`/`unsafe`/`const`/`extern` 的相对顺序沿用现有顶层属性循环规则——`#[cfg]` 放在其它属性之前或之后均等价）。
- v1 允许挂载的顶层项清单：
  1. `import "path" [as alias];` 与 `use namespace::path [as alias];`（`use` 兼容现有顶层 `use` 语法；`module` 语句本身**不可**挂 `#[cfg]`）；
  2. 函数定义与前向/`extern` 声明（含 `unsafe function`、`extern "<abi>" function` 等既有合法形式）；
  3. 全局变量 `let`（含 `const` 限定）与 `extern let`（含 `immut`、`#[linker_symbol]` 组合）；
  4. `struct`、`class`、`enum`、`type` 类型别名（含 `type Name[T] = ...` 泛型别名）与 `trait` 声明。
- 以下位置在 v1 明确**禁止**，一旦识别出属性名为 `cfg` 即报统一的位置诊断（见第 5 节），不落入笼统的 `unknown attribute`：函数体内语句或局部变量前、表达式内部（实参、操作数等）、`struct`/`class` 字段或方法前、`enum` 变体前、`trait` 方法签名前、`module` 语句前。

### 2. 谓词语法与合法值全集（封闭集合）

```
predicate   := key_eq | flag_pred | call_pred
key_eq      := ('target_os' | 'target_arch') '=' STRING_LITERAL
flag_pred   := 'freestanding'
call_pred   := ('all' | 'any') '(' predicate (',' predicate)* ')'
             | 'not' '(' predicate ')'
```

- 字符串字面量沿用语言既有转义规则，但合法值只认下表（**大小写敏感**，例如 `"Windows"` 非法）：
  - `target_os`：`"windows"`、`"linux"`、`"darwin"`、`"uefi"`、`"none"`。
    - `"uefi"` 为预留合法值，对应 `ADR-0031` 规划的 `--target=uefi`（该目标尚未实现；实现前该谓词在任何现有目标下恒为 `false`）。
    - `"none"` 对应无 OS 内核接口的目标：`x64-freestanding` 与 `8086-rom`。
  - `target_arch`：`"x86_64"`、`"x86"`（`8086-rom` 取 `"x86"`；其余已交付/规划 x64 目标均取 `"x86_64"`）。
  - `freestanding`：无括号裸标识符叶子谓词，`x64-freestanding` 与 `8086-rom` 目标下为 `true`，普通 hosted 目标下为 `false`。
- 组合算子：`all(...)`、`any(...)` 各要求 **≥1** 个参数（空括号 `all()`/`any()` 报错）；`not(...)` 要求**恰好 1** 个参数。允许任意层嵌套；**不允许尾逗号**（如 `all(a,,)`、`any(a,)` 报语法诊断）。
- 谓词不引入比较运算符（写 `==` 报错），不引入环境变量读取、自定义标识符旗标或路径存在性检查。
- 对 `plan/next-phase-plan.md` `NP-14` 草稿中 `target_env` 字样的细化说明：Matum 在 Windows 为 CRT-free Win32、Linux 为裸 syscall，没有 Rust/glibc 意义上的 `target_env`（`gnu`/`musl`/`msvc`）区分，故用语义明确的布尔谓词 `freestanding` 替代。`NP-14` 后续同步文档时以本 ADR 的谓词表为准。

### 3. 目标上下文来源与映射表

解析器只消费一份解析前注入的只读「cfg 目标快照」结构（3 个字段：OS 枚举 ID、arch 枚举 ID、`freestanding` 布尔），不自行推断：

| 编译目标 | `target_os` | `target_arch` | `freestanding` |
| --- | --- | --- | --- |
| Windows x64 hosted（默认 Windows 目标） | `"windows"` | `"x86_64"` | `false` |
| Linux x86_64 hosted | `"linux"` | `"x86_64"` | `false` |
| macOS x86_64 hosted（`darwin-x64` / Darwin 宿主目标） | `"darwin"` | `"x86_64"` | `false` |
| `--target=x64-freestanding` | `"none"` | `"x86_64"` | `true` |
| `--target=8086-rom` | `"none"` | `"x86"` | `true` |
| （预留）`--target=uefi`（未实现） | `"uefi"` | `"x86_64"` | `true` |

- **C11 侧**：在 `src/platform/platform.h` 及三个平台实现文件新增 `platform_target_os_name()`（各文件直接返回常量字符串 `"windows"`/`"linux"`/`"darwin"`，与 `platform_sys_file()` 同模式，**不需要任何 `#ifdef`**）；`src/main.c` 结合已解析出的局部变量 `target_8086` / `target_freestanding`（当前位于 `src/main.c` 函数局部）与 `platform_target_os_name()` 组装纯数值快照（OS 枚举、arch 枚举、freestanding 0/1，枚举类型定义在 `src/platform/platform.h` 供 `main.c` 与 `parser.c` 共用，不反向依赖 parser 头）。parser 暴露 `parser_set_cfg_target(...)` 模块级静态快照，在 `src/main.c` 调用 `parser_parse_program` 前设置一次——`src/parser.c:186` 的递归 `import` 解析共用同一进程内快照，天然传播到所有导入文件。`src/parser.c` 内**零平台宏判断**。
  - 现状说明：C11 hosted 目标 OS 由构建宿主平台文件决定（与 `platform_sys_file()` 选文件规则一致），`--object-format` 只影响裸机对象格式不切换宿主 OS；`x64-freestanding` 与 `8086-rom` 覆盖 `target_os` 为 `"none"`。
- **L2 侧**：`compiler/src/main.mtm` 已有 `g_target_linux`/`g_target_darwin`/`g_target_freestanding` 与 `target_8086` 等状态；在解析所有顶层模块 AST 前通过 `parser` 模块的显式导出 `set_cfg_target(os_id: i32, arch_id: i32, freestanding: i32): void` 写入 `parser` 模块级静态快照（`parser.mtm` 内所有模块单元解析共享，故多文件与 `import` 均生效）。`parser.mtm` 不反向 import `main`（守 `I-01` 管线单向）。
- L2 驱动按目标选择的平台预置库文件（如 `sys_linux.mtm` / `sys_darwin.mtm` / `sys_win.mtm`）机制保持不变；`#[cfg]` 只是让单个 `.mtm` 文件内部的声明可以按目标裁剪，不改变 `platform_sys_file()` 与 L2 预置合并清单的既有契约。

### 4. 求值时机与未激活项跳过机制（核心实现契约）

1. **连续属性块整体预扫描**：顶层循环遇到 `TOK_HASH`（`#`）起始时，先把紧跟的**连续 `#[...]` 属性块**按 token 区间扫描到结束（每个 `#[` 与匹配的 `]` 配对，中间圆括号配平，字符串字面量内的括号不计深度）。在预扫描中识别出 `cfg` 并解析其谓词、**立即静态求值**出 `bool active`。
   - 若同一项出现**多个** `#[cfg]`，等价于按顺序逻辑与（AND）：只要任一 `#[cfg]` 为 `false`，整项不激活。
   - 非 `cfg` 的其他属性在预扫描阶段只做 token 边界识别；只有 `active == true` 时才把控制流交回现有逐属性语义解析（`#[section]`、`#[align]` 等原有校验逻辑一行不动）。
2. **`active == false` 时的跳过规则**：
   - 跳过剩余的连续 `#[...]` 属性块 token（若中间遇到非属性 token 或属性括号未闭合，报属性语法错误），再跳过紧跟的一个完整顶层项的 token 区间，然后回到顶层循环起点。
   - **不调用任何 `parse_*` 函数**：不调用 `parse_func_def`、`parse_struct`、`parse_extern_let`、导入解析或类型解析；因此不写 `struct_registry`、不触发 `parser.c:499` 类型实参即时校验、不产生 AST 节点、不进 `program` 语句表或 L2 根表、不登记 `import` 别名与模块依赖、不进入 `module.c` 合并/改名/可见性检查/`.mtmi` 导出，也不参与 `irgen` 与 L2 单态化。
   - **项尾 token 边界定义**（对跳过器而言只需识别顶层 token 种类，不解析内部表达式）：
     - 先越过前导修饰关键字（`export`/`public`/`package`/`private`/`unsafe`/`const`/`extern`，以及带字符串标签的 `extern "<abi>"`）；
     - 若剩余起始为 `function`、`struct`、`class`、`enum`、`trait`：扫描至与该声明体**匹配的 `}`**（内部嵌套 `{}`、`[]`、`()` 与字符串字面量均按 token 类型处理，字符串内容不参与深度计数）；块结束后紧跟的可选单个 `;` 一并消费（若语言现有语法在该处不允许 `;`，则保持原样交回主循环按既有语法报错——实施时以 `06-low-level-design.md` 的块结束契约为准并在卡内写死，两种选择下都不得多吞下一个声明）；
     - 若起始为 `import`、`use`、`type`、`let` 或不带函数体的 `extern` 声明（以顶层 `;` 结束）：扫描至 `(){}` 深度均为 0 的第一个 `;`；
     - 若起始 token 不是上述任何可挂载声明的开头：报 `cfg attribute must precede a top-level item`，**不做猜测性跳过**（防止错误恢复时吞掉后续代码）。
3. **未激活分支的错误边界（明确语义）**：
   - 未激活项内部**不做语法与类型/符号检查**：允许引用其它平台专属的 `extern` 函数、类型名、宏式常量名，也允许内部缺少分号等语法残缺（只要 token 流可切分），其存在对其它目标不可见。
   - 词法合法性与定界符配平是硬底线：未闭合字符串/注释由 lexer 照常报错；跳过过程中遇到 `}`/`]`/`)` 比 `{`/`[`/`(` 先多出（深度变负）或在到达匹配 `}` / 终止 `;` 前撞到 `TOK_EOF`，必须报**带行号的编译错误**（如 `unclosed cfg-excluded item` 或沿用双前端统一的括号未闭合文案，二选一在任务卡写死，禁止静默跳到 EOF 让后续代码凭空消失）。
   - **cfg 谓词自身的错误在任何目标下都报错**（未知键、未知值、算子参数个数错、括号不配平等），绝不把拼错的谓词当 `false` 静默跳过代码。

### 5. 诊断契约（双前端逐字一致，英文诊断体）

沿用现有属性诊断的 `文件:行:列: error: <文案>` 出口（C11 `diag_error` / L2 `diag::diag_error*`），`compile_error` 断言文件名、行号与文案片段。诊断行号取 `#[cfg` 的 `#`（或 `cfg` 标识符，实施时统一取属性名 token 所在行，双前端一致）：

| 触发条件 | 诊断文案模板 |
| --- | --- |
| 裸写 `#[cfg]` 无括号 | `cfg attribute requires a predicate in parentheses` |
| 谓词键名不是 `target_os`/`target_arch`（含未知裸叶子名） | `unknown cfg predicate '<name>'` |
| `target_os` / `target_arch` 的字符串值不在合法集合 | `invalid value '<value>' for cfg predicate '<key>'` |
| `=` 缺失、出现 `==` 等非法运算符、`=` 右边不是字符串字面量 | `cfg key predicate expects a string value` |
| `all`/`any` 参数为 0，或 `not` 参数个数不为 1，或括号/逗号结构非法 | `invalid cfg predicate operator arguments` |
| 同一属性里混写多个逗号顶层谓词（未用 `all`/`any` 包裹） | `top-level cfg predicate cannot be a comma list; use all(...) or any(...)` |
| 属性名确为 `cfg`，但所在位置不在第 1 节 v1 白名单内（语句、字段、方法、`module` 语句等），或未激活跳过起始 token 非法 | `cfg attribute must precede a top-level declaration or import` |
| 未激活项 token 扫描至 EOF 仍未闭合块/语句，或提前出现多余闭合括号 | `unclosed cfg-excluded item`（EOF 未闭合）；多余闭合括号走统一的 `unexpected closing bracket in cfg-excluded item` |

> 插值规则与判定细则（`TC-0214` 实施时逐字锁定）：`<name>`、`<value>`、`<key>` 仅做原文替换、两侧各一个英文单引号，无其它转义。`target_os`/`target_arch` 之后若缺 `=`、`==` 或右侧非字符串 token，均报 `cfg key predicate expects a string value`；已知键字符串值后紧跟非 `,`/非 `)` token、裸 `freestanding` 后紧跟非 `,`/非 `)` token、`all`/`any`/`not` 参数个数或括号不符、或在 `all`/`any` 内遇到尾逗号，均报 `invalid cfg predicate operator arguments`。外层属性 `]` 缺失沿用现有属性括号诊断。

### 6. 与 `module.c`、泛型、其它属性及 `ADR-0055` 的关系

- **可见性与模块合并**：未激活项在 parser 阶段即消失，因此既不能被同文件后面的代码引用（引用了按现有规则报 `unknown symbol`），也不会跨模块导出或遮蔽其它模块同名符号。激活项的名字改编 `<模块>__<原名>`、三层可见性（`private`/`package`/`public`）与 `#[export_name]` 规则完全不变。
- **同名跨平台声明**：不同 `#[cfg]` 分支里的同名 `struct`、同名函数互为条件替代，只允许其中一个在同一目标下激活；若两个 `#[cfg]` 条件在某一目标下**同时为 true** 且声明同名同签名冲突，不做特殊豁免，交回现有 `duplicate`/重载冲突诊断报错（确定性可预期）。
- **其它属性的优先级**：`active == false` 时不校验未激活项上的其它属性（例如裸机下被裁掉的 Win32 函数上的 `#[section(".text")]`、`#[export_name]` 不会触发 freestanding 拒绝或格式报错）。`active == true` 时所有其它属性按现有规则照常校验。
- **与 `ADR-0055` 决策 1 的边界**：`ADR-0055` 规定 `compiler/src/` 不新增 Win32 `extern`、不按宿主写平台分支。本 ADR **不放宽该约束**：`compiler/src` 迁移到 `std.sys`（ADR-0055 S2）的方向不变，不得以「加了 `#[cfg]`」为由在 `compiler/src` 重新引入平台 `extern` 声明。`#[cfg]` 的首要受益方是用户跨平台代码、裸机/受限目标条件代码、标准库纯平台实现细节以及测试夹具的平台分支内聚（减少 Python 改写 `.mtm` 源码副本的测试技巧）。

### 7. 实施切片与验收规划（获批后）

本特性核心双前端锁步，规模集中在一个切片内可控；经用户批准后按**一个 L3 实施任务卡 `TC-0214`（`T-23`，`S1` 双前端同步）**推进：

- **改动面**：`src/parser.c`（及必要的 parser 头/内部声明）、`src/platform/platform.h` 与平台目标查询实现、`src/main.c`（解析前注入快照）；`compiler/src/{parser,main,tokens,ast}.mtm` 中实际涉及顶层属性循环与快照状态的部分；新增测试套件 `tests/cfg/`（`test.py` + `meta.json` + 夹具，沿用纯 Python 套件与 `test_runner` 模式，C11 与 L2 同一套断言）；控制文档 `03-requirements.md`（新增 `FR-37` 并同步 `07-traceability.md`）、`05-high-level-design.md`（双前端对照）、`06-low-level-design.md`（属性语法/诊断/顶层声明契约）、`02-glossary.md`（如新增术语）、`plan/roadmap.md` 或 `plan/next-phase-plan.md`（登记任务与切片状态），逐篇 `version` +0.1。
- **测试矩阵（全部双前端，不新增 skip）**：
  - **正例**：三种 `target_os` 值 + `target_arch` + `freestanding` 命中/未命中基础断言；`all`/`any`/`not` 多层嵌套真值表；连续多个 `#[cfg]` 的 AND 语义；`#[cfg]` 与 `#[section]`/`#[export_name]`/`#[packed]`/`#[align]`/可见性关键字混排；同名 `struct`（字段布局不同）与同名函数按目标二选一；`#[cfg]` 包裹 `import`（未激活的 `import` 指向**磁盘上不存在的模块路径**仍编译运行通过，证明未进 `module.c` 加载）；`use` 导入裁剪。
  - **目标边界例**：`--target=x64-freestanding` 与 `--target=8086-rom` 下 `freestanding`、`target_os = "none"`、`target_arch = "x86"` 命中断言（8086 用例受目标类型子集限制只测整型与模块裁剪，不与 8086 拒绝清单冲突）；`target_os = "uefi"` 在现有全部目标下恒不激活且其分支内的 Win32/UEFI 符号不报错。
  - **跳过器安全边界（关键）**：未激活函数体后紧跟一个返回固定魔法值的全局/函数并断言输出（证明没有多吞 token）；未激活项与激活项之间夹多个属性和注释；未激活项内部含嵌套 `if {}`、数组/结构体字面量、字符串内含 `}`/`;`/`"` 等字符时不被提前截断；未激活 `let` 初始化表达式含嵌套括号分号字符字面量时不越界。
  - **负例 `compile_error`（全部断言文件名、行号与第 5 节文案片段）**：上表全部诊断分支逐一覆盖（含 `#[cfg]` 挂在函数体内、`struct` 字段上、`module` 前；谓词未知键/未知值/尾逗号/空 `all()`/`not(a,b)`/裸 `#[cfg]`；未激活项花括号未闭合到 EOF；被裁掉的同名项被激活代码引用时报 `unknown symbol`；激活项上原有 `#[align]` 等属性非法值仍照常报错）。
  - **兼容与固定点探针**：不含 `#[cfg]` 的既有程序 `-S` 汇编输出与改动前逐字节一致（C11 与 L2 各抽代表性多文件样本）；`python tools/verify.py --bootstrap` 全绿；L2 12 模块二进制固定点 Stage2==Stage3 自洽，因 L2 编译器源码变更产生的新 SHA-256 在任务卡一次性登记旧值/新值（`I-05` 口径）。
  - **本机限制登记**：当前若在 Windows 单宿主实施，`target_os = "linux"` 与 `"darwin"` 分支的**谓词值**可按宿主交叉目标快照测试（若驱动支持显式目标注入；不支持则只对宿主目标做运行验证，其它目标快照的跳过逻辑通过单元级注入测试或 `--target` 矩阵验证，并在 `plan/status.md` 未验证面登记）。

### 8. 迁移与回退方案（L3 必需产物）

- **兼容性结论**：本变更是**纯增量语法属性**——不修改任何既有关键字、属性、运算符、类型布局、ABI 或命令行参数，既有不含 `#[cfg]` 的源码**零迁移成本**，无需批量改写存量 `.mtm` 文件。
- **迁移步骤**：① `TC-0214` 只落地双前端机制与独立 `tests/cfg/` 探针，**不改 `src/lib/` 预置库、不改 `compiler/src/` 业务逻辑以使用 `#[cfg]`、不改既有测试夹具写法**；② 后续若要把某些 Python 源码改写式测试或标准库小段条件代码迁到 `#[cfg]`，必须另开独立任务卡逐处迁移并验证双前端等价，不随本卡批量铺开。
- **回退方案**：若实现后出现严重缺陷，回退方式一是源码级停用（删除文件中新增的 `#[cfg(...)]` 标注即可立即恢复原编译路径，因为该标注不改变被保留项本身的语义）；方式二是直接 `git revert` `TC-0214` 提交并还原本卡新增文件，因无持久化数据格式、清单或锁格式变更，回退无数据迁移残留。

## 理由

- **把「平台差异在编译前消失」变成语言的一等静态事实（`P-02`、`I-03`）。** 与运行期分支相比，`#[cfg]` 在 AST 构建之前就把未激活项物理排除：不存在的外部符号不被引用、不参与类型推导、不生成机器码与导入表，这正是 ADR-0055 方案 C 缺失的拼图，也让用户库与测试夹具不必再靠 Python 脚本改源码或伪造 Win32 垫片。
- **「跳过 token 而不调用 `parse_*`」由代码现状倒逼得出。** `src/parser.c:355` 的 `struct_registry_register` 在解析期直接写全局表，`parser.c:499` 在泛型实参解析时即查表报错；只有让未激活项完全不进入解析函数，才能干净支持跨平台同名类型/函数与平台专属类型引用，同时天然保证未激活项不进 `module.c` 导出与 `.mtmi`。
- **封闭谓词集合保证确定性（`I-05` / `NFR-01`）。** 谓词取值全部来自驱动注入的目标常量枚举，未知值直接报错而非静默为假，避免拼写错误把关键代码悄悄裁掉；不读环境变量和文件系统，跨机器同目标编译输出逐字节一致。
- **限制在顶层是控制复杂度的主动取舍。** 顶层声明边界明确（`}` 块或语句 `;`），跳过器状态机小、可穷尽测试；语句/表达式/字段级 `#[cfg]` 带来的吞语句风险与布局 ABI 分叉远大于收益，且顶层已能覆盖模块、平台实现、测试夹具三大场景。
- **结论可证伪**：若 S1 落地后出现「两个平台分支定义同名类型仍报重复注册」「未激活项中的 `import` 不存在路径仍触发文件查找」「cfg 谓词拼写错误未报错」或「非 cfg 程序生成汇编与改前不一致」，即证明本机制未达设计目标，须按复审条件处理。

## 后果

- **正面**：
  - 补上语言缺少的条件编译机制，回应 `NP-14` 清单与 ADR-0055 方案 C 的原始痛点；
  - 测试夹具可把平台分支收回 `.mtm` 源码内部，减少 Python 侧源码字符串替换与临时副本；
  - 标准库后续可在同一 `.mtm` 内用 `#[cfg]` 收敛纯平台小段实现（是否用于 `sys` 模块由后续任务卡决定，本 ADR 不强制改 `platform_sys_file()`）；
  - 用户裸机/跨平台代码不再被不可达分支的未定义外部符号拖累链接。
- **负面**（如实列出）：
  - C11 与 L2 各维护一份顶层项 token 跳过器与谓词解析器，需持续双前端逐字对齐诊断文案，维护成本与双前端属性改动同类；
  - 未激活分支内部语法错误在该目标下不会被编译器发现（Rust 属性式 `cfg` 同样存在该特性），某分支长期只在另一平台激活时依赖跨平台 CI（Windows / Linux / macOS job）才能覆盖到；缓解靠 `tests/cfg` 的全真值表用例与三平台 CI，而不是假装本地全知；
  - 修改 L2 `parser.mtm` 会改变 L2 编译器自身二进制与 12 模块固定点 SHA-256（需在 S1 一次性登记，不可反复漂移）；
  - 封闭谓词键集合不支持自定义项目特性开关，需要自定义开关的场景在本版本只能按目标区分。
- **中性 / 后续义务**：
  - `Accepted` 后同步：`03-requirements.md`（`FR-37` 状态更新）、`07-traceability.md`（FR ↔ 设计 ↔ ADR ↔ `tests/cfg/` 映射）、`05-high-level-design.md`、`06-low-level-design.md`（§1 属性/语法/诊断契约）、`docs/adr/README.md` 与 `docs/00-index.md` 状态行、`plan/next-phase-plan.md`（`NP-14` 项标注条件编译已立项 ADR-0056），各受控文档 +0.1；
  - 清理或修订既有文档中与 `#[cfg]` 相关的过时描述：ADR-0055 背景中「语言尚无 `#[cfg]`」属于当时决策语境保留不改（历史 ADR 不改实质内容），但 `06-low-level-design.md` 与 `05-high-level-design.md` 的现状态描述须同步；
  - 本条不受 `AGENTS.md` 双语文档口径影响：ADR 正文在 `docs/adr/` 下沿用中文事实源格式（同 ADR-0055），无 `docs/zh-Hans/adr/` 镜像目录。

## 不变量合规检查

| 不变量 | 是否受影响 | 说明 |
| --- | --- | --- |
| I-01 | 是（须守住） | parser 新增只读目标快照 setter 与内部跳过函数；不 import 驱动或后端，管线单向不变 |
| I-02 | 否 | 不改 `src/ir/`；IR 输入中已不含被裁项，无平台 API/方言进入 IR |
| I-03 | 否（正向强化） | 未激活项在 parser 顶层即被排除，不进入 `irgen` 类型检查与单态化，语义仍只在 AST→IR 阶段解析一次 |
| I-04 | 否 | 目标代码仍经外部汇编器与链接器生成，平台出口不变 |
| I-05 | 是（须一次性登记） | 目标快照仅由目标常量决定、无环境变量/时间戳/随机源；L2 parser 改动引起一次固定点 SHA-256 变化，在 S1 登记旧值与新值 |
| I-06 | 是 | 规划 `tests/cfg/` 覆盖正/边/负三路径，`compile_error` 断言文件名、行号与诊断片段，不加 skip |
| I-07 | 是（当前合规） | 本 ADR 已 `Accepted`，S1 落地前 `06` §1.3/§6 与 `07` `FR-37` 行显式标「未实现」，不把已批准契约写成现状 |
| I-08 | 是 | 新 ADR 以 `0.1` 起步，索引 `README.md`/`00-index.md` 各 `+0.1`；后续 Accepted 与实施同步按版本锁升版 |
| I-09 | 否 | 索引与状态看板仍由 `gen_ai_index.py` 生成，不手改 |
| I-10 | 是 | 本 ADR 已于 2026-12-29 转 `Accepted`（用户回复「批准」）；实现代码仍须待任务卡 `TC-0214` 确认后编写 |
| I-11 | 是 | 随本批同步新增 `FR-37`（`03-requirements.md`）与 `07-traceability.md` 追踪行（状态 `缺口`），实施后更新覆盖状态 |
| I-12 | 是（须守住） | C11 目标信息由 `src/platform/` 查询接口提供，`src/parser.c` 内不写 `#ifdef _WIN32` 等平台宏分支 |

## 复审触发条件

- 用户提出需要函数体内语句级、表达式级或 `struct` 字段级 `#[cfg]`，且能给出顶层同名声明无法干净替代的具体代码案例（届时另开补充 ADR，不原地扩权）；
- 需要自定义 `--cfg NAME` 特性旗标，并要求纳入包构建/缓存键契约；
- 落地后发现某常用顶层声明形态使双前端 token 跳过器项尾规则产生分歧（例如新增非 `}` 非 `;` 结尾的顶层语法），或跳过器在恶意/嵌套输入下出现多项吞并；
- 三平台 CI（Windows、Linux、macOS）任一平台因未激活分支本地从不检查而出现仅该平台编译失败、且同类问题累计发生两次以上——需重新评估是否把「未激活项做纯语法检查（跳过类型/注册副作用）」作为可选严格模式；
- L2 12 模块固定点在 S1 登记新基准后连续两次不一致。

## 关联

- 需求：`FR-37`（本 ADR 落地功能需求，当前未实现）、`FR-21`（平台抽象）、`FR-20`（目标后端）、`NFR-03`（跨平台）。
- 计划：`plan/next-phase-plan.md` `NP-14`（T4 语言完整度收尾的条件编译项）。
- ADR：`ADR-0016`（四层组织模型与模块边界）、`ADR-0030`（三层标准库）、`ADR-0053`（属性与符号/节区契约）、`ADR-0055`（OS 原语层与其否决运行期平台分支的背景）、`ADR-0031`（UEFI 目标，`target_os = "uefi"` 预留来源）。
- 文档：`docs/01-charter.md`（I-01～I-12 与 Non-goals）、`docs/05-high-level-design.md`、`docs/06-low-level-design.md`（属性与诊断契约）、`docs/03-requirements.md`、`docs/07-traceability.md`、`AGENTS.md`（平台隔离与 L2 护栏）。
- 代码参考点：`src/parser.c`（顶层 `TOK_HASH` 属性循环、`struct_registry_register` 调用点）、`compiler/src/parser.mtm`（顶层属性解析循环）、`compiler/src/main.mtm`（目标全局状态）。
