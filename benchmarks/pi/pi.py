#!/usr/bin/env python3

# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Midpoint Riemann sum: pi = integral from 0 to 1 of 4 / (1 + x^2) dx.

Same algorithm as pi.c, pi.rs, and pi.mtm for fair performance comparison.
"""


def compute_pi(n: int) -> float:
    step = 1.0 / n
    total = 0.0
    i = 0
    while i < n:
        x = (i + 0.5) * step
        total = total + 4.0 / (1.0 + x * x)
        i = i + 1
    return step * total


def main() -> None:
    n = 100_000_000
    pi = compute_pi(n)
    print(f"{pi:.12f}")


if __name__ == "__main__":
    main()
