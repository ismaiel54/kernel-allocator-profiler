/**
 * @file kap_hash.h
 * @brief Simple hash table for tracking allocations
 */

#ifndef KAP_HASH_H
#define KAP_HASH_H

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief Allocation record
 */
typedef struct kap_allocation_record {
    void* ptr;
    size_t size;
    const char* file;
    int line;
    uint64_t alloc_timestamp;
    uint64_t free_timestamp;
    uint64_t lifetime;
    pthread_t thread_id;
    void* stack_trace[16];
    int stack_depth;
    struct kap_allocation_record* next;
} kap_allocation_record_t;

/**
 * @brief Hash table for allocation tracking
 */
typedef struct {
    kap_allocation_record_t** buckets;
    size_t bucket_count;
    size_t entry_count;
} kap_hash_table_t;

/**
 * @brief Create a hash table
 * @param bucket_count Number of buckets (should be prime)
 * @return Hash table handle, or NULL on failure
 */
kap_hash_table_t* kap_hash_table_create(size_t bucket_count);

/**
 * @brief Destroy a hash table
 * @param ht Hash table handle (may be NULL)
 */
void kap_hash_table_destroy(kap_hash_table_t* ht);

/**
 * @brief Insert an allocation record
 * @param ht Hash table handle
 * @param ptr Pointer to allocated memory
 * @param size Size in bytes
 * @param file Source file name
 * @param line Line number
 * @param timestamp Timestamp
 * @return 0 on success, -1 on failure
 */
int kap_hash_table_insert(kap_hash_table_t* ht, void* ptr, size_t size,
                          const char* file, int line, uint64_t timestamp);

/**
 * @brief Remove an allocation record
 * @param ht Hash table handle
 * @param ptr Pointer to freed memory
 * @return 0 on success, -1 if not found
 */
int kap_hash_table_remove(kap_hash_table_t* ht, void* ptr);

/**
 * @brief Find an allocation record
 * @param ht Hash table handle
 * @param ptr Pointer to search for
 * @return Allocation record, or NULL if not found
 */
kap_allocation_record_t* kap_hash_table_find(kap_hash_table_t* ht, void* ptr);

/**
 * @brief Iterate over all entries
 * @param ht Hash table handle
 * @param callback Function to call for each entry
 * @param user_data User data passed to callback
 */
void kap_hash_table_iterate(kap_hash_table_t* ht,
                            void (*callback)(kap_allocation_record_t* rec, void* user_data),
                            void* user_data);

#endif /* KAP_HASH_H */

