# `benchmarks/pi` — 圆周率计算性能基准

比较 C 与 Matum 在 **Release** 模式下采用**完全相同算法**计算 $\pi$ 的运行耗时与性能差距。

## 文件说明

| 文件 | 说明 |
| --- | --- |
| `pi.c` | C 实现（中点矩形数值积分，`double` / `long long`，`N = 100,000,000`） |
| `pi.mtm` | Matum 实现（同算法，`f64` / `i64`，`N = 100,000,000`） |
| `run.py` | 跨平台构建、正确性校验与计时脚本（输出 Median / Mean / Min / Std / Ratio） |

## 算法

采用中点黎曼和计算定积分：

$$\pi = \int_0^1 \frac{4}{1 + x^2}\,dx \approx h \sum_{i=0}^{N-1} \frac{4}{1 + \left((i + 0.5) h\right)^2}, \quad h = \frac{1}{N}$$

- 取 $N = 100{,}000{,}000$，纯 FP64 标量运算与循环控制，无外部数学库依赖。
- 期望结果：`3.141592653590`（前 12 位小数精确匹配）。
- `pi.mtm` 将常量 `1.0`、`0.5`、`4.0` 与循环变量 `i` 显式落入 `f64` 局部变量，避免 Matum 浮点字面量默认推断为 `f32`（见 `docs/design/design.md` §1.4.1）导致单精度截断。

## 运行方式

前置：已构建 Release 版 Matum 编译器：

```sh
python tools/build.py -c release
```

运行基准（Windows 默认使用 MSVC `/O2`，也支持 `--cc clang` / `--cc gcc`）：

```sh
python benchmarks/pi/run.py
python benchmarks/pi/run.py --cc clang
python benchmarks/pi/run.py --runs 5 --warmup 1
```

脚本会自动：
1. 编译 `pi.c`（`/O2 /DNDEBUG` 或 `-O2 -DNDEBUG`）。
2. 使用 `build/release/matumc` 分别编译 `pi.mtm` 的默认后端与 `--ssa-codegen` 后端；若存在 `bootstrap/l2_stage3`，一并纳入对比。
3. 预热后多次计时（`time.perf_counter()`），校验输出等于 `3.141592653590`。
4. 清理临时目录 `_out/`（加 `--keep` 可保留产物）。
