/**
 * @file buddy.c
 * @brief Buddy allocator implementation
 */

#include "buddy.h"
#include <stdalign.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#if defined(__linux__) || defined(__APPLE__)
#include <sys/mman.h>
#include <unistd.h>
#endif

#define KAP_BUDDY_MAX_ORDER 18
#define KAP_BUDDY_HEADER_SIZE (sizeof(kap_buddy_block_header_t))

/**
 * @brief Block header stored before user data
 */
typedef struct {
    uint32_t magic;
    uint8_t order;
    size_t requested_size;
} kap_buddy_block_header_t;

/**
 * @brief Free block structure (embedded in free blocks)
 */
typedef struct kap_buddy_free_block {
    struct kap_buddy_free_block* next;
} kap_buddy_free_block_t;

/**
 * @brief Buddy allocator structure
 */
struct kap_buddy {
    void* region_base;
    size_t region_size;
    size_t min_block_size;
    int max_order;
    kap_buddy_free_block_t* free_lists[KAP_BUDDY_MAX_ORDER + 1];
    pthread_mutex_t mutex;
    size_t requested_bytes_total;
    size_t allocated_bytes_total;
    size_t peak_bytes_in_use;
    int use_mmap;
};

static size_t round_up_power_of_2(size_t n) {
    if (n == 0) {
        return 1;
    }
    n--;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
    if (sizeof(size_t) > 4) {
        n |= n >> 32;
    }
    return n + 1;
}

static int get_order(size_t size) {
    int order = 0;
    size_t block_size = KAP_BUDDY_MIN_BLOCK_SIZE;
    while (block_size < size && order < KAP_BUDDY_MAX_ORDER) {
        block_size <<= 1;
        order++;
    }
    return order;
}

static size_t get_block_size(int order) {
    return KAP_BUDDY_MIN_BLOCK_SIZE << order;
}

static void* get_buddy_address(kap_buddy_t* buddy, void* block, int order) {
    uintptr_t base = (uintptr_t)buddy->region_base;
    uintptr_t addr = (uintptr_t)block;
    size_t block_size = get_block_size(order);
    uintptr_t offset = addr - base;
    return (void*)(base + (offset ^ block_size));
}

static int is_valid_pointer(kap_buddy_t* buddy, void* ptr) {
    if (!ptr) {
        return 0;
    }
    uintptr_t base = (uintptr_t)buddy->region_base;
    uintptr_t addr = (uintptr_t)ptr;
    if (addr < base || addr >= base + buddy->region_size) {
        return 0;
    }
    if ((addr - base) % KAP_BUDDY_MIN_BLOCK_SIZE != 0) {
        return 0;
    }
    return 1;
}

static void* split_block(kap_buddy_t* buddy, int order) {
    if (order > buddy->max_order) {
        return NULL;
    }

    if (buddy->free_lists[order]) {
        kap_buddy_free_block_t* block = buddy->free_lists[order];
        buddy->free_lists[order] = block->next;
        return block;
    }

    void* block = split_block(buddy, order + 1);
    if (!block) {
        return NULL;
    }

    size_t block_size = get_block_size(order);
    void* buddy_addr = (void*)((char*)block + block_size);
    kap_buddy_free_block_t* buddy_block = (kap_buddy_free_block_t*)buddy_addr;
    buddy_block->next = buddy->free_lists[order];
    buddy->free_lists[order] = buddy_block;

    return block;
}

static int is_block_free(kap_buddy_t* buddy, void* block, int order) {
    kap_buddy_free_block_t* free_list = buddy->free_lists[order];
    while (free_list) {
        if (free_list == block) {
            return 1;
        }
        free_list = free_list->next;
    }
    return 0;
}


kap_buddy_t* kap_buddy_create(size_t region_size) {
    kap_buddy_t* buddy = malloc(sizeof(kap_buddy_t));
    if (!buddy) {
        return NULL;
    }

    memset(buddy, 0, sizeof(kap_buddy_t));

    if (region_size == 0) {
        region_size = KAP_BUDDY_DEFAULT_REGION_SIZE;
    }

    region_size = round_up_power_of_2(region_size);
    buddy->region_size = region_size;
    buddy->min_block_size = KAP_BUDDY_MIN_BLOCK_SIZE;
    buddy->max_order = get_order(region_size);

    if (buddy->max_order > KAP_BUDDY_MAX_ORDER) {
        buddy->max_order = KAP_BUDDY_MAX_ORDER;
        buddy->region_size = get_block_size(KAP_BUDDY_MAX_ORDER);
    }

#if defined(__linux__) || defined(__APPLE__)
    buddy->region_base = mmap(NULL, buddy->region_size, PROT_READ | PROT_WRITE,
                              MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (buddy->region_base == MAP_FAILED) {
        buddy->region_base = malloc(buddy->region_size);
        buddy->use_mmap = 0;
    } else {
        buddy->use_mmap = 1;
    }
#else
    buddy->region_base = malloc(buddy->region_size);
    buddy->use_mmap = 0;
#endif

    if (!buddy->region_base) {
        free(buddy);
        return NULL;
    }

    pthread_mutex_init(&buddy->mutex, NULL);

    buddy->free_lists[buddy->max_order] = (kap_buddy_free_block_t*)buddy->region_base;
    buddy->free_lists[buddy->max_order]->next = NULL;

    return buddy;
}

void kap_buddy_destroy(kap_buddy_t* buddy) {
    if (!buddy) {
        return;
    }

    pthread_mutex_destroy(&buddy->mutex);

    if (buddy->region_base) {
        if (buddy->use_mmap) {
#if defined(__linux__) || defined(__APPLE__)
            munmap(buddy->region_base, buddy->region_size);
#endif
        } else {
            free(buddy->region_base);
        }
    }

    free(buddy);
}

void* kap_buddy_alloc(kap_buddy_t* buddy, size_t size) {
    if (!buddy || size == 0) {
        return NULL;
    }

    size_t aligned_size = (size > alignof(max_align_t)) ? size : alignof(max_align_t);
    size_t total_size = aligned_size + KAP_BUDDY_HEADER_SIZE;
    int order = get_order(total_size);

    if (order > buddy->max_order) {
        return NULL;
    }

    pthread_mutex_lock(&buddy->mutex);

    void* block = split_block(buddy, order);
    if (!block) {
        pthread_mutex_unlock(&buddy->mutex);
        return NULL;
    }

    size_t block_size = get_block_size(order);
    kap_buddy_block_header_t* header = (kap_buddy_block_header_t*)block;
    header->magic = KAP_BUDDY_MAGIC;
    header->order = order;
    header->requested_size = size;

    void* user_ptr = (char*)block + KAP_BUDDY_HEADER_SIZE;

    buddy->requested_bytes_total += size;
    buddy->allocated_bytes_total += block_size;
    size_t current_in_use = buddy->allocated_bytes_total;
    if (current_in_use > buddy->peak_bytes_in_use) {
        buddy->peak_bytes_in_use = current_in_use;
    }

    pthread_mutex_unlock(&buddy->mutex);

    return user_ptr;
}

int kap_buddy_free(kap_buddy_t* buddy, void* ptr) {
    if (!buddy || !ptr) {
        return -1;
    }

    void* block = (char*)ptr - KAP_BUDDY_HEADER_SIZE;

    pthread_mutex_lock(&buddy->mutex);

    if (!is_valid_pointer(buddy, block)) {
        pthread_mutex_unlock(&buddy->mutex);
        return -1;
    }

    kap_buddy_block_header_t* header = (kap_buddy_block_header_t*)block;
    if (header->magic != KAP_BUDDY_MAGIC) {
        pthread_mutex_unlock(&buddy->mutex);
        return -1;
    }

    int order = header->order;
    size_t block_size = get_block_size(order);
    size_t requested_size = header->requested_size;

    buddy->allocated_bytes_total -= block_size;
    buddy->requested_bytes_total -= requested_size;
    header->magic = 0;

    void* current_block = block;
    int current_order = order;

    while (current_order < buddy->max_order) {
        void* buddy_addr = get_buddy_address(buddy, current_block, current_order);
        if (!is_valid_pointer(buddy, buddy_addr)) {
            break;
        }

        if (!is_block_free(buddy, buddy_addr, current_order)) {
            break;
        }

        kap_buddy_free_block_t* free_list = buddy->free_lists[current_order];
        kap_buddy_free_block_t* prev = NULL;
        kap_buddy_free_block_t* current = free_list;

        while (current) {
            if (current == buddy_addr) {
                if (prev) {
                    prev->next = current->next;
                } else {
                    buddy->free_lists[current_order] = current->next;
                }
                break;
            }
            prev = current;
            current = current->next;
        }

        current_order++;
        current_block = current_block < buddy_addr ? current_block : buddy_addr;
    }

    kap_buddy_free_block_t* free_block = (kap_buddy_free_block_t*)current_block;
    free_block->next = buddy->free_lists[current_order];
    buddy->free_lists[current_order] = free_block;

    pthread_mutex_unlock(&buddy->mutex);

    return 0;
}

size_t kap_buddy_get_requested_size(kap_buddy_t* buddy, void* ptr) {
    if (!buddy || !ptr) {
        return 0;
    }

    void* block = (char*)ptr - KAP_BUDDY_HEADER_SIZE;

    pthread_mutex_lock(&buddy->mutex);

    if (!is_valid_pointer(buddy, block)) {
        pthread_mutex_unlock(&buddy->mutex);
        return 0;
    }

    kap_buddy_block_header_t* header = (kap_buddy_block_header_t*)block;
    if (header->magic != KAP_BUDDY_MAGIC) {
        pthread_mutex_unlock(&buddy->mutex);
        return 0;
    }

    size_t requested_size = header->requested_size;

    pthread_mutex_unlock(&buddy->mutex);

    return requested_size;
}

void kap_buddy_stats(kap_buddy_t* buddy, size_t* requested_bytes_total,
                     size_t* allocated_bytes_total,
                     size_t* internal_fragmentation_bytes,
                     size_t* peak_bytes_in_use) {
    if (!buddy) {
        if (requested_bytes_total) {
            *requested_bytes_total = 0;
        }
        if (allocated_bytes_total) {
            *allocated_bytes_total = 0;
        }
        if (internal_fragmentation_bytes) {
            *internal_fragmentation_bytes = 0;
        }
        if (peak_bytes_in_use) {
            *peak_bytes_in_use = 0;
        }
        return;
    }

    pthread_mutex_lock(&buddy->mutex);

    if (requested_bytes_total) {
        *requested_bytes_total = buddy->requested_bytes_total;
    }
    if (allocated_bytes_total) {
        *allocated_bytes_total = buddy->allocated_bytes_total;
    }
    if (internal_fragmentation_bytes) {
        *internal_fragmentation_bytes = buddy->allocated_bytes_total - buddy->requested_bytes_total;
    }
    if (peak_bytes_in_use) {
        *peak_bytes_in_use = buddy->peak_bytes_in_use;
    }

    pthread_mutex_unlock(&buddy->mutex);
}

