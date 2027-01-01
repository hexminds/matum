# TC-0288 — ADR-0070 路线 A S1：TinyCC 编译 `matum` stage0 与双宿主交叉固定点验证

- **状态**：Done（2026-12-31，纯验证记录，零源码改动）
- **级别**：L2（验证记录，关联 `ADR-0070`）
- **关联决策**：`docs/adr/0070-full-source-bootstrap-strategy.md`（ADR-0070）
- **验证环境**：Ubuntu 26.04.1 LTS（`matrix`，`x86_64`）
  - 源码基线：`matum` HEAD `263df82`（经 `git bundle` 从本地快进同步自 `786bf39`）
  - TinyCC：`/usr/local/tcc/bin/tcc`（`tcc version 0.9.28rc 2026-12-27 mob@ec246b3 (x86_64 Linux)`，源码克隆自 `https://repo.or.cz/tinycc.git` 至 `~/software/tinycc` 并由用户 `sudo make install`）
  - GCC：`gcc 15.2.0`
  - 外部汇编/链接器：`/home/neo/src/hexminds/tatum/build/release/bin/{tatum,tatum-link}`（`tatum` HEAD `aeb7dd0b`，GCC 构建版本）

## 1. 目标与范围

验证 ADR-0070 路线 A 的 **S1** 切片：
1. `TinyCC 0.9.28rc` 能否零修改编译并链接 `matum` 最新 C11 stage0（`src/` 全部 33 个源文件）；
2. `tcc` 版 `matumc` 搭配 `tatum` / `tatum-link` 能否跑通 L2 12 模块三阶段自举固定点（`l2_stage2 == l2_stage3`）；
3. `tcc` 与 `gcc` 两种宿主编译器各自构建的 `matumc`，最终自举产出的 `l2_stage2` ELF64 二进制 SHA256 是否逐字节一致（Reproducible Builds 双宿主交叉验证）。

**不在本卡范围**：
- 修改 `src/` / `compiler/` 源码或 `CMakeLists.txt` / `tools/build.py` / `tools/verify.py` 默认宿主工具链；
- `tatum` / `tatum-link` 本身的 TinyCC 编译探针（已通过 `.ai/inbox/` 投递跨仓交接单至 `tatum` 仓，本轮未实测）；
- 将 `TinyCC` 固化为 `docs/04-tech-selection.md` 的正式构建依赖。

## 2. 实测结果

### 2.1 TinyCC 编译与链接 `matum` stage0（HEAD `263df82`）

- 逐文件编译（`-std=c11 -D_XOPEN_SOURCE=700 -DMATUM_VERSION="0.1.0"`）：**`ok=33 fail=0 miss=0`**（无编译报错，无告警输出）。
- 链接产出：`/tmp/tcc-probe-matum-head/matumc`（`1.1M`），`MATUM_LINK: OK`。
- 运行冒烟：`matumc --help` 正常输出。

### 2.2 L2 12 模块三阶段固定点自举（`tcc` 版 `matumc`）

命令摘要：
- Stage 1：`/tmp/tcc-probe-matum-head/matumc --manifest compiler/matum.toml -o /tmp/tcc-l2-boot/l2_stage1`
- Stage 2：`/tmp/tcc-l2-boot/l2_stage1 --target=linux-x64 --asm-dialect=tatum --manifest compiler/matum.toml -o /tmp/tcc-l2-boot/s2/l2_stage2`
- Stage 3：`/tmp/tcc-l2-boot/s2/l2_stage2 --target=linux-x64 --asm-dialect=tatum --manifest compiler/matum.toml -o /tmp/tcc-l2-boot/s3/l2_stage3`

实测 SHA256：
```text
480d030a4937baf89ef579f543704f05cd0ed11b2bd0c449dfb9841ad5fb04d8  /tmp/tcc-l2-boot/l2_stage1
75e0bb401010882176adc879e80cd70291d4900bac3b230228735896ea6f30f4  /tmp/tcc-l2-boot/s2/l2_stage2
75e0bb401010882176adc879e80cd70291d4900bac3b230228735896ea6f30f4  /tmp/tcc-l2-boot/s3/l2_stage3
L2_TCC_FIXED_POINT: OK
```

### 2.3 GCC 15.2 vs TinyCC 0.9.28rc 双宿主交叉验证

以同样 33 个源文件经 `gcc -std=c11 -D_XOPEN_SOURCE=700 -DMATUM_VERSION="0.1.0"` 编译并跑完 L2 stage1 → stage2，与 `tcc` 版比对 SHA256：
```text
75e0bb401010882176adc879e80cd70291d4900bac3b230228735896ea6f30f4  /tmp/gcc-probe-matum-head/s2/l2_stage2
75e0bb401010882176adc879e80cd70291d4900bac3b230228735896ea6f30f4  /tmp/tcc-l2-boot/s2/l2_stage2
```
结论：**`gcc 15.2` 与 `tcc 0.9.28rc` 各自构建的 `matumc`，经 `tatum` / `tatum-link` 自举产出的 `l2_stage2` ELF64 二进制逐字节一致。**

## 3. 诚实备注与遗留项

1. **GCC 告警**：`gcc 15.2` 编译时产生若干 `-Wformat-truncation` 警告（位于 `src/main.c`、`src/module.c`、`src/fetch.c`、`src/depclosure.c`、`src/ir/irgen.c`、`src/backend/x64_ir.c`、`src/backend/inline_asm.c`、`src/backend/backend_8086.c`、`src/platform/rom8086/rom8086.c`），未影响编译与自举固定点，不在本卡处理。
2. **`tatum` 探针待做**：本轮 `tatum` / `tatum-link` 为既有 GCC release 构建，尚未实测 `tcc` 编译 `tatum` 与 `tatum-link`。待 `tatum` 仓处理 `.ai/inbox/2026-12-31-matum-to-tatum-tinycc-bootstrap.md` 后再推进 **S2**（全链路 `tcc` 闭环）。
3. **旧版 TinyCC 兼容性未测**：本次使用 `mob` 分支 `0.9.28rc`；若未来接入 `GNU Mes` / `live-bootstrap` 的较老版本 `tcc`（如 `0.9.26` / `0.9.27`），需另行验证。
