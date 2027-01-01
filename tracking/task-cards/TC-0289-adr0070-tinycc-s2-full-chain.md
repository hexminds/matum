# TC-0289 — ADR-0070 路线 A S2：全链路 TinyCC 闭环验证（`tatum c8302c62` + `matum 263df82`）

- **状态**：Done（2026-12-31，纯验证记录，零源码改动）
- **级别**：L2（验证记录，关联 `ADR-0070`，承接 `TC-0288`）
- **关联决策**：`docs/adr/0070-full-source-bootstrap-strategy.md`（ADR-0070）
- **验证环境**：Ubuntu 26.04.1 LTS（`matrix`，`x86_64`）
  - `matum` HEAD：`263df82`（与最新 `de70957` 源码完全一致，`de70957` 仅含文档记录）
  - `tatum` HEAD：`c8302c62`（先在旧基线 `aeb7dd0b` 上验证 101/101 通过，经用户同步后在最新 `c8302c62` 上复测 109/109 通过）
  - TinyCC：`/usr/local/tcc/bin/tcc`（`tcc version 0.9.28rc 2026-12-27 mob@ec246b3 (x86_64 Linux)`）
  - GCC 对照基线：`gcc 15.2.0`

## 1. 目标与范围

验证 ADR-0070 路线 A 的 **S2** 闭环：完全脱离 GCC / binutils，用 **`tcc` 版 `matumc` + `tcc` 版 `tatum` + `tcc` 版 `tatum-link`** 跑通 `matum` L2 12 模块三阶段固定点自举，并与 GCC 全链路产物比对 SHA256。

**不在本卡范围**：
- 修改 `tatum` 或 `matum` 源码及构建脚本；
- `tatum-dbg` / `tatum-ar` 或 Windows/macOS 目标；
- 旧版 TinyCC（如 `0.9.26` / `0.9.27`）或 `GNU Mes` 链路。

## 2. 实测结果

### 2.1 `tatum` & `tatum-link` TinyCC 构建（`c8302c62`）

```bash
cmake -S ~/src/hexminds/tatum -B /tmp/tcc-probe-tatum-latest -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=/usr/local/tcc/bin/tcc \
  -DTATUM_STATIC_LINK=OFF
cmake --build /tmp/tcc-probe-tatum-latest --target tatum tatum-link
```

- 结果：**`109/109` 编译并链接通过，0 报错**，产物：
  - `/tmp/tcc-probe-tatum-latest/bin/tatum`（`1.9M`，`tatum 0.1.0`）
  - `/tmp/tcc-probe-tatum-latest/bin/tatum-link`（`864K`，`tatum-link 0.1.0`）
- **`-static` 说明**：`tatum` 默认 `TATUM_STATIC_LINK=ON`，在 glibc 上用 `tcc` 静态链接会因缺少 `libgcc` / `libgcc_eh` 符号（`_Unwind_*` / `__gcc_personality_v0` / `__popcountdi2` / `__*tf*`）报错；传既有开关 `-DTATUM_STATIC_LINK=OFF` 即可零改动构建。
- **抓出 2 条真实 `tcc` 告警**（不阻塞构建与自举，已发交接单 `tatum/.ai/inbox/2026-12-31-matum-to-tatum-tinycc-s2-results.md`）：
  1. `src/lang_obj_macho.c:436`: `warning: pointer type mismatch in conditional expression ('unsigned char *' and 'char *const ')`
  2. `src/link/link_ehframe.c:85`: `warning: implicit declaration of function 'free'`

### 2.2 全链路 TinyCC L2 三阶段固定点 vs GCC 链路

```text
480d030a4937baf89ef579f543704f05cd0ed11b2bd0c449dfb9841ad5fb04d8  /tmp/tcc-full-s2-latest/l2_stage1
75e0bb401010882176adc879e80cd70291d4900bac3b230228735896ea6f30f4  /tmp/tcc-full-s2-latest/s2/l2_stage2
75e0bb401010882176adc879e80cd70291d4900bac3b230228735896ea6f30f4  /tmp/tcc-full-s2-latest/s3/l2_stage3
75e0bb401010882176adc879e80cd70291d4900bac3b230228735896ea6f30f4  /tmp/gcc-probe-matum-head/s2/l2_stage2
```

- `l2_stage1` 与 GCC 版 `tatum` / `tatum-link` 阶段产出 SHA256 一致（`480d030a...`）；
- `l2_stage2 == l2_stage3 == GCC 版 l2_stage2`（`75e0bb40...`），**全链路 100% 可复现**。

## 3. 历史对照（`tatum` 旧基线 `aeb7dd0b`）

同步前在 `tatum aeb7dd0b` 上亦跑通：`101/101` 0 报错 0 告警（去 `-static` 后手动链接成功），全链路 L2 固定点输出同为 `480d030a...` / `75e0bb40...`。
