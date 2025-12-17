/**
 * @file main.c
 * @brief Demo program for kernel allocator profiler
 */

#include "kap/kap_allocator.h"
#include "kap/kap_profiler.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    printf("=== Kernel Allocator Profiler Demo ===\n\n");

    kap_allocator_t* alloc = kap_allocator_create_default();
    if (!alloc) {
        fprintf(stderr, "Failed to create allocator\n");
        return 1;
    }

    kap_profiler_enable();

    printf("Allocating memory blocks...\n");
    void* ptr1 = kap_malloc(alloc, 100);
    void* ptr2 = kap_malloc(alloc, 200);
    void* ptr3 = kap_calloc(alloc, 10, sizeof(int));
    void* ptr4 = kap_malloc(alloc, 50);
    void* ptr5 = kap_malloc(alloc, 3000);

    printf("Freeing some blocks...\n");
    kap_free(alloc, ptr1);
    kap_free(alloc, ptr3);

    printf("Reallocating...\n");
    ptr2 = kap_realloc(alloc, ptr2, 300);

    printf("Intentionally leaking ptr4...\n");
    (void)ptr4;
    printf("Large allocation (buddy): %p\n", ptr5);

    kap_alloc_stats_t stats = kap_allocator_stats(alloc);
    printf("\n=== Allocator Statistics ===\n");
    printf("Bytes in use: %zu\n", stats.bytes_in_use);
    printf("Total allocations: %zu\n", stats.total_allocs);
    printf("Total frees: %zu\n", stats.total_frees);
    printf("Requested bytes total: %zu\n", stats.requested_bytes_total);
    printf("Allocated bytes total: %zu\n", stats.allocated_bytes_total);
    printf("Internal fragmentation: %zu bytes\n", stats.internal_fragmentation_bytes);
    printf("Peak bytes in use: %zu\n", stats.peak_bytes_in_use);
    printf("\n=== Slab Statistics ===\n");
    printf("Slab bytes committed: %zu\n", stats.slab_bytes_committed);
    printf("Slab objects in use: %zu\n", stats.slab_objects_in_use);
    printf("Slab objects free: %zu\n", stats.slab_objects_free);
    printf("Slab waste bytes: %zu\n", stats.slab_waste_bytes);
    printf("Total bytes committed: %zu\n", stats.bytes_committed);

    printf("\n=== Leak Report ===\n");
    kap_profiler_dump_leaks(stdout);

    kap_allocator_destroy(alloc);
    return 0;
}

