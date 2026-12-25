---
title: Matum 需求追踪矩阵
doc_id: TRACE
version: 0.70
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-25
source_of_truth: true
---

# 需求追踪矩阵

本文件是**需求 ↔ 设计 ↔ ADR ↔ 实现 ↔ 测试**唯一的映射出处（宪章 I-11）。

- 每条 `FR-xx` / `NFR-xx` 必须有且只有一行；`tools/check_docs.py` 校验覆盖率，缺行或多余行都报错。
- 「测试证据」列写**套件/用例名**，不写通过数量——运行数字只在 `plan/status.md` 实测维护。
- 删行等于删需求，属 L2 变更，必须先过 `process/change-control.md`。
- 状态列含义：`已覆盖` = 有可执行用例；`部分` = 有覆盖但有明确未验证面（须在备注写明）；`缺口` = 无有效用例，必须有对应待办任务。

## 1. 功能需求

| 需求 | 摘要 | 设计与契约出处 | ADR | 实现位置 | 测试证据 | 后续任务 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| FR-01 | 词法分析 | `06-low-level-design.md` §2、`design/keywords.md` §6 | ADR-0003、ADR-0017（`::` 分隔符规则已实现，T-16 ③ 收口） | `src/lexer/` | `basics/test_scope_token`（`--tokens` 快照）、`modules/`（旧写法 `compile_error`）、`bootstrap/stage1_scope_fields` | T-16 ③（TC-0024～0028） | 已覆盖（`TOK_SCOPE` 词法/解析/双前端/存量迁移/兼容退出全绿） |
| FR-02 | 整数字面量与分隔符 | `design/keywords.md` §字面量 | ADR-0003 | `src/lexer/lexer_literal.c` | `basics/test_literals`、`basics/test_octal_separators`、`basics/test_literal_contexts`；`compile_error`：`basics/test_invalid_literal`、`test_invalid_octal`、`test_invalid_separator`、`test_negative_prefixed_literal` | — | 已覆盖 |
| FR-03 | 字符串与转义 | `design/keywords.md` §字符串 | ADR-0008 | `src/lexer/`、`src/module/` | `strings/test_string`、`strings/test_unicode` | — | 已覆盖 |
| FR-04 | 表达式与优先级、短路 | `design/design.md` §表达式 | ADR-0003 | `src/parser/parser_expr.c` | `basics/test_arithmetic`、`basics/test_bitwise`、`control_flow/test_control_flow` | — | 已覆盖 |
| FR-05 | 定宽整数语义 | `06-low-level-design.md` §5 类型布局契约 | ADR-0003 | `src/ir/`、`src/backend/` | `datatypes/integer/` 全套（含 `test_i8`…`test_u64`、`test_narrow_signed`、`test_unsigned_ops`、`test_usize_isize`、`test_i64_wide`、`test_bool`、`test_byte`） | — | 已覆盖 |
| FR-06 | 浮点语义 | `06-low-level-design.md` §5 | ADR-0003 | `src/ir/`、`src/backend/` | `datatypes/float/test_f32`、`test_f64`、`test_float_conversion`、`test_float_print`、`test_float_print_special`、`test_float_nan_compare`、`test_float_int_cast` | — | 已覆盖 |
| FR-07 | 显式转换与 `cast` | `design/design.md` §转换 | ADR-0003 | `src/parser/`、`src/ir/` | `datatypes/integer/test_integer_cast`、`test_type_functions`、`datatypes/float/test_float_conversion`；`compile_error`：`datatypes/float/test_float_cast_err` | — | 已覆盖 |
| FR-08 | 指针 | `design/design.md` §指针 | ADR-0003 | `src/parser/`、`src/ir/` | `arrays/test_pointer` | — | 已覆盖 |
| FR-09 | 固定长度数组 | `design/design.md` §数组 | ADR-0003 | `src/parser/`、`src/ir/` | `arrays/test_arrays`、`arrays/test_memory`、`class/test_class_struct_field` | T-08 | 已覆盖 |
| FR-10 | `struct` 与按值传参 | `06-low-level-design.md` §5 | ADR-0003 | `src/ir/`、`src/backend/` | `datatypes/test_struct`、`test_struct_by_value`、`test_struct_by_value_spill`、`class/test_class_struct_by_value`；`compile_error`：`datatypes/test_struct_by_value_err` | — | 已覆盖 |
| FR-11 | `class` 与继承、`new`/`delete` 堆钩子接线（ADR-0027） | `design/design.md` §类 | ADR-0003、ADR-0027 | `src/parser/`、`src/ir/`、`src/backend/` | `class/` 正例（`test_class_basic`、`test_class_inherit`、`test_class_multilevel`、`test_class_new*`、`test_class_override`、`test_class_self_dispatch`、`test_class_string_field`、`test_class_struct_by_value`、`test_class_struct_field`）+ `compile_error`：`test_class_err_delete_nonptr`、`test_class_err_method_in_struct`、`test_class_err_new_args`、`test_class_err_new_unknown`、`test_class_err_struct_inherit`；freestanding 堆钩子（ADR-0027）：`heap_hook_unmangled_symbols` 正例 + `heap_hook_missing_malloc`、`heap_hook_missing_free` 负例 | — | 已覆盖 |
| FR-12 | `enum` | `design/design.md` §枚举 | ADR-0003 | `src/parser/`、`src/ir/` | `datatypes/test_enum_to_number` | — | 已覆盖 |
| FR-13 | 函数、重载与按目标平台落位；受限函数指针（TC-0097） | `06-low-level-design.md` §2 IR 契约、§3 调用约定、§4 类型契约 | ADR-0007、ADR-0026、ADR-0040 | `src/parser/`、`src/ir/`、`src/backend/`、`compiler/src/` | 既有 `functions/` 与双前端证据；`tests/freestanding/test_linux.py` 用 GCC C 驱动覆盖 SysV 聚合值、栈回退、String、extern struct 参数及方法 self 指针 | — | 部分（Linux extern struct 按值返回仍由 IR 前端拒绝） |
| FR-14 | 控制流 | `design/design.md` §语句 | ADR-0003 | `src/parser/`、`src/ir/` | `control_flow/test_control_flow`、`control_flow/test_elseif` | — | 已覆盖 |
| FR-15 | 内联汇编（tatum 语法子集 + 按方言渲染，ADR-0013） | `08-security-privacy.md` §3 | ADR-0003、ADR-0013 | `src/lexer/`、`src/backend/inline_asm.c` | `asm/inline_asm`、`asm/inline_asm_features`；`compile_error`：`asm/inline_asm_no_brace`、`asm/inline_asm_unterminated`、`asm/inline_asm_ptr`、`asm/inline_asm_semicolon_comment`、`asm/inline_asm_directive`、`asm/inline_asm_ambiguous`、`asm/inline_asm_block_comment`、`asm/inline_asm_symbol_index`、`asm/inline_asm_seg_x64`、`asm/inline_asm_far_x64` | — | 已覆盖 |
| FR-16 | 全局变量与段归属 | `06-low-level-design.md` §5 | ADR-0007 | `src/ir/`、`src/backend/` | `datatypes/integer/test_global_typed`、`--ir` 快照 | — | 已覆盖 |
| FR-17 | 模块系统与名字改编（现状态；目标见 FR-29） | `design/architecture.md` §2.3 | ADR-0005（Superseded，仍描述当前实现） | `src/module/` | `modules/` 全套（含 `test_modules`、`test_namespace_alias`、`test_namespace_types`、`test_struct_by_value_module`；`compile_error`：`test_circular_import`、`test_duplicate_module_name`、`test_export_conflict`、`test_invalid_module_name`、`test_module_statement_order`、`test_numeric_module_name`、`test_namespace_alias_conflict`、`test_namespace_private`、`test_private_access`） | T-09 | 已覆盖 |
| FR-18 | 库搜索路径 | `design/architecture.md` §2.4 | ADR-0005 | `src/module/`、`src/platform/` | `libpath/cli_lib_path`、`env_lib_path`、`config_lib_path`、`config_lib_path_string`；`compile_error`：`libpath/missing_library` | — | 已覆盖 |
| FR-19 | 预置与系统库 | `06-low-level-design.md` §8 预置库契约 | — | `lib/`、`src/platform/` | `io/test_stdio`、`io/test_println`、`io/test_input`、`memory/test_alloc`、`memory/test_views`、`memory/test_strbuf`、`memory/test_vec`、`memory/test_bytebuffer`、`arrays/test_bytebuffer`、`jsonc/test_basic`…`jsonc/test_errors` | — | 已覆盖 |
| FR-20 | Windows MASM/COFF64 与 Linux Tatum 原生 x64/ELF64 后端 | `06-low-level-design.md` §3 调用约定、§7 平台契约 | ADR-0007、ADR-0040 | `src/backend/backend_masm.c`、`src/backend/backend_gas.c`、`src/platform/linux/` | Windows MASM 既有回归；Linux `tests/freestanding/test_linux.py` 覆盖 Tatum 原生方言、普通目标、ELF64 freestanding、确定性及 GCC C/SysV ABI 互操作；extern struct 返回与 macOS 未覆盖 | T-06（验收范围由 TC-0129 更新） | 部分 |
| FR-21 | 平台抽象层 | `06-low-level-design.md` §7 CLI 与库搜索契约 | ADR-0006 | `src/platform/` | 全部套件经 `platform_assemble_link` 产出可执行文件；`-S` 只产汇编 | — | 已覆盖 |
| FR-22 | `--tokens` / `--ast` / `--ir` / `--ssa` | `06-low-level-design.md` §7、§2.1 | — | `src/main.c`、`src/ir/ssa.c`、`src/ir/irgen.c` | `tests/scripts/test_runner.ps1` 生成四份快照（Token/AST/TAC/SSA）；四者可同时启用；`ir_ssa/` 套件断言 `--ssa` 真实 `irgen` 直出块参数 SSA 输出（标量覆盖：整型/布尔/枚举 + 浮点 f32/f64 + 一元 `- ~ !` + cast；TC-0105 起覆盖指针标量流 + 直接/间接调用 + `while` 循环 + 逻辑短路；TC-0109 起覆盖数组下标读/写 + 数组元素地址 + 结构体标量字段读/写 + 结构体值拷贝；TC-0110 起覆盖 String by-value（字符串字面量 + `__str_len`/`__str_slice`）+ `new`/`delete` + 原子/易变内建（`load_ind`/`store_ind` + `IRF_VOLATILE`/`IRF_ATOMIC`）） | — | 已覆盖 |
| FR-23 | 自举与固定点 | `05-high-level-design.md` §3 双前端对照、`06-low-level-design.md` §9 | ADR-0004、ADR-0041 | Windows `matumc.mtm`；Linux `bootstrap.sh`、`matumc_linux.mtm`、`compiler/src/main.mtm`、`compiler/src/codegen_x64.mtm` | Windows 根 `bootstrap.ps1` 固定点与 `bootstrap/` 套件；Linux `tests/bootstrap_linux/test.py` 验证 native 默认与 NASM 兼容模式下的 L1/L2 固定点 | — | 已覆盖 |
| FR-24 | 诊断与退出码 | `06-low-level-design.md` §6 诊断契约 | — | `src/main.c`、各阶段 `*_diag` | 全部 `compile_error` 用例断言 stderr 片段；`--help` 退出码 0；未声明标识符由 `modules/undefined_ident`、`modules/undefined_ident_in_expr`、`bootstrap/stage1_undefined_ident` 三条用例钉住（TC-0022） | T-07 | 已覆盖 |
| FR-25 | 测试框架与报告 | `process/tdd-policy.md` | ADR-0009 | `tests/scripts/test_runner.ps1`、`tests/scripts/gen_html.js` | `.\test.ps1` 自动发现全部套件并产出 `results.json` + `report.html` | — | 已覆盖 |
| FR-26 | 命令行接口 | `06-low-level-design.md` §7、§2.1 | — | `src/main.c` | `basics/`、`libpath/`、`test.ps1` 参数；`--help` 文案与实现对照 | — | 已覆盖 |
| FR-27 | 规模上限与按需扩容 | `05-high-level-design.md` §3（自举固定数组） | — | `src/util/`、`matumc.mtm` | `limits/test_many_symbols`（5000 结构体 / 枚举常量 / 全局变量 / 函数）、`limits/test_many_literals`（5000 字符串 + 5000 浮点，TC-0011） | T-08 | 部分 |
| FR-28 | 16 位 8086 实模式目标（`--target=8086-rom`） | `06-low-level-design.md` §11 | ADR-0014、ADR-0015、ADR-0013 §5、ADR-0026、ADR-0027 | `src/backend/backend_8086.*`、`src/backend/inline_asm.c`、`src/platform/rom8086/`、`compiler/src/backend_8086.mtm` | `rom8086/`：`smoke`、`emit_loop`、`s2_tables`、`s2_arith`、`s3_ram`、`s3b_seg`、`image`；`compile_error`：`reject_f64`、`reject_i64`、`reject_literal_range`、`reject_local_array`、`reject_local_address`、`reject_data_budget`、`functions/err_fp_8086`（双前端 `function` 类型显式拒绝）；`run`：`data_budget_boundary`（含 0xE001 拒绝面）；x64 侧目标拒绝：`asm/inline_asm_seg_x64`、`asm/inline_asm_far_x64` | T-15（S3c 起：自实现中断服务）；T-19c 函数指针拒绝 | 已覆盖（S3b 子集 + 数据段预算守卫 + 函数指针显式拒绝 + 堆钩子不新增 16 位分配器） |
| FR-29 | 四层代码组织模型（Package / Module / Namespace / Symbol），目标态 | `01-charter.md` §3.3、`05-high-level-design.md` §2、`06-low-level-design.md` §1、`02-glossary.md` §1.1 | ADR-0016、ADR-0018（清单格式与解析边界）、ADR-0019（依赖 spec 与锁文件，Accepted，实现已落地）、ADR-0020（依赖获取编排边界与缓存布局，Accepted，实现已落地——`path:` / `registry:` / `git:` 三条获取分支；ADR-0005 已 Superseded，仍为当前实现）、ADR-0042（版本求解与 SemVer 范围语义，Accepted，2026-12-24 批准；实现已落地——TC-0136 SemVer 比较器与范围解析、TC-0137 求解器与 `--resolve`）、ADR-0045（锁文件写入与 `--locked` / `--frozen`，Accepted，2026-12-25 批准；实现待开卡 TC-0141） | 无（目标未实现；现状仍见 FR-17 / FR-18 行） | 无（每个落地切片须补正例 + 循环依赖/可见性 `compile_error` 断言 + 固定点复验） | T-16（按切片开卡；③ 已收口，① 的清单读取（TC-0029）、锁解析（TC-0030）、spec 语法校验（TC-0031）、源树摘要（TC-0032）、清单/锁一致性（TC-0033）、`path:` 获取（TC-0034）、`registry:` 本地镜像获取（TC-0035）与 `git:` 获取（TC-0036）已落地；版本求解已落地（TC-0136/TC-0137）、传递依赖的 `--resolve` 已由 TC-0138 落地，`--fetch` / `--verify-lock` 由 TC-0139 落地，锁写入已授权（ADR-0045，待实现 TC-0141）；② 多文件模块与三层可见性、④ 三层标准库命名/L1 拆层/freestanding 分层门禁（TC-0132/0133/0134）、⑤ 双前端固定点与切片级一致性复验已落地） | 缺口（目标已立项，② 多文件模块与可见性、③ 分隔符规则、① 只读链路与三条获取分支、④ 三层标准库与分层门禁、⑤ 固定点复验已落地；锁写入（已授权 ADR-0045）及 L2 全量 6 条既有漂移 BUG-043 未闭环） |
| FR-30 | x64 裸机目标（`--target=x64-freestanding`、`--no-runtime`、`--entry`）与 OS 硬件原语（含 volatile 读写内建、原子操作与内存屏障内建），并按 ADR-0030 决策 5 拒绝 `std` 层模块 | `06-low-level-design.md` §2、§3、§7 | ADR-0022、ADR-0023、ADR-0013、ADR-0024、ADR-0025、ADR-0027、ADR-0030、ADR-0032、ADR-0040 | `src/main.c`、`src/module.c`、`src/backend/backend_masm.c`、`src/backend/backend_8086.c`、`src/backend/x64_ir.c`、`src/ir/ir.h`、`src/ir/ir.c`、`src/ir/irgen.c`、`compiler/src/` | `tests/freestanding/` 覆盖 Windows COFF64 与 Linux ELF64 目标生成、宿主胶水边界、SysV C 互操作，以及 TC-0134 的 `core`/`alloc` 正例与 8 条越层 `compile_error` 负例（双前端一致）；`tests/x64_os/`、`tests/os_primitives/` 与 `tests/unsafe/` 保留既有裸机验收 | T-18 已收口；TC-0129 补 Linux C11 freestanding 目标；TC-0134 补分层编译门禁 | 部分（Linux ABI 外部 struct 返回与 macOS 未覆盖；TC-0140 增加 Win64 COFF 用户对象、启动与 syscall 包装的定向测试，KEX 链接由 Tatum 静态 KEX 链接器支持，Linux 独立复验通过，Atalanta 加载/执行/退出已验收） |
| FR-31 | 单态化泛型（`type` 参数化类型别名与泛型函数，单态化） | `05-high-level-design.md` §3 双前端对照、§4 数据流 | ADR-0028 / TC-0099 / TC-0101 | `src/ast.c`、`src/parser.c`、`src/ir/irgen.c`、`src/codegen.c`、`compiler/src/ast.mtm`、`compiler/src/lexer.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm`、`compiler/src/main.mtm` | `tests/generics/`（9 条：3 正例 + 4 `compile_error` 负例 + 2 汇编符号断言 `asm_expect`，C11 与 L2 双前端各跑一遍） | T-19 泛型切片（TC-0099 已交付；TC-0101 补齐直接覆盖） | 已交付（C11 `irgen` 单态化 + L2 codegen 单态化 pass 含泛型函数实例克隆与调用点改写；`__T<8hex>` FNV-1a 确定性经 `test_generic_symbol_a/b` 两次编译汇编断言 `id__Tcaa7f4a5`；`err_infer_type_arg` 双前端 `cannot infer type arguments for generic function`；双前端 9/9；固定点 12 模块一致） |
| FR-32 | 引用类型 `ref(T)` / `mut ref(T)`、只读原始指针 `pointer(immut T)`、通用 `const` 限定符，及 `borrow`/`borrow_mut` 创建语法、引用解引用安全边界与重绑定语义 | `design/architecture.md` §6.2.1、`design/keywords.md` §1.5、`design/design.md` §1.5/§2.3、`design/matum-指针与引用类型设计规范.md` §6（子集关系） | ADR-0033 | `src/lexer.c`、`src/tokens.c`、`src/tokens.h`、`src/ast.c`、`src/parser.c`、`src/ir/irgen.c`、`compiler/src/tokens.mtm`、`compiler/src/ast.mtm`、`compiler/src/parser.mtm`、`compiler/src/codegen_x64.mtm` | `tests/refs/`（15 条：`borrow`/`borrow_mut` 创建、解引用安全边界、重绑定正例 + 非左值/`const` 绑定/裸指针 `unsafe`/`const` 重绑定 `compile_error` 负例，C11 与 L2 双前端各跑一遍） | TC-0107（第一切片）、TC-0108（第二切片，决策 8/9/10）已交付 | 已交付（第一 + 第二切片） |
| FR-33 | 显式分配器契约（`Allocator` trait v1 静态单态化分派，**部分实现**） | `05-high-level-design.md` §3 双前端对照、§4 数据流；`06-low-level-design.md` §4 类型契约 / §6 诊断契约 / §5 命名契约；`design/memory.md` | ADR-0034（Accepted，TC-0115 立项；ADR-0027 静态契约部分已 Superseded）、ADR-0035（Accepted，v1 第一/第二/第三刀） | `src/tokens.{h,c}`、`src/lexer.c`、`src/ast.{h,c}`、`src/parser.{h,c}`、`src/ir/irgen.c`、`compiler/src/{tokens,ast,parser,codegen_x64}.mtm` | `tests/allocator/` 14 条（正例 `test_trait_static_dispatch` 输出 11/22、`test_trait_pointer_return` 输出 1/0、`test_trait_full_allocator_arena` 输出 7/9/16/1/16/2/25（`alloc_raw`+`free_raw`/Sized Free 与纯用户态 Arena 参考实现）、`test_trait_two_allocators` 输出 25/1026、`test_trait_two_type_params` 输出 2029、`test_alloc_layer_vec` 输出 7/9/16/12/16/1/20（`import "alloc"` + `VecCore` 完整生命周期与显式分配器参数）；`compile_error` 负例 `err_missing_impl`、`err_sig_mismatch`、`err_trait_method_body`、`err_trait_as_type`、`err_duplicate_trait`（`duplicate trait 'Allocator'`）、`err_missing_free_raw`、`err_free_raw_sized_mismatch`、`err_missing_allocator_arg`（`cannot infer type arguments for generic function`）），C11 与 L2 双前端各跑一遍 14/14；`--ir` 可见 `consume__Tf22a6288` 内直接 `call alloc_raw`、无 `call.indirect`/虚表；根 `bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点 12 模块 SHA256 一致 | TC-0116 第一刀、TC-0122 第二刀、TC-0124（跨单元导出泛型实例化，`tests/modules/test_generic_cross_module` 输出 42/16/1/24/42）、TC-0125 第三刀（`alloc` 层标准库模块 `src/lib/alloc.mtm` + `VecCore` 容器显式分配器参数 + 未传分配器 `compile_error`）已交付（C11 + L2）；后续切片：`Result(T,E)` 推广（归 FR-34，见 ADR-0036；跨模块 trait 实现缺口 BUG-031 已修复；导出泛型跨模块实例化 BUG-032 第一例已由 TC-0124 修复，第二例跨模块结构体按值返回 sret 已由 TC-0123 修复）；动态擦除须先复审 ADR-0028 | 部分实现（v1 第一/第二/第三刀：trait 声明、`A: Trait` 约束、完整签名族校验（含 `free_raw`/Sized Free）、重复 trait 名诊断、静态单态化分派与 `alloc` 层标准库模块及显式分配器容器 `VecCore` 双前端落地，含纯用户态 Arena 参考实现样例；`Result(T,E)` 推广未实现） |
| FR-34 | 错误处理与 `Result(T,E)` 推广：带负载枚举（判别联合）+ `match` 模式匹配 + `?` 错误传播 | `06-low-level-design.md` §5 类型布局、`design/keywords.md` §关键字、`design/design.md` §枚举/模式匹配 | ADR-0036、ADR-0037、ADR-0038、ADR-0039 | `src/lexer.c`、`src/tokens.{h,c}`、`src/ast.{h,c}`、`src/parser.{h,c}`、`src/module.c`、`src/ir/irgen.c`、`src/codegen.c`、`compiler/src/{tokens,lexer,ast,parser,codegen_x64,backend_8086,main}.mtm`、`src/lib/core.mtm`、`src/lib/alloc.mtm`、`src/lib/buffer.mtm` | S1（`tests/generics/` 正例 `test_payload_enum_option`/`test_payload_enum_either` 与 5 条负例、`tests/datatypes/test_payload_enum`）；S2（ADR-0038 / TC-0127：4 正例 + 10 负例）；S3（ADR-0039 / TC-0128：正例 `test_qmark_basic`、`test_qmark_defer`、`test_qmark_generic`；`compile_error` 负例 `err_qmark_non_result`、`err_qmark_non_result_fn`、`err_qmark_err_type_mismatch`、`err_qmark_aggregate_payload`、`err_qmark_in_defer`；C11 与 L2 双前端 `generics 38/38`、`datatypes 36/36`，`bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 固定点 12 模块 SHA256 一致）；S4（`src/lib/core.mtm` 新增 `AllocError`/`StringError` 与 `Result(T,E)`；`src/lib/alloc.mtm` 使用 `Result(pointer(byte), AllocError)`；`buffer.mtm` 新增 `utf8_validate_result`；定向 `tests/allocator/test_core_result*` 与 `tests/memory/test_utf8_result`/`test_views`） | ADR-0036 S1～S4、ADR-0037 S1（TC-0126）、ADR-0038 S2（TC-0127）、ADR-0039 S3（TC-0128 已交付 `?` 错误传播）；TC-0131 S4 部分迁移 | 部分实现（S1/S2/S3 已在 C11 与 L2 双前端落地；S4 已迁 core 类型与 alloc/UTF-8 新 API，但 L2 自举前端跨模块泛型 enum 实例化缺口 BUG-041 未修、旧 API 全库迁移仍待后续切片） |

## 2. 非功能需求

| 需求 | 摘要 | 设计与契约出处 | ADR | 实现位置 | 测试证据 | 后续任务 | 状态 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| NFR-01 | 同目标输出确定性 | `01-charter.md` §4 P-01、§5 I-05 | ADR-0004、ADR-0040 | 全链路 | Linux `tests/freestanding/test_linux.py` 重复编译汇编逐字节相同；根 `bootstrap.ps1` 的 stage1/stage2 固定点证据见 `plan/status.md` | — | 已覆盖 |
| NFR-02 | 零第三方运行时依赖 | `01-charter.md` §8、`04-tech-selection.md` §3 | ADR-0002 | `CMakeLists.txt` | 构建期审查：无 `find_package` 第三方项、`src/` 无 vendor 目录 | — | 已覆盖 |
| NFR-03 | 跨平台 | `04-tech-selection.md` §2、`05-high-level-design.md` §3、`06-low-level-design.md` §3、`09-operations.md` §2 | ADR-0006、ADR-0040、ADR-0041 | `src/platform/`、`src/backend/`、`bootstrap.sh`、`matumc_linux.mtm`、`compiler/src/` | Windows 既有回归；Linux x86_64 GCC/Tatum C11 后端由 `tests/freestanding/test_linux.py` 验证，Linux L1/L2 自举由 `tests/bootstrap_linux/test.py` 验证；macOS/Mach-O 未实现 | Linux 全量语言套件与 macOS 支持另行立项 | 部分 |
| NFR-04 | 构建可重复 | `04-tech-selection.md` §3 | ADR-0002 | `CMakeLists.txt`、`build.ps1` | `.\build.ps1` 与 `-Release` 均可构建 | — | 已覆盖 |
| NFR-05 | 内存与资源 | `design/memory.md`、`implementation/memory-implementation.md` | — | `src/util/` | 堆侧：`memory/test_alloc`、`test_views`、`test_strbuf`、`test_vec`、`test_bytebuffer`；栈侧：`limits/test_many_statements` 锁住「大栈帧不崩」（BUG-011），`limits/test_big_frame_locals` 锁住逐页探测；TC-0012 后栈帧随「同时在用的变量数」增长而非语句数（6000 语句 16 B，RISK-16 已关闭）。仍未做的是堆侧泄漏的检测工具取证（无 ASAN/valgrind 证据，只靠用例覆盖） | T-08 | 部分 |
| NFR-06 | 诊断可读 | `06-low-level-design.md` §6 | — | 各阶段诊断出口 | 全部 `compile_error` 用例断言中文文案片段 | T-07 | 已覆盖 |
| NFR-07 | 文档与实现一致 | `01-charter.md` §5 I-07 | ADR-0010、ADR-0011 | `docs/`、`tools/` | `python tools/check_docs.py`（含 `--selftest`）；本矩阵无空行 | T-11 | 已覆盖 |
| NFR-08 | 许可合规 | `01-charter.md` §8、`08-security-privacy.md` §5 | — | 根 `LICENSE`/`NOTICE`、`platform/` | 依赖清单审查；无 GPL/LGPL 代码或依赖 | — | 已覆盖 |

## 3. 覆盖缺口与未验证面

不是所有「已覆盖」都等于「等价于需求」——以下是需要持续盯的薄弱点，登记目的是不让人误以为绿了就全对。

| 编号 | 缺口 | 影响的需求 | 处置 | 关联 |
| --- | --- | --- | --- | --- |
| GAP-01 | Linux C11 后端仅有目标回归与 SysV C 互操作覆盖，Linux 全量语言套件及 macOS/Mach-O 未验证 | FR-20、FR-30、NFR-03 | `tests/freestanding/test_linux.py` 锁住当前 Linux 交付边界；Linux 全量套件与 macOS 需另立任务后才能扩展支持声明 | RISK-02 |
| GAP-02 | 自举前端固定数组上限（`tok_*` 65536、`loc_*` 512、`glob_*`/`fn_*` 256）无超限行为约定 | FR-27 | **已收窄（TC-0016，2026-11-17）**：上限表登记在 `06-low-level-design.md` §1.2，全部写入点加容量检查并报 `error: too many … (limit N)`，`bootstrap/stage1_limit_*` 3 条用例锁住 `tok_*`/`loc_*`/`glob_*`；`glob_*`/`fn_*` 256 已不是最先撞到的门槛（TC-0011 实测输入 131071 字节先到）。**剩余**：上限仍是硬编码常量，不随输入规模增长（扩容量需另议 `.bss` 体积与固定点） | RISK-09 |
| GAP-03 | 数组下标越界不做运行期检查（设计上如此） | FR-09 | 在 `08-security-privacy.md` 保持显式声明；不新增检查（属 Non-goal） | — |

### 3.1 已关闭缺口

保留编号与关闭证据，避免历史引用断裂；关闭项不再计入待办。

| 编号 | 原缺口 | 关闭时间 | 关闭证据 |
| --- | --- | --- | --- |
| GAP-04 | `compile_error` 用例的断言颗粒度不齐（部分只断言一句话，未断言行号） | 2026-11-17T17:05:00+08:00 | TC-0013 统一两侧诊断形状（`diag_error` / `diag_begin`），8 条用例断言提到 `文件名:行:`；TC-0014 给 `ASTNode` 加 `line` 字段、`irgen_error_at` 带节点位置、`ast.c` 的 `unknown base struct` 带声明行号，语义类 7 条用例同样断言 `文件名:行:`（class 5、datatypes 2），全部反向验证过「改错行号即 FAIL」 |
| GAP-05 | 固定点（I-05）在协作环境内无法现场复跑：`bootstrap.ps1` 第 78 行的逗号参数列表在宿主包装层下丢参（BUG-005），且 stage0 会连带跑全量测试而被删除护栏中断（BUG-007） | 2026-11-15T14:25:11+08:00 | 两处修复后 `.\bootstrap.ps1 -NoClean` 输出 `native bootstrap OK`，`stage1.asm` 与 `stage2.asm` SHA256 均为 `7300B963E6AF5F384B52DD7F83BB5F67B51ADC6513C1C24198C4A6E914ADA944`（各 1 422 142 字节） |

## 4. 维护规则

1. 新增或修改 `FR-xx` / `NFR-xx`：同一次改动内更新 `03-requirements.md` 与本矩阵，`tools/check_docs.py` 会强制。
2. 新增测试套件：在对应行的「测试证据」列追加，不新建行。
3. 状态从 `缺口` 变为 `已覆盖` 时，必须在交接记录（`.ai/sessions/`）写明是哪条用例关闭了它。
4. 本矩阵不放行数字（用例总数、通过率）。要看数字去 `plan/status.md`。
