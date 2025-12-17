/**
 * @file kap_allocator.c
 * @brief Default allocator implementation (wraps malloc/free)
 */

#include "kap/kap_allocator.h"
#include "kap/kap_profiler.h"
#include <stdlib.h>
#include <string.h>

struct kap_allocator {
    size_t bytes_in_use;
    size_t total_allocs;
    size_t total_frees;
};

kap_allocator_t* kap_allocator_create_default(void) {
    kap_allocator_t* alloc = malloc(sizeof(kap_allocator_t));
    if (!alloc) {
        return NULL;
    }

    alloc->bytes_in_use = 0;
    alloc->total_allocs = 0;
    alloc->total_frees = 0;

    return alloc;
}

void kap_allocator_destroy(kap_allocator_t* alloc) {
    if (alloc) {
        free(alloc);
    }
}

void* kap_malloc(kap_allocator_t* alloc, size_t size) {
    if (!alloc) {
        return NULL;
    }

    void* ptr = malloc(size);
    if (ptr) {
        alloc->bytes_in_use += size;
        alloc->total_allocs++;
        kap_profiler_record_alloc(ptr, size, __FILE__, __LINE__);
    }

    return ptr;
}

void* kap_calloc(kap_allocator_t* alloc, size_t n, size_t size) {
    if (!alloc) {
        return NULL;
    }

    size_t total = n * size;
    void* ptr = calloc(n, size);
    if (ptr) {
        alloc->bytes_in_use += total;
        alloc->total_allocs++;
        kap_profiler_record_alloc(ptr, total, __FILE__, __LINE__);
    }

    return ptr;
}

void* kap_realloc(kap_allocator_t* alloc, void* ptr, size_t size) {
    if (!alloc) {
        return NULL;
    }

    void* new_ptr = realloc(ptr, size);
    if (new_ptr) {
        if (ptr) {
            if (new_ptr != ptr) {
                kap_profiler_record_free(ptr, __FILE__, __LINE__);
                kap_profiler_record_alloc(new_ptr, size, __FILE__, __LINE__);
            }
            alloc->total_frees++;
        } else {
            kap_profiler_record_alloc(new_ptr, size, __FILE__, __LINE__);
            alloc->total_allocs++;
        }
        alloc->bytes_in_use += size;
    }

    return new_ptr;
}

void kap_free(kap_allocator_t* alloc, void* ptr) {
    if (!alloc || !ptr) {
        return;
    }

    kap_profiler_record_free(ptr, __FILE__, __LINE__);
    free(ptr);
    alloc->total_frees++;
}

kap_alloc_stats_t kap_allocator_stats(kap_allocator_t* alloc) {
    kap_alloc_stats_t stats = {0, 0, 0};
    if (alloc) {
        stats.bytes_in_use = alloc->bytes_in_use;
        stats.total_allocs = alloc->total_allocs;
        stats.total_frees = alloc->total_frees;
    }
    return stats;
}

