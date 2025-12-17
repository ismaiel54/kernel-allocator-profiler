/**
 * @file arena.h
 * @brief Per-thread arena implementation
 */

#ifndef KAP_ARENA_H
#define KAP_ARENA_H

#include <stddef.h>
#include <stdint.h>
#include <pthread.h>

typedef struct kap_buddy kap_buddy_t;
typedef struct kap_slab_cache kap_slab_cache_t;
typedef struct kap_arena kap_arena_t;

/**
 * @brief Get or create thread-local arena
 * @param global_buddy Global buddy allocator
 * @return Arena handle, or NULL on failure
 */
kap_arena_t* kap_arena_get_current(kap_buddy_t* global_buddy);

/**
 * @brief Destroy current thread's arena
 */
void kap_arena_destroy_current_thread(void);

/**
 * @brief Allocate from thread-local arena
 * @param arena Arena handle
 * @param size Requested size
 * @return Pointer to allocated memory, or NULL on failure
 */
void* kap_arena_alloc(kap_arena_t* arena, size_t size);

/**
 * @brief Free memory (handles cross-thread frees)
 * @param arena Arena handle
 * @param ptr Pointer to free
 * @return 0 on success, -1 on error
 */
int kap_arena_free(kap_arena_t* arena, void* ptr);

/**
 * @brief Get thread ID for arena
 * @param arena Arena handle
 * @return Thread ID
 */
pthread_t kap_arena_get_thread_id(kap_arena_t* arena);

/**
 * @brief Process remote free queue (call periodically or on allocation)
 * @param arena Arena handle
 */
void kap_arena_process_remote_frees(kap_arena_t* arena);

#endif /* KAP_ARENA_H */

