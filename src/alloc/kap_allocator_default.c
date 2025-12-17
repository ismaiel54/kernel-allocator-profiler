/**
 * @file kap_allocator_default.c
 * @brief Default allocator implementation using buddy allocator
 */

#include "kap/kap_allocator.h"
#include "kap/kap_profiler.h"
#include "buddy.h"
#include <stdlib.h>
#include <string.h>

struct kap_allocator {
    kap_buddy_t* buddy;
    size_t total_allocs;
    size_t total_frees;
};

kap_allocator_t* kap_allocator_create_default(void) {
    kap_allocator_t* alloc = malloc(sizeof(kap_allocator_t));
    if (!alloc) {
        return NULL;
    }

    alloc->buddy = kap_buddy_create(0);
    if (!alloc->buddy) {
        free(alloc);
        return NULL;
    }

    alloc->total_allocs = 0;
    alloc->total_frees = 0;

    return alloc;
}

void kap_allocator_destroy(kap_allocator_t* alloc) {
    if (alloc) {
        if (alloc->buddy) {
            kap_buddy_destroy(alloc->buddy);
        }
        free(alloc);
    }
}

void* kap_malloc(kap_allocator_t* alloc, size_t size) {
    if (!alloc || size == 0) {
        return NULL;
    }

    void* ptr = kap_buddy_alloc(alloc->buddy, size);
    if (ptr) {
        alloc->total_allocs++;
        kap_profiler_record_alloc(ptr, size, __FILE__, __LINE__);
    }

    return ptr;
}

void* kap_calloc(kap_allocator_t* alloc, size_t n, size_t size) {
    if (!alloc || n == 0 || size == 0) {
        return NULL;
    }

    size_t total = n * size;
    void* ptr = kap_buddy_alloc(alloc->buddy, total);
    if (ptr) {
        memset(ptr, 0, total);
        alloc->total_allocs++;
        kap_profiler_record_alloc(ptr, total, __FILE__, __LINE__);
    }

    return ptr;
}

void* kap_realloc(kap_allocator_t* alloc, void* ptr, size_t size) {
    if (!alloc) {
        return NULL;
    }

    if (!ptr) {
        return kap_malloc(alloc, size);
    }

    if (size == 0) {
        kap_free(alloc, ptr);
        return NULL;
    }

    size_t old_size = kap_buddy_get_requested_size(alloc->buddy, ptr);
    void* new_ptr = kap_buddy_alloc(alloc->buddy, size);
    if (!new_ptr) {
        return NULL;
    }

    size_t copy_size = (old_size < size) ? old_size : size;
    if (copy_size > 0) {
        memcpy(new_ptr, ptr, copy_size);
    }

    kap_profiler_record_free(ptr, __FILE__, __LINE__);
    kap_buddy_free(alloc->buddy, ptr);
    alloc->total_frees++;

    kap_profiler_record_alloc(new_ptr, size, __FILE__, __LINE__);
    alloc->total_allocs++;

    return new_ptr;
}

void kap_free(kap_allocator_t* alloc, void* ptr) {
    if (!alloc || !ptr) {
        return;
    }

    kap_profiler_record_free(ptr, __FILE__, __LINE__);
    if (kap_buddy_free(alloc->buddy, ptr) == 0) {
        alloc->total_frees++;
    }
}

kap_alloc_stats_t kap_allocator_stats(kap_allocator_t* alloc) {
    kap_alloc_stats_t stats = {0, 0, 0, 0, 0, 0, 0};
    if (alloc) {
        stats.total_allocs = alloc->total_allocs;
        stats.total_frees = alloc->total_frees;
        kap_buddy_stats(alloc->buddy, &stats.requested_bytes_total,
                       &stats.allocated_bytes_total,
                       &stats.internal_fragmentation_bytes,
                       &stats.peak_bytes_in_use);
        stats.bytes_in_use = stats.allocated_bytes_total;
    }
    return stats;
}

