/**
 * @file tests/mem_hook.c
 * @brief 内存分配统计钩子：配合 -Wl,--wrap=malloc/realloc/calloc/free 检测内存泄漏。
 *
 * 只统计 mem_hook_start() 之后由本程序代码发起的分配（进程启动阶段 C 运行库
 * 自己申请的 argv/env 等内存永不释放，必须排除在外），用于验证 json.c 的所有
 * 路径（含错误路径）都能配对释放内存。
 *
 * 说明：本钩子用于检测“泄漏”与“未释放的中间结果”，不负责检测重复释放。
 */

#include <stddef.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>

typedef struct {
    void*  ptr;     /* 分配得到的指针 */
    void*  site;    /* 调用点（用于定位源码行） */
    size_t size;    /* 申请大小 */
} AllocRec;

static long g_allocs = 0;
static long g_frees = 0;
static bool g_armed = false;

static AllocRec* g_tracked = NULL;
static long g_tracked_count = 0;
static long g_tracked_cap = 0;

void* __real_malloc(size_t size);
void* __real_calloc(size_t count, size_t size);
void* __real_realloc(void* ptr, size_t size);
void  __real_free(void* ptr);

/* 登记一块被跟踪的内存（表本身用 __real_realloc 扩容，避免递归统计） */
static void track(void* ptr, size_t size, void* site) {
    if (!ptr) return;

    if (g_tracked_count >= g_tracked_cap) {
        long cap = g_tracked_cap ? g_tracked_cap * 2 : 1024;
        AllocRec* grown = (AllocRec*)__real_realloc(g_tracked, (size_t)cap * sizeof(AllocRec));
        if (!grown) return;
        g_tracked = grown;
        g_tracked_cap = cap;
    }

    g_tracked[g_tracked_count].ptr = ptr;
    g_tracked[g_tracked_count].site = site;
    g_tracked[g_tracked_count].size = size;
    g_tracked_count++;
}

/* 取消跟踪，命中返回 true */
static bool untrack(void* ptr) {
    for (long i = g_tracked_count - 1; i >= 0; i--) {
        if (g_tracked[i].ptr == ptr) {
            g_tracked[i] = g_tracked[g_tracked_count - 1];
            g_tracked_count--;
            return true;
        }
    }
    return false;
}

/* 由测试入口在 main 开始时调用：只统计此后的分配 */
void mem_hook_start(void) {
    g_armed = true;
}

void* __wrap_malloc(size_t size) {
    void* ptr = __real_malloc(size);
    if (g_armed) {
        g_allocs++;
        track(ptr, size, __builtin_return_address(0));
    }
    return ptr;
}

void* __wrap_calloc(size_t count, size_t size) {
    void* ptr = __real_calloc(count, size);
    if (g_armed) {
        g_allocs++;
        track(ptr, count * size, __builtin_return_address(0));
    }
    return ptr;
}

void* __wrap_realloc(void* ptr, size_t size) {
    bool was_tracked = ptr ? untrack(ptr) : false;
    void* out = __real_realloc(ptr, size);

    if (g_armed && (!ptr || was_tracked)) {
        /* realloc(NULL, n) 等价于 malloc(n)；被跟踪块换址后继续跟踪 */
        if (!ptr) g_allocs++;
        track(out, size, __builtin_return_address(0));
    }

    return out;
}

void __wrap_free(void* ptr) {
    if (ptr && g_armed && untrack(ptr)) {
        g_frees++;
    }
    __real_free(ptr);
}

void mem_hook_report(void) {
    printf("[ 内存检查 ] 分配 %ld 次，释放 %ld 次，未释放 %ld 块\n",
           g_allocs, g_frees, g_tracked_count);

    for (long i = 0; i < g_tracked_count; i++) {
        printf("  [未释放] 大小=%zu 调用点=%p\n", g_tracked[i].size, g_tracked[i].site);
    }

    if (g_allocs != g_frees || g_tracked_count != 0) {
        printf("[ 内存检查 ] 失败：存在未释放的内存\n");
        __real_free(g_tracked);
        g_tracked = NULL;
        exit(1);
    }

    __real_free(g_tracked);
    g_tracked = NULL;
    printf("[ 内存检查 ] 通过：分配与释放完全配对，无内存泄漏\n");
}
