#!/usr/bin/env python3
"""生成 limits 套件的规模化用例（符号表 / 字面量池）。

用法：
    python tests/limits/gen_scale.py            # 默认 5000
    python tests/limits/gen_scale.py 300        # 覆盖规模

生成 test_many_symbols.mtm 与 test_many_literals.mtm，行尾统一 CRLF、
文件末尾单换行，与仓库内既有测试用例一致。

规模语义见 test.ps1 中 limits/test_many_symbols 与 limits/test_many_literals
的期望输出：改动规模必须同步改那里的 ExpectOutput。
"""

import sys
from pathlib import Path

DEFAULT_N = 5000
HERE = Path(__file__).resolve().parent

STR_PER_LINE = 10
FLOAT_PER_LINE = 8


def _write(path: Path, lines: list[str]) -> None:
    # 显式 '\r\n'，末尾恰好一个换行（newline='' 阻止平台自动转换）
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.write("\r\n".join(lines) + "\r\n")


def gen_symbols(n: int) -> list[str]:
    last = n - 1
    out = [
        f"// test_many_symbols.mtm - {n} 结构体/{n} 枚举常量/{n} 全局变量/{n} 函数"
        "（旧实现上限 256/1024，超出即静默截断）",
        "// 由 tests/limits/gen_scale.py 生成，勿手工编辑。",
    ]
    out += [f"struct S{i} {{ a: i32; }}" for i in range(n)]
    out.append("enum E {")
    out += [f"    V{i}," for i in range(last)]
    out.append(f"    V{last}")
    out.append("}")
    out += [f"let g{i}: i32;" for i in range(n)]
    out += [f"function fn{i}(): int {{ return {i}; }}" for i in range(n)]
    out += [
        "function main(): int {",
        f"    let s: S{last};",
        "    s.a = 7;",
        "    print(s.a);",
        f"    g{last} = {last};",
        f"    print(g{last});",
        f"    print(fn{last}());",
        f"    print(to_number(E.V{last}));",
        "    return 0;",
        "}",
    ]
    return out


def gen_literals(n: int) -> list[str]:
    last = n - 1
    out = [
        f"// test_many_literals.mtm - {n} 个字符串字面量 + {n} 个浮点字面量"
        "（旧实现上限 1024/256，超出后复用首个字面量）",
        "// 由 tests/limits/gen_scale.py 生成，勿手工编辑。",
        "function use(s: String): int { return str_len(s); }",
        "function main(): int {",
    ]
    for start in range(0, n, STR_PER_LINE):
        chunks = [f'use("lit{i}");' for i in range(start, min(start + STR_PER_LINE, n))]
        out.append("    " + "     ".join(chunks) + " ")
    out.append(f'    println("lit{last}");')
    out.append("    let f: f64 = 0.5;")
    # 0.5 已在声明处出现，循环从 1 开始补足到 n 个
    for start in range(1, n, FLOAT_PER_LINE):
        chunks = [f"f = {i}.5;" for i in range(start, min(start + FLOAT_PER_LINE, n))]
        out.append("    " + "     ".join(chunks) + " ")
    out.append("    print(f);")
    out.append("    return 0;")
    out.append("}")
    return out


def main() -> int:
    n = int(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_N
    if n < 2:
        print("规模至少为 2", file=sys.stderr)
        return 2
    _write(HERE / "test_many_symbols.mtm", gen_symbols(n))
    _write(HERE / "test_many_literals.mtm", gen_literals(n))
    print(f"generated: {n} structs/enums/globals/functions, {n}+{n} literals")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
