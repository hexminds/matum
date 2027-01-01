/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int add(int a, int b) {
    return (a + b);
}

int factorial(int n) {
    if ((n <= 1)) {
        return 1;
    }
    return (n * factorial((n - 1)));
}

int main() {
    int x = 10;
    int y = 20;
    char arr[256];
    printf("%d\n", add(x, y));
    int i = 0;
    int sum = 0;
    while ((i < 10)) {
        sum = (sum + i);
        i = (i + 1);
    }
    printf("%d\n", sum);
    printf("%d\n", factorial(5));
    if ((x > 5)) {
        printf("%d\n", 100);
    } else {
        printf("%d\n", 200);
    }
    arr[0] = 65;
    printf("%d\n", arr[0]);
    return 0;
}

