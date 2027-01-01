---
card_id: TC-0268
title: ADR-0061 M4a：MaybeUninit(T) 与确定性初始化规则收紧（策略 A，双前端）
status: Done
level: L3
owner: funnyddq
created: 2026-12-30T08:15:00+08:00
---

# TC-0268 ADR-0061 M4a：`MaybeUninit(T)` 与确定性初始化规则收紧（策略 A）

## 1. 任务目标

按已批准的 [ADR-0061](../../docs/adr/0061-maybe-uninit-and-init-tightening.md)（`Accepted`，2026-12-30），在双前端（C11 `src/` 与 L2 `compiler/src/`）落地内存模型 **M4a**：

1. **提供零开销 `core::MaybeUninit(T)`**：在 `src/lib/core.mtm`（及必要时编译器内建识别）提供与 `T` 同尺寸同对齐、无判别位、无 Drop Flag 的延迟初始化容器：
   - 安全操作：`uninit()`、`new(val)`、`write(m, val)`、`as_ptr(m)`、`as_mut_ptr(m)`；
   - 非安全操作（须 `unsafe`）：`assume_init(m)`、`assume_init_ref(m)`、`assume_init_mut(m)`。
2. **收紧 `address(uninit)` 规则（策略 A）**：
   - 安全区（`!in_unsafe`）对处于 `Uninit` 状态的局部变量（标量或聚合）执行 `address(x)` 报 `compile_error`：
     - `cannot take address of uninitialized local variable '<name>' outside unsafe block`
   - `unsafe` 块/函数内（`in_unsafe`）放行 `address(uninit)` 并保守将 `x` 置为 `Init`（兼容 C/UEFI/OS 出参写法）。
3. **收紧聚合局部变量部分初始化规则（最小可行版）**：
   - 禁止对未初始化 `struct` 仅赋值单个字段后就整体读取/返回/按值传参/整体 `borrow(s)`；
   - 按需支持逐字段位掩码追踪（普通 `struct` 字段数 ≤ 32/64），未赋值字段读取与整体读取均报既有 `use of uninitialized local variable '<name>'`；
   - 固定数组与超宽结构体保持保守（未整体赋值前禁整体读，允许下标赋值/读取）。
4. **存量库与测试迁移**：按 `AGENTS.md` §5 迁移因规则收紧失效的存量正例（优先 `MaybeUninit(T)` 或整体赋值；确属 FFI/出参契约则显式包裹 `unsafe`），不静默删测或弱化断言。

## 2. 五要素设计方案

1. **改动点与文件**：
   - `src/lib/core.mtm`：新增 `MaybeUninit(T)` 定义及配套安全/`unsafe` 辅助原语（与双前端单态化能力对齐；若无参泛型构造函数受限，按 `ADR-0061` 决策 1 实现注记采用等价带类型实参/内建形式并在本卡记录）。
   - `src/ir/irgen.c`：
     - 在 `DiCtx` 中维护 `in_unsafe` 深度（函数声明 `decl->is_unsafe` 初始为 1，进入 `AST_UNSAFE` 块时 `+1`、退出时 `-1`）；
     - 在 `di_check_expr_mode`（现 L6327 的 `address(x)` M1 过渡兼容点）区分 `in_unsafe`：安全区对 `Uninit` 变量报 `cannot take address of uninitialized local variable '<name>' outside unsafe block`；`unsafe` 内保持 `di_mark_init_root`；
     - 在 `di_check_stmt` / `DiCtx` 中收紧 `struct` 字段赋值：不再首次字段赋值即把整个 `s` 置为 `Init`，改为字段级位掩码追踪（或在 `di_init_mask` 满位时才提升整体状态）。
   - `compiler/src/sema_mem.mtm`：与 C11 逐字同构实现 `DiCtx.in_unsafe`、安全区 `address(uninit)` 诊断与聚合字段级初始化掩码。
   - `src/lib/buffer.mtm` / `src/lib/memory.mtm` / `tests/`：排查并迁移触发新禁令的存量 `let out: Slice; buf.as_slice(address(out));` 等安全区延迟初始化写法。
   - `tests/`：新增 `tests/maybe_uninit/`（或归入既有确定性初始化套件）覆盖：
     - 正例：`MaybeUninit` `uninit → write → unsafe { assume_init }`、`assume_init_ref`/`assume_init_mut`、零开销 `size_of`/`align_of` 断言、`unsafe { f(address(x)) }` 出参、结构体全字段逐一赋值后整体读取；
     - 负例：安全区 `address(uninit)` 标量/聚合、安全区调用 `assume_init`、只写一半结构体字段就整体读取、读取未赋值字段、未整体初始化数组整体读取（逐字断言诊断）。
   - 受控文档收口时同步：`docs/03-requirements.md`、`docs/06-low-level-design.md`、`docs/07-traceability.md`。
2. **技术取向**：
   - 纯前端静态检查 + 零开销库类型，不新增 IR 方言或运行时标志位（I-01 / I-02 / I-03）。
   - 双前端 `src/ir/irgen.c` 与 `compiler/src/sema_mem.mtm` 同构实现，诊断文案逐字一致（I-05）。
3. **兼容性与影响面**：
   - 安全区 `let x: i32; let p = address(x); return x;` 与 `let s: S; s.a = 1; return s;` 将从“静默放行”变为“编译报错”；
   - `unsafe` 块/函数内的 FFI/UEFI 出参 `address(uninit)` 行为完全保留，零改动成本；
   - `src/lib/buffer.mtm` 与 `src/lib/memory.mtm` 等预置库中安全区出参调用需同步迁移（开工第一步先全仓盘点）。
4. **被否决方案及理由**：
   - **策略 B（连 `unsafe` 内也禁止 `address(uninit)`）**：用户已拍板策略 A（详见 `ADR-0061` 与 `docs/04-tech-selection.md` §7.6.1），避免 C/UEFI 高频出参写法过度啰嗦。
   - **在 `MaybeUninit(T)` 上附加运行期 `is_init: bool` 标志位**：违背零运行时开销与 C1 无 Drop Flag 原则。
   - **一次性强改所有方法调用 `b.init()`**：若开工盘点发现 `b.init()` 存量面过大，按 `ADR-0061` 复审触发条件拆为 `M4a-1`（`MaybeUninit(T)` + 安全区 `address(uninit)`）与 `M4a-2`（聚合字段级掩码收紧）。
5. **验证方式与期望值来源**：
   - 新增正/负例在 C11 与 L2 双前端全绿且负例逐字匹配 `ADR-0061` 决策 4 诊断；
   - `python tools/format.py src/ir/irgen.c`；
   - `python tools/verify.py --bootstrap` 退出码 `0`（文档门禁 + C11 全量 + L2 13 模块固定点 + L2 全量 0 Failed）。

## 3. 验收标准

- [x] `src/lib/core.mtm` 提供零开销 `MaybeUninit(T)`（注：因现有泛型解析器要求类型实参为具体类型，按 `ADR-0061` 决策 1 实现注记本卡先落地 `type MaybeUninit(T) = struct { value: T; };`；其尺寸/对齐与同形裸 `struct` 一致，`MaybeUninit(i64)` 与 `MaybeUninit(Pair)` 均实测 8 字节）；
- [x] 安全区 `address(uninit)` 双前端均报 `cannot take address of uninitialized local variable '<name>' outside unsafe block`；`unsafe` 内放行并视作 `Init`；
- [x] 结构体仅写部分字段就整体读取/返回/按值传参/整体 `borrow` 或读未赋值字段，双前端均报 `use of uninitialized local variable '<name>'`；嵌套字段 `p.inner.value = 3` 按顶层字段置位放行；
- [x] 存量 `compiler/src/main.mtm` 与 9 个存量测试夹具按 `AGENTS.md` §5 完成最小面迁移，无静默删测或弱化断言；
- [x] `python tools/verify.py --bootstrap` 退出码 `0`（C11 `1015/1015`、L2 13 模块固定点 `4EDDEDA3BFD9707D1C71F7AAF34A22D531773A6CAF656599FE77B852DF9DA732`、L2 `788/788`）。
