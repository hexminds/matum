/*
 * Copyright (c) 2026 Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: Apache-2.0
 */

/* 依赖闭包的有向边。新增边时检查目标是否已经可达来源。 */
#ifndef MATUM_DEPGRAPH_H
#define MATUM_DEPGRAPH_H

#include <stdlib.h>

typedef struct {
    int from, to;
} DepGraphEdge;
typedef struct {
    DepGraphEdge *edges;
    int count, cap;
} DepGraph;

/* 1 = 已加入或已存在，0 = 成环（返回闭合路径），-1 = 分配失败。
 * path 由调用方释放。节点编号须在 [0, node_count) 内。 */
static int depgraph_add(DepGraph *g, int from, int to, int node_count, int **path,
                        int *path_count) {
    *path = NULL;
    *path_count = 0;
    if (from < 0)
        return 1;
    for (int i = 0; i < g->count; i++)
        if (g->edges[i].from == from && g->edges[i].to == to)
            return 1;
    int *prev = (int *)malloc((size_t)node_count * sizeof(int));
    int *queue = (int *)malloc((size_t)node_count * sizeof(int));
    if (!prev || !queue) {
        free(prev);
        free(queue);
        return -1;
    }
    for (int i = 0; i < node_count; i++)
        prev[i] = -1;
    int head = 0, tail = 0;
    prev[to] = to;
    queue[tail++] = to;
    while (head < tail && prev[from] < 0) {
        int cur = queue[head++];
        for (int i = 0; i < g->count; i++) {
            int dest = g->edges[i].to;
            if (g->edges[i].from == cur && prev[dest] < 0) {
                prev[dest] = cur;
                queue[tail++] = dest;
            }
        }
    }
    if (prev[from] >= 0) {
        int len = 1;
        for (int i = from; i != to; i = prev[i])
            len++;
        int *cycle = (int *)malloc((size_t)(len + 1) * sizeof(int));
        if (!cycle) {
            free(prev);
            free(queue);
            return -1;
        }
        int pos = len - 1;
        for (int i = from;; i = prev[i]) {
            cycle[pos--] = i;
            if (i == to)
                break;
        }
        cycle[len] = to;
        *path = cycle;
        *path_count = len + 1;
        free(prev);
        free(queue);
        return 0;
    }
    free(prev);
    free(queue);
    if (g->count == g->cap) {
        int cap = g->cap ? g->cap * 2 : 16;
        DepGraphEdge *edges = (DepGraphEdge *)realloc(g->edges, (size_t)cap * sizeof(*edges));
        if (!edges)
            return -1;
        g->edges = edges;
        g->cap = cap;
    }
    g->edges[g->count].from = from;
    g->edges[g->count++].to = to;
    return 1;
}
#endif
