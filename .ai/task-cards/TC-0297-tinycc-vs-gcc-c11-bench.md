# TC-0297 — TinyCC 0.9.28rc vs GCC 15.2 编译 `matum` C11 stage0 基准实测

- **状态**：Done（2026-12-31，纯验证记录，零源码改动）
- **级别**：L1（基准记录，关联 `ADR-0070`）
- **关联决策**：`docs/adr/0070-full-source-bootstrap-strategy.md`（ADR-0070）
- **验证环境**：Ubuntu 26.04.1 LTS（`matrix`，`x86_64`）
  - CPU：`12th Gen Intel(R) Core(TM) i9-12900K`（4 logical cores VM）
  - 实测基线：`matum` HEAD `caef1c5`（从 `a9ec712` 经 `git bundle` 快进同步；记录时本地工作区已推进至 `fe43cbc`），兄弟仓 `tatum` HEAD `f8b47ca2`
  - TinyCC：`/usr/local/tcc/bin/tcc`（`tcc version 0.9.28rc 2026-12-27 mob@ec246b3 (x86_64 Linux)`）
  - GCC：`gcc (Ubuntu 15.2.0-16ubuntu1) 15.2.0`

## 1. 目标与范围

在 Ubuntu 上同步最新 `matum` / `tatum` 后，实测 `TinyCC 0.9.28rc` 与 `GCC 15.2.0`（`-O0` / `-O2`）全量编译 `matumc` stage0（Linux 平台全部 34 个 C11 源文件）的构建速度、产物体积及产物运行速度对比。

**不在本卡范围**：修改 `src/`、`compiler/`、构建脚本或默认工具链配置。

## 2. 基准参数

- 源文件：Linux 目标下 `CMakeLists.txt` 的 34 个 `.c` 文件（32 个通用 + `src/platform/linux/linux_asm.c` + `src/platform/linux/platform_linux.c`）
- 公共参数：`-std=c11 -D_XOPEN_SOURCE=700 -DMATUM_VERSION="0.1.0" -Isrc -Isrc/platform -Isrc/platform/windows -Isrc/platform/linux -Isrc/platform/macos`
- 方法：预热页缓存后各跑 3 次取中位数；编译与链接分开计时。

## 3. 实测结果

### 3.1 单线程构建（`parallel=1`，3 次中位数）

| 编译器 | 编译 | 链接 | 总耗时 | 相对 `tcc` | 产物体积 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tcc` | 0.339s | 0.017s | **0.356s** | 1.0× | 1117.6 KB |
| `gcc -O0` | 3.164s | 0.058s | **3.222s** | 9.1× 慢 | 1075.3 KB |
| `gcc -O2` | 11.821s | 0.079s | **11.901s** | **33.4× 慢** | 845.9 KB |

### 3.2 4 核并行构建（`parallel=4`，3 次中位数）

| 编译器 | 编译 | 链接 | 总耗时 | 相对 `tcc` | 产物体积 |
| --- | ---: | ---: | ---: | ---: | ---: |
| `tcc` | 0.107s | 0.017s | **0.123s** | 1.0× | 1117.6 KB |
| `gcc -O0` | 0.937s | 0.059s | **0.996s** | 8.1× 慢 | 1075.3 KB |
| `gcc -O2` | 4.100s | 0.079s | **4.181s** | **34.0× 慢** | 845.9 KB |

### 3.3 产物运行速度（`matumc --manifest compiler/matum.toml -o l2_stage1`，3 次中位数）

| 编译器 | 耗时 | 相对 `tcc` |
| --- | ---: | ---: |
| `tcc` | **16.666s** | 1.0× |
| `gcc -O0` | **15.538s** | 快 ~7% |
| `gcc -O2` | **9.185s** | 快 **1.81×** |

## 4. 结论与诚实备注

- **`tcc` 构建极快**：全量构建 `matum` C11 stage0 仅需 **0.123s（4 核） / 0.356s（单核）**，比 `gcc -O0` 快 **8～9×**，比 `gcc -O2` 快 **33～34×**；产物运行速度接近 `gcc -O0`。
- **Release 仍宜用 `gcc -O2`**：产物体积小约 24%（845.9 KB vs 1117.6 KB），运行速度实测快约 1.81×。
- **备注**：
  1. 运行期耗时包含调用外部 `tatum` / `tatum-link` 汇编与链接的固定开销，纯 `matumc` 计算部分 `gcc -O2` 的领先幅度更大；
  2. 基准跑在 `caef1c5` 上（未包含随后合入的 `fe43cbc` / `TC-0296`）。
