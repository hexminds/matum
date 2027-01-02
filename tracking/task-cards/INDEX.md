# Task Cards Index

> 生成物：`python tools/gen_ai_index.py`。**不要手工编辑**——卡片状态改完后重跑生成器。
> 本索引只读 `status` 字段，不改变任何卡的状态。
> 收录 384 张：Done 355、Completed 2、Abandoned 1、Approved 1、Ready 1、Unknown 24。

## By Status

### Done（355）

| Card | Title | Level | Created | Location |
| --- | --- | --- | --- | --- |
| TC-0001 | 移植 lucia 文档与治理框架到 matum | L2 | 2026-11-15 | [TC-0001-governance-framework.md](TC-0001-governance-framework.md) |
| TC-0002 | 修复构建入口的两个安全缺陷（-Clean 白名单化、SDK 路径补齐） | L2 | 2026-11-15 | [TC-0002-build-safety-fixes.md](TC-0002-build-safety-fixes.md) |
| TC-0003 | 修通自举固定点验证（bootstrap 三处缺陷）并关闭 GAP-05 | L2 | 2026-11-15 | [TC-0003-bootstrap-fixed-point.md](TC-0003-bootstrap-fixed-point.md) |
| TC-0004 | 消除编译与测试链路的无超时挂起（BUG-009） | L2 | 2026-11-15T14:58:00+08:00 | [TC-0004-masm-timeout.md](TC-0004-masm-timeout.md) |
| TC-0005 | 为测试运行器超时保护补常驻回归用例 | L1 | 2026-11-15T15:30:00+08:00 | [TC-0005-timeout-regression.md](TC-0005-timeout-regression.md) |
| TC-0006 | stage1.exe 缺失时给出显式告警，避免总数变少被误判为回归 | L1 | 2026-11-15T15:48:00+08:00 | [TC-0006-stage1-warning.md](TC-0006-stage1-warning.md) |
| TC-0007 | 用 MSYS2 的 GNU as 校验 GAS 后端的生成物 | L1 | 2026-11-15T16:14:00+08:00 | [TC-0007-gas-assembler-check.md](TC-0007-gas-assembler-check.md) |
| TC-0008 | 修 verify.ps1 假绿 —— build.ps1 吞掉测试退出码 | L1 | 2026-11-15T17:05:00+08:00 | [TC-0008-verify-exit-code.md](TC-0008-verify-exit-code.md) |
| TC-0009 | 用 MSYS2 的 mingw64 GCC 重建 matumc 并跑全套件 | L1 | 2026-11-15T17:45:00+08:00 | [TC-0009-gcc-toolchain-check.md](TC-0009-gcc-toolchain-check.md) |
| TC-0010 | 大栈帧缺少栈探测导致 AV（Windows） | L1 | 2026-11-16T01:30:00+08:00 | [TC-0010-stack-probe.md](TC-0010-stack-probe.md) |
| TC-0011 | limits 规模用例提升到 5000 并关闭 G2「5000 符号 / 5000 字面量」 | L1 | 2026-11-16T01:44:00+08:00 | [TC-0011-limits-scale-5000.md](TC-0011-limits-scale-5000.md) |
| TC-0012 | 栈槽复用：按活跃区间分配临时值槽位，消除帧线性膨胀 | L1 | 2026-11-16T02:15:00+08:00 | [TC-0012-stack-slot-reuse.md](TC-0012-stack-slot-reuse.md) |
| TC-0013 | 诊断格式统一：文件:行[:列]: error: 原因（T-07） | L2 | 2026-11-17T16:19:14+08:00 | [TC-0013-diagnostic-format.md](TC-0013-diagnostic-format.md) |
| TC-0014 | 语义诊断带位置：给 AST 节点加行号，关闭 GAP-04 剩余项 | L2 | 2026-11-17T16:52:00+08:00 | [TC-0014-semantic-diag-location.md](TC-0014-semantic-diag-location.md) |
| TC-0016 | 自举前端固定数组上限登记与超限显式终止（T-08） | L1 | 2026-11-17 | [TC-0016-bootstrap-array-limits.md](TC-0016-bootstrap-array-limits.md) |
| TC-0017 | 模块阶段诊断补行号，收口 G2 的「compile_error 全部带行号断言」 | L1 | 2026-11-17 | [TC-0017-module-diag-lines.md](TC-0017-module-diag-lines.md) |
| TC-0018 | S1 探针：matum 产出可启动 16 位 ROM，并在 Bochs 里留下可比对证据 | L3 | 2026-11-18 | [TC-0018-rom8086-s1-probe.md](TC-0018-rom8086-s1-probe.md) |
| TC-0019 | S2 指令覆盖：宽度细分、ROM 只读全局数组/指针、算术与位运算全通，测试脚本迁 Python | L2 | 2026-11-18 | [TC-0019-rom8086-s2-coverage.md](TC-0019-rom8086-s2-coverage.md) |
| TC-0020 | S3a 可写 RAM 数据段：DS/SS = 0x1000、数据镜像启动拷贝、全局可写、ROM 校验和定稿 | L2 | 2026-11-18 | [TC-0020-rom8086-s3a-writable-ram.md](TC-0020-rom8086-s3a-writable-ram.md) |
| TC-0021 | S3b 跨段访问与 ROM 例程调用：asm 段超越、远立即数、调 VGA POST 装 IVT、文本显存 | L2 | 2026-11-18 | [TC-0021-rom8086-s3b-segment-override.md](TC-0021-rom8086-s3b-segment-override.md) |
| TC-0022 | 未定义标识符在语义阶段报错，不再发 `mtm_g_xxx` 交给汇编器 | L2 | 2026-12-10 | [TC-0022-undefined-ident-diagnostic.md](TC-0022-undefined-ident-diagnostic.md) |
| TC-0023 | 8086 ROM 目标的数据段预算守卫（镜像 + 栈同处 64KB，超限编译期拒绝） | L2 | 2026-12-10 | [TC-0023-rom8086-data-budget-guard.md](TC-0023-rom8086-data-budget-guard.md) |
| TC-0024 | 词法层新增 TOK_SCOPE（::），双冒号优先于单冒号 | L2 | 2026-12-11 | [TC-0024-scope-token.md](TC-0024-scope-token.md) |
| TC-0025 | C 前端支持 :: 静态限定链与 . 成员链，兼容期给迁移提示 | L2 | 2026-12-11 | [TC-0025-cfrontend-scope-resolution.md](TC-0025-cfrontend-scope-resolution.md) |
| TC-0026 | 自举前端同步支持 :: 词法与解析，双前端同口径并复验固定点 | L2 | 2026-12-11 | [TC-0026-bootstrap-scope-support.md](TC-0026-bootstrap-scope-support.md) |
| TC-0027 | 存量源码迁移 :: 限定名（枚举变体与别名限定），不动 module 名 | L2 | 2026-12-11 | [TC-0027-migrate-qualified-names.md](TC-0027-migrate-qualified-names.md) |
| TC-0028 | 兼容期收口：旧 . 限定名升为错误，目标态文档转正 | L2 | 2026-12-11 | [TC-0028-compat-exit.md](TC-0028-compat-exit.md) |
| TC-0029 | T-16 ①a：matum.toml 受限清单解析与 --manifest CLI 入口 | L2 | 2026-12-11 | [TC-0029-manifest-toml-parser.md](TC-0029-manifest-toml-parser.md) |
| TC-0030 | T-16 ①b：matum.lock v1 解析与 --lock CLI 入口 | L2 | 2026-12-11 | [TC-0030-lockfile-parser.md](TC-0030-lockfile-parser.md) |
| TC-0031 | T-16 ①c：依赖 spec 语法校验与 --check-specs 入口 | L2 | 2026-12-11 | [TC-0031-dependency-spec-validation.md](TC-0031-dependency-spec-validation.md) |
| TC-0032 | T-16 ①d：Package 源树摘要计算与 --checksum 入口 | L2 | 2026-12-11 | [TC-0032-tree-checksum.md](TC-0032-tree-checksum.md) |
| TC-0033 | T-16 ①e：清单与锁文件一致性校验与 --verify-lock 入口 | L2 | 2026-12-11 | [TC-0033-manifest-lock-verify.md](TC-0033-manifest-lock-verify.md) |
| TC-0034 | T-16 ①f：path: 依赖获取编排与 --fetch 入口 | L2 | 2026-12-11 | [TC-0034-fetch-path-orchestration.md](TC-0034-fetch-path-orchestration.md) |
| TC-0035 | registry 本地镜像获取 + 缓存骨架（.matum/deps/<key>） | L2 | 2026-12-12 | [TC-0035-registry-cache.md](TC-0035-registry-cache.md) |
| TC-0042 | Implement multi-file Module aggregation, DAG validation, and 3-tier visibility (T-16 Slice 2) | L2 | 2026-12-15 | [TC-0042-multi-file-module-and-visibility.md](TC-0042-multi-file-module-and-visibility.md) |
| TC-0043 | Separate per-module .obj compilation, .mtmi emission, and tatum/tatum-link multi-object linking | L2 | 2026-12-15 | [TC-0043-separate-module-obj-and-mtmi.md](TC-0043-separate-module-obj-and-mtmi.md) |
| TC-0044 | Logical namespace decoupling, contextual use imports, and cross-module globals (T-16 Slice 3) | L2 | 2026-12-15 | [TC-0044-logical-namespace-and-use.md](TC-0044-logical-namespace-and-use.md) |
| TC-0045 | Implement deterministic defer cleanup statement (Phase B Slice 1) | L2 | 2026-12-15 | [TC-0045-defer-deterministic-cleanup.md](TC-0045-defer-deterministic-cleanup.md) |
| TC-0046 | Implement #[layout(auto/C/packed)] struct layouts and size_of(T) (Phase B Slice 2) | L2 | 2026-12-15 | [TC-0046-struct-layout-and-sizeof.md](TC-0046-struct-layout-and-sizeof.md) |
| TC-0047 | Implement static_assert(cond), align_of(T), and offset_of(Struct, field) | L2 | 2026-12-15 | [TC-0047-static-assert-align-and-offset.md](TC-0047-static-assert-align-and-offset.md) |
| TC-0048 | Implement #[must_use] attribute and wildcard discard (let _ = expr;) | L2 | 2026-12-15 | [TC-0048-must-use-and-discard.md](TC-0048-must-use-and-discard.md) |
| TC-0049 | Implement Phase 1 bootstrap OS primitives (CLI args, file I/O, child process exec) | L2 | 2026-12-15 | [TC-0049-bootstrap-os-primitives.md](TC-0049-bootstrap-os-primitives.md) |
| TC-0050 | Implement T-17 Phase 2 compiler/ multi-module package scaffold (diag, tokens, lexer, driver) | L2 | 2026-12-15 | [TC-0050-compiler-pkg-lexer.md](TC-0050-compiler-pkg-lexer.md) |
| TC-0051 | Implement T-17 Phase 2 ast and parser modules in compiler/ | L2 | 2026-12-15 | [TC-0051-compiler-pkg-ast-parser.md](TC-0051-compiler-pkg-ast-parser.md) |
| TC-0052 | Implement T-17 Phase 2 codegen_x64 module and end-to-end tatum compilation in compiler/ | L2 | 2026-12-15 | [TC-0052-compiler-pkg-codegen-x64.md](TC-0052-compiler-pkg-codegen-x64.md) |
| TC-0053 | Implement structs, pointers, arrays, globals, externs, and defer in compiler/ codegen_x64 | L2 | 2026-12-15 | [TC-0053-compiler-pkg-structs-ptrs-defer.md](TC-0053-compiler-pkg-structs-ptrs-defer.md) |
| TC-0054 | Implement >4 args Win64 ABI, size_of/align_of, and String primitives in compiler/ | L2 | 2026-12-15 | [TC-0054-compiler-pkg-abi-sizeof-strings.md](TC-0054-compiler-pkg-abi-sizeof-strings.md) |
| TC-0055 | Support direct -o tatum pipeline and multi-file .obj compilation in compiler/ | L2 | 2026-12-15 | [TC-0055-compiler-pkg-multifile-direct.md](TC-0055-compiler-pkg-multifile-direct.md) |
| TC-0056 | Achieve L2 multi-module self-compilation & fixed point for compiler/ (T-17 Phase 3) | L2 | 2026-12-15 | [TC-0056-compiler-pkg-self-compile.md](TC-0056-compiler-pkg-self-compile.md) |
| TC-0057 | Implement enum, #[layout], #[must_use], static_assert, and radix literals in compiler/ | L2 | 2026-12-15 | [TC-0057-compiler-pkg-modern-features.md](TC-0057-compiler-pkg-modern-features.md) |
| TC-0058 | Implement native --manifest matum.toml package compilation in compiler/ (T-17 Phase 4) | L2 | 2026-12-15 | [TC-0058-compiler-pkg-manifest-driver.md](TC-0058-compiler-pkg-manifest-driver.md) |
| TC-0059 | Integrate L2 multi-module compiler/ bootstrap into bootstrap.ps1 (T-17 Phase 4) | L2 | 2026-12-15 | [TC-0059-bootstrap-l2-integration.md](TC-0059-bootstrap-l2-integration.md) |
| TC-0060 | Implement #[naked] and #[interrupt] function attributes for x64 and 8086-rom (T-15 S3c / Phase C) | L2 | 2026-12-15 | [TC-0060-naked-and-interrupt.md](TC-0060-naked-and-interrupt.md) |
| TC-0061 | Fix L2 cross-module String return type in print/println and basics gaps (B0) | L2 | 2026-12-15 | [TC-0061-l2-diag-and-basics.md](TC-0061-l2-diag-and-basics.md) |
| TC-0062 | Implement L2 multimod DAG checks, visibility, .mtmi emit, and use namespace resolution (B1) | L2 | 2026-12-15 | [TC-0062-l2-multimod-and-use.md](TC-0062-l2-multimod-and-use.md) |
| TC-0063 | Implement L2 asm { ... }, #[naked], and #[interrupt] in compiler/ (B2a) | L2 | 2026-12-15 | [TC-0063-l2-asm-naked-interrupt.md](TC-0063-l2-asm-naked-interrupt.md) |
| TC-0064 | Implement L2 function overload resolution and name mangling in compiler/ (B2b) | L2 | 2026-12-15 | [TC-0064-l2-function-overloads.md](TC-0064-l2-function-overloads.md) |
| TC-0065 | Implement L2 defer escape checks, layout target check, and offset_of (B2c) | L2 | 2026-12-15 | [TC-0065-l2-defer-and-layout.md](TC-0065-l2-defer-and-layout.md) |
| TC-0066 | Implement L2 strings builtins (str_eq, str_slice, puts), string alias, and \u/\U UTF-8 escapes (B2d) | L2 | 2026-12-15 | [TC-0066-l2-strings-and-unicode.md](TC-0066-l2-strings-and-unicode.md) |
| TC-0067 | Implement L2 arrays builtins (memory_*, byte_buffer_*), pointer(T)[N], and pointer arithmetic (B2e) | L2 | 2026-12-15 | [TC-0067-l2-arrays-and-pointers.md](TC-0067-l2-arrays-and-pointers.md) |
| TC-0068 | Align L2 literal diagnostics and --tokens dump for basics suite (B2f) | L2 | 2026-12-15 | [TC-0068-l2-basics-diags-and-tokens.md](TC-0068-l2-basics-diags-and-tokens.md) |
| TC-0079 | L2 自举编译器模块符号确定性修饰（消除跨单元重定义） | L2 | 2026-12-15 | [TC-0079-l2-module-symbol-mangling.md](TC-0079-l2-module-symbol-mangling.md) |
| TC-0080 | L2 自举编译器静态限定名与 import 别名解析 | L2 | 2026-12-15 | [TC-0080-l2-qualified-name-resolution.md](TC-0080-l2-qualified-name-resolution.md) |
| TC-0081 | L2 自举编译器模块编译期诊断与 parser 收口 | L2 | 2026-12-15 | [TC-0081-l2-compiletime-module-diagnostics.md](TC-0081-l2-compiletime-module-diagnostics.md) |
| TC-0082 | L2 自举编译器移植 manifest、depspec 与 lockfile 解析校验 | L2 | 2026-12-15 | [TC-0082-l2-pkg-manifest-depspec-lockfile.md](TC-0082-l2-pkg-manifest-depspec-lockfile.md) |
| TC-0083 | L2 自举编译器移植 sha256、checksum 与 depverify | L2 | 2026-12-15 | [TC-0083-l2-pkg-checksum-and-depverify.md](TC-0083-l2-pkg-checksum-and-depverify.md) |
| TC-0084 | L2 自举编译器移植 fetch (path/registry/git) 与 CLI 收尾 | L2 | 2026-12-15 | [TC-0084-l2-pkg-fetch-and-cli.md](TC-0084-l2-pkg-fetch-and-cli.md) |
| TC-0085 | L2 自举编译器 --ast 转储与 HLD 双前端对照表同步 | L2 | 2026-12-15 | [TC-0085-l2-ast-dump-and-hld-sync.md](TC-0085-l2-ast-dump-and-hld-sync.md) |
| TC-0086 | L2 自举编译器移植 --target=8086-rom 后端与 NASM ROM 封装 | L2 | 2026-12-16 | [TC-0086-l2-backend-8086-rom.md](TC-0086-l2-backend-8086-rom.md) |
| TC-0088 | T-18a 实现 --target=x64-freestanding 与 --no-runtime（双前端对齐） | L2 | 2026-12-16 | [TC-0088-x64-freestanding-target.md](TC-0088-x64-freestanding-target.md) |
| TC-0089 | T-18b/c/d：Tatum 16→32→64 引导器、Matum x64 内核与命令行解释器（Bochs 验证） | L2 | 2026-12-16 | [TC-0089-x64-os-boot-kernel-and-shell.md](TC-0089-x64-os-boot-kernel-and-shell.md) |
| TC-0090 | T-18 收口：L2 自举前端编译 x64 内核 String ABI 对齐 + tatum iretq 跨仓交接 | L2 | 2026-12-16 | [TC-0090-t18-string-abi-and-iretq-handoff.md](TC-0090-t18-string-abi-and-iretq-handoff.md) |
| TC-0092 | T-19 ① volatile 读写内建（volatile_read / volatile_write） | L2 | 2026-12-17 | [TC-0092-t19-volatile-access-builtins.md](TC-0092-t19-volatile-access-builtins.md) |
| TC-0093 | T-19 ① 原子操作与内存屏障内建（seq_cst 最小集） | L2 | 2026-12-17 | [TC-0093-t19-atomic-and-barrier-builtins.md](TC-0093-t19-atomic-and-barrier-builtins.md) |
| TC-0094 | T-20a 统一异常跳板与诊断转储（#PF/#GP/#DF 寄存器/CR2 转储） | L1 | 2026-12-17 | [TC-0094-t20a-unified-exception-stub.md](TC-0094-t20a-unified-exception-stub.md) |
| TC-0095 | T-20b 物理页帧分配器（PMM）：E820 位图分配器 + Shell mem/pmmtest 增强 | L1 | 2026-12-17 | [TC-0095-t20b-physical-memory-manager.md](TC-0095-t20b-physical-memory-manager.md) |
| TC-0096 | T-20c ① VMM 动态映射/解映射（vmm_map_page/vmm_unmap_page + invlpg + vmmtest + Bochs #PF CR2 验收） | L1 | 2026-12-17 | [TC-0096-t20c-vmm-dynamic-mapping.md](TC-0096-t20c-vmm-dynamic-mapping.md) |
| TC-0097 | T-19c 受限函数指针（function 类型 + address(fn) 取址 + fp(args) 间接调用，双前端同步） | L2 | 2026-12-18 | [TC-0097-t19c-restricted-function-pointers.md](TC-0097-t19c-restricted-function-pointers.md) |
| TC-0098 | T-19d 堆钩子契约（malloc/realloc/free 保留符号 + new/delete/String 接线 + 未提供分配器诊断，双前端同步） | L2 | 2026-12-18 | [TC-0098-t19d-heap-hook-contract.md](TC-0098-t19d-heap-hook-contract.md) |
| TC-0101 | T-19e 泛型直接覆盖（跨编译单元实例符号确定性 + 实参无法推断负例 + L2 泛型函数单态化对齐） | L2 | 2026-12-19 | [TC-0101-t19e-generics-direct-coverage.md](TC-0101-t19e-generics-direct-coverage.md) |
| TC-0102 | C1 第一切片——Block-Argument SSA IR 数据结构与 --ssa 观察器 | L3 | 2026-12-19 | [TC-0102-c1-block-argument-ssa-ir.md](TC-0102-c1-block-argument-ssa-ir.md) |
| TC-0103 | C1 第二切片——irgen 直出 SSA（双发射，受控子集） | L3 | 2026-12-19 | [TC-0103-c1-irgen-direct-ssa.md](TC-0103-c1-irgen-direct-ssa.md) |
| TC-0104 | C1 第三切片——irgen 直出 SSA（标量完备化：浮点 + 一元运算 + 类型转换） | L3 | 2026-12-19 | [TC-0104-c1-irgen-ssa-scalar.md](TC-0104-c1-irgen-ssa-scalar.md) |
| TC-0105 | C1 第四切片——irgen 直出 SSA（控制流与指针标量流：指针 + 调用 + 循环 + 逻辑短路） | L3 | 2026-12-20 | [TC-0105-c1-irgen-ssa-control-flow.md](TC-0105-c1-irgen-ssa-control-flow.md) |
| TC-0106 | C4 第一切片——`unsafe` 边界（显式 `unsafe` 块/函数标记 + unsafe 上下文检查，双前端同步） | L3 | 2026-12-20 | [TC-0106-c4-unsafe-boundary.md](TC-0106-c4-unsafe-boundary.md) |
| TC-0107 | 引用类型 ref(T)/mut ref(T)、只读原始指针 pointer(immut T) 与 const 限定符 第一切片（双前端同步） | L3 | 2026-12-21 | [TC-0107-reference-types.md](TC-0107-reference-types.md) |
| TC-0108 | 引用类型第二切片——borrow/borrow_mut 创建语法、引用解引用安全边界与重绑定语义（双前端同步） | L3 | 2026-12-21 | [TC-0108-reference-types-s2.md](TC-0108-reference-types-s2.md) |
| TC-0109 | C1 第五切片——irgen 直出 SSA（聚合类型：数组下标 + 结构体字段 + 结构体值拷贝） | L3 | 2026-12-21 | [TC-0109-c1-irgen-ssa-aggregates.md](TC-0109-c1-irgen-ssa-aggregates.md) |
| TC-0110 | C1 第六切片——irgen 直出 SSA（String by-value + new/delete + 原子/易变内建） | L3 | 2026-12-21 | [TC-0110-c1-irgen-ssa-string-newdelete-atomic.md](TC-0110-c1-irgen-ssa-string-newdelete-atomic.md) |
| TC-0111 | 修复 L2 自举前端函数指针返回类型的 pointer(...) 解析缺口（trait Allocator 前置切片） | L2 | 2026-12-21 | [TC-0111-l2-fnptr-pointer-return-parse.md](TC-0111-l2-fnptr-pointer-return-parse.md) |
| TC-0112 | 修复 L2 函数指针返回 pointer(T) 参与重载取址消歧时返回 tag 漏匹配（BUG-022） | L2 | 2026-12-21 | [TC-0112-l2-fnptr-overload-pointer-return-tag.md](TC-0112-l2-fnptr-overload-pointer-return-tag.md) |
| TC-0113 | 修复 L2 函数指针参数含 pointer(T) 时错选重载与误计参数个数（BUG-023） | L2 | 2026-12-21 | [TC-0113-l2-fnptr-composite-param.md](TC-0113-l2-fnptr-composite-param.md) |
| TC-0114 | 修复 C11 函数指针实参类型不匹配诊断的静态缓冲区复用（BUG-024） | L1 | 2026-12-21 | [TC-0114-c11-fp-arg-diag-buffer.md](TC-0114-c11-fp-arg-diag-buffer.md) |
| TC-0115 | 批准 ADR-0034 并履行批后文档义务（Allocator trait v1 静态单态化契约立项） | L2 | 2026-12-21T21:54:00+08:00 | [TC-0115-adr0034-accept-and-followups.md](TC-0115-adr0034-accept-and-followups.md) |
| TC-0116 | v1 第一刀：trait 声明、签名注册与静态单态化分派 | L3 | 2026-12-21T22:12:00+08:00 | [TC-0116-allocator-trait-v1-slice1.md](TC-0116-allocator-trait-v1-slice1.md) |
| TC-0117 | 修复 L2 前端数组名与全局指针的 + 指针算术不按元素大小缩放（BUG-025） | L2 | 2026-12-21 | [TC-0117-l2-array-ptr-arith-scale.md](TC-0117-l2-array-ptr-arith-scale.md) |
| TC-0118 | 修复 L2 前端 int + pointer/array 操作数顺序按右侧指针缩放（BUG-026） | L2 | 2026-12-21T23:24:00+08:00 | [TC-0118-l2-int-plus-ptr-order.md](TC-0118-l2-int-plus-ptr-order.md) |
| TC-0119 | 修复 git 套件夹具非幂等导致同进程二次运行 commit 失败（BUG-021） | L1 | 2026-12-21T23:30:00+08:00 | [TC-0119-git-fixture-idempotent.md](TC-0119-git-fixture-idempotent.md) |
| TC-0120 | 修复 L2 前端 fn_node 表按指针大小分配导致大符号表堆越界（BUG-027） | L2 | 2026-12-22T00:08:00+08:00 | [TC-0120-l2-fn-node-alloc-scale.md](TC-0120-l2-fn-node-alloc-scale.md) |
| TC-0121 | 对齐 L2 函数指针诊断文案、兼容 --ssa 组合转储并跳过 C11 专属 ir_ssa 套件（BUG-028/029/030） | L2 | 2026-12-22T00:49:00+08:00 | [TC-0121-l2-fp-diag-and-dump-compat.md](TC-0121-l2-fp-diag-and-dump-compat.md) |
| TC-0122 | allocator trait v1 第二刀：完整签名族校验、重复 trait 名诊断与纯用户态 Arena 参考实现 | L2 | 2026-12-22T01:05:00+08:00 | [TC-0122-allocator-trait-v1-slice2.md](TC-0122-allocator-trait-v1-slice2.md) |
| TC-0123 | L2 跨单元外部函数返回契约解析（无别名 import 的结构体按值返回 sret，BUG-032 前半） | L2 | 2026-12-22T07:30:00+08:00 | [TC-0123-l2-cross-unit-sret.md](TC-0123-l2-cross-unit-sret.md) |
| TC-0124 | L2 跨单元导出泛型实例化（BUG-032 第一例） | L2 | 2026-12-22T10:05:00+08:00 | [TC-0124-l2-cross-unit-generic-inst.md](TC-0124-l2-cross-unit-generic-inst.md) |
| TC-0125 | allocator trait v1 第三刀：alloc 层标准库模块与显式分配器容器（VecCore） | L2 | 2026-12-22T02:30:00+08:00 | [TC-0125-allocator-trait-v1-slice3-alloc-layer.md](TC-0125-allocator-trait-v1-slice3-alloc-layer.md) |
| TC-0126 | Result 推广 S1：带负载枚举（enum 泛型参数、变体负载与构造表达式） | L3 | 2026-12-23T10:30:00+08:00 | [TC-0126-result-s1-payload-enum.md](TC-0126-result-s1-payload-enum.md) |
| TC-0127 | Result 推广 S2：match 模式匹配（变体解构、绑定与穷尽性检查） | L3 | 2026-12-23T14:00:00+08:00 | [TC-0127-result-s2-match.md](TC-0127-result-s2-match.md) |
| TC-0128 | Result 推广 S3：? 错误传播（后缀 ? 运算符、Err 早退与 defer LIFO） | L3 | 2026-12-23T16:00:00+08:00 | [TC-0128-result-s3-question-mark.md](TC-0128-result-s3-question-mark.md) |
| TC-0129 | Linux C11 前端生成 x64-freestanding ELF64 目标 | L3 | 2026-12-23 | [TC-0129-linux-x64-freestanding.md](TC-0129-linux-x64-freestanding.md) |
| TC-0130 | Linux L1/L2 自举默认使用 Tatum 原生语法 | L2 | 2026-12-23 | [TC-0130-linux-tatum-native-bootstrap.md](TC-0130-linux-tatum-native-bootstrap.md) |
| TC-0131 | Result 推广 S4：core 层迁移与错误码枚举化 | L3 | 2026-12-23 | [TC-0131-result-s4-core-migration.md](TC-0131-result-s4-core-migration.md) |
| TC-0132 | T-16 ④：三层标准库命名空间分离（core/alloc/std） | L2 | 2026-12-24 | [TC-0132-t16-4-stdlib-namespace-separation.md](TC-0132-t16-4-stdlib-namespace-separation.md) |
| TC-0133 | memory.mtm L1 堆原语拆分至 alloc.heap 预置模块 | L2 | 2026-12-24 | [TC-0133-memory-l1-heap-split.md](TC-0133-memory-l1-heap-split.md) |
| TC-0134 | T-16 ④ 分层编译门禁（x64-freestanding 拒绝 std 层）与 I-06 用例 | L2 | 2026-12-24 | [TC-0134-freestanding-layer-gate.md](TC-0134-freestanding-layer-gate.md) |
| TC-0135 | BUG-043 第一刀：L2 跨模块泛型模板传递可见性（预置/传递导入） | L2 | 2026-12-24 | [TC-0135-l2-generic-template-transitive.md](TC-0135-l2-generic-template-transitive.md) |
| TC-0136 | SemVer 比较器与版本范围表达式解析（ADR-0042 D1/D2） | L2 | 2026-12-24 | [TC-0136-semver-comparator-and-range-parse.md](TC-0136-semver-comparator-and-range-parse.md) |
| TC-0137 | 依赖求解器（候选枚举 + 三层算法）与 `--resolve` 只读输出（ADR-0042 D3–D7） | L2 | 2026-12-24 | [TC-0137-dep-resolver-and-resolve-cli.md](TC-0137-dep-resolver-and-resolve-cli.md) |
| TC-0139 | --fetch 与 --verify-lock 依赖闭包 | L2 | 2026-12-25 | [TC-0139-fetch-verify-closure.md](TC-0139-fetch-verify-closure.md) |
| TC-0141 | --update-lock 锁写入与 --locked / --frozen 只读构建开关 | L2 | 2026-12-25 | [TC-0141-lock-writing-and-locked-frozen.md](TC-0141-lock-writing-and-locked-frozen.md) |
| TC-0142 | Phase 1 SemVer 规范正确性与 ADR-0042 D8 候选诊断（SL-01～SL-04） | L2 | 2026-12-25 | [TC-0142-semver-validity-and-diagnostics.md](TC-0142-semver-validity-and-diagnostics.md) |
| TC-0143 | Phase 2 求解器与锁写入稳健性（SL-05～SL-07） | L2 | 2026-12-25 | [TC-0143-resolver-robustness.md](TC-0143-resolver-robustness.md) |
| TC-0144 | Phase 3 边界与持久化硬化（SL-09～SL-12） | L2 | 2026-12-25 | [TC-0144-boundary-and-durability-hardening.md](TC-0144-boundary-and-durability-hardening.md) |
| TC-0145 | 修复 BUG-046 depclosure/resolve 版本串静默截断 | L2 | 2026-12-25 | [TC-0145-fix-bug046-version-truncation.md](TC-0145-fix-bug046-version-truncation.md) |
| TC-0146 | 收口 BUG-046 同源截断点（depclosure / resolve / fetch 标识、源键与路径拼接） | L2 | 2026-12-25 | [TC-0146-same-source-truncation-sites.md](TC-0146-same-source-truncation-sites.md) |
| TC-0147 | 修复 BUG-047：main.c 的 registry 根来源与配置读取改为检长诊断 | L2 | 2026-12-25 | [TC-0147-fix-bug047-registry-root-truncation.md](TC-0147-fix-bug047-registry-root-truncation.md) |
| TC-0148 | 修复 BUG-048：main.c 的库路径、配置路径与锁/运行时路径改为检长诊断 | L2 | 2026-12-25 | [TC-0148-fix-bug048-main-path-truncation.md](TC-0148-fix-bug048-main-path-truncation.md) |
| TC-0149 | 修复 BUG-049：main.c 构建产物输出路径与派生默认名改为检长诊断 | L2 | 2026-12-25 | [TC-0149-fix-bug049-main-output-path-buffers.md](TC-0149-fix-bug049-main-output-path-buffers.md) |
| TC-0150 | 修复 BUG-050：平台层默认产物名与内部路径拼接改为检长诊断 | L2 | 2026-12-25 | [TC-0150-fix-bug050-platform-path-truncation.md](TC-0150-fix-bug050-platform-path-truncation.md) |
| TC-0151 | 方案 A：main.c 的 OS 路径失败点追加 Windows MAX_PATH 提示（BUG-051） | L2 | 2026-12-25 | [TC-0151-windows-max-path-failure-hint.md](TC-0151-windows-max-path-failure-hint.md) |
| TC-0152 | T1a：core.memory 零堆 UTF-8 原语集（标量负载部分） | L2 | 2026-12-25 | [TC-0152-t1a-core-zero-heap-utf8-primitives.md](TC-0152-t1a-core-zero-heap-utf8-primitives.md) |
| TC-0153 | T0 ①：带负载枚举的聚合负载（构造复制、match 绑定/聚合臂结果、? 传播） | L2 | 2026-12-25 | [TC-0153-aggregate-payload-match-and-qmark.md](TC-0153-aggregate-payload-match-and-qmark.md) |
| TC-0154 | T1b：core.memory 落地零堆 str_slice_checked | L2 | 2026-12-25 | [TC-0154-t1b-str-slice-checked.md](TC-0154-t1b-str-slice-checked.md) |
| TC-0155 | T2：CStr 双向转换 API 与 alloc 层 CString | L2 | 2026-12-25 | [TC-0155-t2-cstr-cstring-compat.md](TC-0155-t2-cstr-cstring-compat.md) |
| TC-0156 | 修复 BUG-056：C11 跨模块预注册导入结构体（泛型类型实参） | L2 | 2026-12-25 | [TC-0156-bug056-imported-struct-type-args.md](TC-0156-bug056-imported-struct-type-args.md) |
| TC-0157 | 修复 BUG-054：C11 带负载枚举按值作函数参数丢负载 | L2 | 2026-12-25 | [TC-0157-bug054-payload-enum-by-value-param.md](TC-0157-bug054-payload-enum-by-value-param.md) |
| TC-0158 | 修复 BUG-055：L2 expr_type_tag 对 dereference 误判为指针类型 | L2 | 2026-12-25 | [TC-0158-bug055-l2-deref-type-tag.md](TC-0158-bug055-l2-deref-type-tag.md) |
| TC-0159 | 修复 BUG-057：L2 带负载枚举按值实参物化与按值参数整块复制缺口 | L2 | 2026-12-25 | [TC-0159-bug057-l2-payload-enum-by-value.md](TC-0159-bug057-l2-payload-enum-by-value.md) |
| TC-0160 | T0②：core 层 Option(T) 与泛型 Slice(T) 共存落地及 L2 嵌套泛型类型实参 | L2 | 2026-12-25 | [TC-0160-t0b-core-option-generic-slice.md](TC-0160-t0b-core-option-generic-slice.md) |
| TC-0161 | T0③ 落地 #[packed] / #[align(N)] 与裸 struct 默认布局统一，并批准 ADR-0047 | L2 | 2026-12-25 | [TC-0161-packed-align-default-layout.md](TC-0161-packed-align-default-layout.md) |
| TC-0162 | 落地 extern let 外部数据符号声明（ADR-0047 S1+S4 同卡双前端） | L2 | 2026-12-25 | [TC-0162-extern-let-dual-frontend.md](TC-0162-extern-let-dual-frontend.md) |
| TC-0163 | 修复 BUG-065：L2 结构体字段注册与共享字段/名字池固定上限改按需扩容 | L2 | 2026-12-25 | [TC-0163-struct-field-pool-growth.md](TC-0163-struct-field-pool-growth.md) |
| TC-0165 | 修复 BUG-066：L2 expr_agg_ref 未识别模块限定枚举变体常量 | L2 | 2026-12-26 | [TC-0165-bug066-l2-qualified-enum-variant-payload.md](TC-0165-bug066-l2-qualified-enum-variant-payload.md) |
| TC-0166 | Tri-repo governance Wave E alignment in matum | L1 | 2026-12-26 | [TC-0166-tri-repo-wave-e-alignment.md](TC-0166-tri-repo-wave-e-alignment.md) |
| TC-0167 | Add Matum getting-started, tri-repo overview, and 8-step dev-test playbook | L0 | 2026-12-26 | [TC-0167-onboarding-and-8-step-playbook.md](TC-0167-onboarding-and-8-step-playbook.md) |
| TC-0168 | TC-0168 extern let S2：只读外部符号与链接脚本纯地址符号（ADR-0047 D7 S2） | - | - | [TC-0168-extern-let-s2.md](TC-0168-extern-let-s2.md) |
| TC-0169 | 修复 BUG-067：L2 驱动层进程级临时目录隔离 | L2 | 2026-12-26 | [TC-0169-bug067-l2-temp-isolation.md](TC-0169-bug067-l2-temp-isolation.md) |
| TC-0170 | 修复 BUG-068：L2 代码生成 return 的 defer 保存改用帧槽 | L2 | 2026-12-26 | [TC-0170-bug068-l2-defer-return-stack-align.md](TC-0170-bug068-l2-defer-return-stack-align.md) |
| TC-0171 | 修复 BUG-069：L2 跨调用暂存改为 16 字节相位槽 | L2 | 2026-12-26 | [TC-0171-bug069-l2-stack-phase.md](TC-0171-bug069-l2-stack-phase.md) |
| TC-0172 | 落地 ADR-0051：panic 与 #[panic_handler]（S1 属性面 → S2 运行期 → S3 目标边界） | L2 | 2026-12-26 | [TC-0172-panic-and-panic-handler.md](TC-0172-panic-and-panic-handler.md) |
| TC-0173 | 修复 BUG-070：C11 manifest 多单元包下跨单元的 #[panic_handler] 对其它单元不可见 | L1 | 2026-12-27 | [TC-0173-bug070-manifest-panic-handler.md](TC-0173-bug070-manifest-panic-handler.md) |
| TC-0174 | 修复 BUG-071：C11 驱动在产出非汇编目标时把汇编中间文件留在源文件旁 | L2 | 2026-12-27 | [TC-0174-bug071-c11-intermediate-asm-cleanup.md](TC-0174-bug071-c11-intermediate-asm-cleanup.md) |
| TC-0175 | 修复 BUG-072：tests/compiler_pkg 两处固定点比对是空断言 | L1 | 2026-12-27 | [TC-0175-bug072-vacuous-fixed-point-asserts.md](TC-0175-bug072-vacuous-fixed-point-asserts.md) |
| TC-0176 | 修复 BUG-073：L2 驱动在 -o 模式下把过渡汇编写在输入源文件旁 | L2 | 2026-12-27 | [TC-0176-bug073-l2-intermediate-asm-cleanup.md](TC-0176-bug073-l2-intermediate-asm-cleanup.md) |
| TC-0177 | ABI 边界与节区控制 S1：#[export_name] 与 #[section]（双前端） | L2 | 2026-12-27 | [TC-0177-abi-export-name-and-section.md](TC-0177-abi-export-name-and-section.md) |
| TC-0178 | ABI 边界与节区控制 S2：extern "<abi>" 显式调用约定（C11 前端与后端方言/ABI 拆分） | L2 | 2026-12-27 | [TC-0178-abi-extern-abi-c11.md](TC-0178-abi-extern-abi-c11.md) |
| TC-0179 | ABI 边界与节区控制 S3：extern "<abi>" 的 L2 自举前端同步（语法/语义/双 ABI 代码生成/取址拒绝） | L2 | 2026-12-27 | [TC-0179-abi-extern-abi-l2.md](TC-0179-abi-extern-abi-l2.md) |
| TC-0180 | 放宽 #[section] 内部点号节名限制（对齐 Tatum ADR-0274 / TC-454，双前端） | L2 | 2026-12-27 | [TC-0180-dotted-section-names.md](TC-0180-dotted-section-names.md) |
| TC-0181 | C4 局部逃逸分析：拒绝返回指向局部栈变量的引用（双前端） | L2 | 2026-12-27 | [TC-0181-c4-local-escape-analysis.md](TC-0181-c4-local-escape-analysis.md) |
| TC-0182 | 测试框架与全量套件全面迁移为纯 Python 3（去除全部 PowerShell 依赖） | L2 | 2026-12-27 | [TC-0182-migrate-tests-to-python3.md](TC-0182-migrate-tests-to-python3.md) |
| TC-0183 | 统一 CMake 最低版本为 3.21 并将 CMakePresets.json 降到可解析的 schema v3 | L2 | 2026-12-27 | [TC-0183-cmake-min-version-3.21.md](TC-0183-cmake-min-version-3.21.md) |
| TC-0184 | MAC-01 批准 ADR-0054 并统一 macOS x86_64 hosted 目标口径 | L2 | 2026-12-27 | [TC-0184-mac01-adr-0054-accepted-docs.md](TC-0184-mac01-adr-0054-accepted-docs.md) |
| TC-0185 | MAC-02 固化 macOS 测试基线并对照 Windows 基线命令 | L1 | 2026-12-27 | [TC-0185-mac02-baseline.md](TC-0185-mac02-baseline.md) |
| TC-0186 | MAC-06 macOS 平台层骨架与 CMake APPLE 分支 | L2 | 2026-12-27 | [TC-0186-mac06-platform-macos-skeleton.md](TC-0186-mac06-platform-macos-skeleton.md) |
| TC-0187 | MAC-07 Darwin 代码生成目标与运行时（Mach-O 端到端） | L2 | 2026-12-27 | [TC-0187-mac07-darwin-runtime-codegen.md](TC-0187-mac07-darwin-runtime-codegen.md) |
| TC-0188 | MAC-08 Win32 兼容垫片 Darwin 实现与 POSIX SetEnvironmentVariableA 补齐 | L2 | 2026-12-27 | [TC-0188-mac08-win32-shims-darwin.md](TC-0188-mac08-win32-shims-darwin.md) |
| TC-0189 | MAC-09 内联汇编 Tatum 渲染与包接口/路径上限诊断修复 | L2 | 2026-12-28 | [TC-0189-mac09-inline-asm-tatum-outpath.md](TC-0189-mac09-inline-asm-tatum-outpath.md) |
| TC-0190 | MAC-03 测试宿主能力查询层与 meta.json 约定 | L2 | 2026-12-28 | [TC-0190-mac03-host-capabilities.md](TC-0190-mac03-host-capabilities.md) |
| TC-0191 | MAC-05 Bochs 配置方言探测与 git 工具缺失错误映射 | L1 | 2026-12-28 | [TC-0191-mac05-bochs-caps-git-missing.md](TC-0191-mac05-bochs-caps-git-missing.md) |
| TC-0192 | MAC-04 freestanding/extern_let/x64_os 夹具按宿主目标平台化 | L2 | 2026-12-28 | [TC-0192-mac04-fixture-platformization.md](TC-0192-mac04-fixture-platformization.md) |
| TC-0193 | MAC-04b abi/os_primitives/defer/stack_phase/sys_exec/multimod 夹具按宿主目标平台化（二组） | L2 | 2026-12-28 | [TC-0193-mac04b-fixtures-platformization-2.md](TC-0193-mac04b-fixtures-platformization-2.md) |
| TC-0194 | MAC-10 L2 自举前端 Darwin 宿主目标（Tatum 语法 + Darwin Win32 垫片 + 默认目标按宿主） | L2 | 2026-12-28 | [TC-0194-mac10-l2-darwin-host-target.md](TC-0194-mac10-l2-darwin-host-target.md) |
| TC-0195 | 统一 Python 最低版本门槛（hook 版本过滤 + doctor 假阳性 + 文档矛盾 + 分平台环境表） | L1 | 2026-12-28 | [TC-0195-python-min-version-baseline.md](TC-0195-python-min-version-baseline.md) |
| TC-0196 | MAC-11 L2 驱动与夹具按宿主平台化（bootstrap.py Darwin 分支 + compiler_pkg/l2_tmp_isolation 夹具平台化） | L2 | 2026-12-28 | [TC-0196-mac11-l2-drivers-fixtures-platformization.md](TC-0196-mac11-l2-drivers-fixtures-platformization.md) |
| TC-0197 | MAC-12 新增宿主冒烟套件（可执行文件头校验 + 运行输出/退出码，三平台同步可用） | L1 | 2026-12-28 | [TC-0197-mac12-hosted-smoke-suite.md](TC-0197-mac12-hosted-smoke-suite.md) |
| TC-0198 | MAC-13 CI 增加 macOS x86_64 job 与文档同步 | L1 | 2026-12-28 | [TC-0198-mac13-ci-macos-job-and-docs.md](TC-0198-mac13-ci-macos-job-and-docs.md) |
| TC-0199 | MAC-14 收口复验与两平台口径记录（含 ADR-0054 决策 6 冲突裁定） | L1 | 2026-12-28 | [TC-0199-mac14-closeout-verification.md](TC-0199-mac14-closeout-verification.md) |
| TC-0200 | BUG-083 第一类 L2 宿主缺口清零（Darwin 目录枚举/文件复制/进程管道垫片与宿主工具链路径） | L2 | 2026-12-28 | [TC-0200-bug083-l2-darwin-host-shims-and-paths.md](TC-0200-bug083-l2-darwin-host-shims-and-paths.md) |
| TC-0201 | BUG-083 余 15 条 L2 宿主缺口清零（ABI 节区/诊断、内联汇编、env 垫片、freestanding 与夹具识别） | L2 | 2026-12-28 | [TC-0201-bug083-l2-remaining-15-cases.md](TC-0201-bug083-l2-remaining-15-cases.md) |
| TC-0202 | Eliminate redundant full test runs via --gates-only and .verify_stamp.json cache | L1 | 2026-12-28 | [TC-0202-verify-gates-only-and-stamp-cache.md](TC-0202-verify-gates-only-and-stamp-cache.md) |
| TC-0203 | Replace manual status.md closeout with auto-generated .ai/STATUS.md | L1 | 2026-12-28 | [TC-0203-auto-status-board.md](TC-0203-auto-status-board.md) |
| TC-0204 | 移除 tatum PC32 addend 修复后的 r11 规避并补 BUG-080 回归守卫（RISK-30 关闭） | L2 | 2026-12-28 | [TC-0204-remove-pc32-workarounds-and-bug080-guard.md](TC-0204-remove-pc32-workarounds-and-bug080-guard.md) |
| TC-0205 | Fix L2 explicit cast width normalization (BUG-084 Windows compiler_pkg self-build regression) | L2 | 2026-12-28 | [TC-0205-bug084-l2-cast-conversion.md](TC-0205-bug084-l2-cast-conversion.md) |
| TC-0206 | Fix asm/inline_asm_direct_rel_imm Windows L2 MASM expectation (BUG-086) | L1 | 2026-12-28 | [TC-0206-asm-direct-rel-imm-l2-masm-expect.md](TC-0206-asm-direct-rel-imm-l2-masm-expect.md) |
| TC-0207 | Eliminate Windows Bochs modal dialog popups in capability probe and test configs (BUG-089) | L1 | 2026-12-28 | [TC-0207-bug089-bochs-modal-popups.md](TC-0207-bug089-bochs-modal-popups.md) |
| TC-0208 | BUG-077 POSIX Win32 兼容垫片 7 个空桩补齐（目录枚举/管道/复制/终止） | L2 | 2026-12-28 | [TC-0208-bug077-posix-shim-stubs.md](TC-0208-bug077-posix-shim-stubs.md) |
| TC-0209 | 修复 tools/test.py 在 macOS/Linux 误报 bootstrap/stage1.exe 不存在的告警文案与平台路径 | L1 | 2026-12-28 | [TC-0209-warn-stage1-platform-path.md](TC-0209-warn-stage1-platform-path.md) |
| TC-0210 | BUG-090 C11 Darwin CreateProcessA 对接 STARTF_USESTDHANDLES 管道重定向 | L2 | 2026-12-29 | [TC-0210-bug090-c11-darwin-createprocess-stdio.md](TC-0210-bug090-c11-darwin-createprocess-stdio.md) |
| TC-0211 | ADR-0055 S1（上）：std.sys 平台无关原语契约、POSIX 原始 syscall 原语与平台实现（文件/目录/环境/时间/错误/编码） | L2 | 2026-12-29 | [TC-0211-std-sys-contract-posix-core.md](TC-0211-std-sys-contract-posix-core.md) |
| TC-0212 | ADR-0055 S1（下）：std.sys 进程与标准流域原语（argv/退出/标准句柄/管道/spawn/wait/terminate） | L2 | 2026-12-29 | [TC-0212-std-sys-process-pipe-streams.md](TC-0212-std-sys-process-pipe-streams.md) |
| TC-0213 | 修复 compiler_pkg 三条 POSIX 编写 shim 探针在 Windows 宿主的测试夹具假设缺陷（BUG-105） | L1 | 2026-12-29 | [TC-0213-compiler-pkg-shim-probes-win-host.md](TC-0213-compiler-pkg-shim-probes-win-host.md) |
| TC-0214 | 落地条件编译属性 #[cfg]（顶层声明与导入的编译期静态剔除，双前端同步） | L3 | 2026-12-29 | [TC-0214-cfg-conditional-compilation.md](TC-0214-cfg-conditional-compilation.md) |
| TC-0215 | std.sys 旧 Win32 面垫片化（一）：原语接管 + 编译器标准流/环境读取/睡眠迁移 | L2 | 2026-12-29 | [TC-0215-sys-legacy-shim.md](TC-0215-sys-legacy-shim.md) |
| TC-0216 | 修复清单模式下 import "sys" 未登记别名导致跨模块枚举误编（BUG-110） | L2 | 2026-12-29 | [TC-0216-manifest-sys-import-alias.md](TC-0216-manifest-sys-import-alias.md) |
| TC-0217 | 扩容 L2 StructReg.m_* 表上限 512→2048，修复跨模块 payload-enum sret 丢失（BUG-111） | L2 | 2026-12-29 | [TC-0217-structreg-method-cap-2048.md](TC-0217-structreg-method-cap-2048.md) |
| TC-0218 | L2 StructReg 定长表改为 realloc 动态倍增扩容并消除静默截断 | L2 | 2026-12-29 | [TC-0218-structreg-dynamic-growth.md](TC-0218-structreg-dynamic-growth.md) |
| TC-0219 | 迁移 main.mtm 环境变量读取至 sys::env_get 并关闭 BUG-109 | L2 | 2026-12-29 | [TC-0219-main-env-get-migration.md](TC-0219-main-env-get-migration.md) |
| TC-0220 | 迁移 pkg_meta.mtm 标准流写入至 std.sys（清空 Win32 extern） | L2 | 2026-12-29 | [TC-0220-pkg-meta-sys-stdio.md](TC-0220-pkg-meta-sys-stdio.md) |
| TC-0221 | 迁移 backend_8086.mtm 标准流、环境变量与文件读取至 std.sys | L2 | 2026-12-29 | [TC-0221-backend8086-sys-migration.md](TC-0221-backend8086-sys-migration.md) |
| TC-0222 | 迁移 pkg_fetch.mtm 睡眠/环境读取与 pkg_verify.mtm 文件读取至 std.sys | L2 | 2026-12-29 | [TC-0222-pkg-fetch-verify-sys-migration.md](TC-0222-pkg-fetch-verify-sys-migration.md) |
| TC-0223 | 为 std.sys 新增 process_id / path_kind 原语并清空 backend_8086.mtm Win32 extern | L2 | 2026-12-29 | [TC-0223-sys-process-id-and-path-kind.md](TC-0223-sys-process-id-and-path-kind.md) |
| TC-0224 | 迁移 pkg_verify/main/pkg_fetch 全部 GetFileAttributesA 与 DeleteFileA 至 std.sys | L2 | 2026-12-29 | [TC-0224-migrate-path-kind-remove.md](TC-0224-migrate-path-kind-remove.md) |
| TC-0225 | 迁移 main 与 pkg_fetch 的目录/环境变量/重命名/时钟原语至 std.sys | L2 | 2026-12-29 | [TC-0225-migrate-dir-env-rename-tick.md](TC-0225-migrate-dir-env-rename-tick.md) |
| TC-0226 | 新增 std.sys 目录枚举原语并清空 main/pkg_verify/pkg_fetch 全部 Find* extern | L2 | 2026-12-29 | [TC-0226-sys-dir-enum-migration.md](TC-0226-sys-dir-enum-migration.md) |
| TC-0227 | 清空 pkg_fetch.mtm 最后 9 个 Win32 extern（ADR-0055 S2 收官） | L2 | 2026-12-29 | [TC-0227-pkg-fetch-final-sys-migration.md](TC-0227-pkg-fetch-final-sys-migration.md) |
| TC-0228 | 登记 T-24 低优先级超时待办并修复 BUG-112（fetch 夹具幂等清理） | L1 | 2026-12-29 | [TC-0228-roadmap-t24-and-fix-bug112.md](TC-0228-roadmap-t24-and-fix-bug112.md) |
| TC-0229 | 解耦 BUG-113（tests/cfg/test.py C11 基线不再耦合隐式加载的 sys_win.mtm） | L1 | 2026-12-29 | [TC-0229-decouple-bug113-cfg-baseline.md](TC-0229-decouple-bug113-cfg-baseline.md) |
| TC-0230 | 清理剩余 Open 缺陷 BUG-107 / BUG-108（双前端无参结构体类型别名与 #[align] 诊断列号对齐） | L2 | 2026-12-29T18:05:00+08:00 | [TC-0230-fix-bug107-bug108.md](TC-0230-fix-bug107-bug108.md) |
| TC-0231 | 修复 macOS 宿主 std.sys Darwin 后端真实缺陷（struct stat/dirent 布局与旧面创建语义） | L2 | 2026-12-29T18:35:00+08:00 | [TC-0231-darwin-std-sys-host-fix.md](TC-0231-darwin-std-sys-host-fix.md) |
| TC-0232 | 清理 Open 缺陷 BUG-097 / BUG-087 / BUG-088（文档站点死循环、C11 INT_MIN 打印、L2 cast 目标诊断） | L2 | 2026-12-29T18:58:00+08:00 | [TC-0232-fix-bug097-bug087-bug088.md](TC-0232-fix-bug097-bug087-bug088.md) |
| TC-0233 | 清理第二批 Open 缺陷 BUG-106 / BUG-102（L2 未声明函数编译期诊断、L2 println POSIX 换行与固定点重算） | L2 | 2026-12-29T19:45:00+08:00 | [TC-0233-fix-bug106-bug102.md](TC-0233-fix-bug106-bug102.md) |
| TC-0234 | 清理第三批 Open 缺陷 BUG-093 / BUG-099（枚举负载规范名匹配、L2 库模块跨库同名导出 mangle） | L2 | 2026-12-29T20:30:00+08:00 | [TC-0234-fix-bug093-bug099.md](TC-0234-fix-bug093-bug099.md) |
| TC-0235 | SL-08 SemVer 预发布匹配作用域对齐 npm/cargo（NP-08，ADR-0042 修订 + src/semver.c） | L2 | 2026-12-29T21:00:00+08:00 | [TC-0235-sl08-prerelease-match-scope.md](TC-0235-sl08-prerelease-match-scope.md) |
| TC-0236 | NP-09 / ADR-0057 S1+S2：interned TypeId 与 TypeTable 类型池内核并替换 VarType 位掩码 | L3 | 2026-12-29T21:55:00+08:00 | [TC-0236-typeid-type-table-s1-s2.md](TC-0236-typeid-type-table-s1-s2.md) |
| TC-0237 | 消费 TATUM-TC456 回执并移除 backend_darwin 的 BSS 并入 .data 临时规避 | L2 | 2026-12-29T22:13:00+08:00 | [TC-0237-darwin-restore-zerofill-bss.md](TC-0237-darwin-restore-zerofill-bss.md) |
| TC-0238 | 补齐 L2 自举前端 Darwin 运行时 .bss 节（修复 TC-0237 后 hosted_smoke 失败） | L2 | 2026-12-29T22:43:00+08:00 | [TC-0238-l2-darwin-zerofill-bss.md](TC-0238-l2-darwin-zerofill-bss.md) |
| TC-0239 | T-24 std.sys 子进程捕获真超时控制（read_pipe_timeout / wait_process_timeout / pf_run_capture） | L2 | 2026-12-29T23:03:00+08:00 | [TC-0239-t24-std-sys-capture-timeout.md](TC-0239-t24-std-sys-capture-timeout.md) |
| TC-0240 | NP-09 / ADR-0057 S3：由 TypeId 携带 struct/enum 名义身份并收敛旁路 struct_name | L3 | 2026-12-29T23:20:00+08:00 | [TC-0240-typeid-nominal-struct-name-convergence.md](TC-0240-typeid-nominal-struct-name-convergence.md) |
| TC-0241 | NP-11 / ADR-0029 S1：Block-Argument SSA 结构合法性校验器与基础 Lowering | L3 | 2026-12-30T01:23:00+08:00 | [TC-0241-np11-s1-ssa-validator-and-lowering.md](TC-0241-np11-s1-ssa-validator-and-lowering.md) |
| TC-0242 | NP-11 / ADR-0029 S1b：补齐 SsaValue 元数据与无损 Lowering 值还原 | L3 | 2026-12-30T01:32:00+08:00 | [TC-0242-np11-s1b-ssavalue-metadata.md](TC-0242-np11-s1b-ssavalue-metadata.md) |
| TC-0243 | NP-11 / ADR-0029 S2：SSA 常量传播/折叠、死代码消除（DCE）与不可达块清理 | L3 | 2026-12-30T01:36:00+08:00 | [TC-0243-np11-s2-ssa-constfold-dce.md](TC-0243-np11-s2-ssa-constfold-dce.md) |
| TC-0244 | NP-11 / ADR-0029 S2b：SSA 单块叶子小函数内联（与常量折叠/DCE 固定点协同） | L3 | 2026-12-30T01:40:00+08:00 | [TC-0244-np11-s2b-ssa-leaf-inlining.md](TC-0244-np11-s2b-ssa-leaf-inlining.md) |
| TC-0245 | NP-11 / ADR-0029 S3a：平台无关 SSA 活跃区间计算与线性扫描寄存器分配底座 | L3 | 2026-12-30T01:42:00+08:00 | [TC-0245-np11-s3a-ssa-linear-scan-regalloc.md](TC-0245-np11-s3a-ssa-linear-scan-regalloc.md) |
| TC-0246 | NP-11 / ADR-0029 S3b：x86-64 ABI 感知的 SSA 物理寄存器映射层与溢出槽布局 | L3 | 2026-12-30T01:46:00+08:00 | [TC-0246-np11-s3b-x64-ssa-regalloc-map.md](TC-0246-np11-s3b-x64-ssa-regalloc-map.md) |
| TC-0247 | NP-11 / ADR-0029 S3c：SSA 优化/寄存器分配前后指令数与栈帧对比（--ssa-stats）及序言/尾声保存助手 | L3 | 2026-12-30T01:58:00+08:00 | [TC-0247-np11-s3c-ssa-stats-and-frame-helpers.md](TC-0247-np11-s3c-ssa-stats-and-frame-helpers.md) |
| TC-0248 | NP-11 / ADR-0029 S4a：补齐 ssa_lower_to_ir() 程序/函数/调用/标签元数据与 --ssa-lower 观察器 | L3 | 2026-12-30T02:05:00+08:00 | [TC-0248-np11-s4a-ssa-lower-metadata.md](TC-0248-np11-s4a-ssa-lower-metadata.md) |
| TC-0249 | NP-11 / ADR-0029 S4b：受控开关 --ssa-codegen（优化后 SSA 降级接入 x64_emit_program 端到端运行） | L3 | 2026-12-30T02:09:00+08:00 | [TC-0249-np11-s4b-ssa-codegen-e2e.md](TC-0249-np11-s4b-ssa-codegen-e2e.md) |
| TC-0250 | NP-11 / ADR-0029 S4c：补齐 IRV_GLOBAL 全局变量 SSA 双发射与重载序号传递 | L3 | 2026-12-30T02:15:00+08:00 | [TC-0250-np11-s4c-ssa-global-and-overload.md](TC-0250-np11-s4c-ssa-global-and-overload.md) |
| TC-0253 | NP-11 / ADR-0029 S4d：SsaFunc incomplete 完整性守卫与字符串参数 SSA 双发射 | L3 | 2026-12-30T03:07:00+08:00 | [TC-0253-np11-s4d-ssa-incomplete-guard-and-str-calls.md](TC-0253-np11-s4d-ssa-incomplete-guard-and-str-calls.md) |
| TC-0254 | 彻底退役 module 关键字、启用放宽模式命名空间（符号级 ns_name）并修复合并视图/歧义诊断 | L3 | 2026-12-30 | [TC-0254-decouple-ast-module-and-namespace.md](TC-0254-decouple-ast-module-and-namespace.md) |
| TC-0255 | 将 Module.in_same_package 布尔标记升级为基于 [package].id 的身份判定 | L1 | 2026-12-30 | [TC-0255-package-id-visibility.md](TC-0255-package-id-visibility.md) |
| TC-0256 | NP-11 / ADR-0029 S4e：修复 SSA Lowering 操作数契约（STORE_IND/ELEM_ADDR/LEA/间接调用）与双发射守卫 | L2 | 2026-12-30T04:15:00+08:00 | [TC-0256-np11-s4e-ssa-codegen-diff-zero.md](TC-0256-np11-s4e-ssa-codegen-diff-zero.md) |
| TC-0257 | NP-11 / ADR-0029 S4f：修复 x64_ir 负 64 位立即数零扩展、SSA cast 32 位截断折叠与 struct/enum sret/match 完整性守卫 | L2 | 2026-12-30T04:28:00+08:00 | [TC-0257-np11-s4f-ssa-types-sret-enum-guards.md](TC-0257-np11-s4f-ssa-types-sret-enum-guards.md) |
| TC-0258 | NP-11 / ADR-0029 S4g：将 --ssa-codegen 差分扩展至 allocator/layout/must_use/panic/io/unsafe/abi 7 个套件并修复 3 处根因缺陷 | L2 | 2026-12-30T04:42:00+08:00 | [TC-0258-np11-s4g-ssa-remaining-suites.md](TC-0258-np11-s4g-ssa-remaining-suites.md) |
| TC-0259 | NP-11 / ADR-0029 S4h：修复 SSA AST_ASM 漏标 incomplete 与 incomplete 叶子函数被误内联缺陷 | L2 | 2026-12-30T05:00:00+08:00 | [TC-0259-np11-s4h-ssa-asm-and-incomplete-inline.md](TC-0259-np11-s4h-ssa-asm-and-incomplete-inline.md) |
| TC-0260 | 落地 ADR-0058：局部变量确定性初始化检查与 errdefer 错误早退清理（双前端） | L3 | 2026-12-30T05:10:00+08:00 | [TC-0260-adr0058-definite-init-and-errdefer.md](TC-0260-adr0058-definite-init-and-errdefer.md) |
| TC-0261 | 落地 ADR-0059：linear 线性资源标记、三态消费检查与跨边界原语（双前端） | L3 | 2026-12-30T05:42:00+08:00 | [TC-0261-adr0059-linear-resources.md](TC-0261-adr0059-linear-resources.md) |
| TC-0262 | 同步 ADR-0059 后续文档（需求、低层设计、追踪矩阵与设计参考） | L1 | 2026-12-30T06:00:00+08:00 | [TC-0262-adr0059-docs-sync.md](TC-0262-adr0059-docs-sync.md) |
| TC-0263 | 将 L2 compiler/src/codegen_x64.mtm 中的内存安全静态分析 pass 抽离为独立模块 compiler/src/sema_mem.mtm | L2 | 2026-12-30T06:02:00+08:00 | [TC-0263-l2-extract-sema-mem.md](TC-0263-l2-extract-sema-mem.md) |
| TC-0264 | ADR-0060 M3a：B1 非逃逸引用禁令与 G2 裸可变全局 unsafe 隔离（双前端） | L3 | 2026-12-30T06:26:00+08:00 | [TC-0264-adr0060-m3a-b1-and-g2.md](TC-0264-adr0060-m3a-b1-and-g2.md) |
| TC-0265 | ADR-0060 M3b-1：函数内精简版 Polonius CFG/loan 数据流与基础 XOR 独占检查（双前端） | L3 | 2026-12-30T07:05:00+08:00 | [TC-0265-adr0060-m3b1-polonius-xor.md](TC-0265-adr0060-m3b1-polonius-xor.md) |
| TC-0266 | ADR-0060 M3b-2：非重叠字段拆分借用、R1 返回借用隐式绑定、实参别名与 linear 消费冻结（双前端） | L3 | 2026-12-30T07:32:00+08:00 | [TC-0266-adr0060-m3b2-field-r1-alias-linear.md](TC-0266-adr0060-m3b2-field-r1-alias-linear.md) |
| TC-0267 | ADR-0060 M3c：Slice/Str 内置非逃逸借用视图（B1/R1）与 RawSlice/RawStr 迁移（双前端） | L3 | 2026-12-30T07:50:00+08:00 | [TC-0267-adr0060-m3c-borrowed-views.md](TC-0267-adr0060-m3c-borrowed-views.md) |
| TC-0268 | ADR-0061 M4a：MaybeUninit(T) 与确定性初始化规则收紧（策略 A，双前端） | L3 | 2026-12-30T08:15:00+08:00 | [TC-0268-adr0061-m4a-maybe-uninit.md](TC-0268-adr0061-m4a-maybe-uninit.md) |
| TC-0269 | ADR-0062 M4b-1：trait 继承（: Super）与显式标记实现（impl Trait for Type;）（双前端） | L3 | 2026-12-30T08:54:00+08:00 | [TC-0269-m4b1-trait-inherit-and-impl.md](TC-0269-m4b1-trait-inherit-and-impl.md) |
| TC-0270 | ADR-0062 M4b-2：NonBlockingAllocator、Arena-1（LinearArena）与 Arena-2（IndexArena）（标准库） | L3 | 2026-12-30T09:15:00+08:00 | [TC-0270-m4b2-nonblocking-and-arenas.md](TC-0270-m4b2-nonblocking-and-arenas.md) |
| TC-0271 | 修复 BUG-122（L2 跨单元重载函数签名与 __ov 修饰）与 BUG-123（泛型约束 ns::Trait） | L2 | 2026-12-30T09:38:00+08:00 | [TC-0271-fix-bug122-bug123.md](TC-0271-fix-bug122-bug123.md) |
| TC-0272 | ADR-0062 M4b-3：D-A 淘汰 new/delete（双前端报错）并迁移标准库与存量测试 | L3 | 2026-12-30T09:56:00+08:00 | [TC-0272-adr0062-m4b3-remove-new-delete.md](TC-0272-adr0062-m4b3-remove-new-delete.md) |
| TC-0273 | 清理历史 AST_NEW / AST_DELETE / IR_NEW / IR_DELETE 与 L2 AST_OBJ_NEW / AST_OBJ_DEL 死代码 | L2 | 2026-12-30T10:50:00+08:00 | [TC-0273-cleanup-new-delete-dead-code.md](TC-0273-cleanup-new-delete-dead-code.md) |
| TC-0274 | ADR-0063 M4c-1：五档原子内存序（必填显式 Ordering::* 伪命名空间 + IR_ORD_* + x64 TSO 映射） | L3 | 2026-12-30T11:06:00+08:00 | [TC-0274-m4c1-atomic-orderings.md](TC-0274-m4c1-atomic-orderings.md) |
| TC-0275 | ADR-0063 M4c-2：数组/切片默认边界检查、编译期常量越界报错与 unsafe { get_unchecked(...) } | L3 | 2026-12-30T11:48:00+08:00 | [TC-0275-m4c2-bounds-check-and-get-unchecked.md](TC-0275-m4c2-bounds-check-and-get-unchecked.md) |
| TC-0276 | ADR-0064 M4d-1：SSA noalias 元数据（IRF_NOALIAS + [noalias] 打印）与屏障保护验证 | L3 | 2026-12-30T12:41:00+08:00 | [TC-0276-m4d1-ssa-noalias-and-barriers.md](TC-0276-m4d1-ssa-noalias-and-barriers.md) |
| TC-0277 | ADR-0064 M4d-2：IR_BOUNDS_CHECK + 三规则保守消除 + --ssa-stats 4 项统计 | L3 | 2026-12-30T13:05:18+08:00 | [TC-0277-m4d2-ssa-bounds-check-elim.md](TC-0277-m4d2-ssa-bounds-check-elim.md) |
| TC-0278 | ADR-0065 S1：原生 str / rune 类型内核、零堆字面量与双前端语义护栏 | L3 | 2026-12-30T13:37:00+08:00 | [TC-0278-np10-s1-str-and-rune.md](TC-0278-np10-s1-str-and-rune.md) |
| TC-0279 | ADR-0065 S2：单引号 rune 字面量编译期码点校验与 String::as_str() / core.memory 桥接 | L3 | 2026-12-30T14:12:00+08:00 | [TC-0279-adr0065-s2-rune-literal-and-core-bridge.md](TC-0279-adr0065-s2-rune-literal-and-core-bridge.md) |
| TC-0280 | ADR-0066 S1：零大小单元类型 ()（ZST）与 void 返回等价性（双前端） | L3 | 2026-12-30T14:42:00+08:00 | [TC-0280-adr0066-s1-unit-type.md](TC-0280-adr0066-s1-unit-type.md) |
| TC-0281 | 消除 verify.py --bootstrap 中 compiler_pkg 对 13 模块 L2 编译器的重复构建 | L1 | 2026-12-30T15:10:00+08:00 | [TC-0281-dedup-compiler-pkg-bootstrap.md](TC-0281-dedup-compiler-pkg-bootstrap.md) |
| TC-0282 | 预置标准库按可达性裁剪（消除 7 行源码产 830 KB 汇编与 tatum 重复汇编瓶颈） | L2 | 2026-12-30T15:19:00+08:00 | [TC-0282-stdlib-reachability-dce.md](TC-0282-stdlib-reachability-dce.md) |
| TC-0283 | ADR-0066 S2：多元组 (A, B, ...)、.0/.1 访问、let 解构与 match 元组模式（双前端） | L3 | 2026-12-30T15:40:00+08:00 | [TC-0283-adr0066-s2-tuples.md](TC-0283-adr0066-s2-tuples.md) |
| TC-0284 | NP-07：实现 --target=uefi 目标（PE32+ .efi、Microsoft x64 ABI、零宿主导入、双前端同步） | L2 | 2026-12-31T00:45:00+08:00 | [TC-0284-np07-uefi-target.md](TC-0284-np07-uefi-target.md) |
| TC-0285 | ADR-0067：永不返回类型 never（双前端同步 + panic_handler 收紧为 : never） | L3 | 2026-12-31T01:09:30+08:00 | [TC-0285-adr0067-never-type.md](TC-0285-adr0067-never-type.md) |
| TC-0286 | ADR-0068：原生非标签 union 类型（Q1=A, Q2=B, Q3=B，双前端同步） | L3 | 2026-12-31T01:40:00+08:00 | [TC-0286-adr0068-untagged-union.md](TC-0286-adr0068-untagged-union.md) |
| TC-0287 | ADR-0069：范围类型 Range(T)/RangeInclusive(T) 与 ../..= 运算符（Q1=A, Q2=A, Q3=B，双前端同步） | L3 | 2026-12-31T02:03:00+08:00 | [TC-0287-adr0069-range-type.md](TC-0287-adr0069-range-type.md) |
| TC-0290 | CM-05：清零 irgen.c 指针/函数 lea 相关 3 处 incomplete = 1（IRV_FUNC / IR_PTR_SUB / IR_PTR_DIFF） | L2 | 2026-12-31T08:42:00+08:00 | [TC-0290-cm05-ssa-ptr-sub-diff-fnptr.md](TC-0290-cm05-ssa-ptr-sub-diff-fnptr.md) |
| TC-0291 | CM-06：SSA 双发射补齐 AST_TUPLE 与 AST_RANGE 聚合构造，并审计 CM-06 全部 17 处 incomplete = 1 | L2 | 2026-12-31T08:46:00+08:00 | [TC-0291-cm06-ssa-tuple-range.md](TC-0291-cm06-ssa-tuple-range.md) |
| TC-0292 | CM-07：审计全部 19 处 incomplete = 1 并补齐定长数组 get_unchecked/set_unchecked 的 SSA 双发射 | L2 | 2026-12-31T08:52:00+08:00 | [TC-0292-cm07-ssa-arr-unchecked.md](TC-0292-cm07-ssa-arr-unchecked.md) |
| TC-0293 | CM-07：补齐 lower_panic 的 SSA 双发射（panic_default / trap） | L2 | 2026-12-31T08:58:00+08:00 | [TC-0293-cm07-ssa-panic.md](TC-0293-cm07-ssa-panic.md) |
| TC-0294 | CM-08：将 ssa_regalloc 接入 x64 后端（--ssa-regalloc-codegen 受控开关） | L2 | 2026-12-31T09:12:00+08:00 | [TC-0294-cm08-ssa-regalloc-backend.md](TC-0294-cm08-ssa-regalloc-backend.md) |
| TC-0295 | CM-08 补完：为 x64_ssa.c 补齐浮点运算（XMM 寄存器分配、算术/比较/转换/跨调用保存） | L2 | 2026-12-31T09:16:00+08:00 | [TC-0295-cm08-ssa-regalloc-float.md](TC-0295-cm08-ssa-regalloc-float.md) |
| TC-0296 | CM-08b：x64_ssa.c 并行拷贝（parallel copy）调度消除与同类型 cast 直传 | L2 | 2026-12-31T09:28:00+08:00 | [TC-0296-cm08b-parallel-copy.md](TC-0296-cm08b-parallel-copy.md) |
| TC-0298 | CM-09 S1：新增 -O0 / -O1 优化档位开关（默认 -O0，-O1 承载 SSA 优化与线性扫描寄存器分配发射） | L2 | 2026-12-31T09:42:00+08:00 | [TC-0298-cm09-opt-level-o0-o1.md](TC-0298-cm09-opt-level-o0-o1.md) |
| TC-0299 | CM-09 S2：修复无负载枚举局部变量未绑定 SSA 及 lower_binop 未双发射时残留 ssa_last 缺陷 | L2 | 2026-12-31T09:53:00+08:00 | [TC-0299-fix-ssa-enum-bind-and-binop-stale.md](TC-0299-fix-ssa-enum-bind-and-binop-stale.md) |
| TC-0300 | CM-09 S3：为 --manifest 多模块编译路径接线 -O0/-O1 与 SSA 开关 | L2 | 2026-12-31T10:15:00+08:00 | [TC-0300-cm09-s3-manifest-opt-level.md](TC-0300-cm09-s3-manifest-opt-level.md) |
| TC-0301 | 修复 BUG-127：lower_logical 嵌套 &&/\|\| 时误写 sf->blocks[right_idx] 而非 cx->ssa_cur | L2 | 2026-12-31T10:36:00+08:00 | [TC-0301-fix-bug127-lower-logical-ssa.md](TC-0301-fix-bug127-lower-logical-ssa.md) |
| TC-0302 | 补登历史提交中漏登的真实缺陷至 .ai/bug-log.md | L0 | 2026-12-31T10:45:00+08:00 | [TC-0302-backfill-unlogged-bugs.md](TC-0302-backfill-unlogged-bugs.md) |
| TC-0303 | 排查并修复 -O1 下 L2 driver / parser 的 0xC0000005 AV 崩溃及 SSA 校验补强 | L2 | 2026-12-31T10:45:00+08:00 | [TC-0303-fix-o1-l2-driver-parser-av.md](TC-0303-fix-o1-l2-driver-parser-av.md) |
| TC-0304 | 剖析并收敛 -O1 下 L2 模块汇编体积与编译耗时膨胀热点 | L2 | 2026-12-31T10:45:00+08:00 | [TC-0304-analyze-o1-l2-size-and-time.md](TC-0304-analyze-o1-l2-size-and-time.md) |
| TC-0305 | 为 ssa_validate_program 补充未定义/非支配 temp 引用校验 | L2 | 2026-12-31T11:01:00+08:00 | [TC-0305-ssa-validate-undef-temp.md](TC-0305-ssa-validate-undef-temp.md) |
| TC-0306 | 修复 BUG-150：x64_ssa.c 窄整数参数/返回值/运算结果宽度归一化 | L2 | 2026-12-31T11:37:00+08:00 | [TC-0306-fix-bug150-x64-ssa-int-width.md](TC-0306-fix-bug150-x64-ssa-int-width.md) |
| TC-0307 | 将 compiler_pkg 套件分层至 --bootstrap / 显式调用 | L2 | 2026-12-31T11:47:00+08:00 | [TC-0307-move-compiler-pkg-to-bootstrap.md](TC-0307-move-compiler-pkg-to-bootstrap.md) |
| TC-0308 | CM-17 L2 自举编译器接入 -O0 / -O1 优化档位开关与 pi 基准对比行 | L2 | 2026-12-31T12:22:00+08:00 | [TC-0308-cm17-l2-opt-level-o0-o1.md](TC-0308-cm17-l2-opt-level-o0-o1.md) |
| TC-0309 | 统一 L2 驱动模块文件名为 compiler/src/driver.mtm（对齐 namespace 与 matum.toml） | L1 | 2026-12-31T12:30:00+08:00 | [TC-0309-rename-compiler-main-to-driver.md](TC-0309-rename-compiler-main-to-driver.md) |
| TC-0310 | P2 目录结构与命名统一（ByteBuffer.mtm、string_design 归档、src/pkg 归拢） | L2 | 2026-12-31T12:51:00+08:00 | [TC-0310-p2-repo-structure-cleanup.md](TC-0310-p2-repo-structure-cleanup.md) |
| TC-0311 | CM-11 第一切片：从 codegen_x64.mtm 抽离 asm_buf.mtm 与 codegen_target.mtm | L2 | 2026-12-31T17:40:00+08:00 | [TC-0311-cm11-extract-asm-buf-and-target.md](TC-0311-cm11-extract-asm-buf-and-target.md) |
| TC-0312 | 修复 BUG-151：L2 清单模式登记 [[module]].deps 模块别名并防止限定调用回退至本地同名函数 | L2 | 2026-12-31T17:50:00+08:00 | [TC-0312-fix-bug151-l2-qualified-call-shadow.md](TC-0312-fix-bug151-l2-qualified-call-shadow.md) |
| TC-0313 | 修复 BUG-152：L2 清单模式支持文件级 use ... as alias 模块别名解析 | L2 | 2026-12-31T17:56:00+08:00 | [TC-0313-fix-bug152-l2-use-as-alias.md](TC-0313-fix-bug152-l2-use-as-alias.md) |
| TC-0314 | CM-18 第一切片：L2 -O1 局部窥孔优化模块（asm_peephole.mtm） | L2 | 2026-12-31T18:10:00+08:00 | [TC-0314-cm18-l2-asm-peephole.md](TC-0314-cm18-l2-asm-peephole.md) |
| TC-0315 | CM-18 第二切片：L2 -O1 2 的幂强度削减与 rep movsb/stosb 宽拷贝 | L2 | 2026-12-31T18:25:00+08:00 | [TC-0315-cm18-s2-strength-reduction-wide-copy.md](TC-0315-cm18-s2-strength-reduction-wide-copy.md) |
| TC-0316 | CM-19 第一切片：L2 -O1 FP 栈操作数消除与纯叶子函数标量寄存器缓存 | L2 | 2026-12-31T18:40:00+08:00 | [TC-0316-cm19-s1-l2-fp-stack-and-loop-opt.md](TC-0316-cm19-s1-l2-fp-stack-and-loop-opt.md) |
| TC-0317 | CM-19 第二切片：L2 -O1 纯叶子函数 callee-saved XMM 寄存器池扩展（xmm6..xmm13）与冗余 movsd 折叠 | L2 | 2026-12-31T18:55:00+08:00 | [TC-0317-cm19-s2-callee-saved-xmm-leaf-regs.md](TC-0317-cm19-s2-callee-saved-xmm-leaf-regs.md) |
| TC-0318 | CM-11 第二切片：从 codegen_x64.mtm 抽离 codegen_abi.mtm 与 codegen_types.mtm | L2 | 2026-12-31T19:35:00+08:00 | [TC-0318-cm11-extract-codegen-abi-and-types.md](TC-0318-cm11-extract-codegen-abi-and-types.md) |
| TC-0319 | CM-11 第三切片：从 codegen_x64.mtm 抽离 codegen_ctx.mtm（StructReg 与 CodegenCtx 底座） | L2 | 2026-12-31T19:55:00+08:00 | [TC-0319-cm11-extract-codegen-ctx.md](TC-0319-cm11-extract-codegen-ctx.md) |
| TC-0320 | CM-11 第四切片：从 codegen_x64.mtm 无环抽离 codegen_mono.mtm（泛型单态化 pass） | L2 | 2026-12-31T20:05:00+08:00 | [TC-0320-cm11-extract-codegen-mono.md](TC-0320-cm11-extract-codegen-mono.md) |
| TC-0321 | CM-11 第五切片：从 codegen_x64.mtm 无环抽离 codegen_runtime.mtm（运行时 helper 发射） | L2 | 2026-12-31T20:22:00+08:00 | [TC-0321-cm11-extract-codegen-runtime.md](TC-0321-cm11-extract-codegen-runtime.md) |
| TC-0322 | CM-11 第六切片：从 codegen_x64.mtm 无环抽离 codegen_inline_asm.mtm（内联汇编校验与发射） | L2 | 2026-12-31T20:28:00+08:00 | [TC-0322-cm11-extract-codegen-inline-asm.md](TC-0322-cm11-extract-codegen-inline-asm.md) |
| TC-0323 | CM-11 第七切片：从 codegen_x64.mtm 无环抽离 codegen_i128.mtm（128 位整数字面量解析与运算发射） | L2 | 2026-12-31T20:34:00+08:00 | [TC-0323-cm11-extract-codegen-i128.md](TC-0323-cm11-extract-codegen-i128.md) |
| TC-0324 | CM-11 第八切片：从 codegen_x64.mtm 无环抽离 codegen_data.mtm（数据段发射、内置 extern 判定与 MASM 关键字判定） | L2 | 2026-12-31T20:47:00+08:00 | [TC-0324-cm11-extract-codegen-data.md](TC-0324-cm11-extract-codegen-data.md) |
| TC-0325 | CM-11 第九切片：从 codegen_x64.mtm 无环抽离 codegen_sr.mtm（StructReg 符号、导出与字符串函数表查询注册） | L2 | 2026-12-31T20:55:00+08:00 | [TC-0325-cm11-extract-codegen-sr.md](TC-0325-cm11-extract-codegen-sr.md) |
| TC-0326 | CM-11 第十切片：从 codegen_x64.mtm 无环抽离 codegen_lit.mtm（浮点/整数/UTF-8 字面量解析） | L2 | 2026-12-31T21:05:00+08:00 | [TC-0326-cm11-extract-codegen-lit.md](TC-0326-cm11-extract-codegen-lit.md) |
| TC-0327 | CM-11 第十一切片：从 codegen_x64.mtm 无环抽离 codegen_check.mtm（panic_handler 唯一性、导出/自定义节校验与 8086-rom 目标拒绝） | L2 | 2026-12-31T21:25:00+08:00 | [TC-0327-cm11-extract-codegen-check.md](TC-0327-cm11-extract-codegen-check.md) |
| TC-0328 | CM-11 第十二切片（收官）：从 codegen_x64.mtm 无环抽离 codegen_atomic.mtm（panic trap 与原子操作诊断/内存序辅助） | L2 | 2026-12-31T21:27:00+08:00 | [TC-0328-cm11-extract-codegen-atomic.md](TC-0328-cm11-extract-codegen-atomic.md) |
| TC-0329 | CM-07：补齐枚举构造与负载写入的 SSA 双发射（emit_enum_zero_at / emit_enum_payload_writes_at / emit_enum_variant_construct） | L2 | 2026-12-31T21:33:00+08:00 | [TC-0329-cm07-ssa-enum-construct.md](TC-0329-cm07-ssa-enum-construct.md) |
| TC-0330 | CM-07：补齐 sret 函数入口参数与 return 语句的 SSA 双发射（lower_function / lower_return） | L2 | 2026-12-31T21:37:00+08:00 | [TC-0330-cm07-ssa-sret-return.md](TC-0330-cm07-ssa-sret-return.md) |
| TC-0331 | CM-07：补齐 ? 错误传播（lower_question_expr）的 SSA 双发射 | L2 | 2026-12-31T21:42:00+08:00 | [TC-0331-cm07-ssa-question.md](TC-0331-cm07-ssa-question.md) |
| TC-0332 | CM-07 收官：补齐枚举 match 表达式（lower_match_expr）的 SSA 双发射 | L2 | 2026-12-31T21:45:00+08:00 | [TC-0332-cm07-ssa-match.md](TC-0332-cm07-ssa-match.md) |
| TC-0333 | CM-09：修复 SSA 双发射中 IR_STRUCT_COPY 字节尺寸写死 0（BUG-156）与 match 绑定无负载枚举误绑栈地址（BUG-157） | L2 | 2026-12-31T21:55:00+08:00 | [TC-0333-cm09-fix-ssa-struct-copy-size-and-enum-bind.md](TC-0333-cm09-fix-ssa-struct-copy-size-and-enum-bind.md) |
| TC-0334 | CM-09 收官：将 C11 默认优化档位切换为 -O1（保留显式 -O0） | L2 | 2026-12-31T22:07:00+08:00 | [TC-0334-cm09-default-opt-o1.md](TC-0334-cm09-default-opt-o1.md) |
| TC-0335 | CM-09b：C11 后端窥孔优化、强度削减与定长拷贝/清零瘦身 | L2 | 2026-12-31T22:45:00+08:00 | [TC-0335-cm09b-backend-peephole-sr-wide-copy.md](TC-0335-cm09b-backend-peephole-sr-wide-copy.md) |
| TC-0336 | CM-10 S1：C11 -g/--debug-info、IR 行号传播、%line 标记与 tatum -g 透传 | L2 | 2026-12-31T22:50:00+08:00 | [TC-0336-cm10-s1-debug-info-line-markers.md](TC-0336-cm10-s1-debug-info-line-markers.md) |
| TC-0337 | CM-10 S2：-O1 -g 的 SsaInstr.line 传播与 x64_ssa %line 输出 | L2 | 2026-12-31T22:58:00+08:00 | [TC-0337-cm10-s2-ssa-debug-line.md](TC-0337-cm10-s2-ssa-debug-line.md) |
| TC-0338 | CM-12 S1：L2 codegen_target 方言发射助手与直出 Tatum/NASM 指令（暂不翻转 ABI） | L2 | 2026-12-31T23:12:00+08:00 | [TC-0338-cm12-s1-dialect-emitter-hooks.md](TC-0338-cm12-s1-dialect-emitter-hooks.md) |
| TC-0339 | CM-12 S1b：L2 数据段方言发射助手（直出 Tatum/NASM db/dq/times/resb） | L2 | 2026-12-31T23:25:00+08:00 | [TC-0339-cm12-s1b-data-dialect-emitters.md](TC-0339-cm12-s1b-data-dialect-emitters.md) |
| TC-0340 | CM-12 S1c：L2 符号地址 lea 方言发射助手（直出 Tatum/NASM [rel sym]） | L2 | 2026-12-31T23:35:00+08:00 | [TC-0340-cm12-s1c-lea-dialect-emitters.md](TC-0340-cm12-s1c-lea-dialect-emitters.md) |
| TC-0341 | CM-13 S1：增强 static_assert(cond, "msg") 与双前端 eval_const_int 位运算/守卫对齐 | L2 | 2027-01-01T00:05:00+08:00 | [TC-0341-cm13-s1-const-eval-and-static-assert.md](TC-0341-cm13-s1-const-eval-and-static-assert.md) |
| TC-0342 | 修复 BUG-159：L2 extern 返回 pointer(T) 与无注解 let 指针推导的写宽误发射（8 字节→元素宽度） | L2 | 2027-01-01T00:18:33+08:00 | [TC-0342-fix-bug159-l2-u8-ptr-store-width.md](TC-0342-fix-bug159-l2-u8-ptr-store-width.md) |
| TC-0343 | CM-13 S2：标量 comptime function 与 comptime { ... } AST 解释器（双前端同步） | L2 | 2027-01-01T00:55:00+08:00 | [TC-0343-cm13-s2-scalar-comptime.md](TC-0343-cm13-s2-scalar-comptime.md) |
| TC-0344 | CM-13 S3：定长数组 comptime 常量表（let TABLE: T[N] = comptime { ... };，双前端同步） | L2 | 2027-01-01T01:05:00+08:00 | [TC-0344-cm13-s3-comptime-array-tables.md](TC-0344-cm13-s3-comptime-array-tables.md) |
| TC-0345 | CM-14 S1：硬件打包位域语法解析、布局校验与双前端诊断（ADR-0076） | L2 | 2027-01-01T01:18:00+08:00 | [TC-0345-cm14-s1-packed-bitfield-parse-validate.md](TC-0345-cm14-s1-packed-bitfield-parse-validate.md) |
| TC-0346 | CM-14 S2：硬件打包位域读/写降级、符号扩展与双前端端到端验证（ADR-0076） | L2 | 2027-01-01T01:30:00+08:00 | [TC-0346-cm14-s2-packed-bitfield-rw.md](TC-0346-cm14-s2-packed-bitfield-rw.md) |
| TC-0347 | CM-15 S1：零堆 dynamic(Trait) 动态 trait 对象语法解析、对象安全校验与一致性检查（ADR-0077） | L2 | 2027-01-01T02:06:00+08:00 | [TC-0347-cm15-s1-dynamic-trait-parse-validate.md](TC-0347-cm15-s1-dynamic-trait-parse-validate.md) |
| TC-0348 | 将许可由 MIT 切换为 Apache-2.0、新增 NOTICE/check_copyright.py 并补齐英文 SPDX 头（ADR-0078） | L3 | 2027-01-01T04:08:00+08:00 | [TC-0348-apache2-license-and-spdx.md](TC-0348-apache2-license-and-spdx.md) |
| TC-0349 | CM-15 S2：零堆 dynamic(Trait) 确定性 vtable 发射、值接收者 thunk 与间接调用降级（ADR-0077） | L2 | 2027-01-01T15:45:00+08:00 | [TC-0349-cm15-s2-dynamic-trait-vtable-dispatch.md](TC-0349-cm15-s2-dynamic-trait-vtable-dispatch.md) |
| TC-0350 | Translate key controlled documents to English source of truth with zh-Hans mirrors | L2 | 2027-01-01 | [TC-0350-english-source-of-truth-docs-translation.md](TC-0350-english-source-of-truth-docs-translation.md) |
| TC-0351 | Decouple check_copyright.py via tools/governance.json and add local drift manifest (Scheme A) | L2 | 2027-01-01 | [TC-0351-shared-tools-config-and-drift-manifest.md](TC-0351-shared-tools-config-and-drift-manifest.md) |
| TC-0352 | CM-21 S1: Contextual integer literal typing, range checks, and strict overload ambiguity rejection | L2 | 2027-01-01T18:40:00+08:00 | [TC-0352-cm21-s1-contextual-literal-typing.md](TC-0352-cm21-s1-contextual-literal-typing.md) |
| TC-0353 | Retire legacy L1 single-file bootstrap (matumc*.mtm) and rename L2 bootstrap artifacts to stage{1,2,3} | L2 | 2027-01-01T19:03:00+08:00 | [TC-0353-retire-l1-and-rename-bootstrap.md](TC-0353-retire-l1-and-rename-bootstrap.md) |
| TC-0354 | Unify compiler stage naming to matumc-stage{0,1,2,3} and emit final bootstrap/matumc | L2 | 2027-01-01T19:22:00+08:00 | [TC-0354-unified-compiler-stage-naming.md](TC-0354-unified-compiler-stage-naming.md) |
| TC-0355 | CM-21 S2: Built-in cstr type and c"..." literals (dual frontend) | L2 | 2027-01-01T19:38:00+08:00 | [TC-0355-cm21-s2-cstr-literals.md](TC-0355-cm21-s2-cstr-literals.md) |
| TC-0356 | Fix BUG-167: dynamic realloc growth for L2 ext_* symbol tables | L2 | 2027-01-01T20:05:00+08:00 | [TC-0356-bug167-l2-ext-tables-dynamic-growth.md](TC-0356-bug167-l2-ext-tables-dynamic-growth.md) |
| TC-0357 | Move project tracking records out of .ai/ and docs/ into tracking/ | L2 | 2027-01-01 | [TC-0357-move-tracking-records-out-of-ai.md](TC-0357-move-tracking-records-out-of-ai.md) |
| TC-0358 | Fix BUG-163: exact byte length for str literals in stage0 and 16-byte {ptr, len} str in self-hosted compiler | L2 | 2027-01-01T20:34:00+08:00 | [TC-0358-bug163-str-len-nul.md](TC-0358-bug163-str-len-nul.md) |
| TC-0359 | Fix BUG-168: save/restore GP registers in x64 #[interrupt] functions on both frontends | L2 | 2027-01-01T21:20:00+08:00 | [TC-0359-interrupt-save-gp-regs.md](TC-0359-interrupt-save-gp-regs.md) |
| TC-0360 | CM-03 S1 — Linux 宿主测试夹具平台化与 extern_let ELF 入口垫片（修复 38 例失败中的 A/B 簇） | L2 | 2027-01-01T22:20:00+08:00 | [TC-0360-cm03-s1-linux-fixture-and-extern-entry.md](TC-0360-cm03-s1-linux-fixture-and-extern-entry.md) |
| TC-0362 | matumc Linux 宿主默认目标与工具链接线（修复 BUG-171） | L2 | 2027-01-01 | [TC-0362-matumc-linux-host-default-target.md](TC-0362-matumc-linux-host-default-target.md) |
| TC-0363 | CM-10 S3 — forward -g to tatum-link on Linux and verify GDB source-line debugging | L1 | 2027-01-01 | [TC-0363-cm10-s3-linux-gdb-source-line.md](TC-0363-cm10-s3-linux-gdb-source-line.md) |
| TC-0364 | CM-03 — matumc Linux host self-hosted suite bring-up (dialect for explicit targets, POSIX vtable emission, fixture gaps) | L2 | 2027-01-02 | [TC-0364-matumc-linux-selfhost-suite-bringup.md](TC-0364-matumc-linux-selfhost-suite-bringup.md) |
| TC-0365 | CM-12 S2 — matumc native SysV default ABI on linux-x64 (+ BUG-175 Win32-shim port re-mapped to SysV); close ADR-0053 Decision 11 deviation | L3 | 2027-01-02 | [TC-0365-cm12-s2-linux-native-sysv-default-abi-and-shim-port.md](TC-0365-cm12-s2-linux-native-sysv-default-abi-and-shim-port.md) |
| TC-0366 | Build-input constant injection (`build_const` / `--build-define`) and product version identity (`-V` / `--version`, `tools/version.py` gate) | L3 | 2027-01-02 | [TC-0366-build-input-constant-injection-and-version-identity.md](TC-0366-build-input-constant-injection-and-version-identity.md) |
| TC-0367 | CM-03 S3: align Linux-host L2 UEFI freestanding object format to COFF64 (`-f win64`) | L3 | 2027-01-02 | [TC-0367-cm03-s3-linux-uefi-coff-object-format.md](TC-0367-cm03-s3-linux-uefi-coff-object-format.md) |
| TC-0368 | Fix BUG-178: C11 implicit struct-to-pointer argument address decay | L2 | 2027-01-02T09:58:34+08:00 | [TC-0368-bug178-c11-struct-to-pointer-arg-decay.md](TC-0368-bug178-c11-struct-to-pointer-arg-decay.md) |
| TC-0369 | CM-12 S3 — Phase out convert_masm_to_linux shim (remove directive rewriting & isolate remaining ptr-strip) | L3 | 2027-01-02 | [TC-0369-cm12-s3-remove-convert-masm-to-linux.md](TC-0369-cm12-s3-remove-convert-masm-to-linux.md) |
| TC-0370 | CM-12 S3b — Replace remaining 437 `<size> ptr` literals and delete `normalize_linux_operands` | L3 | 2027-01-02 | [TC-0370-cm12-s3b-replace-ptr-strip-and-delete-normalize.md](TC-0370-cm12-s3b-replace-ptr-strip-and-delete-normalize.md) |
| TC-0371 | CM-12 S2b — matumc native SysV default ABI on darwin-x64 and port emit_darwin_win64_shims | L3 | 2027-01-02 | [TC-0371-cm12-s2b-darwin-sysv-default-abi.md](TC-0371-cm12-s2b-darwin-sysv-default-abi.md) |
| TC-0372 | CM-12 S3c — Remove convert_masm_to_darwin, emit_line_strip_ptr, and is_linux_shim_sym | L3 | 2027-01-02 | [TC-0372-cm12-s3c-remove-convert-masm-to-darwin.md](TC-0372-cm12-s3c-remove-convert-masm-to-darwin.md) |
| TC-0373 | CM-22 S1+S2 — #[interrupt] signature validation, cld prologue, and L2 #[naked] body check parity | L2 | 2027-01-02T12:32:00+08:00 | [TC-0373-cm22-s1-s2-interrupt-contract-and-cld.md](TC-0373-cm22-s1-s2-interrupt-contract-and-cld.md) |
| TC-0374 | CM-16 S1 — Fine-grained --target-feature flags, validation, and #[cfg(target_feature = "...")] | L2 | 2027-01-02T13:15:00+08:00 | [TC-0374-cm16-s1-target-feature-flags-and-cfg.md](TC-0374-cm16-s1-target-feature-flags-and-cfg.md) |
| TC-0375 | CM-16 S2 — Compile-time popcnt/tzcnt/lzcnt intrinsics and opportunistic -O1 cmov* | L2 | 2027-01-02T13:35:00+08:00 | [TC-0375-cm16-s2-bit-intrinsics-and-cmov.md](TC-0375-cm16-s2-bit-intrinsics-and-cmov.md) |
| TC-0376 | CM-16 S3 — C11 SSA automatic loop vectorization behind +avx2 / +fma | L2 | 2027-01-02T14:08:00+08:00 | [TC-0376-cm16-s3-ssa-auto-vectorization.md](TC-0376-cm16-s3-ssa-auto-vectorization.md) |
| TC-0377 | CM-16 S2 L2 parity — opportunistic -O1 cmovne in asm_peephole.mtm | L2 | 2027-01-02T21:14:00+08:00 | [TC-0377-cm16-s2-l2-cmovne.md](TC-0377-cm16-s2-l2-cmovne.md) |
| TC-0378 | Forward call metadata (sym_plain_extern, sym_export_name, call_abi) in C11 SSA IR | L2 | 2027-01-02T21:33:00+08:00 | [TC-0378-ssa-call-metadata-forwarding.md](TC-0378-ssa-call-metadata-forwarding.md) |
| TC-0379 | Keep str-to-pointer call arguments in C11 SSA IR (BUG-158 parity) | L2 | 2027-01-02T21:46:00+08:00 | [TC-0379-ssa-str-to-ptr-call-args.md](TC-0379-ssa-str-to-ptr-call-args.md) |
| TC-0380 | Keep aggregate-to-pointer decay call arguments in C11 SSA IR (BUG-178 parity) | L2 | 2027-01-02T21:53:00+08:00 | [TC-0380-ssa-decay-agg-ptr-call-args.md](TC-0380-ssa-decay-agg-ptr-call-args.md) |
| TC-0381 | Emit SSA immediate values for AST_SIZEOF, AST_ALIGNOF, AST_OFFSETOF, and AST_COMPTIME_BLOCK | L2 | 2027-01-02T21:57:00+08:00 | [TC-0381-ssa-const-query-imm.md](TC-0381-ssa-const-query-imm.md) |
| TC-0382 | Forward sret hidden-pointer calls (IRF_SRET) in C11 SSA IR | L2 | 2027-01-02T22:00:00+08:00 | [TC-0382-ssa-sret-call-forwarding.md](TC-0382-ssa-sret-call-forwarding.md) |
| TC-0383 | Emit SSA IR_LOAD for local arrays and forward array-param call args | L2 | 2027-01-02T22:08:00+08:00 | [TC-0383-ssa-local-array-param.md](TC-0383-ssa-local-array-param.md) |
| TC-0384 | Emit SSA entry block params for array parameters (clear final 2 L11877 hits) | L2 | 2027-01-02T22:11:00+08:00 | [TC-0384-ssa-array-param-entry.md](TC-0384-ssa-array-param-entry.md) |
| TC-0385 | Close unconditional SSA fallbacks for cstr, str.len, packed bitfields, and dyn Trait copies | L2 | 2027-01-02T22:22:00+08:00 | [TC-0385-ssa-batch-a-cstr-strlen-bitfield-dyn.md](TC-0385-ssa-batch-a-cstr-strlen-bitfield-dyn.md) |

### Completed（2）

| Card | Title | Level | Created | Location |
| --- | --- | --- | --- | --- |
| TC-0015 | 内联汇编改用 tatum 语法子集（T-14） | L2 | 2026-11-17T18:40:00+08:00 | [TC-0015-inline-asm-tatum.md](TC-0015-inline-asm-tatum.md) |
| TC-0091 | 用 tatum TC-378 原生 iretq 替换 isr.asm 硬编码 | L1 | 2026-12-17 | [TC-0091-isr-native-iretq.md](TC-0091-isr-native-iretq.md) |

### Abandoned（1）

| Card | Title | Level | Created | Location |
| --- | --- | --- | --- | --- |
| TC-0100 | T-20c ② 内核堆分配器（malloc/realloc/free 对接堆钩子 + heaptest + Bochs new/delete 验收） | L1 | 2026-12-18 | [TC-0100-t20c-kernel-heap.md](TC-0100-t20c-kernel-heap.md) |

### Approved（1）

| Card | Title | Level | Created | Location |
| --- | --- | --- | --- | --- |
| TC-0164 | TC-0164 i128/u128 整数类型支持（ADR-0050 Proposed） | - | - | [TC-0164-i128-u128.md](TC-0164-i128-u128.md) |

### Ready（1）

| Card | Title | Level | Created | Location |
| --- | --- | --- | --- | --- |
| TC-0087 | M6 长期开发计划：Matum + Tatum x64 裸机引导与命令行操作系统（Bochs 验证） | L2 | 2026-12-16 | [TC-0087-x64-freestanding-os-plan.md](TC-0087-x64-freestanding-os-plan.md) |

### Unknown（24）

| Card | Title | Level | Created | Location |
| --- | --- | --- | --- | --- |
| TC-0036 | TC-0036 git: 依赖获取分支实现 | - | - | [TC-0036-git-fetch.md](TC-0036-git-fetch.md) |
| TC-0037 | TC-0037 I-12 平台抽象收口（消除非 platform/ 处的 `#ifdef _WIN32`） | - | - | [TC-0037-platform-abstraction-i12.md](TC-0037-platform-abstraction-i12.md) |
| TC-0038 | TC-0038 Win32 原生入口与 GetCommandLineA 参数解析 | - | - | [TC-0038-win32-native-entry-and-cmdline.md](TC-0038-win32-native-entry-and-cmdline.md) |
| TC-0039 | TC-0039 I/O 原语改用 kernel32（WriteFile / ReadFile） | - | - | [TC-0039-kernel32-io-primitives.md](TC-0039-kernel32-io-primitives.md) |
| TC-0040 | TC-0040 接入 Tatum + tatum-link 实现自举闭环 | - | - | [TC-0040-tatum-bootstrap-toolchain.md](TC-0040-tatum-bootstrap-toolchain.md) |
| TC-0041 | TC-0041 堆分配与内存原语全量脱敏（阶段 3） | - | - | [TC-0041-crt-free-heap-and-memory.md](TC-0041-crt-free-heap-and-memory.md) |
| TC-0069 | TC-0069 — L2 `io` 内置函数与整数/枚举转换内置函数 | - | - | [TC-0069-l2-io-and-int-casts.md](TC-0069-l2-io-and-int-casts.md) |
| TC-0070 | TC-0070 — L2 无符号整数运算语义与结构体值拷贝 | - | - | [TC-0070-l2-unsigned-ops-and-struct-copy.md](TC-0070-l2-unsigned-ops-and-struct-copy.md) |
| TC-0071 | TC-0071 — L2 库搜索路径（`-L`/`MATUM_LIB_PATH`/`--config`）与 `import` 解析 | - | - | [TC-0071-l2-libpath-and-imports.md](TC-0071-l2-libpath-and-imports.md) |
| TC-0072 | TC-0072 — L2 结构体按值传参/返回 ABI 与形实参类型校验 | - | - | [TC-0072-l2-struct-by-value.md](TC-0072-l2-struct-by-value.md) |
| TC-0073 | TC-0073 — L2 `f32`/`f64` 浮点字面量、SSE2 运算、隐式/显式转换与格式化输出 | - | - | [TC-0073-l2-floats.md](TC-0073-l2-floats.md) |
| TC-0074 | TC-0074 — L2 文件 I/O 原语（`__file_*`）对齐与 `sys_exec` 套件通过 | - | - | [TC-0074-l2-file-intrinsics-and-sys-exec.md](TC-0074-l2-file-intrinsics-and-sys-exec.md) |
| TC-0075 | TC-0075 — L2 `class` 面向对象（单继承、`new`/`delete`、方法分发与 `#[must_use]`）对齐 | - | - | [TC-0075-l2-class-and-must-use.md](TC-0075-l2-class-and-must-use.md) |
| TC-0076 | TC-0076 — L2 `memory` 内存管理内核与容器库（`memory.mtm`/`buffer.mtm`）对齐 | - | - | [TC-0076-l2-memory-and-buffer.md](TC-0076-l2-memory-and-buffer.md) |
| TC-0077 | TC-0077 — L2 规模上限扩容与 Windows 大栈帧逐页探测（`limits` 5/5 对齐） | - | - | [TC-0077-l2-limits-and-stack-probe.md](TC-0077-l2-limits-and-stack-probe.md) |
| TC-0078 | TC-0078 — L2 `modules` 模块系统（`import ... as`、限定名、可见性与诊断）对齐 | - | - | [TC-0078-l2-modules-alignment.md](TC-0078-l2-modules-alignment.md) |
| TC-0099 | TC-0099 T-19 单态化泛型（`type` 参数化类型别名 + 泛型函数 + `__T<hash>` 符号名编码，双前端同步） | - | - | [TC-0099-t19-monomorphized-generics.md](TC-0099-t19-monomorphized-generics.md) |
| TC-0138 | --- | - | - | [TC-0138-resolve-closure.md](TC-0138-resolve-closure.md) |
| TC-0140 | TC-0140 Atalanta 静态用户代码 | - | - | [TC-0140-atalanta-static-user-code.md](TC-0140-atalanta-static-user-code.md) |
| TC-0251 | TC-0251 — 修复 BUG-115 / BUG-116 | - | - | [TC-0251-fix-bug115-bug116.md](TC-0251-fix-bug115-bug116.md) |
| TC-0252 | TC-0252 — 修复 BUG-117（mod_idx == 0 与 src/lib 哨兵 -1 碰撞导致跨模块 sret 丢失） | - | - | [TC-0252-fix-bug117.md](TC-0252-fix-bug117.md) |
| TC-0288 | TC-0288 — ADR-0070 路线 A S1：TinyCC 编译 `matum` stage0 与双宿主交叉固定点验证 | - | - | [TC-0288-adr0070-tinycc-s1-probe.md](TC-0288-adr0070-tinycc-s1-probe.md) |
| TC-0289 | TC-0289 — ADR-0070 路线 A S2：全链路 TinyCC 闭环验证（`tatum c8302c62` + `matum 263df82`） | - | - | [TC-0289-adr0070-tinycc-s2-full-chain.md](TC-0289-adr0070-tinycc-s2-full-chain.md) |
| TC-0297 | TC-0297 — TinyCC 0.9.28rc vs GCC 15.2 编译 `matum` C11 stage0 基准实测 | - | - | [TC-0297-tinycc-vs-gcc-c11-bench.md](TC-0297-tinycc-vs-gcc-c11-bench.md) |
