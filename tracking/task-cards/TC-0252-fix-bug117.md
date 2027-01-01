# TC-0252 — 修复 BUG-117（mod_idx == 0 与 src/lib 哨兵 -1 碰撞导致跨模块 sret 丢失）

- **状态**：`Done`（待 `--bootstrap` 全量收口）
- **级别**：L2
- **创建日期**：2026-12-30T02:40:00+08:00
- **关联缺陷**：`BUG-117`、`BUG-116`

## 五要素设计方案

1. **改动点与文件**
   - `compiler/src/codegen_x64.mtm`：`resolve_call_fn`（第 5272 行）允许 `qm == 0 && qi >= cg.fn_local_count && fn_ext_mod == -1` 匹配导入函数。
   - `tests/compiler_pkg/test.py`：将 `src/lib/sys.mtm` 恢复进 `self_modules[0]`，作为 `BUG-117` 永久回归用例。
   - `.ai/bug-log.md`：关闭 `BUG-117`（Open 缺陷清零）。
   - `.ai/sessions/SESSION-20261230-12.md`：记录根因、汇编证据与验证结果。

2. **技术取向**
   - 最小修复：不动 `StructReg.m_sidx` 与 `ADR-0055 S1`（`TC-0211`）引入的 `src/lib` `-1` 哨兵语义，仅在限定名函数查找点补齐 `mod_idx == 0` 碰撞分支，并限定 `qi >= cg.fn_local_count` 防止误匹配本单元局部函数（其 `fn_ext_mod` 亦为 `-1`）。

3. **兼容性与影响面**
   - 仅影响 `qm == 0` 的跨单元限定名调用（如 `sys::env_get` 当 `sys.mtm` 为 `unit 0`）。
   - 对 `qm > 0` 与 `qm == -1` 路径零影响。

4. **被否决方案及理由**
   - 否决修改 `compiler/src/main.mtm` 的 `unit_is_lib` / `ai >= 0`：实测验证无效（`s3 (sys@0)` 仍失败），已回滚。
   - 否决把 `m_sidx` 全局编码改为 `-2 - mod_idx`：改动面广且影响 `ADR-0055 S1` 多处读取点。

5. **验证方式与期望值来源**
   - 实测 12 模块 `sys@0` 固定点：`s2 == s3` SHA-256 `C4050B56B9B7BF9D348694F0964C635D9C474F60F95769539388D85E2C234035`，`s3` 编译运行 `HelloWorld.mtm` 输出 `Hello, World!`。
   - 收口验证：`python tools/verify.py --bootstrap`（改动了 `compiler/src/*.mtm` 必跑 T4）。
