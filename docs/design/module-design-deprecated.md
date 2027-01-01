---
title: Matum 模块系统设计草案
doc_id: DESIGN-MODULE-DRAFT
version: 0.2
status: Deprecated
owner: funnyddq
last_reviewed: 2026-12-10
source_of_truth: false
---

> **状态：Deprecated（2026-12-10），由 [ADR-0016](../adr/0016-four-layer-package-architecture.md) 取代。** 本文的 `require` / 按符号 `import` / `export` 草案已被 ADR-0016 的四层模型收敛替代，相关任务 T-09 一并废弃，由 T-16 承接。保留全文仅作决策历史，**不得当作现状或未来的设计方案引用**。
>
> 现状态（已实现）以 `design/architecture.md` §2.3–2.4 为准；目标态以 ADR-0016 为准。本文包含尚未实现的构想，其语法示例（如 `fn` / `*Buffer`）也不符合当前语言规范（`.mtm` + `function`/`let` / `pointer(T)`）。

一、推荐的语法设计
1. require：声明模块依赖
module matum.io;

require matum.memory;
require matum.platform;


这表示 matum.io 在构建和编译时依赖 matum.memory 与 matum.platform。

即使当前源码暂时没有直接使用这两个模块中的符号，依赖关系仍然可以明确记录在模块声明中。
2. import：导入指定符号
import matum.memory.Buffer;
import matum.memory.buffer_init;
import matum.memory.buffer_destroy;


之后可以直接使用：
fn initialize(buffer: *Buffer) -> void {
    buffer_init(buffer);
}


import 只引入指定符号的名称，不意味着当前模块自动公开这些符号，也不代表整个模块依赖关系已经被完整声明。

我建议第一版只支持显式符号导入，不支持自动导入整个模块的所有符号。这样可以减少名称冲突，并使源码依赖更加清晰。
3. export：公开模块接口
module matum.io;

require matum.memory;

export fn read_buffer(buffer: *matum.memory.Buffer) -> isize;
export fn write_buffer(buffer: *matum.memory.Buffer) -> isize;


这里的 export 表示 matum.io 自身对外提供的函数。它们的具体实现可以位于同一模块的其他源文件中。
二、三个关键字的职责对比
关键字	作用对象	作用
require	模块	声明模块依赖
import	符号	引入外部符号的名称
export	符号	将当前模块中的符号公开给外部

这种设计比单纯使用 import module 更清晰，因为它不会让同一个关键字同时承担依赖管理与名称导入两种职责。
三、依赖与导入为什么要分开？
假设 matum.io 依赖 matum.memory。
module matum.io;

require matum.memory;


模块内的某个源文件使用：
import matum.memory.Buffer;


另一个源文件则使用：
import matum.memory.buffer_init;


此时，整个模块只有一条模块依赖，但不同源文件可以导入不同的符号。

这种设计有三个优点：
1. 模块依赖统一管理。 编译器能够从模块声明中建立完整的依赖图。
2. 符号使用更加明确。 编译器可以检查具体使用了哪些外部接口。
3. 模块内部实现更容易组织。 多个源文件可以共享模块级依赖，但不必导入所有符号。
四、我建议额外规定的语义
有几个边界需要在 Matum 语言规范中明确。
- require 不能自动让依赖模块的全部符号在当前作用域中可见。
- import 只能导入目标模块公开的符号，不能绕过访问控制。
- import 的目标模块必须属于当前模块允许依赖的模块集合。
- export 不应自动重导出当前模块所依赖的其他模块。
- 如果一个被 require 的模块最终没有被实际使用，编译器可以给出未使用依赖警告，但不宜一开始就强制报错。
另外，建议区分模块依赖和最终链接依赖：一个模块可能依赖另一个模块的接口，但是否需要链接其目标代码，要根据实际符号引用、外部实现和构建目标决定。
五、最终推荐
我建议 Matum 采用以下规则：
module matum.io;

require matum.memory;
require matum.platform;

import matum.memory.Buffer;
import matum.memory.buffer_init;

export fn read_buffer(buffer: *Buffer) -> isize;


这里的代码只是模块声明示例，具体的函数实现、类型布局和文件组织可以另行规定。

核心原则是：require 管模块，import 管名称，export 管公共接口。

还有一个细节值得提前决定：import 是否允许给符号设置别名，例如 import matum.memory.Buffer as MemoryBuffer;。我建议支持这种形式，但可以放到基础模块系统稳定之后再实现。

六、当前实现状态（C 前端）
以上是基于 `require` / 按符号 `import` 的理想设计，目前 C 前端实现的是文件级模块与命名空间隔离，语法为：

- `module name;` 声明文件模块名，`import "path" [as alias];` 导入整个文件模块。
- `export` 只作用于顶层函数和全局变量；结构体、类、枚举按模块隔离，可通过限定名访问。
- 每个模块的顶层符号在合并前重命名为 `<规范化模块名>__<原名>`；根模块保持原名以维持 `main`、`print` 等运行时入口。
- 跨模块访问使用 `alias.symbol`、`alias.Type`、`alias.Type.Variant`、`new alias.Type(...)`；未写 `as` 时默认别名取文件名。

尚未实现：`require` 依赖声明、按符号 `import`、跨模块重导出，以及稳定的二进制模块 ABI。自举前端 `matumc.mtm` 尚不支持 `module` / `import` / `export`。详见 architecture.md §2.3–2.4 与 keywords.md 的模块关键字说明。
