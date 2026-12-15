# TC-0078 — L2 `modules` 模块系统（`import ... as`、限定名、可见性与诊断）对齐

- **任务编号**: TC-0078
- **关联需求**: T-17 (M5 多模块自举编译器 L2 模块系统与诊断对齐)
- **变更级别**: L2（`compiler/src/` 内部解析/驱动/代码生成对齐，不改公开契约/不变量）
- **状态**: Done（已由 TC-0079 / TC-0080 / TC-0081 完成；`l2_stage3.exe` 下 `modules` 20/20 全绿）

## 1. 需求与目标

让 `bootstrap\l2_stage3.exe` 对齐 `tests/modules/` 套件（`module`/`import ... as`/`::` 限定名、可见性校验、循环导入/重名/未定义符号诊断与 ADR-0017 `.` 兼容退出报错）：
1. **Parser 对齐**（`parser.mtm`）：
   - 支持 `import "..." [as alias];` 与 `module <name>;` 校验（重复 `module` 报 `module declaration must appear once`、非法模块名报 `invalid module name '...'`）。
   - 支持 `class Derived : [alias::]Base` 与 `new [alias::]Type(...)`，并在检测到旧别名 `.` 写法时按 ADR-0017 报错。
   - 加固 `parse_struct_decl` 同步恢复，避免语法错误时死循环。
2. **Driver 与 Codegen 对齐**（`main.mtm`、`codegen_x64.mtm`）：
   - 补齐循环导入（`circular import`）、重复模块名（`duplicate module name`）与导入别名冲突（`ambiguous import alias`）检测。
   - 库单元非导出函数不发射 `PUBLIC`（避免私有辅助函数跨单元符号重定义），补齐 `private` 访问拦截、二义性符号检测（`ambiguous symbol`）与未定义符号诊断（`undefined symbol`）。

## 2. 影响面白名单

- `compiler/src/parser.mtm`
- `compiler/src/codegen_x64.mtm`
- `compiler/src/main.mtm`
- `documents/plan/status.md`（同步运行记录并升版 `0.96` → `0.97`，同步执行 `python tools/gen_docs_site.py`）
- `.ai/task-cards/TC-0078-l2-modules-alignment.md`

## 3. 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum -Mode l2` 8 模块 L2 三阶段自举固定点一致（`native L2 bootstrap OK (8 modules)`）。
2. `.\test.ps1 -Compiler bootstrap\l2_stage3.exe -Category modules -NoReport` **20/20 全绿**。
3. `.\verify.ps1` 全绿（`VERIFY OK`）。

## 4. 子卡拆解（2026-12-15）
本卡范围过大（20 条用例，跨解析/符号表/诊断/代码生成），按「拆卡继续攻坚」决策收敛为总卡，由三张 L2 子卡分阶段承接：
- **TC-0079** L2 模块符号确定性修饰（export 符号 LK004 重定义）
- **TC-0080** L2 静态限定名与 import 别名解析（`a::value` / `pointer(a::Point)` / ADR-0017）
- **TC-0081** L2 模块编译期诊断与 parser 收口（circular/duplicate/ambiguous/undefined + BUG-019）

进度：基线 3/20 → 4/20（`test_private_access` 转绿，见 TC-0079 前置修复）；剩余 16 条按上述三卡推进。
