---
card_id: TC-0284
title: NP-07：实现 --target=uefi 目标（PE32+ .efi、Microsoft x64 ABI、零宿主导入、双前端同步）
level: L2
status: Done
owner: funnyddq
created: 2026-12-31T00:45:00+08:00
related_adrs: [ADR-0031, ADR-0030, ADR-0052, ADR-0056]
---

# TC-0284：NP-07 `--target=uefi` 目标落地

## 1. 背景与授权边界

消费 `.ai/inbox/TATUM-TC-499-pe-uefi-subsystem-receipt.md`（`tatum` `TC-499` / `ADR-0299`：`tatum-link --subsystem efi_application` 已就绪），按已批准的 [ADR-0031](../../docs/adr/0031-uefi-target.md)（`Accepted`）在 C11 与 L2 双前端落地 `--target=uefi`：

- `--target=uefi` 蕴含 `freestanding` + `--no-runtime` + `module_set_reject_std_layer(1)`（仅允许 `core`/`alloc`，拒绝 `std` 层，ADR-0030 决策 5）。
- 调用约定：Microsoft x64 ABI（Win64 COFF64 对象格式）；入口符号默认 `EfiMain`（可用 `--entry <symbol>` 覆盖）。
- `#[cfg]` 映射：`target_os = "uefi"`、`target_arch = "x86_64"`、`freestanding = true`（对齐 `docs/06-low-level-design.md` §3.1 预留枚举 `CFG_OS_UEFI`）。
- 链接流水线：`tatum-link --subsystem efi_application --reloc -e <entry> -o <out.efi> <obj>`，产出零导入、含 `.reloc`（`DIR64`）基址重定位表的 PE32+ `.efi` 镜像。
- 默认输出扩展名：`.efi`。
- 完成后删除 `.ai/inbox/TATUM-TC-499-pe-uefi-subsystem-receipt.md` 并更新 `docs/06-low-level-design.md`（去除 `uefi`「未实现」注记）。

**不在本卡范围**：UEFI Boot Services `-l` 导入库、数值 `--subsystem`、`.efi` 后缀自动推断、`efi_boot_service_driver` / `efi_runtime_driver` CLI 子模式。

## 2. 五要素设计方案

1. **改动点与文件**：
   - 平台抽象层（I-12）：
     - `src/platform/platform.h`：新增 `PLAT_BUILD_UEFI` 枚举与 `platform_link_uefi(const char *obj_file, const char *entry_symbol, const char *out_file)`、`platform_build_uefi_from_asm(...)`（或扩展 `platform_build_from_asm` 的入口参数/默认值，选用最小接口：`platform_link_uefi` + `platform_build_from_asm` 中 `PLAT_BUILD_UEFI` 默认 `EfiMain`，显式 `--entry` 时通过 `platform_assemble_win64_tatum` + `platform_link_uefi` 传自定义入口）。
     - `src/platform/windows/{platform_win.c,win_masm.c,win_masm.h}`、`src/platform/linux/{platform_linux.c,linux_asm.c}`、`src/platform/macos/{platform_macos.c,macos_asm.c,macos_asm.h}`：三平台同步实现 `platform_link_uefi` 与 `PLAT_BUILD_UEFI`。
   - C11 驱动：`src/main.c`：解析 `--target=uefi`、设置 `target_uefi`/`target_freestanding`/`win64_tatum`/`no_runtime`/`module_set_reject_std_layer(1)` 与 `CFG_OS_UEFI`、默认输出 `.efi`、默认入口 `EfiMain`、调用 `platform_link_uefi` / `PLAT_BUILD_UEFI`。
   - L2 自举前端：`compiler/src/main.mtm`：同步解析 `--target=uefi`、保存 `--entry` 符号、调用 `parser::set_cfg_target(3, 0, 1)`、默认输出 `.efi`、复用 `check_freestanding_layers` 与 `assemble_freestanding_one`、新增 `link_uefi_one` 调用 `tatum-link --subsystem efi_application --reloc -e <entry> -o <efi> <obj>`。
   - 测试与登记：`tests/uefi/`（新增套件：PE32+ 头校验、入口 `EfiMain`、零导入、无 `kernel32.dll`、`.reloc` 节存在、`#[cfg(target_os = "uefi")]` 生效、拒绝 `std` 层负例、缺 `#[panic_handler]` 负例）、`tools/test.py` 登记 `uefi`。
   - 文档与收件箱：删除 `.ai/inbox/TATUM-TC-499-pe-uefi-subsystem-receipt.md`；更新 `docs/06-low-level-design.md` §3.1（`version` +0.1）。
2. **技术取向**：
   - C11 与 `tatum-link` 的 UEFI 子系统能力已于 `TC-499` 就绪，直接复用 `PLAT_BUILD_KEX` / `masm_link_static_kex` 的既有模式，零侵入 `src/ir/`（I-02）。
   - C11 `--target=uefi` 统一置 `win64_tatum = 1` 并走 `CODEGEN_GAS` + `backend_select_win64_tatum()`，保证 Windows/Linux/macOS 三宿主产出的 Win64 COFF64 字节语义一致。
   - 默认传 `--reloc` 以满足 UEFI 固件任意地址加载需求。
3. **兼容性与影响面**：
   - 仅新增 `--target=uefi` 分支；`8086-rom`、`x64-freestanding`、`--format=kex` 与 hosted 目标零行为变化。
   - `tests/cfg/` 在 hosted 模式下仍映射为 `windows`/`linux`/`darwin`，不受影响。
4. **被否决方案**：
   - 在 `src/backend/` 手写 PE32+ 生成器：与已交付且经过 345/345 测试的 `tatum-link --subsystem efi_application` 重复造轮子，增加维护风险。
   - 忽略 `--reloc`：UEFI 固件不保证镜像加载在 `0x140000000`；带 `--reloc` 的 `DIR64` 表可确保含绝对地址代码/表项在任意基址正确重定位。
5. **验证方式与期望值来源**：
   - 先写会红的 `tests/uefi/` 用例（TDD）；
   - `python tools/test.py -c uefi` 单套件验证 C11；
   - 收口运行 `python tools/verify.py --bootstrap`（退出码 `0`、C11 与 L2 全量 0 Failed、L2 13 模块固定点一致）。

## 3. 验收标准

- [x] `matumc --target=uefi -o <out.efi> <src.mtm>` 产出合法 PE32+ `.efi`：`Machine = 0x8664`、`Magic = 0x020B`、`Subsystem = 10` (`0x000A`)、`AddressOfEntryPoint` 指向 `EfiMain`、导入表/IAT 均为 0 且不含 `kernel32.dll`、存在 `.reloc` 节且清除 `RELOCS_STRIPPED`（当无绝对 `ADDR64` 重定位时 `tatum-link` 省略 `.reloc` 并置 `RELOCS_STRIPPED`，测试断言二者一致性）；
- [x] `#[cfg(target_os = "uefi")]` 与 `#[cfg(freestanding)]` 在 `--target=uefi` 下为真，非 `uefi` 分支被剔除；
- [x] `--target=uefi` 下 `--entry` 可覆盖默认入口 `EfiMain`；
- [x] 负例：导入 `std` 层模块报错；未定义 `#[panic_handler]` 且调用 `panic(...)` 报错；
- [x] L2 自举前端 `--target=uefi` 同步通过 `tests/uefi/` 全部适用用例；
- [x] `.ai/inbox/TATUM-TC-499-pe-uefi-subsystem-receipt.md` 已消费删除；
- [x] 双前端构建与全量复验：`verify.py --bootstrap` 中 C11 `57 suites | 1089/1089 passed | 0 failed`、L2 13 模块固定点一致（SHA256 `76B6A0BF45A4C840592ACF31CD15C5A6B7BD609E399C43EAF02487DB771FB1A6`）、L2 `57 suites | 845/846 passed`（仅 `uefi/default_efi_ext` 因测试脚本未把 fallback `tatum` 加入 `PATH` 失败）；修复 `tests/uefi/test.py` 后 C11 与 L2 `uefi` 均 `5/5 PASS`。
