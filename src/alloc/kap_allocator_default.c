/**
 * @file kap_allocator_default.c
 * @brief Default allocator implementation using slab + buddy allocators
 */

#include "kap/kap_allocator.h"
#include "kap/kap_profiler.h"
#include "buddy.h"
#include "slab.h"
#include "size_classes.h"
#include "arena.h"
#include <stdlib.h>
#include <string.h>

struct kap_allocator {
    kap_buddy_t* buddy;
    kap_slab_cache_t* global_slab_cache;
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

    alloc->global_slab_cache = kap_slab_cache_create(alloc->buddy);
    if (!alloc->global_slab_cache) {
        kap_buddy_destroy(alloc->buddy);
        free(alloc);
        return NULL;
    }

    alloc->total_allocs = 0;
    alloc->total_frees = 0;

    return alloc;
}

void kap_allocator_destroy(kap_allocator_t* alloc) {
    if (alloc) {
        kap_arena_destroy_current_thread();
        if (alloc->global_slab_cache) {
            kap_slab_cache_destroy(alloc->global_slab_cache);
        }
        if (alloc->buddy) {
            kap_buddy_destroy(alloc->buddy);
        }
        free(alloc);
    }
}

static int is_slab_allocation(void* ptr) {
    typedef struct {
        uint32_t magic;
        uint8_t alloc_kind;
        uint8_t size_class;
        size_t requested_size;
        void* slab_ptr;
    } kap_alloc_header_t;
    
    kap_alloc_header_t* header = (kap_alloc_header_t*)((char*)ptr - sizeof(kap_alloc_header_t));
    return (header->magic == 0xCAFEBABE && header->alloc_kind == 0x02);
}

static size_t get_slab_requested_size(void* ptr) {
    typedef struct {
        uint32_t magic;
        uint8_t alloc_kind;
        uint8_t size_class;
        size_t requested_size;
        void* slab_ptr;
    } kap_alloc_header_t;
    
    kap_alloc_header_t* header = (kap_alloc_header_t*)((char*)ptr - sizeof(kap_alloc_header_t));
    return header->requested_size;
}

void* kap_malloc(kap_allocator_t* alloc, size_t size) {
    if (!alloc || size == 0) {
        return NULL;
    }

    void* ptr = NULL;
    if (kap_size_class_use_slab(size)) {
        kap_arena_t* arena = kap_arena_get_current(alloc->buddy);
        if (arena) {
            ptr = kap_arena_alloc(arena, size);
        } else {
            ptr = kap_slab_alloc(alloc->global_slab_cache, size);
        }
    } else {
        ptr = kap_buddy_alloc(alloc->buddy, size);
    }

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
    void* ptr = NULL;
    if (kap_size_class_use_slab(total)) {
        kap_arena_t* arena = kap_arena_get_current(alloc->buddy);
        if (arena) {
            ptr = kap_arena_alloc(arena, total);
        } else {
            ptr = kap_slab_alloc(alloc->global_slab_cache, total);
        }
        if (ptr) {
            memset(ptr, 0, total);
        }
    } else {
        ptr = kap_buddy_alloc(alloc->buddy, total);
        if (ptr) {
            memset(ptr, 0, total);
        }
    }

    if (ptr) {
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

    int old_is_slab = is_slab_allocation(ptr);
    int new_is_slab = kap_size_class_use_slab(size);

    if (old_is_slab && new_is_slab) {
        int old_class = kap_size_class_get(get_slab_requested_size(ptr));
        int new_class = kap_size_class_get(size);
        if (old_class == new_class) {
            return ptr;
        }
    }

    size_t old_size = 0;
    if (old_is_slab) {
        old_size = get_slab_requested_size(ptr);
    } else {
        old_size = kap_buddy_get_requested_size(alloc->buddy, ptr);
    }

    void* new_ptr = NULL;
    if (new_is_slab) {
        kap_arena_t* arena = kap_arena_get_current(alloc->buddy);
        if (arena) {
            new_ptr = kap_arena_alloc(arena, size);
        } else {
            new_ptr = kap_slab_alloc(alloc->global_slab_cache, size);
        }
    } else {
        new_ptr = kap_buddy_alloc(alloc->buddy, size);
    }

    if (!new_ptr) {
        return NULL;
    }

    size_t copy_size = (old_size < size) ? old_size : size;
    if (copy_size > 0) {
        memcpy(new_ptr, ptr, copy_size);
    }

    kap_profiler_record_free(ptr, __FILE__, __LINE__);
    if (old_is_slab) {
        kap_arena_t* arena = kap_arena_get_current(alloc->buddy);
        if (arena) {
            kap_arena_free(arena, ptr);
        } else {
            kap_slab_free(alloc->global_slab_cache, ptr);
        }
    } else {
        kap_buddy_free(alloc->buddy, ptr);
    }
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
    int freed = 0;
    if (is_slab_allocation(ptr)) {
        kap_arena_t* arena = kap_arena_get_current(alloc->buddy);
        if (arena) {
            freed = (kap_arena_free(arena, ptr) == 0);
        } else {
            freed = (kap_slab_free(alloc->global_slab_cache, ptr) == 0);
        }
    } else {
        freed = (kap_buddy_free(alloc->buddy, ptr) == 0);
    }
    if (freed) {
        alloc->total_frees++;
    }
}

kap_alloc_stats_t kap_allocator_stats(kap_allocator_t* alloc) {
    kap_alloc_stats_t stats = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    if (alloc) {
        stats.total_allocs = alloc->total_allocs;
        stats.total_frees = alloc->total_frees;
        
        size_t buddy_requested = 0;
        size_t buddy_allocated = 0;
        size_t buddy_frag = 0;
        size_t buddy_peak = 0;
        kap_buddy_stats(alloc->buddy, &buddy_requested, &buddy_allocated,
                       &buddy_frag, &buddy_peak);
        
        size_t slab_committed = 0;
        size_t slab_in_use = 0;
        size_t slab_free = 0;
        size_t slab_waste = 0;
        kap_slab_stats(alloc->global_slab_cache, &slab_committed, &slab_in_use,
                      &slab_free, &slab_waste);
        
        stats.requested_bytes_total = buddy_requested;
        stats.allocated_bytes_total = buddy_allocated;
        stats.internal_fragmentation_bytes = buddy_frag;
        stats.peak_bytes_in_use = buddy_peak;
        stats.slab_bytes_committed = slab_committed;
        stats.slab_objects_in_use = slab_in_use;
        stats.slab_objects_free = slab_free;
        stats.slab_waste_bytes = slab_waste;
        stats.bytes_committed = buddy_allocated + slab_committed;
        stats.bytes_in_use = buddy_allocated;
    }
    return stats;
}

