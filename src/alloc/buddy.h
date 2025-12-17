/**
 * @file buddy.h
 * @brief Buddy allocator implementation
 */

#ifndef KAP_BUDDY_H
#define KAP_BUDDY_H

#include <stddef.h>
#include <stdint.h>

#define KAP_BUDDY_MAGIC 0xDEADBEEF
#define KAP_BUDDY_MIN_BLOCK_SIZE 64
#define KAP_BUDDY_DEFAULT_REGION_SIZE (16 * 1024 * 1024)

/**
 * @brief Buddy allocator structure
 */
typedef struct kap_buddy kap_buddy_t;

/**
 * @brief Create a buddy allocator
 * @param region_size Size of memory region (must be power of 2, or 0 for default)
 * @return Buddy allocator handle, or NULL on failure
 */
kap_buddy_t* kap_buddy_create(size_t region_size);

/**
 * @brief Destroy a buddy allocator
 * @param buddy Buddy allocator handle (may be NULL)
 */
void kap_buddy_destroy(kap_buddy_t* buddy);

/**
 * @brief Allocate memory from buddy allocator
 * @param buddy Buddy allocator handle
 * @param size Requested size in bytes
 * @return Pointer to allocated memory, or NULL on failure
 */
void* kap_buddy_alloc(kap_buddy_t* buddy, size_t size);

/**
 * @brief Free memory back to buddy allocator
 * @param buddy Buddy allocator handle
 * @param ptr Pointer to memory to free
 * @return 0 on success, -1 on error (invalid pointer)
 */
int kap_buddy_free(kap_buddy_t* buddy, void* ptr);

/**
 * @brief Get requested size for a pointer
 * @param buddy Buddy allocator handle
 * @param ptr Pointer to allocated memory
 * @return Requested size, or 0 if invalid
 */
size_t kap_buddy_get_requested_size(kap_buddy_t* buddy, void* ptr);

/**
 * @brief Get allocation statistics
 * @param buddy Buddy allocator handle
 * @param requested_bytes_total Output: total requested bytes
 * @param allocated_bytes_total Output: total allocated bytes (buddy blocks)
 * @param internal_fragmentation_bytes Output: internal fragmentation
 * @param peak_bytes_in_use Output: peak bytes in use
 */
void kap_buddy_stats(kap_buddy_t* buddy, size_t* requested_bytes_total,
                     size_t* allocated_bytes_total,
                     size_t* internal_fragmentation_bytes,
                     size_t* peak_bytes_in_use);

#endif /* KAP_BUDDY_H */

