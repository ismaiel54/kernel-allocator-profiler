/**
 * @file test_runner.c
 * @brief Minimal test runner for kernel allocator profiler
 */

#include "kap/kap_allocator.h"
#include "kap/kap_profiler.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int tests_run = 0;
static int tests_passed = 0;
static int tests_failed = 0;

#define ASSERT(condition, msg) \
    do { \
        tests_run++; \
        if (condition) { \
            tests_passed++; \
            printf("PASS: %s\n", msg); \
        } else { \
            tests_failed++; \
            printf("FAIL: %s\n", msg); \
        } \
    } while (0)

static void test_basic_alloc_free(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    ASSERT(alloc != NULL, "allocator creation");

    void* ptr = kap_malloc(alloc, 100);
    ASSERT(ptr != NULL, "malloc returns non-NULL");

    kap_free(alloc, ptr);

    kap_alloc_stats_t stats = kap_allocator_stats(alloc);
    ASSERT(stats.total_allocs == 1, "total_allocs == 1");
    ASSERT(stats.total_frees == 1, "total_frees == 1");

    kap_profiler_dump_leaks(stdout);
    kap_allocator_destroy(alloc);
}

static void test_leak_detection(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptr = kap_malloc(alloc, 200);

    ASSERT(ptr != NULL, "leak test allocation");

    kap_allocator_destroy(alloc);
}

static void test_double_free(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptr = kap_malloc(alloc, 100);

    kap_free(alloc, ptr);
    int result = kap_profiler_record_free(ptr, __FILE__, __LINE__);
    ASSERT(result == -1, "double free detection");

    kap_allocator_destroy(alloc);
}

static void test_calloc(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    int* ptr = (int*)kap_calloc(alloc, 10, sizeof(int));

    ASSERT(ptr != NULL, "calloc returns non-NULL");

    int all_zero = 1;
    for (int i = 0; i < 10; i++) {
        if (ptr[i] != 0) {
            all_zero = 0;
            break;
        }
    }
    ASSERT(all_zero, "calloc zero-initializes");

    kap_free(alloc, ptr);
    kap_allocator_destroy(alloc);
}

static void test_realloc(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptr = kap_malloc(alloc, 100);

    ptr = kap_realloc(alloc, ptr, 200);
    ASSERT(ptr != NULL, "realloc succeeds");

    kap_free(alloc, ptr);
    kap_allocator_destroy(alloc);
}

static void test_split(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptrs[20];
    int success_count = 0;

    for (int i = 0; i < 20; i++) {
        ptrs[i] = kap_malloc(alloc, 100);
        if (ptrs[i] != NULL) {
            success_count++;
        }
    }

    ASSERT(success_count > 10, "split test: many allocations succeed");

    for (int i = 0; i < success_count; i++) {
        kap_free(alloc, ptrs[i]);
    }

    kap_allocator_destroy(alloc);
}

static void test_coalesce(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptr1 = kap_malloc(alloc, 100);
    void* ptr2 = kap_malloc(alloc, 100);

    ASSERT(ptr1 != NULL, "coalesce test: first allocation");
    ASSERT(ptr2 != NULL, "coalesce test: second allocation");

    kap_free(alloc, ptr1);
    kap_free(alloc, ptr2);

    void* large_ptr = kap_malloc(alloc, 300);
    ASSERT(large_ptr != NULL, "coalesce test: large allocation after coalesce");

    kap_free(alloc, large_ptr);
    kap_allocator_destroy(alloc);
}

static void test_invalid_free(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* valid_ptr = kap_malloc(alloc, 100);
    ASSERT(valid_ptr != NULL, "invalid free test: valid allocation");

    kap_free(alloc, valid_ptr);

    char invalid_buffer[100];
    void* invalid_ptr = (void*)invalid_buffer;
    kap_free(alloc, invalid_ptr);

    kap_allocator_destroy(alloc);
}

static void test_stats_fragmentation(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptr = kap_malloc(alloc, 100);

    ASSERT(ptr != NULL, "stats test: allocation succeeds");

    kap_alloc_stats_t stats = kap_allocator_stats(alloc);
    ASSERT(stats.requested_bytes_total == 100, "stats test: requested bytes == 100");
    ASSERT(stats.allocated_bytes_total >= stats.requested_bytes_total,
           "stats test: allocated >= requested");
    ASSERT(stats.internal_fragmentation_bytes > 0,
           "stats test: internal fragmentation > 0 for non-power-of-two size");

    kap_free(alloc, ptr);
    kap_allocator_destroy(alloc);
}

static void test_slab_size_class_routing(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptr1 = kap_malloc(alloc, 15);
    void* ptr2 = kap_malloc(alloc, 16);
    void* ptr3 = kap_malloc(alloc, 17);
    void* ptr4 = kap_malloc(alloc, 2048);
    void* ptr5 = kap_malloc(alloc, 2049);

    ASSERT(ptr1 != NULL, "slab routing: size 15");
    ASSERT(ptr2 != NULL, "slab routing: size 16");
    ASSERT(ptr3 != NULL, "slab routing: size 17");
    ASSERT(ptr4 != NULL, "slab routing: size 2048");
    ASSERT(ptr5 != NULL, "slab routing: size 2049 (buddy)");

    kap_free(alloc, ptr1);
    kap_free(alloc, ptr2);
    kap_free(alloc, ptr3);
    kap_free(alloc, ptr4);
    kap_free(alloc, ptr5);
    kap_allocator_destroy(alloc);
}

static void test_slab_reuse(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptrs[10];
    for (int i = 0; i < 10; i++) {
        ptrs[i] = kap_malloc(alloc, 100);
        ASSERT(ptrs[i] != NULL, "slab reuse: allocation");
    }

    for (int i = 0; i < 10; i++) {
        kap_free(alloc, ptrs[i]);
    }

    for (int i = 0; i < 10; i++) {
        ptrs[i] = kap_malloc(alloc, 100);
        ASSERT(ptrs[i] != NULL, "slab reuse: reallocation");
    }

    for (int i = 0; i < 10; i++) {
        kap_free(alloc, ptrs[i]);
    }

    kap_allocator_destroy(alloc);
}

static void test_slab_exhaustion(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptrs[200];
    int success_count = 0;

    for (int i = 0; i < 200; i++) {
        ptrs[i] = kap_malloc(alloc, 100);
        if (ptrs[i] != NULL) {
            success_count++;
        }
    }

    ASSERT(success_count > 100, "slab exhaustion: many allocations succeed");

    for (int i = 0; i < success_count; i++) {
        kap_free(alloc, ptrs[i]);
    }

    kap_allocator_destroy(alloc);
}

static void test_realloc_slab_transitions(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptr1 = kap_malloc(alloc, 100);
    ASSERT(ptr1 != NULL, "realloc transition: small allocation");

    void* ptr2 = kap_realloc(alloc, ptr1, 100);
    ASSERT(ptr2 == ptr1, "realloc transition: same size class");

    void* ptr3 = kap_realloc(alloc, ptr2, 3000);
    ASSERT(ptr3 != NULL, "realloc transition: slab to buddy");
    ASSERT(ptr3 != ptr2, "realloc transition: pointer changed");

    void* ptr4 = kap_realloc(alloc, ptr3, 100);
    ASSERT(ptr4 != NULL, "realloc transition: buddy to slab");

    kap_free(alloc, ptr4);
    kap_allocator_destroy(alloc);
}

static void test_slab_stats(void) {
    kap_profiler_reset();
    kap_profiler_enable();

    kap_allocator_t* alloc = kap_allocator_create_default();
    void* ptr = kap_malloc(alloc, 100);

    ASSERT(ptr != NULL, "slab stats: allocation");

    kap_alloc_stats_t stats = kap_allocator_stats(alloc);
    ASSERT(stats.slab_bytes_committed > 0, "slab stats: bytes committed > 0");
    ASSERT(stats.slab_objects_in_use > 0, "slab stats: objects in use > 0");
    ASSERT(stats.bytes_committed > 0, "slab stats: total committed > 0");

    kap_free(alloc, ptr);
    kap_allocator_destroy(alloc);
}

int main(void) {
    printf("=== Running Tests ===\n\n");

    test_basic_alloc_free();
    printf("\n");
    test_leak_detection();
    printf("\n");
    test_double_free();
    printf("\n");
    test_calloc();
    printf("\n");
    test_realloc();
    printf("\n");
    test_split();
    printf("\n");
    test_coalesce();
    printf("\n");
    test_invalid_free();
    printf("\n");
    test_stats_fragmentation();
    printf("\n");
    test_slab_size_class_routing();
    printf("\n");
    test_slab_reuse();
    printf("\n");
    test_slab_exhaustion();
    printf("\n");
    test_realloc_slab_transitions();
    printf("\n");
    test_slab_stats();

    printf("\n=== Test Summary ===\n");
    printf("Tests run: %d\n", tests_run);
    printf("Tests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);

    return tests_failed > 0 ? 1 : 0;
}

