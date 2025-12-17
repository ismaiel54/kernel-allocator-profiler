/**
 * @file slab.h
 * @brief Slab allocator implementation
 */

#ifndef KAP_SLAB_H
#define KAP_SLAB_H

#include <stddef.h>
#include <stdint.h>

#define KAP_SLAB_MAGIC 0xCAFEBABE
#define KAP_SLAB_ORDER 14
#define KAP_SLAB_BLOCK_SIZE (1UL << KAP_SLAB_ORDER)

typedef struct kap_buddy kap_buddy_t;
typedef struct kap_slab_cache kap_slab_cache_t;

/**
 * @brief Slab state
 */
typedef enum {
    KAP_SLAB_EMPTY,
    KAP_SLAB_PARTIAL,
    KAP_SLAB_FULL
} kap_slab_state_t;

/**
 * @brief Create slab cache system
 * @param buddy Buddy allocator to obtain blocks from
 * @return Slab cache system handle, or NULL on failure
 */
kap_slab_cache_t* kap_slab_cache_create(kap_buddy_t* buddy);

/**
 * @brief Destroy slab cache system
 * @param cache Slab cache handle (may be NULL)
 */
void kap_slab_cache_destroy(kap_slab_cache_t* cache);

/**
 * @brief Allocate memory from slab cache
 * @param cache Slab cache handle
 * @param size Requested size in bytes
 * @return Pointer to allocated memory, or NULL on failure
 */
void* kap_slab_alloc(kap_slab_cache_t* cache, size_t size);

/**
 * @brief Free memory back to slab cache
 * @param cache Slab cache handle
 * @param ptr Pointer to memory to free
 * @return 0 on success, -1 on error
 */
int kap_slab_free(kap_slab_cache_t* cache, void* ptr);

/**
 * @brief Get statistics for slab cache
 * @param cache Slab cache handle
 * @param slab_bytes_committed Output: bytes committed for slabs
 * @param slab_objects_in_use Output: objects currently in use
 * @param slab_objects_free Output: free objects available
 * @param slab_waste_bytes Output: waste bytes (committed - in_use*class_size)
 */
void kap_slab_stats(kap_slab_cache_t* cache, size_t* slab_bytes_committed,
                    size_t* slab_objects_in_use, size_t* slab_objects_free,
                    size_t* slab_waste_bytes);

#endif /* KAP_SLAB_H */

