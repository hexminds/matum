# TC-0040 接入 Tatum + tatum-link 实现自举闭环

## 状态

已完成

## 级别与依据

- **变更级别**：L2（平台工具链驱动扩展）
- **依据**：`documents/adr/0021-win64-crt-free-and-tatum-bootstrap.md` 阶段 2

## 目标

1. 在 `src/platform/windows/win_masm.c` 支持通过环境变量 `MATUM_TOOLCHAIN=tatum`（或 `MATUM_TATUM` / `MATUM_TATUM_LINK` 探测）使用 `tatum --syntax=masm -f win64` + `tatum-link -e matum_start -l kernel32 --subsystem console`（传入 `LIB` 目录 `-L`）完成汇编与链接；默认仍保留 `ml64` + `link` 兼容现有全部 270 条测试。
2. 在 `bootstrap.ps1` 新增 `-Toolchain <msvc|tatum>` 参数（默认 `msvc`；选 `tatum` 时用 `tatum` + `tatum-link` 编译 `stage2.exe` 并校验 `stage1.asm == stage2.asm` 固定点）。
3. 实测验证 `tatum` + `tatum-link` 自举固定点一致（`14553AE1…8DD047`）。

## 白名单文件

| 文件 | 改动 |
| --- | --- |
| `src/platform/windows/win_masm.c` | 增加 `MATUM_TOOLCHAIN=tatum` 分支（调用 `tatum` + `tatum-link`） |
| `bootstrap.ps1` | 增加 `-Toolchain` 参数支持 `tatum` + `tatum-link` 阶段 2 自举 |
| `documents/plan/status.md` | 更新本轮实测记录 |
| `.ai/sessions/SESSION-20261215-04.md` | 记录阶段 2 结果 |

## 验收标准

1. `.\bootstrap.ps1 -NoClean -Toolchain tatum` 输出 `native bootstrap OK` 且 `stage1.asm == stage2.asm`。
2. `.\verify.ps1` 全量 270/270 通过。
