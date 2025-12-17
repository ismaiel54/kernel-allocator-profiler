/**
 * @file kap_allocator.h
 * @brief Public API for kernel allocator profiler allocator interface
 */

#ifndef KAP_ALLOCATOR_H
#define KAP_ALLOCATOR_H

#include <stddef.h>

/**
 * @brief Opaque allocator handle
 */
typedef struct kap_allocator kap_allocator_t;

/**
 * @brief Allocation statistics
 */
typedef struct {
    size_t bytes_in_use;              /**< Total bytes currently allocated */
    size_t total_allocs;              /**< Total number of allocations */
    size_t total_frees;               /**< Total number of frees */
    size_t requested_bytes_total;     /**< Total bytes requested by user */
    size_t allocated_bytes_total;     /**< Total bytes allocated (buddy block sizes) */
    size_t internal_fragmentation_bytes; /**< Internal fragmentation (allocated - requested) */
    size_t peak_bytes_in_use;         /**< Peak bytes in use */
    size_t slab_bytes_committed;      /**< Bytes committed for slabs */
    size_t slab_objects_in_use;      /**< Slab objects currently in use */
    size_t slab_objects_free;        /**< Free slab objects available */
    size_t slab_waste_bytes;         /**< Slab waste bytes */
    size_t bytes_committed;           /**< Total bytes committed (buddy + slabs) */
} kap_alloc_stats_t;

/**
 * @brief Create a default allocator instance
 * @return Allocator handle, or NULL on failure
 */
kap_allocator_t* kap_allocator_create_default(void);

/**
 * @brief Destroy an allocator instance
 * @param alloc Allocator handle (may be NULL)
 */
void kap_allocator_destroy(kap_allocator_t* alloc);

/**
 * @brief Allocate memory
 * @param alloc Allocator handle
 * @param size Number of bytes to allocate
 * @return Pointer to allocated memory, or NULL on failure
 */
void* kap_malloc(kap_allocator_t* alloc, size_t size);

/**
 * @brief Allocate and zero-initialize memory
 * @param alloc Allocator handle
 * @param n Number of elements
 * @param size Size of each element
 * @return Pointer to allocated memory, or NULL on failure
 */
void* kap_calloc(kap_allocator_t* alloc, size_t n, size_t size);

/**
 * @brief Reallocate memory
 * @param alloc Allocator handle
 * @param ptr Previous allocation (may be NULL)
 * @param size New size in bytes
 * @return Pointer to reallocated memory, or NULL on failure
 */
void* kap_realloc(kap_allocator_t* alloc, void* ptr, size_t size);

/**
 * @brief Free memory
 * @param alloc Allocator handle
 * @param ptr Pointer to memory to free (may be NULL)
 */
void kap_free(kap_allocator_t* alloc, void* ptr);

/**
 * @brief Get allocation statistics
 * @param alloc Allocator handle
 * @return Statistics structure
 */
kap_alloc_stats_t kap_allocator_stats(kap_allocator_t* alloc);

#endif /* KAP_ALLOCATOR_H */

