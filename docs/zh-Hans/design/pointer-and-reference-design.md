---
title: Matum 语言指针与引用类型设计规范
doc_id: DESIGN-PTRREF
version: 0.1
status: Draft
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# Matum 语言指针与引用类型设计规范 (v1.0)

> 本文件为 [`docs/design/pointer-and-reference-design.md`](../../design/pointer-and-reference-design.md) 的中文译文镜像；英文文档为唯一事实源，只改本镜像无需升级版本号。

**适用领域**：操作系统内核开发、UEFI 固件与应用开发\
**设计目标**：高效（零抽象开销）、现代（类型安全与清晰语法）、实用（贴合硬件掌控力与 C/UEFI ABI 互操作）

---

## 1. 设计哲学与核心架构

Matum 采用**双轨制指针模型（安全引用 + 裸指针）**，并引入**胖指针切片**接管常规缓冲区遍历，在硬件掌控力与内存安全之间取得实用平衡：

1. **变量声明风格**：采用 `x: Type` 顺序，类型从左到右自然阅读，便于挂载 `mut`、`volatile`、`align(N)` 等底层修饰符。
2. **默认只读原则**：所有引用、指针与切片默认只读，显式标注 `mut` 才允许写入，消除满屏 `const` 噪音。
3. **短关键字类型语法**：使用 `ref`、`ptr` 等短关键字替代 `*`、`&`、`^`，彻底避免与内核高频位运算（按位与、异或）及乘法产生视觉冲突。
4. **安全与危险显式隔离**：安全引用与切片无需 `unsafe`；所有底层裸指针危险操作统一收口至 `unsafe` 代码块内。

---

## 2. 核心类型矩阵

修饰符统一写在 `ptr` / `ref` 之后、目标类型之前。

| 类型 | 语法示例 | 可空性 | 指针算术 | `unsafe` 要求 | 典型应用场景 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **安全引用** | `ref T` / `ref mut T` | **强制非空** | 禁止 | 无需 | 日常函数传参、结构体安全借用 |
| **可空引用** | `Option<ref T>` | 显式可空（空指针优化 NPO，占 8 字节） | 禁止 | 无需 | 可能失败的对象查询与返回 |
| **胖指针切片** | `[]T` / `[]mut T` | **强制非空**（允许 `len == 0`） | 仅安全索引 `s[i]` | 无需 | UEFI `GetMemoryMap` 缓冲区、ELF 段、内核日志 |
| **裸指针** | `ptr T` / `ptr mut T` | **默认可空**（`null`） | 允许 | 解引用与算术需 `unsafe` | 页表、侵入式链表、硬件驱动、C ABI 交互 |
| **不透明指针** | `ptr void` / `ptr mut void` | **默认可空** | 禁止 `p + n`，允许 `byte_add` | 强转需 `unsafe` | UEFI `EFI_HANDLE`、通用内存分配器 |
| **MMIO 易变指针** | `ptr volatile mut u32` | 默认可空 | 允许 | 需 `unsafe` | APIC、PCIe BAR、串口等硬件寄存器 |
| **显式对齐指针** | `ptr align(4096) mut PageTable` | 默认可空 | 允许（需保持对齐） | 需 `unsafe` | x64 PML4/PDPT 页表、DMA 缓冲区 |

---

## 3. 运算符与语义规则

### 3.1 取址与解引用

* **取引用 / 取裸指针**：与类型声明保持对称，使用关键字 `ref x`、`ref mut x`、`ptr x`、`ptr mut x`。
* **后缀解引用 (`.*`)**：采用 `p.*` 进行后缀解引用，链式访问从左到右自然书写（如 `p.*.next.*.val`），彻底告别 C 语言多层括号嵌套（`(*p->next).val`）。
  * **安全引用**：访问成员时支持自动解引用（`r.field`）；读取或写入整个目标值时使用 `r.*`。
  * **裸指针**：必须在 `unsafe` 块内显式使用 `p.*` 解引用。

### 3.2 裸指针算术（仅限 `unsafe` 块内）

为避免 C 语言中混用元素偏移与字节偏移导致的高频 Bug，Matum 采用**运算符 + 方法并存**的设计：

* **按元素步进**：`p + n`、`p - n`（步长为 `sizeof(T)`）；同类指针相减 `p1 - p2` 返回元素差值 `isize`。
* **按字节步进**：`p.byte_add(off)`、`p.byte_sub(off)`（步长为 1 字节，直接返回同类型指针，无需强转 `ptr u8`）。
* **不透明指针 (`ptr void`)**：因无元素大小，禁止 `p + n`，仅允许 `p.byte_add(off)` 或显式强转 `as ptr T`。

### 3.3 硬件与底层属性

* **`volatile` 语义**：修饰裸指针（如 `ptr volatile mut u32`），保证编译器绝不合并、消除或重排对该地址的读写操作。
* **`align(N)` 对齐约束**：支持在类型与指针上标注字节对齐（如 `align(4096)`），在类型转换与赋值时由编译器执行静态对齐检查。

---

## 4. 内存安全模型与 `unsafe` 边界

### 4.1 轻量级逃逸分析（无显式生命周期）

为了在保证基础内存安全的同时降低编译器复杂度与内核开发心智负担（避免编写侵入式链表、页帧分配器时与借用检查器搏斗）：

* 编译器在函数内执行**局部控制流（CFG）逃逸分析**，**禁止将局部栈变量的 `ref` 返回给调用方或存入全局静态变量**。
* 不引入显式生命周期标注（如 Rust 的 `'a`）。

### 4.2 `unsafe` 隔离清单

仅以下 4 类操作必须显式包裹在 `unsafe { ... }` 块中：

1. 裸指针解引用（`p.*`）。
2. 裸指针算术运算（`p + n`、`p - n`、`p.byte_add(off)`）。
3. 整数与裸指针互转（如 `0xFEE0_0300 as ptr volatile mut u32`）及跨类型、跨对齐约束的强制转换。
4. 调用外部 C / UEFI ABI 函数或执行内联汇编。

---

## 5. 实战示例场景

### 场景 A：UEFI 协议定位与安全引用提升

展示如何通过 `ptr mut void` 与裸指针输出参数无缝对接 UEFI C ABI，并在校验非空后提升为安全引用交给上层使用。

```matum
// 对接 UEFI C ABI：使用 ptr mut void 与裸指针输出参数
extern "efiapi" fn locate_protocol(
    protocol: ptr EfiGuid,
    registration: ptr mut void,
    interface: ptr mut (ptr mut void),
) -> EfiStatus;

fn init_gop(bs: ref EfiBootServices, gop_guid: ref EfiGuid) -> Option<ref mut EfiGop> {
    raw_iface: ptr mut void = null;

    status := unsafe {
        locate_protocol(ptr gop_guid.*, null, ptr mut raw_iface)
    };

    if status != EFI_SUCCESS || raw_iface == null {
        return None;
    }

    // 确认非空且合法后，转换为具名类型并提升为安全引用
    gop_ptr := unsafe { raw_iface as ptr mut EfiGop };
    return Some(unsafe { ref mut gop_ptr.* });
}
```

### 场景 B：x64 APIC MMIO 寄存器写入

展示整数转 `volatile` 裸指针与后缀解引用赋值，确保硬件写入不被编译器优化。

```matum
fn lapic_send_eoi(lapic_base: usize) {
    eoi_reg := unsafe { (lapic_base + 0xB0) as ptr volatile mut u32 };
    unsafe {
        eoi_reg.* = 0;
    }
}
```

### 场景 C：4KB 页对齐指针与切片安全遍历

展示 `align(4096)` 约束页表地址，并通过胖指针切片安全清零页表项。

```matum
fn clear_page_table(pml4: ptr align(4096) mut PageTable) {
    entries: []mut u64 = unsafe { pml4.*.entries[0..512] };
    for i in 0..entries.len {
        entries[i] = 0;
    }
}
```

### 场景 D：ACPI 变长表解析（后缀解引用 + 字节偏移）

展示如何使用 `byte_add` 与后缀解引用优雅地遍历变长内核数据结构，告别 C 语言的 `(uint8_t*)` 强转。

```matum
fn next_madt_entry(curr: ptr MadtEntryHeader) -> ptr MadtEntryHeader {
    return unsafe {
        curr.byte_add(curr.*.length as usize)
    };
}
```

---

## 6. 与 ADR-0033 的关系（子集关系）

本规范是**更大的双轨制设计**（安全引用 + 裸指针 + 胖指针切片），覆盖 `ptr` 重命名、切片 `[]T`、后缀解引用 `.*`、`Option<ref T>`、MMIO 易变指针等远期能力。

**ADR-0033（2026-12-21，引用类型）只采纳本规范的「安全引用」方向**，落地为已实现子集：

- 采纳：`ref(T)`（只读引用）与 `mut ref(T)`（可变引用），与 `pointer(T)` 并存；另落地只读原始指针 `pointer(immut T)` 与通用 `const` 限定符（`const` 关绑定、`immut` 关 pointee，正交）。
- 否决/未授权（本规范中但 ADR-0033 不落地）：`ptr` 重命名（保留 `pointer`）、切片 `[]T` / `[]const T` / `[]mut T`、后缀解引用 `.*`、`Option<ref T>`、MMIO 易变指针修饰符。

因此本规范的 §2 类型矩阵、§3 运算符语义、§4 `unsafe` 边界中凡涉及 `ptr`、切片、`.*`、`Option` 的内容均为**目标设计**，不代表当前实现；当前已实现的语言事实源见 `design/design.md` §1.5 与 `design/architecture.md` §6.2.1（ADR-0033 子集）。
