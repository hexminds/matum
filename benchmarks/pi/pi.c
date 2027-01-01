/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>

static double compute_pi(long long n) {
    double step = 1.0 / (double)n;
    double sum = 0.0;
    long long i = 0;
    while (i < n) {
        double x = ((double)i + 0.5) * step;
        sum = sum + 4.0 / (1.0 + x * x);
        i = i + 1;
    }
    return step * sum;
}

int main(void) {
    long long n = 100000000LL;
    double pi = compute_pi(n);
    printf("%.12f\n", pi);
    return 0;
}
